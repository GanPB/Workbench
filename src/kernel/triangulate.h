#pragma once

#include <vector>

#include "mesh.h"

namespace wb {

/// Flat buffers ready for upload. Triangles are unindexed (three vertices each)
/// so every face keeps a crisp flat normal, which is what a surface modeler
/// wants: no smoothing across face boundaries.
struct RenderMesh {
    std::vector<float> trianglePositions;  // 3 floats per vertex
    std::vector<float> triangleNormals;    // 3 floats per vertex, constant per face
    std::vector<float> triangleColors;     // 4 floats per vertex: rgb + has-colour flag
    std::vector<int> triangleFaces;        // face index per triangle, for highlighting
    std::vector<float> linePositions;      // 3 floats per vertex, two vertices per edge

    int triangleCount() const { return static_cast<int>(trianglePositions.size()) / 9; }
    int lineVertexCount() const { return static_cast<int>(linePositions.size()) / 3; }
    bool empty() const { return trianglePositions.empty(); }
};

/// Triangulates every face in its own plane (ear clipping) and collects the
/// unique edges as line pairs.
RenderMesh triangulate(const Mesh& mesh);

}  // namespace wb
