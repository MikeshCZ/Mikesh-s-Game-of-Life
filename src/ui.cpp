#include "ui.hpp"
#include "camera_controller.hpp"
#include "world.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>
#include <vector>

#include "raygui.h"

namespace
{
const float Speeds[] = { 0.5f, 1, 2, 3, 5, 8, 10, 15, 20, 30, 45, 60, 0 };
constexpr int SpeedCount = sizeof (Speeds) / sizeof (Speeds[0]);

// Frame rate limits of the panel, 0 = no limit (vsync still applies)
const int FpsSteps[] = { 30, 60, 72, 90, 120, 144, 165, 240, 0 };
constexpr int FpsStepCount = sizeof (FpsSteps) / sizeof (FpsSteps[0]);

// Window sizes offered in the panel (those that fit on the monitor)
const int WindowSizes[][2] = {
  { 1280, 720 },  { 1280, 800 },  { 1366, 768 },  { 1440, 900 },
  { 1600, 900 },  { 1680, 1050 }, { 1920, 1080 }, { 1920, 1200 },
  { 2560, 1440 }, { 2560, 1600 }, { 3200, 1800 }, { 3840, 2160 },
};

int
ClosestFpsStep (int fps)
{
  if (fps <= 0)
    return FpsStepCount - 1;
  int best = 0;
  for (int i = 0; i < FpsStepCount - 1; i++)
    {
      if (std::abs (FpsSteps[i] - fps) < std::abs (FpsSteps[best] - fps))
        best = i;
    }
  return best;
}

const char *GameName = "MIKESH'S GAME OF LIFE 3D";

const char *HelpLeft[] = {
  "[F1]  Show / close this help",
  "[ESC]  Control panel",
  "[F10]  Exit the game",
  "",
  "SIMULATION",
  "[SPACE]  Start / stop",
  "[N]  One generation (when paused)",
  "[ENTER]  Random fill / clear",
  "[UP] [DOWN]  Simulation speed",
  "[ [ ] or [ ] ]  Previous / next rule",
  "[2] [3]  2D game / 3D cube",
  "",
  "DRAWING CELLS",
  "[LEFT MOUSE]  Add cells",
  "[SHIFT + LEFT MOUSE]  Remove cells",
  "  drag to paint along a plane,",
  "  empty space: section or middle plane",
};

const char *HelpRight[] = {
  "CAMERA",
  "[V]  Orbit / flight / cinematic",
  "[RIGHT MOUSE]  Look around / rotate",
  "[MIDDLE MOUSE]  Pan, click: new pivot,",
  "  double click: back to the cube",
  "[WHEEL]  Zoom",
  "[W A S D]  Fly, [E] [Q] up / down",
  "[SHIFT] / [CTRL]  Faster / slower",
  "[O]  Auto rotation, [H] reset view",
  "[P]  Perspective / orthographic",
  "[NUM 1 3 7]  Front / right / top",
  "  (+CTRL opposite), or the view cube",
  "[F2]  Hide the interface",
  "",
  "LOOK INSIDE",
  "[X]  X-ray view",
  "[C]  Section off / cut / slice",
  "[SHIFT + C]  Section axis",
  "[,] [.]  Move section (ALT + WHEEL)",
  "[TAB]  Show all / alive / dying",
  "",
  "[LEFT] [RIGHT]  Gap between cells",
  "[F]  Fullscreen,  [M]  Music",
};

Color
StyleColor (int property)
{
  return GetColor (static_cast<unsigned int> (GuiGetStyle (DEFAULT, property)));
}

// Opacity of the HUD bars and of the windows (the scene shows through)
constexpr float BarOpacity = 0.82f;

// GuiWindowBox with a see-through body and title bar, like the HUD bars.
// The controls inside stay opaque.
int
TranslucentWindowBox (Rectangle bounds, const char *title)
{
  const int background = GuiGetStyle (DEFAULT, BACKGROUND_COLOR);
  const int header = GuiGetStyle (STATUSBAR, BASE_COLOR_NORMAL);
  auto faded = [] (int color) {
    return ColorToInt (
        Fade (GetColor (static_cast<unsigned int> (color)), BarOpacity));
  };
  GuiSetStyle (DEFAULT, BACKGROUND_COLOR, faded (background));
  GuiSetStyle (STATUSBAR, BASE_COLOR_NORMAL, faded (header));
  const int result = GuiWindowBox (bounds, title);
  GuiSetStyle (DEFAULT, BACKGROUND_COLOR, background);
  GuiSetStyle (STATUSBAR, BASE_COLOR_NORMAL, header);
  return result;
}

const char *
FilterName (CellFilter filter)
{
  switch (filter)
    {
    case CellFilter::AliveOnly:
      return "ALIVE ONLY";
    case CellFilter::DyingOnly:
      return "DYING ONLY";
    default:
      return "ALL CELLS";
    }
}

std::string
SectionName (const Section &s)
{
  if (s.mode == SectionMode::Off)
    return "OFF";
  const char axes[] = { 'X', 'Y', 'Z' };
  return std::string (s.mode == SectionMode::Cut ? "CUT " : "SLICE ")
         + axes[std::clamp (s.axis, 0, 2)] + " " + std::to_string (s.position);
}
}

int
SpeedStepCount ()
{
  return SpeedCount;
}

float
SpeedStep (int index)
{
  return Speeds[std::clamp (index, 0, SpeedCount - 1)];
}

int
ClosestSpeedStep (float speed)
{
  int best = 0;
  for (int i = 0; i < SpeedCount; i++)
    {
      if (std::fabs (Speeds[i] - speed) < std::fabs (Speeds[best] - speed))
        best = i;
    }
  return best;
}

