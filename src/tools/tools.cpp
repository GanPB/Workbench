#include "tools.h"

#include <algorithm>
#include <cmath>

namespace wb {

// ---------------------------------------------------------------------------
// Line
// ---------------------------------------------------------------------------

void LineTool::activate()
{
    hasAnchor_ = false;
    snap_ = SnapHit{};
    preview_.clear();
}

void LineTool::cancel() { activate(); }

void LineTool::hover(const InferQuery& query)
{
    InferQuery local = query;
    local.anchor = hasAnchor_ ? &anchor_ : nullptr;
    snap_ = infer(local);

    preview_.clear();
    if (hasAnchor_ && snap_.valid) {
        preview_.push_back(anchor_);
        preview_.push_back(snap_.point);
    }
}

bool LineTool::click(const InferQuery& query)
{
    hover(query);
    if (!snap_.valid) return false;

    if (!hasAnchor_) {
        anchor_ = snap_.point;
        hasAnchor_ = true;
        hover(query);
        return false;
    }

    if (glm::distance(anchor_, snap_.point) <= kWeldTolerance) return false;

    const Vec3 target = snap_.point;
    const bool changed = document_.addEdge(anchor_, target);
    anchor_ = target;
    hasAnchor_ = true;
    preview_.clear();
    return changed;
}

bool LineTool::applyLength(double length)
{
    if (!hasAnchor_ || !snap_.valid || !(length > 0.0)) return false;

    Vec3 direction = snap_.point - anchor_;
    const double magnitude = glm::length(direction);
    if (magnitude <= kGeometryEpsilon) return false;
    direction /= magnitude;

    const Vec3 target = anchor_ + direction * length;
    const bool changed = document_.addEdge(anchor_, target);
    anchor_ = target;
    snap_.point = target;
    snap_.valid = true;
    snap_.kind = SnapKind::None;
    preview_.clear();
    return changed;
}

std::string LineTool::prompt() const
{
    return hasAnchor_ ? "Line: click the end point, or type a length"
                      : "Line: click the start point";
}

// ---------------------------------------------------------------------------
// Rectangle
// ---------------------------------------------------------------------------

void RectangleTool::activate()
{
    hasCorner_ = false;
    snap_ = SnapHit{};
    preview_.clear();
}

void RectangleTool::cancel() { activate(); }

void RectangleTool::hover(const InferQuery& query)
{
    preview_.clear();
    if (!query.camera) {
        snap_ = SnapHit{};
        return;
    }

    InferQuery local = query;
    local.anchor = hasCorner_ ? &corner_ : nullptr;
    const SnapHit hit = infer(local);

    // A rectangle lives on the ground plane, so only ground-plane snaps are
    // usable here; anything else is projected back down.
    if (hit.valid && std::abs(hit.point.z) <= kWeldTolerance) {
        snap_ = hit;
    } else {
        snap_ = SnapHit{};
        const Ray ray = query.camera->rayThrough(query.screen);
        if (std::abs(ray.dir.z) > 1e-9) {
            const double t = -ray.origin.z / ray.dir.z;
            if (t > 0.0) {
                snap_.valid = true;
                snap_.kind = SnapKind::None;
                snap_.point = ray.origin + ray.dir * t;
            }
        }
    }

    cursor_ = snap_.point;
    updatePreview();
}

bool RectangleTool::click(const InferQuery& query)
{
    hover(query);
    if (!snap_.valid) return false;

    if (!hasCorner_) {
        corner_ = snap_.point;
        hasCorner_ = true;
        updatePreview();
        return false;
    }

    const double width = std::abs(cursor_.x - corner_.x);
    const double depth = std::abs(cursor_.y - corner_.y);
    if (width <= kWeldTolerance || depth <= kWeldTolerance) return false;

    const double x0 = std::min(corner_.x, cursor_.x);
    const double x1 = std::max(corner_.x, cursor_.x);
    const double y0 = std::min(corner_.y, cursor_.y);
    const double y1 = std::max(corner_.y, cursor_.y);

    // Counter-clockwise seen from above, so the face normal points up.
    const bool changed = document_.addFace(
        {Vec3(x0, y0, 0.0), Vec3(x1, y0, 0.0), Vec3(x1, y1, 0.0), Vec3(x0, y1, 0.0)});

    hasCorner_ = false;
    preview_.clear();
    return changed;
}

bool RectangleTool::applySize(double width, double depth)
{
    if (!hasCorner_ || width <= kWeldTolerance || depth <= kWeldTolerance) return false;

    Vec3 direction = cursor_ - corner_;
    direction.z = 0.0;
    if (glm::length(direction) <= kGeometryEpsilon)
        direction = Vec3(1.0, 0.0, 0.0);
    else
        direction = glm::normalize(direction);

    const Vec3 side = glm::normalize(glm::cross(Vec3(0.0, 0.0, 1.0), direction));

    const Vec3 a = corner_ + direction * width;
    const Vec3 b = a + side * depth;
    const Vec3 c = corner_ + side * depth;

    const bool changed = document_.addFace({corner_, a, b, c});
    hasCorner_ = false;
    preview_.clear();
    return changed;
}

void RectangleTool::updatePreview()
{
    preview_.clear();
    if (!hasCorner_ || !snap_.valid) return;

    const double x0 = std::min(corner_.x, cursor_.x);
    const double x1 = std::max(corner_.x, cursor_.x);
    const double y0 = std::min(corner_.y, cursor_.y);
    const double y1 = std::max(corner_.y, cursor_.y);

    const Vec3 a(x0, y0, 0.0);
    const Vec3 b(x1, y0, 0.0);
    const Vec3 c(x1, y1, 0.0);
    const Vec3 d(x0, y1, 0.0);
    preview_ = {a, b, b, c, c, d, d, a};
}

std::string RectangleTool::prompt() const
{
    return hasCorner_ ? "Rectangle: click the opposite corner, or type width,depth"
                      : "Rectangle: click the first corner";
}

}  // namespace wb
