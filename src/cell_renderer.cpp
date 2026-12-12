#include "cell_renderer.hpp"
#include <algorithm>
#include <cmath>
#include <raymath.h>
#include <rlgl.h>

namespace
{
// Must match the layout(location) of the instance attributes in cells.vs.
// Chosen above raylib's default attribute locations (0..9).
constexpr int AttributeCell = 10;  // x, y, z, face
constexpr int AttributeState = 11; // state, previous state, ambient occl.

Vector3
Mix (Vector3 a, Vector3 b, float t)
{
  return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
           a.z + (b.z - a.z) * t };
}

// The palette is designed in sRGB, the shader works in linear light
Vector3
ToLinear (Vector3 c)
{
  return { std::pow (c.x, 2.2f), std::pow (c.y, 2.2f), std::pow (c.z, 2.2f) };
}
}

bool
CellRenderer::Load (const char *vertexShaderPath,
                    const char *fragmentShaderPath)
{
  shader = LoadShader (vertexShaderPath, fragmentShaderPath);
  if (!IsShaderValid (shader))
    {
      return false;
    }
  locMvp = GetShaderLocation (shader, "mvp");
  locGridOrigin = GetShaderLocation (shader, "gridOrigin");
  locCellSize = GetShaderLocation (shader, "cellSize");
  locCellScale = GetShaderLocation (shader, "cellScale");
  locTransition = GetShaderLocation (shader, "transition");
  locPalette = GetShaderLocation (shader, "palette");
  locGlow = GetShaderLocation (shader, "glow");
  locCameraPos = GetShaderLocation (shader, "cameraPos");
  locLightDir = GetShaderLocation (shader, "lightDir");
  locFogColor = GetShaderLocation (shader, "fogColor");
  locFogDensity = GetShaderLocation (shader, "fogDensity");
  locXray = GetShaderLocation (shader, "xray");
  locTime = GetShaderLocation (shader, "time");
  locSectionAxis = GetShaderLocation (shader, "sectionAxis");
  locSectionPlanes = GetShaderLocation (shader, "sectionPlanes");

  vao = rlLoadVertexArray ();
  CreateBuffer (1 << 16);
  return true;
}

void
CellRenderer::Unload ()
{
  if (vbo)
    rlUnloadVertexBuffer (vbo);
  if (vao)
    rlUnloadVertexArray (vao);
  if (shader.id)
    UnloadShader (shader);
  vbo = vao = 0;
  shader = {};
}

void
CellRenderer::CreateBuffer (size_t faces)
{
  if (vbo)
    {
      rlUnloadVertexBuffer (vbo);
    }
  capacity = faces;

  const int stride = sizeof (FaceInstance);
  rlEnableVertexArray (vao);
  vbo = rlLoadVertexBuffer (nullptr, static_cast<int> (capacity * stride),
                            true);
  // Unsigned bytes, read as floats 0..255 in the shader
  rlSetVertexAttribute (AttributeCell, 4, RL_UNSIGNED_BYTE, false, stride, 0);
  rlEnableVertexAttribute (AttributeCell);
  rlSetVertexAttributeDivisor (AttributeCell, 1);
  rlSetVertexAttribute (AttributeState, 4, RL_UNSIGNED_BYTE, false, stride,
                        4);
  rlEnableVertexAttribute (AttributeState);
  rlSetVertexAttributeDivisor (AttributeState, 1);
  rlDisableVertexArray ();
  rlDisableVertexBuffer ();
}

void
CellRenderer::SetGrid (int gridSize, float worldSize, Vector3 origin)
{
  cellSize = worldSize / static_cast<float> (gridSize);
  gridOrigin = origin;
}

void
CellRenderer::SetPalette (int states)
{
  palette.assign (Rule::MaxStates, Vector3{ 0, 0, 0 });
  glow.assign (Rule::MaxStates, 0.0f);

  // Alive cells: bright cyan. Dying cells fade orange -> magenta -> deep blue
  const Vector3 alive{ 0.36f, 0.93f, 1.00f };
  const Vector3 warm{ 1.00f, 0.56f, 0.18f };
  const Vector3 hot{ 0.97f, 0.20f, 0.62f };
  const Vector3 cold{ 0.28f, 0.20f, 0.85f };

  palette[1] = ToLinear (alive);
  glow[1] = 1.0f;
  int dying = states - 2;
  for (int i = 0; i < dying; i++)
    {
      float t = dying > 1 ? static_cast<float> (i) / (dying - 1) : 0.0f;
      Vector3 c = t < 0.5f ? Mix (warm, hot, t * 2.0f)
                           : Mix (hot, cold, (t - 0.5f) * 2.0f);
      palette[2 + i] = ToLinear (c);
      glow[2 + i] = 0.8f - 0.6f * t;
    }
}