std::string
FormatSpeed (float speed)
{
  if (speed <= 0.0f)
    return "MAX";
  char buffer[32];
  std::snprintf (buffer, sizeof (buffer), speed < 1.0f ? "%.1f" : "%.0f",
                 speed);
  return std::string (buffer) + " GEN/S";
}

std::string
FormatCount (size_t value)
{
  std::string digits = std::to_string (value);
  std::string out;
  int counter = 0;
  for (int i = static_cast<int> (digits.size ()) - 1; i >= 0; i--)
    {
      out.insert (out.begin (), digits[i]);
      if (++counter % 3 == 0 && i > 0)
        out.insert (out.begin (), ' ');
    }
  return out;
}

// ---------------------------------------------------------------------------

void
Ui::Init ()
{
  LoadGuiTheme ();
  font = GuiGetFont ();
  presetItems.clear ();
  for (const Rule &p : RulePresets (false))
    presetItems += p.name + ";";
  presetItems += "Custom";
  presetItems2D.clear ();
  for (const Rule &p : RulePresets (true))
    presetItems2D += p.name + ";";
  presetItems2D += "Custom";
}

void
Ui::Text (const std::string &text, float x, float y, Color color) const
{
  DrawTextEx (font, text.c_str (), { x, y },
              static_cast<float> (GuiGetStyle (DEFAULT, TEXT_SIZE)), 1.0f,
              color);
}

float
Ui::TextWidth (const std::string &text) const
{
  return MeasureTextEx (font, text.c_str (),
                        static_cast<float> (GuiGetStyle (DEFAULT, TEXT_SIZE)),
                        1.0f)
      .x;
}

Rectangle
Ui::PanelBounds () const
{
  float height = std::min (680.0f, static_cast<float> (GetScreenHeight ()) - 72.0f);
  return { 10.0f, 36.0f, 380.0f, std::max (height, 300.0f) };
}

bool
Ui::WantsMouse (Vector2 mouse, const UiState &state) const
{
  if (state.hudHidden)
    return false;
  if (dragHelp)
    return true;
  if (state.menuOpen && CheckCollisionPointRec (mouse, PanelBounds ()))
    return true;
  if (state.helpOpen && CheckCollisionPointRec (mouse, helpBounds))
    return true;
  return false;
}

bool
Ui::IsTyping () const
{
  return ruleTextEdit || statesEdit;
}

void
Ui::Draw (UiState &state, Settings &settings, const UiInfo &info,
          UiActions &actions)
{
  if (state.messageTime > 0.0f)
    state.messageTime -= GetFrameTime ();
  // The help opens next to the control panel (it would cover it, both are
  // see-through), unless it was dragged somewhere else
  if (state.helpOpen && !helpWasOpen && !helpMoved)
    {
      const Rectangle panel = PanelBounds ();
      const float right = static_cast<float> (GetScreenWidth ()) - 10.0f;
      helpBounds.x = std::max (
          std::min (panel.x + panel.width + 10.0f, right - helpBounds.width),
          10.0f);
      helpBounds.y = panel.y;
    }
  helpWasOpen = state.helpOpen;
  if (state.hudHidden)
    {
      presetEdit = ruleTextEdit = statesEdit = sizeEdit = false;
      return;
    }

  DrawHud (state, info);
  if (state.menuOpen)
    {
      DrawPanel (state, settings, info, actions);
    }
  else
    {
      presetEdit = ruleTextEdit = statesEdit = sizeEdit = false;
    }
  if (state.helpOpen)
    {
      DrawHelp (state);
    }
}

// ---------------------------------------------------------------------------
// HUD
// ---------------------------------------------------------------------------

void
Ui::DrawHud (const UiState &state, const UiInfo &info)
{
  const float w = static_cast<float> (GetScreenWidth ());
  const float h = static_cast<float> (GetScreenHeight ());
  const Color background = Fade (StyleColor (BACKGROUND_COLOR), BarOpacity);
  const Color line = StyleColor (BORDER_COLOR_NORMAL);
  const Color text = StyleColor (TEXT_COLOR_NORMAL);
  const Color bright = StyleColor (TEXT_COLOR_FOCUSED);
  const Color accent = StyleColor (TEXT_COLOR_PRESSED);
  const World &world = *info.world;

  // Top bar
  DrawRectangle (0, 0, static_cast<int> (w), 28, background);
  DrawLine (0, 28, static_cast<int> (w), 28, line);
  float x = 10.0f;
  Text (GameName, x, 7, bright);
  x += TextWidth (GameName) + 24.0f;
  Text (world.IsRunning () ? "RUNNING" : "PAUSED", x, 7,
        world.IsRunning () ? bright : accent);
  x += 90.0f;
  std::string stats = "GEN " + std::to_string (world.Generation ()) + "   ALIVE "
                      + FormatCount (world.Stats ().alive) + "   DYING "
                      + FormatCount (world.Stats ().dying) + "   "
                      + FormatSpeed (SpeedStep (state.speedStep));
  Text (stats, x, 7, text);
  std::string right = "ESC MENU   F1 HELP   " + std::to_string (GetFPS ()) + " FPS";
  Text (right, w - TextWidth (right) - 10.0f, 7, text);

  // Bottom bar
  DrawRectangle (0, static_cast<int> (h) - 24, static_cast<int> (w), 24,
                 background);
  DrawLine (0, static_cast<int> (h) - 24, static_cast<int> (w),
            static_cast<int> (h) - 24, line);
  const Rule &rule = world.GetRule ();
  std::string ruleName = rule.name.empty () ? std::string ("CUSTOM") : rule.name;
  for (char &c : ruleName)
    c = static_cast<char> (std::toupper (static_cast<unsigned char> (c)));
  char grid[32];
  if (world.IsPlanar ())
    std::snprintf (grid, sizeof (grid), "2D %dx%d", world.Size (), world.Size ());
  else
    std::snprintf (grid, sizeof (grid), "%d^3", world.Size ());
  const char *cameraExtra = info.camera->AutoRotate ()
                                    && info.camera->Mode () == ViewMode::Orbit
                                ? " (AUTO)"
                                : "";
  char status[320];
  std::snprintf (status, sizeof (status),
                 "RULE %s  %s   |   GRID %s   |   CAMERA %s%s   |   %s%s   |"
                 "   SECTION %s   |   STEP %.1f MS   |   FACES %s",
                 ruleName.c_str (), rule.ToString ().c_str (), grid,
                 info.camera->Planar () ? "2D TOP"
                 : info.camera->Mode () != ViewMode::Orbit
                     ? (info.camera->Mode () == ViewMode::Fly ? "FLIGHT"
                                                              : "CINEMATIC")
                 : info.camera->UsesOrthographic () ? "ORBIT ORTHO"
                                                    : "ORBIT",
                 cameraExtra,
                 FilterName (world.Filter ()),
                 state.xray && !state.planar ? " X-RAY" : "",
                 SectionName (world.GetSection ()).c_str (),
                 world.LastStepMs (), FormatCount (info.faceCount).c_str ());
  Text (status, 10, h - 18, text);
}

