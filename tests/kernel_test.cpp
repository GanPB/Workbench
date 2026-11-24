// Kernel tests. No Qt, no GL: the mesh is pure geometry and must be verifiable
// on its own.
//
// What is checked:
//   * topology counts and Euler characteristic of a box;
//   * structural invariants after every mutation (twin/next/prev consistency);
//   * outward face orientation, via signed volume;
//   * triangulation area and volume;
//   * sticky geometry: a second face sharing an edge stitches onto it;
//   * the heal step: coplanar neighbours merge, non-coplanar ones do not.

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "kernel/mesh.h"
#include "kernel/shapes.h"
#include "kernel/triangulate.h"

namespace {

int g_failures = 0;

void check(bool condition, const std::string& what)
{
    if (!condition) {
        std::printf("kernel_test: FAIL - %s\n", what.c_str());
        ++g_failures;
    }
}

bool near(double a, double b, double epsilon = 1e-9) { return std::abs(a - b) <= epsilon; }

std::string topology(const wb::Mesh& mesh)
{
    return "V=" + std::to_string(mesh.vertexCount()) + " E=" + std::to_string(mesh.edgeCount()) +
           " F=" + std::to_string(mesh.faceCount());
}

void checkValid(const wb::Mesh& mesh, const char* when)
{
    std::string error;
    if (!mesh.validate(&error))
        check(false, std::string("mesh is invalid ") + when + ": " + error);
}

/// Signed volume of a closed, outward-wound triangle soup.
double volumeOf(const wb::RenderMesh& renderMesh)
{
    double sixVolume = 0.0;
    const auto& p = renderMesh.trianglePositions;
    for (std::size_t i = 0; i + 8 < p.size(); i += 9) {
        const wb::Vec3 a(p[i + 0], p[i + 1], p[i + 2]);
        const wb::Vec3 b(p[i + 3], p[i + 4], p[i + 5]);
        const wb::Vec3 c(p[i + 6], p[i + 7], p[i + 8]);
        sixVolume += glm::dot(a, glm::cross(b, c));
    }
    return sixVolume / 6.0;
}

double areaOf(const wb::RenderMesh& renderMesh)
{
    double area = 0.0;
    const auto& p = renderMesh.trianglePositions;
    for (std::size_t i = 0; i + 8 < p.size(); i += 9) {
        const wb::Vec3 a(p[i + 0], p[i + 1], p[i + 2]);
        const wb::Vec3 b(p[i + 3], p[i + 4], p[i + 5]);
        const wb::Vec3 c(p[i + 6], p[i + 7], p[i + 8]);
        area += 0.5 * glm::length(glm::cross(b - a, c - a));
    }
    return area;
}

void testBoxTopology()
{
    const wb::Mesh box = wb::makeBox(2.0);

    check(box.vertexCount() == 8, "box has 8 vertices, got " + topology(box));
    check(box.edgeCount() == 12, "box has 12 edges, got " + topology(box));
    check(box.faceCount() == 6, "box has 6 faces, got " + topology(box));
    check(box.halfEdgeCount() == 24, "box has 24 half-edges, got 24? got " + topology(box));

    const int euler = box.vertexCount() - box.edgeCount() + box.faceCount();
    check(euler == 2, "box satisfies Euler's formula, got " + std::to_string(euler));

    checkValid(box, "after building a box");

    // Every edge is shared by exactly two faces on a closed solid.
    int unpaired = 0;
    for (const wb::HalfEdge& edge : box.halfEdges())
        if (edge.twin < 0) ++unpaired;
    check(unpaired == 0, "every box half-edge has a twin");
}

void testBoxOrientation()
{
    const wb::Mesh box = wb::makeBox(wb::Vec3(0.0), wb::Vec3(1.0, 2.0, 3.0));
    const wb::Vec3 centre(0.5 * 1.0, 0.5 * 2.0, 0.5 * 3.0);

    for (int face = 0; face < box.faceCount(); ++face) {
        const wb::Vec3 outward = box.faceCenter(face) - centre;
        check(glm::dot(box.faceNormal(face), outward) > 0.0,
              "face " + std::to_string(face) + " normal points outward");
    }

    const wb::RenderMesh renderMesh = wb::triangulate(box);
    check(renderMesh.triangleCount() == 12,
          "box triangulates to 12 triangles, got " + std::to_string(renderMesh.triangleCount()));
    check(renderMesh.lineVertexCount() == 24,
          "box produces 12 edge lines, got " + std::to_string(renderMesh.lineVertexCount() / 2));

    const double expectedArea = 2.0 * (1.0 * 2.0 + 2.0 * 3.0 + 1.0 * 3.0);
    check(near(areaOf(renderMesh), expectedArea, 1e-9),
          "triangulated area matches the surface area");
    check(near(volumeOf(renderMesh), 6.0, 1e-9),
          "signed volume is positive and correct, got " + std::to_string(volumeOf(renderMesh)));
}

void testStickyGeometry()
{
    wb::Mesh mesh;

    const int first = mesh.addFaceWelded(
        {{0.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, {1.0, 1.0, 0.0}, {0.0, 1.0, 0.0}});
    check(first >= 0, "first quad is accepted");

    // Shares the edge (1,0)-(1,1) with the first face.
    const int second = mesh.addFaceWelded(
        {{1.0, 0.0, 0.0}, {2.0, 0.0, 0.0}, {2.0, 1.0, 0.0}, {1.0, 1.0, 0.0}});
    check(second >= 0, "second quad is accepted");

    check(mesh.vertexCount() == 6,
          "shared corners are welded, expected 6 vertices, got " + topology(mesh));
    check(mesh.edgeCount() == 7, "two quads share one edge, expected 7 edges, got " + topology(mesh));
    check(mesh.faceCount() == 2, "two faces exist, got " + topology(mesh));

    checkValid(mesh, "after stitching two quads");

    // The shared edge must have both half-edges with mutual twins.
    int sharedTwins = 0;
    for (const wb::HalfEdge& edge : mesh.halfEdges())
        if (edge.twin >= 0 && mesh.halfEdges()[edge.twin].face != edge.face) ++sharedTwins;
    check(sharedTwins == 2, "the shared edge has a pairwise twin on each side");
}

void testCoplanarMerge()
{
    wb::Mesh mesh;
    mesh.addFaceWelded({{0.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, {1.0, 1.0, 0.0}, {0.0, 1.0, 0.0}});
    mesh.addFaceWelded({{1.0, 0.0, 0.0}, {2.0, 0.0, 0.0}, {2.0, 1.0, 0.0}, {1.0, 1.0, 0.0}});

    const int merged = mesh.mergeCoplanarFaces();
    check(merged == 1, "one coplanar merge is reported, got " + std::to_string(merged));
    check(mesh.faceCount() == 1, "merged mesh has a single face, got " + topology(mesh));
    check(mesh.edgeCount() == 6, "the interior edge is gone, expected 6 edges, got " + topology(mesh));
    check(mesh.vertexCount() == 6, "merging keeps all corners, got " + topology(mesh));

    const std::vector<int> loop = mesh.faceLoop(0);
    check(loop.size() == 6, "merged face has 6 corners, got " + std::to_string(loop.size()));

    const wb::RenderMesh renderMesh = wb::triangulate(mesh);
    check(renderMesh.triangleCount() == 4,
          "a 6-gon triangulates to 4 triangles, got " + std::to_string(renderMesh.triangleCount()));
    check(near(areaOf(renderMesh), 2.0, 1e-9), "merged face keeps its area");
    checkValid(mesh, "after merging coplanar faces");
}

void testMergeLeavesCornersAlone()
{
    // A box has no coplanar neighbours: merging must change nothing.
    wb::Mesh box = wb::makeBox(1.0);
    const int merged = box.mergeCoplanarFaces();
    check(merged == 0, "box has nothing to merge");
    check(box.faceCount() == 6, "box still has 6 faces");
    checkValid(box, "after a no-op merge");
}

void testDegenerateInput()
{
    wb::Mesh mesh;
    const int tooFew = mesh.addFaceWelded({{0.0, 0.0, 0.0}, {1.0, 0.0, 0.0}});
    check(tooFew < 0, "a two-corner face is rejected");
    check(mesh.faceCount() == 0, "rejected face leaves no state behind");
    checkValid(mesh, "after rejecting a degenerate face");

    // The same face twice, in the same direction, must be refused: that would
    // put two faces on the same side of one edge.
    wb::Mesh tri;
    check(tri.addFaceWelded({{0.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}}) >= 0,
          "triangle is accepted");
    check(tri.addFaceWelded({{0.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}}) < 0,
          "duplicate face in the same winding is rejected");
    check(tri.faceCount() == 1, "duplicate face is not added");
    checkValid(tri, "after rejecting a duplicate face");
}

void testExtrusion()
{
    wb::Mesh mesh;
    const int quad = mesh.addFaceWelded({{0.0, 0.0, 0.0}, {1.0, 0.0, 0.0}, {1.0, 1.0, 0.0}, {0.0, 1.0, 0.0}});
    check(quad >= 0, "the rectangle is accepted");

    const int top = mesh.extrudeFace(quad, 2.0);
    check(top >= 0, "a standalone face can be extruded");
    check(mesh.faceCount() == 6, "two caps and four walls, got " + topology(mesh));
    check(mesh.vertexCount() == 8, "eight corners, got " + topology(mesh));
    check(mesh.edgeCount() == 12, "twelve edges, got " + topology(mesh));
    checkValid(mesh, "after extruding");

    if (top >= 0) {
        check(near(mesh.faceCenter(top).z, 2.0), "the new cap is 2 m up");
        check(mesh.faceNormal(top).z > 0.99, "the new cap points up");
        check(near(areaOf(wb::triangulate(mesh)), 10.0, 1e-6),
              "surface area is both caps plus the walls, got " +
                  std::to_string(areaOf(wb::triangulate(mesh))));
        check(near(volumeOf(wb::triangulate(mesh)), 2.0, 1e-6),
              "a pulled rectangle is a closed solid of volume 2");
    }

    // The base must stay, facing down: that is what was missing before.
    int bottom = -1;
    for (int face = 0; face < mesh.faceCount(); ++face) {
        if (mesh.faceNormal(face).z < -0.99) bottom = face;
    }
    check(bottom >= 0, "the original face remains as the base");

    // Every face must be outward-facing for a closed solid.
    for (int face = 0; face < mesh.faceCount(); ++face) {
        const wb::Vec3 centre = mesh.faceCenter(face);
        const wb::Vec3 outOfBox = centre - wb::Vec3(0.5, 0.5, 1.0);
        check(glm::dot(mesh.faceNormal(face), outOfBox) > 0.0,
              "face " + std::to_string(face) + " faces outward");
    }

    // Pushing a wall: it has two stitched edges and two free ones, but it is
    // part of the surface, so it slides and the faces around it stretch instead
    // of a second shell being built.
    int wall = -1;
    for (int face = 0; face < mesh.faceCount(); ++face) {
        if (face == top) continue;
        if (mesh.faceNormal(face).y < -0.99) wall = face;
    }
    check(wall >= 0, "the open box has a front wall");

    const int facesBefore = mesh.faceCount();
    check(wall >= 0 && mesh.extrudeFace(wall, 1.0) >= 0, "a wall of the open box can be pushed");
    check(mesh.faceCount() == facesBefore, "pushing a wall adds no faces, got " + topology(mesh));
    check(near(mesh.faceCenter(wall).y, -1.0), "the wall slid 1 m outward");
    checkValid(mesh, "after pushing a wall");

    // Every remaining face must still be planar for the move to be coherent.
    for (int face = 0; face < mesh.faceCount(); ++face) {
        const wb::Vec3 normal = mesh.faceNormal(face);
        const std::vector<int> loop = mesh.faceLoop(face);
        const wb::Vec3 origin = mesh.vertices()[loop.front()].position;
        for (int index : loop) {
            check(near(glm::dot(mesh.vertices()[index].position - origin, normal), 0.0, 1e-6),
                  "face " + std::to_string(face) + " stayed planar");
        }
    }
}

void testPushingAStitchedFace()
{
    // SketchUp's common case: pushing the top of a box makes it taller. The face
    // is stitched on every edge, so its vertices move and the walls stretch —
    // no new geometry.
    wb::Mesh box = wb::makeBox(wb::Vec3(-0.5, -0.5, 0.0), wb::Vec3(0.5, 0.5, 1.0));

    int top = -1;
    int side = -1;
    for (int face = 0; face < box.faceCount(); ++face) {
        if (box.faceNormal(face).z > 0.99) top = face;
        if (box.faceNormal(face).x > 0.99) side = face;
    }
    check(top >= 0 && side >= 0, "the box has top and side faces");

    const double unit = volumeOf(wb::triangulate(box));

    check(box.extrudeFace(top, 1.0) >= 0, "a stitched face can be pushed");
    check(box.faceCount() == 6, "pushing a stitched face adds no walls, got " + topology(box));
    check(near(volumeOf(wb::triangulate(box)), unit * 2.0, 1e-6), "the box got taller");
    checkValid(box, "after pushing the top face");

    // The second push is what failed in the app: the face is now the top of an
    // extruded body, and it still has to move.
    check(box.extrudeFace(top, 1.0) >= 0, "the same face can be pushed again");
    check(near(volumeOf(wb::triangulate(box)), unit * 3.0, 1e-6), "volume follows both pushes");
    checkValid(box, "after the second push");

    check(box.extrudeFace(side, 1.0) >= 0, "a side face can be pushed too");
    check(near(volumeOf(wb::triangulate(box)), unit * 6.0, 1e-6), "the box got wider");
    checkValid(box, "after pushing a side face");

    for (int face = 0; face < box.faceCount(); ++face) {
        for (int h = 0; h < box.halfEdgeCount(); ++h) {
            if (box.halfEdges()[h].face != face) continue;
            const wb::Vec3 a = box.vertices()[box.halfEdges()[h].origin].position;
            const wb::Vec3 b =
                box.vertices()[box.halfEdges()[box.halfEdges()[h].next].origin].position;
            check(glm::distance(a, b) > 1e-9, "no edge collapsed to a point");
        }
    }
}

}  // namespace

int main()
{
    testBoxTopology();
    testBoxOrientation();
    testStickyGeometry();
    testCoplanarMerge();
    testMergeLeavesCornersAlone();
    testDegenerateInput();
    testExtrusion();
    testPushingAStitchedFace();

    if (g_failures == 0) {
        std::printf("kernel_test: PASS\n");
        return 0;
    }
    std::printf("kernel_test: %d failure(s)\n", g_failures);
    return 1;
}
