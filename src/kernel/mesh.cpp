#include "mesh.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <unordered_set>

namespace wb {
namespace {

double cross2(const glm::dvec2& a, const glm::dvec2& b)
{
    return a.x * b.y - a.y * b.x;
}

double polygonArea2(const std::vector<glm::dvec2>& polygon)
{
    double total = 0.0;
    for (std::size_t i = 0; i < polygon.size(); ++i) {
        const glm::dvec2& a = polygon[i];
        const glm::dvec2& b = polygon[(i + 1) % polygon.size()];
        total += a.x * b.y - b.x * a.y;
    }
    return 0.5 * total;
}

bool pointOnSegment2(const glm::dvec2& a, const glm::dvec2& b, const glm::dvec2& point,
                     double tolerance)
{
    if (std::abs(cross2(b - a, point - a)) > tolerance) return false;
    return point.x >= std::min(a.x, b.x) - tolerance &&
           point.x <= std::max(a.x, b.x) + tolerance &&
           point.y >= std::min(a.y, b.y) - tolerance &&
           point.y <= std::max(a.y, b.y) + tolerance;
}

/// True when the closed segments share any point. Used to check that a bridge
/// or a ring boundary does not fold through another edge.
bool segmentsTouch2(const glm::dvec2& a, const glm::dvec2& b, const glm::dvec2& c,
                    const glm::dvec2& d)
{
    const double o1 = cross2(b - a, c - a);
    const double o2 = cross2(b - a, d - a);
    const double o3 = cross2(d - c, a - c);
    const double o4 = cross2(d - c, b - c);
    if (((o1 > 1e-12 && o2 < -1e-12) || (o1 < -1e-12 && o2 > 1e-12)) &&
        ((o3 > 1e-12 && o4 < -1e-12) || (o3 < -1e-12 && o4 > 1e-12)))
        return true;
    return pointOnSegment2(a, b, c, 1e-12) || pointOnSegment2(a, b, d, 1e-12) ||
           pointOnSegment2(c, d, a, 1e-12) || pointOnSegment2(c, d, b, 1e-12);
}

bool pointInPolygon2(const std::vector<glm::dvec2>& polygon, const glm::dvec2& point)
{
    bool inside = false;
    const std::size_t count = polygon.size();
    for (std::size_t i = 0, j = count - 1; i < count; j = i++) {
        const glm::dvec2& a = polygon[i];
        const glm::dvec2& b = polygon[j];
        if ((a.y > point.y) != (b.y > point.y)) {
            const double x = a.x + (point.y - a.y) / (b.y - a.y) * (b.x - a.x);
            if (point.x < x) inside = !inside;
        }
    }
    return inside;
}

/// A polygon whose non-adjacent edges do not touch.
bool simplePolygon2(const std::vector<glm::dvec2>& polygon)
{
    const std::size_t count = polygon.size();
    if (count < 3) return false;
    for (std::size_t i = 0; i < count; ++i) {
        for (std::size_t j = i + 1; j < count; ++j) {
            if (j == i + 1 || (i == 0 && j == count - 1)) continue;
            if (segmentsTouch2(polygon[i], polygon[(i + 1) % count], polygon[j],
                               polygon[(j + 1) % count]))
                return false;
        }
    }
    return true;
}

/// Newell's method: stable for non-convex and slightly non-planar loops, and it
/// gives the right-hand-rule normal for a counter-clockwise loop.
Vec3 loopNormal(const std::vector<Vertex>& vertices, const std::vector<int>& loop)
{
    Vec3 normal(0.0);
    const std::size_t count = loop.size();
    for (std::size_t i = 0; i < count; ++i) {
        const Vec3& current = vertices[loop[i]].position;
        const Vec3& next = vertices[loop[(i + 1) % count]].position;
        normal.x += (current.y - next.y) * (current.z + next.z);
        normal.y += (current.z - next.z) * (current.x + next.x);
        normal.z += (current.x - next.x) * (current.y + next.y);
    }
    const double length = glm::length(normal);
    return length > kGeometryEpsilon ? normal / length : Vec3(0.0, 0.0, 1.0);
}

/// What a push would do to the faces that only partly travel with it.
enum class NeighbourEffect {
    None,  ///< they only stretch, so the face can move
    Tilt,  ///< they would be bent into another plane, so new geometry is needed
    Flip   ///< they would turn over, so the push has to be refused
};

NeighbourEffect neighbourEffect(const Mesh& mesh, const std::vector<int>& loop, const Vec3& delta)
{
    std::vector<char> moved(static_cast<std::size_t>(mesh.vertexCount()), 0);
    for (int vertex : loop) moved[static_cast<std::size_t>(vertex)] = 1;

    for (int face = 0; face < mesh.faceCount(); ++face) {
        const std::vector<int> other = mesh.faceLoop(face);
        const std::size_t count = other.size();
        if (count < 3) continue;

        bool anyMoved = false;
        bool allMoved = true;
        for (int vertex : other) {
            if (moved[static_cast<std::size_t>(vertex)])
                anyMoved = true;
            else
                allMoved = false;
        }
        if (!anyMoved || allMoved) continue;

        Vec3 normal(0.0);
        for (std::size_t i = 0; i < count; ++i) {
            const int a = other[i];
            const int b = other[(i + 1) % count];
            const Vec3 current = mesh.vertices()[a].position +
                                 (moved[static_cast<std::size_t>(a)] ? delta : Vec3(0.0));
            const Vec3 next = mesh.vertices()[b].position +
                              (moved[static_cast<std::size_t>(b)] ? delta : Vec3(0.0));
            normal.x += (current.y - next.y) * (current.z + next.z);
            normal.y += (current.z - next.z) * (current.x + next.x);
            normal.z += (current.x - next.x) * (current.y + next.y);
        }

        const Vec3 before = mesh.faceNormal(face);
        const double scale = glm::length(normal) * glm::length(before);
        if (scale <= kGeometryEpsilon) return NeighbourEffect::Flip;  // collapsed

        const double alignment = glm::dot(normal, before) / scale;
        if (alignment <= 0.0) return NeighbourEffect::Flip;
        if (alignment < 1.0 - 1e-9) return NeighbourEffect::Tilt;
    }
    return NeighbourEffect::None;
}

}  // namespace

// ---------------------------------------------------------------------------
// Vertices
// ---------------------------------------------------------------------------

Mesh::CellKey Mesh::cellOf(const Vec3& position) const
{
    return {std::llround(position.x / kWeldTolerance), std::llround(position.y / kWeldTolerance),
            std::llround(position.z / kWeldTolerance)};
}

void Mesh::indexVertex(int index)
{
    spatialHash_[cellOf(vertices_[index].position)].push_back(index);
}

int Mesh::addVertex(const Vec3& position)
{
    vertices_.push_back(Vertex{position, -1, nextVertexId_++});
    const int index = static_cast<int>(vertices_.size()) - 1;
    indexVertex(index);
    return index;
}

int Mesh::addVertexWelded(const Vec3& position)
{
    const CellKey cell = cellOf(position);
    for (long long dx = -1; dx <= 1; ++dx) {
        for (long long dy = -1; dy <= 1; ++dy) {
            for (long long dz = -1; dz <= 1; ++dz) {
                const auto it =
                    spatialHash_.find({cell.x + dx, cell.y + dy, cell.z + dz});
                if (it == spatialHash_.end()) continue;
                for (int index : it->second) {
                    if (glm::distance(vertices_[index].position, position) <= kWeldTolerance)
                        return index;
                }
            }
        }
    }
    return addVertex(position);
}

// ---------------------------------------------------------------------------
// Faces
// ---------------------------------------------------------------------------

std::array<int, 2>& Mesh::slotFor(int from, int to)
{
    const auto key = std::minmax(from, to);
    const auto pair = std::make_pair(key.first, key.second);
    auto it = edgeSlots_.find(pair);
    if (it == edgeSlots_.end())
        it = edgeSlots_.emplace(pair, std::array<int, 2>{-1, -1}).first;
    return it->second;
}

int Mesh::addFace(const std::vector<int>& loop)
{
    const int count = static_cast<int>(loop.size());
    if (count < 3) return -1;

    const int vertexTotal = vertexCount();
    std::unordered_set<long long> directed;

    // Validate before mutating anything.
    for (int i = 0; i < count; ++i) {
        const int a = loop[i];
        const int b = loop[(i + 1) % count];
        if (a < 0 || b < 0 || a >= vertexTotal || b >= vertexTotal) return -1;
        if (a == b) return -1;
        if (!directed.insert(static_cast<long long>(a) * vertexTotal + b).second) return -1;

        const auto it = edgeSlots_.find({std::min(a, b), std::max(a, b)});
        if (it == edgeSlots_.end()) continue;
        if (it->second[a < b ? 0 : 1] != -1) return -1;  // an edge may not face this way twice
    }

    const int faceIndex = faceCount();
    faces_.push_back(Face{});
    faces_[faceIndex].id = nextFaceId_++;

    std::vector<int> loopHalfEdges;
    loopHalfEdges.reserve(count);

    for (int i = 0; i < count; ++i) {
        const int a = loop[i];
        const int b = loop[(i + 1) % count];

        const int halfEdge = halfEdgeCount();
        halfEdges_.push_back(HalfEdge{a, -1, -1, -1, faceIndex, -1});
        loopHalfEdges.push_back(halfEdge);

        std::array<int, 2>& slot = slotFor(a, b);
        slot[a < b ? 0 : 1] = halfEdge;
        if (vertices_[a].halfEdge == -1) vertices_[a].halfEdge = halfEdge;

        // Sticky geometry: if the neighbour already owns the opposite
        // direction, the two faces are now stitched along this edge.
        const int opposite = slot[a < b ? 1 : 0];
        if (opposite != -1) {
            halfEdges_[halfEdge].twin = opposite;
            halfEdges_[opposite].twin = halfEdge;
            // Both half-edges are the same undirected edge, so share its id.
            halfEdges_[halfEdge].edgeId = halfEdges_[opposite].edgeId;
        } else {
            halfEdges_[halfEdge].edgeId = nextEdgeId_++;
        }
    }

    for (int i = 0; i < count; ++i) {
        HalfEdge& edge = halfEdges_[loopHalfEdges[i]];
        edge.next = loopHalfEdges[(i + 1) % count];
        edge.prev = loopHalfEdges[(i + count - 1) % count];
    }

    Face& face = faces_[faceIndex];
    face.halfEdge = loopHalfEdges[0];
    face.normal = loopNormal(vertices_, loop);
    return faceIndex;
}

int Mesh::addFaceWelded(const std::vector<Vec3>& polygon)
{
    // Welding may append vertices before the face is validated. A refused face
    // must not leave those behind: they would inflate the vertex count, keep a
    // stale spatial-hash entry, and make an unchanged document look dirty.
    const std::size_t vertexMark = vertices_.size();

    std::vector<int> loop;
    loop.reserve(polygon.size());
    for (const Vec3& point : polygon) loop.push_back(addVertexWelded(point));

    std::vector<int> cleaned;
    cleaned.reserve(loop.size());
    for (int index : loop) {
        if (cleaned.empty() || cleaned.back() != index) cleaned.push_back(index);
    }
    while (cleaned.size() > 1 && cleaned.front() == cleaned.back()) cleaned.pop_back();

    const int face = cleaned.size() < 3 ? -1 : addFace(cleaned);
    if (face < 0 && vertices_.size() != vertexMark) {
        vertices_.resize(vertexMark);
        rebuildSpatialHash();
    }
    return face;
}

std::vector<int> Mesh::faceLoop(int face) const
{
    std::vector<int> loop;
    if (face < 0 || face >= faceCount()) return loop;

    const int start = faces_[face].halfEdge;
    if (start < 0) return loop;

    int halfEdge = start;
    do {
        loop.push_back(halfEdges_[halfEdge].origin);
        halfEdge = halfEdges_[halfEdge].next;
        if (halfEdge < 0) return {};
    } while (halfEdge != start && loop.size() <= halfEdges_.size());

    return loop;
}

Vec3 Mesh::faceCenter(int face) const
{
    const std::vector<int> loop = faceLoop(face);
    if (loop.empty()) return Vec3(0.0);
    Vec3 sum(0.0);
    for (int index : loop) sum += vertices_[index].position;
    return sum / static_cast<double>(loop.size());
}

Vec3 Mesh::faceNormal(int face) const
{
    if (face < 0 || face >= faceCount()) return Vec3(0.0, 0.0, 1.0);
    return faces_[face].normal;
}

void Mesh::setFaceColor(int face, const Vec3& color)
{
    if (face < 0 || face >= faceCount()) return;
    faceColors_[faces_[face].id] = color;
}

void Mesh::clearFaceColor(int face)
{
    if (face < 0 || face >= faceCount()) return;
    faceColors_.erase(faces_[face].id);
}

bool Mesh::hasFaceColor(int face) const
{
    if (face < 0 || face >= faceCount()) return false;
    return faceColors_.find(faces_[face].id) != faceColors_.end();
}

Vec3 Mesh::faceColor(int face) const
{
    if (face < 0 || face >= faceCount()) return Vec3(0.0);
    const auto it = faceColors_.find(faces_[face].id);
    return it == faceColors_.end() ? Vec3(0.0) : it->second;
}

void Mesh::bounds(Vec3& min, Vec3& max) const
{
    if (vertices_.empty()) {
        min = max = Vec3(0.0);
        return;
    }
    min = max = vertices_.front().position;
    for (const Vertex& vertex : vertices_) {
        min = glm::min(min, vertex.position);
        max = glm::max(max, vertex.position);
    }
}

// ---------------------------------------------------------------------------
// Heal: merge coplanar neighbours
// ---------------------------------------------------------------------------

std::vector<int> Mesh::boundaryLoopOf(const std::vector<int>& members) const
{
    const std::unordered_set<int> group(members.begin(), members.end());

    std::vector<int> boundary;
    for (int h = 0; h < halfEdgeCount(); ++h) {
        const HalfEdge& edge = halfEdges_[h];
        if (edge.face < 0 || group.count(edge.face) == 0) continue;
        if (edge.twin < 0) {
            boundary.push_back(h);
            continue;
        }
        if (group.count(halfEdges_[edge.twin].face) == 0) boundary.push_back(h);
    }
    if (boundary.empty()) return {};

    std::unordered_map<int, int> byOrigin;
    byOrigin.reserve(boundary.size());
    for (int h : boundary) byOrigin[halfEdges_[h].origin] = h;

    std::vector<int> loop;
    loop.reserve(boundary.size());

    int halfEdge = boundary.front();
    for (std::size_t guard = 0; guard <= boundary.size(); ++guard) {
        loop.push_back(halfEdges_[halfEdge].origin);

        const int next = halfEdges_[halfEdge].next;
        if (next < 0) return {};
        const int destination = halfEdges_[next].origin;

        const auto it = byOrigin.find(destination);
        if (it == byOrigin.end()) return {};
        halfEdge = it->second;

        if (halfEdge == boundary.front()) break;
    }

    // More than one boundary loop means the group has a hole; merging that is a
    // later problem, so refuse rather than produce a bad face.
    if (loop.size() != boundary.size()) return {};
    return loop;
}

int Mesh::mergeCoplanarFaces()
{
    const int total = faceCount();
    if (total < 2) return 0;

    std::vector<int> parent(total);
    std::iota(parent.begin(), parent.end(), 0);
    const auto findRoot = [&parent](int index) {
        while (parent[index] != index) {
            parent[index] = parent[parent[index]];
            index = parent[index];
        }
        return index;
    };

    for (int h = 0; h < halfEdgeCount(); ++h) {
        const HalfEdge& edge = halfEdges_[h];
        if (edge.twin < 0) continue;
        const int left = edge.face;
        const int right = halfEdges_[edge.twin].face;
        if (left < 0 || right < 0 || left == right) continue;
        if (glm::dot(faces_[left].normal, faces_[right].normal) < 1.0 - 1e-12) continue;

        const int a = findRoot(left);
        const int b = findRoot(right);
        if (a != b) parent[a] = b;
    }

    std::map<int, std::vector<int>> groups;
    for (int face = 0; face < total; ++face) groups[findRoot(face)].push_back(face);
    if (static_cast<int>(groups.size()) == total) return 0;

    std::vector<std::vector<int>> loops;
    std::vector<int> faceIds;
    loops.reserve(groups.size());
    faceIds.reserve(groups.size());
    for (const auto& entry : groups) {
        const std::vector<int>& members = entry.second;
        if (members.size() == 1) {
            loops.push_back(faceLoop(members.front()));
        } else {
            std::vector<int> loop = boundaryLoopOf(members);
            if (loop.size() < 3) return 0;
            loops.push_back(std::move(loop));
        }
        // The merged region inherits the first member's identity.
        faceIds.push_back(faces_[members.front()].id);
    }

    // Rebuild into a scratch mesh so a failure cannot leave this one corrupt.
    if (!rebuildFromLoops(loops, faceIds)) return 0;

    return total - static_cast<int>(groups.size());
}

// ---------------------------------------------------------------------------
// Splitting: writing into existing geometry
// ---------------------------------------------------------------------------

std::vector<std::vector<int>> Mesh::allLoops() const
{
    std::vector<std::vector<int>> loops;
    loops.reserve(faces_.size());
    for (int face = 0; face < faceCount(); ++face) loops.push_back(faceLoop(face));
    return loops;
}

bool Mesh::rebuildFromLoops(const std::vector<std::vector<int>>& loops,
                            const std::vector<int>& faceIds)
{
    if (loops.size() != faceIds.size()) return false;

    Mesh rebuilt;
    rebuilt.vertices_ = vertices_;
    for (Vertex& vertex : rebuilt.vertices_) vertex.halfEdge = -1;
    rebuilt.spatialHash_ = spatialHash_;
    rebuilt.nextVertexId_ = nextVertexId_;
    rebuilt.nextFaceId_ = nextFaceId_;
    rebuilt.nextEdgeId_ = nextEdgeId_;

    for (const std::vector<int>& loop : loops) {
        if (rebuilt.addFace(loop) < 0) return false;
    }

    // Faces keep the identity the caller assigned them, rather than the scratch
    // mesh's temporary numbering.
    for (std::size_t i = 0; i < rebuilt.faces_.size(); ++i) {
        rebuilt.faces_[i].id = faceIds[i];
        rebuilt.nextFaceId_ = std::max(rebuilt.nextFaceId_, faceIds[i] + 1);
    }

    // An edge that still runs between the same two vertices is the same edge; it
    // keeps its identity even though it was rebuilt. New edges have already been
    // given fresh ids above that cannot collide with the old ones.
    for (const auto& [pair, slot] : rebuilt.edgeSlots_) {
        const auto before = edgeSlots_.find(pair);
        if (before == edgeSlots_.end()) continue;

        int preserved = -1;
        for (int halfEdge : before->second) {
            if (halfEdge >= 0 && halfEdge < halfEdgeCount()) {
                preserved = halfEdges_[halfEdge].edgeId;
                break;
            }
        }
        if (preserved < 0) continue;

        for (int halfEdge : slot) {
            if (halfEdge >= 0) rebuilt.halfEdges_[halfEdge].edgeId = preserved;
        }
    }

    vertices_ = std::move(rebuilt.vertices_);
    halfEdges_ = std::move(rebuilt.halfEdges_);
    faces_ = std::move(rebuilt.faces_);
    edgeSlots_ = std::move(rebuilt.edgeSlots_);
    nextVertexId_ = rebuilt.nextVertexId_;
    nextFaceId_ = rebuilt.nextFaceId_;
    nextEdgeId_ = rebuilt.nextEdgeId_;
    pruneUnusedVertices();
    return true;
}

void Mesh::pruneUnusedVertices()
{
    std::vector<int> remap(vertices_.size(), -1);
    int kept = 0;
    for (std::size_t i = 0; i < vertices_.size(); ++i) {
        if (vertices_[i].halfEdge >= 0) remap[i] = kept++;
    }
    if (kept == static_cast<int>(vertices_.size())) return;

    std::vector<Vertex> vertices;
    vertices.reserve(static_cast<std::size_t>(kept));
    for (std::size_t i = 0; i < vertices_.size(); ++i) {
        if (remap[i] >= 0) vertices.push_back(vertices_[i]);
    }
    vertices_ = std::move(vertices);

    // Half-edges and edge slots address vertices by index; renumber both so the
    // vertices that survived keep the geometry they described.
    for (HalfEdge& halfEdge : halfEdges_) halfEdge.origin = remap[halfEdge.origin];

    std::map<std::pair<int, int>, std::array<int, 2>> slots;
    for (const auto& [pair, slot] : edgeSlots_) {
        slots.emplace(std::make_pair(remap[pair.first], remap[pair.second]), slot);
    }
    edgeSlots_ = std::move(slots);
    rebuildSpatialHash();
}

int Mesh::insertVertexOnEdge(int from, int to, const Vec3& position)
{
    if (from < 0 || to < 0 || from >= vertexCount() || to >= vertexCount()) return -1;

    // Snap to an endpoint rather than inventing a zero-length edge.
    if (glm::distance(vertices_[from].position, position) <= kWeldTolerance) return from;
    if (glm::distance(vertices_[to].position, position) <= kWeldTolerance) return to;

    std::vector<std::vector<int>> loops = allLoops();
    // Every face on the edge gets the new vertex, not just the first one found:
    // an edge of a solid is shared, and putting the vertex into only one of the
    // two loops leaves the other face spanning the old edge, so a later
    // splitFace finds no such corner in it.
    const auto placeholder = [&loops](int a, int b) {
        bool inserted = false;
        for (std::vector<int>& loop : loops) {
            const std::size_t count = loop.size();
            for (std::size_t i = 0; i < count; ++i) {
                const int x = loop[i];
                const int y = loop[(i + 1) % count];
                if ((x == a && y == b) || (x == b && y == a)) {
                    loop.insert(loop.begin() + static_cast<std::ptrdiff_t>(i) + 1, -1);
                    inserted = true;
                    break;
                }
            }
        }
        return inserted;
    };

    if (!placeholder(from, to)) return -1;

    const int vertex = addVertexWelded(position);
    for (std::vector<int>& loop : loops) {
        for (int& index : loop) {
            if (index == -1) index = vertex;
        }
    }

    std::vector<int> faceIds;
    faceIds.reserve(faces_.size());
    for (const Face& face : faces_) faceIds.push_back(face.id);

    if (!rebuildFromLoops(loops, faceIds)) return -1;
    return vertex;
}

int Mesh::splitEdge(int halfEdge, const Vec3& position)
{
    if (halfEdge < 0 || halfEdge >= halfEdgeCount()) return -1;

    const HalfEdge& edge = halfEdges_[halfEdge];
    if (edge.next < 0) return -1;

    const int from = edge.origin;
    const int to = halfEdges_[edge.next].origin;
    const Vec3 a = vertices_[from].position;
    const Vec3 b = vertices_[to].position;
    const Vec3 ab = b - a;
    const double lengthSquared = glm::dot(ab, ab);
    if (lengthSquared < kGeometryEpsilon) return -1;

    const double t = std::clamp(glm::dot(position - a, ab) / lengthSquared, 0.0, 1.0);
    return insertVertexOnEdge(from, to, a + ab * t);
}

bool Mesh::splitFace(int face, int vertexA, int vertexB)
{
    std::vector<int> loop = faceLoop(face);
    const int count = static_cast<int>(loop.size());
    if (count < 3 || vertexA == vertexB) return false;

    int indexA = -1;
    int indexB = -1;
    for (int i = 0; i < count; ++i) {
        if (loop[i] == vertexA) indexA = i;
        if (loop[i] == vertexB) indexB = i;
    }
    if (indexA < 0 || indexB < 0) return false;

    std::rotate(loop.begin(), loop.begin() + indexA, loop.end());
    indexB = (indexB - indexA + count) % count;
    if (indexB == 0 || indexB == count - 1) return false;  // adjacent corners

    std::vector<int> first(loop.begin(), loop.begin() + indexB + 1);
    std::vector<int> second(loop.begin() + indexB, loop.end());
    second.push_back(loop.front());
    if (first.size() < 3 || second.size() < 3) return false;

    std::vector<std::vector<int>> loops = allLoops();
    loops[face] = std::move(first);
    loops.push_back(std::move(second));

    // The first half inherits the original face's identity; the second half is
    // a new entity.
    std::vector<int> faceIds;
    faceIds.reserve(loops.size());
    for (const Face& faceEntry : faces_) faceIds.push_back(faceEntry.id);
    faceIds.push_back(nextFaceId_++);
    return rebuildFromLoops(loops, faceIds);
}

int Mesh::splitFaceByInnerLoop(int face, const std::vector<Vec3>& innerLoop)
{
    if (face < 0 || face >= faceCount()) return -1;

    const std::vector<int> outer = faceLoop(face);
    if (outer.size() < 3 || innerLoop.size() < 3) return -1;

    // Work in the face's own plane, the same 2D reduction the split and offset
    // paths use.
    const Vec3 normal = faces_[face].normal;
    const Vec3 origin = vertices_[outer.front()].position;
    const Vec3 helper = std::abs(normal.x) < 0.9 ? Vec3(1.0, 0.0, 0.0) : Vec3(0.0, 1.0, 0.0);
    const Vec3 u = glm::normalize(glm::cross(helper, normal));
    const Vec3 v = glm::cross(normal, u);
    const auto project = [&](const Vec3& point) {
        const Vec3 relative = point - origin;
        return glm::dvec2(glm::dot(relative, u), glm::dot(relative, v));
    };

    std::vector<glm::dvec2> outer2;
    outer2.reserve(outer.size());
    for (int vertex : outer) outer2.push_back(project(vertices_[vertex].position));

    // Drop duplicate corners (a welded loop can arrive with them) before
    // matching the two boundaries.
    std::vector<Vec3> cleaned;
    cleaned.reserve(innerLoop.size());
    for (const Vec3& point : innerLoop) {
        if (cleaned.empty() || glm::distance(cleaned.back(), point) > kWeldTolerance)
            cleaned.push_back(point);
    }
    while (cleaned.size() > 1 &&
           glm::distance(cleaned.front(), cleaned.back()) <= kWeldTolerance)
        cleaned.pop_back();
    if (cleaned.size() < 3) return -1;

    std::vector<glm::dvec2> inner2;
    inner2.reserve(cleaned.size());
    for (const Vec3& point : cleaned) {
        if (std::abs(glm::dot(point - origin, normal)) > 1e-7) return -1;
        inner2.push_back(project(point));
    }
    if (polygonArea2(inner2) < 0.0) {
        std::reverse(cleaned.begin(), cleaned.end());
        std::reverse(inner2.begin(), inner2.end());
    }

    // The inner boundary has to be strictly inside: touching the outer boundary
    // would need a split at the touch point, not a ring.
    for (std::size_t i = 0; i < inner2.size(); ++i) {
        if (!pointInPolygon2(outer2, inner2[i])) return -1;
        for (std::size_t j = 0; j < outer2.size(); ++j) {
            if (pointOnSegment2(outer2[j], outer2[(j + 1) % outer2.size()], inner2[i], 1e-9))
                return -1;
        }
    }
    for (std::size_t i = 0; i < inner2.size(); ++i) {
        for (std::size_t j = 0; j < outer2.size(); ++j) {
            if (segmentsTouch2(inner2[i], inner2[(i + 1) % inner2.size()], outer2[j],
                               outer2[(j + 1) % outer2.size()]))
                return -1;
        }
    }

    const int outerCount = static_cast<int>(outer2.size());
    const int innerCount = static_cast<int>(inner2.size());

    // A ring needs a bridge from the outer boundary to the inner one. Two
    // bridges split it into two simple faces, which the kernel can store without
    // holes. Try every pair of adjacent edges and take the first that produces
    // two valid simple polygons.
    const auto bridgeHitsLoop = [](const glm::dvec2& a, const glm::dvec2& b,
                                   const std::vector<glm::dvec2>& loop, int endpoint) {
        const int count = static_cast<int>(loop.size());
        for (int k = 0; k < count; ++k) {
            const int next = (k + 1) % count;
            if (!segmentsTouch2(a, b, loop[k], loop[next])) continue;
            if (k == endpoint || next == endpoint) continue;
            return true;
        }
        return false;
    };

    int bridgeOuterA = -1;
    int bridgeOuterB = -1;
    int bridgeInnerA = -1;
    int bridgeInnerB = -1;

    for (int oa = 0; oa < outerCount && bridgeOuterA < 0; ++oa) {
        const int ob = (oa + 1) % outerCount;
        for (int ia = 0; ia < innerCount; ++ia) {
            const int ib = (ia + 1) % innerCount;

            // Bridges oa-ia and ob-ib.
            if (segmentsTouch2(outer2[oa], inner2[ia], outer2[ob], inner2[ib])) continue;
            if (bridgeHitsLoop(outer2[oa], inner2[ia], outer2, oa)) continue;
            if (bridgeHitsLoop(outer2[oa], inner2[ia], inner2, ia)) continue;
            if (bridgeHitsLoop(outer2[ob], inner2[ib], outer2, ob)) continue;
            if (bridgeHitsLoop(outer2[ob], inner2[ib], inner2, ib)) continue;

            const std::vector<glm::dvec2> quad = {outer2[oa], outer2[ob], inner2[ib],
                                                   inner2[ia]};
            if (polygonArea2(quad) <= kGeometryEpsilon || !simplePolygon2(quad)) continue;

            std::vector<glm::dvec2> remainder;
            for (int k = ob;; k = (k + 1) % outerCount) {
                remainder.push_back(outer2[k]);
                if (k == oa) break;
            }
            remainder.push_back(inner2[ia]);
            for (int k = (ia - 1 + innerCount) % innerCount;; k = (k - 1 + innerCount) % innerCount) {
                remainder.push_back(inner2[k]);
                if (k == ib) break;
            }
            if (polygonArea2(remainder) <= kGeometryEpsilon || !simplePolygon2(remainder))
                continue;

            bridgeOuterA = oa;
            bridgeOuterB = ob;
            bridgeInnerA = ia;
            bridgeInnerB = ib;
            break;
        }
    }
    if (bridgeOuterA < 0) return -1;

    std::vector<int> inner;
    inner.reserve(cleaned.size());
    for (const Vec3& point : cleaned) {
        const int vertex = addVertexWelded(point);
        if (std::find(outer.begin(), outer.end(), vertex) != outer.end()) return -1;
        inner.push_back(vertex);
    }

    std::vector<int> quad = {outer[bridgeOuterA], outer[bridgeOuterB], inner[bridgeInnerB],
                             inner[bridgeInnerA]};

    std::vector<int> remainder;
    for (int k = bridgeOuterB;; k = (k + 1) % outerCount) {
        remainder.push_back(outer[k]);
        if (k == bridgeOuterA) break;
    }
    remainder.push_back(inner[bridgeInnerA]);
    for (int k = (bridgeInnerA - 1 + innerCount) % innerCount;;
         k = (k - 1 + innerCount) % innerCount) {
        remainder.push_back(inner[k]);
        if (k == bridgeInnerB) break;
    }

    std::vector<std::vector<int>> loops = allLoops();
    std::vector<int> faceIds;
    faceIds.reserve(faces_.size() + 2);
    for (const Face& existing : faces_) faceIds.push_back(existing.id);

    const int oldFaceCount = faceCount();
    loops[face] = std::move(quad);  // the outer face keeps its identity
    loops.push_back(std::move(remainder));
    loops.push_back(std::move(inner));
    faceIds.push_back(nextFaceId_++);
    faceIds.push_back(nextFaceId_++);

    if (!rebuildFromLoops(loops, faceIds)) return -1;
    return oldFaceCount + 1;  // the inner polygon is the last face
}

bool Mesh::removeFace(int face)
{
    if (face < 0 || face >= faceCount()) return false;

    std::vector<std::vector<int>> loops = allLoops();
    loops.erase(loops.begin() + face);

    std::vector<int> faceIds;
    faceIds.reserve(loops.size());
    for (int i = 0; i < faceCount(); ++i) {
        if (i != face) faceIds.push_back(faces_[i].id);
    }
    return rebuildFromLoops(loops, faceIds);
}

bool Mesh::eraseEdge(int halfEdge)
{
    if (halfEdge < 0 || halfEdge >= halfEdgeCount()) return false;

    const HalfEdge& edge = halfEdges_[halfEdge];
    const int faceA = edge.face;
    const int twin = edge.twin;
    const int faceB = twin >= 0 ? halfEdges_[twin].face : -1;
    if (faceA < 0 && faceB < 0) return false;

    std::vector<std::vector<int>> loops = allLoops();
    std::vector<int> faceIds;
    faceIds.reserve(faces_.size());
    for (const Face& entry : faces_) faceIds.push_back(entry.id);

    // A border edge holds one face on: erasing it removes that face with it.
    if (faceA == faceB) return false;  // a non-manifold edge has no defined seam

    if (faceA < 0 || faceB < 0) {
        const int only = faceA < 0 ? faceB : faceA;
        loops.erase(loops.begin() + only);
        faceIds.erase(faceIds.begin() + only);
        return rebuildFromLoops(loops, faceIds);
    }

    // Two faces meet here. If they lie in the same plane and face the same way
    // the edge was only a seam: they heal back into one face.
    const Vec3 normalA = faces_[faceA].normal;
    const Vec3 normalB = faces_[faceB].normal;
    bool coplanar = glm::dot(normalA, normalB) > 1.0 - 1e-9;
    if (coplanar) {
        const Vec3 originA = vertices_[loops[faceA].front()].position;
        const Vec3 originB = vertices_[loops[faceB].front()].position;
        coplanar = std::abs(glm::dot(normalA, originB - originA)) <= 1e-7;
    }

    if (coplanar) {
        const int a = edge.origin;
        const int b = halfEdges_[edge.next].origin;
        const std::vector<int>& loopA = loops[faceA];
        const std::vector<int>& loopB = loops[faceB];

        const auto findDirected = [](const std::vector<int>& loop, int from, int to) {
            const int count = static_cast<int>(loop.size());
            for (int i = 0; i < count; ++i) {
                if (loop[i] == from && loop[(i + 1) % count] == to) return i;
            }
            return -1;
        };

        // The seam runs a->b in one face and b->a in the other; walking each
        // loop away from the seam joins them into one boundary.
        const int i = findDirected(loopA, a, b);
        const int j = findDirected(loopB, b, a);
        if (i < 0 || j < 0) return false;

        const int countA = static_cast<int>(loopA.size());
        const int countB = static_cast<int>(loopB.size());
        std::vector<int> merged;
        merged.reserve(static_cast<std::size_t>(countA + countB - 2));
        for (int k = 0; k < countA; ++k) merged.push_back(loopA[(i + 1 + k) % countA]);
        for (int k = 1; k + 1 < countB; ++k) merged.push_back(loopB[(j + 1 + k) % countB]);
        if (merged.size() < 3) return false;

        // A vertex that only existed because the seam ended there should not
        // survive as a corner on a straight boundary. One that another face
        // still uses has to stay, or that face would lose a corner.
        const auto usedByAnotherFace = [&loops, faceA, faceB](int vertex) {
            for (std::size_t f = 0; f < loops.size(); ++f) {
                if (static_cast<int>(f) == faceA || static_cast<int>(f) == faceB) continue;
                if (std::find(loops[f].begin(), loops[f].end(), vertex) != loops[f].end())
                    return true;
            }
            return false;
        };

        std::vector<int> boundary;
        const int mergedCount = static_cast<int>(merged.size());
        boundary.reserve(merged.size());
        for (int k = 0; k < mergedCount; ++k) {
            const int previous = merged[(k + mergedCount - 1) % mergedCount];
            const int current = merged[k];
            const int next = merged[(k + 1) % mergedCount];
            const Vec3 in = vertices_[current].position - vertices_[previous].position;
            const Vec3 out = vertices_[next].position - vertices_[current].position;
            const double scale = glm::length(in) * glm::length(out);
            const bool straight = scale > kGeometryEpsilon &&
                                  glm::length(glm::cross(in, out)) / scale <= 1e-9 &&
                                  glm::dot(in, out) > 0.0;
            if (straight && !usedByAnotherFace(current)) continue;
            boundary.push_back(current);
        }
        if (boundary.size() < 3) return false;

        loops[faceA] = boundary;
        loops.erase(loops.begin() + faceB);
        faceIds.erase(faceIds.begin() + faceB);
        return rebuildFromLoops(loops, faceIds);
    }

    // A hard edge (the corner of a box) holds two surfaces at an angle. Erasing
    // it removes both faces, which is what SketchUp does and what leaves a clean
    // open shell behind instead of a face without a boundary.
    const int high = std::max(faceA, faceB);
    const int low = std::min(faceA, faceB);
    loops.erase(loops.begin() + high);
    loops.erase(loops.begin() + low);
    faceIds.erase(faceIds.begin() + high);
    faceIds.erase(faceIds.begin() + low);
    return rebuildFromLoops(loops, faceIds);
}

std::vector<Vec3> Mesh::offsetLoop(const std::vector<Vec3>& loop, double distance)
{
    const std::size_t count = loop.size();
    if (count < 3 || std::abs(distance) <= kGeometryEpsilon) return {};

    // Newell normal of the loop.
    Vec3 normal(0.0);
    for (std::size_t i = 0; i < count; ++i) {
        const Vec3& current = loop[i];
        const Vec3& next = loop[(i + 1) % count];
        normal.x += (current.y - next.y) * (current.z + next.z);
        normal.y += (current.z - next.z) * (current.x + next.x);
        normal.z += (current.x - next.x) * (current.y + next.y);
    }
    if (glm::length(normal) <= kGeometryEpsilon) return {};
    normal = glm::normalize(normal);

    // In-plane basis (u, v), with normal = u x v, so a CCW loop in this basis is
    // the same winding as the face.
    Vec3 u(0.0);
    for (std::size_t i = 0; i < count && glm::length(u) <= kGeometryEpsilon; ++i)
        u = loop[(i + 1) % count] - loop[i];
    if (glm::length(u) <= kGeometryEpsilon) return {};
    u = glm::normalize(u);
    const Vec3 v = glm::cross(normal, u);
    const Vec3 origin = loop.front();

    std::vector<glm::dvec2> points;
    points.reserve(count);
    for (const Vec3& point : loop) {
        const Vec3 relative = point - origin;
        points.emplace_back(glm::dot(relative, u), glm::dot(relative, v));
    }

    const auto signedArea = [](const std::vector<glm::dvec2>& polygon) {
        double total = 0.0;
        for (std::size_t i = 0; i < polygon.size(); ++i) {
            const glm::dvec2& a = polygon[i];
            const glm::dvec2& b = polygon[(i + 1) % polygon.size()];
            total += a.x * b.y - b.x * a.y;
        }
        return 0.5 * total;
    };
    if (signedArea(points) <= kGeometryEpsilon) return {};

    std::vector<glm::dvec2> directions(count);
    std::vector<glm::dvec2> shifted(count);
    for (std::size_t i = 0; i < count; ++i) {
        const glm::dvec2 edge = points[(i + 1) % count] - points[i];
        const double length = glm::length(edge);
        if (length <= kGeometryEpsilon) return {};
        directions[i] = edge / length;

        // Outward normal of a CCW edge is its right-hand normal.
        const glm::dvec2 outward(directions[i].y, -directions[i].x);
        shifted[i] = points[i] + outward * distance;
    }

    // Each corner is the intersection of the two offset edge lines that meet
    // there: a miter join.
    std::vector<glm::dvec2> result(count);
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t previous = (i + count - 1) % count;
        const double denominator = cross2(directions[previous], directions[i]);
        if (std::abs(denominator) <= 1e-12) {
            // Collinear edges: their offset lines coincide.
            result[i] = shifted[i];
            continue;
        }
        const double along =
            cross2(shifted[i] - shifted[previous], directions[i]) / denominator;
        result[i] = shifted[previous] + directions[previous] * along;
    }

