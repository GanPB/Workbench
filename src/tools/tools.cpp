#include "tools.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace wb {
namespace {

/// Ground-plane point under the cursor: inference first, so endpoints, midpoints
/// and axis locks work, then a plain ray/ground intersection.
SnapHit groundSnap(const InferQuery& query, const Vec3* anchor)
{
    InferQuery local = query;
    local.anchor = anchor;
    const SnapHit hit = infer(local);
    if (hit.valid && std::abs(hit.point.z) <= kWeldTolerance) return hit;

    SnapHit fallback;
    if (!query.camera) return fallback;

    const Ray ray = query.camera->rayThrough(query.screen);
    if (std::abs(ray.dir.z) <= 1e-9) return fallback;

    const double t = -ray.origin.z / ray.dir.z;
    if (!(t > 0.0)) return fallback;

    fallback.valid = true;
    fallback.kind = SnapKind::None;
    fallback.point = ray.origin + ray.dir * t;
    return fallback;
}

}  // namespace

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

bool LineTool::previewLength(double length)
{
    if (!hasAnchor_ || !(length > 0.0)) return false;

    // Keep the direction the cursor established, or fall back to +X when the
    // mouse has not moved since the anchor was placed.
    Vec3 direction = snap_.valid ? snap_.point - anchor_ : Vec3(0.0);
    const double magnitude = glm::length(direction);
    if (magnitude <= kGeometryEpsilon)
        direction = Vec3(1.0, 0.0, 0.0);
    else
        direction /= magnitude;

    snap_.point = anchor_ + direction * length;
    snap_.valid = true;
    snap_.kind = SnapKind::None;
    preview_ = {anchor_, snap_.point};
    return true;
}

