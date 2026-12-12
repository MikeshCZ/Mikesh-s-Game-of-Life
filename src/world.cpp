#include "world.hpp"
#include <algorithm>
#include <chrono>
#include <random>

namespace
{
// Cells growing in after a random fill
constexpr float SpawnDuration = 0.6f;
}

World::World (int size, const Rule &rule, ThreadPool &pool)
    : pool (pool), automaton (size), rule (rule)
{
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
  job = std::async (std::launch::async, [this, ruleCopy, wrap, jobQuery] {
    SetHighThreadPriority ();
    auto start = std::chrono::steady_clock::now ();
    automaton.Step (ruleCopy, wrap, pool);
    automaton.ExtractFaces (jobFaces, jobQuery, pool, &jobEmission);
    auto end = std::chrono::steady_clock::now ();
    jobMs = std::chrono::duration<float, std::milli> (end - start).count ();
  });
}

void
World::Collect ()
{
  job.get ();
  faces.swap (jobFaces);
  std::swap (emission, jobEmission);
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
  stats = automaton.Stats ();
  facesChanged = true;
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
World::Randomize (float coreFraction, float density)
{
  Finish ();
  automaton.Clear ();
  std::random_device rd;
  automaton.FillRandom (coreFraction, density, rd ());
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

bool
World::TakeFacesChanged ()
{
  bool changed = facesChanged;
  facesChanged = false;
  return changed;
}
