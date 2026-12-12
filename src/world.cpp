#include "world.hpp"
#include <chrono>
#include <random>

World::World (int size, const Rule &rule, ThreadPool &pool)
    : pool (pool), automaton (size), rule (rule)
{
  Rebuild ();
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

void
World::Launch ()
{
  Rule ruleCopy = rule;
  bool wrap = wrapEdges;
  CellFilter filterCopy = filter;
  bool all = allFaces;
  job = std::async (std::launch::async, [this, ruleCopy, wrap, filterCopy,
                                         all] {
    auto start = std::chrono::steady_clock::now ();
    automaton.Step (ruleCopy, wrap, pool);
    automaton.ExtractFaces (jobFaces, filterCopy, all, pool);
    auto end = std::chrono::steady_clock::now ();
    jobMs = std::chrono::duration<float, std::milli> (end - start).count ();
  });
}

void
World::Collect ()
{
  job.get ();
  faces.swap (jobFaces);
  stats = automaton.Stats ();
  lastStepMs = jobMs;
  generation++;
  facesChanged = true;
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
World::Rebuild ()
{
  Finish ();
  automaton.RecountStats (pool);
  automaton.ExtractFaces (faces, filter, allFaces, pool);
  stats = automaton.Stats ();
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
  Rebuild ();
}

void
World::Randomize (float coreFraction, float density)
{
  Finish ();
  automaton.Clear ();
  std::random_device rd;
  automaton.FillRandom (coreFraction, density, rd ());
  generation = 0;
  Rebuild ();
}

void
World::SetCell (int x, int y, int z, uint8_t state)
{
  Finish ();
  automaton.Set (x, y, z, state);
  Rebuild ();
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
World::SetFilter (CellFilter newFilter)
{
  if (filter != newFilter)
    {
      filter = newFilter;
      Rebuild ();
    }
}

void
World::SetAllFaces (bool all)
{
  if (allFaces != all)
    {
      allFaces = all;
      Rebuild ();
    }
}

bool
World::TakeFacesChanged ()
{
  bool changed = facesChanged;
  facesChanged = false;
  return changed;
}
