#include "glyph.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <unordered_map>
#include <utility>

#include "log.h"
#include "shim.h"

// The picture is split into parts that hang together, two kinds of them:
//   areas  (at least one full 2x2 block of pixels: letters, arrows). Their
//          outline is followed and its steps are replaced by slopes.
//   lines  (no such block: scales, circles). They are followed from pixel to
//          pixel, straightened, and drawn one pixel wide as the game's lines.

namespace glyph {
namespace {

struct Point {
  float x, y;
};
bool operator==(Point a, Point b) { return a.x == b.x && a.y == b.y; }

float Distance(Point a, Point b) { return std::hypot(b.x - a.x, b.y - a.y); }

// Of p from the line through a and b.
float Off(Point p, Point a, Point b) {
  const float length = Distance(a, b);
  if (length == 0) return Distance(a, p);
  return std::fabs((b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x)) / length;
}

// By how much the line a, b, c turns in b, radians.
float Angle(Point a, Point b, Point c) {
  const float ux = b.x - a.x, uy = b.y - a.y, vx = c.x - b.x, vy = c.y - b.y;
  return std::fabs(std::atan2(ux * vy - uy * vx, ux * vx + uy * vy));
}

// Adds a convex polygon to out as triangles.
void Polygon(std::initializer_list<Point> points, std::vector<float>& out) {
  const Point* p = points.begin();
  for (size_t i = 2; i < points.size(); ++i)
    for (const Point& c : {p[0], p[i - 1], p[i]}) {
      out.push_back(c.x);
      out.push_back(c.y);
    }
}

struct Edge {
  Point a, b;
};

// Adds what the edges enclose, in bands from one corner to the next one below.
void Fill(const std::vector<Edge>& edges, std::vector<float>& out) {
  std::vector<float> ys;
  for (const Edge& e : edges) ys.push_back(e.a.y);
  std::sort(ys.begin(), ys.end());
  ys.erase(std::unique(ys.begin(), ys.end()), ys.end());
  struct Crossing {
    float top, bottom;
  };
  for (size_t i = 0; i + 1 < ys.size(); ++i) {
    const float top = ys[i], bottom = ys[i + 1], middle = (top + bottom) / 2;
    std::vector<Crossing> crossings;
    for (const auto& [a, b] : edges) {
      if ((a.y < middle) == (b.y < middle)) continue;
      const float slope = (b.x - a.x) / (b.y - a.y);
      crossings.push_back({a.x + (top - a.y) * slope, a.x + (bottom - a.y) * slope});
    }
    std::sort(crossings.begin(), crossings.end(),
              [](const Crossing& a, const Crossing& b) { return a.top + a.bottom < b.top + b.bottom; });
    for (size_t k = 0; k + 1 < crossings.size(); k += 2) {
      const Crossing &l = crossings[k], &r = crossings[k + 1];
      Polygon({{l.top, top}, {r.top, top}, {r.bottom, bottom}, {l.bottom, bottom}}, out);
    }
  }
}

// Directions. The first four clockwise (y goes down).
constexpr int kDx[8] = {1, 0, -1, 0, 1, -1, -1, 1};
constexpr int kDy[8] = {0, 1, 0, -1, 1, 1, -1, -1};
constexpr int kBack[8] = {2, 3, 0, 1, 6, 7, 4, 5};

class Builder {
 public:
  Builder(const uint8_t* bits, int stride, int w, int h, std::vector<float>& out)
      : w_(w), h_(h), part_(size_t(w) * h), used_(size_t(w) * h), out_(out) {
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x)
        if ((bits[y * stride + x / 8] >> (x & 7)) & 1) part_[Index(x, y)] = kUnknown;
  }

  void Run() {
    int part = 0;
    for (int y = 0; y < h_; ++y)
      for (int x = 0; x < w_; ++x)
        if (part_[Index(x, y)] == kUnknown && Number(x, y, ++part)) Area(part);
    Lines();
  }

 private:
  static constexpr int kUnknown = -1, kNone = 0;

