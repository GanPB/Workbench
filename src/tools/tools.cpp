#include "tools.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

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

// ---------------------------------------------------------------------------
// Push/pull
// ---------------------------------------------------------------------------

void PushPullTool::activate()
{
    hoveredFace_ = -1;
    activeFace_ = -1;
    boundary_.clear();
    offset_ = 0.0;
    preview_.clear();
}

void PushPullTool::cancel() { activate(); }

void PushPullTool::hover(const InferQuery& query)
{
    if (!query.camera || !query.mesh) return;

    if (activeFace_ < 0) {
        hoveredFace_ = pickFace(*query.mesh, *query.camera, query.screen);
        preview_.clear();
        return;
    }

    measure(query);
    updatePreview();
}

void PushPullTool::selectFace(const InferQuery& query)
{
    if (!query.mesh || hoveredFace_ < 0) return;

    activeFace_ = hoveredFace_;
    normal_ = query.mesh->faceNormal(activeFace_);
    boundary_.clear();

    Vec3 sum(0.0);
    for (int index : query.mesh->faceLoop(activeFace_)) {
        const Vec3& position = query.mesh->vertices()[index].position;
        boundary_.push_back(position);
        sum += position;
    }
    if (!boundary_.empty()) origin_ = sum / static_cast<double>(boundary_.size());
    offset_ = 0.0;
    updatePreview();
}

void PushPullTool::measure(const InferQuery& query)
{
    // The normal's screen length is the scale: projecting the cursor offset onto
    // it gives a distance that tracks the mouse in both projections, and stays
    // stable when the view is looking straight down the normal.
    glm::dvec2 centre;
    glm::dvec2 lifted;
    if (!query.camera->project(origin_, centre) ||
        !query.camera->project(origin_ + normal_, lifted)) {
        return;
    }

    const glm::dvec2 axis = lifted - centre;
    const double lengthSquared = glm::dot(axis, axis);
    if (lengthSquared < 1e-12) return;
    offset_ = glm::dot(query.screen - centre, axis) / lengthSquared;
}

void PushPullTool::updatePreview()
{
    preview_.clear();
    if (activeFace_ < 0 || boundary_.size() < 3) return;

    const Vec3 shift = normal_ * offset_;
    const std::size_t count = boundary_.size();
    for (std::size_t i = 0; i < count; ++i) {
        preview_.push_back(boundary_[i] + shift);
        preview_.push_back(boundary_[(i + 1) % count] + shift);
    }

    if (std::abs(offset_) > kGeometryEpsilon) {
        for (const Vec3& corner : boundary_) {
            preview_.push_back(corner);
            preview_.push_back(corner + shift);
        }
    }
}

bool PushPullTool::click(const InferQuery& query)
{
    hover(query);

    if (activeFace_ < 0) {
        if (hoveredFace_ < 0) return false;
        selectFace(query);
        return false;
    }

    if (std::abs(offset_) <= kWeldTolerance) return false;

    const bool changed = document_.extrudeFace(activeFace_, offset_) >= 0;
    activate();
    return changed;
}

bool PushPullTool::applyDistance(double distance)
{
    if (activeFace_ < 0 || std::abs(distance) <= kWeldTolerance) return false;

    const bool changed = document_.extrudeFace(activeFace_, distance) >= 0;
    activate();
    return changed;
}

std::string PushPullTool::prompt() const
{
    if (activeFace_ < 0) return "Push/Pull: click a face to move it";

    char buffer[96];
    std::snprintf(buffer, sizeof(buffer), "Push/Pull: %.3f m - click to finish, or type a distance",
                  offset_);
    return buffer;
}

}  // namespace wb
