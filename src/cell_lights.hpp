#pragma once
#include "automaton.hpp"
#include <raylib.h>
#include <vector>

// Turns the light emitted by the cells (summed per block, see Emission) into
// a set of point lights for the laboratory: one light per block, placed at
// the centroid of the block's visible faces. Lights blend smoothly between
// generations.
class CellLights
{
public:
  static constexpr int MaxLights = 64;  // 4^3 blocks
  static constexpr int CoarseLights = 8; // 2^3, for the volumetric fog

  // Take a new emission grid (call when the faces changed). Grid geometry and
  // colors come from the cell renderer.
  void SetEmission (const Emission &emission,
                    const std::vector<Vector3> &palette,
                    const std::vector<float> &glow, Vector3 gridOrigin,
                    float cellSize, int gridSize, float strength);
  // Blend from the previous to the current generation (0..1)
  void Blend (float t);

  int Count () const { return count; }
  const Vector3 *Positions () const { return positions; }
  const Vector3 *Colors () const { return colors; }
  // Light falloff radius (half a block), avoids infinite brightness nearby
  float Radius () const { return radius; }

  const Vector3 *CoarsePositions () const { return coarsePositions; }
  const Vector3 *CoarseColors () const { return coarseColors; }
  float CoarseRadius () const { return radius * 2.0f; }

  // The lights grouped by coarse light, for the lab: group g is the merged
  // light GroupPositions ()[g] / GroupColors ()[g] and consists of the
  // lights GroupedPositions ()[GroupStart ()[g] .. GroupStart ()[g + 1]).
  // Empty groups are left out.
  int GroupCount () const { return groupCount; }
  const int *GroupStart () const { return groupStart; }
  const Vector3 *GroupPositions () const { return groupPositions; }
  const Vector3 *GroupColors () const { return groupColors; }
  const Vector3 *GroupedPositions () const { return groupedPositions; }
  const Vector3 *GroupedColors () const { return groupedColors; }

private:
  int count = 0;
  int blocks = 0;
  float radius = 5.0f;
  Vector3 previousPositions[MaxLights]{};
  Vector3 previousColors[MaxLights]{};
  Vector3 targetPositions[MaxLights]{};
  Vector3 targetColors[MaxLights]{};
  Vector3 positions[MaxLights]{};
  Vector3 colors[MaxLights]{};
  Vector3 coarsePositions[CoarseLights]{};
  Vector3 coarseColors[CoarseLights]{};
  int groupCount = 0;
  int groupStart[CoarseLights + 1]{};
  Vector3 groupPositions[CoarseLights]{};
  Vector3 groupColors[CoarseLights]{};
  Vector3 groupedPositions[MaxLights]{};
  Vector3 groupedColors[MaxLights]{};
};
