<a href="https://www.buymeacoffee.com/michalsara" target="_blank"><img src="https://cdn.buymeacoffee.com/buttons/v2/default-red.png" alt="Buy Me A Coffee" style="height: 60px !important;width: 217px !important;" ></a>

# Mikesh's Game of Life 3D

A true three-dimensional cellular automaton running inside a sci-fi containment laboratory. Written in C++17 with [raylib](https://www.raylib.com/) and custom GLSL shaders.

![Mikesh's Game of Life 3D](screenshot.jpg)

## Overview

[Conway's Game of Life](https://en.wikipedia.org/wiki/Conway%27s_Game_of_Life) is a cellular automaton devised by the British mathematician John Horton Conway in 1970. This game takes the idea into three dimensions: the board is a cube of cells, every cell has 26 neighbours (or 6) and the rules decide which cells are born, which survive and which die.

The rules are multi-state ("Generations"): a cell that dies does not disappear at once, it fades out over several generations. Alive cells glow cyan, dying cells go from orange through magenta to deep blue, and their light fills the laboratory around them.

## Features

- **3D cellular automaton** from 16³ to 256³ cells. The simulation runs in the background on all CPU cores, so the view stays smooth even with millions of cells.
- **Multi-state rules** in the `survive/born/states/neighbourhood` notation, 16 presets and a live rule editor.
- **Glowing neon cells** with smooth transitions: new cells grow, dying cells shrink and colors blend between generations.
- **A laboratory lit by the cells**: HDR rendering, bloom, AgX tone mapping, mirror reflections in the floor, volumetric fog and voxel ambient occlusion.
- **Look inside**: x-ray view, a section that cuts the cube or shows a single slice along any axis, filter for alive or dying cells.
- **Draw cells with the mouse** directly in 3D.
- **Three cameras**: orbit, free flight and a cinematic flythrough.
- **Control panel** for everything, settings are saved to `config.ini`.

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
| neighbourhood | `M` (Moore) counts all 26 surrounding cells, `N` (von Neumann) only the 6 face neighbours. |

Built-in presets (each comes with a random fill that suits it):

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

## Building

Requirements:

- C++17 compiler and [CMake](https://cmake.org/) 3.25 or newer.
- A graphics card with OpenGL 3.3 (on macOS OpenGL 4.1, which every Mac has).
- Internet connection for the first build: CMake downloads and builds [raylib](https://github.com/raysan5/raylib) 6.2 automatically. [raygui](https://github.com/raysan5/raygui) is already part of the `ext` folder.

### macOS

```sh
cmake -S . -B build
cmake --build build -j
./build/Mikesh-s-Game-of-Life
```

### Windows (MSYS2)

Install [MSYS2](https://www.msys2.org/), open the UCRT64 terminal and install the tools:

```sh
pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja
```

Then build and run:

```sh
cmake -S . -B build -G Ninja
cmake --build build
./build/Mikesh-s-Game-of-Life.exe
```

### Notes

- To use a raylib that is already installed instead of downloading it, configure with `-DUSE_SYSTEM_RAYLIB=ON`.
- The `.vscode` folder contains build tasks and launch configurations for both systems. They build in Debug mode, which is fine: the simulation code is always compiled with optimizations.
- The music, the shaders and `config.ini` are looked up next to the executable, so the game can be started from any folder.

## Controls

Press `F1` in the game for this list and `Esc` for the control panel.

| Key | Action |
| --- | --- |
| `Space` | Start / stop the simulation |
| `N` | One generation (when paused) |
| `Enter` | Random fill, or clear the grid when paused |
| `Up` / `Down` | Simulation speed |
| `[` / `]` | Previous / next rule preset |
| `Left mouse` | Add cells (drag to paint along a plane) |
| `Shift` + `Left mouse` | Remove cells |
| `V` | Orbit camera / free flight / cinematic flythrough |
| `Right mouse` | Look around / rotate the orbit |
| `Middle mouse` | Pan the orbit |
| `Mouse wheel` | Zoom / flight speed |
| `W` `A` `S` `D`, `E` `Q` | Fly, up and down (`Shift` faster, `Ctrl` slower) |
| `O` | Automatic rotation (orbit) |
| `H` | Reset the camera |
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

When the grid is empty, new cells are drawn on the section plane (if a section is shown) or on the middle plane of the cube facing the camera. A one cell thick slice therefore works as a 2D drawing layer, just like the original Game of Life.

## Control panel

| Tab | Contents |
| --- | --- |
| SIM | Start, step, random fill, clear, speed, size and density of the random fill, grid size, statistics |
| RULE | Preset, rule as text, toggles for the survive / born neighbour counts, number of states, neighbourhood, wrap around edges |
| VIEW | Camera mode, automatic rotation, cell filter, x-ray, section (mode, axis, position, slice thickness), gap between cells |
| GFX | Bloom, exposure, light of the cells and of the lab, fog, resolution, reflections, anti-aliasing, smooth transitions, music, fullscreen, **save settings** |

## Config file

The start-up settings live in `config.ini` next to the executable. The file is created on the first start and new keys are added automatically. `SAVE SETTINGS` in the GFX tab writes the current state into it.

| Key | Default | Meaning |
| --- | --- | --- |
| `width`, `height` | 1600, 900 | Window size |
| `fps` | 0 | Frame rate limit, 0 = no limit (vertical sync decides) |
| `vsync`, `fullscreen`, `msaa` | true, false, true | Window options |
| `music`, `playIntro` | true, true | Background music, raylib intro |
| `gridSize` | 128 | Cells along one edge of the cube (16 - 256) |
| `rule` | `4/4/5/M` | Rule at start-up |
| `wrapEdges` | false | Cells on opposite faces of the cube are neighbours |
| `simSpeed` | 10 | Generations per second, 0 = as fast as possible |
| `randomCore`, `randomDensity` | 0.35, 0.35 | Random fill for rules that are not presets |
| `renderScale` | 1 | Internal resolution (0.5 - 1), lower it for more speed |
| `bloomStrength`, `exposure` | 0.12, 1 | Glow and brightness |
| `fxaa`, `transitions`, `reflections` | true | Anti-aliasing, smooth transitions, floor reflections |
| `fogDensity` | 0.0005 | Volumetric fog, 0 = off |
| `cellLightStrength`, `labLightStrength` | 1, 1 | Light of the cells and of the lab's ceiling lights |
| `xrayStrength` | 0.35 | Brightness of the x-ray view |
| `cellGap` | 0 | Gap between cells (0 - 0.45) |
| `mouseSensitivity`, `invertMouseY` | 1, false | Mouse look |

If the game runs slowly with a large grid, lower `renderScale` or turn off `reflections`.

## Command line options

Mostly for testing and making pictures:

| Option | Effect |
| --- | --- |
| `--no-intro`, `--mute` | Skip the intro, no music |
| `--preset N`, `--size N` | Start with preset number N (from 0) / grid size N |
| `--cinematic`, `--no-hud` | Start the flythrough, hide the interface |
| `--screenshot file.png --delay S` | Save a screenshot after S seconds and quit |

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
