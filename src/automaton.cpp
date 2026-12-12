#include "automaton.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <mutex>
#include <random>

Automaton::Automaton (int size)
    : n (std::clamp (size, MinSize, MaxSize))
{
  size_t total = static_cast<size_t> (n) * n * n;
  cells.assign (total, 0);
  next.assign (total, 0);
  sumX.assign (total, 0);
  sumXY.assign (total, 0);
}

bool
Automaton::IsInside (int x, int y, int z) const
{
  return x >= 0 && y >= 0 && z >= 0 && x < n && y < n && z < n;
}

void
Automaton::Set (int x, int y, int z, uint8_t state)
{
  if (IsInside (x, y, z))
    {
      cells[Index (x, y, z)] = state;
    }
}

void
Automaton::Clear ()
{
  std::fill (cells.begin (), cells.end (), 0);
  stats = {};
}

void
Automaton::FillRandom (float coreFraction, float density, uint32_t seed)
{
  coreFraction = std::clamp (coreFraction, 0.0f, 1.0f);
  density = std::clamp (density, 0.0f, 1.0f);
  int core = std::max (1, static_cast<int> (std::lround (n * coreFraction)));
  int start = (n - core) / 2;

  std::mt19937 rng (seed);
  std::uniform_real_distribution<float> dist (0.0f, 1.0f);
  for (int z = start; z < start + core; z++)
    for (int y = start; y < start + core; y++)
      for (int x = start; x < start + core; x++)
        {
          if (dist (rng) < density)
            {
              cells[Index (x, y, z)] = 1;
            }
        }
}

