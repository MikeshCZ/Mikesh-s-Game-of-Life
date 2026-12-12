#include "camera_controller.hpp"
#include "cell_lights.hpp"
#include "cell_renderer.hpp"
#include "intro.hpp"
#include "lab.hpp"
#include "post_process.hpp"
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
// Clear color of the HDR scene (linear values, the tone mapper lifts them)
const Color Background{ 2, 3, 5, 255 };

const char *GameName = "Mikesh's Game of Life 3D";

// Simulation speeds selectable with the up / down keys (0 = max)
const float SpeedSteps[] = { 0.5f, 1, 2, 3, 5, 8, 10, 15, 20, 30, 45, 60, 0 };
constexpr int SpeedStepCount = sizeof (SpeedSteps) / sizeof (SpeedSteps[0]);

const char *HelpLeft = "[F1] - Show / close this help\n"
                       "[F10] - Exit the game\n"
                       "\n"
                       "SIMULATION\n"
                       "[Space] - Start / stop\n"
                       "[N] - One generation (when paused)\n"
                       "[Enter] - Random fill / clear\n"
                       "[Up] [Down] - Simulation speed\n"
                       "[ [ ] or [ ] ] - Previous / next rule\n"
                       "\n"
                       "CAMERA\n"
                       "[V] - Switch orbit / free flight\n"
                       "[Right mouse] - Look around / rotate\n"
                       "[Middle mouse] - Pan (orbit)\n"
                       "[Wheel] - Zoom / flight speed\n"
                       "[W A S D] - Fly, [E] [Q] up / down\n"
                       "[Shift] / [Ctrl] - Faster / slower\n"
                       "[O] - Auto rotation (orbit)\n"
                       "[H] - Reset camera";

const char *HelpRight = "LOOK INSIDE\n"
                        "[X] - X-ray view\n"
                        "[C] - Section: off / cut / slice\n"
                        "[Shift + C] - Section axis X / Y / Z\n"
                        "[,] [.] - Move the section\n"
                        "   (or [Alt + Wheel], [Shift] = faster)\n"
                        "[Tab] - Show all / alive / dying\n"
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

// Point on a section plane: axis = plane normal, (u, v) = offsets inside the
// plane from the grid corner
Vector3
SectionPoint (int axis, float coord, float u, float v)
{
  switch (axis)
    {
    case 0:
      return { coord, GridOrigin.y + u, GridOrigin.z + v };
    case 1:
      return { GridOrigin.x + u, coord, GridOrigin.z + v };
    default:
      return { GridOrigin.x + u, GridOrigin.y + v, coord };
    }
}

// Translucent scanner plane with a grid, drawn additively over the cells
void
DrawSectionPlane (int axis, float coord)
{
  const float lo = -WorldSize * 0.04f;
  const float hi = WorldSize * 1.04f;
  rlDrawRenderBatchActive ();
  rlDisableBackfaceCulling ();
  rlDisableDepthMask ();
  BeginBlendMode (BLEND_ADDITIVE);

  rlBegin (RL_QUADS);
  rlColor4ub (6, 40, 55, 28);
  for (Vector3 p : { SectionPoint (axis, coord, lo, lo),
                     SectionPoint (axis, coord, hi, lo),
                     SectionPoint (axis, coord, hi, hi),
                     SectionPoint (axis, coord, lo, hi) })
    {
      rlVertex3f (p.x, p.y, p.z);
    }
  rlEnd ();

  const Color grid{ 20, 110, 140, 60 };
  for (int i = 0; i <= 8; i++)
    {
      float t = WorldSize * i / 8.0f;
      DrawLine3D (SectionPoint (axis, coord, t, lo),
                  SectionPoint (axis, coord, t, hi), grid);
      DrawLine3D (SectionPoint (axis, coord, lo, t),
                  SectionPoint (axis, coord, hi, t), grid);
    }
  const Color border{ 80, 220, 255, 255 };
  Vector3 a = SectionPoint (axis, coord, lo, lo);
  Vector3 b = SectionPoint (axis, coord, hi, lo);
  Vector3 c = SectionPoint (axis, coord, hi, hi);
  Vector3 d = SectionPoint (axis, coord, lo, hi);
  DrawLine3D (a, b, border);
  DrawLine3D (b, c, border);
  DrawLine3D (c, d, border);
  DrawLine3D (d, a, border);

  EndBlendMode ();
  rlEnableDepthMask ();
  rlEnableBackfaceCulling ();
}

