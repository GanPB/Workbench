# Workbench — Status

Living handoff file. **Update this at the end of every work session.**

Last updated: 2026-11-24 (session 2: zoom fixes)
Current milestone: **M1 (Shell) — complete**
Next milestone: **M2 (Kernel v1)**

---

## Environment

| | |
|---|---|
| OS | Arch Linux, no X server / no Xvfb |
| Compiler | GCC 16.2.1, Clang 22 available |
| Qt | 6.11.2 (Widgets, OpenGL, OpenGLWidgets); plugins at `/usr/lib/qt6/plugins` |
| GL | Mesa 26.2.2 → reports **4.6 Compatibility** on AMD Radeon (radeonsi) |
| Build | CMake 4.4.3, Ninja 1.13.2 |
| glm | Installed with CMake config (`glm::glm`) |

`QOpenGLWidget` **cannot** create a context under `QT_QPA_PLATFORM=offscreen` on this machine: the
platform plugin has no GL integration, so `paintGL` used to run with null 3.3-core function
pointers and segfaulted. `QOpenGLContext` + `QOffscreenSurface` **do** work. That is why
verification goes through `tests/render_smoke.cpp` rather than running the app.

## How to build and verify

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
(cd build && ctest --output-on-failure)
```

## File map

| Path | Role |
|---|---|
| `CMakeLists.txt` | Two targets: `workbench` (app) and `render_smoke` (headless GL check) |
| `src/main.cpp` | Entry point. Sets `QSurfaceFormat` **before** `QApplication` |
| `src/ui/MainWindow.{h,cpp}` | Menus, tool bar (planned tools, disabled), measurements box, status bar |
| `src/render/Viewport.{h,cpp}` | `QOpenGLWidget`: GL init, draw, orbit/pan/zoom input |
| `src/render/Camera.{h,cpp}` | Turntable camera, `f64`, perspective/ortho, `rayThrough()` for future picking |
| `src/render/Grid.{h,cpp}` | Procedural antialiased ground grid + axis lines |
| `tests/render_smoke.cpp` | Offscreen FBO render + pixel assertions |
| `AGENTS.md` | Entry point for AI sessions; rules |
| `docs/PROJECT_GUIDE.md` | Vision, stack, architecture, decisions |

Not yet present (by design): `src/kernel/`, `src/model/`, `src/infer/`, `src/tools/`, `src/io/`.

## What was done — session 2026-11-24

Started from an empty repo and completed M1.

### Decisions made this session

1. **Qt 6 Widgets + `QOpenGLWidget`, OpenGL 3.3 core via `QOpenGLFunctions_3_3_Core`.** No
   GLEW/glad dependency; 3.3 core is the portable floor.
2. **Z-up world, 1 unit = 1 m, `+X` red / `+Y` green / `+Z` blue.**
3. **Camera is double precision**, turntable about a pivot, with cursor-anchored zoom that works
   identically for perspective and parallel projection (measure world point under cursor → change
   zoom → translate target by the difference).
4. **Default view**: yaw −45°, pitch +30°, distance 110, ortho height 70.
5. **The grid is procedural, not line geometry.** Per-fragment `fwidth` antialiasing with spacing
   snapped to a 1-2-5 ladder from camera distance. Fixed 1-unit lines produced severe moire at
   this zoom. `Grid::spacingFor()` is exposed and testable.
6. **The viewport fails safe**: `initializeGL` checks `initializeOpenGLFunctions()`; `paintGL`
   returns immediately when not ready, so a platform without GL cannot crash the app.
7. **Verification lives in a headless harness**, not in the app. A `--smoke` flag in `main.cpp`
   was written and then removed: `QWidget::grab()` cannot capture `QOpenGLWidget` content (it
   produced a false pass), and `grabFramebuffer()` crashed without a widget context.

### Verification actually run

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug   → ok
cmake --build build                                     → clean, no warnings
cd build && ctest --output-on-failure                   → 1/1 passed
```

`render_smoke` output:

```
GL 4.6 (Compatibility Profile) Mesa 26.2.2 | AMD Radeon Graphics (radeonsi, renoir, ACO, DRM 3.64)
X axis at (30,0,0) -> pixel (933,546): ok
Y axis at (0,45,0) -> pixel (933,253): ok
Z axis at (0,0,8)  -> pixel (640,317): ok
390554 non-background pixels
PASS
```

`QT_QPA_PLATFORM=offscreen timeout 3 ./workbench` → exit 124 (still running when killed, i.e. no
crash). The rendered frame was also inspected visually (`build/render_smoke.png`): clean
antialiased grid, three axes crossing at the origin, correct colors.

## Session 2 — zoom fixes (from user testing)

**Reported:** on a real desktop the window opens, the viewport and camera work, but zooming in
far makes the view "blurry/buggy" and the zoom range feels limited.

**Diagnosis — two real defects in the M1 renderer:**

