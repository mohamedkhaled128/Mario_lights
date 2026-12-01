# Mario Lights â€” Lights Out (OpenGL/GLUT)

A single-file C++ university computer-graphics project that presents the **Lights Out** puzzle with a retro platform-game visual theme. The game includes a 2D Mario-inspired scene and an optional 3D board; both modes share the same puzzle state and rules.

## Features

- Lights Out puzzle rules with normal and diagonal-neighbor modes.
- Solvable puzzle generation from a stored solution mask.
- Up to 20 undo records, three hints per puzzle, restart, pause, and new-puzzle actions.
- Move and elapsed-time tracking, level progression, and a course-clear screen.
- Animated tiles, highlighted hints, keyboard cursor, and mouse hover/click selection.
- 2D scenery and a 3D board with lighting, a movable camera, and ray-to-board mouse picking.
- Procedural retro sound effects and timer-driven MIDI background music using Windows multimedia APIs.

## Controls

| Input | Action |
| --- | --- |
| Mouse click | Start/select a menu option or press a tile |
| Arrow keys | Move the keyboard cursor across the board |
| Space / Enter | Start, press the selected tile, or advance after clearing a course |
| U | Undo the previous move (up to 20 moves) |
| H | Reveal a solution hint |
| P | Pause or resume |
| N | Start a new puzzle |
| R | Restart the current puzzle |
| M / D | Toggle normal or diagonal mode |
| 1 / 2 | Start a normal or diagonal world from the menu |
| 1 / 2 / 3 | Choose a 4Ã—4, 5Ã—5, or 6Ã—6 grid during play |
| V | Toggle 2D/3D rendering |
| Q / E | Orbit the 3D camera horizontally |
| T / G | Raise/lower the 3D camera |
| S | Toggle sound and music |
| Esc | Return to the title menu |

On Windows, the game also polls virtual keys so letter shortcuts continue to work across keyboard layouts.

## Build on Windows

1. Install Visual Studio with the **Desktop development with C++** workload and a compatible MSVC toolset.
2. Install 64-bit FreeGLUT. The project links `freeglut.lib`, `opengl32.lib`, and `glu32.lib`; Windows multimedia audio is linked through `winmm.lib` in the source.
3. Open `Lights out_project.slnx` and select the **x64** platform and **Debug** or **Release** configuration.
4. Build and run the solution. Make sure `freeglut.dll` is available beside the executable or on `PATH`.

### FreeGLUT path note

The checked-in Visual Studio project currently uses `E:\freeglut-master` for its FreeGLUT include, library, and runtime DLL paths. If FreeGLUT is installed elsewhere, update those paths in `Lights out_project/Lights out_project.vcxproj` before building. The project file specifies the MSVC `v145` toolset, so select an installed compatible toolset in Visual Studio if that exact toolset is unavailable.

## Project layout

```text
Lights out_project.slnx
Lights out_project/
  Lights out_project.cpp
  Lights out_project.vcxproj
  Lights out_project.vcxproj.filters
```

The main game, rendering, input, puzzle logic, and audio are kept together in `Lights out_project.cpp` with named functions and comments intended to make the project easy to discuss and present.

