#pragma once
#include <string>

// Start-up settings stored in config.ini ("key: value" per line)
struct Settings
{
  // Window
  int width = 1600;
  int height = 900;
  int fps = 0;           // frame rate limit, 0 = unlimited (vsync decides)
  bool vsync = true;
  bool fullscreen = false;
  bool msaa = true;      // 4x multisample anti-aliasing
  bool music = true;
  bool playIntro = true;

  // Simulation
  int gridSize = 128;           // cells along one edge of the cube (16-256)
  std::string rule = "4/4/5/M"; // survive/born/states/neighbourhood
  bool wrapEdges = false;       // cells on opposite faces are neighbours
  float simSpeed = 10.0f;       // generations per second, 0 = max
  float randomCore = 0.35f;     // random fill: core size relative to grid
  float randomDensity = 0.35f;  // random fill: probability of alive cell

  // Graphics
  float renderScale = 1.0f;     // internal resolution (0.5 - 1.0)
  float bloomStrength = 0.12f;  // 0 = bloom off
  float exposure = 1.0f;
  bool fxaa = true;             // anti-aliasing
  bool transitions = true;      // smooth transition between generations
  float xrayStrength = 0.35f;   // brightness of the x-ray view
  bool reflections = true;      // mirror image in the laboratory floor
  float fogDensity = 0.0005f;   // volumetric fog, 0 = off
  float cellLightStrength = 1.0f; // how much the cells light the lab
  float labLightStrength = 1.0f;  // ceiling lights of the lab

  // Look and controls
  float cellGap = 0.0f;         // gap between cells (0 - 0.45)
  float mouseSensitivity = 1.0f;
  bool invertMouseY = false;

  // Load config.ini (if present), clamp the values and write the file back
  // so newly added keys show up in it
  void Startup ();
  // Save settings to file
  void SaveSettings (const std::string &filename) const;
  // Load settings from file, returns false when the file can't be read
  bool LoadSettings (const std::string &filename);

private:
  void Validate ();
};
