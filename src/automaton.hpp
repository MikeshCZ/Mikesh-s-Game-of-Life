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

// Cutting the cube open to look inside
enum class SectionMode
{
  Off,
  Cut,  // keep cells with coordinate <= position along the axis
  Slice // keep only a thin layer starting at position
};

struct Section
{
  SectionMode mode = SectionMode::Off;
  int axis = 0;      // 0 = x, 1 = y, 2 = z
  int position = 0;  // cell index along the axis
  int thickness = 1; // layers shown in Slice mode
};

// Where the "previous" state of every cell comes from, used for the smooth
// transition between generations
enum class PreviousState
{
  Same,     // no transition (previous == current)
  LastStep, // the generation before the last Step (only right after Step)
  Empty     // everything grows from nothing (after a random fill)
};

// Light emitted by the visible cell faces, summed in a coarse grid of
// blocks. Used to light the laboratory with one light per block.
struct EmissionBlock
{
  uint32_t faces[Rule::MaxStates] = {}; // visible faces per cell state
  uint64_t sum[3] = {};                 // sum of the face cell coordinates
  uint32_t total = 0;                   // all visible faces in the block
};

struct Emission
{
  int blocks = 0;                  // blocks along one axis
  std::vector<EmissionBlock> data; // blocks^3, index (z * b + y) * b + x
};

// What ExtractFaces generates
struct FaceQuery
{
  CellFilter filter = CellFilter::All;
  Section section;
  // Also emit faces between neighbouring cells (cells drawn with gaps)
  bool allFaces = false;
  // Skip faces that can't be seen from outside the cell mass: faces of
  // closed cavities and, with allFaces, the faces between cells deeper than
  // the surface layer. Only valid while the camera is outside the grid (or
  // outside the kept part of a section).
  bool cullHidden = false;
  PreviousState previous = PreviousState::Same;
  // Size of the emission grid (blocks along one axis)
  int emissionBlocks = 4;
};

// One visible cell face, uploaded to the GPU as two 4 byte attributes.
// A state of 0 means "not visible" in that generation: state 0 grows a new
// cell, previous 0 ... shrinks a vanishing one.
struct FaceInstance
{
  uint8_t x, y, z;
  uint8_t face;     // 0 +X, 1 -X, 2 +Y, 3 -Y, 4 +Z, 5 -Z
  uint8_t state;    // current state (0 = vanishing cell)
  uint8_t previous; // previous state (0 = newborn cell)
  // Ambient occlusion of the 4 corners, 2 bits each (3 = open, 0 = fully
  // occluded), corners in the order (-T,-B) (+T,-B) (+T,+B) (-T,+B)
  uint8_t ao;
  uint8_t flags; // FaceFlags
};

enum FaceFlags : uint8_t
{
  // Ignore the gap between cells: the face closes the gaps behind the
  // surface layer when the hidden faces are culled
  FaceFullSize = 1
};
static_assert (sizeof (FaceInstance) == 8, "FaceInstance must be 8 bytes");

// Visible faces grouped by direction: the faces with direction d are
// faces[offsets[d] .. offsets[d + 1])
struct FaceList
{
  std::vector<FaceInstance> faces;
  size_t offsets[7] = {};
  size_t Size () const { return faces.size (); }
};

// Grid of size x height x size cells running a multi-state cellular
// automaton: a cube (height == size) or a single horizontal plane
// (height == 1, the 2D game seen from above, neighbours only within the
// plane)
class Automaton
{
public:
  static constexpr int MinSize = 16;
  static constexpr int MaxSize = 256; // limited by the 8 bit coordinates

  // layers: 1 = a single plane, anything else = a cube
  explicit Automaton (int size, int layers = 0);

  int Size () const { return n; }
  int Height () const { return height; }
  bool IsPlanar () const { return height == 1; }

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

  // Collect the cell faces that can be seen. A face is skipped only when
  // both the cell and its neighbour are visible in the previous and in the
  // current generation, so growing and shrinking cells stay closed.
  // Optionally also sums up the emitted light per block.
  void ExtractFaces (FaceList &out, const FaceQuery &query, ThreadPool &pool,
                     Emission *emission = nullptr) const;
  // Coarse version for distant or blurry views (the floor reflection):
  // blocks of factor^3 cells become one cell. Coordinates are in blocks.
  void ExtractLodFaces (FaceList &out, int factor, const FaceQuery &query,
                        ThreadPool &pool) const;

  // Raw cell states, index (z * size + y) * size + x
  const std::vector<uint8_t> &Cells () const { return cells; }

  const AutomatonStats &Stats () const { return stats; }
  // Recount the statistics (after manual edits)
  void RecountStats (ThreadPool &pool);

private:
  size_t Index (int x, int y, int z) const
  {
    return (static_cast<size_t> (z) * height + y) * n + x;
  }

  int n;
  int height;                 // cells along y
  std::vector<uint8_t> cells; // current generation
  std::vector<uint8_t> next;  // previous generation right after Step
  std::vector<uint8_t> sumX;  // alive count along x (scratch)
  std::vector<uint8_t> sumXY; // alive count in the x-y 3x3 square (scratch)
  AutomatonStats stats;
};
