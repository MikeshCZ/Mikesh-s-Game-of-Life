#include "rules.hpp"
#include <cctype>
#include <sstream>

namespace
{
// Parse "2,6,9" / "4-6" / "" into a neighbour-count bit mask
bool
ParseSet (const std::string &text, uint32_t &mask)
{
  mask = 0;
  std::string item;
  std::istringstream stream (text);
  while (std::getline (stream, item, ','))
    {
      // trim
      size_t first = item.find_first_not_of (" \t");
      size_t last = item.find_last_not_of (" \t");
      if (first == std::string::npos)
        {
          continue;
        }
      item = item.substr (first, last - first + 1);

      size_t dash = item.find ('-');
      try
        {
          size_t used = 0;
          int from = 0;
          int to = 0;
          if (dash == std::string::npos)
            {
              from = to = std::stoi (item, &used);
              if (used != item.size ())
                return false;
            }
          else
            {
              std::string a = item.substr (0, dash);
              std::string b = item.substr (dash + 1);
              from = std::stoi (a, &used);
              if (used != a.size ())
                return false;
              to = std::stoi (b, &used);
              if (used != b.size ())
                return false;
            }
          if (from < 0 || to > Rule::MaxNeighbours || from > to)
            {
              return false;
            }
          for (int i = from; i <= to; i++)
            {
              mask |= 1u << i;
            }
        }
      catch (...)
        {
          return false;
        }
    }
  return true;
}

// Bit mask back to the compact "2,6,9-12" form
std::string
FormatSet (uint32_t mask)
{
  std::string out;
  int i = 0;
  while (i <= Rule::MaxNeighbours)
    {
      if (!(mask & (1u << i)))
        {
          i++;
          continue;
        }
      int start = i;
      while (i + 1 <= Rule::MaxNeighbours && (mask & (1u << (i + 1))))
        {
          i++;
        }
      if (!out.empty ())
        out += ',';
      out += std::to_string (start);
      if (i > start)
        out += '-' + std::to_string (i);
      i++;
    }
  return out;
}

Rule
Preset (const char *name, const char *text, float seedCore,
        float seedDensity)
{
  Rule rule;
  Rule::Parse (text, rule);
  rule.name = name;
  rule.seedCore = seedCore;
  rule.seedDensity = seedDensity;
  return rule;
}
}

int
Rule::MaxCount (bool planar) const
{
  if (neighbourhood == Neighbourhood::VonNeumann)
    return planar ? 4 : 6;
  return planar ? 8 : 26;
}

void
Rule::Limit (bool planar)
{
  const uint32_t mask = (1u << (MaxCount (planar) + 1)) - 1u;
  survive &= mask;
  born &= mask;
}

std::string
Rule::ToString () const
{
  return FormatSet (survive) + "/" + FormatSet (born) + "/"
         + std::to_string (states) + "/"
         + (neighbourhood == Neighbourhood::Moore ? "M" : "N");
}

bool
Rule::Parse (const std::string &text, Rule &out)
{
  std::vector<std::string> parts;
  std::string part;
  std::istringstream stream (text);
  while (std::getline (stream, part, '/'))
    {
      parts.push_back (part);
    }
  if (parts.size () < 3 || parts.size () > 4)
    {
      return false;
    }

  Rule rule;
  if (!ParseSet (parts[0], rule.survive) || !ParseSet (parts[1], rule.born))
    {
      return false;
    }

  try
    {
      size_t used = 0;
      rule.states = std::stoi (parts[2], &used);
    }
  catch (...)
    {
      return false;
    }
  if (rule.states < 2 || rule.states > MaxStates)
    {
      return false;
    }

  if (parts.size () == 4)
    {
      std::string n;
      for (char c : parts[3])
        {
          if (!std::isspace (static_cast<unsigned char> (c)))
            n += static_cast<char> (std::toupper (static_cast<unsigned char> (c)));
        }
      if (n == "M" || n == "MOORE")
        rule.neighbourhood = Neighbourhood::Moore;
      else if (n == "N" || n == "VN" || n == "NEUMANN")
        rule.neighbourhood = Neighbourhood::VonNeumann;
      else
        return false;
    }

  if (rule.neighbourhood == Neighbourhood::VonNeumann)
    {
      // Only 0..6 neighbours are possible
      rule.survive &= 0x7Fu;
      rule.born &= 0x7Fu;
    }

  rule.name = out.name;
  rule.seedCore = out.seedCore;
  rule.seedDensity = out.seedDensity;
  out = rule;
  return true;
}