std::string LineTool::prompt(Unit unit) const
{
    if (!hasAnchor_) return "Line: click the start point";

    std::string text = "Line: click the end point, or type a length";
    if (snap_.valid) {
        const double length = glm::distance(anchor_, snap_.point);
        if (length > kGeometryEpsilon)
            text = "Line: " + formatLength(length, unit) +
                   " - click the end point, or type a length";
    }
    return text;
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

    // A rectangle lives on the ground plane, so only ground-plane snaps are used.
    snap_ = groundSnap(query, hasCorner_ ? &corner_ : nullptr);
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

std::vector<Vec3> RectangleTool::corners(double width, double depth) const
{
    // Axis-aligned, towards the cursor: a typed size sets the dimensions but the
    // quadrant still comes from where the mouse is, as in SketchUp.
    const double sx = cursor_.x >= corner_.x ? 1.0 : -1.0;
    const double sy = cursor_.y >= corner_.y ? 1.0 : -1.0;
    const double ax = corner_.x + sx * width;
    const double ay = corner_.y + sy * depth;

    const double x0 = std::min(corner_.x, ax);
    const double x1 = std::max(corner_.x, ax);
    const double y0 = std::min(corner_.y, ay);
    const double y1 = std::max(corner_.y, ay);

    // Counter-clockwise seen from above, so the face normal points up.
    return {Vec3(x0, y0, 0.0), Vec3(x1, y0, 0.0), Vec3(x1, y1, 0.0), Vec3(x0, y1, 0.0)};
}

bool RectangleTool::place(double width, double depth)
{
    const bool changed = document_.addFace(corners(width, depth));
    hasCorner_ = false;
    preview_.clear();
    return changed;
}

bool RectangleTool::applySize(double width, double depth)
{
    if (!hasCorner_ || width <= kWeldTolerance || depth <= kWeldTolerance) return false;
    return place(width, depth);
}

bool RectangleTool::previewSize(double width, double depth)
{
    if (!hasCorner_ || width <= kWeldTolerance || depth <= kWeldTolerance) return false;

    const std::vector<Vec3> points = corners(width, depth);
    preview_.clear();
    for (std::size_t i = 0; i < points.size(); ++i) {
        preview_.push_back(points[i]);
        preview_.push_back(points[(i + 1) % points.size()]);
    }
    return true;
}

void RectangleTool::updatePreview()
{
    preview_.clear();
    if (!hasCorner_ || !snap_.valid) return;

    const std::vector<Vec3> points = corners(width(), depth());
    for (std::size_t i = 0; i < points.size(); ++i) {
        preview_.push_back(points[i]);
        preview_.push_back(points[(i + 1) % points.size()]);
    }
}

std::string RectangleTool::prompt(Unit unit) const
{
    if (!hasCorner_) return "Rectangle: click the first corner";
    if (!snap_.valid) return "Rectangle: click the opposite corner, or type width,depth";

    return "Rectangle: " + formatLength(width(), unit) + " x " + formatLength(depth(), unit) +
           " - click the opposite corner, or type width,depth";
}

// ---------------------------------------------------------------------------
// Selection
// ---------------------------------------------------------------------------

void SelectTool::activate()
{
    hoveredFace_ = -1;
    selection_.clear();
}

bool SelectTool::isSelected(int face) const
{
    return std::find(selection_.begin(), selection_.end(), face) != selection_.end();
}

bool SelectTool::sameSelection(const std::vector<int>& a, const std::vector<int>& b)
{
    if (a.size() != b.size()) return false;
    for (int face : a) {
        if (std::find(b.begin(), b.end(), face) == b.end()) return false;
    }
    return true;
}

void SelectTool::hover(const InferQuery& query)
{
    hoveredFace_ = (query.camera && query.mesh)
                       ? pickFace(*query.mesh, *query.camera, query.screen)
                       : -1;
}

bool SelectTool::click(const InferQuery& query, bool additive)
{
    hover(query);

    if (!additive) {
        if (hoveredFace_ < 0) {
            const bool changed = !selection_.empty();
            selection_.clear();
            return changed;
        }
        const std::vector<int> next{hoveredFace_};
        if (sameSelection(selection_, next)) return false;
        selection_ = next;
        return true;
    }

    if (hoveredFace_ < 0) return false;

    const auto found = std::find(selection_.begin(), selection_.end(), hoveredFace_);
    if (found != selection_.end())
        selection_.erase(found);
    else
        selection_.push_back(hoveredFace_);
    return true;
}

bool SelectTool::boxSelect(const InferQuery& query, const glm::dvec2& other, bool additive)
{
    if (!query.camera || !query.mesh) return false;

    const glm::dvec2 low(std::min(query.screen.x, other.x), std::min(query.screen.y, other.y));
    const glm::dvec2 high(std::max(query.screen.x, other.x), std::max(query.screen.y, other.y));

    std::vector<int> hits;
    for (int face = 0; face < query.mesh->faceCount(); ++face) {
        glm::dvec2 centre;
        if (!query.camera->project(query.mesh->faceCenter(face), centre)) continue;
        if (centre.x < low.x || centre.x > high.x) continue;
        if (centre.y < low.y || centre.y > high.y) continue;
        hits.push_back(face);
    }

    if (additive) {
        std::vector<int> merged = selection_;
        for (int face : hits) {
            if (std::find(merged.begin(), merged.end(), face) == merged.end())
                merged.push_back(face);
        }
        if (sameSelection(merged, selection_)) return false;
        selection_ = merged;
        return true;
    }

    if (sameSelection(hits, selection_)) return false;
    selection_ = hits;
    return true;
}

std::string SelectTool::prompt() const
{
    if (selection_.empty()) return "Select: click a face, or drag a box around several";

    return "Select: " + std::to_string(selection_.size()) +
           (selection_.size() == 1 ? " face selected" : " faces selected") +
           " - Shift-click to add or remove";
}

// ---------------------------------------------------------------------------
// Eraser
// ---------------------------------------------------------------------------

void EraserTool::activate()
{
    hoveredFace_ = -1;
    hoveredEdge_ = -1;
}

void EraserTool::cancel() { activate(); }

void EraserTool::findTarget(const InferQuery& query)
{
    hoveredFace_ = -1;
    hoveredEdge_ = -1;
    if (!query.camera || !query.mesh) return;

    hoveredFace_ = pickFace(*query.mesh, *query.camera, query.screen);
    if (hoveredFace_ >= 0) return;

    // No face under the cursor: the first drawn line within snapping distance.
    const double tolerance = 8.0;
    double best = tolerance;
    for (std::size_t i = 0; i < document_.looseEdges().size(); ++i) {
        const Segment& segment = document_.looseEdges()[i];
        glm::dvec2 a;
        glm::dvec2 b;
        if (!query.camera->project(segment.a, a) || !query.camera->project(segment.b, b))
            continue;

        const glm::dvec2 ab = b - a;
        const double lengthSquared = glm::dot(ab, ab);
        double t = lengthSquared > 1e-12
                       ? glm::dot(query.screen - a, ab) / lengthSquared
                       : 0.0;
        t = std::clamp(t, 0.0, 1.0);
        const double distance = glm::distance(a + ab * t, query.screen);
        if (distance <= best) {
            best = distance;
            hoveredEdge_ = static_cast<int>(i);
        }
    }
}

void EraserTool::hover(const InferQuery& query) { findTarget(query); }

bool EraserTool::click(const InferQuery& query)
{
    findTarget(query);

    if (hoveredFace_ >= 0) {
        const bool changed = document_.eraseFace(hoveredFace_);
        activate();
        return changed;
    }
    if (hoveredEdge_ >= 0) {
        const bool changed = document_.eraseLooseEdge(hoveredEdge_);
        activate();
        return changed;
    }
    return false;
}

std::string EraserTool::prompt(Unit) const
{
    return "Eraser: click a face or a drawn line to remove it";
}

// ---------------------------------------------------------------------------
// Circle / polygon
// ---------------------------------------------------------------------------

namespace {
constexpr double kTwoPi = 6.283185307179586476925286766559;
}  // namespace

void CircleTool::activate()
{
    hasCentre_ = false;
    radius_ = 0.0;
    snap_ = SnapHit{};
    preview_.clear();
}

void CircleTool::cancel() { activate(); }

void CircleTool::hover(const InferQuery& query)
{
    preview_.clear();
    if (!query.camera) {
        snap_ = SnapHit{};
        return;
    }

    snap_ = groundSnap(query, hasCentre_ ? &centre_ : nullptr);
    if (hasCentre_ && snap_.valid) {
        Vec3 delta = snap_.point - centre_;
        delta.z = 0.0;
        radius_ = glm::length(delta);
    }

    updatePreview();
}

bool CircleTool::click(const InferQuery& query)
{
    hover(query);
    if (!snap_.valid) return false;

    if (!hasCentre_) {
        centre_ = snap_.point;
        hasCentre_ = true;
        hover(query);
        return false;
    }

    return commit(radius_);
}

bool CircleTool::applyRadius(double radius)
{
    if (!hasCentre_) return false;
    return commit(radius);
}

bool CircleTool::previewRadius(double radius)
{
    if (!hasCentre_ || radius <= kWeldTolerance) return false;
    radius_ = radius;
    updatePreview();
    return true;
}

bool CircleTool::commit(double radius)
{
    if (!hasCentre_ || radius <= kWeldTolerance) return false;

    std::vector<Vec3> points;
    points.reserve(static_cast<std::size_t>(segments_));
    for (int i = 0; i < segments_; ++i) {
        const double angle = kTwoPi * static_cast<double>(i) / static_cast<double>(segments_);
        points.emplace_back(centre_.x + radius * std::cos(angle),
                            centre_.y + radius * std::sin(angle), 0.0);
    }

    const bool changed = document_.addFace(points);
    hasCentre_ = false;
    preview_.clear();
    return changed;
}

void CircleTool::updatePreview()
{
    preview_.clear();
    if (!hasCentre_ || radius_ <= kWeldTolerance) return;

    const auto pointAt = [this](int index) {
        const double angle = kTwoPi * static_cast<double>(index) / static_cast<double>(segments_);
        return Vec3(centre_.x + radius_ * std::cos(angle),
                    centre_.y + radius_ * std::sin(angle), 0.0);
    };

    for (int i = 0; i < segments_; ++i) {
        preview_.push_back(pointAt(i));
        preview_.push_back(pointAt((i + 1) % segments_));
    }

    // The radius line, as SketchUp shows while you drag.
    preview_.push_back(centre_);
    preview_.push_back(pointAt(0));
}

std::string CircleTool::prompt(Unit unit) const
{
    const std::string name(label_);
    if (!hasCentre_) return name + ": click the centre";
    return name + ": radius " + formatLength(radius_, unit) +
           " - click a point on the edge, or type a radius";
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

bool PushPullTool::previewDistance(double distance)
{
    if (activeFace_ < 0 || std::abs(distance) <= kWeldTolerance) return false;

    offset_ = distance;
    updatePreview();
    return true;
}

std::string PushPullTool::prompt(Unit unit) const
{
    if (activeFace_ < 0) return "Push/Pull: click a face to move it";

    return "Push/Pull: " + formatLength(offset_, unit) +
           " - click to finish, or type a distance";
}

}  // namespace wb
