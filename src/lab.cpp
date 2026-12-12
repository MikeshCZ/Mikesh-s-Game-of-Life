#include "lab.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <tuple>
#include <type_traits>
#include <raymath.h>
#include <rlgl.h>

namespace
{
// Material ids, stored in the alpha channel of the vertex color (lab.fs)
enum MaterialId : unsigned char
{
  MatFloor = 1,
  MatWall = 2,
  MatMetal = 3,
  MatEmissive = 4,       // light strips
  MatEmissiveStrong = 5, // light panels, beacons
  MatCeiling = 6,
  MatPedestal = 7,
  MatScreen = 8,
  MatBackPlate = 9 // behind the cells of the 2D game: matte
};

Color
Mat (unsigned char r, unsigned char g, unsigned char b, MaterialId id)
{
  return { r, g, b, static_cast<unsigned char> (id) };
}

// Hall layout (world units)
constexpr float HallHalf = 95.0f;
constexpr float CeilingHeight = 72.0f;
constexpr float PillarDepth = 2.4f; // how far the wall pillars stick out

// Collects triangles and turns them into a raylib mesh
struct MeshBuilder
{
  std::vector<float> positions;
  std::vector<float> normals;
  std::vector<float> texcoords;
  std::vector<unsigned char> colors;

  void Vertex (Vector3 p, Vector3 n, Color c)
  {
    positions.insert (positions.end (), { p.x, p.y, p.z });
    normals.insert (normals.end (), { n.x, n.y, n.z });
    texcoords.insert (texcoords.end (), { p.x + p.z, p.y });
    colors.insert (colors.end (), { c.r, c.g, c.b, c.a });
  }

  // Quad a-b-c-d, wound so that its front side faces `facing`. Quads on
  // the outer surface of the hall facing out (backs of pillars, tops of the
  // ceiling beams, ...) are left out: nothing sees them from inside, and a
  // zoomed out orthographic view looking in from outside must not either.
  void Quad (Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector3 facing,
             Color col)
  {
    {
      const Vector3 m = Vector3Scale (
          Vector3Add (Vector3Add (a, b), Vector3Add (c, d)), 0.25f);
      const float eps = 1e-3f;
      if ((facing.x > 0.5f && m.x >= HallHalf - eps)
          || (facing.x < -0.5f && m.x <= -HallHalf + eps)
          || (facing.z > 0.5f && m.z >= HallHalf - eps)
          || (facing.z < -0.5f && m.z <= -HallHalf + eps)
          || (facing.y > 0.5f && m.y >= CeilingHeight - eps)
          || (facing.y < -0.5f && m.y <= eps))
        return;
    }
    Vector3 n = Vector3CrossProduct (Vector3Subtract (b, a),
                                     Vector3Subtract (c, a));
    if (Vector3DotProduct (n, facing) < 0.0f)
      {
        std::swap (b, d);
      }
    Vector3 nn = Vector3Normalize (facing);
    Vertex (a, nn, col);
    Vertex (b, nn, col);
    Vertex (c, nn, col);
    Vertex (a, nn, col);
    Vertex (c, nn, col);
    Vertex (d, nn, col);
  }

  void Box (Vector3 mn, Vector3 mx, Color col)
  {
    Vector3 p000{ mn.x, mn.y, mn.z }, p100{ mx.x, mn.y, mn.z };
    Vector3 p010{ mn.x, mx.y, mn.z }, p110{ mx.x, mx.y, mn.z };
    Vector3 p001{ mn.x, mn.y, mx.z }, p101{ mx.x, mn.y, mx.z };
    Vector3 p011{ mn.x, mx.y, mx.z }, p111{ mx.x, mx.y, mx.z };
    Quad (p100, p110, p111, p101, { 1, 0, 0 }, col);
    Quad (p000, p001, p011, p010, { -1, 0, 0 }, col);
    Quad (p010, p011, p111, p110, { 0, 1, 0 }, col);
    Quad (p000, p100, p101, p001, { 0, -1, 0 }, col);
    Quad (p001, p101, p111, p011, { 0, 0, 1 }, col);
    Quad (p000, p010, p110, p100, { 0, 0, -1 }, col);
  }

  // Box given by its center and half size
  void BoxC (Vector3 c, Vector3 h, Color col)
  {
    Box ({ c.x - h.x, c.y - h.y, c.z - h.z }, { c.x + h.x, c.y + h.y, c.z + h.z },
         col);
  }

