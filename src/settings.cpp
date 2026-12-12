#include "settings.hpp"
#include "automaton.hpp"
#include "rules.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>

namespace
{
const char *ConfigFile = "config.ini";

std::string
Trim (const std::string &s)
{
  size_t first = s.find_first_not_of (" \t\r\n");
  if (first == std::string::npos)
    return "";
  size_t last = s.find_last_not_of (" \t\r\n");
  return s.substr (first, last - first + 1);
}

bool
ToBool (const std::string &value)
{
  return value == "true" || value == "1" || value == "yes" || value == "on";
}

// Choices written as words: names[i] is choice i
const char *const CameraModes[] = { "orbit", "flight", "cinematic" };
const char *const CellFilters[] = { "all", "alive", "dying" };
const char *const SectionModes[] = { "off", "cut", "slice" };
const char *const Axes[] = { "x", "y", "z" };

// Index of a word in names (a number is also accepted), throws when unknown
template <size_t N>
int
ToChoice (const std::string &value, const char *const (&names)[N])
{
  for (size_t i = 0; i < N; i++)
    {
      if (value == names[i])
        return static_cast<int> (i);
    }
  return std::stoi (value);
}

template <size_t N>
const char *
ChoiceName (int index, const char *const (&names)[N])
{
  return names[std::clamp (index, 0, static_cast<int> (N) - 1)];
}
}

void
Settings::Startup ()
{
  if (!LoadSettings (ConfigFile))
    {
      std::cerr << "Using default settings" << std::endl;
    }
  Validate ();
  SaveSettings (ConfigFile);
}

void
Settings::Validate ()
{
  width = std::clamp (width, 640, 7680);
  height = std::clamp (height, 360, 4320);
  fps = std::clamp (fps, 0, 1000);
  gridSize = std::clamp (gridSize, Automaton::MinSize, Automaton::MaxSize);
  simSpeed = std::clamp (simSpeed, 0.0f, 60.0f); // fastest step of the UI
  auto clamp = [] (float &value, SettingRange range) {
    value = std::clamp (value, range.min, range.max);
  };
  clamp (randomCore, Ranges::RandomCore);
  clamp (randomDensity, Ranges::RandomDensity);
  clamp (randomCore2D, Ranges::RandomCore);
  clamp (randomDensity2D, Ranges::RandomDensity);
  clamp (renderScale, Ranges::RenderScale);
  clamp (bloomStrength, Ranges::Bloom);
  clamp (exposure, Ranges::Exposure);
  clamp (xrayStrength, Ranges::Xray);
  clamp (fogDensity, Ranges::Fog);
  clamp (cellLightStrength, Ranges::CellLight);
  clamp (labLightStrength, Ranges::LabLight);
  clamp (cellGap, Ranges::CellGap);
  clamp (mouseSensitivity, Ranges::MouseSensitivity);
  clamp (fov, Ranges::Fov);
  clamp (gridOpacity, Ranges::GridOpacity);
  clamp (gridWidth, Ranges::GridWidth);
  cameraMode = std::clamp (cameraMode, 0, 2);
  cellFilter = std::clamp (cellFilter, 0, 2);
  sectionMode = std::clamp (sectionMode, 0, 2);
  sectionAxis = std::clamp (sectionAxis, 0, 2);
  // (the position is clamped to the grid when the world is made)
  sectionPosition = std::clamp (sectionPosition, -1, Automaton::MaxSize - 1);
  sectionThickness = std::clamp (sectionThickness, 1, 16);

  Rule parsed;
  if (!Rule::Parse (rule, parsed))
    {
      std::cerr << "Invalid rule '" << rule << "' in " << ConfigFile
                << ", using the default" << std::endl;
      rule = Settings{}.rule;
    }
  if (!Rule::Parse (rule2D, parsed))
    {
      std::cerr << "Invalid rule2D '" << rule2D << "' in " << ConfigFile
                << ", using the default" << std::endl;
      rule2D = Settings{}.rule2D;
    }
}

