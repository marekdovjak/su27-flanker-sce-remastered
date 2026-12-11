#pragma once
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

// The game's 3D models (FUN_0044e65c) and better ones in their place (phase 11).
//
// A model of the game is drawn with a matrix and an origin relative to the
// camera (camera + 0x24). An aircraft is a tree of models; its root is called
// from 0x41319C / 0x4131DF, the parts from FUN_0044dc90. In the high-res modes
// a root that has a replacement in game\models\<name>\ (replace.ini, an OBJ with
// its MTL and BMP textures) is drawn by gl_present instead, at the same place in
// the order of drawing; of the game's one only its shadow is kept.
//
// [Debug] TraceModels=1 logs what is drawn and writes each model's vertices to
// game\models\dump\.
namespace models {

void Init();

struct Image {
  int w = 0, h = 0;
  std::vector<uint32_t> rgba;  // first row: the bottom one (t = 0)
};
struct Mesh {
  std::string name;
  // x y z, normal x y z, u v for each corner of each triangle; in the game's
  // units and axes of the model it replaces
  std::vector<float> vertices;
  struct Part {
    uint32_t first, count;  // corners
    int image;              // in images, -1: none
    float colour[3];
    float alpha;            // below 1: seen through (the canopy)
  };
  std::vector<Part> parts;
  std::vector<Image> images;
};
// nullptr if there is none with that number.
const Mesh* GetMesh(int index);
int MeshCount();

}  // namespace models
