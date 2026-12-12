#include "models.h"

#include <intrin.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <sstream>
#include <unordered_map>

#include "gl_present.h"
#include "log.h"
#include "renderer.h"
#include "shim.h"

namespace models {
namespace {

constexpr DWORD kDrawModel = 0x44E65C;  // FUN_0044e65c(colours, lod): ECX = the model
constexpr DWORD kCurrentCamera = 0x462414;
constexpr DWORD kFromObject1 = 0x4131A1, kFromObject2 = 0x4131E4;  // return addresses: a root model
inline BYTE* ModelBase() { return *reinterpret_cast<BYTE**>(0x465EA0); }  // offsets in a model count from here

using DrawFn = void(__fastcall*)(BYTE*, void*, void*, int);
DrawFn g_draw = nullptr;

// What the game draws a model with: the camera's matrix struct (camera + 0x24).
#pragma pack(push, 1)
struct Transform {
  short r[9];  // 14-bit: camera x = r0*x + r3*y + r6*z of the model (y: r1, r4, r7; z: r2, r5, r8)
  int t[3];    // the model's origin relative to the camera
};
#pragma pack(pop)

WORD Word(const BYTE* p) { return *reinterpret_cast<const WORD*>(p); }

// A model, as the game has it: vertices (count, then x, y, z shorts) at the
// offset in +0x11. Radius, vertices and scale tell them apart.
std::string Signature(const BYTE* model, int* count = nullptr) {
  const WORD off = Word(model + 0x11);
  const int n = off ? Word(ModelBase() + off) : 0;
  if (count) *count = n;
  char s[64];
  std::snprintf(s, sizeof(s), "r%u_v%d_s%u", Word(model + 3), n, Word(model + 9));
  return s;
}

// ---- loading ----

std::vector<Mesh> g_meshes;
struct Replacement {
  int mesh = -1, gearMesh = -1;  // in g_meshes
  std::set<std::string> gear;    // parts of the game's model there only with the gear down
  std::set<std::string> keep;    // parts of the game's model still drawn (weapons)
};
std::vector<Replacement> g_replacements;
std::map<std::string, int> g_replaces;  // signature -> replacement

bool LoadBmp(const std::string& path, Image& image) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  std::vector<uint8_t> d;
  std::fseek(f, 0, SEEK_END);
  d.resize(size_t(std::ftell(f)));
  std::fseek(f, 0, SEEK_SET);
  const size_t got = std::fread(d.data(), 1, d.size(), f);
  std::fclose(f);
  if (got != d.size() || d.size() < 54 || d[0] != 'B' || d[1] != 'M') return false;
  auto u32 = [&](size_t o) {
    return uint32_t(d[o]) | uint32_t(d[o + 1]) << 8 | uint32_t(d[o + 2]) << 16 | uint32_t(d[o + 3]) << 24;
  };
  const uint32_t bits = u32(10), header = u32(14);
  const int w = int(u32(18)), hRaw = int(u32(22)), bpp = d[28] | d[29] << 8;
  if (u32(30) != 0 || w <= 0 || hRaw == 0 || (bpp != 24 && bpp != 32 && bpp != 8)) return false;
  // Sizes from the file: keep the sums below from overflowing (the shim is 32-bit).
  if (w > 16384 || hRaw < -16384 || hRaw > 16384 || header > d.size()) return false;
  const int h = std::abs(hRaw);
  const size_t stride = (size_t(w) * bpp / 8 + 3) & ~size_t(3);
  if (bits > d.size() || stride * h > d.size() - bits) return false;
  image.w = w;
  image.h = h;
  image.rgba.resize(size_t(w) * h);
  for (int y = 0; y < h; ++y) {  // y: from the bottom, as OpenGL's t
    const uint8_t* row = &d[bits + stride * size_t(hRaw > 0 ? y : h - 1 - y)];
    for (int x = 0; x < w; ++x) {
      // 8 bit: the palette follows the header; a colour beyond the file's end is a damaged file.
      const size_t colour = 14 + size_t(header) + size_t(row[x]) * 4;
      if (bpp == 8 && colour + 3 > d.size()) return false;
      const uint8_t* q = bpp == 8 ? &d[colour] : row + size_t(x) * (bpp / 8);
      image.rgba[size_t(y) * w + x] = uint32_t(q[2]) | uint32_t(q[1]) << 8 | uint32_t(q[0]) << 16 | 0xFF000000u;
    }
  }
  return true;
}

// TGA, uncompressed or RLE, 24 or 32 bits.
bool LoadTga(const std::string& path, Image& image) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  std::vector<uint8_t> d;
  std::fseek(f, 0, SEEK_END);
  d.resize(size_t(std::ftell(f)));
  std::fseek(f, 0, SEEK_SET);
  const size_t got = std::fread(d.data(), 1, d.size(), f);
  std::fclose(f);
  if (got != d.size() || d.size() < 18) return false;
  const int type = d[2], w = d[12] | d[13] << 8, h = d[14] | d[15] << 8, bpp = d[16];
  const bool topDown = d[17] & 0x20;
  if ((type != 2 && type != 10) || d[1] != 0 || (bpp != 24 && bpp != 32) || w <= 0 || h <= 0) return false;
  const int bytes = bpp / 8;
  size_t at = 18 + size_t(d[0]);
  std::vector<uint32_t> pixels(size_t(w) * h);
  auto read = [&](uint32_t& out) {
    if (at + bytes > d.size()) return false;
    out = uint32_t(d[at + 2]) | uint32_t(d[at + 1]) << 8 | uint32_t(d[at]) << 16 |
          (bytes == 4 ? uint32_t(d[at + 3]) << 24 : 0xFF000000u);
    at += bytes;
    return true;
  };
  for (size_t i = 0; i < pixels.size();) {
    if (type == 2) {
      if (!read(pixels[i++])) return false;
      continue;
    }
    if (at >= d.size()) return false;
    const int head = d[at++], count = (head & 0x7F) + 1;
    if (head & 0x80) {
      uint32_t p;
      if (!read(p)) return false;
      for (int k = 0; k < count && i < pixels.size(); ++k) pixels[i++] = p;
    } else {
      for (int k = 0; k < count && i < pixels.size(); ++k)
        if (!read(pixels[i++])) return false;
    }
  }
  image.w = w;
  image.h = h;
  image.rgba.resize(pixels.size());
  for (int y = 0; y < h; ++y)
    std::copy_n(&pixels[size_t(topDown ? h - 1 - y : y) * w], w, &image.rgba[size_t(y) * w]);
  return true;
}

