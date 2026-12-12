#include "camera_controller.hpp"
#include "cell_lights.hpp"
#include "cell_painter.hpp"
#include "cell_renderer.hpp"
#include "gpu_info.hpp"
#include "grid_lines.hpp"
#include "intro.hpp"
#include "lab.hpp"
#include "post_process.hpp"
#include "rules.hpp"
#include "settings.hpp"
#include "thread_pool.hpp"
#include "ui.hpp"
#include "view_cube.hpp"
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

#ifdef _WIN32
// Notebooks with two graphics cards: ask the NVIDIA and AMD drivers for the
// fast one. Without this, Windows runs the game on the integrated graphics.
extern "C"
{
  __declspec (dllexport) unsigned long NvOptimusEnablement = 1;
  __declspec (dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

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

// Translucent scanner plane with a frame, drawn additively over the cells
// (the cell grid on it comes from GridLines)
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
  int section = -1; // 0 = off, 1 = cut, 2 = slice, -1 = from config.ini
  int sectionAxis = -1;
  int sectionPos = -1;
  unsigned int seed = 0;  // random fill seed, 0 = random
  long long stopAt = -1;  // pause the simulation at this generation
  bool ortho = false;
  bool planar = false;    // start in the 2D game
  float togglePlanar = -1.0f; // switch 3D <-> 2D after this many seconds
  std::string view;       // view from: front, back, left, right, top, ...
  Vector2 pivotClick{ -1.0f, -1.0f }; // middle click here after 1 second
  bool doubleClick = false;           // middle double click after 2 seconds
  Vector3 zoomAt{ -1.0f, -1.0f, 1.0f }; // 2D: zoom by z at screen x, y after 1 s
  Vector2 cubeMouse{ -1.0f, -1.0f };  // pretend the mouse is here: 0..1
                                      // across the view cube
};

// Small reticle where the orbit pivot is (alpha 0..1)
void
DrawPivotMarker (Vector2 p, float alpha)
{
  const Color color = Fade ({ 130, 225, 245, 255 }, alpha);
  const Color shadow = Fade (BLACK, 0.5f * alpha);
  DrawRing (p, 7.0f, 10.0f, 0.0f, 360.0f, 32, shadow);
  DrawRing (p, 7.5f, 9.0f, 0.0f, 360.0f, 32, color);
  DrawCircleV (p, 2.0f, color);
  for (int k = 0; k < 4; k++)
    {
      Vector2 d{ k == 0 ? 1.0f : (k == 1 ? -1.0f : 0.0f),
                 k == 2 ? 1.0f : (k == 3 ? -1.0f : 0.0f) };
      DrawLineEx (Vector2Add (p, Vector2Scale (d, 12.0f)),
                  Vector2Add (p, Vector2Scale (d, 17.0f)), 1.5f, color);
    }
}

// Direction a named view looks from (see ViewCube), false when unknown
bool
NamedView (const std::string &name, Vector3 &direction)
{
  if (name == "front")
    direction = { 0, 0, 1 };
  else if (name == "back")
    direction = { 0, 0, -1 };
  else if (name == "right")
    direction = { 1, 0, 0 };
  else if (name == "left")
    direction = { -1, 0, 0 };
  else if (name == "top")
    direction = { 0, 1, 0 };
  else if (name == "bottom")
    direction = { 0, -1, 0 };
  else if (name == "iso")
    direction = { 1, 1, 1 };
  else
    return false;
  return true;
}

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
      else if (arg == "--ortho")
        o.ortho = true;
      else if (arg == "--2d")
        o.planar = true;
      else if (arg == "--toggle-2d" && hasValue)
        o.togglePlanar = static_cast<float> (std::atof (argv[++i]));
      else if (arg == "--view" && hasValue)
        o.view = argv[++i];
      else if (arg == "--pivot-click" && i + 2 < argc)
        {
          o.pivotClick.x = static_cast<float> (std::atof (argv[++i]));
          o.pivotClick.y = static_cast<float> (std::atof (argv[++i]));
        }
      else if (arg == "--double-click")
        o.doubleClick = true;
      else if (arg == "--zoom-at" && i + 3 < argc)
        {
          o.zoomAt.x = static_cast<float> (std::atof (argv[++i]));
          o.zoomAt.y = static_cast<float> (std::atof (argv[++i]));
          o.zoomAt.z = static_cast<float> (std::atof (argv[++i]));
        }
      else if (arg == "--cube-mouse" && i + 2 < argc)
        {
          o.cubeMouse.x = static_cast<float> (std::atof (argv[++i]));
          o.cubeMouse.y = static_cast<float> (std::atof (argv[++i]));
        }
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
  if (settings.vsync)
    flags |= FLAG_VSYNC_HINT;
  SetConfigFlags (flags);

  InitWindow (settings.width, settings.height, GameName);
  const std::string gpuName = GpuName ();
  TraceLog (LOG_INFO, "GPU: %s", gpuName.c_str ());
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
  state.xray = settings.xray || dev.xray;
  state.filter = static_cast<CellFilter> (settings.cellFilter);
  state.helpOpen = dev.showHelp;
  // The control panel is open at the start (after the intro). Automated
  // screenshots show it only when --menu asks for it.
  state.menuOpen = dev.showMenu || dev.screenshot.empty ();
  state.tab = std::clamp (dev.tab, 0, 3);

  // Each mode keeps its own rule (validated in Settings::Startup)
  state.planar = settings.mode2D || dev.planar;
  {
    Rule cubeRule;
    Rule planeRule;
    Rule::Parse (settings.rule, cubeRule);
    Rule::Parse (settings.rule2D, planeRule);
    planeRule.Limit (true);
    for (Rule *r : { &cubeRule, &planeRule })
      {
        const bool planar = r == &planeRule;
        int preset = FindPreset (*r, planar);
        if (preset >= 0)
          *r = RulePresets (planar)[preset];
      }
    state.rule = state.planar ? planeRule : cubeRule;
    state.otherRule = state.planar ? cubeRule : planeRule;
  }
  state.presetIndex = FindPreset (state.rule, state.planar);
  if (dev.preset >= 0
      && dev.preset < static_cast<int> (RulePresets (state.planar).size ()))
    state.presetIndex = dev.preset;
  if (state.presetIndex >= 0)
    state.rule = RulePresets (state.planar)[state.presetIndex];
  // Random fill of each mode from config.ini; a preset from the command line
  // brings its recommended one
  state.fillCore = state.planar ? settings.randomCore2D : settings.randomCore;
  state.fillDensity
      = state.planar ? settings.randomDensity2D : settings.randomDensity;
  state.otherFillCore = state.planar ? settings.randomCore : settings.randomCore2D;
  state.otherFillDensity
      = state.planar ? settings.randomDensity : settings.randomDensity2D;
  if (dev.preset >= 0 && state.presetIndex == dev.preset)
    {
      state.fillCore = state.rule.seedCore;
      state.fillDensity = state.rule.seedDensity;
    }

  // ---------- Simulation ----------
  ThreadPool pool;
  std::unique_ptr<World> world;
  CellRenderer cells;
  if (!cells.Load ("assets/shaders/cells.vs", "assets/shaders/cells.fs"))
    {
      TraceLog (LOG_ERROR, "Failed to load the cell shaders");
    }
  cells.SetPalette (state.rule.states);

  // Section from config.ini, the command line overrides it
  state.section.mode = static_cast<SectionMode> (
      dev.section >= 0 ? std::clamp (dev.section, 0, 2) : settings.sectionMode);
  state.section.axis
      = dev.sectionAxis >= 0 ? std::clamp (dev.sectionAxis, 0, 2)
                             : settings.sectionAxis;
  state.section.position
      = dev.sectionPos >= 0             ? dev.sectionPos
        : settings.sectionPosition >= 0 ? settings.sectionPosition
                                        : settings.gridSize / 2;
  state.section.thickness = settings.sectionThickness;

  // Where the cells are: the cube, or in the 2D game a single horizontal
  // layer at the bottom of where the cube was, seen from above
  Vector3 gridOrigin = GridOrigin;
  Vector3 gridExtent{ WorldSize, WorldSize, WorldSize };
  auto updateGridBox = [&] (int size) {
    const float cell = WorldSize / static_cast<float> (size);
    gridOrigin = GridOrigin;
    gridExtent = { WorldSize, state.planar ? cell : WorldSize, WorldSize };
  };
  updateGridBox (settings.gridSize);
  // Middle of the cells (where the camera of the 2D game looks)
  auto planeCenter = [&] () {
    return Vector3Add (gridOrigin, Vector3Scale (gridExtent, 0.5f));
  };
  // The section doesn't apply to the 2D game
  auto shownSection = [&] () {
    return state.planar ? Section{} : state.section;
  };

  Lab lab;
  if (!lab.Load ("assets/shaders/lab.vs", "assets/shaders/lab.fs", gridOrigin,
                 gridExtent, settings.labLightStrength))
    {
      TraceLog (LOG_ERROR, "Failed to load the laboratory shaders");
    }

  // (Re)create the world, e.g. when the grid size or the mode changes
  bool labBuilt = false;
  auto createWorld = [&] (int size) {
    world.reset (); // waits for a running generation
    world = std::make_unique<World> (size, state.planar ? 1 : 0, state.rule,
                                     pool);
    world->SetWrapEdges (settings.wrapEdges);
    world->SetSpeed (SpeedStep (state.speedStep));
    world->SetTransitions (settings.transitions);
    world->SetAllFaces (settings.cellGap > 0.001f);
    world->SetFilter (state.filter);
    state.section.position = std::clamp (state.section.position, 0, size - 1);
    world->SetSection (shownSection ());
    updateGridBox (size);
    cells.SetGrid (size, world->Height (), WorldSize, gridOrigin);
    // The frame around the cells follows them
    if (labBuilt)
      lab.SetCube (gridOrigin, gridExtent, settings.labLightStrength);
    labBuilt = true;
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
    state.rule = RulePresets (state.planar)[index];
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
      world->SetSection (shownSection ());
    }

  // ---------- Rendering ----------
  CellRenderParams renderParams;
  renderParams.fogDensity = 0.0f; // the volumetric fog takes care of it

  PostProcess post;
  if (!post.Load ("assets/shaders"))
    {
      TraceLog (LOG_ERROR, "Failed to load the post processing shaders");
    }
  CellLights cellLights;
  CellPainter painter;
  GridLines gridLines;
  if (!gridLines.Load ("assets/shaders/grid.vs", "assets/shaders/grid.fs"))
    {
      TraceLog (LOG_ERROR, "Failed to load the grid shaders");
    }

  CameraController camera;
  camera.Setup (GridCenter, WorldSize);
  camera.SetBounds (lab.BoundsMin (), lab.BoundsMax ());
  camera.SetHall (lab.HallMin (), lab.HallMax ());
  camera.SetOrbitSphere (lab.SphereCenter (), lab.SphereRadius ());
  if (state.planar)
    camera.SetPlanar (true, planeCenter ());
  camera.Zoom (dev.zoom);
  if (dev.yaw < 999.0f || dev.pitch < 999.0f)
    camera.SetAngles (dev.yaw < 999.0f ? dev.yaw : -2.2f,
                      dev.pitch < 999.0f ? dev.pitch : -0.38f);
  // Camera of the VIEW tab from config.ini (the mode and the auto rotation
  // apply to the cube only, the 2D game has a fixed view)
  camera.SetOrthographic (settings.orthographic || dev.ortho);
  camera.SetMode (dev.cinematic ? ViewMode::Cinematic
                  : dev.fly     ? ViewMode::Fly
                                : static_cast<ViewMode> (settings.cameraMode));
  if (settings.autoRotate != camera.AutoRotate ())
    camera.ToggleAutoRotate ();
  {
    Vector3 direction;
    if (NamedView (dev.view, direction))
      camera.ViewFrom (direction);
  }
  state.hudHidden = dev.noHud;

  Ui ui;
  ui.Init ();
  ViewCube viewCube;
  viewCube.Load ();

  // Point under a screen position for a new orbit pivot: the first shown
  // cell, otherwise the floor, walls or ceiling of the hall
  auto pickPivot = [&] (Vector2 screen, const Camera3D &view) {
    Ray ray = GetScreenToWorldRay (screen, view);
    const float cell = cells.CellSize ();
    CellHit hit;
    Vector3 origin = Vector3Scale (Vector3Subtract (ray.position, gridOrigin),
                                   1.0f / cell);
    if (world->Raycast (origin, ray.direction,
                        static_cast<float> (world->Size ()) * 8.0f, hit))
      {
        return Vector3Add (ray.position,
                           Vector3Scale (ray.direction, hit.distance * cell));
      }
    // Leaving the box of the hall
    const Vector3 lo = lab.BoundsMin ();
    const Vector3 hi = lab.BoundsMax ();
    const float p[3] = { ray.position.x, ray.position.y, ray.position.z };
    const float d[3] = { ray.direction.x, ray.direction.y, ray.direction.z };
    const float low[3] = { lo.x, lo.y, lo.z };
    const float high[3] = { hi.x, hi.y, hi.z };
    float t = 1e9f;
    for (int a = 0; a < 3; a++)
      {
        if (std::fabs (d[a]) < 1e-6f)
          continue;
        t = std::min (t, ((d[a] > 0.0f ? high[a] : low[a]) - p[a]) / d[a]);
      }
    t = std::max (t, 0.0f);
    return Vector3Add (ray.position, Vector3Scale (ray.direction, t));
  };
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
      const bool panelWantsMouse = ui.WantsMouse (mouse, state);
      // (no view cube in the 2D game, its view is fixed)
      const bool showCube = !state.hudHidden && !state.planar;
      const bool cubeWantsMouse = showCube && viewCube.WantsMouse (mouse);
      const bool uiWantsMouse = panelWantsMouse || cubeWantsMouse;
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
              int count = static_cast<int> (RulePresets (state.planar).size ());
              int step = IsKeyPressed (KEY_RIGHT_BRACKET) ? 1 : -1;
              state.presetIndex = state.presetIndex < 0
                                      ? (step > 0 ? 0 : count - 1)
                                      : (state.presetIndex + step + count) % count;
              actions.presetChosen = true;
            }
          if (IsKeyPressed (KEY_TWO) || IsKeyPressed (KEY_KP_2))
            actions.setPlanar = 1;
          if (IsKeyPressed (KEY_THREE) || IsKeyPressed (KEY_KP_3))
            actions.setPlanar = 0;
          // X-ray and the section only make sense in the cube
          if (IsKeyPressed (KEY_X) && !state.planar)
            state.xray = !state.xray;
          if (IsKeyPressed (KEY_C) && !state.planar)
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
          if (move != 0 && state.section.mode != SectionMode::Off
              && !state.planar)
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
          if (IsKeyPressed (KEY_P) || IsKeyPressed (KEY_KP_5))
            actions.toggleOrthographic = true;
          // Numeric keypad views as in Blender (Ctrl = the opposite side)
          const bool ctrl = IsKeyDown (KEY_LEFT_CONTROL)
                            || IsKeyDown (KEY_RIGHT_CONTROL);
          const float side = ctrl ? -1.0f : 1.0f;
          if (IsKeyPressed (KEY_KP_1))
            camera.ViewFrom ({ 0.0f, 0.0f, side });
          if (IsKeyPressed (KEY_KP_3))
            camera.ViewFrom ({ side, 0.0f, 0.0f });
          if (IsKeyPressed (KEY_KP_7))
            camera.ViewFrom ({ 0.0f, side, 0.0f });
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
      world->SetSection (shownSection ());

      // Resizing the window by hand changes the window size in the settings
      if (IsWindowResized () && !state.fullscreen && !IsWindowMaximized ())
        {
          settings.width = GetScreenWidth ();
          settings.height = GetScreenHeight ();
        }
      camera.SetMouseSensitivity (settings.mouseSensitivity);
      camera.SetInvertY (settings.invertMouseY);
      camera.SetFov (settings.fov);
      if (showCube)
        {
          const bool fakeMouse = dev.cubeMouse.x >= 0.0f;
          viewCube.Update (camera,
                           fakeMouse ? viewCube.PointInCube (dev.cubeMouse)
                                     : mouse,
                           fakeMouse || !panelWantsMouse);
        }
      const bool cameraMouse = !uiWantsMouse || camera.IsLooking ();
      camera.SetAspect (static_cast<float> (GetScreenWidth ())
                        / std::max (GetScreenHeight (), 1));
      const Camera3D viewBefore = camera.GetCamera ();
      camera.Update (dt, cameraMouse, !ui.IsTyping (), !alt);
      // Middle click: the point under the mouse becomes the orbit pivot
      Vector2 pivotClick;
      if (camera.TakePivotClick (pivotClick))
        camera.SetPivot (pickPivot (pivotClick, viewBefore));
      if (dev.pivotClick.x >= 0.0f && elapsed > 1.0f)
        {
          camera.SetPivot (pickPivot (dev.pivotClick, viewBefore));
          dev.pivotClick = { -1.0f, -1.0f };
        }
      if (dev.zoomAt.x >= 0.0f && elapsed > 1.0f)
        {
          camera.ZoomPlanar (dev.zoomAt.z, { dev.zoomAt.x, dev.zoomAt.y });
          dev.zoomAt.x = -1.0f;
        }
      if (dev.doubleClick && elapsed > 2.0f)
        {
          camera.FocusCenter ();
          dev.doubleClick = false;
        }
      Camera3D view = camera.GetCamera ();
      // An orthographic camera has no single eye: shading and the culling
      // of face directions use a point far back along the view direction
      const bool orthographic = view.projection == CAMERA_ORTHOGRAPHIC;
      const Vector3 viewForward
          = Vector3Normalize (Vector3Subtract (view.target, view.position));
      const Vector3 shadingEye
          = orthographic
                ? Vector3Subtract (view.position, Vector3Scale (viewForward, 4000.0f))
                : view.position;

      // Faces hidden inside the cell mass are culled while the camera is
      // outside of it
      const bool xrayOn = state.xray && !state.planar;
      world->SetViewer (Vector3Scale (Vector3Subtract (view.position,
                                                       gridOrigin),
                                      1.0f / cells.CellSize ()),
                        xrayOn);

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
      painter.Update (view, *world, gridOrigin, cells.CellSize (), paintMouse);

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
                                  cells.Glow (), gridOrigin, cells.CellSize (),
                                  world->Size (), settings.cellLightStrength);
        }
      cellLights.Blend (world->TransitionProgress ());

      renderParams.cellScale = 1.0f - settings.cellGap;
      renderParams.transition = world->TransitionProgress ();
      renderParams.xray = xrayOn ? settings.xrayStrength : 0.0f;
      renderParams.time = static_cast<float> (GetTime ());

      // World coordinates of the section planes
      const Section &shown = world->GetSection ();
      const float cellSize = cells.CellSize ();
      const float axisOrigin = shown.axis == 0   ? gridOrigin.x
                               : shown.axis == 1 ? gridOrigin.y
                                                 : gridOrigin.z;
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
          const Vector3 mirroredCamera{ shadingEye.x, -shadingEye.y,
                                        shadingEye.z };
          post.BeginReflection (Background);
          BeginMode3D (view);
          rlMultMatrixf (MatrixToFloatV (MatrixScale (1.0f, -1.0f, 1.0f)).v);
          rlSetCullFace (RL_CULL_FACE_FRONT);
          // The reflection is blurry: the coarse cells are enough
          if (!xrayOn)
            cells.Draw (mirroredCamera, renderParams, true);
          labFrame.reflectionPass = true;
          labFrame.cameraPosition = mirroredCamera;
          labFrame.targetWidth = post.ReflectionWidth ();
          labFrame.targetHeight = post.ReflectionHeight ();
          lab.Draw (labFrame);
          if (xrayOn)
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
      if (!xrayOn)
        cells.Draw (shadingEye, renderParams);
      labFrame.reflectionPass = false;
      labFrame.cameraPosition = shadingEye;
      labFrame.useReflection = settings.reflections;
      labFrame.reflection = post.ReflectionTexture ();
      labFrame.targetWidth = post.Width ();
      labFrame.targetHeight = post.Height ();
      lab.Draw (labFrame);

      // Grid of the cell borders, behind the cells: the layer of the 2D game,
      // or the three walls of the cube on the far side from the camera. A
      // plane is moved a hair away from the camera, so it stays behind the
      // faces of the cells lying on it.
      gridLines.SetStyle (settings.gridOpacity, settings.gridWidth);
      const int gridCells[3] = { world->Size (), world->Height (),
                                 world->Size () };
      const float eye[3] = { shadingEye.x, shadingEye.y, shadingEye.z };
      const float boxMin[3] = { gridOrigin.x, gridOrigin.y, gridOrigin.z };
      const float boxSize[3] = { gridExtent.x, gridExtent.y, gridExtent.z };
      const float gridEpsilon = cellSize * 0.01f;
      auto behindPlane = [&] (int axis, float coord) {
        return coord + (eye[axis] > coord ? -gridEpsilon : gridEpsilon);
      };
      if (gridLines.Visible ())
        {
          for (int axis = 0; axis < 3; axis++)
            {
              if (state.planar && axis != 1)
                continue;
              const bool eyeAbove
                  = eye[axis] > boxMin[axis] + boxSize[axis] * 0.5f;
              // The 2D game: the bottom of the layer, seen from above
              const float coord = eyeAbove || state.planar
                                      ? boxMin[axis]
                                      : boxMin[axis] + boxSize[axis];
              gridLines.DrawPlane (axis, behindPlane (axis, coord), gridOrigin,
                                   cellSize, gridCells);
            }
        }

      if (xrayOn)
        cells.Draw (shadingEye, renderParams);
      if (renderParams.sectionAxis >= 0)
        {
          if (shown.mode == SectionMode::Slice)
            DrawSectionPlane (shown.axis, renderParams.sectionLow);
          DrawSectionPlane (shown.axis, renderParams.sectionHigh);
          if (shown.mode == SectionMode::Slice)
            gridLines.DrawPlane (shown.axis,
                                 behindPlane (shown.axis, renderParams.sectionLow),
                                 gridOrigin, cellSize, gridCells);
          gridLines.DrawPlane (shown.axis,
                               behindPlane (shown.axis, renderParams.sectionHigh),
                               gridOrigin, cellSize, gridCells);
        }
      painter.DrawPreview (gridOrigin, cellSize);
      EndMode3D ();
      post.EndScene ();

      // Volumetric fog lit by the cells and the lab lights
      FogFrame fog;
      fog.enabled = settings.fogDensity > 0.0f;
      fog.density = settings.fogDensity;
      {
        Matrix viewMatrix = MatrixLookAt (view.position, view.target, view.up);
        double aspect = static_cast<double> (post.Width ()) / post.Height ();
        // Same projection as BeginMode3D
        const double top = view.fovy * 0.5;
        Matrix projection
            = orthographic
                  ? MatrixOrtho (-top * aspect, top * aspect, -top, top,
                                 rlGetCullDistanceNear (),
                                 rlGetCullDistanceFar ())
                  : MatrixPerspective (view.fovy * DEG2RAD, aspect,
                                       rlGetCullDistanceNear (),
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

      // Pivot marker, view cube, HUD, help and control panel on top
      const float marker = camera.PivotMarker ();
      if (marker > 0.0f && !state.hudHidden
          && Vector3DotProduct (Vector3Subtract (camera.Pivot (), view.position),
                                viewForward)
                 > 0.0f)
        DrawPivotMarker (GetWorldToScreen (camera.Pivot (), view), marker);
      if (showCube)
        viewCube.Draw (view, camera, actions.resetCamera);
      UiInfo info;
      info.world = world.get ();
      info.camera = &camera;
      info.faceCount = cells.FaceCount ();
      info.gpuName = gpuName.c_str ();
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
      if (dev.togglePlanar >= 0.0f && elapsed > dev.togglePlanar)
        {
          actions.setPlanar = state.planar ? 0 : 1;
          dev.togglePlanar = -1.0f;
        }
      if (actions.setPlanar >= 0 && (actions.setPlanar == 1) != state.planar)
        {
          // Keep the middle horizontal layer: 3D -> 2D takes it out of the
          // cube, 2D -> 3D puts the plane into the middle of the cube
          const std::vector<uint8_t> layer = world->Layer (world->Height () / 2);
          const bool running = world->IsRunning ();
          const int size = world->Size ();
          state.planar = actions.setPlanar == 1;
          std::swap (state.rule, state.otherRule);
          std::swap (state.fillCore, state.otherFillCore);
          std::swap (state.fillDensity, state.otherFillDensity);
          state.presetIndex = FindPreset (state.rule, state.planar);
          cells.SetPalette (state.rule.states);
          createWorld (size);
          world->SetLayer (state.planar ? 0 : size / 2, layer,
                           state.rule.states);
          if (running)
            world->Start ();
          camera.SetPlanar (state.planar, planeCenter ());
          state.message = state.planar ? "2D GAME" : "3D CUBE";
          state.messageTime = 2.0f;
        }
      if (actions.presetChosen && state.presetIndex >= 0)
        choosePreset (state.presetIndex);
      if (actions.ruleChanged)
        applyRule ();
      if (actions.applyGridSize && state.gridSize != world->Size ())
        {
          createWorld (state.gridSize);
          randomize ();
          if (state.planar)
            camera.SetPlanar (true, planeCenter ()); // the layer moved a bit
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
      if (actions.toggleOrthographic)
        camera.SetOrthographic (!camera.Orthographic ());
      if (actions.resetCamera)
        camera.ResetView ();
      if (actions.labLightChanged)
        lab.SetLightStrength (settings.labLightStrength);
      if (actions.cellLightChanged)
        cellLights.SetEmission (world->GetEmission (), cells.Palette (),
                                cells.Glow (), gridOrigin, cells.CellSize (),
                                world->Size (), settings.cellLightStrength);
      if (actions.musicChanged && musicLoaded)
        {
          state.music ? PauseMusicStream (music) : ResumeMusicStream (music);
          state.music = !state.music;
        }
      if (actions.fpsChanged)
        SetTargetFPS (settings.fps);
      if (actions.vsyncChanged)
        {
          if (settings.vsync)
            SetWindowState (FLAG_VSYNC_HINT);
          else
            ClearWindowState (FLAG_VSYNC_HINT);
        }
      if (actions.fullscreenChanged)
        {
          ToggleBorderlessWindowed ();
          state.fullscreen = !state.fullscreen;
        }
      // Back in a window (or a new size picked there): use the chosen size,
      // centered on the monitor
      if ((actions.fullscreenChanged || actions.windowSizeChanged)
          && !state.fullscreen)
        {
          const int monitor = GetCurrentMonitor ();
          const Vector2 monitorPos = GetMonitorPosition (monitor);
          SetWindowSize (settings.width, settings.height);
          SetWindowPosition (
              static_cast<int> (monitorPos.x)
                  + std::max (GetMonitorWidth (monitor) - settings.width, 0) / 2,
              static_cast<int> (monitorPos.y)
                  + std::max (GetMonitorHeight (monitor) - settings.height, 0) / 2);
        }
      if (actions.saveSettings)
        {
          settings.mode2D = state.planar;
          settings.rule = (state.planar ? state.otherRule : state.rule).ToString ();
          settings.rule2D
              = (state.planar ? state.rule : state.otherRule).ToString ();
          settings.gridSize = world->Size ();
          settings.simSpeed = SpeedStep (state.speedStep);
          settings.randomCore = state.planar ? state.otherFillCore : state.fillCore;
          settings.randomDensity
              = state.planar ? state.otherFillDensity : state.fillDensity;
          settings.randomCore2D
              = state.planar ? state.fillCore : state.otherFillCore;
          settings.randomDensity2D
              = state.planar ? state.fillDensity : state.otherFillDensity;
          settings.music = state.music;
          settings.fullscreen = state.fullscreen;
          // The 2D game always has the orbit camera without rotation: keep
          // the saved choice of the cube then
          if (!state.planar)
            {
              settings.cameraMode = static_cast<int> (camera.Mode ());
              settings.autoRotate = camera.AutoRotate ();
            }
          settings.orthographic = camera.Orthographic ();
          settings.cellFilter = static_cast<int> (state.filter);
          settings.xray = state.xray;
          settings.sectionMode = static_cast<int> (state.section.mode);
          settings.sectionAxis = state.section.axis;
          settings.sectionPosition = state.section.position;
          settings.sectionThickness = state.section.thickness;
          settings.SaveSettings ("config.ini");
          state.message = "SETTINGS SAVED TO CONFIG.INI";
          state.messageTime = 3.0f;
        }
    }

  world.reset ();
  viewCube.Unload ();
  gridLines.Unload ();
  lab.Unload ();
  post.Unload ();
  cells.Unload ();
  if (musicLoaded)
    UnloadMusicStream (music);
  CloseAudioDevice ();
  CloseWindow ();
}
