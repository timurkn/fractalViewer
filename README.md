# Fractal Viewer

A real-time fractal explorer in OpenGL. Iteration and coloring run in a fragment
shader in double precision, so zooming and panning stay smooth and detailed.

## Features

- 4 fractals: Mandelbrot, Julia, Burning Ship, Tricorn
- 4 color palettes
- Zoom toward the cursor and drag to pan
- Double precision (fp64) for deep zoom, down to about `1e-13`
- Lower-res preview while moving, full quality once the view settles
- Manual or automatic iteration count
- Julia mode: pick the constant `c` by right-clicking or with the arrow keys

## Requirements

- A C++17 compiler (MSVC, GCC or Clang)
- CMake 3.16+ and Git
- A GPU supporting OpenGL 4.1 with fp64

GLAD is included in the repo and GLFW is fetched automatically on the first
configure, so there is nothing to install by hand.

## Build & run

```bash
cmake -S . -B build
cmake --build build --config Release
./build/fractal_viewer.exe        # build/Release/fractal_viewer.exe with Visual Studio
```

If GLFW is already installed (e.g. via vcpkg), it is used instead of being
downloaded.

## Controls

| Input | Action |
|-------|--------|
| Left-drag | Pan |
| Mouse wheel | Zoom toward the cursor |
| `F` | Next fractal |
| `C` | Next palette |
| `B` | Toggle smoothing of the preview |
| Right-click | Julia: set `c` from the cursor |
| Arrow keys | Julia: nudge `c` (`Shift` for finer steps) |
| `+` / `-` | More / fewer iterations |
| `A` | Toggle auto-iterations |
| `R` | Reset the view |
| `Space` | Print the current view to the console |
| `Esc` | Quit |