  size_t Index(int x, int y) const { return size_t(y) * w_ + size_t(x); }
  int Part(int x, int y) const { return x >= 0 && y >= 0 && x < w_ && y < h_ ? part_[Index(x, y)] : kNone; }
  bool Set(int x, int y) const { return Part(x, y) != kNone; }

  // Numbers the pixels that hang together with x, y. Returns whether they are
  // an area.
  bool Number(int x, int y, int part) {
    bool area = false;
    std::vector<std::pair<int, int>> todo{{x, y}};
    part_[Index(x, y)] = part;
    while (!todo.empty()) {
      const auto [px, py] = todo.back();
      todo.pop_back();
      area |= Set(px + 1, py) && Set(px, py + 1) && Set(px + 1, py + 1);
      for (int dir = 0; dir < 8; ++dir) {
        const int nx = px + kDx[dir], ny = py + kDy[dir];
        if (Part(nx, ny) != kUnknown) continue;
        part_[Index(nx, ny)] = part;
        todo.push_back({nx, ny});
      }
    }
    return area;
  }

  // ---- areas ----

  struct Side {
    int x, y, dir, length;
  };

  // Draws the pixels of a part and takes them out of the picture.
  void Area(int part) {
    // Edges of its pixels, the pixel to the right of them. Per corner of a
    // pixel: those that start there, 1 << direction.
    std::vector<int> starts(size_t(w_ + 1) * (h_ + 1));
    auto at = [&](int x, int y) -> int& { return starts[size_t(y) * (w_ + 1) + size_t(x)]; };
    for (int y = 0; y < h_; ++y)
      for (int x = 0; x < w_; ++x) {
        if (Part(x, y) != part) continue;
        if (Part(x, y - 1) != part) at(x, y) |= 1;
        if (Part(x + 1, y) != part) at(x + 1, y) |= 2;
        if (Part(x, y + 1) != part) at(x + 1, y + 1) |= 4;
        if (Part(x - 1, y) != part) at(x, y + 1) |= 8;
      }
    std::vector<Edge> edges;
    for (int y = 0; y <= h_; ++y)
      for (int x = 0; x <= w_; ++x)
        while (at(x, y)) {
          std::vector<Side> sides;
          int px = x, py = y, dir = 0;
          while (!(at(px, py) & (1 << dir))) ++dir;
          for (;;) {
            at(px, py) &= ~(1 << dir);
            if (sides.empty() || sides.back().dir != dir) sides.push_back({px, py, dir, 0});
            ++sides.back().length;
            px += kDx[dir];
            py += kDy[dir];
            const int next = at(px, py);
            if (!next) break;
            // Left first: pixels that touch by a corner hang together.
            dir = (dir + 3) & 3;
            while (!(next & (1 << dir))) dir = (dir + 1) & 3;
          }
          Slope(sides, edges);
        }
    for (int& p : part_)
      if (p == part) p = kNone;
    Fill(edges, out_);
  }

  // Adds an outline to edges, with slopes in place of steps.
  static void Slope(std::vector<Side>& s, std::vector<Edge>& edges) {
    if (s.size() > 1 && s.front().dir == s.back().dir) {  // it started inside a side
      s.front().x = s.back().x;
      s.front().y = s.back().y;
      s.front().length += s.back().length;
      s.pop_back();
    }
    const size_t n = s.size();
    if (n < 4) return;
    auto turn = [&](size_t i) { return (s[(i + 1) % n].dir - s[i % n].dir + 4) & 3; };  // behind side i
    // One pixel of a slope, not the end of a stroke.
    auto step = [&](size_t i) { return s[i].length == 1 && turn(i) != turn(i + n - 1); };
    std::vector<Point> points;
    for (size_t i = 0; i < n; ++i) {  // the corner between sides i and j
      const size_t j = (i + 1) % n;
      const Side &a = s[i], &b = s[j];
      const Point corner{b.x - 0.5f, b.y - 0.5f};
      if (step(i) || step(j)) {
        const float before = std::min(a.length * 0.5f, float(b.length));
        const float behind = std::min(b.length * 0.5f, float(a.length));
        points.push_back({corner.x - kDx[a.dir] * before, corner.y - kDy[a.dir] * before});
        points.push_back({corner.x + kDx[b.dir] * behind, corner.y + kDy[b.dir] * behind});
      } else {
        points.push_back(corner);
      }
    }
    for (size_t i = 0; i < points.size(); ++i) {
      const Point a = points[i], b = points[(i + 1) % points.size()];
      if (!(a == b)) edges.push_back({a, b});
    }
  }