const std::vector<Rule> &
RulePresets (bool planar)
{
  // Classic 2D rules (Life-like and "Generations" rules)
  static const std::vector<Rule> planarPresets = {
    Preset ("Conway's Life", "2-3/3/2/M", 0.8f, 0.3f),
    Preset ("HighLife", "2-3/3,6/2/M", 0.8f, 0.3f),
    Preset ("Day & Night", "3-4,6-8/3,6-8/2/M", 0.8f, 0.5f),
    Preset ("Seeds", "/2/2/M", 0.1f, 0.3f),
    Preset ("Life without Death", "0-8/3/2/M", 0.3f, 0.2f),
    Preset ("Maze", "1-5/3/2/M", 0.15f, 0.35f),
    Preset ("Coral", "4-8/3/2/M", 0.3f, 0.3f),
    Preset ("2x2", "1-2,5/3,6/2/M", 0.8f, 0.3f),
    Preset ("Diamoeba", "5-8/3,5-8/2/M", 0.5f, 0.5f),
    Preset ("Brian's Brain", "/2/3/M", 0.6f, 0.3f),
    Preset ("Star Wars", "3-5/2/4/M", 0.6f, 0.3f),
    Preset ("Frogs", "1-2/3-4/3/M", 0.6f, 0.3f),
    Preset ("Sticks", "3-6/2/6/M", 0.6f, 0.3f),
    Preset ("Lava", "1-5/4-8/8/M", 0.6f, 0.4f),
  };
  if (planar)
    return planarPresets;

  // Well known 3D rules (mostly collected by Softology / Jason Rampe) with a
  // random fill that suits them (core size, density)
  static const std::vector<Rule> presets = {
    Preset ("445", "4/4/5/M", 0.30f, 0.30f),
    Preset ("Amoeba", "9-26/5-7,12-13,15/5/M", 0.15f, 0.5f),
    Preset ("Architecture", "4-6/3/2/M", 0.15f, 0.5f),
    Preset ("Builder", "2,6,9/4,6,8-9/10/M", 0.20f, 0.4f),
    Preset ("Clouds", "13-26/13-14,17-19/2/M", 1.0f, 0.5f),
    Preset ("Coral", "5-8/6-7,9,12/4/M", 0.15f, 0.5f),
    Preset ("Crystal Growth", "0-6/1,3/2/N", 0.08f, 0.6f),
    Preset ("Diamond Growth", "5-6/1-3/7/N", 0.20f, 0.3f),
    Preset ("Expanding Shell",
            "6,7-9,11,13,15-16,18/6-10,13-14,16,18-19,22-25/5/M", 0.10f,
            0.5f),
    Preset ("Life 3D (B5/S45)", "4-5/5/2/M", 1.0f, 0.2f),
    Preset ("Pulse Waves", "3/1-3/10/M", 0.10f, 0.5f),
    Preset ("Pyroclastic", "4-7/6-8/10/M", 0.15f, 0.5f),
    Preset ("Shells",
            "3,5,7,9,11,15,17,19,21,23-24,26/3,6,8-9,11,14-17,19,24/7/M",
            0.10f, 0.5f),
    Preset ("Slow Decay", "1,4,8,11,13-26/13-26/5/M", 1.0f, 0.5f),
    Preset ("Stable Structures", "13-26/14-19/2/M", 1.0f, 0.5f),
    Preset ("von Neumann Builder", "1-3/1,4-5/5/N", 0.10f, 0.5f),
  };
  return presets;
}

int
FindPreset (const Rule &rule, bool planar)
{
  const auto &presets = RulePresets (planar);
  for (size_t i = 0; i < presets.size (); i++)
    {
      const Rule &p = presets[i];
      if (p.survive == rule.survive && p.born == rule.born
          && p.states == rule.states && p.neighbourhood == rule.neighbourhood)
        {
          return static_cast<int> (i);
        }
    }
  return -1;
}
