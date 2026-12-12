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
