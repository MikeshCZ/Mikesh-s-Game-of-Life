#include "world.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>

namespace
{
// Cells growing in after a random fill
constexpr float SpawnDuration = 0.6f;
}

World::World (int size, int layers, const Rule &rule, ThreadPool &pool)
    : pool (pool), automaton (size, layers), rule (rule)
{
  // Reflections are blurry and half resolution: about 64^3 is plenty
  lodFactor = automaton.Size () >= 128 ? automaton.Size () / 64 : 1;
  Rebuild (PreviousState::Same);
}

World::~World ()
{
  if (job.valid ())
    {
      job.wait ();
    }
}

void
World::Update (float dt)
{
  sinceChange += dt;

  // Take over a finished generation
  if (job.valid ()
      && job.wait_for (std::chrono::seconds (0)) == std::future_status::ready)
    {
      Collect ();
      if (IsEmpty ())
        {
          running = false;
        }
    }

  if (!running && !singleStep)
    {
      timer = 0.0f;
      return;
    }

  timer += dt;
  float interval = speed > 0.0f ? 1.0f / speed : 0.0f;
  if (!job.valid () && (singleStep || timer >= interval))
    {
      // Don't try to catch up after a slow generation, just keep the pace
      timer = (timer >= 2.0f * interval) ? 0.0f : timer - interval;
      singleStep = false;
      Launch ();
    }
}

float
World::TransitionDuration () const
{
  if (!transitions)
    return 0.0f;
  // Single steps get a comfortable transition, running simulations use most
  // of the time between generations
  if (!running)
    return 0.35f;
  if (speed <= 0.0f)
    return 0.0f;
  return std::min (0.75f / speed, 0.6f);
}

float
World::TransitionProgress () const
{
  if (lastDuration <= 0.0f)
    return 1.0f;
  return std::min (sinceChange / lastDuration, 1.0f);
}

void
World::Launch ()
{
  Rule ruleCopy = rule;
  bool wrap = wrapEdges;
  FaceQuery jobQuery = query;
  jobQuery.previous
      = transitions ? PreviousState::LastStep : PreviousState::Same;
  jobPrevious = jobQuery.previous;
  job = std::async (std::launch::async, [this, ruleCopy, wrap, jobQuery] {
    SetHighThreadPriority ();
    auto start = std::chrono::steady_clock::now ();
    automaton.Step (ruleCopy, wrap, pool);
    automaton.ExtractFaces (jobFaces, jobQuery, pool, &jobEmission);
    if (lodFactor > 1)
      automaton.ExtractLodFaces (jobLodFaces, lodFactor, jobQuery, pool);
    jobShown = automaton.Cells ();
    auto end = std::chrono::steady_clock::now ();
    jobMs = std::chrono::duration<float, std::milli> (end - start).count ();
  });
}

void
World::Collect ()
{
  job.get ();
  std::swap (faces, jobFaces);
  shownPrevious = jobPrevious;
  std::swap (lodFaces, jobLodFaces);
  std::swap (emission, jobEmission);
  shown.swap (jobShown);
  stats = automaton.Stats ();
  lastStepMs = jobMs;
  generation++;
  facesChanged = true;
  sinceChange = 0.0f;
  lastDuration = TransitionDuration ();
}

void
World::Finish ()
{
  if (job.valid ())
    {
      Collect ();
    }
}

void
World::Rebuild (PreviousState previous)
{
  Finish ();
  automaton.RecountStats (pool);
  FaceQuery rebuildQuery = query;
  rebuildQuery.previous = previous;
  automaton.ExtractFaces (faces, rebuildQuery, pool, &emission);
  if (lodFactor > 1)
    automaton.ExtractLodFaces (lodFaces, lodFactor, rebuildQuery, pool);
  shown = automaton.Cells ();
  stats = automaton.Stats ();
  facesChanged = true;
  shownPrevious = previous;
  if (previous == PreviousState::Empty && transitions)
    {
      sinceChange = 0.0f;
      lastDuration = SpawnDuration;
    }
  else
    {
      // Nothing to animate
      lastDuration = 0.0f;
    }
}

void
World::RefreshFaces ()
{
  // A running generation changes the previous state, take it over first
  Finish ();
  FaceQuery refreshQuery = query;
  refreshQuery.previous = shownPrevious;
  automaton.ExtractFaces (faces, refreshQuery, pool, &emission);
  if (lodFactor > 1)
    automaton.ExtractLodFaces (lodFaces, lodFactor, refreshQuery, pool);
  facesChanged = true;
}

void
World::Start ()
{
  if (!IsEmpty ())
    {
      running = true;
    }
}

void
World::Stop ()
{
  running = false;
  singleStep = false;
}

