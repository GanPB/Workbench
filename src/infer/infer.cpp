#include "infer.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace wb {
namespace {

constexpr int kRankEndpoint = 0;
constexpr int kRankMidpoint = 1;
constexpr int kRankOnEdge = 2;
constexpr int kRankAxis = 3;
constexpr int kRankOnFace = 4;
constexpr int kRankNone = 5;

int dominantAxis(const Vec3& normal)
{
    const glm::dvec3 magnitude = glm::abs(normal);
    if (magnitude.x >= magnitude.y && magnitude.x >= magnitude.z) return 0;
    if (magnitude.y >= magnitude.z) return 1;
    return 2;
}

glm::dvec2 dropAxis(const Vec3& point, int axis)
{
    if (axis == 0) return {point.y, point.z};
    if (axis == 1) return {point.z, point.x};
    return {point.x, point.y};
}

bool insidePolygon(const Mesh& mesh, const std::vector<int>& loop, const Vec3& normal,
                   const Vec3& point)
{
    const int axis = dominantAxis(normal);
    const glm::dvec2 cursor = dropAxis(point, axis);

    bool inside = false;
    const std::size_t count = loop.size();
    for (std::size_t i = 0, j = count - 1; i < count; j = i++) {
        const glm::dvec2 a = dropAxis(mesh.vertices()[loop[i]].position, axis);
        const glm::dvec2 b = dropAxis(mesh.vertices()[loop[j]].position, axis);
        if ((a.y > cursor.y) != (b.y > cursor.y)) {
            const double x = a.x + (cursor.y - a.y) / (b.y - a.y) * (b.x - a.x);
            if (cursor.x < x) inside = !inside;
        }
    }
    return inside;
}

}  // namespace

const char* snapLabel(SnapKind kind)
{
    switch (kind) {
        case SnapKind::Endpoint: return "Endpoint";
        case SnapKind::Midpoint: return "Midpoint";
        case SnapKind::OnEdge: return "On Edge";
        case SnapKind::Axis: return "On Axis";
        case SnapKind::OnFace: return "On Face";
        case SnapKind::None: break;
    }
    return "Ground Plane";
}

