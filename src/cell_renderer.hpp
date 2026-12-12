#pragma once
#include "automaton.hpp"
#include <raylib.h>
#include <vector>

// Per-frame look of the cells
struct CellRenderParams
{
  float cellScale = 1.0f;  // 1 = cells touch, < 1 = gaps
  float transition = 1.0f; // progress of the generation transition (0..1)
  float xray = 0.0f;       // 0 = solid cells, > 0 = see-through glow
  Vector3 lightDirection{ -0.45f, -1.0f, -0.3f };
  Color fogColor{ 6, 8, 13, 255 };
  float fogDensity = 0.006f;
  float time = 0.0f;
  // Faces lying on the section planes glow (axis -1 = no section)
  int sectionAxis = -1;
  float sectionLow = -1e9f;  // world coordinate of the lower cut plane
  float sectionHigh = 1e9f;  // world coordinate of the upper cut plane
};

// Draws the visible cell faces with GPU instancing: every face is one
// 8 byte instance (see FaceInstance) expanded to an indexed quad (4 vertices)
// in the vertex shader.
// Outputs linear HDR color for the post processing.
class CellRenderer
{
public:
  bool Load (const char *vertexShaderPath, const char *fragmentShaderPath);
  void Unload ();

  // Grid of gridSize x height x gridSize cells; gridSize cells span
  // worldSize, the minimum corner is at origin
  void SetGrid (int gridSize, int height, float worldSize, Vector3 origin);
  float CellSize () const { return cellSize; }
  Vector3 GridOrigin () const { return gridOrigin; }
  // Colors for the states of the current rule
  void SetPalette (int states);
  // Linear base color and emission strength per state
  const std::vector<Vector3> &Palette () const { return palette; }
  const std::vector<float> &Glow () const { return glow; }

  // Faces of the full grid and (optionally) a coarse level of detail where
  // one cell covers lodFactor^3 cells
  void Upload (const FaceList &faces);
  void UploadLod (const FaceList &faces, int lodFactor);
  // Must be called between BeginMode3D and EndMode3D. useLod draws the
  // coarse faces (when there are any).
  void Draw (Vector3 cameraPosition, const CellRenderParams &params,
             bool useLod = false);

  size_t FaceCount () const { return main.count; }

private:
  // GPU copy of a FaceList
  struct InstanceBuffer
  {
    unsigned int vao = 0;
    unsigned int vbo = 0;
    unsigned int ebo = 0; // the 6 indices of one quad
    size_t capacity = 0; // in faces
    size_t count = 0;
    size_t offsets[7] = {};
  };
  static void CreateBuffer (InstanceBuffer &buffer, size_t faces);
  static void UploadBuffer (InstanceBuffer &buffer, const FaceList &faces);
  static void DestroyBuffer (InstanceBuffer &buffer);
  // Point the instance attributes at the faces starting at `first`
  static void BindRange (const InstanceBuffer &buffer, size_t first);

  Shader shader{};
  InstanceBuffer main;
  InstanceBuffer lod;
  int lodFactor = 1;
  int gridSize = 1;
  int gridHeight = 1;

  float cellSize = 1.0f;
  Vector3 gridOrigin{ 0, 0, 0 };
  std::vector<Vector3> palette;
  std::vector<float> glow;

  int locMvp = -1;
  int locGridOrigin = -1;
  int locCellSize = -1;
  int locCellScale = -1;
  int locTransition = -1;
  int locPalette = -1;
  int locGlow = -1;
  int locCameraPos = -1;
  int locLightDir = -1;
  int locFogColor = -1;
  int locFogDensity = -1;
  int locXray = -1;
  int locTime = -1;
  int locSectionAxis = -1;
  int locSectionPlanes = -1;
};
