#pragma once
#include <string>

// Allowed range of a setting: config.ini values are clamped to it and the
// control panel sliders use the same range, so a value from the file is
// never cut down just by showing its slider
struct SettingRange
{
  float min;
  float max;
};

namespace Ranges
{
constexpr SettingRange RandomCore{ 0.02f, 1.0f };
constexpr SettingRange RandomDensity{ 0.0f, 1.0f };
constexpr SettingRange RenderScale{ 0.25f, 1.0f };
constexpr SettingRange Bloom{ 0.0f, 0.5f };
constexpr SettingRange Exposure{ 0.2f, 4.0f };
constexpr SettingRange Xray{ 0.05f, 1.5f };
constexpr SettingRange Fog{ 0.0f, 0.004f };
constexpr SettingRange CellLight{ 0.0f, 5.0f };
constexpr SettingRange LabLight{ 0.0f, 4.0f };
constexpr SettingRange CellGap{ 0.0f, 0.45f };
constexpr SettingRange MouseSensitivity{ 0.1f, 5.0f };
constexpr SettingRange Fov{ 30.0f, 110.0f };
constexpr SettingRange GridOpacity{ 0.0f, 1.0f };
constexpr SettingRange GridWidth{ 0.5f, 4.0f };
}

// Start-up settings stored in config.ini ("key: value" per line)
struct Settings
{
  // Window
  int width = 1600;
  int height = 900;
  int fps = 0;           // frame rate limit, 0 = unlimited (vsync decides)
  bool vsync = true;
  bool fullscreen = false;
  bool music = true;
  bool playIntro = true;

  // Simulation
  int gridSize = 128;           // cells along one edge of the cube (16-256)
  bool mode2D = false;          // the 2D game (a single layer) instead
  std::string rule = "4/4/5/M"; // survive/born/states/neighbourhood
  std::string rule2D = "2-3/3/2/M"; // rule of the 2D game (Conway's Life)
  bool wrapEdges = false;       // cells on opposite faces are neighbours
  float simSpeed = 10.0f;       // generations per second, 0 = max
  float randomCore = 0.3f;      // random fill: core size relative to grid
  float randomDensity = 0.3f;   // random fill: probability of alive cell
  float randomCore2D = 0.8f;    // random fill of the 2D game
  float randomDensity2D = 0.3f;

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
  float fov = 60.0f;            // vertical field of view in degrees

  // View (the VIEW tab of the control panel)
  int cameraMode = 0;           // 0 = orbit, 1 = flight, 2 = cinematic (3D)
  bool autoRotate = false;      // orbit camera turns by itself (3D)
  bool orthographic = false;    // orthographic orbit camera
  int cellFilter = 0;           // 0 = all, 1 = alive only, 2 = dying only
  bool xray = false;
  int sectionMode = 0;          // 0 = off, 1 = cut, 2 = slice
  int sectionAxis = 0;          // 0 = x, 1 = y, 2 = z
  int sectionPosition = -1;     // cell index, -1 = middle of the grid
  int sectionThickness = 1;     // layers of the slice
  float gridOpacity = 0.3f;     // lines along the cell borders, 0 = off
  float gridWidth = 1.0f;       // width of the grid lines in pixels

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