    if (signedArea(result) <= kGeometryEpsilon) return {};

    // Refuse an offset past the middle of the polygon: every edge must still
    // point the way it did, otherwise the boundary has turned inside out (the
    // classic over-large inward offset, which can keep its winding).
    for (std::size_t i = 0; i < count; ++i) {
        const glm::dvec2 offsetEdge = result[(i + 1) % count] - result[i];
        if (glm::dot(offsetEdge, directions[i]) <= 1e-12) return {};
    }

    // Refuse an offset that folds through itself (typical of over-large inward
    // offsets on a concave boundary).
    const auto orientation = [](const glm::dvec2& a, const glm::dvec2& b, const glm::dvec2& c) {
        return cross2(b - a, c - a);
    };
    const auto onSegment = [&orientation](const glm::dvec2& a, const glm::dvec2& b,
                                          const glm::dvec2& point) {
        if (std::abs(orientation(a, b, point)) > 1e-12) return false;
        return point.x >= std::min(a.x, b.x) - 1e-12 && point.x <= std::max(a.x, b.x) + 1e-12 &&
               point.y >= std::min(a.y, b.y) - 1e-12 && point.y <= std::max(a.y, b.y) + 1e-12;
    };
    const auto segmentsCross = [&](const glm::dvec2& a, const glm::dvec2& b,
                                   const glm::dvec2& c, const glm::dvec2& d) {
        const double o1 = orientation(a, b, c);
        const double o2 = orientation(a, b, d);
        const double o3 = orientation(c, d, a);
        const double o4 = orientation(c, d, b);
        if (((o1 > 1e-12 && o2 < -1e-12) || (o1 < -1e-12 && o2 > 1e-12)) &&
            ((o3 > 1e-12 && o4 < -1e-12) || (o3 < -1e-12 && o4 > 1e-12)))
            return true;
        return onSegment(a, b, c) || onSegment(a, b, d) || onSegment(c, d, a) ||
               onSegment(c, d, b);
    };

