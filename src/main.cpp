#include "camera_controller.hpp"
#include "cell_renderer.hpp"
#include "intro.hpp"
#include "rules.hpp"
#include "settings.hpp"
#include "thread_pool.hpp"
#include "world.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <raylib.h>
#include <raymath.h>
#include <rlgl.h>
#include <string>

#include "../ext/raygui-4.0/src/raygui.h"

namespace
{
// --------------------------------------------------------------------------
// Scene layout (world units)
// --------------------------------------------------------------------------
constexpr float WorldSize = 40.0f; // edge of the cell cube
constexpr float FloorGap = 4.0f;   // cube bottom above the floor
const Vector3 GridOrigin{ -WorldSize / 2, FloorGap, -WorldSize / 2 };
const Vector3 GridCenter{ 0.0f, FloorGap + WorldSize / 2, 0.0f };
const Color Background{ 8, 10, 16, 255 };

const char *GameName = "Mikesh's Game of Life 3D";

// Simulation speeds selectable with the up / down keys (0 = max)
const float SpeedSteps[] = { 0.5f, 1, 2, 3, 5, 8, 10, 15, 20, 30, 45, 60, 0 };
constexpr int SpeedStepCount = sizeof (SpeedSteps) / sizeof (SpeedSteps[0]);

const char *HelpText = "[F1] - Show / close this help\n"
                       "[F10] - Exit the game\n"
                       "\n"
                       "SIMULATION\n"
                       "[Space] - Start / stop\n"
                       "[N] - One generation (when paused)\n"
                       "[Enter] - Random fill / clear\n"
                       "[Up] [Down] - Simulation speed\n"
                       "[ [ ] or [ ] ] - Previous / next rule preset\n"
                       "[Tab] - Show all / alive / dying cells\n"
                       "\n"
                       "CAMERA\n"
                       "[V] - Switch orbit / free flight\n"
                       "[Right mouse] - Look around / rotate\n"
                       "[Middle mouse] - Pan (orbit)\n"
                       "[Wheel] - Zoom / flight speed\n"
                       "[W A S D] - Fly, [E] [Q] up / down\n"
                       "[Shift] / [Ctrl] - Faster / slower\n"
                       "[O] - Auto rotation (orbit)\n"
                       "[H] - Reset camera\n"
                       "\n"
                       "LOOK\n"
                       "[Left] [Right] - Gap between cells\n"
                       "[F] - Fullscreen\n"
                       "[M] - Music on / off";

// "1234567" -> "1 234 567"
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

std::string
FormatSpeed (float speed)
{
  if (speed <= 0.0f)
    return "max";
  char buffer[32];
  std::snprintf (buffer, sizeof (buffer), speed < 1.0f ? "%.1f" : "%.0f",
                 speed);
  return std::string (buffer) + " gen/s";
}

int
ClosestSpeedStep (float speed)
{
  int best = 0;
  for (int i = 0; i < SpeedStepCount; i++)
    {
      if (std::fabs (SpeedSteps[i] - speed)
          < std::fabs (SpeedSteps[best] - speed))
        best = i;
    }
  return best;
}

std::string
RuleLabel (const Rule &rule)
{
  if (rule.name.empty ())
    return rule.ToString ();
  return rule.name + " (" + rule.ToString () + ")";
}

const char *
FilterLabel (CellFilter filter)
{
  switch (filter)
    {
    case CellFilter::AliveOnly:
      return "alive only";
    case CellFilter::DyingOnly:
      return "dying only";
    default:
      return "all cells";
    }
}

// Temporary environment until the laboratory arrives: dark floor with a grid
// and a frame around the cell cube
void
DrawEnvironment ()
{
  DrawPlane ({ 0.0f, -0.01f, 0.0f }, { 600.0f, 600.0f }, { 12, 15, 22, 255 });

  const float spacing = WorldSize / 8.0f;
  const int lines = 24;
  for (int i = -lines; i <= lines; i++)
    {
      float d = i * spacing;
      float fade = 1.0f - std::fabs (static_cast<float> (i)) / (lines + 1);
      Color c = { 30, 90, 110, static_cast<unsigned char> (110 * fade) };
      float extent = lines * spacing;
      DrawLine3D ({ d, 0.0f, -extent }, { d, 0.0f, extent }, c);
      DrawLine3D ({ -extent, 0.0f, d }, { extent, 0.0f, d }, c);
    }

  DrawCubeWiresV (GridCenter, { WorldSize, WorldSize, WorldSize },
                  { 40, 140, 170, 160 });
}

// Developer options from the command line, mainly for automated screenshots
struct DevOptions
{
  std::string screenshot; // save a screenshot to this file and quit
  float delay = 4.0f;     // seconds before the screenshot
  bool noIntro = false;
  bool mute = false;
  int preset = -1;
  int size = 0;
  float gap = -1.0f;
  bool fly = false;
  float zoom = 1.0f;
  bool showHelp = false;
};

DevOptions
ParseArguments (int argc, char **argv)
{
  DevOptions o;
  for (int i = 1; i < argc; i++)
    {
      std::string arg = argv[i];
      bool hasValue = i + 1 < argc;
      if (arg == "--screenshot" && hasValue)
        o.screenshot = argv[++i];
      else if (arg == "--delay" && hasValue)
        o.delay = static_cast<float> (std::atof (argv[++i]));
      else if (arg == "--preset" && hasValue)
        o.preset = std::atoi (argv[++i]);
      else if (arg == "--size" && hasValue)
        o.size = std::atoi (argv[++i]);
      else if (arg == "--gap" && hasValue)
        o.gap = static_cast<float> (std::atof (argv[++i]));
      else if (arg == "--no-intro")
        o.noIntro = true;
      else if (arg == "--mute")
        o.mute = true;
      else if (arg == "--fly")
        o.fly = true;
      else if (arg == "--show-help")
        o.showHelp = true;
      else if (arg == "--zoom" && hasValue)
        o.zoom = static_cast<float> (std::atof (argv[++i]));
    }
  return o;
}
}