void
Automaton::Step (const Rule &rule, bool wrapEdges, ThreadPool &pool)
{
  const int size = n;
  const size_t rowStride = static_cast<size_t> (n);
  const size_t sliceStride = rowStride * n;

  // Lookup tables: next state of a dead / alive cell for each neighbour count
  uint8_t bornTable[Rule::MaxNeighbours + 1];
  uint8_t aliveTable[Rule::MaxNeighbours + 1];
  const uint8_t firstDying = rule.states > 2 ? 2 : 0;
  for (int i = 0; i <= Rule::MaxNeighbours; i++)
    {
      bornTable[i] = (rule.born >> i) & 1u ? 1 : 0;
      aliveTable[i] = (rule.survive >> i) & 1u ? 1 : firstDying;
    }
  const int states = rule.states;

  std::atomic<size_t> aliveTotal{ 0 };
  std::atomic<size_t> dyingTotal{ 0 };

  // Apply the rule to one row once the neighbour counts are known
  auto applyRow = [&] (size_t base, const uint8_t *counts, size_t &alive,
                       size_t &dying) {
    for (int x = 0; x < size; x++)
      {
        uint8_t s = cells[base + x];
        uint8_t ns;
        if (s == 0)
          ns = bornTable[counts[x]];
        else if (s == 1)
          ns = aliveTable[counts[x]];
        else
          ns = (s + 1 >= states) ? 0 : static_cast<uint8_t> (s + 1);
        next[base + x] = ns;
        alive += (ns == 1);
        dying += (ns > 1);
      }
  };

  if (rule.neighbourhood == Neighbourhood::Moore)
    {
      // Separable 3x3x3 box sum of the alive flags: x, then y, then z.

      // Pass 1: sums along x
      pool.ParallelFor (size * size, [&] (int begin, int end) {
        for (int r = begin; r < end; r++)
          {
            const size_t base = static_cast<size_t> (r) * rowStride;
            const uint8_t *c = &cells[base];
            uint8_t *out = &sumX[base];
            for (int x = 0; x < size; x++)
              {
                int left = x - 1;
                int right = x + 1;
                uint8_t sum = (c[x] == 1);
                if (left >= 0)
                  sum += (c[left] == 1);
                else if (wrapEdges)
                  sum += (c[size - 1] == 1);
                if (right < size)
                  sum += (c[right] == 1);
                else if (wrapEdges)
                  sum += (c[0] == 1);
                out[x] = sum;
              }
          }
      });

      // Pass 2: sums along y
      pool.ParallelFor (size * size, [&] (int begin, int end) {
        for (int r = begin; r < end; r++)
          {
            const int z = r / size;
            const int y = r % size;
            const size_t base = z * sliceStride + y * rowStride;
            int yDown = y - 1;
            int yUp = y + 1;
            if (wrapEdges)
              {
                yDown = (yDown + size) % size;
                yUp = yUp % size;
              }
            const uint8_t *mid = &sumX[base];
            const uint8_t *down = (yDown >= 0)
                                      ? &sumX[z * sliceStride + yDown * rowStride]
                                      : nullptr;
            const uint8_t *up = (yUp < size)
                                    ? &sumX[z * sliceStride + yUp * rowStride]
                                    : nullptr;
            uint8_t *out = &sumXY[base];
            for (int x = 0; x < size; x++)
              {
                out[x] = mid[x] + (down ? down[x] : 0) + (up ? up[x] : 0);
              }
          }
      });

      // Pass 3: sums along z, subtract the cell itself and apply the rule
      pool.ParallelFor (size * size, [&] (int begin, int end) {
        std::vector<uint8_t> counts (size);
        size_t alive = 0;
        size_t dying = 0;
        for (int r = begin; r < end; r++)
          {
            const int z = r / size;
            const int y = r % size;
            const size_t base = z * sliceStride + y * rowStride;
            int zDown = z - 1;
            int zUp = z + 1;
            if (wrapEdges)
              {
                zDown = (zDown + size) % size;
                zUp = zUp % size;
              }
            const uint8_t *mid = &sumXY[base];
            const uint8_t *down
                = (zDown >= 0) ? &sumXY[zDown * sliceStride + y * rowStride]
                               : nullptr;
            const uint8_t *up
                = (zUp < size) ? &sumXY[zUp * sliceStride + y * rowStride]
                               : nullptr;
            const uint8_t *c = &cells[base];
            for (int x = 0; x < size; x++)
              {
                counts[x] = mid[x] + (down ? down[x] : 0) + (up ? up[x] : 0)
                            - (c[x] == 1);
              }
            applyRow (base, counts.data (), alive, dying);
          }
        aliveTotal += alive;
        dyingTotal += dying;
      });
    }
  else
    {
      // Von Neumann: the 6 face neighbours
      pool.ParallelFor (size * size, [&] (int begin, int end) {
        std::vector<uint8_t> counts (size);
        size_t alive = 0;
        size_t dying = 0;
        auto aliveAt = [&] (int x, int y, int z) -> uint8_t {
          if (wrapEdges)
            {
              x = (x + size) % size;
              y = (y + size) % size;
              z = (z + size) % size;
            }
          else if (x < 0 || y < 0 || z < 0 || x >= size || y >= size
                   || z >= size)
            {
              return 0;
            }
          return cells[Index (x, y, z)] == 1;
        };
        for (int r = begin; r < end; r++)
          {
            const int z = r / size;
            const int y = r % size;
            const size_t base = z * sliceStride + y * rowStride;
            for (int x = 0; x < size; x++)
              {
                counts[x] = aliveAt (x - 1, y, z) + aliveAt (x + 1, y, z)
                            + aliveAt (x, y - 1, z) + aliveAt (x, y + 1, z)
                            + aliveAt (x, y, z - 1) + aliveAt (x, y, z + 1);
              }
            applyRow (base, counts.data (), alive, dying);
          }
        aliveTotal += alive;
        dyingTotal += dying;
      });
    }

  cells.swap (next);
  stats.alive = aliveTotal;
  stats.dying = dyingTotal;
}

void
Automaton::RecountStats (ThreadPool &pool)
{
  std::atomic<size_t> aliveTotal{ 0 };
  std::atomic<size_t> dyingTotal{ 0 };
  const size_t sliceStride = static_cast<size_t> (n) * n;
  pool.ParallelFor (n, [&] (int begin, int end) {
    size_t alive = 0;
    size_t dying = 0;
    for (size_t i = begin * sliceStride; i < end * sliceStride; i++)
      {
        alive += (cells[i] == 1);
        dying += (cells[i] > 1);
      }
    aliveTotal += alive;
    dyingTotal += dying;
  });
  stats.alive = aliveTotal;
  stats.dying = dyingTotal;
}

