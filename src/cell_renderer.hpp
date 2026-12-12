#pragma once
#include "automaton.hpp"
#include <raylib.h>
#include <vector>

// Per-frame look of the cells
struct CellRenderParams
{
  float cellScale = 1.0f;                   // 1 = cells touch, < 1 = gaps
  Vector3 lightDirection{ -0.4f, -1.0f, -0.3f };
  Color fogColor{ 8, 10, 16, 255 };
  float fogDensity = 0.004f;
};

// Draws the visible cell faces with GPU instancing: every face is a single
// 32 bit instance (see PackedFace) expanded to a quad in the vertex shader.
class CellRenderer
{
public:
  bool Load (const char *vertexShaderPath, const char *fragmentShaderPath);
  void Unload ();

  // Grid of gridSize^3 cells occupying a cube of worldSize with its minimum
  // corner at origin
  void SetGrid (int gridSize, float worldSize, Vector3 origin);
  // Colors for the states of the current rule
  void SetPalette (int states);

  void Upload (const std::vector<PackedFace> &faces);
  // Must be called between BeginMode3D and EndMode3D
  void Draw (Vector3 cameraPosition, const CellRenderParams &params);

  size_t FaceCount () const { return count; }

private:
  void CreateBuffer (size_t faces);

  Shader shader{};
  unsigned int vao = 0;
  unsigned int vbo = 0;
  size_t capacity = 0; // in faces
  size_t count = 0;

  float cellSize = 1.0f;
  Vector3 gridOrigin{ 0, 0, 0 };
  std::vector<Vector3> palette;
  std::vector<float> glow;

  int locMvp = -1;
  int locGridOrigin = -1;
  int locCellSize = -1;
  int locCellScale = -1;
  int locPalette = -1;
  int locGlow = -1;
  int locCameraPos = -1;
  int locLightDir = -1;
  int locFogColor = -1;
  int locFogDensity = -1;
};