  // Vertical cylinder with smooth sides
  void Cylinder (Vector3 base, float radius, float height, int segments,
                 Color col, bool topCap)
  {
    for (int i = 0; i < segments; i++)
      {
        float a0 = 2.0f * PI * i / segments;
        float a1 = 2.0f * PI * (i + 1) / segments;
        Vector3 n0{ std::cos (a0), 0, std::sin (a0) };
        Vector3 n1{ std::cos (a1), 0, std::sin (a1) };
        Vector3 b0{ base.x + n0.x * radius, base.y, base.z + n0.z * radius };
        Vector3 b1{ base.x + n1.x * radius, base.y, base.z + n1.z * radius };
        Vector3 t0{ b0.x, base.y + height, b0.z };
        Vector3 t1{ b1.x, base.y + height, b1.z };
        // Outward facing: b0 -> t0 -> t1 and b0 -> t1 -> b1 seen from outside
        Vertex (b0, n0, col);
        Vertex (t0, n0, col);
        Vertex (t1, n1, col);
        Vertex (b0, n0, col);
        Vertex (t1, n1, col);
        Vertex (b1, n1, col);
        if (topCap)
          {
            Vector3 c{ base.x, base.y + height, base.z };
            Vertex (c, { 0, 1, 0 }, col);
            Vertex (t1, { 0, 1, 0 }, col);
            Vertex (t0, { 0, 1, 0 }, col);
          }
      }
  }

