# Windows

Handoff for the Windows port. **Nothing here has been compiled or run on Windows.** Everything below
was read from the code on this Linux machine (GCC 16.2.1, CMake 4.5.1, Qt 6.12.1) and is a
prediction with a reason, not a result. The first Windows build will confirm or refute it; write down
what it says.

State: not started. No Windows build, no Windows CI job, no packaging. `main` runs on Linux; the
program has never been built anywhere else.

## Why it is close

- 31k lines in `src/` and `tests/` with **no platform `#ifdef` at all** — no `_WIN32`, no
  `Q_OS_*`. There is no per-platform code to port.
- No POSIX: no `unistd.h`, no `sys/`, no `fork`/`popen`/`chmod`, no `getenv`.
- No GNU extensions: `-Wall -Wextra -Wpedantic -Wshadow` is clean, which rules out statement
  expressions, `typeof`, variable-length arrays and zero-length arrays.
- No `.qrc` and no resource files, so nothing to port for icons or strings.
- Every path, dialog, folder and setting goes through Qt: `QDir::homePath` (`StartWindow.cpp:204`),
  `QStandardPaths` (`StartWindow.cpp:454`, `ProjectLibrary.cpp:43`), `QFileDialog`
  (`MainWindow.cpp:1215`, `:1244`, `StartWindow.cpp:279`, `:568`), `QSettings`.
- `CMakeLists.txt` already has the MSVC branch of `workbench_warnings` (`/W4 /permissive-`, line 16),
  and nothing is built with `-Werror`, so warnings cannot fail the build.
- `PROJECT_GUIDE.md` §4 already calls CMake + Ninja "standard, works on all three platforms"; this
  document is that claim put to the test.

## Blockers, in the order they will be hit

### 1. `M_PI` does not compile on MSVC (certain)

`src/kernel/mesh.cpp:2294` and `src/tools/tools.cpp:2836`, both:

```cpp
const double alpha = M_PI - phi;
```

MSVC leaves `M_PI` undefined unless `_USE_MATH_DEFINES` is defined before `<cmath>`, and nothing in
the tree defines it (grep `_USE_MATH_DEFINES`: no matches). Expected error:

```text
error C2065: 'M_PI': undeclared identifier
```

Fix: `std::numbers::pi`, the way `src/render/Camera.cpp:11` already does it, and `#include <numbers>`
in both files. These two sites are the only uses of `M_PI` in the tree; everything else already goes
through `std::numbers`. The kernel stays Qt-free and GPU-free, so this is a legal change there.

Why it went unnoticed: glibc defines `M_PI` from `<cmath>` under its default feature macros, so GCC
and Clang build it happily. It is not standard C++ in any mode.

### 2. A document under a non-ASCII path fails to open (certain at the CRT level)

`src/io/document_io.cpp:378` and `:388` open the file through the narrow `std::string` they are
handed:

```cpp
std::ofstream out(path, std::ios::binary | std::ios::trunc);
std::ifstream in(path, std::ios::binary);
```

Every caller passes `QString::toStdString()`, which is UTF-8: `MainWindow.cpp:1169`, `:1195`, `:1228`,
`:1253` and `ProjectLibrary.cpp:80`. Linux and macOS read narrow paths as UTF-8, so it works there.
The Windows CRT reads a narrow path in the ANSI code page, so `C:\Users\José\Documents\box.wb` cannot
be opened, while the file dialog and the rest of the program handle it fine.

