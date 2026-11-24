#pragma once

#include <glm/glm.hpp>

#include <vector>

#include "kernel/mesh.h"
#include "render/Camera.h"

namespace wb {

/// What the cursor snapped to. Order matters: it is the drawing-tool
/// precedence, from most to least specific.
enum class SnapKind { None, Endpoint, Midpoint, OnEdge, Axis, OnFace };

struct SnapHit {
    bool valid = false;
    SnapKind kind = SnapKind::None;
    Vec3 point{0.0};
    int vertex = -1;
    int edge = -1;
    int segment = -1;
    int face = -1;
    Vec3 axis{0.0};
    double pixelDistance = 0.0;
};

/// Human-readable name, used in the status bar.
const char* snapLabel(SnapKind kind);

struct InferQuery {
    const Mesh* mesh = nullptr;
    /// Edges drawn outside any face. Without these, closing a triangle would not
    /// snap to the point it started from.
    const std::vector<Segment>* segments = nullptr;
    const Camera* camera = nullptr;
    glm::dvec2 screen{0.0};  // cursor, pixels from the top-left corner
    const Vec3* anchor = nullptr;
    double tolerancePixels = 10.0;
    bool allowAxis = true;
};

/// Finds the most specific piece of geometry under the cursor, falling back to
/// the ground plane. Pure: no Qt, no GL, no document ownership, so snapping can
/// be tested without a window.
SnapHit infer(const InferQuery& query);

/// Nearest face under the cursor, or -1. Used by selection and push/pull: the
/// face you see is the one whose plane the ray meets first inside its boundary.
int pickFace(const Mesh& mesh, const Camera& camera, const glm::dvec2& screen);

}  // namespace wb
