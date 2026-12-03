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
- A command bar under the menu bar for save, save as, undo, redo and zoom extents, and a refused
  action that says why in red in the status bar instead of the usual grey.
- Typed dimensions in `mm`, `cm`, `m`, `in`, `ft`, and fractional inches. Geometry is stored in
  metres; the default project unit is millimetres.

## Download for Windows

For Windows 10 or 11 (64-bit), get the [latest Workbench release](https://github.com/GanPB/Workbench/releases/latest).
Each release includes a recommended installer (`.exe`) and a portable `.zip`. The downloads are
unsigned, so Windows SmartScreen may show a warning the first time you run the installer.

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

## Windows

Workbench also builds on Windows with MSVC. Requirements:

- Windows 10 or 11, 64-bit
- Visual Studio 2022 with the Desktop C++ workload
- CMake 3.21 or newer
- Qt 6.4 or newer for MSVC 2022 (`win64_msvc2022_64`)
- GLM headers
- A GPU driver with OpenGL 3.3 (a VM or RDP session may fall back to GDI's OpenGL 1.1)

From a normal command prompt, the Visual Studio generator asks Windows where Visual Studio is and
builds with it:

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 ^
  -DCMAKE_PREFIX_PATH=C:\Qt\6.8.0\msvc2022_64 -DGLM_INCLUDE_DIR=C:\path\to\glm
cmake --build build --config Release
build\Release\workbench.exe
```

If CMake cannot find Visual Studio — the search is its own, and a hosted CI image has already
refused it — use Ninja from an **x64 Native Tools Command Prompt for VS 2022**, which is what the CI
job does:

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug ^
  -DCMAKE_PREFIX_PATH=C:\Qt\6.8.0\msvc2022_64 -DGLM_INCLUDE_DIR=C:\path\to\glm
cmake --build build
build\workbench.exe
```

The headless tests run on Windows too; `render_smoke` is the one check that stays on Linux, because
it needs an OpenGL 3.3 context Qt's offscreen plugin cannot create there:

```bat
ctest --test-dir build -C Release --output-on-failure -E render_smoke
```

With Ninja there is one configuration, so drop `-C Release` and add `-DCMAKE_BUILD_TYPE=` to the
configure if you want another one.

To build the installer yourself, install [NSIS](https://nsis.sourceforge.io) (`choco install nsis`)
and run `cpack` in the build directory: it produces `Workbench-1.0.1-win64.exe` and a `.zip`, with
Qt's DLLs and platform plugin staged beside the program. Or download the one CI builds: the
`installer` job uploads the pair as the `workbench-windows` artifact on every push to `main`, and
pushing a `v*` tag publishes both files on the [Releases](../../releases) page. The Windows CI job on GitHub Actions builds
and tests every push. Details, known limits and what a first run should report are in
[docs/WINDOWS.md](docs/WINDOWS.md).

## Install and package

```bash
cmake --install build                      # to /usr/local (set CMAKE_INSTALL_PREFIX to change)
cpack --config build/CPackConfig.cmake     # Workbench-1.0.1-Linux.tar.gz in build/
```

The program needs no data files beside it: the install puts the binary in `bin/` and the licence,
readme and docs in `share/doc/Workbench/`. The default package is a relocatable tarball; ask
`cpack -G DEB` for a Debian package where `dpkg` is available.

On Windows the same `install()` runs Qt's deployment step, so Qt's DLLs and the platform plugin are
staged beside the program. `cpack` then builds an NSIS installer and a ZIP
(`Workbench-1.0.1-win64.exe` / `.zip`); NSIS must be installed (`choco install nsis`). See
[docs/WINDOWS.md](docs/WINDOWS.md#building-the-installer).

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
