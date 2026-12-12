#include "cell_lights.hpp"
#include <algorithm>
#include <raymath.h>

void
CellLights::SetEmission (const Emission &emission,
                         const std::vector<Vector3> &palette,
                         const std::vector<float> &glow, Vector3 gridOrigin,
                         float cellSize, int gridSize, float strength)
{
  // The current blend becomes the starting point of the next transition
  std::copy (positions, positions + MaxLights, previousPositions);
  std::copy (colors, colors + MaxLights, previousColors);

  // Only grids of up to 4^3 blocks fit the light arrays
  const bool valid = emission.blocks > 0 && emission.blocks <= 4
                     && emission.data.size ()
                            >= static_cast<size_t> (emission.blocks)
                                   * emission.blocks * emission.blocks;
  const int newBlocks = valid ? emission.blocks : 0;
  const int newCount = newBlocks * newBlocks * newBlocks;
  if (newCount != count)
    {
      // Different layout: no blending from the old lights
      std::fill (previousColors, previousColors + MaxLights, Vector3{});
    }
  blocks = newBlocks;
  count = std::min (newCount, MaxLights);

  const float blockSize = cellSize * gridSize / std::max (blocks, 1);
  radius = blockSize * 0.5f;
  // Light of one face: its area, a typical emission of the panel pattern and
  // the user strength (a face is not a point light, the constant absorbs it)
  const float faceArea = cellSize * cellSize;
  const float perFace = faceArea * 0.45f * strength;

  for (int i = 0; i < count; i++)
    {
      const EmissionBlock &b = emission.data[i];
      int bx = i % blocks;
      int by = (i / blocks) % blocks;
      int bz = i / (blocks * blocks);
      Vector3 center{ gridOrigin.x + (bx + 0.5f) * blockSize,
                      gridOrigin.y + (by + 0.5f) * blockSize,
                      gridOrigin.z + (bz + 0.5f) * blockSize };
      if (b.total == 0)
        {
          targetPositions[i] = center;
          targetColors[i] = { 0, 0, 0 };
          if (previousColors[i].x + previousColors[i].y + previousColors[i].z
              <= 0.0f)
            previousPositions[i] = center;
          continue;
        }

      double inv = 1.0 / b.total;
      targetPositions[i]
          = { gridOrigin.x + static_cast<float> ((b.sum[0] * inv) + 0.5) * cellSize,
              gridOrigin.y + static_cast<float> ((b.sum[1] * inv) + 0.5) * cellSize,
              gridOrigin.z + static_cast<float> ((b.sum[2] * inv) + 0.5) * cellSize };

      Vector3 c{ 0, 0, 0 };
      for (int s = 1; s < Rule::MaxStates && s < static_cast<int> (palette.size ());
           s++)
        {
          if (b.faces[s] == 0)
            continue;
          float k = b.faces[s] * glow[s] * perFace;
          c.x += palette[s].x * k;
          c.y += palette[s].y * k;
          c.z += palette[s].z * k;
        }
      targetColors[i] = c;

      // A light appearing from nothing starts at its final position
      if (previousColors[i].x + previousColors[i].y + previousColors[i].z
          <= 0.0f)
        previousPositions[i] = targetPositions[i];
    }
  for (int i = count; i < MaxLights; i++)
    {
      targetColors[i] = { 0, 0, 0 };
    }
  Blend (0.0f);
}

void
CellLights::Blend (float t)
{
  t = std::clamp (t, 0.0f, 1.0f);
  for (int i = 0; i < MaxLights; i++)
    {
      positions[i] = Vector3Lerp (previousPositions[i], targetPositions[i], t);
      colors[i] = Vector3Lerp (previousColors[i], targetColors[i], t);
    }

  // Merge 2x2x2 groups of blocks into the coarse fog lights
  for (int i = 0; i < CoarseLights; i++)
    {
      coarsePositions[i] = { 0, 0, 0 };
      coarseColors[i] = { 0, 0, 0 };
    }
  groupCount = 0;
  groupStart[0] = 0;
  if (blocks <= 0)
    return;
  auto coarseIndex = [this] (int i) {
    int bx = i % blocks;
    int by = (i / blocks) % blocks;
    int bz = i / (blocks * blocks);
    return (bx * 2 / blocks) + (by * 2 / blocks) * 2 + (bz * 2 / blocks) * 4;
  };
  float weights[CoarseLights] = {};
  Vector3 weighted[CoarseLights]{};
  for (int i = 0; i < count; i++)
    {
      int c = coarseIndex (i);
      coarseColors[c] = Vector3Add (coarseColors[c], colors[i]);
      float w = colors[i].x + colors[i].y + colors[i].z + 1e-6f;
      weighted[c] = Vector3Add (weighted[c], Vector3Scale (positions[i], w));
      weights[c] += w;
    }
  for (int c = 0; c < CoarseLights; c++)
    {
      if (weights[c] > 0.0f)
        coarsePositions[c] = Vector3Scale (weighted[c], 1.0f / weights[c]);
    }

  // The same lights sorted by group
  int next = 0;
  for (int c = 0; c < CoarseLights; c++)
    {
      groupStart[groupCount] = next;
      for (int i = 0; i < count; i++)
        {
          if (coarseIndex (i) != c)
            continue;
          groupedPositions[next] = positions[i];
          groupedColors[next] = colors[i];
          next++;
        }
      if (next > groupStart[groupCount])
        {
          groupPositions[groupCount] = coarsePositions[c];
          groupColors[groupCount] = coarseColors[c];
          groupCount++;
        }
    }
  groupStart[groupCount] = next;
}