    for (std::size_t i = 0; i < count; ++i) {
        for (std::size_t j = i + 1; j < count; ++j) {
            if (j == i + 1 || (i == 0 && j == count - 1)) continue;
            if (segmentsCross(result[i], result[(i + 1) % count], result[j],
                              result[(j + 1) % count]))
                return {};
        }
    }

    std::vector<Vec3> offsetPoints;
    offsetPoints.reserve(count);
    for (const glm::dvec2& point : result) offsetPoints.push_back(origin + u * point.x + v * point.y);
    return offsetPoints;
}

int Mesh::offsetFace(int face, double distance)
{
    if (face < 0 || face >= faceCount()) return -1;
    if (std::abs(distance) <= kGeometryEpsilon) return -1;

    const std::vector<int> loop = faceLoop(face);
    const int count = static_cast<int>(loop.size());
    if (count < 3) return -1;

    std::vector<Vec3> outer;
    outer.reserve(static_cast<std::size_t>(count));
    for (int vertex : loop) outer.push_back(vertices_[vertex].position);

    const std::vector<Vec3> offsetPositions = offsetLoop(outer, distance);
    if (offsetPositions.size() != outer.size()) return -1;

    std::vector<int> offset;
    offset.reserve(offsetPositions.size());
    for (const Vec3& position : offsetPositions) offset.push_back(addVertexWelded(position));

    // A collapsed offset welds the new boundary onto itself or onto the old
    // boundary; that is a refusal, not a new face.
    for (int vertex : offset) {
        if (std::find(loop.begin(), loop.end(), vertex) != loop.end()) return -1;
    }
    for (std::size_t i = 0; i < offset.size(); ++i) {
        for (std::size_t j = i + 1; j < offset.size(); ++j) {
            if (offset[i] == offset[j]) return -1;
        }
    }

    // The face always ends up on the smaller boundary: the original loop for an
    // outward offset, the new loop for an inward one. The ring tiles the space
    // between that inner boundary and the outer one, so the plane stays covered
    // exactly once.
    const bool outward = distance > 0.0;
    const std::vector<int>& inner = outward ? loop : offset;
    const std::vector<int>& outerLoop = outward ? offset : loop;

    std::vector<std::vector<int>> loops = allLoops();
    std::vector<int> faceIds;
    faceIds.reserve(faces_.size() + static_cast<std::size_t>(count));
    for (const Face& existing : faces_) faceIds.push_back(existing.id);

    // The face keeps the original id, whichever boundary it now sits on.
    loops[face] = inner;
    for (int i = 0; i < count; ++i) {
        const int j = (i + 1) % count;
        loops.push_back({inner[static_cast<std::size_t>(i)],
                         outerLoop[static_cast<std::size_t>(i)],
                         outerLoop[static_cast<std::size_t>(j)],
                         inner[static_cast<std::size_t>(j)]});
        faceIds.push_back(nextFaceId_++);
    }

    if (!rebuildFromLoops(loops, faceIds)) return -1;
    return face;
}

