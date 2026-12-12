#pragma once
#include "rules.hpp"
#include "thread_pool.hpp"
#include <cstddef>
#include <cstdint>
#include <vector>

// Statistics of one generation
struct AutomatonStats
{
  size_t alive = 0;  // cells in state 1
  size_t dying = 0;  // cells in states 2 .. states-1
};

// Which cells are turned into geometry
enum class CellFilter
{
  All,       // alive and dying cells
  AliveOnly, // only state 1
  DyingOnly  // only states >= 2
};

// Visible cell face packed into 32 bits for the GPU:
//   bits  0- 7  x
//   bits  8-15  y
//   bits 16-23  z
//   bits 24-26  face direction (0 +X, 1 -X, 2 +Y, 3 -Y, 4 +Z, 5 -Z)
//   bits 27-31  cell state (1 .. 31)
using PackedFace = uint32_t;

// Cubic grid of size^3 cells running a multi-state 3D cellular automaton
class Automaton
{
public:
  static constexpr int MinSize = 16;
  static constexpr int MaxSize = 256; // limited by the 8 bit face packing

  explicit Automaton (int size);

  int Size () const { return n; }

  uint8_t Get (int x, int y, int z) const { return cells[Index (x, y, z)]; }
  void Set (int x, int y, int z, uint8_t state);
  bool IsInside (int x, int y, int z) const;

  // Kill all cells
  void Clear ();
  // Fill a centered cube (coreFraction of the grid size) with alive cells
  // with the given probability
  void FillRandom (float coreFraction, float density, uint32_t seed);

  // Advance one generation
  void Step (const Rule &rule, bool wrapEdges, ThreadPool &pool);

  // Collect the faces of non-empty cells that border on an empty cell.
  // With allFaces == true also faces between two neighbouring cells are
  // emitted (needed when cells are drawn smaller than the grid spacing).
  void ExtractFaces (std::vector<PackedFace> &out, CellFilter filter,
                     bool allFaces, ThreadPool &pool) const;

  const AutomatonStats &Stats () const { return stats; }
  // Recount the statistics (after manual edits)
  void RecountStats (ThreadPool &pool);

private:
  size_t Index (int x, int y, int z) const
  {
    return (static_cast<size_t> (z) * n + y) * n + x;
  }

  int n;
  std::vector<uint8_t> cells; // current generation
  std::vector<uint8_t> next;  // next generation (scratch)
  std::vector<uint8_t> sumX;  // alive count along x (scratch)
  std::vector<uint8_t> sumXY; // alive count in the x-y 3x3 square (scratch)
  AutomatonStats stats;
};