void
World::StepOnce ()
{
  if (!running && !IsEmpty ())
    {
      singleStep = true;
    }
}

void
World::SetSpeed (float generationsPerSecond)
{
  speed = generationsPerSecond;
}

void
World::Clear ()
{
  Finish ();
  automaton.Clear ();
  generation = 0;
  Rebuild (PreviousState::Same);
}

void
World::Randomize (float coreFraction, float density, unsigned int seed)
{
  Finish ();
  automaton.Clear ();
  if (seed == 0)
    {
      std::random_device rd;
      seed = rd ();
    }
  automaton.FillRandom (coreFraction, density, seed);
  generation = 0;
  Rebuild (PreviousState::Empty);
}

void
World::SetCell (int x, int y, int z, uint8_t state)
{
  Finish ();
  automaton.Set (x, y, z, state);
  Rebuild (PreviousState::Same);
}

void
World::ApplyEdits (const std::vector<CellEdit> &edits)
{
  if (edits.empty ())
    return;
  Finish ();
  for (const CellEdit &e : edits)
    {
      automaton.Set (e.x, e.y, e.z, e.state);
    }
  Rebuild (PreviousState::Same);
}

bool
World::IsInside (int x, int y, int z) const
{
  return automaton.IsInside (x, y, z);
}

std::vector<uint8_t>
World::Layer (int y) const
{
  const int n = automaton.Size ();
  std::vector<uint8_t> layer (static_cast<size_t> (n) * n, 0);
  if (y < 0 || y >= automaton.Height () || shown.empty ())
    return layer;
  for (int z = 0; z < n; z++)
    for (int x = 0; x < n; x++)
      layer[static_cast<size_t> (z) * n + x] = ShownState (x, y, z);
  return layer;
}

void
World::SetLayer (int y, const std::vector<uint8_t> &states, int stateCount)
{
  const int n = automaton.Size ();
  if (y < 0 || y >= automaton.Height ()
      || states.size () != static_cast<size_t> (n) * n)
    return;
  Finish ();
  for (int z = 0; z < n; z++)
    for (int x = 0; x < n; x++)
      {
        uint8_t s = states[static_cast<size_t> (z) * n + x];
        automaton.Set (x, y, z, s < stateCount ? s : 0);
      }
  Rebuild (PreviousState::Same);
}

uint8_t
World::ShownState (int x, int y, int z) const
{
  if (!IsInside (x, y, z) || shown.empty ())
    return 0;
  const size_t n = static_cast<size_t> (automaton.Size ());
  const size_t h = static_cast<size_t> (automaton.Height ());
  return shown[(z * h + y) * n + x];
}

bool
World::IsShown (int x, int y, int z) const
{
  uint8_t s = ShownState (x, y, z);
  switch (query.filter)
    {
    case CellFilter::AliveOnly:
      if (s != 1)
        return false;
      break;
    case CellFilter::DyingOnly:
      if (s < 2)
        return false;
      break;
    default:
      if (s == 0)
        return false;
      break;
    }
  const Section &sec = query.section;
  if (sec.mode == SectionMode::Off)
    return true;
  int c = sec.axis == 0 ? x : (sec.axis == 1 ? y : z);
  if (sec.mode == SectionMode::Cut)
    return c <= sec.position;
  return c >= sec.position && c < sec.position + std::max (1, sec.thickness);
}