int Mesh::filletEdge(int halfEdge, double radius, int segments)
{
    if (halfEdge < 0 || halfEdge >= halfEdgeCount()) return -1;
    if (radius <= kGeometryEpsilon || segments < 1) return -1;

    const int hA = halfEdge;
    const int hB = halfEdges_[hA].twin;
    if (hB < 0) return -1;  // Border edge cannot be filleted

    const int faceA = halfEdges_[hA].face;
    const int faceB = halfEdges_[hB].face;
    if (faceA < 0 || faceB < 0 || faceA == faceB) return -1;

    const Vec3 normalA = faces_[faceA].normal;
    const Vec3 normalB = faces_[faceB].normal;
    const double normalDot = glm::dot(normalA, normalB);
    if (normalDot > 1.0 - 1e-7 || normalDot < -1.0 + 1e-7) return -1;  // Coplanar or back-to-back

    const int a = halfEdges_[hA].origin;
    const int b = halfEdges_[hB].origin;
    const Vec3 posA = vertices_[a].position;
    const Vec3 posB = vertices_[b].position;
    const Vec3 edgeVec = posB - posA;
    const double edgeLength = glm::length(edgeVec);
    if (edgeLength <= kGeometryEpsilon) return -1;
    const Vec3 E = edgeVec / edgeLength;

    // Check convexity: in Face A, the edge runs a -> b along +E.
    // The inward vector on Face A is TA = normalA x E.
    const Vec3 TA = glm::normalize(glm::cross(normalA, E));

    const Vec3 crossN = glm::cross(normalA, normalB);
    if (glm::dot(crossN, E) <= 1e-7) return -1;  // Not strictly convex

    const double cosPhi = std::clamp(normalDot, -1.0, 1.0);
    const double phi = std::acos(cosPhi);
    const double alpha = M_PI - phi;
    const double tanHalfAlpha = std::tan(alpha * 0.5);
    if (tanHalfAlpha <= 1e-9) return -1;

    const double d = radius / tanHalfAlpha;
    if (d <= kGeometryEpsilon) return -1;

    // In Face A: ... prevA -> a -> b -> nextB ...
    const int prevA = halfEdges_[halfEdges_[hA].prev].origin;
    const int hNextA = halfEdges_[hA].next;
    const int nextB = halfEdges_[halfEdges_[hNextA].next].origin;

    // In Face B: ... prevB -> b -> a -> nextA ...
    const int prevB = halfEdges_[halfEdges_[hB].prev].origin;
    const int hNextB = halfEdges_[hB].next;
    const int nextA = halfEdges_[halfEdges_[hNextB].next].origin;

    const double lenPrevA = glm::length(posA - vertices_[prevA].position);
    const double lenNextB = glm::length(vertices_[nextB].position - posB);
    const double lenPrevB = glm::length(posB - vertices_[prevB].position);
    const double lenNextA = glm::length(vertices_[nextA].position - posA);

    if (d >= lenPrevA - 1e-7 || d >= lenNextB - 1e-7 ||
        d >= lenPrevB - 1e-7 || d >= lenNextA - 1e-7) {
        return -1;  // Radius too large for adjacent edges
    }

    std::vector<std::vector<int>> loops = allLoops();

    // Check end cap faces at vertex b and vertex a.
    int endCapB = -1;
    bool endCapBForward = false;
    for (int f = 0; f < faceCount(); ++f) {
        if (f == faceA || f == faceB) continue;
        const std::vector<int>& loop = loops[f];
        auto it = std::find(loop.begin(), loop.end(), b);
        if (it != loop.end()) {
            const int idx = static_cast<int>(it - loop.begin());
            const int count = static_cast<int>(loop.size());
            const int p = loop[(idx - 1 + count) % count];
            const int s = loop[(idx + 1) % count];
            if (p == nextB && s == prevB) {
                if (endCapB >= 0) return -1;
                endCapB = f;
                endCapBForward = true;
            } else if (p == prevB && s == nextB) {
                if (endCapB >= 0) return -1;
                endCapB = f;
                endCapBForward = false;
            } else {
                return -1;  // Unsupported corner topology at b
            }
        }
    }

    int endCapA = -1;
    bool endCapAForward = false;
    for (int f = 0; f < faceCount(); ++f) {
        if (f == faceA || f == faceB) continue;
        const std::vector<int>& loop = loops[f];
        auto it = std::find(loop.begin(), loop.end(), a);
        if (it != loop.end()) {
            const int idx = static_cast<int>(it - loop.begin());
            const int count = static_cast<int>(loop.size());
            const int p = loop[(idx - 1 + count) % count];
            const int s = loop[(idx + 1) % count];
            if (p == prevA && s == nextA) {
                if (endCapA >= 0) return -1;
                endCapA = f;
                endCapAForward = true;
            } else if (p == nextA && s == prevA) {
                if (endCapA >= 0) return -1;
                endCapA = f;
                endCapAForward = false;
            } else {
                return -1;  // Unsupported corner topology at a
            }
        }
    }

    // Compute arc points at a and b.
    const Vec3 PA0 = posA + d * TA;
    const Vec3 C0 = PA0 - radius * normalA;
    const Vec3 N_perp = glm::normalize(normalB - normalA * normalDot);

    std::vector<int> v0(segments + 1);
    std::vector<int> v1(segments + 1);

    for (int k = 0; k <= segments; ++k) {
        const double t = static_cast<double>(k) / segments;
        const double theta = t * phi;
        const Vec3 n_t = normalA * std::cos(theta) + N_perp * std::sin(theta);
        const Vec3 ptA = C0 + radius * n_t;
        const Vec3 ptB = ptA + edgeVec;
        v0[k] = addVertexWelded(ptA);
        v1[k] = addVertexWelded(ptB);
    }

    // Helper to replace a directed edge in a loop
    auto replaceDirectedEdge = [](std::vector<int>& loop, int from, int to, int newFrom, int newTo) {
        const int count = static_cast<int>(loop.size());
        for (int i = 0; i < count; ++i) {
            if (loop[i] == from && loop[(i + 1) % count] == to) {
                loop[i] = newFrom;
                loop[(i + 1) % count] = newTo;
                return true;
            }
        }
        return false;
    };

    // Helper to replace a single vertex with a sequence
    auto replaceVertexWithSequence = [](std::vector<int>& loop, int vertex, const std::vector<int>& seq) {
        auto it = std::find(loop.begin(), loop.end(), vertex);
        if (it == loop.end()) return false;
        const auto idx = it - loop.begin();
        loop.erase(it);
        loop.insert(loop.begin() + idx, seq.begin(), seq.end());
        return true;
    };

    if (!replaceDirectedEdge(loops[faceA], a, b, v0[0], v1[0])) return -1;
    if (!replaceDirectedEdge(loops[faceB], b, a, v1[segments], v0[segments])) return -1;

    if (endCapB >= 0) {
        std::vector<int> seq = v1;
        if (!endCapBForward) std::reverse(seq.begin(), seq.end());
        if (!replaceVertexWithSequence(loops[endCapB], b, seq)) return -1;
    }

    if (endCapA >= 0) {
        std::vector<int> seq = v0;
        if (!endCapAForward) std::reverse(seq.begin(), seq.end());
        if (!replaceVertexWithSequence(loops[endCapA], a, seq)) return -1;
    }

    std::vector<int> faceIds;
    faceIds.reserve(faces_.size() + static_cast<std::size_t>(segments));
    for (const Face& existing : faces_) faceIds.push_back(existing.id);

    const int firstFilletFace = faceCount();
    for (int k = 0; k < segments; ++k) {
        loops.push_back({v0[k], v0[k + 1], v1[k + 1], v1[k]});
        faceIds.push_back(nextFaceId_++);
    }

    if (!rebuildFromLoops(loops, faceIds)) return -1;

    if (hasFaceColor(faceA)) {
        const Vec3 color = faceColor(faceA);
        for (int f = firstFilletFace; f < faceCount(); ++f) setFaceColor(f, color);
    }

    return firstFilletFace;
}