// ---------------------------------------------------------------------------
// Help window
// ---------------------------------------------------------------------------

void
Ui::DrawHelp (UiState &state)
{
  Vector2 mouse = GetMousePosition ();
  if (!dragHelp && IsMouseButtonPressed (MOUSE_BUTTON_LEFT)
      && CheckCollisionPointRec (mouse, { helpBounds.x, helpBounds.y,
                                          helpBounds.width - 30, 24 }))
    {
      dragHelp = true;
      helpMoved = true;
      dragOffset = { mouse.x - helpBounds.x, mouse.y - helpBounds.y };
    }
  if (dragHelp)
    {
      helpBounds.x = mouse.x - dragOffset.x;
      helpBounds.y = mouse.y - dragOffset.y;
      if (!IsMouseButtonDown (MOUSE_BUTTON_LEFT))
        dragHelp = false;
    }

  if (TranslucentWindowBox (helpBounds, "#193#HELP"))
    {
      state.helpOpen = false;
    }
  const Color text = StyleColor (TEXT_COLOR_NORMAL);
  const Color title = StyleColor (TEXT_COLOR_FOCUSED);
  auto column = [&] (const char *const *lines, size_t count, float x) {
    float y = helpBounds.y + 38.0f;
    for (size_t i = 0; i < count; i++)
      {
        const char *line = lines[i];
        bool heading = line[0] != '[' && line[0] != ' ' && line[0] != '\0';
        Text (line, x, y, heading ? title : text);
        y += 23.0f;
      }
  };
  column (HelpLeft, sizeof (HelpLeft) / sizeof (HelpLeft[0]),
          helpBounds.x + 16.0f);
  column (HelpRight, sizeof (HelpRight) / sizeof (HelpRight[0]),
          helpBounds.x + helpBounds.width / 2.0f + 8.0f);
}

// ---------------------------------------------------------------------------
// Control panel
// ---------------------------------------------------------------------------

void
Ui::Heading (Layout &l, const char *title)
{
  l.y += 4.0f;
  GuiLine ({ l.x, l.y, l.w, 16 }, title);
  l.y += 22.0f;
}

bool
Ui::SliderRow (Layout &l, const char *label, float *value, float min,
               float max, const std::string &valueText)
{
  Rectangle r = l.Row (22.0f);
  const float labelWidth = 118.0f;
  const float valueWidth = 78.0f;
  GuiLabel ({ r.x, r.y, labelWidth, r.height }, label);
  float before = *value;
  GuiSlider ({ r.x + labelWidth, r.y + 3, r.width - labelWidth - valueWidth,
               r.height - 6 },
             nullptr, valueText.c_str (), value, min, max);
  return *value != before;
}

void
Ui::DrawPanel (UiState &state, Settings &settings, const UiInfo &info,
               UiActions &actions)
{
  Rectangle panel = PanelBounds ();
  if (TranslucentWindowBox (panel, "#141#CONTROL PANEL"))
    {
      state.menuOpen = false;
    }

  Layout l{ panel.x + 12.0f, panel.y + 36.0f, panel.width - 24.0f };

  // Tabs
  const float padding = 4.0f;
  GuiSetStyle (TOGGLE, GROUP_PADDING, static_cast<int> (padding));
  float tabWidth = (l.w - 3.0f * padding) / 4.0f;
  int tab = state.tab;
  GuiToggleGroup ({ l.x, l.y, tabWidth, 26 }, "SIM;RULE;VIEW;GFX", &tab);
  if (tab != state.tab)
    {
      presetEdit = ruleTextEdit = statesEdit = sizeEdit = false;
      state.tab = tab;
    }
  l.y += 38.0f;

  // Save and reset buttons at the bottom of every tab, above the message
  // line. Drawn before the tab, so an open dropdown list covers them;
  // locked while a list is open, so a click on the list does not reach them.
  if (presetEdit || sizeEdit)
    GuiLock ();
  const float buttonY = panel.y + panel.height - 64.0f;
  const float saveWidth = (l.w - 8.0f) * 0.55f;
  if (GuiButton ({ l.x, buttonY, saveWidth, 30.0f }, "#6#SAVE TO CONFIG.INI"))
    actions.saveSettings = true;
  if (GuiButton ({ l.x + saveWidth + 8.0f, buttonY, l.w - saveWidth - 8.0f,
                   30.0f },
                 "#211#RESET DEFAULTS"))
    ResetTab (state, settings, info, actions);
  GuiUnlock ();

  switch (state.tab)
    {
    case 0:
      DrawSimTab (l, state, info, actions);
      break;
    case 1:
      DrawRuleTab (l, state, settings, actions);
      break;
    case 2:
      DrawViewTab (l, state, settings, info, actions);
      break;
    default:
      DrawGfxTab (l, state, settings, info, actions);
      break;
    }

  if (state.messageTime > 0.0f && !state.message.empty ())
    {
      Text (state.message, panel.x + 12.0f, panel.y + panel.height - 24.0f,
            StyleColor (TEXT_COLOR_PRESSED));
    }
}