const char *
SectionLabel (const Section &section)
{
  static char buffer[64];
  if (section.mode == SectionMode::Off)
    return "off";
  const char axes[] = { 'X', 'Y', 'Z' };
  std::snprintf (buffer, sizeof (buffer), "%s %c %d",
                 section.mode == SectionMode::Cut ? "cut" : "slice",
                 axes[section.axis], section.position);
  return buffer;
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
  float yaw = 1000.0f;   // radians, 1000 = keep default
  float pitch = 1000.0f;
  bool showHelp = false;
  bool xray = false;
  float bloom = -1.0f;
  float fog = -1.0f;
  float labLight = -1.0f;
  float cellLight = -1.0f;
  int reflections = -1;
  int section = 0; // 1 = cut, 2 = slice
  int sectionAxis = 0;
  int sectionPos = -1;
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
      else if (arg == "--xray")
        o.xray = true;
      else if (arg == "--bloom" && hasValue)
        o.bloom = static_cast<float> (std::atof (argv[++i]));
      else if (arg == "--fog" && hasValue)
        o.fog = static_cast<float> (std::atof (argv[++i]));
      else if (arg == "--lablight" && hasValue)
        o.labLight = static_cast<float> (std::atof (argv[++i]));
      else if (arg == "--celllight" && hasValue)
        o.cellLight = static_cast<float> (std::atof (argv[++i]));
      else if (arg == "--reflections" && hasValue)
        o.reflections = std::atoi (argv[++i]);
      else if (arg == "--section" && hasValue)
        {
          std::string mode = argv[++i];
          o.section = mode == "cut" ? 1 : (mode == "slice" ? 2 : 0);
        }
      else if (arg == "--section-axis" && hasValue)
        o.sectionAxis = std::atoi (argv[++i]);
      else if (arg == "--section-pos" && hasValue)
        o.sectionPos = std::atoi (argv[++i]);
      else if (arg == "--show-help")
        o.showHelp = true;
      else if (arg == "--yaw" && hasValue)
        o.yaw = static_cast<float> (std::atof (argv[++i]));
      else if (arg == "--pitch" && hasValue)
        o.pitch = static_cast<float> (std::atof (argv[++i]));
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
  if (dev.bloom >= 0.0f)
    settings.bloomStrength = dev.bloom;
  if (dev.fog >= 0.0f)
    settings.fogDensity = dev.fog;
  if (dev.labLight >= 0.0f)
    settings.labLightStrength = dev.labLight;
  if (dev.cellLight >= 0.0f)
    settings.cellLightStrength = dev.cellLight;
  if (dev.reflections >= 0)
    settings.reflections = dev.reflections != 0;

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
  rlSetClipPlanes (0.03, 1000.0);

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
  world.SetTransitions (settings.transitions);
  bool xray = dev.xray;

  Section section;
  section.mode = static_cast<SectionMode> (dev.section);
  section.axis = std::clamp (dev.sectionAxis, 0, 2);
  section.position = dev.sectionPos >= 0 ? dev.sectionPos : world.Size () / 2;
  world.SetSection (section);

  PostProcess post;
  if (!post.Load ("shaders"))
    {
      TraceLog (LOG_ERROR, "Failed to load the post processing shaders");
    }
  Lab lab;
  if (!lab.Load ("shaders/lab.vs", "shaders/lab.fs", GridOrigin, WorldSize,
                 settings.labLightStrength))
    {
      TraceLog (LOG_ERROR, "Failed to load the laboratory shaders");
    }
  CellLights cellLights;
  renderParams.fogDensity = 0.0f; // the volumetric fog takes care of it

  PostSettings postSettings;
  postSettings.bloom = settings.bloomStrength > 0.0f;
  postSettings.bloomStrength = settings.bloomStrength;
  postSettings.exposure = settings.exposure;
  postSettings.fxaa = settings.fxaa;

  CameraController camera;
  camera.Setup (GridCenter, WorldSize);
  camera.SetBounds (lab.BoundsMin (), lab.BoundsMax ());
  camera.SetMouseSensitivity (settings.mouseSensitivity);
  camera.SetInvertY (settings.invertMouseY);
  camera.Zoom (dev.zoom);
  if (dev.yaw < 999.0f || dev.pitch < 999.0f)
    camera.SetAngles (dev.yaw < 999.0f ? dev.yaw : -2.2f,
                      dev.pitch < 999.0f ? dev.pitch : -0.38f);
  if (dev.fly)
    camera.SetMode (ViewMode::Fly);
  float elapsed = 0.0f;

  // ---------- Help window ----------
  bool helpOpen = dev.showHelp;
  Rectangle helpWindow{ 40, 60, 860, 470 };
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
      const bool shift = IsKeyDown (KEY_LEFT_SHIFT) || IsKeyDown (KEY_RIGHT_SHIFT);
      const bool alt = IsKeyDown (KEY_LEFT_ALT) || IsKeyDown (KEY_RIGHT_ALT);
      if (IsKeyPressed (KEY_X))
        {
          xray = !xray;
        }
      if (IsKeyPressed (KEY_C))
        {
          if (shift)
            section.axis = (section.axis + 1) % 3;
          else
            section.mode = static_cast<SectionMode> (
                (static_cast<int> (section.mode) + 1) % 3);
        }
      {
        int move = 0;
        int stepSize = shift ? 8 : 1;
        if (IsKeyPressed (KEY_PERIOD) || IsKeyPressedRepeat (KEY_PERIOD))
          move += stepSize;
        if (IsKeyPressed (KEY_COMMA) || IsKeyPressedRepeat (KEY_COMMA))
          move -= stepSize;
        if (alt && !overHelp)
          move += static_cast<int> (GetMouseWheelMove ()) * stepSize;
        if (move != 0 && section.mode != SectionMode::Off)
          section.position
              = std::clamp (section.position + move, 0, world.Size () - 1);
      }
      world.SetSection (section);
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
          cellLights.SetEmission (world.GetEmission (), cells.Palette (),
                                  cells.Glow (), GridOrigin, cells.CellSize (),
                                  world.Size (), settings.cellLightStrength);
        }
      cellLights.Blend (world.TransitionProgress ());

      bool mouseForCamera = !overHelp && !dragHelp;
      camera.Update (dt, mouseForCamera || camera.IsLooking (), true, !alt);
      renderParams.cellScale = 1.0f - cellGap;
      renderParams.transition = world.TransitionProgress ();
      renderParams.xray = xray ? settings.xrayStrength : 0.0f;
      renderParams.time = static_cast<float> (GetTime ());

      // World coordinates of the section planes
      const Section &shown = world.GetSection ();
      const float cellSize = cells.CellSize ();
      const float axisOrigin = shown.axis == 0   ? GridOrigin.x
                               : shown.axis == 1 ? GridOrigin.y
                                                 : GridOrigin.z;
      renderParams.sectionAxis = -1;
      renderParams.sectionLow = -1e9f;
      renderParams.sectionHigh = 1e9f;
      if (shown.mode == SectionMode::Cut)
        {
          renderParams.sectionAxis = shown.axis;
          renderParams.sectionHigh
              = axisOrigin + (shown.position + 1) * cellSize;
        }
      else if (shown.mode == SectionMode::Slice)
        {
          renderParams.sectionAxis = shown.axis;
          renderParams.sectionLow = axisOrigin + shown.position * cellSize;
          renderParams.sectionHigh
              = axisOrigin + (shown.position + shown.thickness) * cellSize;
        }

      // ----------
      // 3. Drawing
      // ----------

      Camera3D view = camera.GetCamera ();

      post.Resize (static_cast<int> (GetRenderWidth () * settings.renderScale),
                   static_cast<int> (GetRenderHeight () * settings.renderScale));

      BeginDrawing ();
      ClearBackground (BLACK);

      LabFrame labFrame;
      labFrame.cellLightPositions = cellLights.Positions ();
      labFrame.cellLightColors = cellLights.Colors ();
      labFrame.cellLightCount = cellLights.Count ();
      labFrame.cellLightRadius = cellLights.Radius ();
      labFrame.time = static_cast<float> (GetTime ());

      // Mirrored scene for the floor reflection: the world is flipped at
      // the floor plane, which also flips the triangle winding
      if (settings.reflections)
        {
          const Vector3 mirroredCamera{ view.position.x, -view.position.y,
                                        view.position.z };
          post.BeginReflection (Background);
          BeginMode3D (view);
          rlMultMatrixf (MatrixToFloatV (MatrixScale (1.0f, -1.0f, 1.0f)).v);
          rlSetCullFace (RL_CULL_FACE_FRONT);
          if (!xray)
            cells.Draw (mirroredCamera, renderParams);
          labFrame.reflectionPass = true;
          labFrame.cameraPosition = mirroredCamera;
          labFrame.targetWidth = post.ReflectionWidth ();
          labFrame.targetHeight = post.ReflectionHeight ();
          lab.Draw (labFrame);
          if (xray)
            cells.Draw (mirroredCamera, renderParams);
          rlDrawRenderBatchActive ();
          rlSetCullFace (RL_CULL_FACE_BACK);
          EndMode3D ();
          post.EndReflection ();
        }

      // 3D scene into the HDR target. Solid cells go first, they hide most
      // of the expensive lab pixels behind them; the see-through x-ray cells
      // must come after everything solid.
      post.BeginScene (Background);
      BeginMode3D (view);
      if (!xray)
        cells.Draw (view.position, renderParams);
      labFrame.reflectionPass = false;
      labFrame.cameraPosition = view.position;
      labFrame.useReflection = settings.reflections;
      labFrame.reflection = post.ReflectionTexture ();
      labFrame.targetWidth = post.Width ();
      labFrame.targetHeight = post.Height ();
      lab.Draw (labFrame);
      if (xray)
        cells.Draw (view.position, renderParams);
      if (renderParams.sectionAxis >= 0)
        {
          if (shown.mode == SectionMode::Slice)
            DrawSectionPlane (shown.axis, renderParams.sectionLow);
          DrawSectionPlane (shown.axis, renderParams.sectionHigh);
        }
      EndMode3D ();
      post.EndScene ();

      // Volumetric fog lit by the cells and the lab lights
      FogFrame fog;
      fog.enabled = settings.fogDensity > 0.0f;
      fog.density = settings.fogDensity;
      fog.cameraPosition = view.position;
      {
        Matrix viewMatrix = MatrixLookAt (view.position, view.target, view.up);
        double aspect = static_cast<double> (post.Width ()) / post.Height ();
        Matrix projection = MatrixPerspective (
            view.fovy * DEG2RAD, aspect, rlGetCullDistanceNear (),
            rlGetCullDistanceFar ());
        fog.invViewProjection
            = MatrixInvert (MatrixMultiply (viewMatrix, projection));
      }
      for (int i = 0; i < CellLights::CoarseLights; i++)
        {
          fog.lightPositions[fog.lightCount] = cellLights.CoarsePositions ()[i];
          fog.lightColors[fog.lightCount] = cellLights.CoarseColors ()[i];
          fog.lightRadii[fog.lightCount] = cellLights.CoarseRadius ();
          fog.lightCount++;
        }
      for (const LabLight &light : lab.Lights ())
        {
          if (fog.lightCount >= FogFrame::MaxLights)
            break;
          fog.lightPositions[fog.lightCount] = light.position;
          fog.lightColors[fog.lightCount] = light.color;
          fog.lightRadii[fog.lightCount] = light.radius;
          fog.lightCount++;
        }

      // Fog, bloom, tone mapping, anti-aliasing -> screen
      post.Present (postSettings, fog);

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
          "Rule: %s   |   Grid %d^3   |   Camera: %s%s   |   Showing %s%s"
          "   |   Section: %s   |   Step %.1f ms   |   Faces %s",
          RuleLabel (world.GetRule ()).c_str (), world.Size (),
          camera.Mode () == ViewMode::Orbit ? "orbit" : "free flight",
          camera.AutoRotate () && camera.Mode () == ViewMode::Orbit
              ? " (auto)"
              : "",
          FilterLabel (world.Filter ()), xray ? " (x-ray)" : "",
          SectionLabel (shown), world.LastStepMs (),
          FormatCount (cells.FaceCount ()).c_str ());
      DrawRectangle (0, screenHeight - 26, screenWidth, 26,
                     Fade (BLACK, 0.55f));
      DrawText (status, 8, screenHeight - 21, 10 * 2 - 4, LIGHTGRAY);

      if (helpOpen)
        {
          helpOpen = !GuiWindowBox (helpWindow, "#193#Help");
          DrawText (HelpLeft, static_cast<int> (helpWindow.x) + 12,
                    static_cast<int> (helpWindow.y) + 36, 20, DARKGRAY);
          DrawText (HelpRight,
                    static_cast<int> (helpWindow.x + helpWindow.width / 2) + 12,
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

  lab.Unload ();
  post.Unload ();
  cells.Unload ();
  if (musicLoaded)
    UnloadMusicStream (music);
  CloseAudioDevice ();
  CloseWindow ();
}