int Mesh::extrudeFace(int face, double distance, bool asNew)
{
    if (face < 0 || face >= faceCount()) return -1;
    if (std::abs(distance) <= kGeometryEpsilon) return -1;

    const std::vector<int> loop = faceLoop(face);
    const int count = static_cast<int>(loop.size());
    if (count < 3) return -1;

    int stitched = 0;
    int border = 0;
    for (int i = 0; i < count; ++i) {
        const int a = loop[i];
        const int b = loop[(i + 1) % count];
        const auto it = edgeSlots_.find(std::minmax(a, b));
        if (it == edgeSlots_.end()) continue;
        const int halfEdge = it->second[a < b ? 0 : 1];
        if (halfEdge < 0 || halfEdges_[halfEdge].twin < 0)
            ++border;
        else
            ++stitched;
    }

    // A face that already touches another one is part of a surface: push/pull
    // moves it and lets the neighbours stretch. Building a second set of walls
    // would put three faces on the stitched edges — and would leave the old
    // walls behind as a shell inside the new one.
    if (stitched > 0) {
        // A neighbour can follow a push when it only stretches: a wall gets
        // taller but keeps its plane. When the push would tilt it — half of a
        // divided top pulls the other half into a ramp — the move is not what
        // the user asked for, so a new volume is built on the face instead. A
        // neighbour that would turn over means the push is trying to pass
        // through the solid, which stays refused.
        const Vec3 delta = faces_[face].normal * distance;
        // Detached volumes deliberately keep a private copy of their base
        // vertices, so a side face has at least one border edge even though its
        // other edges are stitched to the new volume. Moving that face would
        // pull its private base edge away from the floor. Stand another volume
        // on it instead, leaving the existing figure closed.
        if (asNew || border > 0) return extrudeFaceDetached(face, distance);

        switch (neighbourEffect(*this, loop, delta)) {
            case NeighbourEffect::Flip: return -1;
            case NeighbourEffect::Tilt: return extrudeFaceDetached(face, distance);
            case NeighbourEffect::None: break;
        }
        return moveFaceAlongNormal(face, distance) ? face : -1;
    }

    const Vec3 normal = faces_[face].normal;
    const int originalFaces = faceCount();
    const bool forward = distance > 0.0;

    std::vector<int> offset(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i)
        offset[i] = addVertexWelded(vertices_[loop[i]].position + normal * distance);

    // Two caps: the low one faces against the normal, the high one along it. The
    // source face stays in place as the low cap, so pulling a rectangle off the
    // ground leaves a closed box behind instead of an open-bottomed shell.
    const std::vector<int>& lowOriginal = forward ? loop : offset;
    const std::vector<int>& highOriginal = forward ? offset : loop;

    std::vector<int> lowFace(lowOriginal);
    std::reverse(lowFace.begin(), lowFace.end());

    std::vector<std::vector<int>> walls;
    walls.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
        const int j = (i + 1) % count;
        walls.push_back({lowOriginal[i], lowOriginal[j], highOriginal[j], highOriginal[i]});
    }

    std::vector<std::vector<int>> loops = allLoops();
    loops[face] = lowFace;
    for (const std::vector<int>& wall : walls) loops.push_back(wall);
    loops.push_back(highOriginal);

    // The source face keeps its identity as the low cap; the walls and the far
    // cap are new entities.
    std::vector<int> faceIds;
    faceIds.reserve(loops.size());
    for (const Face& faceEntry : faces_) faceIds.push_back(faceEntry.id);
    for (int i = 0; i < count + 1; ++i) faceIds.push_back(nextFaceId_++);

    if (!rebuildFromLoops(loops, faceIds)) return -1;
    return originalFaces + count;  // the cap at the far end
}

