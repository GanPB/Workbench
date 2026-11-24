# Workbench — Status

Living handoff file. **Update this at the end of every work session.**

Last updated: 2026-11-24 (session 3: kernel and solid rendering)
Current milestone: **M1 (Shell) — complete**, **M2 (Kernel v1) — core done**
Next milestone: **M3 (Draw)**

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

## Session 3 — essentials pass, then M2

### Essentials added before moving on

- **Compiler warnings enabled** (`-Wall -Wextra -Wpedantic -Wshadow`, `/W4` on MSVC) for every
target via a `workbench_warnings()` helper. The tree builds warning-free.
- **`tests/camera_test.cpp`** — the camera maths was completely untested and is the most intricate
  code in the project. No Qt, no GL, no window. Covers: eye at exactly the orbit distance, centre
  ray aimed at the target, orbit preserving target/distance and clamping at the pole, **pan moving
  the view by exactly the drag distance in pixels**, **zoom-to-cursor anchoring in both projections
  including 40 consecutive wheel steps**, zoom clamps staying finite, projection switch keeping the
  centre, and `frame()` fitting the bounding sphere.
- **GL failure is now visible.** `Viewport` emits `initializationFailed()` and `MainWindow` shows a
  message box (deferred out of `initializeGL`), instead of the app silently showing an empty window.

### M2 — geometry kernel (`src/kernel/`, no Qt, no GL)

| File | Contents |
|---|---|
| `types.h` | `Vec3` (double), `kGeometryEpsilon`, `kWeldTolerance` (1e-6) |
| `mesh.h/.cpp` | Half-edge mesh: vertices, half-edges with mutual twins, faces, edge slots, spatial-hash vertex welding, `mergeCoplanarFaces()` |
| `triangulate.h/.cpp` | Per-face planar ear clipping into flat `f32` buffers + unique edge line pairs |
| `shapes.h/.cpp` | `makeBox(min, max)` with outward CCW winding |

Key behaviours:

- **Sticky geometry** works at face-creation time: `addVertexWelded()` snaps corners to existing
  vertices within 1 µm, and `addFace()` stitches twins when a neighbour already owns the opposite
  direction of an edge. Drawing against existing geometry therefore merges automatically.
- **Non-manifold input is refused**, not silently corrupted: a third face on an edge, a repeated
  directed edge, or a degenerate loop returns -1 with no state change (validated before mutation).
- **`mergeCoplanarFaces()`** is the heal step: union-find over adjacent faces with matching normals,
  boundary-loop extraction for the merged region, then a rebuild **into a scratch mesh** so a
  failure cannot leave the real mesh corrupt. Groups with holes are refused for now.
- **`validate()`** checks twin symmetry, next/prev agreement, per-face loop closure and foreign
  half-edges. Every test calls it after every mutation.

Deliberately deferred: **mesh-wide `weld()`** and **`splitFaceByLine()`**. Both are only needed once
editing introduces near-coincident vertices and drawn lines that cross existing faces, i.e. in M3.
Creation-time welding is what M2 actually needs.

### M2 — solid rendering (`src/render/MeshRenderer`)

- Flat-shaded solid pass with two-sided lighting (`gl_FrontFacing` flips the normal), so an open
  face still looks solid from behind, as SketchUp behaves.
- **Faces are drawn with `glPolygonOffset(1, 1)`** so the edge pass wins the depth test cleanly at
  any zoom level. This is the trick that makes it read as a model instead of a blob.
- `Viewport` now builds a temporary 1 m cube on the ground, frames the camera on it at startup, and
  `View → Zoom Extents` frames real scene bounds (`Viewport::zoomExtents()`), so that placeholder is
  gone.

### Verification

```
cd build && ctest --output-on-failure
1/3 render_smoke  Passed
2/3 camera_test   Passed
3/3 kernel_test   Passed
```

`kernel_test` asserts: box is 8 vertices / 12 edges / 6 faces / 24 half-edges with Euler = 2;
every half-edge is twinned; all normals point outward; 12 triangles; surface area and signed volume
match analytically; two welded quads give 6 vertices / 7 edges / 2 faces with a mutual twin on each
side of the shared edge; coplanar merge reduces two quads to one 6-gon with the interior edge gone
and the area preserved; merging a box is a no-op; degenerate and duplicate faces are rejected
without corrupting state.

