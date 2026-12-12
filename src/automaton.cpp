#include "automaton.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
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

void
Automaton::ExtractFaces (std::vector<PackedFace> &out, CellFilter filter,
                         bool allFaces, ThreadPool &pool) const
{
  const int size = n;
  auto visible = [filter] (uint8_t s) -> bool {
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

  static const int dirs[6][3] = { { 1, 0, 0 },  { -1, 0, 0 }, { 0, 1, 0 },
                                  { 0, -1, 0 }, { 0, 0, 1 },  { 0, 0, -1 } };

  // One output list per z slice keeps the result deterministic
  std::vector<std::vector<PackedFace> > slices (size);

  pool.ParallelFor (size, [&] (int begin, int end) {
    for (int z = begin; z < end; z++)
      {
        std::vector<PackedFace> &list = slices[z];
        for (int y = 0; y < size; y++)
          for (int x = 0; x < size; x++)
            {
              uint8_t s = cells[Index (x, y, z)];
              if (!visible (s))
                continue;

              bool neighbourVisible[6];
              int covered = 0;
              for (int d = 0; d < 6; d++)
                {
                  int nx = x + dirs[d][0];
                  int ny = y + dirs[d][1];
                  int nz = z + dirs[d][2];
                  bool v = nx >= 0 && ny >= 0 && nz >= 0 && nx < size
                           && ny < size && nz < size
                           && visible (cells[Index (nx, ny, nz)]);
                  neighbourVisible[d] = v;
                  covered += v;
                }
              if (covered == 6)
                continue; // fully enclosed, never visible

              const PackedFace base = static_cast<PackedFace> (x)
                                      | (static_cast<PackedFace> (y) << 8)
                                      | (static_cast<PackedFace> (z) << 16)
                                      | (static_cast<PackedFace> (s) << 27);
              for (int d = 0; d < 6; d++)
                {
                  if (allFaces || !neighbourVisible[d])
                    {
                      list.push_back (base
                                      | (static_cast<PackedFace> (d) << 24));
                    }
                }
            }
      }
  });

  size_t total = 0;
  for (const auto &slice : slices)
    total += slice.size ();
  out.clear ();
  out.reserve (total);
  for (const auto &slice : slices)
    out.insert (out.end (), slice.begin (), slice.end ());
}