  Mesh Build () const
  {
    Mesh m{};
    m.vertexCount = static_cast<int> (positions.size () / 3);
    m.triangleCount = m.vertexCount / 3;
    auto copy = [] (const auto &v) {
      using T = typename std::decay_t<decltype (v)>::value_type;
      T *data = static_cast<T *> (MemAlloc (
          static_cast<unsigned int> (v.size () * sizeof (T))));
      std::memcpy (data, v.data (), v.size () * sizeof (T));
      return data;
    };
    m.vertices = copy (positions);
    m.normals = copy (normals);
    m.texcoords = copy (texcoords);
    m.colors = copy (colors);
    UploadMesh (&m, false);
    return m;
  }
};

// Axis aligned beam between two points with a square cross section
void
Beam (MeshBuilder &b, Vector3 from, Vector3 to, float half, Color col)
{
  Vector3 mn{ std::fmin (from.x, to.x) - half, std::fmin (from.y, to.y) - half,
              std::fmin (from.z, to.z) - half };
  Vector3 mx{ std::fmax (from.x, to.x) + half, std::fmax (from.y, to.y) + half,
              std::fmax (from.z, to.z) + half };
  b.Box (mn, mx, col);
}

void
BuildLab (MeshBuilder &b, MeshBuilder &floor, Vector3 cubeMin, Vector3 cubeExtent,
          std::vector<LabLight> &lights, float lightStrength)
{
  const float H = HallHalf;
  const float C = CeilingHeight;
  const Color wall = Mat (34, 38, 46, MatWall);
  const Color metal = Mat (40, 43, 50, MatMetal);
  const Color darkMetal = Mat (22, 24, 28, MatMetal);
  const Color cyanStrip = Mat (40, 190, 255, MatEmissive);
  const Color whiteStrip = Mat (150, 180, 255, MatEmissive);
  const Color panelLight = Mat (215, 228, 255, MatEmissiveStrong);
  const Color beacon = Mat (60, 220, 255, MatEmissiveStrong);

  // --- Floor, walls, ceiling
  floor.Quad ({ -H, 0, -H }, { H, 0, -H }, { H, 0, H }, { -H, 0, H },
              { 0, 1, 0 }, Mat (20, 22, 27, MatFloor));
  b.Quad ({ -H, 0, -H }, { -H, C, -H }, { -H, C, H }, { -H, 0, H },
          { 1, 0, 0 }, wall);
  b.Quad ({ H, 0, -H }, { H, C, -H }, { H, C, H }, { H, 0, H }, { -1, 0, 0 },
          wall);
  b.Quad ({ -H, 0, -H }, { H, 0, -H }, { H, C, -H }, { -H, C, -H },
          { 0, 0, 1 }, wall);
  b.Quad ({ -H, 0, H }, { H, 0, H }, { H, C, H }, { -H, C, H }, { 0, 0, -1 },
          wall);
  b.Quad ({ -H, C, -H }, { H, C, -H }, { H, C, H }, { -H, C, H },
          { 0, -1, 0 }, Mat (18, 20, 24, MatCeiling));

  // --- Wall pillars and light strips in every bay
  const float pillarStep = 19.0f;
  for (int side = 0; side < 4; side++)
    {
      // Position along the wall -> world point, inward direction
      auto at = [&] (float t, float y, float inset) -> Vector3 {
        switch (side)
          {
          case 0:
            return { -H + inset, y, t };
          case 1:
            return { H - inset, y, t };
          case 2:
            return { t, y, -H + inset };
          default:
            return { t, y, H - inset };
          }
      };
      for (int i = -4; i <= 4; i++)
        {
          float t = i * pillarStep;
          Vector3 a = at (t - 1.6f, 0.0f, 0.0f);
          Vector3 c = at (t + 1.6f, C, PillarDepth);
          b.Box (Vector3Min (a, c), Vector3Max (a, c), metal);
          if (i < 4)
            {
              // Floor level glow strip and an upper strip between pillars
              for (auto [y0, y1, col] :
                   { std::tuple<float, float, Color>{ 0.5f, 0.85f, cyanStrip },
                     std::tuple<float, float, Color>{ 46.0f, 46.5f,
                                                      whiteStrip } })
                {
                  Vector3 s0 = at (t + 1.6f, y0, 0.0f);
                  Vector3 s1 = at (t + pillarStep - 1.6f, y1, 0.3f);
                  b.Box (Vector3Min (s0, s1), Vector3Max (s0, s1), col);
                }
            }
        }
    }

  // --- Ceiling: beams and a grid of light panels
  for (float p : { -45.0f, 0.0f, 45.0f })
    {
      b.Box ({ -H, C - 2.5f, p - 1.2f }, { H, C, p + 1.2f }, darkMetal);
      b.Box ({ p - 1.2f, C - 2.5f, -H }, { p + 1.2f, C, H }, darkMetal);
    }
  for (float x : { -67.5f, -22.5f, 22.5f, 67.5f })
    for (float z : { -67.5f, -22.5f, 22.5f, 67.5f })
      {
        b.Box ({ x - 8.0f, C - 0.6f, z - 8.0f }, { x + 8.0f, C, z + 8.0f },
               panelLight);
      }
  for (float x : { -45.0f, 45.0f })
    for (float z : { -45.0f, 45.0f })
      {
        lights.push_back ({ { x, C - 6.0f, z },
                            Vector3Scale ({ 0.70f, 0.80f, 1.0f },
                                          80.0f * lightStrength),
                            14.0f });
      }

  // --- Pedestal with a glowing rim
  // (the pedestal and the rig stay square, the frame follows the cells: a
  // flat panel in the 2D game)
  const Vector3 cubeMax = Vector3Add (cubeMin, cubeExtent);
  const float cx = (cubeMin.x + cubeMax.x) * 0.5f;
  const float cz = (cubeMin.z + cubeMax.z) * 0.5f;
  const float half = cubeExtent.x * 0.5f;
  const float ped = half + 5.0f;
  const float pedTop = 2.2f;
  b.Box ({ cx - ped - 3.0f, 0.0f, cz - ped - 3.0f },
         { cx + ped + 3.0f, 1.0f, cz + ped + 3.0f }, metal);
  b.Box ({ cx - ped, 1.0f, cz - ped }, { cx + ped, pedTop, cz + ped },
         Mat (46, 50, 58, MatPedestal));
  {
    const float r0 = ped, r1 = ped + 0.3f, y0 = pedTop - 0.3f, y1 = pedTop - 0.05f;
    b.Box ({ cx - r1, y0, cz + r0 }, { cx + r1, y1, cz + r1 }, cyanStrip);
    b.Box ({ cx - r1, y0, cz - r1 }, { cx + r1, y1, cz - r0 }, cyanStrip);
    b.Box ({ cx + r0, y0, cz - r0 }, { cx + r1, y1, cz + r0 }, cyanStrip);
    b.Box ({ cx - r1, y0, cz - r0 }, { cx - r0, y1, cz + r0 }, cyanStrip);
  }

  // --- Containment frame around the cube, standing on the pedestal
  const float o = 1.0f;     // distance of the frame from the cube
  const float t = 0.42f;    // beam half thickness
  const float x0 = cubeMin.x - o, x1 = cubeMax.x + o;
  const float y0 = cubeMin.y - o, y1 = cubeMax.y + o;
  const float z0 = cubeMin.z - o, z1 = cubeMax.z + o;
  for (float y : { y0, y1 })
    for (float z : { z0, z1 })
      Beam (b, { x0, y, z }, { x1, y, z }, t, metal);
  for (float y : { y0, y1 })
    for (float x : { x0, x1 })
      Beam (b, { x, y, z0 }, { x, y, z1 }, t, metal);
  for (float x : { x0, x1 })
    for (float z : { z0, z1 })
      {
        Beam (b, { x, pedTop, z }, { x, y1, z }, t, metal);
        // Glowing line on the outer edge of the vertical beams
        float sx = x > cx ? 1.0f : -1.0f;
        float sz = z > cz ? 1.0f : -1.0f;
        if (y1 - y0 > 6.0f)
          Beam (b, { x + sx * t, y0 + 1.5f, z + sz * t },
                { x + sx * t, y1 - 1.5f, z + sz * t }, 0.09f, cyanStrip);
      }
  for (float x : { x0, x1 })
    for (float y : { y0, y1 })
      for (float z : { z0, z1 })
        {
          b.BoxC ({ x, y, z }, { 1.1f, 1.1f, 1.1f }, darkMetal);
          float sx = x > cx ? 1.0f : -1.0f;
          float sy = y > cubeMin.y + cubeExtent.y * 0.5f ? 1.0f : -1.0f;
          float sz = z > cz ? 1.0f : -1.0f;
          b.BoxC ({ x + sx * 1.15f, y + sy * 1.15f, z + sz * 1.15f },
                  { 0.35f, 0.35f, 0.35f }, beacon);
        }

  // --- A flat layer of cells (the 2D game, seen from above) lies on a
  // dark plate, so the pedestal doesn't show through the empty cells
  if (cubeExtent.y < cubeExtent.x * 0.25f)
    {
      const float m = 0.3f;
      b.Box ({ cubeMin.x - m, cubeMin.y - 0.9f, cubeMin.z - m },
             { cubeMax.x + m, cubeMin.y - 0.45f, cubeMax.z + m },
             Mat (16, 18, 22, MatBackPlate));
    }

  // --- Overhead rig with downward emitters (at the height of the full cube
  // also in the 2D game, out of the way of the view from above)
  const float rigY = cubeMin.y + cubeExtent.x + 14.0f;
  const float rig = half + 14.0f;
  Beam (b, { cx - rig, rigY, cz - rig }, { cx + rig, rigY, cz - rig }, 0.8f, darkMetal);
  Beam (b, { cx - rig, rigY, cz + rig }, { cx + rig, rigY, cz + rig }, 0.8f, darkMetal);
  Beam (b, { cx - rig, rigY, cz - rig }, { cx - rig, rigY, cz + rig }, 0.8f, darkMetal);
  Beam (b, { cx + rig, rigY, cz - rig }, { cx + rig, rigY, cz + rig }, 0.8f, darkMetal);
  for (float sx : { -1.0f, 1.0f })
    for (float sz : { -1.0f, 1.0f })
      {
        Beam (b, { cx + sx * rig, rigY, cz + sz * rig },
              { cx + sx * rig, C, cz + sz * rig }, 0.5f, darkMetal);
      }
  for (float u : { -1.0f, 0.0f, 1.0f })
    for (float v : { -1.0f, 0.0f, 1.0f })
      {
        if (u == 0.0f && v == 0.0f)
          continue;
        if (u != 0.0f && v != 0.0f)
          continue; // emitters at the middle of each side
        Vector3 p{ cx + u * rig, rigY - 1.2f, cz + v * rig };
        b.BoxC (p, { 1.8f, 0.5f, 1.8f }, darkMetal);
        b.BoxC ({ p.x, p.y - 0.55f, p.z }, { 1.3f, 0.08f, 1.3f }, panelLight);
      }

  // --- Corner tanks with glowing bands and pipes to the ceiling
  for (float sx : { -1.0f, 1.0f })
    for (float sz : { -1.0f, 1.0f })
      {
        Vector3 base{ sx * (H - 15.0f), 0.0f, sz * (H - 15.0f) };
        b.Cylinder (base, 6.0f, 34.0f, 40, metal, true);
        for (float y : { 9.0f, 18.0f, 27.0f })
          {
            b.Cylinder ({ base.x, y, base.z }, 6.12f, 0.7f, 40,
                        Mat (255, 150, 60, MatEmissive), false);
          }
        b.Cylinder ({ base.x, 34.0f, base.z }, 1.4f, C - 34.0f, 16, darkMetal,
                    false);
      }

  // --- Consoles along the side walls, screens facing the cube
  for (float sx : { -1.0f, 1.0f })
    for (float z : { -32.0f, 32.0f })
      {
        float x = sx * (H - 12.0f);
        b.Box ({ x - 2.5f, 0.0f, z - 6.0f }, { x + 2.5f, 3.6f, z + 6.0f },
               darkMetal);
        float screenX = x + sx * 1.8f;
        b.Box ({ screenX - 0.15f, 3.6f, z - 5.0f },
               { screenX + 0.15f, 8.6f, z + 5.0f },
               Mat (60, 150, 255, MatScreen));
      }
}
}

