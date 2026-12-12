#pragma once
#include "automaton.hpp"
#include "rules.hpp"
#include "settings.hpp"
#include <raylib.h>
#include <string>

class World;
class CameraController;

// Simulation speeds selectable in the UI and with the arrow keys
// (generations per second, 0 = as fast as possible)
int SpeedStepCount ();
float SpeedStep (int index);
int ClosestSpeedStep (float speed);
std::string FormatSpeed (float speed);
// "1234567" -> "1 234 567"
std::string FormatCount (size_t value);

// Load the raygui "cyber" theme (implemented in C in raygui_impl.c)
extern "C" void LoadGuiTheme ();

// Runtime state shared by the keyboard shortcuts and the control panel
struct UiState
{
  bool menuOpen = false;
  bool hudHidden = false; // everything hidden (F2), for clean pictures
  int tab = 0;
  bool helpOpen = false;
  bool planar = false; // the 2D game (a single layer, front view)
  bool xray = false;
  Section section;
  CellFilter filter = CellFilter::All;
  int speedStep = 6;
  int presetIndex = 0; // -1 = custom rule
  Rule rule;      // of the current mode (3D or 2D)
  Rule otherRule; // of the other mode, swapped in when switching
  float fillCore = 0.3f;    // random fill: core size relative to the grid
  float fillDensity = 0.3f; // random fill: probability of an alive cell
  float otherFillCore = 0.3f;    // random fill of the other mode, swapped
  float otherFillDensity = 0.3f; // in when switching (like otherRule)
  int gridSize = 128;       // requested grid size (applied with a button)
  bool music = true;
  bool fullscreen = false;
  std::string message; // short notice shown in the panel
  float messageTime = 0.0f;
};

// What the user asked for in this frame (handled by the main loop)
struct UiActions
{
  bool toggleRun = false;
  bool step = false;
  bool randomize = false;
  bool clear = false;
  bool ruleChanged = false;   // state.rule was edited
  bool presetChosen = false;  // state.presetIndex was picked
  bool applyGridSize = false; // recreate the world with state.gridSize
  bool filterChanged = false;
  bool sectionChanged = false;
  bool gapChanged = false;
  int cameraMode = -1;        // requested ViewMode (index), -1 = keep
  bool autoRotate = false;    // toggle auto rotation
  bool resetCamera = false;
  int setPlanar = -1;         // switch to 0 = the 3D cube, 1 = the 2D game
  bool toggleOrthographic = false;
  bool labLightChanged = false;
  bool cellLightChanged = false;
  bool transitionsChanged = false;
  bool musicChanged = false;
  bool fullscreenChanged = false;
  bool fpsChanged = false;    // settings.fps was changed
  bool vsyncChanged = false;  // settings.vsync was changed
  bool windowSizeChanged = false; // settings.width / height were changed
  bool saveSettings = false;
};

// Read-only information for the HUD
struct UiInfo
{
  const World *world = nullptr;
  const CameraController *camera = nullptr;
  size_t faceCount = 0;
  const char *gpuName = ""; // graphics card that draws the game
};

// HUD bars, help window and the control panel, drawn with raygui
class Ui
{
public:
  // Call once after InitWindow
  void Init ();

  // Is the mouse over a window of the UI (the 3D view should ignore it)?
  bool WantsMouse (Vector2 mouse, const UiState &state) const;
  // Is a text field being edited (keyboard shortcuts must be ignored)?
  bool IsTyping () const;

  // Draw everything (after the 3D scene) and collect the user's actions
  void Draw (UiState &state, Settings &settings, const UiInfo &info,
             UiActions &actions);

  // Text with the theme font
  void Text (const std::string &text, float x, float y, Color color) const;
  float TextWidth (const std::string &text) const;

private:
  struct Layout
  {
    float x, y, w;
    Rectangle Row (float height = 24.0f, float gap = 6.0f)
    {
      Rectangle r{ x, y, w, height };
      y += height + gap;
      return r;
    }
  };

  Rectangle PanelBounds () const;
  void DrawHud (const UiState &state, const UiInfo &info);
  void DrawHelp (UiState &state);
  void DrawPanel (UiState &state, Settings &settings, const UiInfo &info,
                  UiActions &actions);
  void DrawSimTab (Layout &l, UiState &state, const UiInfo &info,
                   UiActions &actions);
  void DrawRuleTab (Layout &l, UiState &state, Settings &settings,
                    UiActions &actions);
  void DrawViewTab (Layout &l, UiState &state, Settings &settings,
                    const UiInfo &info, UiActions &actions);
  void DrawGfxTab (Layout &l, UiState &state, Settings &settings,
                   const UiInfo &info, UiActions &actions);

  // Label + slider + value text in one row; true when the value changed
  bool SliderRow (Layout &l, const char *label, float *value, float min,
                  float max, const std::string &valueText);
  bool SliderRow (Layout &l, const char *label, float *value,
                  SettingRange range, const std::string &valueText)
  {
    return SliderRow (l, label, value, range.min, range.max, valueText);
  }
  void Heading (Layout &l, const char *title);
  void RuleChanged (UiState &state, UiActions &actions);
  // RESET DEFAULTS: the values of the open tab back to the defaults of
  // Settings (applied through actions, like the controls do)
  void ResetTab (UiState &state, Settings &settings, const UiInfo &info,
                 UiActions &actions);

  Font font{};
  Rectangle helpBounds{ 400, 36, 760, 580 };
  bool helpWasOpen = false; // help open in the last frame
  bool helpMoved = false;   // dragged by the user: stays where it was put
  bool dragHelp = false;
  Vector2 dragOffset{};

  bool presetEdit = false;
  bool ruleTextEdit = false;
  bool statesEdit = false;
  bool sizeEdit = false; // window size list open
  char ruleText[160]{};
  bool ruleTextError = false;
  std::string presetItems;   // dropdown list of the 3D presets
  std::string presetItems2D; // ... and of the 2D ones
};