SnapHit infer(const InferQuery& query)
{
    SnapHit result;
    if (!query.camera) return result;

    const Camera& camera = *query.camera;
    const glm::dvec2 viewport = camera.viewportSize();
    if (!(viewport.x > 0.0) || !(viewport.y > 0.0)) return result;

    const double tolerance = query.tolerancePixels;
    int bestRank = kRankNone;
    double bestDistance = std::numeric_limits<double>::max();

    const auto consider = [&](const SnapHit& hit, int rank, double distance) {
        if (!(distance <= tolerance)) return;
        if (rank > bestRank) return;
        if (rank == bestRank && distance >= bestDistance) return;
        bestRank = rank;
        bestDistance = distance;
        result = hit;
        result.valid = true;
        result.pixelDistance = distance;
    };

    const Mesh* mesh = query.mesh;
    if (mesh) {
        // Endpoints are the strongest snap: they are what "sticky geometry"
        // means to the user.
        for (int vertex = 0; vertex < mesh->vertexCount(); ++vertex) {
            glm::dvec2 screen;
            if (!camera.project(mesh->vertices()[vertex].position, screen)) continue;
            const double distance = glm::distance(screen, query.screen);
            if (distance > tolerance) continue;

            SnapHit hit;
            hit.kind = SnapKind::Endpoint;
            hit.point = mesh->vertices()[vertex].position;
            hit.vertex = vertex;
            consider(hit, kRankEndpoint, distance);
        }

        // One pass per undirected edge, for both midpoints and on-edge points.
        const std::vector<HalfEdge>& edges = mesh->halfEdges();
        for (int h = 0; h < static_cast<int>(edges.size()); ++h) {
            if (edges[h].twin >= 0 && edges[h].twin < h) continue;
            const int next = edges[h].next;
            if (next < 0) continue;

            const Vec3 a = mesh->vertices()[edges[h].origin].position;
            const Vec3 b = mesh->vertices()[edges[next].origin].position;
            glm::dvec2 screenA;
            glm::dvec2 screenB;
            if (!camera.project(a, screenA) || !camera.project(b, screenB)) continue;

            const glm::dvec2 ab = screenB - screenA;
            const double lengthSquared = glm::dot(ab, ab);
            double t = lengthSquared > 1e-12
                           ? glm::dot(query.screen - screenA, ab) / lengthSquared
                           : 0.0;
            t = std::clamp(t, 0.0, 1.0);
            const double distance = glm::distance(screenA + ab * t, query.screen);
            if (distance > tolerance) continue;

            const Vec3 midpoint = 0.5 * (a + b);
            glm::dvec2 midpointScreen;
            if (camera.project(midpoint, midpointScreen)) {
                SnapHit hit;
                hit.kind = SnapKind::Midpoint;
                hit.point = midpoint;
                hit.edge = h;
                consider(hit, kRankMidpoint, glm::distance(midpointScreen, query.screen));
            }

            SnapHit onEdge;
            onEdge.kind = SnapKind::OnEdge;
            onEdge.point = a + (b - a) * t;
            onEdge.edge = h;
            consider(onEdge, kRankOnEdge, distance);
        }
    }

    // Loose edges: lines drawn in empty space are not in the mesh yet, but they
    // still have to be snappable, or a triangle could never be closed.
    if (query.segments) {
        for (const Segment& segment : *query.segments) {
            for (const Vec3& point : {segment.a, segment.b}) {
                glm::dvec2 screen;
                if (!camera.project(point, screen)) continue;
                const double distance = glm::distance(screen, query.screen);
                if (distance > tolerance) continue;

                SnapHit hit;
                hit.kind = SnapKind::Endpoint;
                hit.point = point;
                hit.segment = static_cast<int>(&segment - query.segments->data());
                consider(hit, kRankEndpoint, distance);
            }

            glm::dvec2 screenA;
            glm::dvec2 screenB;
            if (!camera.project(segment.a, screenA) || !camera.project(segment.b, screenB)) continue;

            const glm::dvec2 ab = screenB - screenA;
            const double lengthSquared = glm::dot(ab, ab);
            double t = lengthSquared > 1e-12
                           ? glm::dot(query.screen - screenA, ab) / lengthSquared
                           : 0.0;
            t = std::clamp(t, 0.0, 1.0);
            const double distance = glm::distance(screenA + ab * t, query.screen);
            if (distance > tolerance) continue;

            const int index = static_cast<int>(&segment - query.segments->data());
            const Vec3 midpoint = 0.5 * (segment.a + segment.b);
            glm::dvec2 midpointScreen;
            if (camera.project(midpoint, midpointScreen)) {
                SnapHit hit;
                hit.kind = SnapKind::Midpoint;
                hit.point = midpoint;
                hit.segment = index;
                consider(hit, kRankMidpoint, glm::distance(midpointScreen, query.screen));
            }

            SnapHit onEdge;
            onEdge.kind = SnapKind::OnEdge;
            onEdge.point = segment.a + (segment.b - segment.a) * t;
            onEdge.segment = index;
            consider(onEdge, kRankOnEdge, distance);
        }
    }

    // Axis lock from the current anchor, which is what makes a line snap to the
    // red, green or blue axis as you draw it.
    if (mesh && query.anchor && query.allowAxis) {
        const Ray ray = camera.rayThrough(query.screen);
        const Vec3 axes[3] = {Vec3(1.0, 0.0, 0.0), Vec3(0.0, 1.0, 0.0), Vec3(0.0, 0.0, 1.0)};
        for (const Vec3& axis : axes) {
            const Vec3 w0 = *query.anchor - ray.origin;
            const double b = glm::dot(axis, ray.dir);
            const double denom = 1.0 - b * b;
            if (std::abs(denom) < 1e-9) continue;

            const double d = glm::dot(axis, w0);
            const double e = glm::dot(ray.dir, w0);
            const double along = (b * e - d) / denom;
            const Vec3 point = *query.anchor + axis * along;

            glm::dvec2 screen;
            if (!camera.project(point, screen)) continue;

            SnapHit hit;
            hit.kind = SnapKind::Axis;
            hit.point = point;
            hit.axis = axis;
            consider(hit, kRankAxis, glm::distance(screen, query.screen));
        }
    }

    // Face snap: the cursor ray meets a face plane inside its boundary.
    if (mesh) {
        const Ray ray = camera.rayThrough(query.screen);
        for (int face = 0; face < mesh->faceCount(); ++face) {
            const Vec3 normal = mesh->faceNormal(face);
            const std::vector<int> loop = mesh->faceLoop(face);
            if (loop.size() < 3) continue;

            const double denom = glm::dot(ray.dir, normal);
            if (std::abs(denom) < 1e-12) continue;

            const Vec3 origin = mesh->vertices()[loop.front()].position;
            const double t = glm::dot(origin - ray.origin, normal) / denom;
            if (!(t > 0.0)) continue;

            const Vec3 point = ray.origin + ray.dir * t;
            if (!insidePolygon(*mesh, loop, normal, point)) continue;

            glm::dvec2 screen;
            if (!camera.project(point, screen)) continue;

            SnapHit hit;
            hit.kind = SnapKind::OnFace;
            hit.point = point;
            hit.face = face;
            consider(hit, kRankOnFace, glm::distance(screen, query.screen));
        }
    }

    if (bestRank < kRankNone) return result;

    // Nothing under the cursor: fall back to the ground plane, which is where a
    // line or rectangle goes in an empty document.
    const Ray ray = camera.rayThrough(query.screen);
    if (std::abs(ray.dir.z) > 1e-9) {
        const double t = -ray.origin.z / ray.dir.z;
        if (t > 0.0) {
            result.valid = true;
            result.kind = SnapKind::None;
            result.point = ray.origin + ray.dir * t;
            result.pixelDistance = 0.0;
        }
    }
    return result;
}

int pickFace(const Mesh& mesh, const Camera& camera, const glm::dvec2& screen)
{
    const Ray ray = camera.rayThrough(screen);
    int picked = -1;
    double closest = std::numeric_limits<double>::max();

    for (int face = 0; face < mesh.faceCount(); ++face) {
        const Vec3 normal = mesh.faceNormal(face);
        const std::vector<int> loop = mesh.faceLoop(face);
        if (loop.size() < 3) continue;

        const double denom = glm::dot(ray.dir, normal);
        if (std::abs(denom) < 1e-12) continue;

        const Vec3 origin = mesh.vertices()[loop.front()].position;
        const double t = glm::dot(origin - ray.origin, normal) / denom;
        if (!(t > 0.0) || t >= closest) continue;

        const Vec3 point = ray.origin + ray.dir * t;
        if (!insidePolygon(mesh, loop, normal, point)) continue;

        picked = face;
        closest = t;
    }

    return picked;
}

}  // namespace wb