Vector3
Lab::HallMin () const
{
  return { -HallHalf, 0.0f, -HallHalf };
}

Vector3
Lab::HallMax () const
{
  return { HallHalf, CeilingHeight, HallHalf };
}

bool
Lab::Load (const char *vertexShaderPath, const char *fragmentShaderPath,
           Vector3 cubeMin, Vector3 cubeExtent, float lightStrength)
{
  shader = LoadShader (vertexShaderPath, fragmentShaderPath);
  if (!IsShaderValid (shader))
    {
      return false;
    }
  locCameraPos = GetShaderLocation (shader, "cameraPos");
  locCellLightPos = GetShaderLocation (shader, "cellLightPos");
  locCellLightColor = GetShaderLocation (shader, "cellLightColor");
  locCellLightRadius = GetShaderLocation (shader, "cellLightRadius");
  locCellGroupCount = GetShaderLocation (shader, "cellGroupCount");
  locCellGroupStart = GetShaderLocation (shader, "cellGroupStart");
  locCellGroupPos = GetShaderLocation (shader, "cellGroupPos");
  locCellGroupColor = GetShaderLocation (shader, "cellGroupColor");
  locCellGroupBlend = GetShaderLocation (shader, "cellGroupBlend");
  locLabLightPos = GetShaderLocation (shader, "labLightPos");
  locLabLightColor = GetShaderLocation (shader, "labLightColor");
  locLabLightRadius = GetShaderLocation (shader, "labLightRadius");
  locLabLightCount = GetShaderLocation (shader, "labLightCount");
  locUseReflection = GetShaderLocation (shader, "useReflection");
  locTargetSize = GetShaderLocation (shader, "targetSize");
  locTime = GetShaderLocation (shader, "time");
  // The reflection texture travels as a material map, so DrawMesh binds it
  shader.locs[SHADER_LOC_MAP_METALNESS]
      = GetShaderLocation (shader, "reflectionTexture");

  SetCube (cubeMin, cubeExtent, lightStrength);

  material = LoadMaterialDefault ();
  material.shader = shader;

  boundsMin = { -HallHalf + 1.5f, 0.6f, -HallHalf + 1.5f };
  boundsMax = { HallHalf - 1.5f, CeilingHeight - 3.0f, HallHalf - 1.5f };
  return true;
}

