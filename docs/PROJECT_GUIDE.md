# Workbench — Project Guide

Everything decided about this project, why it was decided, and what it implies. Read this before
making structural changes. If you are about to reverse one of the decisions in **§7**, know what
it costs first.

---

## 1. What Workbench is

A native desktop 3D sketching tool. You draw flat shapes on the ground or on existing faces,
push/pull faces into solids, measure, and move things. The bar is SketchUp's *core loop*:
draw → extrude → assemble, with enough inference assistance that a beginner can make a box
without knowing any coordinates.

**The target feeling:** geometry behaves like clay. Draw a line across a face and the face splits;
push a face and the side walls follow; erase an edge and two coplanar faces heal into one.

## 2. Scope

### In scope (v1)

| Group | Tools |
|---|---|
| Navigation | orbit, pan, zoom-to-cursor, perspective ⇄ parallel |
| Draw | Line, Rectangle, Circle, Polygon |
| Modify | Push/Pull (extrude a planar face), Erase, Move/Copy |
| Annotate | Tape Measure (distance + guide line), Text (screen-facing leader) |
| Core | Inference/snapping, numeric entry (VCB), selection, undo/redo |
| Document | Groups, save/load own format, flat colors |

### Deliberately out of scope for now

Styles (sketchy edges), scenes, section planes, sun/shadows, materials/textures, components and
instancing, follow-me, offset, arrays, plugins, `.skp` import, 3D extruded text, web/cloud,
collaboration.

Most of these are not hard to *add* later if the architecture is right; the point is not to pay
for them now.

### Explicitly not a goal

- **Not** a SketchUp clone. No Ruby extension API, no 3D Warehouse, no "SketchUp compatibility".
- **Not** a parametric CAD system. No feature history, no NURBS, no constraints, no assemblies.
- **Not** an organic modeler. Faces are planar; that is a feature, not a limitation.

## 3. Why this is harder than it looks

The renderer is the easy part; a naive one works in a weekend. The project's difficulty is in
three systems:

1. **The topology kernel.** Sticky geometry (auto-split, auto-merge, healing) is what people
   recognize as "feeling like SketchUp" and it is the majority of the engineering.
2. **The inference engine.** Snapping that always does what the user meant, at every zoom level.
3. **The interaction state machine.** ~15 tools that must all behave identically with respect to
   point acquisition, previews, numeric entry, escape, and undo.

Everything else is decoration.

## 4. Stack

| Layer | Choice | Why |
|---|---|---|
| Language | C++20 | Chosen by the user. Good fit: kernel performance, mature tooling |
| UI toolkit | Qt 6 Widgets | Native menus, dock panels, dialogs, `QLineEdit` for numeric entry. Matches the desktop feel SketchUp has |
| Windowing | `QOpenGLWidget` | Zero extra dependencies; integrated with Qt's widget layout |
| Graphics | OpenGL 3.3 core via `QOpenGLFunctions_3_3_Core` | No GLEW/glad needed; 3.3 core is the portable floor (macOS caps at 4.1 core) |
| Math | `glm` | Header-only, has `dvec3`/`dmat4` for kernel-grade precision |
| Build | CMake ≥ 3.21 + Ninja | Standard, works on all three platforms |
| Kernel 2D booleans (later) | `i_overlay` (or `geo`) | Coplanar face splits are 2D problems |
| Triangulation (later) | `earcutr` or `mapbox/earcut.hpp` | Planar polygons with holes → GPU triangles |
| Robust predicates (later) | Shewchuk orient2d/orient3d | Stops hairline cracks from floating point |
| Tests | CTest + a headless GL harness; `Catch2`/`doctest` when unit tests land | |

### Rejected alternatives

- **QML/Qt Quick** — a second language and a different mental model for toolbars and panels, for
  no benefit. Widgets give native menus and dock widgets out of the box.
- **Electron / Tauri / anything web** — the user wants a real program.
- **Bevy / Godot / a game engine** — brings an ECS, an asset pipeline, and its own UI; you spend
  your time fighting the engine instead of modeling geometry.