  // ---- lines ----

  // Is the pixel joined with its neighbour in this direction? Diagonally only
  // if they are not joined round the corner.
  bool Joined(int x, int y, int dir) const {
    const int nx = x + kDx[dir], ny = y + kDy[dir];
    return Set(x, y) && Set(nx, ny) && (dir < 4 || (!Set(nx, y) && !Set(x, ny)));
  }
  int Joints(int x, int y) const {
    int n = 0;
    for (int dir = 0; dir < 8; ++dir) n += Joined(x, y, dir);
    return n;
  }

  void Lines() {
    for (int y = 0; y < h_; ++y)
      for (int x = 0; x < w_; ++x) {
        const int joints = Joints(x, y);
        if (!Set(x, y) || joints == 2) continue;
        if (!joints) {
          const float l = x - 0.5f, t = y - 0.5f;
          Polygon({{l, t}, {l + 1, t}, {l + 1, t + 1}, {l, t + 1}}, out_);
        }
        for (int dir = 0; dir < 8; ++dir) Follow(x, y, dir);
      }
    // What is left are closed lines.
    for (int y = 0; y < h_; ++y)
      for (int x = 0; x < w_; ++x)
        for (int dir = 0; dir < 8; ++dir) Follow(x, y, dir);
  }

  // Draws the line from an end or a crossing to the next one.
  void Follow(int x, int y, int dir) {
    if (!Joined(x, y, dir) || (used_[Index(x, y)] & (1 << dir))) return;
    const int x0 = x, y0 = y;
    std::vector<Point> line{{float(x), float(y)}};
    for (;;) {
      used_[Index(x, y)] |= 1 << dir;
      x += kDx[dir];
      y += kDy[dir];
      used_[Index(x, y)] |= 1 << kBack[dir];
      line.push_back({float(x), float(y)});
      if ((x == x0 && y == y0) || Joints(x, y) != 2) break;
      const int back = kBack[dir];
      for (dir = 0; dir < 8; ++dir)
        if (dir != back && Joined(x, y, dir)) break;
    }
    const bool closed = x == x0 && y == y0;
    line = Straighten(line, closed);
    const size_t n = line.size() - 1;  // segments
    // How much longer at point i: pointed corners, whole pixels at the ends.
    auto longer = [&](size_t i) {
      if (!closed && (i == 0 || i == n)) return 0.5f;
      const float angle = Angle(line[i ? i - 1 : n - 1], line[i], line[i < n ? i + 1 : 1]);
      return std::min(0.5f, 0.5f * std::tan(std::min(angle, 1.6f) / 2));
    };
    for (size_t i = 0; i < n; ++i) Segment(line[i], line[i + 1], longer(i), longer(i + 1));
  }

  // A line of pixels without its steps: straight from corner to corner where
  // it can be meant as straight, else a curve.
  static std::vector<Point> Straighten(const std::vector<Point>& line, bool closed) {
    const int n = int(line.size()) - 1;
    auto point = [&](int i) { return line[size_t(closed ? (i % n + n) % n : std::clamp(i, 0, n))]; };
    auto mean = [&](int i, int reach) {
      Point sum{};
      for (int k = -reach; k <= reach; ++k) {
        sum.x += point(i + k).x;
        sum.y += point(i + k).y;
      }
      const float count = float(2 * reach + 1);
      return Point{sum.x / count, sum.y / count};
    };
    auto bend = [&](int i) {
      if (!closed && (i < 2 || i > n - 2)) return 0.0f;
      return Angle(point(i - 3), point(i), point(i + 3));
    };
    // Corners turn by more than a small circle does.
    std::vector<int> corners;
    for (int i = closed ? 0 : 1; i < n; ++i) {
      const float here = bend(i);
      bool most = here > 1.4f;
      for (int k = 1; k <= 2 && most; ++k) most = bend(i - k) < here && bend(i + k) <= here;
      if (most) corners.push_back(i);
    }
    std::vector<Point> out;
    if (closed && corners.empty()) {  // round
      for (int i = 0; i <= n; ++i) out.push_back(mean(i, n < 24 ? 1 : 2));
      return out;
    }
    if (closed) {
      corners.push_back(corners[0] + n);
    } else {
      corners.insert(corners.begin(), 0);
      corners.push_back(n);
    }
    out.push_back(point(corners[0]));
    for (size_t k = 0; k + 1 < corners.size(); ++k) {
      const int from = corners[k], to = corners[k + 1];
      const Point a = point(from), b = point(to);
      float off = 0;
      for (int i = from + 1; i < to; ++i) off = std::max(off, Off(point(i), a, b));
      const float most = std::min(0.8f, Distance(a, b) * 0.1f);  // a few pixels are no slope but a shape
      if (off > most)
        for (int i = from + 1; i < to; ++i)
          out.push_back(to - from < 6 ? point(i) : mean(i, std::min({3, i - from, to - i})));
      out.push_back(b);
    }
    return out;
  }