bool LoadImage(const std::string& path, Image& image) {
  const size_t dot = path.find_last_of('.');
  std::string ext = dot == std::string::npos ? "" : path.substr(dot);
  for (char& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
  return ext == ".tga" ? LoadTga(path, image) : LoadBmp(path, image);
}

struct Material {
  int image = -1;
  float colour[3] = {0.7f, 0.7f, 0.7f};
  float alpha = 1;
};

// axes: for the game's x, y, z which axis of the OBJ, e.g. "-z,y,x".
bool ParseAxes(const std::string& text, int axis[3], float sign[3]) {
  std::stringstream in(text);
  std::string item;
  for (int i = 0; i < 3; ++i) {
    if (!std::getline(in, item, ',')) return false;
    item.erase(std::remove(item.begin(), item.end(), ' '), item.end());
    sign[i] = 1;
    if (!item.empty() && item[0] == '-') sign[i] = -1, item.erase(0, 1);
    if (item.size() != 1 || item[0] < 'x' || item[0] > 'z') return false;
    axis[i] = item[0] - 'x';
  }
  return true;
}

std::string IniString(const std::string& ini, const char* key, const char* def = "") {
  char buf[MAX_PATH];
  GetPrivateProfileStringA("Model", key, def, buf, sizeof(buf), ini.c_str());
  return buf;
}

struct Corner {
  int v = 0, t = -1, n = -1;
};

// How an OBJ is turned into the game's units and axes.
struct Placing {
  float scale = 64;  // game units per OBJ unit
  int axis[3] = {0, 1, 2};
  float sign[3] = {1, 1, 1};
  float offset[3] = {};  // game units
};

// dir + obj, with its MTL and textures (BMP, TGA).
bool LoadObj(const std::string& dir, const std::string& obj, const Placing& placing, Mesh& mesh) {
  const float scale = placing.scale, *sign = placing.sign, *offset = placing.offset;
  const int* axis = placing.axis;
  FILE* f = std::fopen((dir + obj).c_str(), "r");
  if (!f) {
    LOG("models: %s%s not found", dir.c_str(), obj.c_str());
    return false;
  }
  mesh.name = dir + obj;
  std::vector<float> pos, uv, normal;
  std::map<std::string, Material> materials;
  std::map<std::string, std::vector<float>> byMaterial;  // corners, as in Mesh::vertices
  std::string current;
  // Mirroring axes turn the triangles round.
  const float m[3][3] = {{axis[0] == 0 ? sign[0] : 0, axis[0] == 1 ? sign[0] : 0, axis[0] == 2 ? sign[0] : 0},
                         {axis[1] == 0 ? sign[1] : 0, axis[1] == 1 ? sign[1] : 0, axis[1] == 2 ? sign[1] : 0},
                         {axis[2] == 0 ? sign[2] : 0, axis[2] == 1 ? sign[2] : 0, axis[2] == 2 ? sign[2] : 0}};
  const bool flip = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                        m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]) <
                    0;
  auto loadMtl = [&](const std::string& file) {
    FILE* mf = std::fopen((dir + file).c_str(), "r");
    if (!mf) return;
    char line[512];
    std::string name;
    while (std::fgets(line, sizeof(line), mf)) {
      char word[64] = {}, arg[400] = {};
      if (std::sscanf(line, "%63s %399[^\r\n]", word, arg) < 1) continue;
      if (!std::strcmp(word, "newmtl")) {
        name = arg;
        materials[name];
      } else if (!std::strcmp(word, "Kd") && !name.empty()) {
        Material& mat = materials[name];
        std::sscanf(arg, "%f %f %f", &mat.colour[0], &mat.colour[1], &mat.colour[2]);
      } else if (!std::strcmp(word, "d") && !name.empty()) {
        materials[name].alpha = float(std::atof(arg));
      } else if (!std::strcmp(word, "map_Kd") && !name.empty()) {
        Image image;
        if (LoadImage(dir + arg, image)) {
          materials[name].image = int(mesh.images.size());
          mesh.images.push_back(std::move(image));
        } else {
          LOG("models: texture %s%s not loaded", dir.c_str(), arg);
        }
      }
    }
    std::fclose(mf);
  };
  char line[1024];
  while (std::fgets(line, sizeof(line), f)) {
    if (line[0] == 'v' && line[1] == ' ') {
      float v[3] = {};
      if (std::sscanf(line + 2, "%f %f %f", &v[0], &v[1], &v[2]) == 3)
        for (int i = 0; i < 3; ++i) pos.push_back(v[axis[i]] * sign[i] * scale + offset[i]);
    } else if (line[0] == 'v' && line[1] == 't') {
      float t[2] = {};
      std::sscanf(line + 3, "%f %f", &t[0], &t[1]);
      uv.push_back(t[0]);
      uv.push_back(t[1]);
    } else if (line[0] == 'v' && line[1] == 'n') {
      float v[3] = {};
      std::sscanf(line + 3, "%f %f %f", &v[0], &v[1], &v[2]);
      for (int i = 0; i < 3; ++i) normal.push_back(v[axis[i]] * sign[i]);
    } else if (!std::strncmp(line, "usemtl", 6)) {
      char name[256] = {};
      std::sscanf(line + 6, " %255[^\r\n]", name);
      current = name;
    } else if (!std::strncmp(line, "mtllib", 6)) {
      char name[256] = {};
      std::sscanf(line + 6, " %255[^\r\n]", name);
      loadMtl(name);
    } else if (line[0] == 'f' && line[1] == ' ') {
      std::vector<Corner> face;
      std::stringstream in(line + 2);
      std::string item;
      auto index = [](int i, size_t n) { return i < 0 ? int(n) + i : i - 1; };
      while (in >> item) {
        Corner c;
        int v = 0, t = 0, n = 0;
        std::sscanf(item.c_str(), "%d", &v);
        const size_t a = item.find('/');
        if (a != std::string::npos) {
          if (a + 1 < item.size() && item[a + 1] != '/') t = std::atoi(item.c_str() + a + 1);
          const size_t b = item.find('/', a + 1);
          if (b != std::string::npos) n = std::atoi(item.c_str() + b + 1);
        }
        c.v = index(v, pos.size() / 3);
        c.t = t ? index(t, uv.size() / 2) : -1;
        c.n = n ? index(n, normal.size() / 3) : -1;
        face.push_back(c);
      }
      std::vector<float>& out = byMaterial[current];
      for (size_t i = 1; i + 1 < face.size(); ++i) {
        Corner tri[3] = {face[0], face[i], face[i + 1]};
        if (flip) std::swap(tri[1], tri[2]);
        bool ok = true;
        for (const Corner& c : tri) ok = ok && c.v >= 0 && size_t(c.v) * 3 + 2 < pos.size();
        if (!ok) continue;
        const float* p0 = &pos[size_t(tri[0].v) * 3];
        const float* p1 = &pos[size_t(tri[1].v) * 3];
        const float* p2 = &pos[size_t(tri[2].v) * 3];
        const float e1[3] = {p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]};
        const float e2[3] = {p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]};
        const float fn[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
        for (const Corner& c : tri) {
          const float* p = &pos[size_t(c.v) * 3];
          out.insert(out.end(), p, p + 3);
          if (c.n >= 0 && size_t(c.n) * 3 + 2 < normal.size())
            out.insert(out.end(), &normal[size_t(c.n) * 3], &normal[size_t(c.n) * 3] + 3);
          else
            out.insert(out.end(), fn, fn + 3);
          if (c.t >= 0 && size_t(c.t) * 2 + 1 < uv.size())
            out.insert(out.end(), &uv[size_t(c.t) * 2], &uv[size_t(c.t) * 2] + 2);
          else
            out.insert(out.end(), {0.0f, 0.0f});
        }
      }
    }
  }
  std::fclose(f);
  for (auto& [name, corners] : byMaterial) {
    if (corners.empty()) continue;
    Mesh::Part part{};
    part.first = uint32_t(mesh.vertices.size() / 8);
    part.count = uint32_t(corners.size() / 8);
    const Material& mat = materials[name];
    part.image = mat.image;
    std::copy_n(mat.colour, 3, part.colour);
    part.alpha = mat.alpha;
    mesh.parts.push_back(part);
    mesh.vertices.insert(mesh.vertices.end(), corners.begin(), corners.end());
  }
  if (mesh.vertices.empty()) {
    LOG("models: %s%s has no triangles", dir.c_str(), obj.c_str());
    return false;
  }
  LOG("models: %s%s: %zu triangles, %zu parts, %zu textures", dir.c_str(), obj.c_str(), mesh.vertices.size() / 24,
      mesh.parts.size(), mesh.images.size());
  return true;
}