- **OpenCascade / any B-rep kernel** — true CAD kernels fight the sticky-geometry behavior that
  defines this product. SketchUp is a polyhedral surface modeler; so is Workbench.
- **Vulkan directly** — no benefit at this scale, much more code.
- **ImGui** — fine for debug overlays, poor for a native document app's panels and menus.

## 5. Conventions

### World and units

- **Right-handed, Z-up.** Ground plane is `XY`, "up" is `+Z`. This matches SketchUp and lets
  people think in plan/floor terms.
- **Axes:** `+X` red, `+Y` green, `+Z` blue. Negative halves are drawn dimmer (later).
- **1 unit = 1 meter** in the interface. Internally units are dimensionless; formatting happens at
  the UI edge.
- Angles in radians inside the code, degrees only in the UI.

### Code layout

```
src/
  main.cpp              entry point; GL surface format must be set before QApplication
  kernel/               half-edge mesh, weld, split, coplanar merge, triangulation
  model/                document: owns the mesh, loose edges, revision counter
  infer/                inference: pure function, no Qt widgets
  tools/                LineTool, RectangleTool state machines (no Qt, no GL)
  render/               Camera, Grid, Viewport, solid/edge/overlay passes
  ui/                   MainWindow and panels
  io/                   (M6) save/load
tests/
  render_smoke.cpp      headless GL verification
  camera_test.cpp       camera maths
  kernel_test.cpp       mesh topology and operations
  tools_test.cpp        inference, tools, face splitting, typed dimensions
```

Naming: `PascalCase` types, `camelCase` methods and locals, trailing underscore on private
members, `kConstant` for constants. 4-space indent, 100-column soft limit.

## 6. Architecture

Four layers, each only knowing about the one below:

```
ui/  ──────────►  tools/  ──────────►  model/  ──────────►  kernel/
 │                                                             ▲
 └────────────────────►  render/  ──────────────────────────────┘
```

- `kernel` knows nothing about Qt, GL, or the document.
- `model` owns entity identity, groups/transforms, and dirty flags.
- `tools` translate input into commands; they never touch GL.
- `render` consumes the model's triangle/line buffers. It never mutates the model.
- `ui` wires Qt widgets to tools and cameras.

### Invariants

1. **Kernel is UI-free and GPU-free.** If `kernel/` includes `<Q...>` or `<GL...>`, the design has
   gone wrong. This is what makes it testable.
2. **`f64` in the kernel, `f32` at the GPU boundary.** Vertex buffers are packed on the way out.
3. **Structure-of-arrays for mesh data**, not one object per vertex, so large models stay fast and
   GPU uploads are memcpy-shaped.
4. **All mutations are commands** (`do`/`undo`, grouped in transactions). Selections are undoable;
   camera moves are not.
5. **One point-acquisition path.** Every tool gets its points from the inference engine plus the
   VCB (the measurements box). Tools never read raw mouse coordinates.

## 7. Decisions with consequences

These are the choices that are expensive to undo. Changing one is a project-level decision.

### 7.1 Sticky geometry is the product

Edges and faces are shared, not per-object. Drawing a line across a face must split that face;
erasing an interior edge must merge the two faces back. This means the kernel owns topology and
every mutation ends with a heal pass (`split at intersections` → `weld` → `merge coplanar` →
`drop orphaned edges`). Expect this to be where most bugs live.

### 7.2 Push/pull without CSG

Extruding a planar face is: offset the boundary loop along its normal, emit side quads, stitch to
adjacent faces, heal. No boolean library, no CSG, no manifold reconstruction. CSG only becomes
necessary when an extrusion must cut through *other* solids, which is out of scope for v1.

Implemented in M4 (`Mesh::extrudeFace`) with the two cases that matter:

- **Loose face:** the loop is offset, the original face is replaced by side quads, and the moved
  face is appended, keeping its normal — an open surface, exactly what SketchUp shows when a face
  moves.
