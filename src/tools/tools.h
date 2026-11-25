#pragma once

#include <cmath>
#include <string>
#include <vector>

#include "infer/infer.h"
#include "model/document.h"
#include "units/units.h"

namespace wb {

/// Shared behaviour of a drawing tool: it owns a small state machine, never
/// touches Qt or GL, and reports what it would draw so the viewport can render
/// the preview. That keeps the tools testable without a window.
class LineTool {
public:
    explicit LineTool(Document& document) : document_(document) {}

    void activate();
    void cancel();

    bool hasAnchor() const { return hasAnchor_; }

    /// Updates the point under the cursor and the rubber-band preview.
    void hover(const InferQuery& query);

    /// Commits a point. Returns true when the model changed. The tool keeps
    /// drawing from the new point, as SketchUp's line tool does.
    bool click(const InferQuery& query);

    /// Commits a segment of exactly `length` along the current direction.
    bool applyLength(double length);
    /// Shows a segment of exactly `length` without committing it, so the
    /// preview follows what is being typed.
    bool previewLength(double length);

    const SnapHit& snap() const { return snap_; }
    const std::vector<Vec3>& previewLines() const { return preview_; }
    /// Status text, with the live length in `unit` while a segment is pending.
    std::string prompt(Unit unit) const;

private:
    Document& document_;
    SnapHit snap_;
    Vec3 anchor_{0.0};
    bool hasAnchor_ = false;
    std::vector<Vec3> preview_;
};

/// Click-click rectangle, always on the ground plane (the plane of the face you
/// start on arrives with the push/pull work).
class RectangleTool {
public:
    explicit RectangleTool(Document& document) : document_(document) {}

    void activate();
    void cancel();

    bool hasCorner() const { return hasCorner_; }

    void hover(const InferQuery& query);
    bool click(const InferQuery& query);

    /// Commits a rectangle of exactly `width` by `depth`, in the direction the
    /// cursor currently points.
    bool applySize(double width, double depth);
    /// Previews the same rectangle without committing it.
    bool previewSize(double width, double depth);

    const SnapHit& snap() const { return snap_; }
    const std::vector<Vec3>& previewLines() const { return preview_; }
    std::string prompt(Unit unit) const;

    /// Size of the pending rectangle, zero when nothing is pending.
    double width() const { return hasCorner_ ? std::abs(cursor_.x - corner_.x) : 0.0; }
    double depth() const { return hasCorner_ ? std::abs(cursor_.y - corner_.y) : 0.0; }

private:
    void updatePreview();
    /// The four corners of a width x depth rectangle leaving `corner_` towards
    /// the cursor, always wound counter-clockwise seen from above.
    std::vector<Vec3> corners(double width, double depth) const;
    bool place(double width, double depth);

    Document& document_;
    SnapHit snap_;
    Vec3 corner_{0.0};
    Vec3 cursor_{0.0};
    bool hasCorner_ = false;
    std::vector<Vec3> preview_;
};

/// Circle and polygon: a centre, then a radius (clicked or typed), committed as
/// one N-sided face on the ground plane. A circle is just a polygon with many
/// segments, so both tools are this class with a different segment count.
class CircleTool {
public:
    CircleTool(Document& document, int segments, const char* label)
        : document_(document), segments_(segments), label_(label)
    {
    }

    void activate();
    void cancel();

    bool hasCentre() const { return hasCentre_; }
    int segments() const { return segments_; }
    double radius() const { return radius_; }

    void hover(const InferQuery& query);
    bool click(const InferQuery& query);
    bool applyRadius(double radius);
    /// Shows a radius of `radius` without committing the face.
    bool previewRadius(double radius);

    const SnapHit& snap() const { return snap_; }
    const std::vector<Vec3>& previewLines() const { return preview_; }
    std::string prompt(Unit unit) const;

private:
    bool commit(double radius);
    void updatePreview();

    Document& document_;
    int segments_;
    const char* label_;
    SnapHit snap_;
    Vec3 centre_{0.0};
    double radius_ = 0.0;
    bool hasCentre_ = false;
    std::vector<Vec3> preview_;
};

/// Selection: click a face to select it, drag a box to select several, Shift to
/// add or remove. Faces only for now — edges and vertices arrive with Move.
class SelectTool {
public:
    explicit SelectTool(Document& document) : document_(document) {}

    void activate();
    void cancel() { activate(); }

    const std::vector<int>& selection() const { return selection_; }
    int hoveredFace() const { return hoveredFace_; }
    bool isSelected(int face) const;

    void hover(const InferQuery& query);

    /// Selects the face under the cursor. Without `additive` the previous
    /// selection is replaced; clicking empty space clears it either way.
    bool click(const InferQuery& query, bool additive);

    /// Selects every face whose centre falls inside the screen-space box from
    /// `query.screen` to `other`. Additive appends instead of replacing.
    bool boxSelect(const InferQuery& query, const glm::dvec2& other, bool additive);

    std::string prompt() const;

private:
    static bool sameSelection(const std::vector<int>& a, const std::vector<int>& b);

    Document& document_;
    std::vector<int> selection_;
    int hoveredFace_ = -1;
};

/// Eraser: click a face or a line drawn in empty space to remove it. Faces lose
/// the edges only they used, so a surface is left open rather than corrupted.
class EraserTool {
public:
    explicit EraserTool(Document& document) : document_(document) {}

    void activate();
    void cancel();

    void hover(const InferQuery& query);
    bool click(const InferQuery& query);

    int highlightFace() const { return hoveredFace_; }
    std::string prompt(Unit unit) const;

private:
    void findTarget(const InferQuery& query);

    Document& document_;
    int hoveredFace_ = -1;
    int hoveredEdge_ = -1;
};

/// Push/pull: click a face, move along its normal, then click again or type a
/// distance. The face keeps its outward normal, so the result is an open box:
/// the moved face plus a side wall on every boundary edge.
class PushPullTool {
public:
    explicit PushPullTool(Document& document) : document_(document) {}

    void activate();
    void cancel();

    bool hasFace() const { return activeFace_ >= 0; }
    /// Face to tint: the one being pulled, or the one under the cursor.
    int highlightFace() const { return activeFace_ >= 0 ? activeFace_ : hoveredFace_; }
    int hoveredFace() const { return hoveredFace_; }

    void hover(const InferQuery& query);
    bool click(const InferQuery& query);
    bool applyDistance(double distance);
    /// Moves the preview by `distance` without committing the push/pull.
    bool previewDistance(double distance);

    double offset() const { return offset_; }
    const std::vector<Vec3>& previewLines() const { return preview_; }
    std::string prompt(Unit unit) const;

private:
    void selectFace(const InferQuery& query);
    void measure(const InferQuery& query);
    void updatePreview();

    Document& document_;
    int hoveredFace_ = -1;
    int activeFace_ = -1;
    std::vector<Vec3> boundary_;
    Vec3 origin_{0.0};
    Vec3 normal_{0.0, 0.0, 1.0};
    double offset_ = 0.0;
    std::vector<Vec3> preview_;
};

}  // namespace wb