void
Ui::DrawSimTab (Layout &l, UiState &state, const UiInfo &info,
                UiActions &actions)
{
  const World &world = *info.world;
  const float half = (l.w - 8.0f) / 2.0f;

  // 3D cube or the 2D game
  Rectangle r = l.Row (26.0f);
  int planar = state.planar ? 1 : 0;
  GuiToggleGroup ({ r.x, r.y, half, r.height }, "3D CUBE;2D GAME", &planar);
  if (planar != (state.planar ? 1 : 0))
    actions.setPlanar = planar;

  r = l.Row (30.0f);
  if (GuiButton ({ r.x, r.y, half, r.height },
                 world.IsRunning () ? "#132#PAUSE" : "#131#START"))
    actions.toggleRun = true;
  if (GuiButton ({ r.x + half + 8.0f, r.y, half, r.height }, "#134#STEP"))
    actions.step = true;
  r = l.Row (30.0f);
  if (GuiButton ({ r.x, r.y, half, r.height }, "#62#RANDOM FILL"))
    actions.randomize = true;
  if (GuiButton ({ r.x + half + 8.0f, r.y, half, r.height }, "#143#CLEAR"))
    actions.clear = true;

  float speed = static_cast<float> (state.speedStep);
  if (SliderRow (l, "SPEED", &speed, 0.0f,
                 static_cast<float> (SpeedStepCount () - 1),
                 FormatSpeed (SpeedStep (state.speedStep))))
    {
      state.speedStep = static_cast<int> (std::lround (speed));
    }

  Heading (l, "RANDOM FILL");
  char text[32];
  std::snprintf (text, sizeof (text), "%.0f %%", state.fillCore * 100.0f);
  SliderRow (l, "CORE SIZE", &state.fillCore, Ranges::RandomCore, text);
  std::snprintf (text, sizeof (text), "%.0f %%", state.fillDensity * 100.0f);
  SliderRow (l, "DENSITY", &state.fillDensity, Ranges::RandomDensity, text);

  Heading (l, "GRID");
  float size = static_cast<float> (state.gridSize);
  if (state.planar)
    std::snprintf (text, sizeof (text), "%dx%d", state.gridSize, state.gridSize);
  else
    std::snprintf (text, sizeof (text), "%d^3", state.gridSize);
  if (SliderRow (l, "SIZE", &size, 16.0f, 256.0f, text))
    {
      state.gridSize = std::clamp (static_cast<int> (std::lround (size / 16.0f)) * 16,
                                   Automaton::MinSize, Automaton::MaxSize);
    }
  r = l.Row (28.0f);
  if (state.gridSize == world.Size ())
    GuiDisable ();
  std::string apply = "#211#APPLY " + std::string (text) + " (RESTARTS)";
  if (GuiButton (r, apply.c_str ()))
    actions.applyGridSize = true;
  GuiEnable ();

  Heading (l, "STATISTICS");
  const Color text1 = StyleColor (TEXT_COLOR_NORMAL);
  const Color text2 = StyleColor (TEXT_COLOR_FOCUSED);
  auto statRow = [&] (const char *name, const std::string &value) {
    Rectangle row = l.Row (18.0f, 4.0f);
    Text (name, row.x, row.y + 2, text1);
    Text (value, row.x + row.width - TextWidth (value), row.y + 2, text2);
  };
  statRow ("GENERATION", std::to_string (world.Generation ()));
  statRow ("ALIVE CELLS", FormatCount (world.Stats ().alive));
  statRow ("DYING CELLS", FormatCount (world.Stats ().dying));
  char ms[32];
  std::snprintf (ms, sizeof (ms), "%.1f MS", world.LastStepMs ());
  statRow ("GENERATION TIME", ms);
  statRow ("VISIBLE FACES", FormatCount (info.faceCount));
  statRow ("FRAMES PER SECOND", std::to_string (GetFPS ()));
}

void
Ui::RuleChanged (UiState &state, UiActions &actions)
{
  int preset = FindPreset (state.rule, state.planar);
  if (preset >= 0)
    {
      // Keep the preset's name and recommended fill
      Rule named = RulePresets (state.planar)[preset];
      state.rule.name = named.name;
      state.rule.seedCore = named.seedCore;
      state.rule.seedDensity = named.seedDensity;
    }
  else
    {
      state.rule.name.clear ();
      state.rule.seedCore = state.rule.seedDensity = 0.0f;
    }
  state.presetIndex = preset;
  actions.ruleChanged = true;
}