- **Fully stitched face:** the face's vertices move instead, so neighbours stretch with it. This is
  why pushing a box's top makes it taller and adds no geometry, and why a second push works.

The one gap is a **mixed** boundary (two boundary edges, two stitched — the wall of an open box):
walls there would be a third face on a shared edge, so it is refused until the neighbours' loops
can be rebuilt.

### 7.3 Coplanar work happens in 2D

Face splitting, offsetting, and overlapping-face resolution are 2D problems in the face's plane.
Project into that plane with an orthonormal basis, run a 2D boolean, lift back. Doing this in 3D
is where floating-point crack bugs come from.

### 7.4 Circles and arcs are polylines

24 segments by default, shaded smooth so they look round. This removes curve-surface intersection,
curve offsetting, and curve splitting from the entire codebase. SketchUp does the same.

### 7.5 Camera: turntable with a pivot, zoom to cursor

Orbit about the target; zoom keeps the world point under the cursor fixed. `Camera` is
double-precision and owns both projections. Perspective ⇄ parallel must not move the view
center — only the projection changes.

### 7.6 The grid is procedural, not geometry

The ground grid is computed per fragment with `fwidth` antialiasing and a spacing that snaps to a
1-2-5 ladder based on the **visible world height** (`Camera::viewHeight()`), not the orbit
distance — the distance never changes in parallel projection, so using it left the grid metres
wide while the view shrank to centimetres. Fixed-spacing line geometry turns into moire and
aliasing at every zoom level; procedural is both shorter and resolution-independent. Axes stay real
geometry so they can carry per-vertex colors and be extended.

### 7.7 Inference is a pure function

`infer(sceneSnapshot, cursorPixels, camera, activeTool, anchor) → SnapHit`, with a **pixel-space**
snap tolerance. Pixel-space is what makes snapping feel identical at every zoom level. The scene
snapshot is the mesh **plus the loose edges**, because a line drawn in empty space is not in the
mesh yet but must still offer endpoints and midpoints — without that, a triangle can never be
closed. Keep it free of Qt widgets so it can be unit-tested.

A closed loop of loose edges becomes a face (`Document::closeLoops`): three lines make a triangle.
Axis inference outranks plain ground placement, so a click that lines up with an axis through the
anchor lands on that axis and shows the axis colour — that is deliberate, and matches SketchUp.

### 7.8 One tool shape

`idle → collecting points → preview → commit → (chain for repeated tools)`. A `PointTool` base
class owns that loop plus VCB handling; concrete tools implement `onPoint/onPreview/onCommit`.

### 7.9 No `.skp` support

The format is proprietary and undocumented with no maintained reader. Interop is via DAE/glTF/OBJ
on import/export, later.

## 8. Rendering plan

Passes, in order:

1. **Ground grid** — procedural plane, no depth write.
2. **Axes** — colored lines.
3. **Solid** — lit faces with per-face normals, back-face culling, MSAA.
4. **Edges** — line geometry drawn with a depth bias (or slope-scaled polygon offset) so edges sit
   cleanly on faces without z-fighting. This single trick is most of "looking like SketchUp".
5. **Overlay** — inference dots/lines, selection highlight, previews. No depth write.

Requirements already established:

- Request `QSurfaceFormat` **before** `QApplication` is constructed (3.3 core, 24-bit depth, 4×
  MSAA).
- Grid never writes depth; it is a reference surface.
- Later: adaptive near/far planes so depth precision holds across scales.

## 9. Input model

| Action | Binding |
|---|---|
| Orbit | middle-drag |
| Pan | Shift + middle-drag |
| Zoom (cursor-anchored) | wheel |
| Activate tool | toolbar / shortcut |
| Commit a point | left click |
| Numeric entry | type into Measurements box, Enter |
| Cancel | Esc |
| Undo / Redo | Ctrl+Z / Ctrl+Shift+Z |

