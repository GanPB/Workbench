#pragma once

#include <cstdint>
#include <vector>

#include "kernel/mesh.h"

namespace wb {

/// The model: owns the mesh and records every change with a revision number so
/// the viewport can rebuild its buffers only when something actually moved.
class Document {
public:
    Mesh& mesh() { return mesh_; }
    const Mesh& mesh() const { return mesh_; }

    std::uint64_t revision() const { return revision_; }

    /// Adds a closed planar polygon as one face. Returns false when degenerate.
    bool addFace(const std::vector<Vec3>& polygon);

    /// Push/pull: extrudes `face` along its normal. Returns the new face index,
    /// or -1 when the face is stitched to neighbours (see `Mesh::extrudeFace`).
    int extrudeFace(int face, double distance);

    /// Move: translates the given faces by `delta` as one undo step. False when
    /// the kernel refuses it (a neighbour would be left non-planar).
    bool moveFaces(const std::vector<int>& faces, const Vec3& delta);

    /// Move: translates the given mesh vertices by `delta` as one undo step.
    /// Connected faces are kept planar or the edit is refused.
    bool moveVertices(const std::vector<int>& vertices, const Vec3& delta);

    /// Eraser. A face takes its private edges with it; a loose edge is dropped
    /// on its own.
    bool eraseFace(int face);
    bool eraseLooseEdge(int index);

    /// Draws an edge. When it lies inside a face it cuts that face in two;
    /// otherwise it stays a loose edge, and a loop that closes becomes a face.
    /// Returns true when the model changed.
    bool addEdge(const Vec3& a, const Vec3& b);

    const std::vector<Segment>& looseEdges() const { return looseEdges_; }

    void clear();
    bool empty() const { return mesh_.faceCount() == 0 && looseEdges_.empty(); }
    void bounds(Vec3& min, Vec3& max) const;

    /// Undo/redo. Every mutation records the state before it, so a delete or a
    /// push is one step; the stack is bounded (see `kMaxUndo`).
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    bool undo();
    bool redo();
    void clearHistory();

private:
    /// The whole model. Snapshots are cheap enough at sketch scale, and they are
    /// the one representation that cannot drift out of sync with the mesh.
    struct Snapshot {
        Mesh mesh;
        std::vector<Segment> looseEdges;
    };

    static constexpr std::size_t kMaxUndo = 100;

    void touch() { ++revision_; }
    Snapshot snapshot() const { return Snapshot{mesh_, looseEdges_}; }
    /// Records the state before an edit. Call only once the edit is committed,
    /// so a refused operation never leaves an undo step behind.
    void record(const Snapshot& before);

    /// The point snapped onto the nearest existing vertex, or `point` itself.
    Vec3 snap(const Vec3& point) const;

    /// The boundary vertex of `face` at `point`, splitting the containing edge
    /// first when the point sits inside one. Returns -1 when `point` is not on
    /// the boundary.
    int boundaryVertexAt(int face, const Vec3& point);

    bool pointInFace(int face, const Vec3& point) const;

    /// Cuts `face` with an edge between two points already on its boundary.
    bool cutFace(int face, const Vec3& a, const Vec3& b);

    /// Turns the loose edges into faces wherever they now form a closed loop.
    /// SketchUp's behaviour: three lines make a triangle, four make a square.
    /// Returns the number of faces created.
    int closeLoops();

    Mesh mesh_;
    std::vector<Segment> looseEdges_;
    std::uint64_t revision_ = 1;
    std::vector<Snapshot> undo_;
    std::vector<Snapshot> redo_;
};

}  // namespace wb