int Mesh::extrudeFaceDetached(int face, double distance)
{
    if (face < 0 || face >= faceCount()) return -1;
    if (std::abs(distance) <= kGeometryEpsilon) return -1;

    const std::vector<int> loop = faceLoop(face);
    const int count = static_cast<int>(loop.size());
    if (count < 3) return -1;

    const Vec3 normal = faces_[face].normal;
    const bool forward = distance > 0.0;
    const Vec3 delta = normal * distance;

    // A detached volume owns fresh vertices because its source face may already
    // have two neighbours on an edge. That is safe while the volume grows away
    // from the solid, but an inward push on a split side can sweep one of its
    // boundary walls across a coplanar neighbour (the bottom or top face of a
    // box). Adding that wall would create two independent faces in the same
    // plane, which renders as z-fighting and looks like the neighbour vanished.
    // Refuse the edit until the adjacent face can be split and stitched as part
    // of a real attached extrusion.
    const auto pointStrictlyInsideFace = [this](int candidateFace, const Vec3& point) {
        const std::vector<int> candidateLoop = faceLoop(candidateFace);
        if (candidateLoop.size() < 3) return false;

        const Vec3 candidateNormal = faces_[candidateFace].normal;
        const Vec3 origin = vertices_[candidateLoop.front()].position;
        if (std::abs(glm::dot(point - origin, candidateNormal)) > 1e-7) return false;

        const Vec3 helper = std::abs(candidateNormal.x) < 0.9 ? Vec3(1.0, 0.0, 0.0)
                                                               : Vec3(0.0, 1.0, 0.0);
        const Vec3 u = glm::normalize(glm::cross(helper, candidateNormal));
        const Vec3 v = glm::cross(candidateNormal, u);
        const Vec3 relative = point - origin;
        const glm::dvec2 query(glm::dot(relative, u), glm::dot(relative, v));

        bool inside = false;
        for (std::size_t i = 0; i < candidateLoop.size(); ++i) {
            const Vec3& a3 = vertices_[candidateLoop[i]].position;
            const Vec3& b3 = vertices_[candidateLoop[(i + 1) % candidateLoop.size()]].position;
            const Vec3 aRelative = a3 - origin;
            const Vec3 bRelative = b3 - origin;
            const glm::dvec2 a(glm::dot(aRelative, u), glm::dot(aRelative, v));
            const glm::dvec2 b(glm::dot(bRelative, u), glm::dot(bRelative, v));
            const glm::dvec2 edge = b - a;
            const glm::dvec2 toQuery = query - a;
            const double edgeLengthSquared = glm::dot(edge, edge);
            const double cross = edge.x * toQuery.y - edge.y * toQuery.x;
            if (std::abs(cross) <= 1e-9 && edgeLengthSquared > kGeometryEpsilon) {
                const double along = glm::dot(toQuery, edge) / edgeLengthSquared;
                if (along >= 0.0 && along <= 1.0) return false;  // shared boundary only
            }

            if ((a.y > query.y) != (b.y > query.y)) {
                const double crossing = (b.x - a.x) * (query.y - a.y) / (b.y - a.y) + a.x;
                if (query.x < crossing) inside = !inside;
            }
        }
        return inside;
    };

    const auto wallSweepsIntoNeighbour = [&](int from, int to) {
        const auto slot = edgeSlots_.find(std::minmax(from, to));
        if (slot == edgeSlots_.end()) return false;

        const int halfEdge = slot->second[from < to ? 0 : 1];
        if (halfEdge < 0 || halfEdges_[halfEdge].twin < 0) return false;
        const int neighbour = halfEdges_[halfEdges_[halfEdge].twin].face;
        if (neighbour < 0 || neighbour == face) return false;

        const Vec3 edge = vertices_[to].position - vertices_[from].position;
        const Vec3 wallNormal = glm::cross(edge, delta);
        const double wallLength = glm::length(wallNormal);
        if (wallLength <= kGeometryEpsilon) return false;

        const Vec3 neighbourNormal = faces_[neighbour].normal;
        const double alignment = std::abs(glm::dot(wallNormal / wallLength, neighbourNormal));
        if (alignment < 1.0 - 1e-9) return false;

        const Vec3 sourceMidpoint =
            0.5 * (vertices_[from].position + vertices_[to].position);
        // Sampling along the swept edge catches both the normal-sized push and
        // a longer push that enters and then exits the neighbouring polygon.
        for (const double fraction : {0.25, 0.5, 0.75, 1.0}) {
            if (pointStrictlyInsideFace(neighbour, sourceMidpoint + delta * fraction)) return true;
        }
        return false;
    };

    for (int i = 0; i < count; ++i) {
        if (wallSweepsIntoNeighbour(loop[i], loop[(i + 1) % count])) return -1;
    }

    // The new volume gets its own boundary vertices, sitting exactly on the
    // face's boundary. Reusing the face's vertices would put a third face on
    // every edge of the surface and break the half-edge structure.
    std::vector<int> base(static_cast<std::size_t>(count));
    std::vector<int> top(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
        base[i] = addVertex(vertices_[loop[i]].position);
        top[i] = addVertex(vertices_[loop[i]].position + normal * distance);
    }

    // Walls wind outward in both directions: `low` is the end the volume grows
    // from and `high` is where it ends, whichever way the face points.
    const auto low = [&](int i) { return forward ? base[i] : top[i]; };
    const auto high = [&](int i) { return forward ? top[i] : base[i]; };

    std::vector<std::vector<int>> loops = allLoops();
    std::vector<int> faceIds;
    faceIds.reserve(faces_.size() + static_cast<std::size_t>(count) + 1);
    for (const Face& entry : faces_) faceIds.push_back(entry.id);

    const int originalFaces = faceCount();
    for (int i = 0; i < count; ++i) {
        const int j = (i + 1) % count;
        loops.push_back({low(i), low(j), high(j), high(i)});
        faceIds.push_back(nextFaceId_++);
    }

    // The cap sits at the far end and faces along the movement.
    std::vector<int> cap(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) cap[i] = top[i];
    if (!forward) std::reverse(cap.begin(), cap.end());
    loops.push_back(std::move(cap));
    faceIds.push_back(nextFaceId_++);

    if (!rebuildFromLoops(loops, faceIds)) return -1;
    return originalFaces + count;  // the cap is the last face
}

