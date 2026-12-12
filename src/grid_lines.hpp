#pragma once
#include <raylib.h>

// Lines along the cell borders on a plane of the grid: the back walls of the
// cube, the layer of the 2D game, the section plane. Drawn as one quad per
// plane, the lines come from the shader (grid.vs / grid.fs).
class GridLines
{
public:
  bool Load (const char *vertexShaderPath, const char *fragmentShaderPath);
  void Unload ();

  // Look of the lines: opacity 0..1, width in pixels
  void SetStyle (float opacity, float width);
  bool Visible () const { return opacity > 0.0f; }

  // Plane with the normal along axis (0 = x, 1 = y, 2 = z) at the world
  // coordinate coord, covering the grid that starts at origin with cells
  // cells (x, y, z) of size cellSize. Between BeginMode3D and EndMode3D.
  void DrawPlane (int axis, float coord, Vector3 origin, float cellSize,
                  const int cells[3]) const;

private:
  Shader shader{};
  int locColor = -1;
  int locOpacity = -1;
  int locLineWidth = -1;
  float opacity = 0.0f;
  float width = 1.0f;
};