Symptom: the dialog accepts the path, then the wrapper's own message appears — `Could not open
<path> for writing.` (`document_io.cpp:381`) — and nothing is saved. Loading fails the same way.

Fix, inside the io layer only so the kernel and the model keep their no-Qt rule: take
`std::filesystem::path` in the two file wrappers (building it from the UTF-8 `std::string` with
`std::filesystem::u8path`, or taking `std::u8string`), and leave `saveDocument`/`loadDocument` on
`std::ostream`/`std::istream` untouched. Callers can then pass `path.toStdU8String()`. A test that
saves and loads a file whose name has an accent in the current directory would pin it on every
platform — `tests/io_test.cpp` uses `std::stringstream` throughout, so it covers the text format but
not the file paths.

### 3. OpenGL 3.3 needs a real driver, and 4x MSAA is only a request

`src/main.cpp:17-32` asks for OpenGL 3.3 core, a 24-bit depth buffer, an 8-bit stencil and
`setSamples(4)`. On a machine with a vendor driver this is ordinary. In a VM or an RDP session,
Windows falls back to GDI's OpenGL 1.1, so `QOpenGLWidget` never gets a context and the canvas stays
blank (the rest of the window still works). `setSamples(4)` is a request: a driver that refuses a
multisampled core context fails the creation outright rather than returning a single-sampled one. A
retry without samples when the first creation fails would be the fallback; it does not exist yet.

`render_smoke` prints the context it actually got (`render_smoke: GL <version> | <renderer>`); the
app prints nothing, so on a suspect machine the check is whether the grid and axes appear at all.

### 4. The render check cannot run on Windows as written

`tests/render_smoke.cpp` creates a `QOffscreenSurface` and a `QOpenGLContext` under
`QT_QPA_PLATFORM=offscreen` (the ctest `ENVIRONMENT` property, `CMakeLists.txt:129`). Qt's offscreen
plugin only has a GL context factory on its X11 build — this is the same fact that made the Linux CI
need `xvfb-run` (session 126). On Windows that plugin is raster-only, so context creation fails and
the test stops at `render_smoke: FAIL - could not create a GL context`.

A hidden `QWindow` under the normal `windows` platform would give it a context, but a
`windows-latest` runner has GDI's OpenGL 1.1, so a real 3.3 context still would not exist there. The
usual workaround is dropping Mesa's `opengl32.dll` (mesa-dist-win) beside the binary — workable but
fragile, and a build artefact that must be fetched.

Recommendation: the Windows CI job builds and runs the six headless tests, and leaves `render_smoke`
to Linux. That still verifies the kernel, tools, inference, units, the language table, the camera maths
and the file format on Windows. Add the hidden-window path only if a render check on Windows is
wanted for its own sake.

### 5. Dependencies and packaging

- Qt 6.4 or newer, MSVC 2022 (desktop C++ workload), CMake 3.21 or newer, Ninja, GLM.
  `CMakeLists.txt:11` refuses older Qt at configure time.
- GLM: `find_package(glm QUIET)` (`CMakeLists.txt:13`) with a `find_path(GLM_INCLUDE_DIR
  glm/glm.hpp REQUIRED)` fallback. If GLM is only headers in a folder, pass
  `-DGLM_INCLUDE_DIR=<dir>`; vcpkg or the official Qt installer do not bring it.
- No `install()`/CPack target exists, so an executable that runs on another machine needs
  `windeployqt --release build\workbench.exe`. That target is on the "Release surface" list in
  `docs/STATUS.md`; it is packaging, not porting.

## Building it on Windows

In an "x64 Native Tools Command Prompt for VS 2022", so Ninja finds `cl`:

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_PREFIX_PATH=C:\Qt\6.8.0\msvc2022_64
cmake --build build
build\workbench.exe
```

Without that prompt, `-G "Visual Studio 17 2022" -A x64` also works and does not need Ninja.

Expect the first build to stop on item 1, twice: in `mesh.cpp` and in `tools.cpp`. Fix those two lines
first; they are the only certain compile errors.

Tests, with the render check left out:

```bat
cd build
ctest --output-on-failure -E render_smoke
```

The six that remain — `camera_test`, `kernel_test`, `tools_test`, `io_test`, `language_test`,
`units_test` — need no window and no GL context, so they should run on a plain runner.

## What to report back

So the next session works from facts, not a guess:

- the first error the build stops on, if it is not `M_PI`;
- which of the seven tests ran, and their output;
- from a real GPU machine, the `render_smoke: GL … | …` line, or that it fails with `could not
  create a GL context`;
- whether saving and loading a document whose path has an accent fails (expected to, until item 2 is
  fixed) and what the message says;
- whether the window draws the grid and axes, and whether the 4x MSAA request was granted;
- anything the window shows that the Linux build does not: menu metrics, fonts, the tool palette
  width, the status bar.

## Order to work in

1. `M_PI` -> the build goes through.
2. `document_io` on UTF-8 paths -> saving and loading work under any user name.
3. Optional: a `windows-latest` CI job that configures, builds and runs `ctest -E render_smoke`.
4. Optional: a hidden-window render check, with Mesa's `opengl32.dll` on the runner.
5. Optional: `install()`/CPack and `windeployqt`.
6. Cosmetic: native style, fonts and metrics on a real machine — `AppStyle` applies a stylesheet on
   top of the platform's own style, so nothing should look foreign, but that has not been seen.

## Limits of this document

- No Windows toolchain or machine was available, so none of this was compiled; the `M_PI` error and
  the `document_io` path are read off the code and the CRT's documented behaviour.
- The GL 1.1 on a runner/VM is Microsoft's documented fallback, not something tested here.
- `qt_add_executable` is expected to produce a GUI-subsystem executable on Windows and to supply the
  `WinMain` entry point; whether a console window appears by default should be checked on the first
  run rather than assumed.