std::set<std::string> IniList(const std::string& ini, const char* key) {
  std::set<std::string> out;
  std::stringstream list(IniString(ini, key));
  std::string item;
  while (std::getline(list, item, ','))
    if (item.erase(std::remove(item.begin(), item.end(), ' '), item.end()), !item.empty()) out.insert(item);
  return out;
}

int AddMesh(Mesh&& mesh) {
  g_meshes.push_back(std::move(mesh));
  return int(g_meshes.size()) - 1;
}

// dir\replace.ini, section [Model]:
//   Replaces  signatures of the game's models (a root) that ours replaces
//   Obj       ours; GearObj: with the landing gear down
//   Gear      signatures of the game's parts that are there only with the gear down
//   Keep      signatures of its parts that are still drawn: weapons...
//   Scale     game units per OBJ unit; Axes: which axis of the OBJ is the game's
//             x (nose), y (up), z (right wing), e.g. "-z,y,x"; Offset: game units
void LoadReplacement(const std::string& dir) {
  const std::string ini = dir + "replace.ini";
  const std::set<std::string> replaces = IniList(ini, "Replaces");
  const std::string obj = IniString(ini, "Obj"), gearObj = IniString(ini, "GearObj");
  Placing placing;
  placing.scale = float(std::atof(IniString(ini, "Scale", "64").c_str()));
  if (replaces.empty() || obj.empty() || !ParseAxes(IniString(ini, "Axes", "x,y,z"), placing.axis, placing.sign)) {
    LOG("models: %s is incomplete", ini.c_str());
    return;
  }
  std::sscanf(IniString(ini, "Offset", "0,0,0").c_str(), "%f,%f,%f", &placing.offset[0], &placing.offset[1],
              &placing.offset[2]);
  Replacement r;
  Mesh mesh, gear;
  if (!LoadObj(dir, obj, placing, mesh)) return;
  r.mesh = AddMesh(std::move(mesh));
  if (!gearObj.empty() && LoadObj(dir, gearObj, placing, gear)) r.gearMesh = AddMesh(std::move(gear));
  r.gear = IniList(ini, "Gear");
  r.keep = IniList(ini, "Keep");
  for (const std::string& sig : replaces) g_replaces[sig] = int(g_replacements.size());
  g_replacements.push_back(std::move(r));
}

