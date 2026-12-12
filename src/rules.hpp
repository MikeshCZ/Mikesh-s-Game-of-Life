#pragma once
#include <cstdint>
#include <string>
#include <vector>

// Which cells count as neighbours
enum class Neighbourhood
{
  Moore,     // 26 neighbours (faces, edges and corners of the cube), 8 in 2D
  VonNeumann // 6 neighbours (faces only), 4 in 2D
};

// Multi-state ("Generations") rule for a 3D cellular automaton.
//
// State 0 is dead, state 1 is alive and states 2 .. states-1 are dying cells
// that fade out one state per generation. Only alive cells count as
// neighbours.
//   - dead cell with a neighbour count in `born` becomes alive
//   - alive cell with a neighbour count in `survive` stays alive,
//     otherwise it starts dying (or dies immediately when states == 2)
//   - dying cell advances to the next state, after the last one it is dead
//
// Text form: "survive/born/states/neighbourhood", e.g. "4/4/5/M" or
// "9-26/5-7,12-13,15/5/M". Neighbourhood is M (Moore) or N (von Neumann).
// The same rules work in the 2D game (a single plane), with at most 8
// neighbours: Conway's Game of Life is "2-3/3/2/M".
struct Rule
{
  static constexpr int MaxStates = 32;
  static constexpr int MaxNeighbours = 26;

  std::string name;
  uint32_t survive = 0; // bit i set => survive with i alive neighbours
  uint32_t born = 0;    // bit i set => born with i alive neighbours
  int states = 2;       // 2 .. MaxStates
  Neighbourhood neighbourhood = Neighbourhood::Moore;

  // Recommended random fill for this rule (presets only, 0 = not set):
  // size of the random core relative to the grid and its density
  float seedCore = 0.0f;
  float seedDensity = 0.0f;

  // Most neighbours a cell can have (planar: the 2D game)
  int MaxCount (bool planar) const;
  // Drop the neighbour counts that can't happen
  void Limit (bool planar);

  // "4/4/5/M"
  std::string ToString () const;
  // Parse the text form; returns false (and leaves `out` untouched) on error.
  // The name and the recommended fill of `out` are kept.
  static bool Parse (const std::string &text, Rule &out);
};

// Built-in rule presets for the 3D cube or the 2D plane
const std::vector<Rule> &RulePresets (bool planar = false);

// Index of the preset with the same rule (ignoring the name), or -1
int FindPreset (const Rule &rule, bool planar = false);