namespace
{
// Face extraction on any grid of cell states (the full grid or a coarse
// level of detail). previousEmpty: everything grows from nothing.
void
ExtractGridFaces (const uint8_t *current, const uint8_t *previous,
                  bool previousEmpty, int size, const FaceQuery &query,
                  ThreadPool &pool, FaceList &out, Emission *emission)
{
  auto index = [size] (int x, int y, int z) -> size_t {
    return (static_cast<size_t> (z) * size + y) * size + x;
  };
  const CellFilter filter = query.filter;
  auto stateVisible = [filter] (uint8_t s) -> bool {
    switch (filter)
      {
      case CellFilter::AliveOnly:
        return s == 1;
      case CellFilter::DyingOnly:
        return s > 1;
      default:
        return s != 0;
      }
  };

  // Section: range of kept coordinates along the section axis
  const Section &section = query.section;
  const int axis = std::clamp (section.axis, 0, 2);
  int keepFrom = 0;
  int keepTo = size - 1;
  if (section.mode == SectionMode::Cut)
    {
      keepTo = std::clamp (section.position, 0, size - 1);
    }
  else if (section.mode == SectionMode::Slice)
    {
      keepFrom = std::clamp (section.position, 0, size - 1);
      keepTo = std::min (size - 1, keepFrom + std::max (1, section.thickness)
                                       - 1);
    }
  auto inSection = [axis, keepFrom, keepTo] (int x, int y, int z) -> bool {
    int c = axis == 0 ? x : (axis == 1 ? y : z);
    return c >= keepFrom && c <= keepTo;
  };

  auto previousAt = [previousEmpty, previous] (size_t i) -> uint8_t {
    return previousEmpty ? 0 : previous[i];
  };

  const bool allFaces = query.allFaces;
  static const int dirs[6][3] = { { 1, 0, 0 },  { -1, 0, 0 }, { 0, 1, 0 },
                                  { 0, -1, 0 }, { 0, 0, 1 },  { 0, 0, -1 } };
  // Face tangent and bitangent, must match T[] and B[] in cells.vs
  static const int tangents[6][3] = { { 0, 1, 0 }, { 0, 0, 1 }, { 0, 0, 1 },
                                      { 1, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 } };
  static const int bitangents[6][3]
      = { { 0, 0, 1 }, { 0, 1, 0 }, { 1, 0, 0 },
          { 0, 0, 1 }, { 0, 1, 0 }, { 1, 0, 0 } };
  static const int cornerSigns[4][2]
      = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };

  // Is there a visible cell (current generation)?
  auto occupied = [&] (int x, int y, int z) -> int {
    if (x < 0 || y < 0 || z < 0 || x >= size || y >= size || z >= size
        || !inSection (x, y, z))
      return 0;
    return stateVisible (current[index (x, y, z)]) ? 1 : 0;
  };

  // Classic voxel ambient occlusion: for every corner of the face look at
  // the two side cells and the corner cell in front of it
  auto ambientOcclusion = [&] (int x, int y, int z, int d) -> uint8_t {
    const int *nrm = dirs[d];
    const int *t = tangents[d];
    const int *b = bitangents[d];
    int fx = x + nrm[0];
    int fy = y + nrm[1];
    int fz = z + nrm[2];
    uint8_t packed = 0;
    for (int k = 0; k < 4; k++)
      {
        int su = cornerSigns[k][0];
        int sv = cornerSigns[k][1];
        int side1 = occupied (fx + t[0] * su, fy + t[1] * su, fz + t[2] * su);
        int side2 = occupied (fx + b[0] * sv, fy + b[1] * sv, fz + b[2] * sv);
        int corner = occupied (fx + t[0] * su + b[0] * sv,
                               fy + t[1] * su + b[1] * sv,
                               fz + t[2] * su + b[2] * sv);
        int level = (side1 && side2) ? 0 : 3 - (side1 + side2 + corner);
        packed |= static_cast<uint8_t> (level << (2 * k));
      }
    return packed;
  };