int
main (int argc, char **argv)
{
  DevOptions dev = ParseArguments (argc, argv);

  // Run from the executable's folder so audio, shaders and config.ini are
  // found no matter where the game was started from
  ChangeDirectory (GetApplicationDirectory ());

  // ####################
  // # READ CONFIG FILE #
  // ####################

  Settings settings;
  settings.Startup ();

  // Command line overrides (not saved to config.ini)
  if (dev.noIntro || !dev.screenshot.empty ())
    settings.playIntro = false;
  if (dev.mute || !dev.screenshot.empty ())
    settings.music = false;
  if (dev.size > 0)
    settings.gridSize = std::clamp (dev.size, Automaton::MinSize,
                                    Automaton::MaxSize);
  if (dev.gap >= 0.0f)
    settings.cellGap = std::clamp (dev.gap, 0.0f, 0.45f);

  // ##################
  // # INICIALIZATION #
  // ##################

  unsigned int flags = FLAG_WINDOW_RESIZABLE | FLAG_WINDOW_HIGHDPI;
  if (settings.msaa)
    flags |= FLAG_MSAA_4X_HINT;
  if (settings.vsync)
    flags |= FLAG_VSYNC_HINT;
  SetConfigFlags (flags);

  InitWindow (settings.width, settings.height, GameName);
  if (settings.fullscreen)
    {
      ToggleBorderlessWindowed ();
    }
  SetTargetFPS (settings.fps);
  SetExitKey (KEY_F10);

  // ---------- Audio ----------
  InitAudioDevice ();
  bool playMusic = settings.music;
  Music music = LoadMusicStream ("audio/music.ogg");
  bool musicLoaded = IsMusicValid (music);
  if (musicLoaded)
    {
      SetMusicVolume (music, 1.0f);
      PlayMusicStream (music);
    }

  // ---------- Simulation ----------
  ThreadPool pool;
  Rule rule;
  Rule::Parse (settings.rule, rule); // validated in Settings::Startup
  int presetIndex = FindPreset (rule);
  if (dev.preset >= 0 && dev.preset < static_cast<int> (RulePresets ().size ()))
    presetIndex = dev.preset;
  if (presetIndex >= 0)
    rule = RulePresets ()[presetIndex];

  // Random fill: the preset's recommended one, or the config values
  auto randomize = [&settings] (World &w) {
    const Rule &r = w.GetRule ();
    bool own = r.seedCore > 0.0f;
    w.Randomize (own ? r.seedCore : settings.randomCore,
                 own ? r.seedDensity : settings.randomDensity);
    w.Start ();
  };

  World world (settings.gridSize, rule, pool);
  world.SetWrapEdges (settings.wrapEdges);
  int speedStep = ClosestSpeedStep (settings.simSpeed);
  world.SetSpeed (SpeedSteps[speedStep]);
  randomize (world);

  // ---------- Rendering ----------
  CellRenderer cells;
  if (!cells.Load ("shaders/cells.vs", "shaders/cells.fs"))
    {
      TraceLog (LOG_ERROR, "Failed to load the cell shaders");
    }
  cells.SetGrid (world.Size (), WorldSize, GridOrigin);
  cells.SetPalette (rule.states);

  CellRenderParams renderParams;
  float cellGap = settings.cellGap;
  world.SetAllFaces (cellGap > 0.001f);

  CameraController camera;
  camera.Setup (GridCenter, WorldSize);
  camera.SetMouseSensitivity (settings.mouseSensitivity);
  camera.SetInvertY (settings.invertMouseY);
  camera.Zoom (dev.zoom);
  if (dev.fly)
    camera.SetMode (ViewMode::Fly);
  float elapsed = 0.0f;

  // ---------- Help window ----------
  bool helpOpen = dev.showHelp;
  Rectangle helpWindow{ 40, 60, 440, 640 };
  bool dragHelp = false;
  Vector2 dragOffset{};

  // ---------- Intro ----------
  if (settings.playIntro)
    {
      Intro intro{};
      SetTargetFPS (60); // the intro animation is frame based
      while (!WindowShouldClose () && !intro.IsIntroFininsh ())
        {
          if (musicLoaded && playMusic)
            UpdateMusicStream (music);
          BeginDrawing ();
          ClearBackground (RAYWHITE);
          intro.UpdateLogoScreen ();
          intro.DrawLogoScreen ();
          EndDrawing ();
        }
      SetTargetFPS (settings.fps);
    }
  if (musicLoaded && !playMusic)
    {
      PauseMusicStream (music);
    }

  // #############
  // # MAIN LOOP #
  // #############

  while (!WindowShouldClose ())
    {
      float dt = std::min (GetFrameTime (), 0.1f);
      elapsed += dt;
      if (musicLoaded && playMusic)
        UpdateMusicStream (music);

      // -----------------
      // 1. Event handling
      // -----------------

      Vector2 mouse = GetMousePosition ();
      bool overHelp = helpOpen && CheckCollisionPointRec (mouse, helpWindow);

      // Drag the help window by its title bar
      if (helpOpen && !dragHelp && IsMouseButtonPressed (MOUSE_BUTTON_LEFT)
          && CheckCollisionPointRec (mouse, { helpWindow.x, helpWindow.y,
                                              helpWindow.width - 24, 24 }))
        {
          dragHelp = true;
          dragOffset = { mouse.x - helpWindow.x, mouse.y - helpWindow.y };
        }
      if (dragHelp)
        {
          helpWindow.x = mouse.x - dragOffset.x;
          helpWindow.y = mouse.y - dragOffset.y;
          if (!IsMouseButtonDown (MOUSE_BUTTON_LEFT))
            dragHelp = false;
        }

      if (IsKeyPressed (KEY_SPACE))
        {
          world.IsRunning () ? world.Stop () : world.Start ();
        }
      if (IsKeyPressed (KEY_N))
        {
          world.StepOnce ();
        }
      if (IsKeyPressed (KEY_ENTER) || IsKeyPressed (KEY_KP_ENTER))
        {
          // Same behaviour as the 2D version: empty -> random and run,
          // running -> new random state, paused -> clear
          if (world.IsEmpty () || world.IsRunning ())
            {
              randomize (world);
            }
          else
            {
              world.Clear ();
            }
        }
      if (IsKeyPressed (KEY_UP) || IsKeyPressedRepeat (KEY_UP))
        {
          speedStep = std::min (speedStep + 1, SpeedStepCount - 1);
          world.SetSpeed (SpeedSteps[speedStep]);
        }
      if (IsKeyPressed (KEY_DOWN) || IsKeyPressedRepeat (KEY_DOWN))
        {
          speedStep = std::max (speedStep - 1, 0);
          world.SetSpeed (SpeedSteps[speedStep]);
        }
      if (IsKeyPressed (KEY_RIGHT) || IsKeyPressedRepeat (KEY_RIGHT))
        {
          cellGap = std::min (cellGap + 0.05f, 0.45f);
          world.SetAllFaces (cellGap > 0.001f);
        }
      if (IsKeyPressed (KEY_LEFT) || IsKeyPressedRepeat (KEY_LEFT))
        {
          cellGap = std::max (cellGap - 0.05f, 0.0f);
          if (cellGap < 0.001f)
            cellGap = 0.0f;
          world.SetAllFaces (cellGap > 0.001f);
        }
      if (IsKeyPressed (KEY_LEFT_BRACKET) || IsKeyPressed (KEY_RIGHT_BRACKET))
        {
          const auto &presets = RulePresets ();
          int count = static_cast<int> (presets.size ());
          int step = IsKeyPressed (KEY_RIGHT_BRACKET) ? 1 : -1;
          if (presetIndex < 0)
            presetIndex = step > 0 ? 0 : count - 1;
          else
            presetIndex = (presetIndex + step + count) % count;
          world.SetRule (presets[presetIndex]);
          cells.SetPalette (presets[presetIndex].states);
          randomize (world);
        }
      if (IsKeyPressed (KEY_TAB))
        {
          CellFilter next = world.Filter () == CellFilter::All
                                ? CellFilter::AliveOnly
                            : world.Filter () == CellFilter::AliveOnly
                                ? CellFilter::DyingOnly
                                : CellFilter::All;
          world.SetFilter (next);
        }
      if (IsKeyPressed (KEY_V))
        {
          camera.ToggleMode ();
        }
      if (IsKeyPressed (KEY_O))
        {
          camera.ToggleAutoRotate ();
        }
      if (IsKeyPressed (KEY_H))
        {
          camera.ResetView ();
        }
      if (IsKeyPressed (KEY_F))
        {
          ToggleBorderlessWindowed ();
        }
      if (IsKeyPressed (KEY_F1) || (helpOpen && IsKeyPressed (KEY_ESCAPE)))
        {
          helpOpen = !helpOpen;
        }
      if (IsKeyPressed (KEY_M) && musicLoaded)
        {
          playMusic ? PauseMusicStream (music) : ResumeMusicStream (music);
          playMusic = !playMusic;
        }

      // -----------------
      // 2. Updating state
      // -----------------

      world.Update (dt);
      if (world.TakeFacesChanged ())
        {
          cells.Upload (world.Faces ());
        }

      bool mouseForCamera = !overHelp && !dragHelp;
      camera.Update (dt, mouseForCamera || camera.IsLooking (), true);
      renderParams.cellScale = 1.0f - cellGap;

      // ----------
      // 3. Drawing
      // ----------

      Camera3D view = camera.GetCamera ();

      BeginDrawing ();
      ClearBackground (Background);

      BeginMode3D (view);
      DrawEnvironment ();
      cells.Draw (view.position, renderParams);
      EndMode3D ();

      // Top bar
      const int screenWidth = GetScreenWidth ();
      const int screenHeight = GetScreenHeight ();
      DrawRectangle (0, 0, screenWidth, 30, Fade (BLACK, 0.65f));
      std::string info
          = std::string (GameName) + "  |  "
            + (world.IsRunning () ? "Running" : "Pause") + "  |  Generation "
            + std::to_string (world.Generation ()) + "  |  Alive "
            + FormatCount (world.Stats ().alive) + "  Dying "
            + FormatCount (world.Stats ().dying) + "  |  "
            + FormatSpeed (SpeedSteps[speedStep]) + "  |  F1 - help";
      DrawText (info.c_str (), 8, 6, 20, RAYWHITE);
      DrawFPS (screenWidth - 90, 6);

      // Bottom status line
      char status[256];
      std::snprintf (
          status, sizeof (status),
          "Rule: %s   |   Grid %d^3   |   Camera: %s%s   |   Showing %s   |"
          "   Step %.1f ms   |   Faces %s",
          RuleLabel (world.GetRule ()).c_str (), world.Size (),
          camera.Mode () == ViewMode::Orbit ? "orbit" : "free flight",
          camera.AutoRotate () && camera.Mode () == ViewMode::Orbit
              ? " (auto)"
              : "",
          FilterLabel (world.Filter ()), world.LastStepMs (),
          FormatCount (cells.FaceCount ()).c_str ());
      DrawRectangle (0, screenHeight - 26, screenWidth, 26,
                     Fade (BLACK, 0.55f));
      DrawText (status, 8, screenHeight - 21, 10 * 2 - 4, LIGHTGRAY);

      if (helpOpen)
        {
          helpOpen = !GuiWindowBox (helpWindow, "#193#Help");
          DrawText (HelpText, static_cast<int> (helpWindow.x) + 12,
                    static_cast<int> (helpWindow.y) + 36, 20, DARKGRAY);
        }

      bool quitAfterFrame = false;
      if (!dev.screenshot.empty () && elapsed >= dev.delay)
        {
          rlDrawRenderBatchActive ();
          Image shot = LoadImageFromScreen ();
          ExportImage (shot, dev.screenshot.c_str ());
          UnloadImage (shot);
          quitAfterFrame = true;
        }
      EndDrawing ();
      if (quitAfterFrame)
        break;
    }

  cells.Unload ();
  if (musicLoaded)
    UnloadMusicStream (music);
  CloseAudioDevice ();
  CloseWindow ();
}
