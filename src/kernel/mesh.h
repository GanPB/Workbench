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
    /// Stable identity. Unlike the array index, it survives rebuilds, splits and
    /// merges of unrelated geometry, so selections and groups can refer to it.
    int id = -1;
};

/// A directed edge. Every undirected edge has two half-edges once both of its
/// faces exist; solid boundaries and open meshes leave `twin` at -1.
struct HalfEdge {
    int origin = -1;  // vertex this half-edge leaves from
    int twin = -1;
    int next = -1;
    int prev = -1;
    int face = -1;
    /// Identity of the undirected edge. Both half-edges of an edge share it.
    int edgeId = -1;
};

/// A planar polygon. `normal` is derived from the loop winding (right-hand
/// rule), so CCW when seen from the outside.
struct Face {
    int halfEdge = -1;
    Vec3 normal{0.0, 0.0, 1.0};
    /// Stable identity; see Vertex::id.
    int id = -1;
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

    /// Splits `face` around a smaller polygon that lies entirely inside it, in
    /// the same plane. The outer face becomes a ring of simple faces and the
    /// inner polygon becomes a new face, so the plane stays covered exactly
    /// once instead of holding two stacked coplanar faces. Returns the inner
    /// face index, or -1 when no clean ring can be built.
    int splitFaceByInnerLoop(int face, const std::vector<Vec3>& innerLoop);

    /// Flat per-face colour. An unset face uses the renderer's default. The
    /// colour is keyed by the face's stable id, so it survives splits and
    /// rebuilds the same way a selection does.
    void setFaceColor(int face, const Vec3& color);
    void clearFaceColor(int face);
    bool hasFaceColor(int face) const;
    /// The face's colour, or black when it has none. Check `hasFaceColor`.
    Vec3 faceColor(int face) const;

    /// Inserts a vertex on the edge starting at `halfEdge`, at the point on that
    /// segment closest to `position`. The vertex is inserted into both adjacent
    /// face loops, so no T-junction is left behind. Returns the vertex index
    /// (the existing endpoint when `position` snaps to one), or -1 on failure.
    int splitEdge(int halfEdge, const Vec3& position);

    /// Cuts `face` along the chord a-b, where both vertices are on that face's
    /// loop and are not adjacent. The two resulting faces keep the original
    /// winding, and the chord is shared between them. The first new face
    /// reuses `face`'s slot; the second is appended. Returns false on failure
    /// (the mesh is untouched).
    bool splitFace(int face, int vertexA, int vertexB);

    /// Removes a face. Edges that belonged only to it disappear with it; edges it
    /// shared with neighbours stay, so the surface is left open.
    bool removeFace(int face);

    /// Eraser on an edge. Coplanar neighbours heal into one face; a hard edge
    /// (the edge of a box, where the two faces meet at an angle) takes both
    /// faces with it, and a border edge takes the single face that used it.
    /// Returns false when the mesh could not be rebuilt.
    bool eraseEdge(int halfEdge);

    /// Offset: replaces `face` with an inner face plus a ring of quads between
    /// the old and new boundary, all in the face plane. Positive moves the
    /// boundary outward, negative inward. The inner face keeps the original
    /// face's id. Returns the inner face index, or -1 when the offset is
    /// degenerate or self-intersecting.
    int offsetFace(int face, double distance);

    /// Rounds the edge at `halfEdge` by replacing it with a strip of `segments`
    /// quad faces approximating a circular arc of `radius`. Both adjacent faces
    /// shrink to meet the fillet's tangent lines, and any end cap faces meeting
    /// the edge at its endpoints have their corners rounded.
    /// Refuses non-manifold edges, border edges (no twin), coplanar faces, concave
    /// edges, or a radius too large for the adjacent faces.
    /// Returns the face index of the first fillet face, or -1 on failure.
    int filletEdge(int halfEdge, double radius, int segments = 4);

    /// The offset polygon for a planar closed loop, in its own plane. Empty when
    /// the loop is degenerate, the offset collapses, or the result would cross
    /// itself. Positive moves outward. Shared by offsetFace and the tool preview.
    static std::vector<Vec3> offsetLoop(const std::vector<Vec3>& loop, double distance);

    /// Push/pull: moves `face` along its normal by `distance` (negative pushes
    /// in). Two cases, because they are different operations:
    ///
    /// - no stitched edges: the face stays in place as the low cap, a wall is
    ///   built on every boundary edge, and a new cap is added at the offset. A
    ///   rectangle pulled off the ground therefore becomes a closed box, not an
    ///   open shell.
    /// - any edge stitched to a neighbour: the face is part of a surface, so its
    ///   vertices move and the neighbours stretch with it — pushing the top of a
    ///   box makes it taller, pushing a wall slides that wall and stretches the
    ///   faces around it. If that would leave any face non-planar (half of a split
    ///   face, for example), a detached volume is used when safe. A face with a
    ///   border edge also gets a detached volume so its floor cannot be pulled
    ///   away; an inward detached push that would overlap a coplanar neighbour
    ///   is refused.
    ///
    /// Returns the moved face index, or -1.
    int extrudeFace(int face, double distance, bool asNew = false);