void
Ui::ResetTab (UiState &state, Settings &settings, const UiInfo &info,
              UiActions &actions)
{
  const Settings d{}; // the default values
  const CameraController &camera = *info.camera;
  presetEdit = ruleTextEdit = statesEdit = sizeEdit = false;
  switch (state.tab)
    {
    case 0: // SIM (the 3D / 2D choice stays)
      state.speedStep = ClosestSpeedStep (d.simSpeed);
      state.fillCore = state.planar ? d.randomCore2D : d.randomCore;
      state.fillDensity = state.planar ? d.randomDensity2D : d.randomDensity;
      // Only the slider: a new grid size restarts the world, APPLY does it
      state.gridSize = d.gridSize;
      break;
    case 1: // RULE: the default rule of the mode, as if picked from the list
      {
        Rule rule;
        Rule::Parse (state.planar ? d.rule2D : d.rule, rule);
        rule.Limit (state.planar);
        const int preset = FindPreset (rule, state.planar);
        if (preset >= 0)
          {
            state.presetIndex = preset;
            actions.presetChosen = true;
          }
        else
          {
            state.rule = rule;
            RuleChanged (state, actions);
          }
        ruleTextError = false;
        settings.wrapEdges = d.wrapEdges;
      }
      break;
    case 2: // VIEW
      actions.cameraMode = d.cameraMode;
      if (camera.AutoRotate () != d.autoRotate)
        actions.autoRotate = true;
      if (camera.Orthographic () != d.orthographic)
        actions.toggleOrthographic = true;
      settings.mouseSensitivity = d.mouseSensitivity;
      settings.invertMouseY = d.invertMouseY;
      state.filter = static_cast<CellFilter> (d.cellFilter);
      actions.filterChanged = true;
      state.xray = d.xray;
      settings.xrayStrength = d.xrayStrength;
      state.section.mode = static_cast<SectionMode> (d.sectionMode);
      state.section.axis = d.sectionAxis;
      state.section.position = info.world->Size () / 2;
      state.section.thickness = d.sectionThickness;
      actions.sectionChanged = true;
      settings.cellGap = d.cellGap;
      actions.gapChanged = true;
      settings.gridOpacity = d.gridOpacity;
      settings.gridWidth = d.gridWidth;
      break;
    default: // GFX
      settings.bloomStrength = d.bloomStrength;
      settings.exposure = d.exposure;
      settings.cellLightStrength = d.cellLightStrength;
      actions.cellLightChanged = true;
      settings.labLightStrength = d.labLightStrength;
      actions.labLightChanged = true;
      settings.fogDensity = d.fogDensity;
      settings.renderScale = d.renderScale;
      settings.reflections = d.reflections;
      settings.fxaa = d.fxaa;
      settings.transitions = d.transitions;
      actions.transitionsChanged = true;
      if (state.fullscreen != d.fullscreen)
        actions.fullscreenChanged = true;
      if (settings.width != d.width || settings.height != d.height)
        {
          settings.width = d.width;
          settings.height = d.height;
          actions.windowSizeChanged = true;
        }
      settings.fov = d.fov;
      settings.fps = d.fps;
      actions.fpsChanged = true;
      settings.vsync = d.vsync;
      actions.vsyncChanged = true;
      if (state.music != d.music)
        actions.musicChanged = true;
      settings.playIntro = d.playIntro;
      break;
    }
  state.message = "TAB RESET TO DEFAULTS";
  state.messageTime = 3.0f;
}