  // One pixel wide, per column or row, as the lines of the game.
  void Segment(Point a, Point b, float before, float behind) {
    const float length = Distance(a, b);
    if (length == 0) return;
    const float dx = (b.x - a.x) / length, dy = (b.y - a.y) / length;
    const float half = 0.5f * std::max(std::fabs(dx), std::fabs(dy));
    const float nx = -dy * half, ny = dx * half;
    a = {a.x - dx * before, a.y - dy * before};
    b = {b.x + dx * behind, b.y + dy * behind};
    Polygon({{a.x + nx, a.y + ny}, {b.x + nx, b.y + ny}, {b.x - nx, b.y - ny}, {a.x - nx, a.y - ny}},
            out_);
  }

  const int w_, h_;
  std::vector<int> part_;  // per pixel: 0 not set, else the number of its part
  std::vector<int> used_;  // per pixel: directions already followed, 1 << direction
  std::vector<float>& out_;
};

// ---- letters from a font of Windows ----

struct Box {
  float left = 1e9f, top = 1e9f, right = -1e9f, bottom = -1e9f;
  void Add(Point p) {
    left = std::min(left, p.x);
    right = std::max(right, p.x);
    top = std::min(top, p.y);
    bottom = std::max(bottom, p.y);
  }
};

// A device context with the font, nullptr if Windows does not have it.
HDC FontDc() {
  static const HDC dc = []() -> HDC {
    const std::string& name = shim::config.font;
    if (name.empty()) return nullptr;
    HDC hdc = CreateCompatibleDC(nullptr);
    HFONT font = CreateFontA(-512, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS,
                             CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH, name.c_str());
    SelectObject(hdc, font);
    char got[LF_FACESIZE] = "";
    GetTextFaceA(hdc, sizeof(got), got);
    if (_stricmp(got, name.c_str()) == 0) {
      LOG("glyph: letters in %s", got);
      return hdc;
    }
    LOG("glyph: no font '%s' in Windows, letters stay the game's", name.c_str());
    DeleteDC(hdc);
    DeleteObject(font);
    return nullptr;
  }();
  return dc;
}

// The outline of a letter, y up.
std::vector<Edge> Outline(HDC dc, wchar_t letter) {
  std::vector<Edge> edges;
  const MAT2 plain{{0, 1}, {0, 0}, {0, 0}, {0, 1}};
  GLYPHMETRICS metrics;
  const DWORD size = GetGlyphOutlineW(dc, letter, GGO_NATIVE | GGO_UNHINTED, &metrics, 0, nullptr, &plain);
  if (size == GDI_ERROR || size == 0) return edges;
  std::vector<uint8_t> data(size);
  if (GetGlyphOutlineW(dc, letter, GGO_NATIVE | GGO_UNHINTED, &metrics, size, data.data(), &plain) == GDI_ERROR)
    return edges;
  auto point = [](const POINTFX& p) {
    return Point{p.x.value + p.x.fract / 65536.0f, p.y.value + p.y.fract / 65536.0f};
  };
  for (const uint8_t* at = data.data(); at < data.data() + size;) {
    const auto& contour = *reinterpret_cast<const TTPOLYGONHEADER*>(at);
    const uint8_t* const end = at + contour.cb;
    const Point start = point(contour.pfxStart);
    Point from = start;
    auto line = [&](Point to) {
      if (!(from == to)) edges.push_back({from, to});
      from = to;
    };
    for (at += sizeof(TTPOLYGONHEADER); at < end;) {
      const auto& curve = *reinterpret_cast<const TTPOLYCURVE*>(at);
      for (int i = 0; i < curve.cpfx; ++i) {
        const Point p = point(curve.apfx[i]);
        if (curve.wType == TT_PRIM_LINE) {
          line(p);
        } else {  // quadratic: control points, between them the curve goes through their middle
          if (i + 1 >= curve.cpfx) break;
          Point to = point(curve.apfx[i + 1]);
          if (i + 2 < curve.cpfx) to = {(p.x + to.x) / 2, (p.y + to.y) / 2};
          const Point a = from;
          for (int k = 1; k <= 5; ++k) {
            const float t = k / 5.0f, u = 1 - t;
            line({u * u * a.x + 2 * u * t * p.x + t * t * to.x, u * u * a.y + 2 * u * t * p.y + t * t * to.y});
          }
        }
      }
      at += sizeof(TTPOLYCURVE) + (curve.cpfx - 1) * sizeof(POINTFX);
    }
    line(start);
    at = end;
  }
  return edges;
}

}  // namespace