SketchUp semantics to preserve: the measurement box is always live while a tool is mid-draw, and
typed values are interpreted in the active tool's frame (length, dimensions, count, angle).

## 10. Data model (M3 state)

Implemented now:

- `Document` owns one `Mesh`, a list of **loose edges** (drawn outside any face), and a
  `revision()` counter. The viewport re-uploads buffers when the revision moves; that is the dirty
  tracking, at whole-model granularity.
- `Mesh` is the half-edge store. Splitting inserts a vertex into both loops that use the edge, so no
  T-junction survives, and rebuilds the face structure through a scratch mesh so a failed edit
  leaves the model untouched.
- Tools never touch the mesh directly: they go through `Document::addFace` / `addEdge`.

Not yet implemented (deliberately, with selection):

- Stable `Entity` ids (never reused) and a `kind` (vertex/edge/face/group). `splitFace` keeps the
  first half in the old face slot to make ids cheap to add later.
- `Group` with an `f64` transform; sticky geometry does not cross a group boundary.
- Undo as command deltas is **not** what was built: `Document` keeps bounded whole-model
  snapshots, recorded after each successful mutation. Deltas would need an inverse per operation
  (including splits and merges); snapshots need none, and sketch-scale models are small.

## 11. Verification strategy

- **Headless GL harness** (`tests/render_smoke.cpp`): creates an offscreen context, renders with
  the *real* `Camera` and `Grid`, projects known world points and samples those pixels. Extend it
  with every new rendering feature. Runs without a display server.
- **Kernel unit tests** (M2): every topology operation gets a test; `split` then `heal` must be an
  identity on a closed box. Randomized/property-style tests once the kernel exists.
- **Manual**: the app needs a display server; visual polish (feel of orbit/zoom, inference
  responsiveness) is judged by hand.

**Environment note:** this development machine has no X server. `QOpenGLWidget` cannot create a
context under Qt's `offscreen` platform, so the app's window cannot be exercised here — only the
GL code behind it, via the harness. See `docs/STATUS.md`.

## 12. Milestones

| # | Milestone | Done when |
|---|---|---|
| M1 | Shell **— done** | Window, viewport, camera (orbit/pan/zoom-to-cursor/persp⇄parallel), adaptive grid, axes, menus, measurements box, status bar |
| M2 | Kernel v1 **— done except splitting** | Half-edge mesh; welded face creation, coplanar merge (heal), triangulation; solids render with depth-biased edges. `splitFaceByLine` deferred to M3, where drawing first needs it |
| M3 | Draw **— done** | Inference (endpoint/midpoint/on-edge/axis/on-face/ground, mesh and loose edges), Line + Rectangle, face splitting on draw, loop closing into faces, typed dimensions. Still missing: selection, box select |
| M4 | Push/Pull **— core done** | Face picking + highlight, `extrudeFace` (loose faces get walls, stitched faces move), drag or typed distance (negative pushes), undo/redo. Still missing: mixed-boundary faces, Erase, Circle, Polygon |
| M5 | Move | Move/copy, Rotate, Scale, Tape Measure, Text, full undo/redo |
| M6 | Document | Save/load, groups, flat colors, Zoom Extents on real bounds |

M2 is the gate: if the box renders and push/pull works on a self-drawn rectangle at M4, the
architecture is proven.

## 13. Known risks

- **Numerical robustness** — cracks, T-junctions, faces that refuse to merge. Mitigations: `f64`,
  robust predicates, epsilon welding via spatial hash, 2D-in-plane booleans.
- **Sticky geometry complexity** — the largest single chunk of work; budget for it.
- **Inference ambiguity** — too many candidates makes snapping feel random; ranking matters as
  much as candidate generation.
- **Performance** — fine at sketch scale; large models need typed arrays, frustum culling, and
  worker-thread triangulation. Design the buffer layout for that now.
- **Feel** — the difference between "works" and "pleasant" is zoom anchoring, orbit pivot choice,
  and preview latency. These are tuning problems, but they are what users notice.