void
Ui::DrawRuleTab (Layout &l, UiState &state, Settings &settings,
                 UiActions &actions)
{
  const bool planar = state.planar;
  const int presetCount = static_cast<int> (RulePresets (planar).size ());
  // An open dropdown covers the controls below it
  if (presetEdit)
    GuiLock ();

  GuiLabel (l.Row (16.0f, 2.0f), "PRESET");
  Rectangle presetRow = l.Row (26.0f);

  GuiLabel (l.Row (16.0f, 2.0f), "RULE  SURVIVE / BORN / STATES / NEIGHBOURS");
  Rectangle r = l.Row (26.0f);
  if (!ruleTextEdit)
    {
      std::snprintf (ruleText, sizeof (ruleText), "%s",
                     state.rule.ToString ().c_str ());
    }
  bool applyText = false;
  if (GuiTextBox ({ r.x, r.y, r.width - 84.0f, r.height }, ruleText,
                  sizeof (ruleText) - 1, ruleTextEdit))
    {
      if (ruleTextEdit)
        applyText = true; // Enter or click outside
      ruleTextEdit = !ruleTextEdit;
    }
  if (GuiButton ({ r.x + r.width - 78.0f, r.y, 78.0f, r.height }, "APPLY"))
    {
      applyText = true;
      ruleTextEdit = false;
    }
  if (applyText)
    {
      Rule parsed = state.rule;
      if (Rule::Parse (ruleText, parsed))
        {
          parsed.Limit (planar);
          state.rule = parsed;
          ruleTextError = false;
          RuleChanged (state, actions);
        }
      else
        {
          ruleTextError = true;
        }
    }
  if (ruleTextError)
    {
      Text (planar ? "INVALID RULE, E.G. 2-3/3/2/M OR /2/3/M"
                   : "INVALID RULE, E.G. 4/4/5/M OR 2,6,9/4,6,8-9/10/M",
            l.x, l.y, StyleColor (TEXT_COLOR_PRESSED));
      l.y += 20.0f;
    }

  // Neighbour count toggles (0..26 in the cube, 0..8 in the 2D game)
  const bool vonNeumann = state.rule.neighbourhood == Neighbourhood::VonNeumann;
  const int maxShown = planar ? 8 : Rule::MaxNeighbours;
  const int maxCount = state.rule.MaxCount (planar);
  auto countGrid = [&] (const char *title, uint32_t &mask) {
    Heading (l, title);
    const int perRow = 9;
    const float gap = 3.0f;
    const float cell = (l.w - gap * (perRow - 1)) / perRow;
    const int rows = (maxShown + perRow) / perRow;
    bool changed = false;
    for (int i = 0; i <= maxShown; i++)
      {
        int row = i / perRow;
        int col = i % perRow;
        Rectangle b{ l.x + col * (cell + gap), l.y + row * (22.0f + gap), cell,
                     22.0f };
        bool active = (mask >> i) & 1u;
        bool before = active;
        if (i > maxCount)
          GuiDisable ();
        GuiToggle (b, std::to_string (i).c_str (), &active);
        GuiEnable ();
        if (active != before)
          {
            mask = active ? (mask | (1u << i)) : (mask & ~(1u << i));
            changed = true;
          }
      }
    l.y += rows * (22.0f + gap) + 2.0f;
    return changed;
  };
  bool changed = countGrid ("SURVIVE WITH N ALIVE NEIGHBOURS", state.rule.survive);
  changed |= countGrid ("BORN WITH N ALIVE NEIGHBOURS", state.rule.born);

  Heading (l, "STATES AND NEIGHBOURHOOD");
  r = l.Row (24.0f);
  GuiLabel ({ r.x, r.y, 118.0f, r.height }, "STATES");
  int states = state.rule.states;
  if (GuiSpinner ({ r.x + 118.0f, r.y, 140.0f, r.height }, nullptr, &states, 2,
                  Rule::MaxStates, statesEdit))
    {
      statesEdit = !statesEdit;
    }
  if (states != state.rule.states)
    {
      state.rule.states = std::clamp (states, 2, Rule::MaxStates);
      changed = true;
    }
  r = l.Row (24.0f);
  int hood = vonNeumann ? 1 : 0;
  float hoodWidth = (r.width - 4.0f) / 2.0f;
  GuiToggleGroup ({ r.x, r.y, hoodWidth, r.height },
                  planar ? "MOORE (8);VON NEUMANN (4)"
                         : "MOORE (26);VON NEUMANN (6)",
                  &hood);
  if (hood != (vonNeumann ? 1 : 0))
    {
      state.rule.neighbourhood
          = hood == 1 ? Neighbourhood::VonNeumann : Neighbourhood::Moore;
      state.rule.Limit (planar);
      changed = true;
    }
  if (changed)
    {
      ruleTextError = false;
      RuleChanged (state, actions);
    }
  r = l.Row (22.0f);
  GuiCheckBox ({ r.x, r.y + 3, 16, 16 }, "WRAP AROUND EDGES (TORUS)",
               &settings.wrapEdges);

  r = l.Row (30.0f);
  const float half = (r.width - 8.0f) / 2.0f;
  if (GuiButton ({ r.x, r.y, half, r.height }, "#62#RANDOM FILL"))
    actions.randomize = true;
  if (GuiButton ({ r.x + half + 8.0f, r.y, half, r.height }, "#143#CLEAR"))
    actions.clear = true;

  // The dropdown last, so its list is drawn over the other controls
  GuiUnlock ();
  int active = state.presetIndex >= 0 ? state.presetIndex : presetCount;
  int before = active;
  if (GuiDropdownBox (presetRow,
                      planar ? presetItems2D.c_str () : presetItems.c_str (),
                      &active, presetEdit))
    {
      presetEdit = !presetEdit;
    }
  if (active != before && active < presetCount)
    {
      state.presetIndex = active;
      actions.presetChosen = true;
    }
}

