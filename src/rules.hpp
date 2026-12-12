#pragma once
#include <cstdint>
#include <string>
#include <vector>

// Which cells count as neighbours
enum class Neighbourhood
{
  Moore,     // 26 neighbours (faces, edges and corners of the cube)
  VonNeumann // 6 neighbours (faces only)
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

  // "4/4/5/M"
  std::string ToString () const;
  // Parse the text form; returns false (and leaves `out` untouched) on error.
  // The name and the recommended fill of `out` are kept.
  static bool Parse (const std::string &text, Rule &out);
};

// Built-in rule presets
const std::vector<Rule> &RulePresets ();

// Index of the preset with the same rule (ignoring the name), or -1
int FindPreset (const Rule &rule);
