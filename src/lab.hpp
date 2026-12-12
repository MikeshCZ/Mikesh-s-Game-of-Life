#pragma once
#include <raylib.h>
#include <vector>

// A point light of the laboratory itself (ceiling panels, overhead rig)
struct LabLight
{
  Vector3 position;
  Vector3 color;  // linear, already multiplied by the intensity
  float radius;   // falloff radius
};

// Everything the laboratory shader needs for one frame
struct LabFrame
{
  Vector3 cameraPosition{};
  // Lights of the cells, see CellLights::GroupCount (). Surfaces far from a
  // group take its merged light instead of the single lights.
  int cellGroupCount = 0;
  const int *cellGroupStart = nullptr;
  const Vector3 *cellGroupPositions = nullptr;
  const Vector3 *cellGroupColors = nullptr;
  const Vector3 *cellLightPositions = nullptr; // sorted by group
  const Vector3 *cellLightColors = nullptr;
  float cellLightRadius = 5.0f;
  // Planar floor reflection (texture of the mirrored scene)
  bool reflectionPass = false; // drawing the mirrored scene right now
  bool useReflection = false;
  Texture2D reflection{};
  int targetWidth = 1;  // size of the render target being drawn into
  int targetHeight = 1;
  float time = 0.0f;
};

// The containment hall around the cell cube, built procedurally: glossy
// tiled floor with a pedestal, walls with pillars and light strips, ceiling
// light panels, a containment frame around the cube and an overhead rig.
// Surfaces are lit by the cells (one light per emission block) and by the
// lab's own lights.
class Lab
{
public:
  // cubeMin / cubeExtent: the box of the cells the hall is built around
  bool Load (const char *vertexShaderPath, const char *fragmentShaderPath,
             Vector3 cubeMin, Vector3 cubeExtent, float lightStrength);
  // Rebuild the hall around another box of cells (the frame follows it)
  void SetCube (Vector3 cubeMin, Vector3 cubeExtent, float lightStrength);
  void Unload ();

  // Draw between BeginMode3D and EndMode3D. The floor is skipped in the
  // reflection pass.
  void Draw (const LabFrame &frame);

  const std::vector<LabLight> &Lights () const { return lights; }
  // Brightness of the lab's own lights (1 = default)
  void SetLightStrength (float strength);

  // The hall itself: walls, floor and ceiling
  Vector3 HallMin () const;
  Vector3 HallMax () const;
  // Inner bounds of the hall (for keeping the camera inside)
  Vector3 BoundsMin () const { return boundsMin; }
  Vector3 BoundsMax () const { return boundsMax; }
  // Sphere inscribed in the hall (touching the pillars of the walls, the
  // floor and ceiling cut it off), for limiting the orbit camera
  Vector3 SphereCenter () const;
  float SphereRadius () const;

private:
  Mesh mesh{};      // everything except the floor
  Mesh floorMesh{}; // floor alone (not drawn in the mirrored pass)
  Material material{};
  Shader shader{};
  std::vector<LabLight> lights;
  std::vector<Vector3> baseLightColors; // at strength 1
  Vector3 boundsMin{};
  Vector3 boundsMax{};

  int locCameraPos = -1;
  int locCellLightPos = -1;
  int locCellLightColor = -1;
  int locCellLightRadius = -1;
  int locCellGroupCount = -1;
  int locCellGroupStart = -1;
  int locCellGroupPos = -1;
  int locCellGroupColor = -1;
  int locCellGroupBlend = -1;
  int locLabLightPos = -1;
  int locLabLightColor = -1;
  int locLabLightRadius = -1;
  int locLabLightCount = -1;
  int locUseReflection = -1;
  int locTargetSize = -1;
  int locTime = -1;
};