    /// Builds a new volume standing on `face` without disturbing the face or
    /// its neighbours. The source face stays where it is and becomes the floor
    /// of the new volume, which is how a push/pull on half of a divided face
    /// has to work: its neighbours cannot follow, so new geometry is created
    /// instead of an edit being refused. Returns -1 when a swept wall would
    /// overlap a coplanar neighbouring face.
    int extrudeFaceDetached(int face, double distance);

    /// Translates the given vertices by `delta`. Connected faces are dragged
    /// with them and the move is refused (and rolled back) when any face would
    /// become non-planar.
    bool moveVertices(const std::vector<int>& vertices, const Vec3& delta);

    /// Rotates the given vertices around the line through `pivot` along `axis`
    /// by `angle` radians. Connected faces are dragged with them and the edit is
    /// refused (and rolled back) when any face would become non-planar.
    bool rotateVertices(const std::vector<int>& vertices, const Vec3& pivot, const Vec3& axis,
                        double angle);

    /// Scales the given vertices uniformly about `pivot` by `factor`.
    bool scaleVertices(const std::vector<int>& vertices, const Vec3& pivot, double factor);

    /// Scales along the world axes: `factors` holds the X, Y and Z multipliers.
    /// The planarity guard refuses a scale that would bend a face.
    bool scaleVertices(const std::vector<int>& vertices, const Vec3& pivot,
                       const Vec3& factors);

    /// Translates every vertex used by `faces` by `delta`, dragging the
    /// neighbours that share them. Refused (and rolled back) when a face would
    /// be left non-planar, because that would need new geometry rather than a
    /// move.
    bool moveFaces(const std::vector<int>& faces, const Vec3& delta);

    void clear();

    int vertexCount() const { return static_cast<int>(vertices_.size()); }
    int edgeCount() const { return static_cast<int>(edgeSlots_.size()); }
    int faceCount() const { return static_cast<int>(faces_.size()); }
    int halfEdgeCount() const { return static_cast<int>(halfEdges_.size()); }

    const std::vector<Vertex>& vertices() const { return vertices_; }
    const std::vector<HalfEdge>& halfEdges() const { return halfEdges_; }
    const std::vector<Face>& faces() const { return faces_; }

    /// Stable identities of the current entities, in index order.
    int faceId(int face) const;
    int vertexId(int vertex) const;
    /// Identity of the undirected edge that `halfEdge` belongs to.
    int edgeId(int halfEdge) const;

    /// Reverse lookups: index of the entity with that stable id, or -1 when it
    /// no longer exists. For edges the returned index is any half-edge of the
    /// edge, preferring the one whose twin index is larger (the representative
    /// the pickers return).
    int faceIndexById(int id) const;
    int vertexIndexById(int id) const;
    int halfEdgeByEdgeId(int id) const;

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

    std::vector<std::vector<int>> allLoops() const;
    /// Rebuilds faces, half-edges and edge slots from `loops`, keeping vertex
    /// indices stable and assigning each new face the id in `faceIds`. Edges that
    /// still run between the same two vertices keep their id. Builds into a
    /// scratch mesh, so a failure changes nothing.
    bool rebuildFromLoops(const std::vector<std::vector<int>>& loops,
                          const std::vector<int>& faceIds);
    /// Inserts `position` between two connected vertices in every loop that uses
    /// that edge, and returns the new vertex.
    int insertVertexOnEdge(int from, int to, const Vec3& position);

    /// Moves a fully stitched face's vertices along its normal, dragging the
    /// neighbours with it. Rolls back if any face would stop being planar.
    bool moveFaceAlongNormal(int face, double distance);

    /// Applies absolute positions to the given vertices, then checks that every
    /// face is still planar and rolls the whole edit back if not. The shared
    /// path behind move, rotate and scale.
    bool applyVertexTargets(const std::vector<int>& vertices, const std::vector<Vec3>& targets);
    void rebuildSpatialHash();
    /// Drops vertices no face uses any more, which an erase leaves behind.
    void pruneUnusedVertices();

    /// Slot 0 holds the half-edge running low -> high, slot 1 high -> low.
    std::array<int, 2>& slotFor(int from, int to);

    /// Boundary loop of a group of faces that are being merged.
    std::vector<int> boundaryLoopOf(const std::vector<int>& members) const;

    std::vector<Vertex> vertices_;
    std::vector<HalfEdge> halfEdges_;
    std::vector<Face> faces_;

    int nextVertexId_ = 0;
    int nextEdgeId_ = 0;
    int nextFaceId_ = 0;

    std::map<std::pair<int, int>, std::array<int, 2>> edgeSlots_;
    std::unordered_map<CellKey, std::vector<int>, CellKeyHash> spatialHash_;
    /// Keyed by stable face id so a colour follows its face through rebuilds.
    std::unordered_map<int, Vec3> faceColors_;
};

}  // namespace wb