void
Ui::DrawViewTab (Layout &l, UiState &state, Settings &settings,
                 const UiInfo &info, UiActions &actions)
{
  const World &world = *info.world;
  const CameraController &camera = *info.camera;

  Heading (l, "CAMERA");
  // The 2D game has a fixed front view
  if (state.planar)
    GuiDisable ();
  Rectangle r = l.Row (24.0f);
  int mode = static_cast<int> (camera.Mode ());
  int modeBefore = mode;
  GuiToggleGroup ({ r.x, r.y, (r.width - 8.0f) / 3.0f, r.height },
                  "ORBIT;FLIGHT;CINEMATIC", &mode);
  if (mode != modeBefore)
    actions.cameraMode = mode;
  r = l.Row (24.0f);
  bool autoRotate = camera.AutoRotate ();
  GuiCheckBox ({ r.x, r.y + 4, 16, 16 }, "AUTO ROTATE", &autoRotate);
  if (autoRotate != camera.AutoRotate ())
    actions.autoRotate = true;
  GuiEnable ();
  if (GuiButton ({ r.x + r.width - 140.0f, r.y, 140.0f, r.height },
                 "#211#RESET VIEW"))
    actions.resetCamera = true;
  r = l.Row (22.0f);
  bool ortho = camera.Orthographic ();
  if (state.planar)
    GuiDisable ();
  GuiCheckBox ({ r.x, r.y + 3, 16, 16 }, "ORTHOGRAPHIC (ORBIT)", &ortho);
  GuiEnable ();
  if (ortho != camera.Orthographic ())
    actions.toggleOrthographic = true;
  char text[32];
  std::snprintf (text, sizeof (text), "%.2f", settings.mouseSensitivity);
  SliderRow (l, "MOUSE SPEED", &settings.mouseSensitivity,
             Ranges::MouseSensitivity, text);
  r = l.Row (22.0f);
  GuiCheckBox ({ r.x, r.y + 3, 16, 16 }, "INVERT MOUSE Y", &settings.invertMouseY);

  Heading (l, "SHOW");
  r = l.Row (24.0f);
  int filter = static_cast<int> (state.filter);
  GuiToggleGroup ({ r.x, r.y, (r.width - 8.0f) / 3.0f, r.height },
                  "ALL;ALIVE;DYING", &filter);
  if (filter != static_cast<int> (state.filter))
    {
      state.filter = static_cast<CellFilter> (filter);
      actions.filterChanged = true;
    }
  // Nothing to look into in the 2D game
  if (state.planar)
    GuiDisable ();
  // The x-ray switch takes the place of the glow slider's label
  GuiCheckBox ({ l.x, l.y + 3, 16, 16 }, "X-RAY", &state.xray);
  std::snprintf (text, sizeof (text), "%.2f", settings.xrayStrength);
  SliderRow (l, "", &settings.xrayStrength, Ranges::Xray, text);

  Heading (l, "SECTION");
  r = l.Row (24.0f);
  int sectionMode = static_cast<int> (state.section.mode);
  GuiToggleGroup ({ r.x, r.y, (r.width - 8.0f) / 3.0f, r.height },
                  "OFF;CUT;SLICE", &sectionMode);
  r = l.Row (24.0f);
  int axis = state.section.axis;
  GuiToggleGroup ({ r.x, r.y, (r.width - 8.0f) / 3.0f, r.height },
                  "X AXIS;Y AXIS;Z AXIS", &axis);
  float position = static_cast<float> (state.section.position);
  SliderRow (l, "POSITION", &position, 0.0f,
             static_cast<float> (world.Size () - 1),
             std::to_string (state.section.position));
  float thickness = static_cast<float> (state.section.thickness);
  SliderRow (l, "SLICE LAYERS", &thickness, 1.0f, 16.0f,
             std::to_string (state.section.thickness));

  Section next = state.section;
  next.mode = static_cast<SectionMode> (sectionMode);
  next.axis = axis;
  next.position = std::clamp (static_cast<int> (std::lround (position)), 0,
                              world.Size () - 1);
  next.thickness = std::clamp (static_cast<int> (std::lround (thickness)), 1, 16);
  if (next.mode != state.section.mode || next.axis != state.section.axis
      || next.position != state.section.position
      || next.thickness != state.section.thickness)
    {
      state.section = next;
      actions.sectionChanged = true;
    }
  GuiEnable ();

  Heading (l, "CELLS AND GRID");
  std::snprintf (text, sizeof (text), "%.0f %%", settings.cellGap * 100.0f);
  if (SliderRow (l, "GAP", &settings.cellGap, Ranges::CellGap, text))
    {
      if (settings.cellGap < 0.01f)
        settings.cellGap = 0.0f;
      actions.gapChanged = true;
    }
  // Lines along the cell borders: on the back walls of the cube, under the
  // 2D game and on the section plane
  if (settings.gridOpacity < 0.01f)
    std::snprintf (text, sizeof (text), "OFF");
  else
    std::snprintf (text, sizeof (text), "%.0f %%", settings.gridOpacity * 100.0f);
  if (SliderRow (l, "GRID", &settings.gridOpacity, Ranges::GridOpacity, text)
      && settings.gridOpacity < 0.01f)
    settings.gridOpacity = 0.0f;
  std::snprintf (text, sizeof (text), "%.1f PX", settings.gridWidth);
  SliderRow (l, "GRID WIDTH", &settings.gridWidth, Ranges::GridWidth, text);
}