void LoadReplacements() {
  const std::string root = shim::gameDir + "models\\";
  WIN32_FIND_DATAA fd;
  HANDLE h = FindFirstFileA((root + "*").c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE) return;
  do {
    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == '.') continue;
    const std::string dir = root + fd.cFileName + "\\";
    if (GetFileAttributesA((dir + "replace.ini").c_str()) != INVALID_FILE_ATTRIBUTES) LoadReplacement(dir);
  } while (FindNextFileA(h, &fd));
  FindClose(h);
}

// ---- tracing ----

std::set<std::string> g_dumped;
ULONGLONG g_lastLog = 0;
int g_frameModels = 0;
int g_nesting = 0;

void Dump(const BYTE* model, const std::string& sig, int count) {
  if (!g_dumped.insert(sig).second) return;
  const std::string dir = shim::gameDir + "models\\dump\\";
  CreateDirectoryA((shim::gameDir + "models").c_str(), nullptr);
  CreateDirectoryA(dir.c_str(), nullptr);
  FILE* f = std::fopen((dir + sig + ".obj").c_str(), "w");
  if (!f) return;
  std::fprintf(f, "# model at %p, header:", static_cast<const void*>(model));
  for (int i = 0; i < 0x1b; ++i) std::fprintf(f, " %02x", model[i]);
  std::fprintf(f, "\n");
  const short* v = reinterpret_cast<const short*>(ModelBase() + Word(model + 0x11) + 2);
  for (int i = 0; i < count; ++i) std::fprintf(f, "v %d %d %d\n", v[i * 3], v[i * 3 + 1], v[i * 3 + 2]);
  // Its faces and parts (+0x13: count, then offsets of records), for
  // tools\shapes\tree2obj.py. A record: type, u16 n, u16 offset of n vertex
  // indices, then by type: 2 / 4 front and back colour, normal; 3 colour, second
  // colour, outline colour, pattern; 0 / 1 lines in a colour; 0x10..0x12 a part.
  // Levels of detail (+0xF): count, then 7 bytes each: u16 distance, flags
  // (1: type 4 faces, 2: lines), u16 faces, u16 vertices; the last one is the nearest.
  if (const WORD lods = Word(model + 0xF)) {
    const BYTE* l = ModelBase() + lods;
    for (int i = 0; i < Word(l); ++i) {
      const BYTE* e = l + 2 + i * 7;
      std::fprintf(f, "# lod %u %u %u %u\n", Word(e), e[2], Word(e + 3), Word(e + 5));
    }
  }
  const WORD faces = Word(model + 0x13);
  const int n = faces ? Word(ModelBase() + faces) : 0;
  for (int i = 0; i < n; ++i) {
    const BYTE* r = ModelBase() + Word(ModelBase() + faces + 2 + i * 2);
    const int type = r[0];
    if (type >= 0x10 && type <= 0x12) {
      const short* at = reinterpret_cast<const short*>(r + 5);
      std::fprintf(f, "# part %d %d at %d %d %d\n", type, Word(r + 1), at[0], at[1], at[2]);
      continue;
    }
    const int corners = Word(r + 1);
    if (type > 6 || corners > 128) {
      std::fprintf(f, "# record %d ?\n", type);
      continue;
    }
    const BYTE* idx = ModelBase() + Word(r + 3);
    std::fprintf(f, "# face %d", type);
    for (int k = 0; k < corners; ++k) std::fprintf(f, " %u", Word(idx + k * 2));
    std::fprintf(f, " : %04x %04x %04x %04x", Word(r + 5), Word(r + 7), Word(r + 9), Word(r + 11));
    if (type == 2 || type == 4) {
      const short* nrm = reinterpret_cast<const short*>(r + 9);
      std::fprintf(f, " normal %d %d %d", nrm[0], nrm[1], nrm[2]);
    }
    std::fprintf(f, "\n");
  }
  std::fclose(f);
}

