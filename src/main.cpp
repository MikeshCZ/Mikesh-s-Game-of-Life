#include "camera_controller.hpp"
#include "cell_lights.hpp"
#include "cell_painter.hpp"
#include "cell_renderer.hpp"
#include "intro.hpp"
#include "lab.hpp"
#include "post_process.hpp"
#include "rules.hpp"
#include "settings.hpp"
#include "thread_pool.hpp"
#include "ui.hpp"
#include "world.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <raylib.h>
#include <raymath.h>
#include <rlgl.h>
#include <string>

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
  bool showMenu = false;
  int tab = 0;
  bool paintDemo = false;
  bool cinematic = false;
  bool noHud = false;
  int resize = 0; // apply this grid size after one second
  bool xray = false;
  float bloom = -1.0f;
  float fog = -1.0f;
  float labLight = -1.0f;
  float cellLight = -1.0f;
  int reflections = -1;
  int section = 0; // 1 = cut, 2 = slice
  int sectionAxis = 0;
  int sectionPos = -1;
  unsigned int seed = 0;  // random fill seed, 0 = random
  long long stopAt = -1;  // pause the simulation at this generation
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
      else if (arg == "--seed" && hasValue)
        o.seed = static_cast<unsigned int> (std::strtoul (argv[++i], nullptr, 10));
      else if (arg == "--stop-at" && hasValue)
        o.stopAt = std::atoll (argv[++i]);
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
      else if (arg == "--paint-demo")
        o.paintDemo = true;
      else if (arg == "--cinematic")
        o.cinematic = true;
      else if (arg == "--no-hud")
        o.noHud = true;
      else if (arg == "--resize" && hasValue)
        o.resize = std::atoi (argv[++i]);
      else if (arg == "--menu" && hasValue)
        {
          o.showMenu = true;
          o.tab = std::atoi (argv[++i]);
        }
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

  // Run from the executable's folder so assets/ and config.ini are found no
  // matter where the game was started from
  ChangeDirectory (GetApplicationDirectory ());

  // ####################
  // # READ CONFIG FILE #
  // ####################

  Settings settings;
  settings.Startup ();

  // Command line overrides (not saved to config.ini). The intro one stays out
  // of settings, so the panel's checkbox keeps the saved choice.
  const bool playIntro
      = settings.playIntro && !dev.noIntro && dev.screenshot.empty ();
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
  Music music = LoadMusicStream ("assets/music/music.ogg");
  bool musicLoaded = IsMusicValid (music);
  if (musicLoaded)
    {
      SetMusicVolume (music, 1.0f);
      PlayMusicStream (music);
    }

  // ---------- Runtime state shared by keys and the control panel ----------
  UiState state;
  state.music = settings.music;
  state.fullscreen = settings.fullscreen;
  state.speedStep = ClosestSpeedStep (settings.simSpeed);
  state.xray = dev.xray;
  state.helpOpen = dev.showHelp;
  state.menuOpen = dev.showMenu;
  state.tab = std::clamp (dev.tab, 0, 3);

  Rule::Parse (settings.rule, state.rule); // validated in Settings::Startup
  state.presetIndex = FindPreset (state.rule);
  if (dev.preset >= 0 && dev.preset < static_cast<int> (RulePresets ().size ()))
    state.presetIndex = dev.preset;
  if (state.presetIndex >= 0)
    state.rule = RulePresets ()[state.presetIndex];
  // Random fill: the preset's recommended one, or the config values
  state.fillCore = state.rule.seedCore > 0.0f ? state.rule.seedCore
                                              : settings.randomCore;
  state.fillDensity = state.rule.seedCore > 0.0f ? state.rule.seedDensity
                                                 : settings.randomDensity;

  // ---------- Simulation ----------
  ThreadPool pool;
  std::unique_ptr<World> world;
  CellRenderer cells;
  if (!cells.Load ("assets/shaders/cells.vs", "assets/shaders/cells.fs"))
    {
      TraceLog (LOG_ERROR, "Failed to load the cell shaders");
    }
  cells.SetPalette (state.rule.states);

  state.section.mode = static_cast<SectionMode> (dev.section);
  state.section.axis = std::clamp (dev.sectionAxis, 0, 2);
  state.section.position
      = dev.sectionPos >= 0 ? dev.sectionPos : settings.gridSize / 2;

  // (Re)create the world, e.g. when the grid size changes
  auto createWorld = [&] (int size) {
    world.reset (); // waits for a running generation
    world = std::make_unique<World> (size, state.rule, pool);
    world->SetWrapEdges (settings.wrapEdges);
    world->SetSpeed (SpeedStep (state.speedStep));
    world->SetTransitions (settings.transitions);
    world->SetAllFaces (settings.cellGap > 0.001f);
    world->SetFilter (state.filter);
    state.section.position = std::clamp (state.section.position, 0, size - 1);
    world->SetSection (state.section);
    cells.SetGrid (size, WorldSize, GridOrigin);
    state.gridSize = size;
  };
  auto randomize = [&] () {
    world->Randomize (state.fillCore, state.fillDensity, dev.seed);
    world->Start ();
  };
  auto applyRule = [&] () {
    world->SetRule (state.rule);
    cells.SetPalette (state.rule.states);
  };
  auto choosePreset = [&] (int index) {
    state.presetIndex = index;
    state.rule = RulePresets ()[index];
    state.fillCore = state.rule.seedCore;
    state.fillDensity = state.rule.seedDensity;
    applyRule ();
    randomize ();
  };

  createWorld (settings.gridSize);
  randomize ();
  if (dev.paintDemo)
    {
      // Empty grid, horizontal slice in the middle to paint on
      world->Clear ();
      world->Stop ();
      state.section = { SectionMode::Slice, 1, world->Size () / 2, 1 };
      world->SetSection (state.section);
    }

  // ---------- Rendering ----------
  CellRenderParams renderParams;
  renderParams.fogDensity = 0.0f; // the volumetric fog takes care of it

  PostProcess post;
  if (!post.Load ("assets/shaders"))
    {
      TraceLog (LOG_ERROR, "Failed to load the post processing shaders");
    }
  Lab lab;
  if (!lab.Load ("assets/shaders/lab.vs", "assets/shaders/lab.fs", GridOrigin,
                 WorldSize, settings.labLightStrength))
    {
      TraceLog (LOG_ERROR, "Failed to load the laboratory shaders");
    }
  CellLights cellLights;
  CellPainter painter;

  CameraController camera;
  camera.Setup (GridCenter, WorldSize);
  camera.SetBounds (lab.BoundsMin (), lab.BoundsMax ());
  camera.SetOrbitSphere (lab.SphereCenter (), lab.SphereRadius ());
  camera.Zoom (dev.zoom);
  if (dev.yaw < 999.0f || dev.pitch < 999.0f)
    camera.SetAngles (dev.yaw < 999.0f ? dev.yaw : -2.2f,
                      dev.pitch < 999.0f ? dev.pitch : -0.38f);
  if (dev.fly)
    camera.SetMode (ViewMode::Fly);
  if (dev.cinematic)
    camera.SetMode (ViewMode::Cinematic);
  state.hudHidden = dev.noHud;

  Ui ui;
  ui.Init ();
  float elapsed = 0.0f;
  bool mouseCapturedByUi = false; // left button went down over the UI

  // ---------- Intro ----------
  if (playIntro)
    {
      Intro intro{};
      SetTargetFPS (60); // the intro animation is frame based
      while (!WindowShouldClose () && !intro.IsIntroFininsh ())
        {
          if (musicLoaded && state.music)
            UpdateMusicStream (music);
          BeginDrawing ();
          ClearBackground (RAYWHITE);
          intro.UpdateLogoScreen ();
          intro.DrawLogoScreen ();
          EndDrawing ();
        }
      SetTargetFPS (settings.fps);
    }
  if (musicLoaded && !state.music)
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
      if (musicLoaded && state.music)
        UpdateMusicStream (music);

      // -----------------
      // 1. Event handling
      // -----------------

      const Vector2 mouse = GetMousePosition ();
      const bool uiWantsMouse = ui.WantsMouse (mouse, state);
      if (IsMouseButtonPressed (MOUSE_BUTTON_LEFT))
        mouseCapturedByUi = uiWantsMouse;
      if (!IsMouseButtonDown (MOUSE_BUTTON_LEFT))
        mouseCapturedByUi = false;

      const bool shift = IsKeyDown (KEY_LEFT_SHIFT) || IsKeyDown (KEY_RIGHT_SHIFT);
      const bool alt = IsKeyDown (KEY_LEFT_ALT) || IsKeyDown (KEY_RIGHT_ALT);

      // Keyboard shortcuts produce the same actions as the control panel
      UiActions actions;
      if (!ui.IsTyping ())
        {
          if (IsKeyPressed (KEY_ESCAPE))
            {
              if (state.helpOpen)
                state.helpOpen = false;
              else
                state.menuOpen = !state.menuOpen;
            }
          if (IsKeyPressed (KEY_F1))
            state.helpOpen = !state.helpOpen;
          if (IsKeyPressed (KEY_F2))
            state.hudHidden = !state.hudHidden;
          if (IsKeyPressed (KEY_SPACE))
            actions.toggleRun = true;
          if (IsKeyPressed (KEY_N))
            actions.step = true;
          if (IsKeyPressed (KEY_ENTER) || IsKeyPressed (KEY_KP_ENTER))
            {
              // Same behaviour as the 2D version: empty -> random and run,
              // running -> new random state, paused -> clear
              if (world->IsEmpty () || world->IsRunning ())
                actions.randomize = true;
              else
                actions.clear = true;
            }
          if (IsKeyPressed (KEY_UP) || IsKeyPressedRepeat (KEY_UP))
            state.speedStep = std::min (state.speedStep + 1, SpeedStepCount () - 1);
          if (IsKeyPressed (KEY_DOWN) || IsKeyPressedRepeat (KEY_DOWN))
            state.speedStep = std::max (state.speedStep - 1, 0);
          if (IsKeyPressed (KEY_RIGHT) || IsKeyPressedRepeat (KEY_RIGHT))
            {
              settings.cellGap = std::min (settings.cellGap + 0.05f, 0.45f);
              actions.gapChanged = true;
            }
          if (IsKeyPressed (KEY_LEFT) || IsKeyPressedRepeat (KEY_LEFT))
            {
              settings.cellGap = std::max (settings.cellGap - 0.05f, 0.0f);
              if (settings.cellGap < 0.01f)
                settings.cellGap = 0.0f;
              actions.gapChanged = true;
            }
          if (IsKeyPressed (KEY_LEFT_BRACKET) || IsKeyPressed (KEY_RIGHT_BRACKET))
            {
              int count = static_cast<int> (RulePresets ().size ());
              int step = IsKeyPressed (KEY_RIGHT_BRACKET) ? 1 : -1;
              state.presetIndex = state.presetIndex < 0
                                      ? (step > 0 ? 0 : count - 1)
                                      : (state.presetIndex + step + count) % count;
              actions.presetChosen = true;
            }
          if (IsKeyPressed (KEY_X))
            state.xray = !state.xray;
          if (IsKeyPressed (KEY_C))
            {
              if (shift)
                state.section.axis = (state.section.axis + 1) % 3;
              else
                state.section.mode = static_cast<SectionMode> (
                    (static_cast<int> (state.section.mode) + 1) % 3);
            }
          int move = 0;
          int stepSize = shift ? 8 : 1;
          if (IsKeyPressed (KEY_PERIOD) || IsKeyPressedRepeat (KEY_PERIOD))
            move += stepSize;
          if (IsKeyPressed (KEY_COMMA) || IsKeyPressedRepeat (KEY_COMMA))
            move -= stepSize;
          if (alt && !uiWantsMouse)
            move += static_cast<int> (GetMouseWheelMove ()) * stepSize;
          if (move != 0 && state.section.mode != SectionMode::Off)
            state.section.position = std::clamp (state.section.position + move,
                                                 0, world->Size () - 1);
          if (IsKeyPressed (KEY_TAB))
            {
              state.filter = static_cast<CellFilter> (
                  (static_cast<int> (state.filter) + 1) % 3);
              actions.filterChanged = true;
            }
          if (IsKeyPressed (KEY_V))
            actions.cameraMode = (static_cast<int> (camera.Mode ()) + 1) % 3;
          if (IsKeyPressed (KEY_O))
            actions.autoRotate = true;
          if (IsKeyPressed (KEY_H))
            actions.resetCamera = true;
          if (IsKeyPressed (KEY_F))
            actions.fullscreenChanged = true;
          if (IsKeyPressed (KEY_M))
            actions.musicChanged = true;
        }

      // -----------------
      // 2. Updating state
      // -----------------

      // Values that can change any time (keys, panel) are simply pushed
      // every frame, the world ignores unchanged ones
      world->SetSpeed (SpeedStep (state.speedStep));
      world->SetWrapEdges (settings.wrapEdges);
      world->SetSection (state.section);

      camera.SetMouseSensitivity (settings.mouseSensitivity);
      camera.SetInvertY (settings.invertMouseY);
      camera.SetFov (settings.fov);
      const bool cameraMouse = !uiWantsMouse || camera.IsLooking ();
      camera.Update (dt, cameraMouse, !ui.IsTyping (), !alt);
      Camera3D view = camera.GetCamera ();

      // Faces hidden inside the cell mass are culled while the camera is
      // outside of it
      world->SetViewer (Vector3Scale (Vector3Subtract (view.position,
                                                       GridOrigin),
                                      1.0f / cells.CellSize ()),
                        state.xray);

      // Drawing cells with the mouse (not while the camera or UI use it)
      bool paintMouse = !uiWantsMouse && !mouseCapturedByUi
                        && !camera.IsLooking ()
                        && !IsMouseButtonDown (MOUSE_BUTTON_RIGHT)
                        && !IsMouseButtonDown (MOUSE_BUTTON_MIDDLE);
      if (dev.paintDemo)
        {
          // Draw a circle with the "mouse" during the first 2.5 seconds
          float t = std::min (elapsed / 2.5f, 1.0f) * 2.0f * PI;
          float r = GetScreenHeight () * 0.18f;
          SetMousePosition (static_cast<int> (GetScreenWidth () * 0.5f + std::cos (t) * r),
                            static_cast<int> (GetScreenHeight () * 0.55f + std::sin (t) * r * 0.5f));
          painter.SimulateButton (elapsed > 0.3f && elapsed < 2.5f ? 1 : 0);
          paintMouse = true;
        }
      painter.Update (view, *world, GridOrigin, cells.CellSize (), paintMouse);

      world->Update (dt);
      if (dev.stopAt >= 0 && world->IsRunning ()
          && world->Generation () + (world->IsBusy () ? 1 : 0)
                 >= static_cast<unsigned long long> (dev.stopAt))
        world->Stop ();
      if (world->TakeFacesChanged ())
        {
          cells.Upload (world->Faces ());
          cells.UploadLod (world->LodFaces (), world->LodFactor ());
          cellLights.SetEmission (world->GetEmission (), cells.Palette (),
                                  cells.Glow (), GridOrigin, cells.CellSize (),
                                  world->Size (), settings.cellLightStrength);
        }
      cellLights.Blend (world->TransitionProgress ());

      renderParams.cellScale = 1.0f - settings.cellGap;
      renderParams.transition = world->TransitionProgress ();
      renderParams.xray = state.xray ? settings.xrayStrength : 0.0f;
      renderParams.time = static_cast<float> (GetTime ());

      // World coordinates of the section planes
      const Section &shown = world->GetSection ();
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

      PostSettings postSettings;
      postSettings.bloom = settings.bloomStrength > 0.0f;
      postSettings.bloomStrength = settings.bloomStrength;
      postSettings.exposure = settings.exposure;
      postSettings.fxaa = settings.fxaa;

      // ----------
      // 3. Drawing
      // ----------

      post.Resize (static_cast<int> (GetRenderWidth () * settings.renderScale),
                   static_cast<int> (GetRenderHeight () * settings.renderScale));

      BeginDrawing ();
      ClearBackground (BLACK);

      LabFrame labFrame;
      labFrame.cellGroupCount = cellLights.GroupCount ();
      labFrame.cellGroupStart = cellLights.GroupStart ();
      labFrame.cellGroupPositions = cellLights.GroupPositions ();
      labFrame.cellGroupColors = cellLights.GroupColors ();
      labFrame.cellLightPositions = cellLights.GroupedPositions ();
      labFrame.cellLightColors = cellLights.GroupedColors ();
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
          // The reflection is blurry: the coarse cells are enough
          if (!state.xray)
            cells.Draw (mirroredCamera, renderParams, true);
          labFrame.reflectionPass = true;
          labFrame.cameraPosition = mirroredCamera;
          labFrame.targetWidth = post.ReflectionWidth ();
          labFrame.targetHeight = post.ReflectionHeight ();
          lab.Draw (labFrame);
          if (state.xray)
            cells.Draw (mirroredCamera, renderParams, true);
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
      if (!state.xray)
        cells.Draw (view.position, renderParams);
      labFrame.reflectionPass = false;
      labFrame.cameraPosition = view.position;
      labFrame.useReflection = settings.reflections;
      labFrame.reflection = post.ReflectionTexture ();
      labFrame.targetWidth = post.Width ();
      labFrame.targetHeight = post.Height ();
      lab.Draw (labFrame);
      if (state.xray)
        cells.Draw (view.position, renderParams);
      if (renderParams.sectionAxis >= 0)
        {
          if (shown.mode == SectionMode::Slice)
            DrawSectionPlane (shown.axis, renderParams.sectionLow);
          DrawSectionPlane (shown.axis, renderParams.sectionHigh);
        }
      painter.DrawPreview (GridOrigin, cellSize);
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

      // HUD, help and control panel on top
      UiInfo info;
      info.world = world.get ();
      info.camera = &camera;
      info.faceCount = cells.FaceCount ();
      ui.Draw (state, settings, info, actions);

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

      // -------------------------------------------
      // 4. Actions from the keyboard and the panel
      // -------------------------------------------

      if (dev.resize > 0 && elapsed > 1.0f)
        {
          state.gridSize = dev.resize;
          actions.applyGridSize = true;
          dev.resize = 0;
        }

      if (actions.toggleRun)
        world->IsRunning () ? world->Stop () : world->Start ();
      if (actions.step)
        world->StepOnce ();
      if (actions.presetChosen && state.presetIndex >= 0)
        choosePreset (state.presetIndex);
      if (actions.ruleChanged)
        applyRule ();
      if (actions.applyGridSize && state.gridSize != world->Size ())
        {
          createWorld (state.gridSize);
          randomize ();
        }
      if (actions.randomize)
        randomize ();
      if (actions.clear)
        world->Clear ();
      if (actions.filterChanged)
        world->SetFilter (state.filter);
      if (actions.gapChanged)
        world->SetAllFaces (settings.cellGap > 0.001f);
      if (actions.transitionsChanged)
        world->SetTransitions (settings.transitions);
      if (actions.cameraMode >= 0)
        camera.SetMode (static_cast<ViewMode> (actions.cameraMode));
      if (actions.autoRotate)
        camera.ToggleAutoRotate ();
      if (actions.resetCamera)
        camera.ResetView ();
      if (actions.labLightChanged)
        lab.SetLightStrength (settings.labLightStrength);
      if (actions.cellLightChanged)
        cellLights.SetEmission (world->GetEmission (), cells.Palette (),
                                cells.Glow (), GridOrigin, cells.CellSize (),
                                world->Size (), settings.cellLightStrength);
      if (actions.musicChanged && musicLoaded)
        {
          state.music ? PauseMusicStream (music) : ResumeMusicStream (music);
          state.music = !state.music;
        }
      if (actions.fpsChanged)
        SetTargetFPS (settings.fps);
      if (actions.fullscreenChanged)
        {
          ToggleBorderlessWindowed ();
          state.fullscreen = !state.fullscreen;
        }
      if (actions.saveSettings)
        {
          settings.rule = state.rule.ToString ();
          settings.gridSize = world->Size ();
          settings.simSpeed = SpeedStep (state.speedStep);
          settings.randomCore = state.fillCore;
          settings.randomDensity = state.fillDensity;
          settings.music = state.music;
          settings.fullscreen = state.fullscreen;
          settings.SaveSettings ("config.ini");
          state.message = "SETTINGS SAVED TO CONFIG.INI";
          state.messageTime = 3.0f;
        }
    }

  world.reset ();
  lab.Unload ();
  post.Unload ();
  cells.Unload ();
  if (musicLoaded)
    UnloadMusicStream (music);
  CloseAudioDevice ();
  CloseWindow ();
}
