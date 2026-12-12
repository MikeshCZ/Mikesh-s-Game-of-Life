#pragma once
#include "automaton.hpp"
#include "rules.hpp"
#include "thread_pool.hpp"
#include <cstdint>
#include <future>
#include <vector>

// Owns the automaton and runs generations in the background, so rendering
// stays smooth even with large grids. Also keeps the list of visible faces
// for the renderer and the timing of the transition between generations.
class World
{
public:
  World (int size, const Rule &rule, ThreadPool &pool);
  ~World ();

  // Advance timers, collect finished generations and start new ones
  void Update (float dt);

  // --- Control ---
  void Start ();
  void Stop ();
  bool IsRunning () const { return running; }
  // Compute exactly one generation (when paused)
  void StepOnce ();
  // Generations per second; values <= 0 mean "as fast as possible"
  void SetSpeed (float generationsPerSecond);
  float Speed () const { return speed; }

  void Clear ();
  void Randomize (float coreFraction, float density);
  void SetCell (int x, int y, int z, uint8_t state);

  void SetRule (const Rule &rule);
  const Rule &GetRule () const { return rule; }
  void SetWrapEdges (bool wrap);
  bool WrapEdges () const { return wrapEdges; }

  // --- What is shown ---
  void SetFilter (CellFilter filter);
  CellFilter Filter () const { return query.filter; }
  void SetSection (const Section &section);
  const Section &GetSection () const { return query.section; }
  void SetAllFaces (bool allFaces);
  void SetTransitions (bool enabled) { transitions = enabled; }
  bool Transitions () const { return transitions; }

  // --- Render data ---
  // True once after the face list changed
  bool TakeFacesChanged ();
  const std::vector<FaceInstance> &Faces () const { return faces; }
  const Emission &GetEmission () const { return emission; }
  // 0 right after a new generation arrived, 1 when the transition is done
  float TransitionProgress () const;

  // --- Info ---
  int Size () const { return automaton.Size (); }
  uint64_t Generation () const { return generation; }
  void ResetGeneration () { generation = 0; }
  const AutomatonStats &Stats () const { return stats; }
  bool IsEmpty () const { return stats.alive == 0 && stats.dying == 0; }
  bool IsBusy () const { return job.valid (); }
  // Duration of the last background generation (simulation + faces) in ms
  float LastStepMs () const { return lastStepMs; }

private:
  // Wait for a running background generation and take over its result
  void Finish ();
  void Collect ();
  void Launch ();
  // Rebuild the face list on the calling thread (after edits)
  void Rebuild (PreviousState previous);
  float TransitionDuration () const;

  ThreadPool &pool;
  Automaton automaton;
  Rule rule;
  bool wrapEdges = false;
  FaceQuery query;
  bool transitions = true;

  bool running = false;
  bool singleStep = false;
  float speed = 10.0f;
  float timer = 0.0f;
  float sinceChange = 1000.0f; // seconds since the faces last changed
  float lastDuration = 0.0f;   // transition duration of the current faces
  uint64_t generation = 0;
  AutomatonStats stats;
  float lastStepMs = 0.0f;

  std::future<void> job;              // background generation
  float jobMs = 0.0f;                 // written by the job
  std::vector<FaceInstance> faces;    // shown by the renderer
  std::vector<FaceInstance> jobFaces; // written by the job
  Emission emission;                  // light of the shown faces
  Emission jobEmission;               // written by the job
  bool facesChanged = true;
};