// The tree of the nearest aircraft, written every 3 s to
// game\models\dump\tree_<root>.txt with what is needed to colour it.
struct TreePart {
  int depth;
  std::string sig;
  int shift;
  short r[9];
  int t[3];
};
struct Tree {
  std::vector<TreePart> parts;
  WORD colours[64];
  float distance = 1e30f;
};
Tree g_tree, g_nearest;
bool g_inTree = false;

void WriteTree(const Tree& tree) {
  if (tree.parts.empty()) return;
  FILE* f = std::fopen((shim::gameDir + "models\\dump\\tree_" + tree.parts[0].sig + ".txt").c_str(), "w");
  if (!f) return;
  const uint32_t* palette = glpresent::Palette();
  std::fprintf(f, "palette");
  for (int i = 0; i < 256; ++i) std::fprintf(f, " %06x", palette[i] & 0xFFFFFF);
  std::fprintf(f, "\nglobal");
  for (int i = 0; i < 64; ++i) std::fprintf(f, " %04x", reinterpret_cast<const WORD*>(0x462C88)[i]);
  std::fprintf(f, "\nramps");
  const BYTE* ramps = *reinterpret_cast<BYTE* const*>(0x464830);
  for (int i = 0; i < 32; ++i) std::fprintf(f, " %u", ramps[i]);
  std::fprintf(f, "\nbase %u\ncolours", *reinterpret_cast<const BYTE*>(0x47E35C));
  for (WORD c : tree.colours) std::fprintf(f, " %04x", c);
  std::fprintf(f, "\n");
  for (const TreePart& p : tree.parts) {
    std::fprintf(f, "part %d %s %d r", p.depth, p.sig.c_str(), p.shift);
    for (short v : p.r) std::fprintf(f, " %d", v);
    std::fprintf(f, " t %d %d %d\n", p.t[0], p.t[1], p.t[2]);
  }
  std::fclose(f);
}

