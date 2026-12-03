# Workbench

[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)](https://en.cppreference.com/w/cpp/20)
[![Qt Widgets](https://img.shields.io/badge/Qt-Widgets-41CD52?logo=qt&logoColor=white)](https://doc.qt.io/qt-6/qtwidgets-index.html)
[![OpenGL](https://img.shields.io/badge/OpenGL-3.3-5586A4?logo=opengl&logoColor=white)](https://www.khronos.org/opengl/)

**A native desktop tool for quick, hands-on 3D sketching.** Draw planar shapes, edit faces,
and build forms with a focused workflow:

```text
Draw → Split → Push/Pull → Assemble
```

- Line, rectangle, circle, polygon, and arc drawing with endpoint, midpoint, edge, axis, parallel,
  and perpendicular inference.
- Push/pull planar faces into connected solids or new volumes, plus move, rotate, scale, offset,
  fillet, erase, measure, and text labels.
- Face, edge, and vertex selection with a Properties panel, context menus, groups, components,
  undo/redo, X-ray, and save/load through the `.wb` format.
- Typed dimensions in `mm`, `cm`, `m`, `in`, `ft`, and fractional inches. Geometry is stored in
  metres; the default project unit is millimetres.

## Requirements

- CMake 3.21 or newer
- A C++20 compiler (GCC 10+ or Clang 12+)
- Qt 6.4 or newer with Widgets, OpenGL, and OpenGLWidgets
- GLM
- OpenGL 3.3-capable graphics at runtime; Mesa's software renderer is fine

## Install dependencies

Arch Linux:

```bash
sudo pacman -S --needed base-devel cmake ninja qt6-base glm mesa
```

Debian / Ubuntu:

```bash
sudo apt update && sudo apt install build-essential cmake ninja-build qt6-base-dev libglm-dev libgl-dev libgl1-mesa-dri libegl1-mesa-dev
```

Fedora:

```bash
sudo dnf install gcc-c++ cmake ninja-build qt6-qtbase-devel glm-devel mesa-libGL-devel mesa-dri-drivers
```

## Build and run

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/workbench
```

## Test

```bash
ctest --test-dir build --output-on-failure
```

The render smoke test needs an offscreen OpenGL context; Mesa's llvmpipe is enough, and
`LIBGL_ALWAYS_SOFTWARE=1` helps on machines without a GPU. On a machine with no display Qt's
offscreen plugin still opens an X connection for that context, so run the suite under a virtual X
server: `xvfb-run -a ctest --test-dir build --output-on-failure`.

## Documentation

- [User Guide](docs/USER_GUIDE.md)
- [Project Guide](docs/PROJECT_GUIDE.md)
- [Project Status](docs/STATUS.md)
- [Windows port](docs/WINDOWS.md)

## License

MIT — see [LICENSE](LICENSE).
