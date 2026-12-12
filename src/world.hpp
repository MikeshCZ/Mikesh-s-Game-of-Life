#pragma once
#include "automaton.hpp"
#include "rules.hpp"
#include "thread_pool.hpp"
#include <cstdint>
#include <future>
#include <raylib.h>
#include <vector>

// One manual change of a cell
struct CellEdit
{
  int x, y, z;
  uint8_t state;
};

// Result of shooting a ray into the grid
struct CellHit
{
  int cell[3];     // first visible cell along the ray
  int previous[3]; // the cell just before it (where a new cell would go)
  int normal[3];   // face of `cell` the ray entered through
  float distance;  // along the ray, in cells
};

// Owns the automaton and runs generations in the background, so rendering
// stays smooth even with large grids. Also keeps the list of visible faces
// for the renderer and the timing of the transition between generations.
class World
{
public:
  // layers: 1 = a single horizontal plane (the 2D game), else a cube
  World (int size, int layers, const Rule &rule, ThreadPool &pool);
  World (const World &) = delete;
  World &operator= (const World &) = delete;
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
  // seed 0 = a new random seed every time
  void Randomize (float coreFraction, float density, unsigned int seed = 0);
  void SetCell (int x, int y, int z, uint8_t state);
  // Apply many edits with a single rebuild of the faces
  void ApplyEdits (const std::vector<CellEdit> &edits);
  // One horizontal (y) layer of the shown generation (size * size states,
  // index z * size + x) / replace a layer; states that the given number of
  // states doesn't have die
  std::vector<uint8_t> Layer (int y) const;
  void SetLayer (int y, const std::vector<uint8_t> &states, int stateCount);

  // --- Reading the shown generation (safe while the next one is computed)
  uint8_t ShownState (int x, int y, int z) const;
  bool IsInside (int x, int y, int z) const;
  // Would a cell at this position be visible (state, filter and section)?
  bool IsShown (int x, int y, int z) const;
  // Ray in grid coordinates (1 unit = 1 cell, origin at the grid corner).
  // Finds the first shown cell within maxDistance cells.
  bool Raycast (Vector3 origin, Vector3 direction, float maxDistance,
                CellHit &hit) const;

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
  // Where the camera is (grid coordinates, 1 unit = 1 cell) and whether the
  // cells are seen through (x-ray). Faces nobody can see are left out while
  // the camera is outside the cells and the x-ray is off.
  void SetViewer (Vector3 gridPosition, bool xray);
  void SetTransitions (bool enabled) { transitions = enabled; }
  bool Transitions () const { return transitions; }

  // --- Render data ---
  // True once after the face list changed
  bool TakeFacesChanged ();
  const FaceList &Faces () const { return faces; }
  // Coarse faces for the floor reflection (only for grids of 128 and more,
  // otherwise LodFactor () is 1 and the list is empty)
  const FaceList &LodFaces () const { return lodFaces; }
  int LodFactor () const { return lodFactor; }
  const Emission &GetEmission () const { return emission; }
  // 0 right after a new generation arrived, 1 when the transition is done
  float TransitionProgress () const;

  // --- Info ---
  int Size () const { return automaton.Size (); }
  int Height () const { return automaton.Height (); }
  bool IsPlanar () const { return automaton.IsPlanar (); }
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
  // Extract the shown faces again (e.g. other culling), keeping the running
  // transition
  void RefreshFaces ();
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

  PreviousState shownPrevious = PreviousState::Same; // of the shown faces
  PreviousState jobPrevious = PreviousState::Same;
  std::future<void> job;              // background generation
  float jobMs = 0.0f;                 // written by the job
  FaceList faces;                     // shown by the renderer
  FaceList jobFaces;                  // written by the job
  FaceList lodFaces;                  // coarse version for reflections
  FaceList jobLodFaces;               // written by the job
  int lodFactor = 1;
  Emission emission;                  // light of the shown faces
  Emission jobEmission;               // written by the job
  std::vector<uint8_t> shown;         // copy of the shown generation
  std::vector<uint8_t> jobShown;      // written by the job
  bool facesChanged = true;
};