bool Mesh::moveFaceAlongNormal(int face, double distance)
{
    if (face < 0 || face >= faceCount()) return false;
    return moveFaces({face}, faces_[face].normal * distance);
}

bool Mesh::moveFaces(const std::vector<int>& faces, const Vec3& delta)
{
    std::vector<int> moved;
    for (int face : faces) {
        if (face < 0 || face >= faceCount()) return false;
        for (int index : faceLoop(face)) {
            if (std::find(moved.begin(), moved.end(), index) == moved.end()) moved.push_back(index);
        }
    }
    return moveVertices(moved, delta);
}

bool Mesh::moveVertices(const std::vector<int>& vertices, const Vec3& delta)
{
    if (vertices.empty() || glm::length(delta) <= kGeometryEpsilon) return false;

    std::vector<int> moved;
    moved.reserve(vertices.size());
    for (int index : vertices) {
        if (index < 0 || index >= vertexCount()) return false;
        if (std::find(moved.begin(), moved.end(), index) == moved.end()) moved.push_back(index);
    }
    if (moved.empty()) return false;

    std::vector<Vec3> targets;
    targets.reserve(moved.size());
    for (int index : moved) targets.push_back(vertices_[index].position + delta);
    return applyVertexTargets(moved, targets);
}

bool Mesh::rotateVertices(const std::vector<int>& vertices, const Vec3& pivot, const Vec3& axis,
                          double angle)
{
    const double axisLength = glm::length(axis);
    if (vertices.empty() || !std::isfinite(angle) ||
        std::abs(angle) <= kGeometryEpsilon || axisLength <= kGeometryEpsilon)
        return false;
    const Vec3 normal = axis / axisLength;

    std::vector<int> moved;
    std::vector<Vec3> targets;
    moved.reserve(vertices.size());
    targets.reserve(vertices.size());
    const double cosine = std::cos(angle);
    const double sine = std::sin(angle);

    for (int index : vertices) {
        if (index < 0 || index >= vertexCount()) return false;
        if (std::find(moved.begin(), moved.end(), index) != moved.end()) continue;

        // Rodrigues' rotation formula, so any axis works, not just Z.
        const Vec3 relative = vertices_[index].position - pivot;
        const Vec3 rotated = relative * cosine + glm::cross(normal, relative) * sine +
                             normal * (glm::dot(normal, relative) * (1.0 - cosine));
        moved.push_back(index);
        targets.push_back(pivot + rotated);
    }
    return applyVertexTargets(moved, targets);
}

