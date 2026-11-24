// Drawing-tool tests. No Qt, no GL, no window: the tools are state machines
// over the document, and inference is a pure function of camera + mesh + cursor.
//
// What is checked, in the order the milestone's acceptance criteria need:
//   * a rectangle drawn with typed dimensions becomes one face with an up normal;
//   * a rectangle drawn by clicking corners does the same;
//   * endpoints, midpoints and on-edge points are inferred under the cursor;
//   * the line tool locks onto a world axis from its anchor;
//   * a line drawn across a face cuts it in two, sharing the new edge;
//   * a typed length commits a segment that is not on any face (a loose edge).

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "infer/infer.h"
#include "kernel/triangulate.h"
#include "model/document.h"
#include "render/Camera.h"
#include "tools/tools.h"

namespace {

int g_failures = 0;

void check(bool condition, const std::string& what)
{
    if (!condition) {
        std::printf("tools_test: FAIL - %s\n", what.c_str());
        ++g_failures;
    }
}

bool near(double a, double b, double epsilon = 1e-9) { return std::abs(a - b) <= epsilon; }

void checkValid(const wb::Document& document, const char* when)
{
    std::string error;
    if (!document.mesh().validate(&error))
        check(false, std::string("mesh is invalid ") + when + ": " + error);
}

double area(const wb::Document& document)
{
    const wb::RenderMesh render = wb::triangulate(document.mesh());
    const auto& p = render.trianglePositions;
    double total = 0.0;
    for (std::size_t i = 0; i + 8 < p.size(); i += 9) {
        const wb::Vec3 a(p[i + 0], p[i + 1], p[i + 2]);
        const wb::Vec3 b(p[i + 3], p[i + 4], p[i + 5]);
        const wb::Vec3 c(p[i + 6], p[i + 7], p[i + 8]);
        total += 0.5 * glm::length(glm::cross(b - a, c - a));
    }
    return total;
}

/// A cursor query aimed at a world point, the way the viewport builds it.
wb::InferQuery queryAt(const Camera& camera, const wb::Document& document, const wb::Vec3& world,
                       double tolerance = 4.0)
{
    wb::InferQuery query;
    query.mesh = &document.mesh();
    query.segments = &document.looseEdges();
    query.camera = &camera;
    query.tolerancePixels = tolerance;

    glm::dvec2 screen{0.0};
    const bool visible = camera.project(world, screen);
    check(visible, "world point projects in front of the camera");
    query.screen = screen;
    return query;
}

void rectangleWithTypedSize()
{
    wb::Document document;
    Camera camera;
    camera.setViewport(800, 600);

    wb::RectangleTool tool(document);
    tool.activate();

    const wb::InferQuery start = queryAt(camera, document, wb::Vec3(0.0, 0.0, 0.0));
    check(!tool.click(start), "the first rectangle click only places the corner");
    check(tool.hasCorner(), "the rectangle tool remembers the first corner");

    check(tool.applySize(4.0, 3.0), "typed size commits the rectangle");
    check(!tool.hasCorner(), "the tool resets after committing");

    const wb::Mesh& mesh = document.mesh();
    check(mesh.faceCount() == 1, "typed rectangle is one face, got " +
                                     std::to_string(mesh.faceCount()));
    check(mesh.vertexCount() == 4, "typed rectangle has four corners, got " +
                                       std::to_string(mesh.vertexCount()));
    check(near(area(document), 12.0, 1e-6), "rectangle area is 4 x 3 = 12");
    check(mesh.faces()[0].normal.z > 0.99, "rectangle normal points up");
    check(mesh.faceLoop(0).size() == 4, "rectangle loop has four vertices");
    checkValid(document, "after a typed rectangle");
    check(document.revision() > 1, "committing bumps the revision");
}

void rectangleByClicks()
{
    wb::Document document;
    Camera camera;
    camera.setViewport(800, 600);

    wb::RectangleTool tool(document);
    tool.activate();

    check(!tool.click(queryAt(camera, document, wb::Vec3(0.0, 0.0, 0.0))),
          "first click places the corner");
    check(tool.click(queryAt(camera, document, wb::Vec3(3.0, 2.0, 0.0))),
          "second click commits the rectangle");

    const wb::Mesh& mesh = document.mesh();
    check(mesh.faceCount() == 1, "clicked rectangle is one face");
    check(near(area(document), 6.0, 1e-6),
          "clicked rectangle area is 6, got " + std::to_string(area(document)));
    checkValid(document, "after a clicked rectangle");
}

void inferenceHits()
{
    wb::Document document;
    Camera camera;
    camera.setViewport(800, 600);

    // A 4 x 3 rectangle at the origin: corners (0,0) (4,0) (4,3) (0,3).
    document.addFace({wb::Vec3(0.0, 0.0, 0.0), wb::Vec3(4.0, 0.0, 0.0),
                      wb::Vec3(4.0, 3.0, 0.0), wb::Vec3(0.0, 3.0, 0.0)});

    const wb::SnapHit endpoint = wb::infer(queryAt(camera, document, wb::Vec3(4.0, 0.0, 0.0)));
    check(endpoint.valid, "an endpoint is inferred");
    check(endpoint.kind == wb::SnapKind::Endpoint, "corner snaps as an endpoint, got " +
                                                       std::string(wb::snapLabel(endpoint.kind)));
    check(glm::distance(endpoint.point, wb::Vec3(4.0, 0.0, 0.0)) < 1e-9,
          "endpoint is at the corner");

    const wb::SnapHit midpoint = wb::infer(queryAt(camera, document, wb::Vec3(2.0, 0.0, 0.0)));
    check(midpoint.kind == wb::SnapKind::Midpoint, "edge centre snaps as a midpoint, got " +
                                                       std::string(wb::snapLabel(midpoint.kind)));
    check(glm::distance(midpoint.point, wb::Vec3(2.0, 0.0, 0.0)) < 1e-9,
          "midpoint is at the edge centre");

    // A tight tolerance: the midpoint of this 3 m edge is only a few pixels
    // away, and midpoints outrank on-edge points.
    const wb::SnapHit onEdge =
        wb::infer(queryAt(camera, document, wb::Vec3(0.0, 1.0, 0.0), 1.5));
    check(onEdge.kind == wb::SnapKind::OnEdge, "a point along an edge snaps on edge, got " +
                                                   std::string(wb::snapLabel(onEdge.kind)));

    // Along the X axis from the corner, with no geometry out there: axis lock.
    wb::InferQuery axisQuery = queryAt(camera, document, wb::Vec3(6.0, 0.0, 0.0));
    const wb::Vec3 anchor(0.0, 0.0, 0.0);
    axisQuery.anchor = &anchor;
    const wb::SnapHit axis = wb::infer(axisQuery);
    check(axis.kind == wb::SnapKind::Axis, "the cursor locks to the X axis, got " +
                                               std::string(wb::snapLabel(axis.kind)));
    check(std::abs(axis.axis.x) > 0.5, "the locked axis is X");
    check(std::abs(axis.point.y) < 1e-9 && std::abs(axis.point.z) < 1e-9,
          "axis inference stays on the axis line");
}

void lineSplitsFace()
{
    wb::Document document;
    Camera camera;
    camera.setViewport(800, 600);

    document.addFace({wb::Vec3(0.0, 0.0, 0.0), wb::Vec3(4.0, 0.0, 0.0),
                      wb::Vec3(4.0, 3.0, 0.0), wb::Vec3(0.0, 3.0, 0.0)});
    const double originalArea = area(document);

    wb::LineTool tool(document);
    tool.activate();

    const wb::InferQuery start = queryAt(camera, document, wb::Vec3(2.0, 0.0, 0.0));
    check(!tool.click(start), "the first line click only sets the anchor");
    check(tool.hasAnchor(), "the line tool holds an anchor");

    const wb::InferQuery end = queryAt(camera, document, wb::Vec3(2.0, 3.0, 0.0));
    check(tool.click(end), "the second line click cuts the face");

    const wb::Mesh& mesh = document.mesh();
    check(mesh.faceCount() == 2, "the face is split in two, got " +
                                     std::to_string(mesh.faceCount()));
    check(mesh.vertexCount() == 6, "both cut points became vertices, got " +
                                       std::to_string(mesh.vertexCount()));
    check(mesh.edgeCount() == 7, "the shared edge is real, got " +
                                     std::to_string(mesh.edgeCount()) + " edges");
    check(near(area(document), originalArea, 1e-6), "splitting preserves total area");
    checkValid(document, "after splitting a face");

    for (int face = 0; face < mesh.faceCount(); ++face) {
        check(mesh.faces()[face].normal.z > 0.99, "both halves keep the up normal");
        check(mesh.faceLoop(face).size() == 4, "each half is a quad");
    }

    // The halves share the cut: it must have a twin on both sides.
    int shared = 0;
    for (int h = 0; h < mesh.halfEdgeCount(); ++h) {
        const wb::HalfEdge& edge = mesh.halfEdges()[h];
        if (edge.twin < 0) continue;
        const wb::Vec3 a = mesh.vertices()[edge.origin].position;
        const wb::Vec3 b = mesh.vertices()[mesh.halfEdges()[edge.next].origin].position;
        if (std::abs(a.x - 2.0) < 1e-9 && std::abs(b.x - 2.0) < 1e-9) ++shared;
    }
    check(shared == 2, "the cut edge is shared by both halves, found " +
                           std::to_string(shared) + " half-edges");
}

void triangleClosesIntoFace()
{
    wb::Document document;
    Camera camera;
    camera.setViewport(800, 600);
    // Off the symmetric default view: in the isometric default, a point that
    // moves (+x, -y) projects onto the same screen column as its anchor, and the
    // Z-axis inference legitimately captures the cursor there.
    camera.orbit(53.0, -17.0);

    wb::LineTool tool(document);
    tool.activate();

    const wb::Vec3 a(0.0, 0.0, 0.0);
    const wb::Vec3 b(2.0, 0.0, 0.0);
    const wb::Vec3 c(0.0, 2.0, 0.0);

    check(!tool.click(queryAt(camera, document, a)), "the first click only sets the anchor");
    check(tool.click(queryAt(camera, document, b)), "the second click draws the first edge");
    check(document.looseEdges().size() == 1, "one loose edge exists so far");

    // A loose edge is not in the mesh, but its midpoint must still snap, or
    // chaining would feel broken.
    const wb::SnapHit looseMidpoint = wb::infer(queryAt(camera, document, wb::Vec3(1.0, 0.0, 0.0)));
    check(looseMidpoint.kind == wb::SnapKind::Midpoint,
          "a drawn line's midpoint snaps as a midpoint, got " +
              std::string(wb::snapLabel(looseMidpoint.kind)));

    check(tool.click(queryAt(camera, document, c)), "the third click draws the second edge");
    check(document.looseEdges().size() == 2, "two loose edges exist so far");

    // The closing click has to land on the very first point.
    check(tool.click(queryAt(camera, document, a)), "the closing click commits");
    check(tool.snap().kind == wb::SnapKind::Endpoint,
          "the closing point snaps to an endpoint, got " +
              std::string(wb::snapLabel(tool.snap().kind)));
    check(glm::distance(tool.snap().point, a) < 1e-9, "the closing point is the first point");

    check(document.mesh().faceCount() == 1, "a closed loop becomes one face, got " +
                                                std::to_string(document.mesh().faceCount()));
    check(document.looseEdges().empty(), "the loose edges are consumed by the face");
    check(document.mesh().vertexCount() == 3, "the triangle has three vertices");
    check(near(area(document), 2.0, 1e-6), "triangle area is 2, got " +
                                               std::to_string(area(document)));
    check(document.mesh().faces()[0].normal.z > 0.99, "the triangle normal points up");
    checkValid(document, "after closing a triangle");
}

void pushPullExtrudesFace()
{
    wb::Document document;
    Camera camera;
    camera.setViewport(800, 600);

    document.addFace({wb::Vec3(0.0, 0.0, 0.0), wb::Vec3(4.0, 0.0, 0.0),
                      wb::Vec3(4.0, 3.0, 0.0), wb::Vec3(0.0, 3.0, 0.0)});

    wb::PushPullTool tool(document);
    tool.activate();

    // Hovering the middle of the face highlights it; the click selects it.
    check(tool.highlightFace() == -1, "nothing is highlighted before hovering");
    tool.hover(queryAt(camera, document, wb::Vec3(1.0, 1.0, 0.0)));
    check(tool.hoveredFace() == 0, "the face under the cursor is picked, got " +
                                       std::to_string(tool.hoveredFace()));
    check(!tool.click(queryAt(camera, document, wb::Vec3(1.0, 1.0, 0.0))),
          "the first click only selects");
    check(tool.hasFace(), "a face is selected for pulling");

    check(tool.applyDistance(2.0), "a typed distance extrudes the face");
    check(!tool.hasFace(), "the tool resets after committing");

    const wb::Mesh& mesh = document.mesh();
    check(mesh.faceCount() == 5, "a rectangle becomes a four-walled box, got " +
                                     std::to_string(mesh.faceCount()));
    check(mesh.vertexCount() == 8, "eight corners, got " + std::to_string(mesh.vertexCount()));
    check(mesh.edgeCount() == 12, "twelve edges, got " + std::to_string(mesh.edgeCount()));
    checkValid(document, "after push/pull");

    double highest = -1e9;
    int top = -1;
    for (int face = 0; face < mesh.faceCount(); ++face) {
        const double z = mesh.faceCenter(face).z;
        if (z > highest) {
            highest = z;
            top = face;
        }
    }
    check(near(highest, 2.0), "the face ended up 2 m above the ground, at " +
                                 std::to_string(highest));
    check(top >= 0 && mesh.faces()[top].normal.z > 0.99, "the moved face keeps its normal");
    check(near(area(document), 12.0 + 2.0 * (4.0 + 3.0) * 2.0, 1e-6),
          "surface area is the top plus the walls, got " +
              std::to_string(area(document)));

    // The reported bug: the second push did nothing. The top face is now
    // stitched to its walls, so it moves instead of extruding again.
    wb::PushPullTool again(document);
    again.activate();
    const wb::Vec3 topCentre(2.0, 1.5, 2.0);
    again.hover(queryAt(camera, document, topCentre));
    check(again.hoveredFace() == top, "the top face is picked for a second push, got " +
                                          std::to_string(again.hoveredFace()));
    check(!again.click(queryAt(camera, document, topCentre)), "the second click selects it");
    check(again.applyDistance(1.0), "the same face can be pushed again");
    check(document.mesh().faceCount() == 5, "the second push adds no walls, got " +
                                                std::to_string(document.mesh().faceCount()));

    highest = -1e9;
    for (int face = 0; face < mesh.faceCount(); ++face)
        highest = std::max(highest, mesh.faceCenter(face).z);
    check(near(highest, 3.0), "the box is now 3 m tall, got " + std::to_string(highest));
    checkValid(document, "after the second push");

    // Clicking empty space selects nothing, and changes nothing.
    const std::uint64_t revision = document.revision();
    wb::PushPullTool idle(document);
    idle.activate();
    check(!idle.click(queryAt(camera, document, wb::Vec3(50.0, 50.0, 0.0))),
          "clicking empty space does nothing");
    check(!idle.hasFace(), "no face is selected");
    check(document.revision() == revision, "nothing was modified");
}

void undoAndRedo()
{
    wb::Document document;
    check(!document.canUndo(), "a fresh document has no history");
    check(!document.undo(), "undo on an empty history is a no-op");

    const std::vector<wb::Vec3> quad = {wb::Vec3(0.0, 0.0, 0.0), wb::Vec3(4.0, 0.0, 0.0),
                                        wb::Vec3(4.0, 3.0, 0.0), wb::Vec3(0.0, 3.0, 0.0)};
    check(document.addFace(quad), "the rectangle is added");
    check(document.mesh().faceCount() == 1, "one face exists");
    check(document.canUndo(), "adding a face is undoable");
    check(!document.canRedo(), "there is nothing to redo yet");

    check(document.undo(), "undo removes the rectangle");
    check(document.empty(), "the document is empty again");
    check(!document.canUndo(), "the history is exhausted");
    check(document.canRedo(), "the removal can be redone");

    check(document.redo(), "redo restores the rectangle");
    check(document.mesh().faceCount() == 1, "the rectangle is back");
    check(!document.canRedo(), "redo is consumed");

    // A push is one step, and undoing it must restore the flat face.
    check(document.extrudeFace(0, 2.0) >= 0, "the face is pushed");
    check(document.mesh().faceCount() == 5, "the push created walls");
    check(document.undo(), "undo reverses the push");
    check(document.mesh().faceCount() == 1, "back to the flat face");
    check(document.undo(), "undo reverses the creation too");
    check(document.empty(), "nothing is left");
    check(!document.undo(), "history is exhausted again");

    // A new edit drops the redo branch rather than branching history.
    check(document.redo(), "redo still replays the creation");
    check(document.undo(), "and can be undone again");
    check(document.addFace({wb::Vec3(0.0, 0.0, 0.0), wb::Vec3(1.0, 0.0, 0.0),
                            wb::Vec3(0.0, 1.0, 0.0)}),
          "a new triangle is added");
    check(!document.canRedo(), "a new edit clears the redo branch");

    // A refused edit must not leave a phantom undo step.
    document.clearHistory();
    check(!document.addEdge(wb::Vec3(0.0, 0.0, 0.0), wb::Vec3(0.0, 0.0, 0.0)),
          "a zero-length edge is refused");
    check(!document.canUndo(), "a refused edit records nothing");
}

void typedLengthDrawsLooseEdge()
{
    wb::Document document;
    Camera camera;
    camera.setViewport(800, 600);

    wb::LineTool tool(document);
    tool.activate();

    const wb::InferQuery start = queryAt(camera, document, wb::Vec3(0.0, 0.0, 0.0));
    tool.click(start);

    // Hovering down -Y while holding the anchor gives the direction.
    tool.hover(queryAt(camera, document, wb::Vec3(0.0, -5.0, 0.0)));
    check(tool.applyLength(2.5), "a typed length commits a segment");

    check(document.looseEdges().size() == 1, "the segment is kept as a loose edge");
    if (!document.looseEdges().empty()) {
        const wb::Segment& segment = document.looseEdges().front();
        check(glm::distance(segment.a, wb::Vec3(0.0, 0.0, 0.0)) < 1e-9, "segment starts at the anchor");
        check(near(glm::distance(segment.a, segment.b), 2.5, 1e-9), "segment is 2.5 long");
        check(std::abs(segment.b.x) < 1e-9 && segment.b.y < 0.0, "segment follows -Y");
    }
    check(document.mesh().faceCount() == 0, "a loose edge alone is not a face");
}

}  // namespace

int main()
{
    rectangleWithTypedSize();
    rectangleByClicks();
    inferenceHits();
    lineSplitsFace();
    triangleClosesIntoFace();
    pushPullExtrudesFace();
    undoAndRedo();
    typedLengthDrawsLooseEdge();

    if (g_failures == 0) {
        std::printf("tools_test: all checks passed\n");
        return 0;
    }
    std::printf("tools_test: %d failure(s)\n", g_failures);
    return 1;
}