`render_smoke` renders the box (`build/render_box.png`) and asserts the top face is shaded
(luminance 200 vs background 239) and that edges are darker than faces (45 vs 200) at their
projected pixels. Frame inspected: correct occlusion, clean 1px edges, grid and axes behind.

### Not verified

- The app window with the box has still not been seen (no display server). `timeout 3 ./workbench`
  under the offscreen platform runs without crashing.
- Face picking, selection, and any tool interaction do not exist yet.
- Triangles are unindexed (3 vertices each) — fine at this scale, revisit for large models.
- `kWeldTolerance` is a fixed 1 µm; for very large or very small models it should become relative.

## File map

| Path | Role |
|---|---|
| `CMakeLists.txt` | Two targets: `workbench` (app) and `render_smoke` (headless GL check) |
| `src/main.cpp` | Entry point. Sets `QSurfaceFormat` **before** `QApplication` |
| `src/ui/MainWindow.{h,cpp}` | Menus, tool bar (planned tools, disabled), measurements box, status bar |
| `src/render/Viewport.{h,cpp}` | `QOpenGLWidget`: GL init, draw, orbit/pan/zoom input |
| `src/render/Camera.{h,cpp}` | Turntable camera, `f64`, perspective/ortho, `rayThrough()` for future picking |
| `src/render/Grid.{h,cpp}` | Procedural antialiased ground grid + axis lines |
| `src/render/MeshRenderer.{h,cpp}` | Flat-shaded solid pass + depth-biased edge pass |
| `src/kernel/types.h` | `Vec3`, tolerances |
| `src/kernel/mesh.{h,cpp}` | Half-edge mesh, welding, face stitching, coplanar merge, validation |
| `src/kernel/triangulate.{h,cpp}` | Planar ear clipping → flat render buffers |
| `src/kernel/shapes.{h,cpp}` | `makeBox()` |
| `tests/render_smoke.cpp` | Offscreen FBO render + pixel assertions |
| `tests/camera_test.cpp` | Camera maths invariants, no GL needed |
| `tests/kernel_test.cpp` | Topology, orientation, volume, stitching, merge |
| `AGENTS.md` | Entry point for AI sessions; rules |
| `docs/PROJECT_GUIDE.md` | Vision, stack, architecture, decisions |

Not yet present (by design): `src/model/`, `src/infer/`, `src/tools/`, `src/io/`.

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
- Zoom behaviour at the *floor* (0.01) and the *ceiling* has only been checked by rendering stills,
  not by hand while orbiting. (Superseded for the maths by `camera_test`, added in session 3; the
  feel still needs a display.)
- The measurements box accepts text and only prints a status hint; it is wired to the tool system
  in M3.
- Tool bar entries are present but disabled (they document the scope).
- `File ▸ New/Open/Save` are present but disabled until M6.

## Next up — M3 (Draw)

In order:

1. `src/model/`: a `Document` owning entities with **stable ids** (never reused) plus dirty
   tracking, so the renderer rebuilds only what changed. `Viewport` stops creating the cube itself.
2. `src/infer/`: candidate generation and ranking — endpoint, midpoint, on-edge, on-face, axis
   projection, parallel/perpendicular to the previous edge — with a **pixel-space** snap tolerance.
   Pure functions, unit-testable without a window.
3. `src/tools/`: `PointTool` state machine (idle → collecting → preview → commit → chain) plus the
   shared Measurements-box input path.
4. Line tool, then Rectangle (four corners via inference), then click and box selection with an
   overlay pass for previews and highlighting.
5. `Mesh::splitFaceByLine()` and `splitEdge()`, plus the T-junction handling they need: the line
   tool is the first thing that writes into existing geometry.
6. Extend `kernel_test` with split/heal identity cases, and `render_smoke` with an inference
   overlay frame.

Acceptance for M3: draw a rectangle on the ground, draw a line across it, see it split into two
faces — snapping to existing endpoints and midpoints, with typed dimensions respected.

## Open questions

- Unit formatting in the measurements box: plain numbers, or `m`/`cm` suffixes parsed as SketchUp
  does?
- Should the grid be toggleable (SketchUp shows no grid by default)?
- Selection palette and hover highlight color.
- Default new-document camera framing once the first tool exists.
