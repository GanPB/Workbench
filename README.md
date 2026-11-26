# Workbench

Workbench is a native desktop 3D sketching tool for making planar, polyhedral models. Its core
workflow is:

```text
draw → split faces → push/pull → assemble
```

It is built with Qt Widgets and OpenGL, with a UI-free geometry kernel and an inference system
designed for precise millimetre-scale work. Geometry is stored in metres internally; the default
project unit for input and readouts is millimetres.

## Features

- Draw lines, rectangles, circles, and polygons with endpoint, midpoint, edge, axis, parallel,
  perpendicular, and guide inference.
- Select faces, edges, and vertices, inspect their dimensions in the Properties panel, and use
  right-click context actions for common edits.
- Push/pull planar faces into connected solids or new volumes, including push/pull-to-here.
- Move, rotate, scale, offset, erase, measure, and place screen-facing text labels.
- Groups, undo/redo, x-ray display, perspective and parallel projection, cursor-anchored zoom,
  and save/load through Workbench's `.wb` format.
- Millimetre-aware typed dimensions with support for explicit units such as `mm`, `cm`, `m`,
  `in`, `ft`, and fractional inch notation.

## Build and run

Requirements:

- CMake 3.21 or newer
- A C++20 compiler (GCC 10+ or Clang 12+)
- Qt 6.4 or newer with Widgets, OpenGL, and OpenGLWidgets
- GLM
- OpenGL 3.3-capable graphics support at runtime; Mesa's software renderer is fine
- Ninja is recommended, but any CMake-supported generator works

Install the dependencies with your distribution's package manager:

```bash
# Arch Linux
sudo pacman -S --needed base-devel cmake ninja qt6-base glm mesa

# Debian / Ubuntu
sudo apt update
sudo apt install build-essential cmake ninja-build qt6-base-dev libglm-dev \
    libgl-dev libgl1-mesa-dri libegl1-mesa-dev

# Fedora
sudo dnf install gcc-c++ cmake ninja-build qt6-qtbase-devel glm-devel \
    mesa-libGL-devel mesa-dri-drivers
```

Configure, build, and launch from the repository root:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/workbench
```

The application needs a display server and an OpenGL 3.3-capable context.

## Tests

Run the headless checks from the build directory:

```bash
cd build
ctest --output-on-failure
```

The suite covers camera mathematics, the geometry kernel, tools and inference, document IO, unit
formatting, and an offscreen render smoke test. The render check needs a working offscreen OpenGL
context; Mesa's llvmpipe is sufficient and `LIBGL_ALWAYS_SOFTWARE=1` helps on machines without a
GPU. On systems where Qt's offscreen platform cannot create a GL context, that check reports an
environment failure while the non-GL checks remain runnable.

## Documentation

- [User Guide](docs/USER_GUIDE.md) — navigation, tools, selection, inference, units, and current
  limitations.
- [Project Guide](docs/PROJECT_GUIDE.md) — architecture, scope, and design decisions.
- [Project Status](docs/STATUS.md) — the current implementation handoff for contributors and
  future sessions.

## Architecture

The repository is split into four cooperating layers:

```text
ui → render → model/tools → kernel
```

The kernel and model remain independent of Qt and OpenGL so geometry and interaction logic can be
tested without a window. The renderer consumes model data, while the UI owns the viewport and
connects user input to the shared inference and tool paths.

Workbench is an evolving project. It deliberately focuses on the SketchUp-like draw, infer,
extrude, and assemble workflow rather than parametric CAD, materials, plugins, or compatibility
with other 3D file formats.