void Trace(const BYTE* model, const BYTE* camera, const Transform* tr, void* from) {
  int count = 0;
  const std::string sig = Signature(model, &count);
  Dump(model, sig, count);
  if (g_inTree) {
    TreePart part{g_nesting, sig, Word(model + 9) & 15, {}, {}};
    std::copy_n(tr->r, 9, part.r);
    std::copy_n(tr->t, 3, part.t);
    g_tree.parts.push_back(std::move(part));
  }
  const ULONGLONG now = GetTickCount64();
  if (now - g_lastLog <= 3000) return;
  if (g_frameModels == 0) {
    WriteTree(g_nearest);
    g_nearest = Tree{};
    const short* c = reinterpret_cast<const short*>(camera);
    LOG("models: ---- camera %p centre %d %d size %d %d clip %d %d %d %d scale %d %d %d half %d %d view %d %d",
        static_cast<const void*>(camera), c[2], c[3], c[4], c[5], c[6], c[7], c[8], c[9], c[13], c[14], c[15], c[16],
        c[17], *reinterpret_cast<short*>(0x47E2A2), *reinterpret_cast<short*>(0x47E2A4));
  }
  if (++g_frameModels > 40) g_lastLog = now, g_frameModels = 0;
  LOG("models: %*s%-20s from %p t %d %d %d  r %d %d %d / %d %d %d / %d %d %d", g_nesting * 2, "", sig.c_str(), from,
      tr->t[0], tr->t[1], tr->t[2], tr->r[0], tr->r[1], tr->r[2], tr->r[3], tr->r[4], tr->r[5], tr->r[6], tr->r[7],
      tr->r[8]);
}