void
Lab::SetCube (Vector3 cubeMin, Vector3 cubeExtent, float lightStrength)
{
  if (mesh.vaoId)
    UnloadMesh (mesh);
  if (floorMesh.vaoId)
    UnloadMesh (floorMesh);
  MeshBuilder main;
  MeshBuilder floor;
  lights.clear ();
  BuildLab (main, floor, cubeMin, cubeExtent, lights, 1.0f);
  baseLightColors.clear ();
  for (const LabLight &light : lights)
    baseLightColors.push_back (light.color);
  SetLightStrength (lightStrength);
  mesh = main.Build ();
  floorMesh = floor.Build ();
}

void
Lab::SetLightStrength (float strength)
{
  for (size_t i = 0; i < lights.size () && i < baseLightColors.size (); i++)
    {
      lights[i].color = Vector3Scale (baseLightColors[i], strength);
    }
}

void
Lab::Unload ()
{
  if (mesh.vaoId)
    UnloadMesh (mesh);
  if (floorMesh.vaoId)
    UnloadMesh (floorMesh);
  if (shader.id)
    UnloadShader (shader);
  // The material only references the shader and the shared default texture,
  // just its map array is owned
  if (material.maps)
    MemFree (material.maps);
  material = {};
  mesh = {};
  floorMesh = {};
  shader = {};
}