  // Emission grid
  const int blocks = std::clamp (query.emissionBlocks, 1, 16);
  const size_t blockCount = static_cast<size_t> (blocks) * blocks * blocks;
  std::mutex emissionMutex;
  if (emission)
    {
      emission->blocks = blocks;
      emission->data.assign (blockCount, EmissionBlock{});
    }

  // One output list per z slice keeps the result deterministic, plus the
  // number of faces of each direction in the slice
  std::vector<std::vector<FaceInstance> > slices (size);
  std::vector<std::array<size_t, 6> > sliceCounts (size);

  pool.ParallelFor (size, [&] (int begin, int end) {
    std::vector<EmissionBlock> localEmission;
    if (emission)
      localEmission.assign (blockCount, EmissionBlock{});

    for (int z = begin; z < end; z++)
      {
        std::vector<FaceInstance> &list = slices[z];
        std::array<size_t, 6> &counts = sliceCounts[z];
        counts.fill (0);
        for (int y = 0; y < size; y++)
          for (int x = 0; x < size; x++)
            {
              const size_t i = index (x, y, z);
              const bool kept = inSection (x, y, z);
              const uint8_t s = current[i];
              const uint8_t p = previousAt (i);
              const bool nowVisible = kept && stateVisible (s);
              const bool wasVisible = kept && stateVisible (p);
              if (!nowVisible && !wasVisible)
                continue;
              const bool stable = nowVisible && wasVisible;

              // Neighbours visible in both generations hide the shared face
              bool neighbourStable[6];
              int covered = 0;
              for (int d = 0; d < 6; d++)
                {
                  int nx = x + dirs[d][0];
                  int ny = y + dirs[d][1];
                  int nz = z + dirs[d][2];
                  bool v = false;
                  if (nx >= 0 && ny >= 0 && nz >= 0 && nx < size
                      && ny < size && nz < size && inSection (nx, ny, nz))
                    {
                      size_t ni = index (nx, ny, nz);
                      v = stateVisible (current[ni])
                          && stateVisible (previousAt (ni));
                    }
                  neighbourStable[d] = v;
                  covered += v;
                }
              if (stable && covered == 6)
                continue; // fully enclosed, never visible

              EmissionBlock *block = nullptr;
              if (emission && nowVisible)
                {
                  int bx = x * blocks / size;
                  int by = y * blocks / size;
                  int bz = z * blocks / size;
                  block = &localEmission[(static_cast<size_t> (bz) * blocks
                                          + by) * blocks + bx];
                }

              FaceInstance face{};
              face.x = static_cast<uint8_t> (x);
              face.y = static_cast<uint8_t> (y);
              face.z = static_cast<uint8_t> (z);
              face.state = nowVisible ? s : 0;
              face.previous = wasVisible ? p : 0;
              for (int d = 0; d < 6; d++)
                {
                  if (allFaces || !stable || !neighbourStable[d])
                    {
                      face.face = static_cast<uint8_t> (d);
                      face.ao = ambientOcclusion (x, y, z, d);
                      list.push_back (face);
                      counts[d]++;
                      if (block)
                        {
                          block->faces[s]++;
                          block->sum[0] += x;
                          block->sum[1] += y;
                          block->sum[2] += z;
                          block->total++;
                        }
                    }
                }
            }
      }

    if (emission)
      {
        std::lock_guard<std::mutex> lock (emissionMutex);
        for (size_t b = 0; b < blockCount; b++)
          {
            EmissionBlock &dst = emission->data[b];
            const EmissionBlock &src = localEmission[b];
            if (src.total == 0)
              continue;
            for (int st = 0; st < Rule::MaxStates; st++)
              dst.faces[st] += src.faces[st];
            for (int a = 0; a < 3; a++)
              dst.sum[a] += src.sum[a];
            dst.total += src.total;
          }
      }
  });