// ---- drawing ----

struct Known {
  WORD radius, vertices;
  std::string sig;
};
std::unordered_map<const BYTE*, Known> g_known;

const std::string& CachedSignature(const BYTE* model) {
  const WORD off = Word(model + 0x11);
  const WORD radius = Word(model + 3), vertices = off ? Word(ModelBase() + off) : 0;
  Known& k = g_known[model];
  if (k.sig.empty() || k.radius != radius || k.vertices != vertices) k = Known{radius, vertices, Signature(model)};
  return k.sig;
}

// How far its nearest vertex is from the camera.
float NearestZ(const BYTE* model, const Transform* tr) {
  const WORD off = Word(model + 0x11);
  if (!off) return float(tr->t[2]);
  const BYTE* p = ModelBase() + off;
  const int n = Word(p), shift = Word(model + 9) & 15;
  const short* v = reinterpret_cast<const short*>(p + 2);
  float nearest = 1e30f;
  for (int i = 0; i < n; ++i) {
    const int x = v[i * 3] << shift, y = v[i * 3 + 1] << shift, z = v[i * 3 + 2] << shift;
    nearest = std::min(nearest, float(tr->r[2] * x + tr->r[5] * y + tr->r[8] * z) / 16384 + float(tr->t[2]));
  }
  return n ? nearest : float(tr->t[2]);
}

const Replacement* g_keeping = nullptr;  // while a model of ours is in place of the game's
bool g_inKept = false;                   // in one of its parts that are kept
bool g_gearSeen = false;                 // a part of its landing gear was drawn

void DrawGame(BYTE* model, void* edx, void* colours, int lod) {
  ++g_nesting;
  g_draw(model, edx, colours, lod);
  --g_nesting;
}

void DrawModel(BYTE* model, void* edx, void* colours, int lod, void* from, const BYTE* camera, const Transform* tr);

// Tracing: the whole tree of a root, kept if it is the nearest.
void __fastcall My_DrawModel(BYTE* model, void* edx, void* colours, int lod) {
  void* const from = _ReturnAddress();
  const BYTE* camera = *reinterpret_cast<BYTE**>(kCurrentCamera);
  const Transform* tr = camera ? *reinterpret_cast<const Transform* const*>(camera + 0x24) : nullptr;
  const bool tree = shim::config.traceModels && tr && !g_inTree &&
                    (from == reinterpret_cast<void*>(kFromObject1) || from == reinterpret_cast<void*>(kFromObject2));
  if (tree) {
    g_tree.parts.clear();
    g_tree.distance = std::sqrt(float(tr->t[0]) * tr->t[0] + float(tr->t[1]) * tr->t[1] + float(tr->t[2]) * tr->t[2]);
    const WORD* c = static_cast<const WORD*>(colours);
    if (!c) c = Word(model + 0x19) ? reinterpret_cast<const WORD*>(ModelBase() + Word(model + 0x19) + 2)
                                   : reinterpret_cast<const WORD*>(0x465E20);
    std::copy_n(c, 64, g_tree.colours);
    g_inTree = true;
  }
  if (tr && shim::config.traceModels) Trace(model, camera, tr, from);
  DrawModel(model, edx, colours, lod, from, camera, tr);
  if (tree) {
    g_inTree = false;
    if (g_tree.distance < g_nearest.distance) g_nearest = g_tree;
  }
}