1. **The grid was anchored to the world origin.** Its patch size and fade radius were derived from
   `spacing ≃ 0.0315 × distance`, so the radius was only ~1.1–4.2 × distance around **(0,0)**.
   Zoom in near the origin and the grid shrank to a small disc; pan away from the origin and it
   vanished completely, leaving bare background while the axis lines kept crossing the screen.
   That is almost certainly the "buggy" part.
2. **Near/far planes were badly scaled.** `near = max(0.02, 0.002 × distance)` while
   `far = 200 × distance + 1000`. As the view closed in, the near plane stopped shrinking but the
   far plane stayed ~1000 units away, so the depth ratio grew without bound and precision
   collapsed — the usual cause of shimmer and z-fighting in a close-up view. That is the likely
   "blurry" part.

**Fixes:**

- The ground patch is now a unit quad expanded in the vertex shader to `±8 × distance` and centred
  on `uFocus` (the camera target projected to z = 0), with the fade measured from the focus. The
  pattern still uses absolute world coordinates, so lines never slide while panning. This also
  keeps fragment coordinates small, which removes a latent f32 precision problem at deep zoom.
- `near = max(5e-4, 1e-3 × distance)`, `far = 4 × 10^4 × near` — a ratio of 40 000 at *every* zoom
  level instead of a ratio that explodes as you close in.
- Zoom floor lowered from 0.05 to 0.01 world units (1 cm), so zooming no longer feels like it hits
  a wall.
- `Camera` gained `setTarget()` / `setDistance()` (used by the tests, and needed by Zoom Extents).

**Verification:** `ctest` passes. `render_smoke` now renders five cases and asserts each has grid
coverage: default view, distances 10 / 1 / 0.1 / 0.01, and a view panned to (500, 500). It also
checks that the axis colours land on their projected pixels, and that `Grid::spacingFor()` keeps
the visible cell count between 15 and 60 across distances from 0.05 to 20 000. Generated frames
(`build/render_zoom_*.png`, `build/render_panned.png`) were inspected: the grid stays crisp and
constant-width at every zoom level, and is present when panned off the origin.

**Still open:** the "blurry" complaint was diagnosed by reading the code, not reproduced, because
this machine has no display server. If close-up views still look soft after this change, the next
suspects are HiDPI scaling (view would be rendered at logical rather than device resolution) and
MSAA interaction with 1px lines — both need a machine with a display to confirm.

### Not verified / known gaps

- **The application window has never been seen.** Rosetta: no display server here. The Qt widget
  wiring, menus, tool bar and measurements box are compiled and constructed but not visually
  confirmed. First thing to do on a machine with a display: `./build/workbench` and check that the
  grid, axes and camera feel right.
- **Camera input (orbit/pan/zoom) is untested.** Implemented but neither unit-tested nor
  hand-tested. `render_smoke` only exercises `viewProjection()` at the default pose.
- `View ▸ Zoom Extents` currently just resets the view — there is no model to frame yet
  (`Camera::frame(center, radius)` already exists for when there is).
- Zoom behaviour at the *floor* (0.01) and the *ceiling* has only been checked by rendering stills,
  not by hand while orbiting.
- Uncommitted as of this session: the zoom fixes are in the working tree, not in a commit.
- The measurements box accepts text and only prints a status hint; it is wired to the tool system
  in M3.
- Tool bar entries are present but disabled (they document the scope).
- `File ▸ New/Open/Save` are present but disabled until M6.

## Next up — M2 (Kernel v1)

In order:

1. Create `src/kernel/` with **no Qt and no GL includes**: `types.h` (`Vec3`/`dvec3` aliases,
   epsilon, weld tolerance), and half-edge structures (vertex → outgoing half-edge, half-edge →
   twin/next/face, face → half-edge).
2. `Mesh`: `addFaceBoundary(points)` (planar polygon, CCW), fan/ear-clipping triangulation with
   holes, `weld(tolerance)` via spatial hash, `boundaryLoops(face)`.
3. `heal()`: split edges at T-junctions, merge coplanar adjacent faces, drop orphan edges. Keep it
   a single entry point every mutation calls.
4. `Triangulator`: mesh → flat `f32` position/normal buffers + edge line buffer, in the structure-
   of-arrays layout the renderer wants.
5. `src/render/MeshRenderer`: solid pass with per-face normals and a **depth-biased edge pass**.
6. Prove it: hardcode a 1×1×1 box at the origin, render it in `render_smoke`, assert the top face
   color appears at the projected center-top and that edge pixels are darker than face pixels.
7. Wire `Zoom Extents` to real model bounds once a mesh exists.

Acceptance for M2: a box renders with crisp edges and no z-fighting; `split` + `heal` is an
identity on that box (unit test); `render_smoke` extended with the box assertions.

## Open questions

- Unit formatting in the measurements box: plain numbers, or `m`/`cm` suffixes parsed as SketchUp
  does?
- Should the grid be toggleable (SketchUp shows no grid by default)?
- Selection palette and hover highlight color.
- Default new-document camera framing once the first tool exists.