void
Ui::DrawGfxTab (Layout &l, UiState &state, Settings &settings,
                const UiInfo &info, UiActions &actions)
{
  // The open window size list rolls up over the controls above it
  if (sizeEdit)
    GuiLock ();
  char text[32];
  Heading (l, "LIGHT");
  std::snprintf (text, sizeof (text), "%.2f", settings.bloomStrength);
  SliderRow (l, "BLOOM", &settings.bloomStrength, Ranges::Bloom, text);
  std::snprintf (text, sizeof (text), "%.2f", settings.exposure);
  SliderRow (l, "EXPOSURE", &settings.exposure, Ranges::Exposure, text);
  std::snprintf (text, sizeof (text), "%.1f", settings.cellLightStrength);
  if (SliderRow (l, "CELL LIGHT", &settings.cellLightStrength, Ranges::CellLight,
                 text))
    actions.cellLightChanged = true;
  std::snprintf (text, sizeof (text), "%.1f", settings.labLightStrength);
  if (SliderRow (l, "LAB LIGHT", &settings.labLightStrength, Ranges::LabLight,
                 text))
    actions.labLightChanged = true;
  float fog = settings.fogDensity * 1000.0f;
  std::snprintf (text, sizeof (text), "%.2f", fog);
  if (SliderRow (l, "FOG", &fog, Ranges::Fog.min * 1000.0f,
                 Ranges::Fog.max * 1000.0f, text))
    settings.fogDensity = fog / 1000.0f;

  Heading (l, "QUALITY");
  std::snprintf (text, sizeof (text), "%.0f %%", settings.renderScale * 100.0f);
  SliderRow (l, "RESOLUTION", &settings.renderScale, Ranges::RenderScale, text);
  Rectangle r = l.Row (22.0f);
  GuiCheckBox ({ r.x, r.y + 3, 16, 16 }, "FLOOR REFLECTIONS", &settings.reflections);
  r = l.Row (22.0f);
  GuiCheckBox ({ r.x, r.y + 3, 16, 16 }, "ANTI-ALIASING (FXAA)", &settings.fxaa);
  r = l.Row (22.0f);
  bool transitions = settings.transitions;
  GuiCheckBox ({ r.x, r.y + 3, 16, 16 }, "SMOOTH TRANSITIONS", &transitions);
  if (transitions != settings.transitions)
    {
      settings.transitions = transitions;
      actions.transitionsChanged = true;
    }

  Heading (l, "DISPLAY AND SOUND");
  Rectangle modeRow = l.Row (24.0f);
  int displayMode = state.fullscreen ? 1 : 0;
  GuiToggleGroup ({ modeRow.x, modeRow.y, (modeRow.width - 4.0f) / 2.0f,
                    modeRow.height },
                  "WINDOW;FULLSCREEN", &displayMode);
  if (displayMode != (state.fullscreen ? 1 : 0))
    actions.fullscreenChanged = true;
  Rectangle sizeRow = l.Row (24.0f);
  GuiLabel ({ sizeRow.x, sizeRow.y, 118.0f, sizeRow.height }, "WINDOW SIZE");
  sizeRow.x += 118.0f;
  sizeRow.width -= 118.0f;
  std::snprintf (text, sizeof (text), "%.0f DEG", settings.fov);
  SliderRow (l, "FIELD OF VIEW", &settings.fov, Ranges::Fov, text);
  // The limit moves in steps; a value from config.ini that is not one of
  // them stays until the slider is moved
  const int fpsStep = ClosestFpsStep (settings.fps);
  float fpsIndex = static_cast<float> (fpsStep);
  const std::string fpsText
      = settings.fps == 0 ? "NONE" : std::to_string (settings.fps);
  if (SliderRow (l, "FPS LIMIT", &fpsIndex, 0.0f,
                 static_cast<float> (FpsStepCount - 1), fpsText))
    {
      int index = std::clamp (static_cast<int> (std::lround (fpsIndex)), 0,
                              FpsStepCount - 1);
      if (index != fpsStep)
        {
          settings.fps = FpsSteps[index];
          actions.fpsChanged = true;
        }
    }
  r = l.Row (22.0f);
  const float third = r.width / 3.0f;
  bool vsync = settings.vsync;
  GuiCheckBox ({ r.x, r.y + 3, 16, 16 }, "VSYNC", &vsync);
  if (vsync != settings.vsync)
    {
      settings.vsync = vsync;
      actions.vsyncChanged = true;
    }
  bool music = state.music;
  GuiCheckBox ({ r.x + third, r.y + 3, 16, 16 }, "MUSIC", &music);
  if (music != state.music)
    actions.musicChanged = true;
  GuiCheckBox ({ r.x + 2.0f * third, r.y + 3, 16, 16 }, "PLAY INTRO",
               &settings.playIntro);

  // Graphics card that draws the game, shortened with "..." when it does
  // not fit
  std::string gpu = info.gpuName;
  for (char &c : gpu)
    c = static_cast<char> (std::toupper (static_cast<unsigned char> (c)));
  r = l.Row (18.0f, 4.0f);
  const float gpuWidth = r.width - TextWidth ("GPU") - 16.0f;
  if (TextWidth (gpu) > gpuWidth)
    {
      while (!gpu.empty () && TextWidth (gpu + "...") > gpuWidth)
        gpu.pop_back ();
      gpu += "...";
    }
  Text ("GPU", r.x, r.y + 2, StyleColor (TEXT_COLOR_NORMAL));
  Text (gpu, r.x + r.width - TextWidth (gpu), r.y + 2,
        StyleColor (TEXT_COLOR_FOCUSED));

  // Window sizes that fit on the monitor plus the current one (it may come
  // from config.ini or from resizing the window by hand). Drawn last, so
  // the open list covers the other controls.
  GuiUnlock ();
  const int monitor = GetCurrentMonitor ();
  const int monitorWidth = GetMonitorWidth (monitor);
  const int monitorHeight = GetMonitorHeight (monitor);
  std::vector<std::pair<int, int>> sizes;
  for (const auto &size : WindowSizes)
    {
      if (size[0] <= monitorWidth && size[1] <= monitorHeight)
        sizes.emplace_back (size[0], size[1]);
    }
  const std::pair<int, int> current{ settings.width, settings.height };
  if (std::find (sizes.begin (), sizes.end (), current) == sizes.end ())
    {
      sizes.push_back (current);
      std::sort (sizes.begin (), sizes.end ());
    }
  std::string items;
  int active = 0;
  for (size_t i = 0; i < sizes.size (); i++)
    {
      if (i > 0)
        items += ";";
      items += std::to_string (sizes[i].first) + " x "
               + std::to_string (sizes[i].second);
      if (sizes[i] == current)
        active = static_cast<int> (i);
    }
  const int before = active;
  GuiSetStyle (DROPDOWNBOX, DROPDOWN_ROLL_UP, 1);
  if (GuiDropdownBox (sizeRow, items.c_str (), &active, sizeEdit))
    sizeEdit = !sizeEdit;
  GuiSetStyle (DROPDOWNBOX, DROPDOWN_ROLL_UP, 0);
  if (active != before && active >= 0
      && active < static_cast<int> (sizes.size ()))
    {
      settings.width = sizes[active].first;
      settings.height = sizes[active].second;
      actions.windowSizeChanged = true;
    }
}