bool
World::Raycast (Vector3 origin, Vector3 direction, float maxDistance,
                CellHit &hit) const
{
  const float n = static_cast<float> (automaton.Size ());
  const float extent[3] = { n, static_cast<float> (automaton.Height ()), n };
  const float o[3] = { origin.x, origin.y, origin.z };
  float d[3] = { direction.x, direction.y, direction.z };
  float len = std::sqrt (d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
  if (len < 1e-6f)
    return false;
  for (float &c : d)
    c /= len;

  // Clip the ray against the grid box [0, n]^3
  float tEnter = 0.0f;
  float tExit = maxDistance;
  for (int a = 0; a < 3; a++)
    {
      if (std::fabs (d[a]) < 1e-8f)
        {
          if (o[a] < 0.0f || o[a] > extent[a])
            return false;
          continue;
        }
      float t0 = (0.0f - o[a]) / d[a];
      float t1 = (extent[a] - o[a]) / d[a];
      if (t0 > t1)
        std::swap (t0, t1);
      tEnter = std::max (tEnter, t0);
      tExit = std::min (tExit, t1);
    }
  if (tEnter > tExit)
    return false;

  // Amanatides & Woo voxel traversal
  float t = tEnter + 1e-4f;
  int cell[3];
  int step[3];
  float tMax[3];
  float tDelta[3];
  for (int a = 0; a < 3; a++)
    {
      float p = o[a] + d[a] * t;
      cell[a] = std::clamp (static_cast<int> (std::floor (p)), 0,
                            static_cast<int> (extent[a]) - 1);
      step[a] = d[a] > 0.0f ? 1 : (d[a] < 0.0f ? -1 : 0);
      if (step[a] != 0)
        {
          float boundary = static_cast<float> (cell[a] + (step[a] > 0 ? 1 : 0));
          tMax[a] = (boundary - o[a]) / d[a];
          tDelta[a] = std::fabs (1.0f / d[a]);
        }
      else
        {
          tMax[a] = 1e30f;
          tDelta[a] = 1e30f;
        }
    }

  // Face we entered the first cell through (the side of the grid box)
  int normal[3] = { 0, 0, 0 };
  {
    int entryAxis = 0;
    float best = -1e30f;
    for (int a = 0; a < 3; a++)
      {
        if (std::fabs (d[a]) < 1e-8f)
          continue;
        float t0 = ((d[a] > 0.0f ? 0.0f : extent[a]) - o[a]) / d[a];
        if (t0 > best)
          {
            best = t0;
            entryAxis = a;
          }
      }
    normal[entryAxis] = -step[entryAxis];
  }

  // The cell in front of the entry face (outside the grid)
  int previous[3] = { cell[0] + normal[0], cell[1] + normal[1],
                      cell[2] + normal[2] };

  const int maxSteps = automaton.Size () * 3 + 3;
  for (int i = 0; i < maxSteps; i++)
    {
      if (IsShown (cell[0], cell[1], cell[2]))
        {
          for (int a = 0; a < 3; a++)
            {
              hit.cell[a] = cell[a];
              hit.previous[a] = previous[a];
              hit.normal[a] = normal[a];
            }
          hit.distance = t;
          return true;
        }
      // Advance to the next cell
      int axis = 0;
      if (tMax[1] < tMax[axis])
        axis = 1;
      if (tMax[2] < tMax[axis])
        axis = 2;
      t = tMax[axis];
      if (t > tExit)
        return false;
      for (int a = 0; a < 3; a++)
        previous[a] = cell[a];
      cell[axis] += step[axis];
      tMax[axis] += tDelta[axis];
      normal[0] = normal[1] = normal[2] = 0;
      normal[axis] = -step[axis];
      if (cell[axis] < 0 || cell[axis] >= static_cast<int> (extent[axis]))
        return false;
    }
  return false;
}

void
World::SetRule (const Rule &newRule)
{
  // The running job keeps its own copy, the new rule applies from the next
  // generation on
  rule = newRule;
}

void
World::SetWrapEdges (bool wrap)
{
  wrapEdges = wrap;
}

void
World::SetFilter (CellFilter filter)
{
  if (query.filter != filter)
    {
      query.filter = filter;
      Rebuild (PreviousState::Same);
    }
}

void
World::SetSection (const Section &section)
{
  const Section &s = query.section;
  if (s.mode != section.mode || s.axis != section.axis
      || s.position != section.position || s.thickness != section.thickness)
    {
      query.section = section;
      Rebuild (PreviousState::Same);
    }
}

void
World::SetAllFaces (bool all)
{
  if (query.allFaces != all)
    {
      query.allFaces = all;
      Rebuild (PreviousState::Same);
    }
}

void
World::SetViewer (Vector3 p, bool xray)
{
  // Box of the cells that can be shown (the kept part of a section)
  const float n = static_cast<float> (automaton.Size ());
  float low[3] = { 0.0f, 0.0f, 0.0f };
  float high[3] = { n, static_cast<float> (automaton.Height ()), n };
  const Section &s = query.section;
  const int axis = std::clamp (s.axis, 0, 2);
  if (s.mode == SectionMode::Cut)
    {
      high[axis] = static_cast<float> (s.position + 1);
    }
  else if (s.mode == SectionMode::Slice)
    {
      low[axis] = static_cast<float> (s.position);
      high[axis] = static_cast<float> (s.position + std::max (1, s.thickness));
    }

  // Hidden faces are only hidden for a camera outside of that box. The
  // margin (in cells) is larger for switching culling on again, so moving
  // along the border doesn't rebuild the faces all the time.
  const float margin = query.cullHidden ? 0.5f : 1.5f;
  const float c[3] = { p.x, p.y, p.z };
  bool inside = true;
  for (int a = 0; a < 3; a++)
    {
      if (c[a] < low[a] - margin || c[a] > high[a] + margin)
        inside = false;
    }

  const bool cull = !xray && !inside;
  if (cull != query.cullHidden)
    {
      query.cullHidden = cull;
      RefreshFaces ();
    }
}

bool
World::TakeFacesChanged ()
{
  bool changed = facesChanged;
  facesChanged = false;
  return changed;
}
