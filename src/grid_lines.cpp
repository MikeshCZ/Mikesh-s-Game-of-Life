#include "grid_lines.hpp"
#include <rlgl.h>

namespace
{
// Linear color of the lines (the cyan of the lab)
const Vector3 LineColor{ 0.10f, 0.55f, 0.75f };
}

bool
GridLines::Load (const char *vertexShaderPath, const char *fragmentShaderPath)
{
  shader = LoadShader (vertexShaderPath, fragmentShaderPath);
  if (!IsShaderValid (shader))
    return false;
  locColor = GetShaderLocation (shader, "color");
  locOpacity = GetShaderLocation (shader, "opacity");
  locLineWidth = GetShaderLocation (shader, "lineWidth");
  return true;
}

void
GridLines::Unload ()
{
  if (shader.id)
    UnloadShader (shader);
  shader = {};
}

void
GridLines::SetStyle (float newOpacity, float newWidth)
{
  opacity = newOpacity;
  width = newWidth;
}

void
GridLines::DrawPlane (int axis, float coord, Vector3 origin, float cellSize,
                      const int cells[3]) const
{
  if (!Visible () || !IsShaderValid (shader))
    return;
  // The two axes inside the plane
  const int u = axis == 0 ? 1 : 0;
  const int v = axis == 2 ? 1 : 2;
  const float base[3] = { origin.x, origin.y, origin.z };
  auto corner = [&] (float cu, float cv) {
    float p[3];
    p[axis] = coord;
    p[u] = base[u] + cu * cellSize;
    p[v] = base[v] + cv * cellSize;
    rlTexCoord2f (cu, cv);
    rlVertex3f (p[0], p[1], p[2]);
  };

  rlDrawRenderBatchActive ();
  rlDisableBackfaceCulling ();
  rlDisableDepthMask ();
  BeginShaderMode (shader);
  SetShaderValue (shader, locColor, &LineColor, SHADER_UNIFORM_VEC3);
  SetShaderValue (shader, locOpacity, &opacity, SHADER_UNIFORM_FLOAT);
  SetShaderValue (shader, locLineWidth, &width, SHADER_UNIFORM_FLOAT);
  BeginBlendMode (BLEND_ALPHA);
  rlBegin (RL_QUADS);
  rlColor4ub (255, 255, 255, 255);
  const float cu = static_cast<float> (cells[u]);
  const float cv = static_cast<float> (cells[v]);
  corner (0.0f, 0.0f);
  corner (cu, 0.0f);
  corner (cu, cv);
  corner (0.0f, cv);
  rlEnd ();
  EndBlendMode ();
  EndShaderMode ();
  rlEnableDepthMask ();
  rlEnableBackfaceCulling ();
}
