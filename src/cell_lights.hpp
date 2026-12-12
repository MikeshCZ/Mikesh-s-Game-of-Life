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
};
