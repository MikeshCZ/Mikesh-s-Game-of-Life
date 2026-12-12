<a href="https://www.buymeacoffee.com/michalsara" target="_blank"><img src="https://cdn.buymeacoffee.com/buttons/v2/default-red.png" alt="Buy Me A Coffee" style="height: 60px !important;width: 217px !important;" ></a>

# Mikesh's Game of Life 3D

English | [Česky](README.cs.md)

A true three-dimensional cellular automaton running inside a sci-fi containment laboratory. Written in C++17 with [raylib](https://www.raylib.com/) and custom GLSL shaders.

![Mikesh's Game of Life 3D](screenshot.jpg)

## Overview

[Conway's Game of Life](https://en.wikipedia.org/wiki/Conway%27s_Game_of_Life) is a cellular automaton devised by the British mathematician John Horton Conway in 1970. This game takes the idea into three dimensions: the board is a cube of cells, every cell has 26 neighbours (or 6) and the rules decide which cells are born, which survive and which die.

The rules are multi-state ("Generations"): a cell that dies does not disappear at once, it fades out over several generations. Alive cells glow cyan, dying cells go from orange through magenta to deep blue, and their light fills the laboratory around them.

## Features

- **3D cellular automaton** from 16³ to 256³ cells. The simulation runs in the background on all CPU cores, so the view stays smooth even with millions of cells.
- **The classic 2D game** as a second mode: a single layer of cells seen from above, with its own 14 presets (Conway's Life, HighLife, Brian's Brain, ...).
- **Multi-state rules** in the `survive/born/states/neighbourhood` notation, 16 presets for the cube and a live rule editor.
- **Glowing neon cells** with smooth transitions: new cells grow, dying cells shrink and colors blend between generations.
- **A laboratory lit by the cells**: HDR rendering, bloom, AgX tone mapping, mirror reflections in the floor, volumetric fog and voxel ambient occlusion.
- **Look inside**: x-ray view, a section that cuts the cube or shows a single slice along any axis, filter for alive or dying cells, a grid along the cell borders.
- **Draw cells with the mouse** directly in 3D.
- **Three cameras**: orbit, free flight and a cinematic flythrough, plus a view cube for quick views.
- **Control panel** for everything: every setting can be saved to `config.ini` and every tab can be reset to its defaults.

| Section through the cube | X-ray view |
| --- | --- |
| ![Section](docs/section.jpg) | ![X-ray](docs/xray.jpg) |

![Control panel](docs/panel.jpg)

## Rules

A rule is written as `survive/born/states/neighbourhood`, for example `4/4/5/M`:

| Part | Meaning |
| --- | --- |
| survive | Numbers of alive neighbours with which an alive cell stays alive. A list and ranges are allowed: `2,6,9` or `4-7`. |
| born | Numbers of alive neighbours with which a dead cell becomes alive. |
| states | `2` is the classic alive / dead. With more states an alive cell that does not survive goes through `states - 2` dying states before it is dead. Only alive cells count as neighbours. |
| neighbourhood | `M` (Moore) counts all 26 surrounding cells, `N` (von Neumann) only the 6 face neighbours. In the 2D game it is 8 and 4. |

Built-in presets of the cube (each comes with a random fill that suits it):

| Preset | Rule |
| --- | --- |
| 445 | `4/4/5/M` |
| Amoeba | `9-26/5-7,12-13,15/5/M` |
| Architecture | `4-6/3/2/M` |
| Builder | `2,6,9/4,6,8-9/10/M` |
| Clouds | `13-26/13-14,17-19/2/M` |
| Coral | `5-8/6-7,9,12/4/M` |
| Crystal Growth | `0-6/1,3/2/N` |
| Diamond Growth | `5-6/1-3/7/N` |
| Expanding Shell | `6,7-9,11,13,15-16,18/6-10,13-14,16,18-19,22-25/5/M` |
| Life 3D (B5/S45) | `4-5/5/2/M` |
| Pulse Waves | `3/1-3/10/M` |
| Pyroclastic | `4-7/6-8/10/M` |
| Shells | `3,5,7,9,11,15,17,19,21,23-24,26/3,6,8-9,11,14-17,19,24/7/M` |
| Slow Decay | `1,4,8,11,13-26/13-26/5/M` |
| Stable Structures | `13-26/14-19/2/M` |
| von Neumann Builder | `1-3/1,4-5/5/N` |

Built-in presets of the 2D game:

| Preset | Rule |
| --- | --- |
| Conway's Life | `2-3/3/2/M` |
| HighLife | `2-3/3,6/2/M` |
| Day & Night | `3-4,6-8/3,6-8/2/M` |
| Seeds | `/2/2/M` |
| Life without Death | `0-8/3/2/M` |
| Maze | `1-5/3/2/M` |
| Coral | `4-8/3/2/M` |
| 2x2 | `1-2,5/3,6/2/M` |
| Diamoeba | `5-8/3,5-8/2/M` |
| Brian's Brain | `/2/3/M` |
| Star Wars | `3-5/2/4/M` |
| Frogs | `1-2/3-4/3/M` |
| Sticks | `3-6/2/6/M` |
| Lava | `1-5/4-8/8/M` |

## Building

The project is built with [premake](https://premake.github.io/), which generates makefiles (or a Visual Studio solution). Everything needed is in the repository:

| Folder | Contents |
| --- | --- |
| `src/` | Source code of the game |
| `assets/` | Music and shaders, copied next to the binary after every build |
| `build/` | `premake5.lua`, premake binaries for macOS, Windows and Linux, the `ecc` module for `compile_commands.json` |
| `build/external/` | [raylib](https://github.com/raysan5/raylib) and [raygui](https://github.com/raysan5/raygui) with its "cyber" style (both master), downloaded by premake on the first run |
| `bin/Debug/`, `bin/Release/` | The built game together with `assets/` and `config.ini` |

Requirements:

- A C++17 compiler with make, or Visual Studio 2022 on Windows.
- A graphics card with OpenGL 3.3 (on macOS OpenGL 4.1, which every Mac has).
- Internet connection for the first run of premake (it downloads raylib and raygui).

The configurations are `debug_x64`, `debug_arm64`, `release_x64` and `release_arm64`. The name of the game binary comes from the name of the repository folder.

### macOS

```sh
cd build
./premake5.osx gmake
cd ..
make config=release_arm64        # Intel Mac: config=release_x64
./bin/Release/Mikesh-s-Game-of-Life
```

### Windows (MSYS2)

Install [MSYS2](https://www.msys2.org/), open the UCRT64 terminal and install the compiler and make:

```sh
pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-make
```

Then build and run:

```sh
cd build
./premake5.exe gmake
cd ..
mingw32-make config=release_x64
./bin/Release/Mikesh-s-Game-of-Life.exe
```

The release build on Windows runs without a console window.

### Windows (Visual Studio)

```bat
cd build
premake5.exe vs2022
```

Then open `Mikesh-s-Game-of-Life.sln` in the repository folder.

### Linux

GLFW needs the X11 and OpenGL development packages, on Debian / Ubuntu for example:

```sh
sudo apt install build-essential libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev
cd build
./premake5 gmake
cd ..
make config=release_x64
./bin/Release/Mikesh-s-Game-of-Life
```

### Notes

- raylib and raygui are downloaded from their master branches into `build/external/raylib-master` and `build/external/raygui-master`. Delete a folder and run premake again to get a newer version.
- `--graphics=opengl43` (e.g. `./premake5.osx gmake --graphics=opengl43`) builds raylib for OpenGL 4.3 instead of 3.3.
- `./premake5.osx ecc` (or `premake5.exe ecc`, `./premake5 ecc`) writes `build/compile_commands.json` for clangd.
- The `.vscode` folder contains build tasks and launch configurations for macOS, Windows and Linux. They run premake and make automatically. Debug builds are fine for playing: the simulation code is always compiled with optimizations.
- The game looks for `assets/` and `config.ini` next to its binary, so it can be started from any folder.

## Controls

Press `F1` in the game for this list (the help opens next to the control panel and can be dragged by its title bar) and `Esc` for the control panel.

| Key | Action |
| --- | --- |
| `Space` | Start / stop the simulation |
| `N` | One generation (when paused) |
| `Enter` | Random fill, or clear the grid when paused |
| `Up` / `Down` | Simulation speed |
| `[` / `]` | Previous / next rule preset |
| `2` / `3` | The 2D game / the 3D cube |
| `Left mouse` | Add cells (drag to paint along a plane) |
| `Shift` + `Left mouse` | Remove cells |
| `V` | Orbit camera / free flight / cinematic flythrough |
| `Right mouse` | Look around / rotate the orbit |
| `Middle mouse` | Pan the orbit; a click (without dragging) makes the point under the mouse the new pivot: the camera stays and turns to it (the orthographic view slides), rotating and zooming then go around it; a double click goes back to the middle of the cube |
| `Mouse wheel` | Zoom |
| `W` `A` `S` `D`, `E` `Q` | Fly, up and down (`Shift` faster, `Ctrl` slower) |
| `O` | Automatic rotation (orbit) |
| `H` | Reset the camera |
| `P` or `Numpad 5` | Perspective / orthographic view (orbit) |
| `Numpad 1` / `3` / `7` | View from the front / right / top (`Ctrl` = the opposite side) |
| `X` | X-ray view |
| `C` | Section: off / cut / slice |
| `Shift` + `C` | Section axis X / Y / Z |
| `,` / `.` or `Alt` + `Mouse wheel` | Move the section (`Shift` = 8 cells) |
| `Tab` | Show all / alive / dying cells |
| `Left` / `Right` | Gap between cells |
| `F` | Fullscreen |
| `M` | Music on / off |
| `F1` | Help |
| `F2` | Hide the interface (for screenshots and videos) |
| `Esc` | Control panel |
| `F10` | Exit |

**2D game.** `2` (or *2D GAME* in the SIM tab of the control panel) squeezes the cube into a single horizontal layer of cells lying on the pedestal: the classic Game of Life, with its own set of rules (Conway's Life by default, HighLife, Day & Night, Seeds, Brian's Brain, ...) and at most 8 neighbours. The camera looks straight down at it in an orthographic view and doesn't turn or pan; the mouse wheel zooms in towards the mouse (zoomed out fully, the whole layer is in view again). Drawing cells works as in 3D. `3` goes back to the cube. Switching keeps the middle horizontal layer: the plane goes into the middle of the cube and the other way round. Each mode remembers its own rule (`rule` and `rule2D` in config.ini, `mode2D` for the mode).

The orthographic view can't be zoomed out so far that it shows anything outside the hall (from high up it looks in through the ceiling).

The view cube in the top right corner turns with the camera. Click a face, an edge or a corner to look from there, drag it to rotate the view. The buttons below it reset the view and switch between the perspective and the orthographic projection.

When the grid is empty, new cells are drawn on the section plane (if a section is shown) or on the middle plane of the cube facing the camera. A one cell thick slice therefore works as a 2D drawing layer, just like the original Game of Life.

## Control panel

| Tab | Contents |
| --- | --- |
| SIM | 3D cube / 2D game, start, step, random fill, clear, speed, size and density of the random fill, grid size, statistics |
| RULE | Preset, rule as text, toggles for the survive / born neighbour counts, number of states, neighbourhood, wrap around edges |
| VIEW | Camera mode, automatic rotation, orthographic view, mouse speed and invert Y, cell filter, x-ray, section (mode, axis, position, slice thickness), gap between cells, cell grid (opacity, line width) |
| GFX | Bloom, exposure, light of the cells and of the lab, fog, resolution, reflections, anti-aliasing, smooth transitions, window / fullscreen, window size, field of view, FPS limit, vsync, music, intro, the graphics card in use |

The cell grid draws lines along the cell borders on the three walls of the cube on the far side from the camera, under the cells of the 2D game and on the section plane. The cells cover it, so it shows in the empty places. The line width is in screen pixels, so it does not change with the distance.

The control panel is open when the game starts (after the intro). At the bottom of every tab, **SAVE TO CONFIG.INI** writes the settings to `config.ini` and **RESET DEFAULTS** sets the values of that tab back to the defaults (the table below). The reset of the SIM tab keeps the 3D / 2D choice and only moves the grid size slider, *APPLY* then restarts the world with it. The reset of the RULE tab picks the default rule as if it was chosen from the preset list.

## Config file

The start-up settings live in `config.ini` next to the executable (`bin/Debug` or `bin/Release`). The file is created on the first start and new keys are added automatically. `SAVE TO CONFIG.INI` at the bottom of the control panel writes the current state into it. Values outside the allowed range are clamped when the game starts; the ranges are the same as the sliders in the control panel. Everything in the file can also be set in the control panel.

| Key | Default | Meaning |
| --- | --- | --- |
| `width`, `height` | 1600, 900 | Window size (in window mode) |
| `fps` | 0 | Frame rate limit, 0 = no limit (vertical sync decides) |
| `vsync`, `fullscreen` | true, false | Vertical sync, borderless fullscreen (native resolution of the monitor) |
| `music`, `playIntro` | true, true | Background music, raylib intro |
| `gridSize` | 128 | Cells along one edge of the cube (16 - 256) |
| `rule` | `4/4/5/M` | Rule at start-up |
| `wrapEdges` | false | Cells on opposite faces of the cube are neighbours |
| `simSpeed` | 10 | Generations per second (up to 60, rounded to the nearest panel step), 0 = as fast as possible |
| `rule2D`, `mode2D` | `2-3/3/2/M`, false | Rule of the 2D game, start in the 2D game |
| `randomCore`, `randomDensity` | 0.3, 0.3 | Random fill of the cube: core size and density (choosing a preset sets its recommended fill) |
| `randomCore2D`, `randomDensity2D` | 0.8, 0.3 | Random fill of the 2D game |
| `renderScale` | 1 | Internal resolution (0.25 - 1), lower it for more speed |
| `bloomStrength`, `exposure` | 0.12, 1 | Glow (0 - 0.5) and brightness (0.2 - 4) |
| `fxaa`, `transitions`, `reflections` | true | Anti-aliasing, smooth transitions, floor reflections |
| `fogDensity` | 0.0005 | Volumetric fog (0 - 0.004), 0 = off |
| `cellLightStrength`, `labLightStrength` | 1, 1 | Light of the cells (0 - 5) and of the lab's ceiling lights (0 - 4) |
| `xrayStrength` | 0.35 | Brightness of the x-ray view (0.05 - 1.5) |
| `cellGap` | 0 | Gap between cells (0 - 0.45) |
| `mouseSensitivity`, `invertMouseY` | 1, false | Mouse look (sensitivity 0.1 - 5) |
| `fov` | 60 | Vertical field of view in degrees (30 - 110) |
| `cameraMode`, `autoRotate` | orbit, false | Camera of the cube: `orbit`, `flight` or `cinematic`, automatic rotation |
| `orthographic` | false | Orthographic orbit camera |
| `cellFilter`, `xray` | all, false | Cells shown (`all`, `alive`, `dying`), x-ray view |
| `sectionMode`, `sectionAxis` | off, x | Section `off`, `cut` or `slice` along `x`, `y` or `z` |
| `sectionPosition`, `sectionThickness` | -1, 1 | Section position in cells (-1 = middle of the grid), layers of the slice (1 - 16) |
| `gridOpacity`, `gridWidth` | 0.3, 1 | Lines along the cell borders on the far walls of the cube, under the 2D game and on the section plane: opacity (0 - 1, 0 = off), width in pixels (0.5 - 4) |

## Performance

If the game runs slowly with a large grid, lower `renderScale` (*RESOLUTION* in the GFX tab) or turn off `reflections`.

**Notebooks with two graphics cards.** Windows often runs OpenGL programs on the slow integrated graphics. The game asks the NVIDIA and AMD drivers for the fast card, and the GFX tab shows which card draws the game (*GPU*). If it still shows the integrated one (Intel or AMD Radeon Graphics), choose the game in Windows Settings → System → Display → Graphics and set it to *High performance*, or pick the high-performance NVIDIA processor for it in the NVIDIA Control Panel. On battery or in a silent power mode the graphics card also runs much slower.

## Command line options

Mostly for testing and making pictures. They are not saved to `config.ini` by themselves, but a value they change in the control panel is saved with *SAVE TO CONFIG.INI*.

| Option | Effect |
| --- | --- |
| `--no-intro`, `--mute` | Skip the intro, no music |
| `--preset N`, `--size N` | Start with preset number N (from 0) / grid size N |
| `--resize N` | Change the grid size to N after one second |
| `--cinematic`, `--fly`, `--no-hud` | Start the flythrough / free flight, hide the interface |
| `--menu N`, `--show-help` | Open the control panel on tab N (0 = SIM ... 3 = GFX) / open the help |
| `--screenshot file.png --delay S` | Save a screenshot after S seconds and quit (the control panel stays closed unless `--menu` is given) |
| `--ortho`, `--view NAME` | Orthographic view / look from front, back, left, right, top, bottom or iso |
| `--yaw A`, `--pitch A`, `--zoom F` | Camera direction in radians / multiply the orbit distance (< 1 = closer) |
| `--xray`, `--gap G` | X-ray view / gap between cells (0 - 0.45) |
| `--section cut\|slice`, `--section-axis N`, `--section-pos P` | Section mode, axis (0 = X, 1 = Y, 2 = Z) and position in cells |
| `--bloom B`, `--fog D`, `--lablight L`, `--celllight C`, `--reflections 0\|1` | Override these graphics settings |
| `--pivot-click X Y`, `--cube-mouse U V` | Middle click at screen point X, Y after one second / pretend the mouse is over the view cube (U, V from 0 to 1) |
| `--double-click` | Middle double click (back to the middle of the cube) after two seconds |
| `--2d`, `--toggle-2d S` | Start in the 2D game / switch between 3D and 2D after S seconds |
| `--zoom-at X Y F` | 2D game: zoom by F at screen point X, Y after one second (like the mouse wheel) |
| `--seed N`, `--stop-at G` | Same random fill every time / pause at generation G (repeatable pictures) |
| `--paint-demo` | Empty grid, a slice to draw on, and the mouse draws a circle |

## Credits

- The original 2D version was inspired by Programming With Nick and his [Conway's Game of Life tutorial in C++ & raylib - OOP](https://youtu.be/daFYGrXq0aw?si=TnnAfXES8tl2I8s9) ([repository](https://github.com/educ8s/CPP-Game-Of-Life-with-raylib)).
- [raylib](https://www.raylib.com/) and [raygui](https://github.com/raysan5/raygui) by Ramon Santamaria, including the raygui "cyber" style (zlib license).
- AgX tone mapping: polynomial fit by Benjamin Wrensch (MIT license), based on AgX by Troy Sobotka.
- Bloom after Jorge Jimenez, "Next Generation Post Processing in Call of Duty: Advanced Warfare" (SIGGRAPH 2014).
- FXAA after Timothy Lottes.
- The 3D rule presets were collected by [Softology](https://softologyblog.wordpress.com/).

Thank you.

## License

GPL-3.0, see [LICENSE](LICENSE).

# Enjoy the Game of Life!

## If you like this repository you can **[buy me a coffee](https://www.buymeacoffee.com/michalsara)**. Thank You!