void DrawModel(BYTE* model, void* edx, void* colours, int lod, void* from, const BYTE* camera, const Transform* tr) {
  if (g_keeping && !g_inKept) {
    // A part of the game's model: hidden, unless it is to be kept (a missile on
    // its pylon). That is drawn as the game does, behind or in front of ours.
    const std::string& sig = CachedSignature(model);
    if (g_keeping->gear.count(sig)) g_gearSeen = true;
    if (!tr || !g_keeping->keep.count(sig)) return DrawGame(model, edx, colours, lod);
    renderer::HideModel(false);
    const float before = renderer::SetDepth(std::max(1.0f, NearestZ(model, tr)));
    g_inKept = true;
    DrawGame(model, edx, colours, lod);
    g_inKept = false;
    renderer::SetDepth(before);
    renderer::HideModel(true);
    return;
  }
  const bool root = from == reinterpret_cast<void*>(kFromObject1) || from == reinterpret_cast<void*>(kFromObject2);
  const Replacement* replacement = nullptr;
  if (root && tr && !g_keeping && renderer::Current() == renderer::Kind::New && tr->t[2] > 0) {
    auto it = g_replaces.find(CachedSignature(model));
    if (it != g_replaces.end()) replacement = &g_replacements[size_t(it->second)];
  }
  const int mesh = replacement ? replacement->mesh : -1;
  // Where the game would draw it: with its projection.
  renderer::ModelDraw d{};
  if (mesh >= 0) {
    d.mesh = mesh;
    for (int i = 0; i < 9; ++i) d.rotation[i] = tr->r[i] / 16384.0f;
    for (int i = 0; i < 3; ++i) d.origin[i] = float(tr->t[i]);
    const short* c = reinterpret_cast<const short*>(camera);
    const float sx = c[13], sy = c[14], sz = c[15];
    const float unit = 1.0f / float(renderer::SubPixel());  // its pixels may be finer than the game's
    d.a = c[16] * sx / sz * unit;
    d.b = c[17] * sy / sz * unit;
  }
  if (mesh < 0 || !renderer::RecordModel(d)) return DrawGame(model, edx, colours, lod);
  // Of the game's model only its shadow, on the ground: behind ours.
  renderer::HideModel(true);
  const float before = renderer::SetDepth(1e30f);
  g_keeping = replacement;
  g_gearSeen = false;
  DrawGame(model, edx, colours, lod);
  g_keeping = nullptr;
  if (g_gearSeen && replacement->gearMesh >= 0) renderer::SetModelMesh(replacement->gearMesh);
  renderer::SetDepth(before);
  renderer::HideModel(false);
}

}  // namespace

const Mesh* GetMesh(int index) {
  return index >= 0 && size_t(index) < g_meshes.size() ? &g_meshes[size_t(index)] : nullptr;
}
int MeshCount() { return int(g_meshes.size()); }

void Init() {
  if (shim::config.replaceModels) LoadReplacements();
  if (g_meshes.empty() && !shim::config.traceModels) return;
  constexpr BYTE kExpected[] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF};
  auto* code = reinterpret_cast<BYTE*>(kDrawModel);
  if (std::memcmp(code, kExpected, sizeof(kExpected)) != 0) {
    LOG("models: unexpected code at %#lx", kDrawModel);
    return;
  }
  auto* tramp = static_cast<BYTE*>(VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
  if (!tramp) return;
  auto jump = [](BYTE* at, DWORD to) {
    at[0] = 0xE9;
    *reinterpret_cast<DWORD*>(at + 1) = to - (reinterpret_cast<DWORD>(at) + 5);
  };
  std::memcpy(tramp, code, sizeof(kExpected));
  jump(tramp + sizeof(kExpected), kDrawModel + sizeof(kExpected));
  g_draw = reinterpret_cast<DrawFn>(tramp);
  DWORD old;
  if (!VirtualProtect(code, sizeof(kExpected), PAGE_EXECUTE_READWRITE, &old)) {
    LOG("models: %#lx cannot be written", kDrawModel);
    return;
  }
  jump(code, reinterpret_cast<DWORD>(&My_DrawModel));
  VirtualProtect(code, sizeof(kExpected), old, &old);
  FlushInstructionCache(GetCurrentProcess(), code, sizeof(kExpected));
  LOG("models: %d replacements%s", MeshCount(), shim::config.traceModels ? ", tracing" : "");
}

}  // namespace models