  // Group the faces by direction (so the renderer can skip directions that
  // face away from the camera): offsets of every (direction, slice) range
  std::array<size_t, 6> totals{};
  for (const auto &counts : sliceCounts)
    for (int d = 0; d < 6; d++)
      totals[d] += counts[d];
  out.offsets[0] = 0;
  for (int d = 0; d < 6; d++)
    out.offsets[d + 1] = out.offsets[d] + totals[d];
  std::vector<std::array<size_t, 6> > sliceStart (size);
  {
    std::array<size_t, 6> running{};
    for (int d = 0; d < 6; d++)
      running[d] = out.offsets[d];
    for (int z = 0; z < size; z++)
      {
        sliceStart[z] = running;
        for (int d = 0; d < 6; d++)
          running[d] += sliceCounts[z][d];
      }
  }
  out.faces.resize (out.offsets[6]);
  pool.ParallelFor (size, [&] (int begin, int end) {
    for (int z = begin; z < end; z++)
      {
        std::array<size_t, 6> position = sliceStart[z];
        for (const FaceInstance &face : slices[z])
          out.faces[position[face.face]++] = face;
      }
  });
}
}

void
Automaton::ExtractFaces (FaceList &out, const FaceQuery &query,
                         ThreadPool &pool, Emission *emission) const
{
  const uint8_t *previous
      = query.previous == PreviousState::LastStep ? next.data () : cells.data ();
  ExtractGridFaces (cells.data (), previous,
                    query.previous == PreviousState::Empty, n, query, pool,
                    out, emission);
}

void
Automaton::ExtractLodFaces (FaceList &out, int factor, const FaceQuery &query,
                            ThreadPool &pool) const
{
  factor = std::max (1, factor);
  const int lodSize = (n + factor - 1) / factor;
  std::vector<uint8_t> lod (static_cast<size_t> (lodSize) * lodSize * lodSize, 0);

  // Same visibility rules as the full grid
  const Section &section = query.section;
  const int axis = std::clamp (section.axis, 0, 2);
  int keepFrom = 0;
  int keepTo = n - 1;
  if (section.mode == SectionMode::Cut)
    keepTo = std::clamp (section.position, 0, n - 1);
  else if (section.mode == SectionMode::Slice)
    {
      keepFrom = std::clamp (section.position, 0, n - 1);
      keepTo = std::min (n - 1, keepFrom + std::max (1, section.thickness) - 1);
    }
  const CellFilter filter = query.filter;

  // A block takes the most prominent visible state inside it: alive first,
  // otherwise the freshest dying state
  pool.ParallelFor (lodSize, [&] (int begin, int end) {
    for (int bz = begin; bz < end; bz++)
      for (int by = 0; by < lodSize; by++)
        for (int bx = 0; bx < lodSize; bx++)
          {
            uint8_t best = 0;
            for (int z = bz * factor; z < std::min (n, (bz + 1) * factor); z++)
              for (int y = by * factor; y < std::min (n, (by + 1) * factor); y++)
                for (int x = bx * factor; x < std::min (n, (bx + 1) * factor);
                     x++)
                  {
                    uint8_t s = cells[Index (x, y, z)];
                    if (s == 0)
                      continue;
                    if (filter == CellFilter::AliveOnly && s != 1)
                      continue;
                    if (filter == CellFilter::DyingOnly && s < 2)
                      continue;
                    int c = axis == 0 ? x : (axis == 1 ? y : z);
                    if (c < keepFrom || c > keepTo)
                      continue;
                    if (s == 1 || best == 0 || (best != 1 && s < best))
                      best = s;
                  }
            lod[(static_cast<size_t> (bz) * lodSize + by) * lodSize + bx] = best;
          }
  });

  FaceQuery lodQuery;
  lodQuery.allFaces = false;
  lodQuery.previous = PreviousState::Same;
  ExtractGridFaces (lod.data (), lod.data (), false, lodSize, lodQuery, pool,
                    out, nullptr);
}