bool Mesh::scaleVertices(const std::vector<int>& vertices, const Vec3& pivot, double factor)
{
    return scaleVertices(vertices, pivot, Vec3(factor));
}

bool Mesh::scaleVertices(const std::vector<int>& vertices, const Vec3& pivot,
                         const Vec3& factors)
{
    if (vertices.empty()) return false;
    for (int axis = 0; axis < 3; ++axis) {
        if (!std::isfinite(factors[axis]) || factors[axis] <= kGeometryEpsilon) return false;
    }

    std::vector<int> moved;
    std::vector<Vec3> targets;
    moved.reserve(vertices.size());
    targets.reserve(vertices.size());

    for (int index : vertices) {
        if (index < 0 || index >= vertexCount()) return false;
        if (std::find(moved.begin(), moved.end(), index) != moved.end()) continue;
        moved.push_back(index);
        targets.push_back(pivot + (vertices_[index].position - pivot) * factors);
    }
    return applyVertexTargets(moved, targets);
}

bool Mesh::applyVertexTargets(const std::vector<int>& vertices, const std::vector<Vec3>& targets)
{
    if (vertices.empty() || vertices.size() != targets.size()) return false;

    std::vector<int> moved;
    moved.reserve(vertices.size());
    for (int index : vertices) {
        if (index < 0 || index >= vertexCount()) return false;
        if (std::find(moved.begin(), moved.end(), index) != moved.end()) continue;
        moved.push_back(index);
    }
    if (moved.empty()) return false;

    std::vector<Vec3> before;
    before.reserve(vertices.size());
    bool anyMoved = false;
    for (std::size_t i = 0; i < vertices.size(); ++i) {
        before.push_back(vertices_[vertices[i]].position);
        if (glm::distance(before.back(), targets[i]) > kGeometryEpsilon) anyMoved = true;
    }
    // An operation that does not move anything is not an edit. Refusing it here
    // keeps an identity scale (or a zero-effect rotation) from recording an
    // undo step and bumping the revision, which would mark a saved document as
    // modified for nothing.
    if (!anyMoved) return false;

    std::vector<Vec3> normalsBefore(static_cast<std::size_t>(faceCount()));
    for (int f = 0; f < faceCount(); ++f) normalsBefore[f] = faces_[f].normal;

    // Faces that keep at least one vertex in place are dragged along by the
    // edit; if one of those ends up facing backwards (or collapses to nothing),
    // the move would turn the surface inside out.
    std::vector<char> movedFlag(static_cast<std::size_t>(vertexCount()), 0);
    for (int index : moved) movedFlag[index] = 1;

    for (std::size_t i = 0; i < vertices.size(); ++i) vertices_[vertices[i]].position = targets[i];

    const auto recomputeNormals = [this] {
        for (int f = 0; f < faceCount(); ++f) faces_[f].normal = loopNormal(vertices_, faceLoop(f));
    };
    recomputeNormals();

    // Neighbours are dragged along by the shared vertices, and a face that is no
    // longer planar means this push would have to create new geometry instead.
    const auto rollback = [this, &vertices, &before, &recomputeNormals] {
        for (std::size_t i = 0; i < vertices.size(); ++i) vertices_[vertices[i]].position = before[i];
        recomputeNormals();
        rebuildSpatialHash();
    };

    for (int f = 0; f < faceCount(); ++f) {
        const std::vector<int> other = faceLoop(f);
        if (other.size() < 3) {
            rollback();
            return false;
        }
        const Vec3 normal = faces_[f].normal;
        const Vec3 origin = vertices_[other.front()].position;
        for (int index : other) {
            if (std::abs(glm::dot(vertices_[index].position - origin, normal)) > 1e-6) {
                rollback();
                return false;
            }
        }
    }

    // A partly moved face must not flip over. Pushing a box top past the bottom
    // used to turn the walls inside out while every face stayed planar, so the
    // planarity guard alone was not enough.
    for (int f = 0; f < faceCount(); ++f) {
        const std::vector<int> loop = faceLoop(f);
        const bool fullyMoved =
            std::all_of(loop.begin(), loop.end(), [&movedFlag](int index) {
                return movedFlag[static_cast<std::size_t>(index)] != 0;
            });
        if (fullyMoved) continue;

        const double beforeLength = glm::length(normalsBefore[f]);
        const double afterLength = glm::length(faces_[f].normal);
        if (beforeLength <= kGeometryEpsilon || afterLength <= kGeometryEpsilon) {
            rollback();
            return false;
        }
        if (glm::dot(normalsBefore[f] / beforeLength, faces_[f].normal / afterLength) <= 1e-6) {
            rollback();
            return false;
        }
    }

    rebuildSpatialHash();
    return true;
}

void Mesh::rebuildSpatialHash()
{
    spatialHash_.clear();
    for (int index = 0; index < vertexCount(); ++index) indexVertex(index);
}

void Mesh::clear()
{
    vertices_.clear();
    halfEdges_.clear();
    faces_.clear();
    edgeSlots_.clear();
    spatialHash_.clear();
    faceColors_.clear();
    nextVertexId_ = 0;
    nextEdgeId_ = 0;
    nextFaceId_ = 0;
}

int Mesh::faceId(int face) const
{
    return face >= 0 && face < faceCount() ? faces_[face].id : -1;
}

int Mesh::vertexId(int vertex) const
{
    return vertex >= 0 && vertex < vertexCount() ? vertices_[vertex].id : -1;
}

int Mesh::edgeId(int halfEdge) const
{
    return halfEdge >= 0 && halfEdge < halfEdgeCount() ? halfEdges_[halfEdge].edgeId : -1;
}

int Mesh::faceIndexById(int id) const
{
    if (id < 0) return -1;
    for (int face = 0; face < faceCount(); ++face) {
        if (faces_[face].id == id) return face;
    }
    return -1;
}

int Mesh::vertexIndexById(int id) const
{
    if (id < 0) return -1;
    for (int vertex = 0; vertex < vertexCount(); ++vertex) {
        if (vertices_[vertex].id == id) return vertex;
    }
    return -1;
}

int Mesh::halfEdgeByEdgeId(int id) const
{
    if (id < 0) return -1;
    int representative = -1;
    for (int h = 0; h < halfEdgeCount(); ++h) {
        if (halfEdges_[h].edgeId != id) continue;
        // Prefer the half-edge the pickers return (the larger of the twins).
        if (representative < 0 || h > representative) representative = h;
    }
    return representative;
}

// ---------------------------------------------------------------------------
// Validation
// ---------------------------------------------------------------------------

bool Mesh::validate(std::string* error) const
{
    const auto report = [error](const std::string& message) {
        if (error) *error = message;
        return false;
    };

    for (int h = 0; h < halfEdgeCount(); ++h) {
        const HalfEdge& edge = halfEdges_[h];
        if (edge.origin < 0 || edge.origin >= vertexCount())
            return report("half-edge " + std::to_string(h) + " has a bad origin");
        if (edge.face < 0 || edge.face >= faceCount())
            return report("half-edge " + std::to_string(h) + " has a bad face");
        if (edge.next < 0 || edge.next >= halfEdgeCount())
            return report("half-edge " + std::to_string(h) + " has a bad next");
        if (edge.prev < 0 || edge.prev >= halfEdgeCount())
            return report("half-edge " + std::to_string(h) + " has a bad prev");
        if (halfEdges_[edge.next].prev != h)
            return report("half-edge " + std::to_string(h) + " next/prev disagree");
        if (halfEdges_[edge.prev].next != h)
            return report("half-edge " + std::to_string(h) + " prev/next disagree");
        if (edge.twin >= 0) {
            if (edge.twin >= halfEdgeCount())
                return report("half-edge " + std::to_string(h) + " has a bad twin");
            const HalfEdge& twin = halfEdges_[edge.twin];
            if (twin.twin != h) return report("half-edge " + std::to_string(h) + " twin is not mutual");
            if (twin.origin == edge.origin) return report("half-edge " + std::to_string(h) + " twins share an origin");
        }
    }

    for (int f = 0; f < faceCount(); ++f) {
        const int start = faces_[f].halfEdge;
        if (start < 0 || start >= halfEdgeCount())
            return report("face " + std::to_string(f) + " has a bad half-edge");

        int halfEdge = start;
        int edges = 0;
        do {
            if (halfEdges_[halfEdge].face != f)
                return report("face " + std::to_string(f) + " has a foreign half-edge");
            halfEdge = halfEdges_[halfEdge].next;
            if (++edges > halfEdgeCount())
                return report("face " + std::to_string(f) + " loop does not close");
        } while (halfEdge != start);

        if (edges < 3) return report("face " + std::to_string(f) + " has fewer than 3 edges");
    }

    return true;
}

}  // namespace wb