void
Lab::Draw (const LabFrame &frame)
{
  if (!shader.id)
    {
      return;
    }

  // Light arrays
  Vector3 labPos[8]{};
  Vector3 labColor[8]{};
  float labRadius[8]{};
  int labCount = static_cast<int> (std::min<size_t> (lights.size (), 8));
  for (int i = 0; i < labCount; i++)
    {
      labPos[i] = lights[i].position;
      labColor[i] = lights[i].color;
      labRadius[i] = lights[i].radius;
    }
  int useReflection = (frame.useReflection && !frame.reflectionPass) ? 1 : 0;
  float targetSize[2] = { static_cast<float> (frame.targetWidth),
                          static_cast<float> (frame.targetHeight) };

  SetShaderValue (shader, locCameraPos, &frame.cameraPosition,
                  SHADER_UNIFORM_VEC3);
  const int groups = frame.cellGroupStart ? frame.cellGroupCount : 0;
  if (groups > 0)
    {
      const int lightCount = frame.cellGroupStart[groups];
      SetShaderValueV (shader, locCellLightPos, frame.cellLightPositions,
                       SHADER_UNIFORM_VEC3, lightCount);
      SetShaderValueV (shader, locCellLightColor, frame.cellLightColors,
                       SHADER_UNIFORM_VEC3, lightCount);
      SetShaderValueV (shader, locCellGroupStart, frame.cellGroupStart,
                       SHADER_UNIFORM_INT, groups + 1);
      SetShaderValueV (shader, locCellGroupPos, frame.cellGroupPositions,
                       SHADER_UNIFORM_VEC3, groups);
      SetShaderValueV (shader, locCellGroupColor, frame.cellGroupColors,
                       SHADER_UNIFORM_VEC3, groups);
    }
  SetShaderValue (shader, locCellGroupCount, &groups, SHADER_UNIFORM_INT);
  SetShaderValue (shader, locCellLightRadius, &frame.cellLightRadius,
                  SHADER_UNIFORM_FLOAT);
  // The merged light of a group replaces its lights from 4 blocks away
  // (blending until 6 blocks): the group is 2 blocks wide, so the error is
  // a few percent there. Block size = 2 * light radius.
  const float block = 2.0f * frame.cellLightRadius;
  const float groupBlend[2] = { 4.0f * block, 6.0f * block };
  SetShaderValue (shader, locCellGroupBlend, groupBlend, SHADER_UNIFORM_VEC2);
  SetShaderValueV (shader, locLabLightPos, labPos, SHADER_UNIFORM_VEC3, 8);
  SetShaderValueV (shader, locLabLightColor, labColor, SHADER_UNIFORM_VEC3, 8);
  SetShaderValueV (shader, locLabLightRadius, labRadius, SHADER_UNIFORM_FLOAT,
                   8);
  SetShaderValue (shader, locLabLightCount, &labCount, SHADER_UNIFORM_INT);
  SetShaderValue (shader, locUseReflection, &useReflection,
                  SHADER_UNIFORM_INT);
  SetShaderValue (shader, locTargetSize, targetSize, SHADER_UNIFORM_VEC2);
  SetShaderValue (shader, locTime, &frame.time, SHADER_UNIFORM_FLOAT);

  material.maps[MATERIAL_MAP_METALNESS].texture
      = useReflection ? frame.reflection : Texture2D{};

  DrawMesh (mesh, material, MatrixIdentity ());
  if (!frame.reflectionPass)
    {
      DrawMesh (floorMesh, material, MatrixIdentity ());
    }
}

Vector3
Lab::SphereCenter () const
{
  return { 0.0f, CeilingHeight / 2.0f, 0.0f };
}

float
Lab::SphereRadius () const
{
  // A small gap so the near plane does not clip the pillars
  return HallHalf - PillarDepth - 2.0f;
}
