#include "triangulate.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

namespace wb {
namespace {

struct Point2 {
    double x = 0.0;
    double y = 0.0;
};

constexpr double kAreaEpsilon = 1e-14;

double area2(const Point2& a, const Point2& b, const Point2& c)
{
    return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

double signedArea(const std::vector<Point2>& polygon)
{
    double twiceArea = 0.0;
    for (std::size_t i = 0; i < polygon.size(); ++i) {
        const Point2& current = polygon[i];
        const Point2& next = polygon[(i + 1) % polygon.size()];
        twiceArea += current.x * next.y - next.x * current.y;
    }
    return twiceArea * 0.5;
}

bool pointInTriangle(const Point2& point, const Point2& a, const Point2& b, const Point2& c)
{
    const double d1 = area2(a, b, point);
    const double d2 = area2(b, c, point);
    const double d3 = area2(c, a, point);
    const bool negative = d1 < -kAreaEpsilon || d2 < -kAreaEpsilon || d3 < -kAreaEpsilon;
    const bool positive = d1 > kAreaEpsilon || d2 > kAreaEpsilon || d3 > kAreaEpsilon;
    return !(negative && positive);
}

/// Ear clipping for a simple polygon, returning index triples into `polygon`.
/// The polygon is expected in counter-clockwise order; the caller guarantees
/// that by flipping when the signed area is negative.
std::vector<std::array<int, 3>> earClip(const std::vector<Point2>& polygon)
{
    std::vector<std::array<int, 3>> triangles;
    const int count = static_cast<int>(polygon.size());
    if (count < 3) return triangles;

    std::vector<int> remaining(static_cast<std::size_t>(count));
    std::iota(remaining.begin(), remaining.end(), 0);
    if (signedArea(polygon) < 0.0) std::reverse(remaining.begin(), remaining.end());

    // Each successful clip removes one vertex, so this cannot loop more than
    // `count` times. The guard is belt and braces.
    for (int guard = 0; remaining.size() > 3 && guard <= count + 1; ++guard) {
        bool clipped = false;
        const int size = static_cast<int>(remaining.size());

        for (int i = 0; i < size; ++i) {
            const int prev = remaining[(i + size - 1) % size];
            const int current = remaining[i];
            const int next = remaining[(i + 1) % size];

            const Point2& a = polygon[prev];
            const Point2& b = polygon[current];
            const Point2& c = polygon[next];

            // Only convex corners can be ears; collinear ones produce no area.
            if (area2(a, b, c) <= kAreaEpsilon) continue;

            bool encloses = false;
            for (int other : remaining) {
                if (other == prev || other == current || other == next) continue;
                if (pointInTriangle(polygon[other], a, b, c)) {
                    encloses = true;
                    break;
                }
            }
            if (encloses) continue;

            triangles.push_back({prev, current, next});
            remaining.erase(remaining.begin() + i);
            clipped = true;
            break;
        }

        if (!clipped) break;  // self-intersecting or otherwise pathological
    }

    if (remaining.size() == 3) {
        const int a = remaining[0];
        const int b = remaining[1];
        const int c = remaining[2];
        if (area2(polygon[a], polygon[b], polygon[c]) > kAreaEpsilon)
            triangles.push_back({a, b, c});
    }

    return triangles;
}

}  // namespace

RenderMesh triangulate(const Mesh& mesh)
{
    RenderMesh out;

    for (int face = 0; face < mesh.faceCount(); ++face) {
        const std::vector<int> loop = mesh.faceLoop(face);
        if (loop.size() < 3) continue;

        const Vec3 normal = mesh.faceNormal(face);
        const bool hasColor = mesh.hasFaceColor(face);
        const Vec3 color = hasColor ? mesh.faceColor(face) : Vec3(1.0);

        // Orthonormal basis in the face plane with u x v == normal, so a
        // counter-clockwise 2D polygon maps back to the outward winding.
        const Vec3 helper = std::abs(normal.x) < 0.9 ? Vec3(1.0, 0.0, 0.0) : Vec3(0.0, 1.0, 0.0);
        const Vec3 u = glm::normalize(glm::cross(helper, normal));
        const Vec3 v = glm::cross(normal, u);
        const Vec3 origin = mesh.vertices()[loop.front()].position;

        std::vector<Point2> flat;
        flat.reserve(loop.size());
        for (int index : loop) {
            const Vec3 local = mesh.vertices()[index].position - origin;
            flat.push_back({glm::dot(local, u), glm::dot(local, v)});
        }

        for (const std::array<int, 3>& triangle : earClip(flat)) {
            out.triangleFaces.push_back(face);
            for (int corner : triangle) {
                const Vec3& position = mesh.vertices()[loop[corner]].position;
                out.trianglePositions.push_back(static_cast<float>(position.x));
                out.trianglePositions.push_back(static_cast<float>(position.y));
                out.trianglePositions.push_back(static_cast<float>(position.z));
                out.triangleNormals.push_back(static_cast<float>(normal.x));
                out.triangleNormals.push_back(static_cast<float>(normal.y));
                out.triangleNormals.push_back(static_cast<float>(normal.z));
                out.triangleColors.push_back(static_cast<float>(color.x));
                out.triangleColors.push_back(static_cast<float>(color.y));
                out.triangleColors.push_back(static_cast<float>(color.z));
                out.triangleColors.push_back(hasColor ? 1.0f : 0.0f);
            }
        }
    }

    // One line per undirected edge.
    for (int h = 0; h < mesh.halfEdgeCount(); ++h) {
        const HalfEdge& edge = mesh.halfEdges()[h];
        if (edge.twin >= 0 && edge.origin > mesh.halfEdges()[edge.twin].origin) continue;
        const int next = edge.next;
        if (next < 0) continue;

        const Vec3& from = mesh.vertices()[edge.origin].position;
        const Vec3& to = mesh.vertices()[mesh.halfEdges()[next].origin].position;
        out.linePositions.insert(out.linePositions.end(),
                                 {static_cast<float>(from.x), static_cast<float>(from.y),
                                  static_cast<float>(from.z), static_cast<float>(to.x),
                                  static_cast<float>(to.y), static_cast<float>(to.z)});
    }

    return out;
}

}  // namespace wb
