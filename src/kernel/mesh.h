#pragma once

#include <array>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "types.h"

namespace wb {

/// A vertex on the surface. `halfEdge` is any outgoing half-edge, used to walk
/// the one-ring around this vertex.
struct Vertex {
    Vec3 position{0.0};
    int halfEdge = -1;
};

/// A directed edge. Every undirected edge has two half-edges once both of its
/// faces exist; solid boundaries and open meshes leave `twin` at -1.
struct HalfEdge {
    int origin = -1;  // vertex this half-edge leaves from
    int twin = -1;
    int next = -1;
    int prev = -1;
    int face = -1;
};

/// A planar polygon. `normal` is derived from the loop winding (right-hand
/// rule), so CCW when seen from the outside.
struct Face {
    int halfEdge = -1;
    Vec3 normal{0.0, 0.0, 1.0};
};

/// Half-edge mesh. This is the "sticky geometry" store: faces share edges and
/// vertices rather than owning private copies, so drawing against an existing
/// edge automatically stitches onto it.
class Mesh {
public:
    int addVertex(const Vec3& position);

    /// Returns an existing vertex within `kWeldTolerance`, or adds a new one.
    /// This is what makes geometry stick together when the user draws on it.
    int addVertexWelded(const Vec3& position);

    /// Adds a planar face from vertex indices, linking shared edges. Returns -1
    /// when the loop is degenerate, or when it would put a third face on an
    /// edge (non-manifold), or when it reuses an edge in the same direction.
    int addFace(const std::vector<int>& loop);

    /// Welds the polygon's corners to existing vertices, then adds the face.
    int addFaceWelded(const std::vector<Vec3>& polygon);

    /// Merges adjacent coplanar faces, removing the edges between them: the
    /// heal step after an edit. Returns the number of merges performed.
    int mergeCoplanarFaces();

    void clear();

    int vertexCount() const { return static_cast<int>(vertices_.size()); }
    int edgeCount() const { return static_cast<int>(edgeSlots_.size()); }
    int faceCount() const { return static_cast<int>(faces_.size()); }
    int halfEdgeCount() const { return static_cast<int>(halfEdges_.size()); }

    const std::vector<Vertex>& vertices() const { return vertices_; }
    const std::vector<HalfEdge>& halfEdges() const { return halfEdges_; }
    const std::vector<Face>& faces() const { return faces_; }

    /// Vertex loop of a face, in winding order.
    std::vector<int> faceLoop(int face) const;
    Vec3 faceCenter(int face) const;
    Vec3 faceNormal(int face) const;

    void bounds(Vec3& min, Vec3& max) const;

    /// Checks the structural invariants. Returns false and fills `error` when
    /// the mesh is corrupt. Used by the tests after every operation.
    bool validate(std::string* error = nullptr) const;

private:
    struct CellKey {
        long long x = 0;
        long long y = 0;
        long long z = 0;
        bool operator==(const CellKey& other) const
        {
            return x == other.x && y == other.y && z == other.z;
        }
    };

    struct CellKeyHash {
        std::size_t operator()(const CellKey& key) const
        {
            const auto h1 = std::hash<long long>{}(key.x);
            const auto h2 = std::hash<long long>{}(key.y);
            const auto h3 = std::hash<long long>{}(key.z);
            return h1 ^ (h2 << 1) ^ (h3 << 2);
        }
    };

    CellKey cellOf(const Vec3& position) const;
    void indexVertex(int index);

    /// Slot 0 holds the half-edge running low -> high, slot 1 high -> low.
    std::array<int, 2>& slotFor(int from, int to);

    /// Boundary loop of a group of faces that are being merged.
    std::vector<int> boundaryLoopOf(const std::vector<int>& members) const;

    std::vector<Vertex> vertices_;
    std::vector<HalfEdge> halfEdges_;
    std::vector<Face> faces_;

    std::map<std::pair<int, int>, std::array<int, 2>> edgeSlots_;
    std::unordered_map<CellKey, std::vector<int>, CellKeyHash> spatialHash_;
};

}  // namespace wb
