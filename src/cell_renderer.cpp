#include "cell_renderer.hpp"
#include <algorithm>
#include <raymath.h>
#include <rlgl.h>

namespace
{
// Must match the layout(location) of instanceData in cells.vs. Chosen above
// raylib's default attribute locations (0..9).
constexpr int InstanceAttribute = 10;

Vector3
Mix (Vector3 a, Vector3 b, float t)
{
  return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
           a.z + (b.z - a.z) * t };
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
  locPalette = GetShaderLocation (shader, "palette");
  locGlow = GetShaderLocation (shader, "glow");
  locCameraPos = GetShaderLocation (shader, "cameraPos");
  locLightDir = GetShaderLocation (shader, "lightDir");
  locFogColor = GetShaderLocation (shader, "fogColor");
  locFogDensity = GetShaderLocation (shader, "fogDensity");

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

  rlEnableVertexArray (vao);
  vbo = rlLoadVertexBuffer (nullptr,
                            static_cast<int> (capacity * sizeof (PackedFace)),
                            true);
  // 4 unsigned bytes, read as floats 0..255 in the shader
  rlSetVertexAttribute (InstanceAttribute, 4, RL_UNSIGNED_BYTE, false,
                        sizeof (PackedFace), 0);
  rlEnableVertexAttribute (InstanceAttribute);
  rlSetVertexAttributeDivisor (InstanceAttribute, 1);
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
  const Vector3 alive{ 0.30f, 0.92f, 1.00f };
  const Vector3 warm{ 1.00f, 0.55f, 0.16f };
  const Vector3 hot{ 0.95f, 0.18f, 0.62f };
  const Vector3 cold{ 0.20f, 0.14f, 0.70f };

  palette[1] = alive;
  glow[1] = 1.0f;
  int dying = states - 2;
  for (int i = 0; i < dying; i++)
    {
      float t = dying > 1 ? static_cast<float> (i) / (dying - 1) : 0.0f;
      palette[2 + i] = t < 0.5f ? Mix (warm, hot, t * 2.0f)
                                : Mix (hot, cold, (t - 0.5f) * 2.0f);
      glow[2 + i] = 0.85f - 0.65f * t;
    }
}

void
CellRenderer::Upload (const std::vector<PackedFace> &faces)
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
                        static_cast<int> (count * sizeof (PackedFace)), 0);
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
  Vector3 fog{ params.fogColor.r / 255.0f, params.fogColor.g / 255.0f,
               params.fogColor.b / 255.0f };

  rlEnableShader (shader.id);
  rlSetUniformMatrix (locMvp, mvp);
  rlSetUniform (locGridOrigin, &gridOrigin, RL_SHADER_UNIFORM_VEC3, 1);
  rlSetUniform (locCellSize, &cellSize, RL_SHADER_UNIFORM_FLOAT, 1);
  rlSetUniform (locCellScale, &params.cellScale, RL_SHADER_UNIFORM_FLOAT, 1);
  rlSetUniform (locPalette, palette.data (), RL_SHADER_UNIFORM_VEC3,
                static_cast<int> (palette.size ()));
  rlSetUniform (locGlow, glow.data (), RL_SHADER_UNIFORM_FLOAT,
                static_cast<int> (glow.size ()));
  rlSetUniform (locCameraPos, &cameraPosition, RL_SHADER_UNIFORM_VEC3, 1);
  rlSetUniform (locLightDir, &lightDir, RL_SHADER_UNIFORM_VEC3, 1);
  rlSetUniform (locFogColor, &fog, RL_SHADER_UNIFORM_VEC3, 1);
  rlSetUniform (locFogDensity, &params.fogDensity, RL_SHADER_UNIFORM_FLOAT, 1);

  rlEnableVertexArray (vao);
  rlDrawVertexArrayInstanced (0, 6, static_cast<int> (count));
  rlDisableVertexArray ();
  rlDisableShader ();
}
