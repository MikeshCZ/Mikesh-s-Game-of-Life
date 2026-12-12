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

  CreateBuffer (main, 1 << 16);
  CreateBuffer (lod, 1 << 12);
  return true;
}

void
CellRenderer::Unload ()
{
  DestroyBuffer (main);
  DestroyBuffer (lod);
  if (shader.id)
    UnloadShader (shader);
  shader = {};
}

void
CellRenderer::DestroyBuffer (InstanceBuffer &buffer)
{
  if (buffer.vbo)
    rlUnloadVertexBuffer (buffer.vbo);
  if (buffer.ebo)
    rlUnloadVertexBuffer (buffer.ebo);
  if (buffer.vao)
    rlUnloadVertexArray (buffer.vao);
  buffer = {};
}

void
CellRenderer::CreateBuffer (InstanceBuffer &buffer, size_t faces)
{
  if (!buffer.vao)
    {
      buffer.vao = rlLoadVertexArray ();
    }
  if (buffer.vbo)
    {
      rlUnloadVertexBuffer (buffer.vbo);
    }
  buffer.capacity = faces;

  rlEnableVertexArray (buffer.vao);
  buffer.vbo = rlLoadVertexBuffer (
      nullptr, static_cast<int> (buffer.capacity * sizeof (FaceInstance)),
      true);
  if (!buffer.ebo)
    {
      // Recorded in the vertex array: two triangles sharing 2 of the 4
      // corners, so only 4 vertices per face run through the vertex shader
      static const unsigned short quad[6] = { 0, 1, 2, 0, 2, 3 };
      buffer.ebo = rlLoadVertexBufferElement (quad, sizeof (quad), false);
    }
  rlEnableVertexAttribute (AttributeCell);
  rlSetVertexAttributeDivisor (AttributeCell, 1);
  rlEnableVertexAttribute (AttributeState);
  rlSetVertexAttributeDivisor (AttributeState, 1);
  BindRange (buffer, 0);
  rlDisableVertexArray ();
  rlDisableVertexBuffer ();
}

void
CellRenderer::BindRange (const InstanceBuffer &buffer, size_t first)
{
  // OpenGL 4.1 has no "base instance", so the attribute pointers move to
  // the first face of the range instead. Unsigned bytes, read as floats.
  const int stride = sizeof (FaceInstance);
  const int offset = static_cast<int> (first * sizeof (FaceInstance));
  rlEnableVertexBuffer (buffer.vbo);
  rlSetVertexAttribute (AttributeCell, 4, RL_UNSIGNED_BYTE, false, stride,
                        offset);
  rlSetVertexAttribute (AttributeState, 4, RL_UNSIGNED_BYTE, false, stride,
                        offset + 4);
}

void
CellRenderer::SetGrid (int size, int height, float worldSize, Vector3 origin)
{
  gridSize = size;
  gridHeight = height;
  cellSize = worldSize / static_cast<float> (size);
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
CellRenderer::UploadBuffer (InstanceBuffer &buffer, const FaceList &faces)
{
  buffer.count = faces.Size ();
  for (int i = 0; i < 7; i++)
    buffer.offsets[i] = faces.offsets[i];
  if (buffer.count == 0)
    {
      return;
    }
  if (buffer.count > buffer.capacity)
    {
      CreateBuffer (buffer, std::max (buffer.count + buffer.count / 2,
                                      buffer.capacity * 2));
    }
  rlUpdateVertexBuffer (buffer.vbo, faces.faces.data (),
                        static_cast<int> (buffer.count * sizeof (FaceInstance)),
                        0);
}

void
CellRenderer::Upload (const FaceList &faces)
{
  UploadBuffer (main, faces);
}

void
CellRenderer::UploadLod (const FaceList &faces, int factor)
{
  lodFactor = std::max (1, factor);
  UploadBuffer (lod, faces);
}

void
CellRenderer::Draw (Vector3 cameraPosition, const CellRenderParams &params,
                    bool useLod)
{
  useLod = useLod && lodFactor > 1 && lod.count > 0;
  const InstanceBuffer &buffer = useLod ? lod : main;
  const float drawCellSize = useLod ? cellSize * lodFactor : cellSize;
  if (buffer.count == 0 || !shader.id)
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
  rlSetUniform (locCellSize, &drawCellSize, RL_SHADER_UNIFORM_FLOAT, 1);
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

  // Faces are grouped by direction. Seen from outside the grid's extent on
  // an axis, only one of the two directions of that axis can face the
  // camera, the other group is skipped entirely (about half of the faces).
  const float extent[3] = { cellSize * gridSize, cellSize * gridHeight,
                            cellSize * gridSize };
  const float camera[3] = { cameraPosition.x, cameraPosition.y,
                            cameraPosition.z };
  const float low[3] = { gridOrigin.x, gridOrigin.y, gridOrigin.z };
  rlEnableVertexArray (buffer.vao);
  for (int d = 0; d < 6; d++)
    {
      size_t first = buffer.offsets[d];
      size_t count = buffer.offsets[d + 1] - first;
      if (count == 0)
        continue;
      const int axis = d / 2;
      const bool positive = (d % 2) == 0;
      bool visible = xray
                     || (positive ? camera[axis] > low[axis]
                                  : camera[axis] < low[axis] + extent[axis]);
      if (!visible)
        continue;
      BindRange (buffer, first);
      rlDrawVertexArrayElementsInstanced (0, 6, nullptr,
                                          static_cast<int> (count));
    }
  rlDisableVertexArray ();
  rlDisableVertexBuffer ();
  rlDisableShader ();

  if (xray)
    {
      rlSetBlendMode (RL_BLEND_ALPHA);
      rlEnableDepthMask ();
      rlEnableBackfaceCulling ();
    }
}