void
CellRenderer::Upload (const std::vector<FaceInstance> &faces)
{
  count = faces.size ();
  if (count == 0)
    {
      return;
    }
  if (count > capacity)
    {
      CreateBuffer (std::max (count + count / 2, capacity * 2));
    }
  rlUpdateVertexBuffer (vbo, faces.data (),
                        static_cast<int> (count * sizeof (FaceInstance)), 0);
}

void
CellRenderer::Draw (Vector3 cameraPosition, const CellRenderParams &params)
{
  if (count == 0 || !shader.id)
    {
      return;
    }

  // Flush whatever raylib batched so far, it uses the same GL state
  rlDrawRenderBatchActive ();

  Matrix mvp = MatrixMultiply (rlGetMatrixModelview (),
                               rlGetMatrixProjection ());
  Vector3 lightDir = Vector3Normalize (params.lightDirection);
  Vector3 fog = ToLinear ({ params.fogColor.r / 255.0f,
                            params.fogColor.g / 255.0f,
                            params.fogColor.b / 255.0f });
  float sectionPlanes[2] = { params.sectionLow, params.sectionHigh };

  // Set the blend state before enabling the shader: changing the blend mode
  // flushes raylib's batch, which unbinds any active shader program
  const bool xray = params.xray > 0.0f;
  if (xray)
    {
      // Additive glow: no sorting needed, back faces visible, depth is
      // tested against the environment but not written
      rlSetBlendMode (RL_BLEND_ADDITIVE);
      rlDisableBackfaceCulling ();
      rlDisableDepthMask ();
    }

  rlEnableShader (shader.id);
  rlSetUniformMatrix (locMvp, mvp);
  rlSetUniform (locGridOrigin, &gridOrigin, RL_SHADER_UNIFORM_VEC3, 1);
  rlSetUniform (locCellSize, &cellSize, RL_SHADER_UNIFORM_FLOAT, 1);
  rlSetUniform (locCellScale, &params.cellScale, RL_SHADER_UNIFORM_FLOAT, 1);
  rlSetUniform (locTransition, &params.transition, RL_SHADER_UNIFORM_FLOAT,
                1);
  rlSetUniform (locPalette, palette.data (), RL_SHADER_UNIFORM_VEC3,
                static_cast<int> (palette.size ()));
  rlSetUniform (locGlow, glow.data (), RL_SHADER_UNIFORM_FLOAT,
                static_cast<int> (glow.size ()));
  rlSetUniform (locCameraPos, &cameraPosition, RL_SHADER_UNIFORM_VEC3, 1);
  rlSetUniform (locLightDir, &lightDir, RL_SHADER_UNIFORM_VEC3, 1);
  rlSetUniform (locFogColor, &fog, RL_SHADER_UNIFORM_VEC3, 1);
  rlSetUniform (locFogDensity, &params.fogDensity, RL_SHADER_UNIFORM_FLOAT, 1);
  rlSetUniform (locXray, &params.xray, RL_SHADER_UNIFORM_FLOAT, 1);
  rlSetUniform (locTime, &params.time, RL_SHADER_UNIFORM_FLOAT, 1);
  rlSetUniform (locSectionAxis, &params.sectionAxis, RL_SHADER_UNIFORM_INT, 1);
  rlSetUniform (locSectionPlanes, sectionPlanes, RL_SHADER_UNIFORM_VEC2, 1);

  rlEnableVertexArray (vao);
  rlDrawVertexArrayInstanced (0, 6, static_cast<int> (count));
  rlDisableVertexArray ();
  rlDisableShader ();

  if (xray)
    {
      rlSetBlendMode (RL_BLEND_ALPHA);
      rlEnableDepthMask ();
      rlEnableBackfaceCulling ();
    }
}