void
Settings::SaveSettings (const std::string &filename) const
{
  std::ofstream file (filename);
  if (!file.is_open ())
    {
      std::cerr << "Unable to open file for writing: " << filename
                << std::endl;
      return;
    }
  auto b = [] (bool v) { return v ? "true" : "false"; };

  file << "# Mikesh's Game of Life 3D\n";
  file << "\n# Window\n";
  file << "width: " << width << "\n";
  file << "height: " << height << "\n";
  file << "fps: " << fps << "\n";
  file << "vsync: " << b (vsync) << "\n";
  file << "fullscreen: " << b (fullscreen) << "\n";
  file << "music: " << b (music) << "\n";
  file << "playIntro: " << b (playIntro) << "\n";
  file << "\n# Simulation\n";
  file << "gridSize: " << gridSize << "\n";
  file << "mode2D: " << b (mode2D) << "\n";
  file << "rule: " << rule << "\n";
  file << "rule2D: " << rule2D << "\n";
  file << "wrapEdges: " << b (wrapEdges) << "\n";
  file << "simSpeed: " << simSpeed << "\n";
  file << "randomCore: " << randomCore << "\n";
  file << "randomDensity: " << randomDensity << "\n";
  file << "randomCore2D: " << randomCore2D << "\n";
  file << "randomDensity2D: " << randomDensity2D << "\n";
  file << "\n# Graphics\n";
  file << "renderScale: " << renderScale << "\n";
  file << "bloomStrength: " << bloomStrength << "\n";
  file << "exposure: " << exposure << "\n";
  file << "fxaa: " << b (fxaa) << "\n";
  file << "transitions: " << b (transitions) << "\n";
  file << "xrayStrength: " << xrayStrength << "\n";
  file << "reflections: " << b (reflections) << "\n";
  file << "fogDensity: " << fogDensity << "\n";
  file << "cellLightStrength: " << cellLightStrength << "\n";
  file << "labLightStrength: " << labLightStrength << "\n";
  file << "\n# Look and controls\n";
  file << "cellGap: " << cellGap << "\n";
  file << "mouseSensitivity: " << mouseSensitivity << "\n";
  file << "invertMouseY: " << b (invertMouseY) << "\n";
  file << "fov: " << fov << "\n";
  file << "\n# View\n";
  file << "cameraMode: " << ChoiceName (cameraMode, CameraModes) << "\n";
  file << "autoRotate: " << b (autoRotate) << "\n";
  file << "orthographic: " << b (orthographic) << "\n";
  file << "cellFilter: " << ChoiceName (cellFilter, CellFilters) << "\n";
  file << "xray: " << b (xray) << "\n";
  file << "sectionMode: " << ChoiceName (sectionMode, SectionModes) << "\n";
  file << "sectionAxis: " << ChoiceName (sectionAxis, Axes) << "\n";
  file << "sectionPosition: " << sectionPosition << "\n";
  file << "sectionThickness: " << sectionThickness << "\n";
  file << "gridOpacity: " << gridOpacity << "\n";
  file << "gridWidth: " << gridWidth << "\n";
}

bool
Settings::LoadSettings (const std::string &filename)
{
  std::ifstream file (filename);
  if (!file.is_open ())
    {
      std::cerr << "Unable to open file for reading: " << filename
                << std::endl;
      return false;
    }

  std::string line;
  while (std::getline (file, line))
    {
      line = Trim (line);
      if (line.empty () || line[0] == '#' || line[0] == ';')
        continue;

      size_t colon = line.find (':');
      if (colon == std::string::npos)
        continue;
      std::string key = Trim (line.substr (0, colon));
      std::string value = Trim (line.substr (colon + 1));

      try
        {
          if (key == "width")
            width = std::stoi (value);
          else if (key == "height")
            height = std::stoi (value);
          else if (key == "fps")
            fps = std::stoi (value);
          else if (key == "vsync")
            vsync = ToBool (value);
          else if (key == "fullscreen")
            fullscreen = ToBool (value);
          else if (key == "music")
            music = ToBool (value);
          else if (key == "playIntro")
            playIntro = ToBool (value);
          else if (key == "gridSize")
            gridSize = std::stoi (value);
          else if (key == "rule")
            rule = value;
          else if (key == "rule2D")
            rule2D = value;
          else if (key == "mode2D")
            mode2D = ToBool (value);
          else if (key == "wrapEdges")
            wrapEdges = ToBool (value);
          else if (key == "simSpeed")
            simSpeed = std::stof (value);
          else if (key == "randomCore")
            randomCore = std::stof (value);
          else if (key == "randomDensity")
            randomDensity = std::stof (value);
          else if (key == "randomCore2D")
            randomCore2D = std::stof (value);
          else if (key == "randomDensity2D")
            randomDensity2D = std::stof (value);
          else if (key == "renderScale")
            renderScale = std::stof (value);
          else if (key == "bloomStrength")
            bloomStrength = std::stof (value);
          else if (key == "exposure")
            exposure = std::stof (value);
          else if (key == "fxaa")
            fxaa = ToBool (value);
          else if (key == "transitions")
            transitions = ToBool (value);
          else if (key == "xrayStrength")
            xrayStrength = std::stof (value);
          else if (key == "reflections")
            reflections = ToBool (value);
          else if (key == "fogDensity")
            fogDensity = std::stof (value);
          else if (key == "cellLightStrength")
            cellLightStrength = std::stof (value);
          else if (key == "labLightStrength")
            labLightStrength = std::stof (value);
          else if (key == "cellGap")
            cellGap = std::stof (value);
          else if (key == "mouseSensitivity")
            mouseSensitivity = std::stof (value);
          else if (key == "invertMouseY")
            invertMouseY = ToBool (value);
          else if (key == "fov")
            fov = std::stof (value);
          else if (key == "cameraMode")
            cameraMode = ToChoice (value, CameraModes);
          else if (key == "autoRotate")
            autoRotate = ToBool (value);
          else if (key == "orthographic")
            orthographic = ToBool (value);
          else if (key == "cellFilter")
            cellFilter = ToChoice (value, CellFilters);
          else if (key == "xray")
            xray = ToBool (value);
          else if (key == "sectionMode")
            sectionMode = ToChoice (value, SectionModes);
          else if (key == "sectionAxis")
            sectionAxis = ToChoice (value, Axes);
          else if (key == "sectionPosition")
            sectionPosition = std::stoi (value);
          else if (key == "sectionThickness")
            sectionThickness = std::stoi (value);
          else if (key == "gridOpacity")
            gridOpacity = std::stof (value);
          else if (key == "gridWidth")
            gridWidth = std::stof (value);
          // Unknown keys (e.g. from the old 2D version or the removed "msaa")
          // are ignored
        }
      catch (...)
        {
          std::cerr << "Invalid value for '" << key << "' in " << filename
                    << std::endl;
        }
    }
  return true;
}
