#pragma once

#include <cstdint>
#include <vector>

#include "kernel/mesh.h"

namespace wb {

/// An edge that is not (yet) part of a face. The kernel is face-centric, so
/// edges drawn in empty space are kept here until they enclose something.
struct Segment {
    Vec3 a{0.0};
    Vec3 b{0.0};
};

/// The model: owns the mesh and records every change with a revision number so
/// the viewport can rebuild its buffers only when something actually moved.
class Document {
public:
    Mesh& mesh() { return mesh_; }
    const Mesh& mesh() const { return mesh_; }

    std::uint64_t revision() const { return revision_; }

    /// Adds a closed planar polygon as one face. Returns false when degenerate.
    bool addFace(const std::vector<Vec3>& polygon);

    /// Draws an edge. When it lies inside a face it cuts that face in two;
    /// otherwise it stays a loose edge. Returns true when the model changed.
    bool addEdge(const Vec3& a, const Vec3& b);

    const std::vector<Segment>& looseEdges() const { return looseEdges_; }

    void clear();
    bool empty() const { return mesh_.faceCount() == 0 && looseEdges_.empty(); }
    void bounds(Vec3& min, Vec3& max) const;

private:
    void touch() { ++revision_; }

    /// The point snapped onto the nearest existing vertex, or `point` itself.
    Vec3 snap(const Vec3& point) const;

    /// The boundary vertex of `face` at `point`, splitting the containing edge
    /// first when the point sits inside one. Returns -1 when `point` is not on
    /// the boundary.
    int boundaryVertexAt(int face, const Vec3& point);

    bool pointInFace(int face, const Vec3& point) const;

    /// Cuts `face` with an edge between two points already on its boundary.
    bool cutFace(int face, const Vec3& a, const Vec3& b);

    Mesh mesh_;
    std::vector<Segment> looseEdges_;
    std::uint64_t revision_ = 1;
};

}  // namespace wb
