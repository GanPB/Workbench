#pragma once

#include <string>
#include <vector>

#include "infer/infer.h"
#include "model/document.h"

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

    const SnapHit& snap() const { return snap_; }
    const std::vector<Vec3>& previewLines() const { return preview_; }
    std::string prompt() const;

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

    const SnapHit& snap() const { return snap_; }
    const std::vector<Vec3>& previewLines() const { return preview_; }
    std::string prompt() const;

private:
    void updatePreview();

    Document& document_;
    SnapHit snap_;
    Vec3 corner_{0.0};
    Vec3 cursor_{0.0};
    bool hasCorner_ = false;
    std::vector<Vec3> preview_;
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

    double offset() const { return offset_; }
    const std::vector<Vec3>& previewLines() const { return preview_; }
    std::string prompt() const;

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