const std::vector<float>* Letter(const uint8_t* font, uint8_t letter, unsigned codePage) {
  static std::map<std::pair<const uint8_t*, uint8_t>, std::vector<float>> cache;
  const auto found = cache.find({font, letter});
  if (found != cache.end()) return found->second.empty() ? nullptr : &found->second;
  std::vector<float>& out = cache[{font, letter}];
  HDC dc = FontDc();
  wchar_t wide = 0;
  if (!dc || MultiByteToWideChar(codePage, 0, reinterpret_cast<const char*>(&letter), 1, &wide, 1) != 1) return nullptr;
  // Not the signs and frames of the code page: the game may have its own there.
  if (wide <= ' ' || wide == 0x7F || (wide > 0x7F && !IsCharAlphaW(wide))) return nullptr;
  // H says how large the letters are in both.
  Box game, windows;
  const int h = reinterpret_cast<const uint16_t*>(font)[2];
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < 8; ++x)
      if ((font[6 + 'H' * h + y] >> x) & 1) {
        game.Add({x - 0.5f, y - 0.5f});
        game.Add({x + 0.5f, y + 0.5f});
      }
  for (const Edge& e : Outline(dc, L'H')) windows.Add(e.a);
  if (game.right <= game.left || windows.right <= windows.left) return nullptr;
  const float sx = (game.right - game.left) / (windows.right - windows.left);
  const float sy = (game.bottom - game.top) / (windows.bottom - windows.top);
  std::vector<Edge> edges = Outline(dc, wide);
  for (Edge& e : edges)
    for (Point* p : {&e.a, &e.b})
      *p = {game.left + (p->x - windows.left) * sx, game.bottom - (p->y - windows.top) * sy};
  Fill(edges, out);
  return out.empty() ? nullptr : &out;
}

const std::vector<float>& Triangles(const uint8_t* bits, int stride, int w, int h) {
  static std::unordered_map<uint64_t, std::vector<float>> cache;
  uint64_t key = 14695981039346656037u;  // FNV-1a
  auto add = [&](uint32_t v) { key = (key ^ v) * 1099511628211u; };
  add(uint32_t(w));
  add(uint32_t(h));
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; x += 8) {
      uint32_t byte = bits[y * stride + x / 8];
      if (w - x < 8) byte &= (1u << (w - x)) - 1;
      add(byte);
    }
  const auto found = cache.find(key);
  if (found != cache.end()) return found->second;
  if (cache.size() > 4000) cache.clear();
  std::vector<float>& out = cache[key];
  Builder(bits, stride, w, h, out).Run();
  return out;
}

}  // namespace glyph
