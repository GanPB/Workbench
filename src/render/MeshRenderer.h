#pragma once

#include <glm/glm.hpp>

#include <vector>

#include <QOpenGLShaderProgram>

#include "kernel/triangulate.h"

class QOpenGLFunctions_3_3_Core;

/// Draws a triangulated mesh as flat-shaded faces plus its edges.
///
/// The edge pass is what makes the result read as a model rather than a blob:
/// faces are pushed back with a polygon offset so the edge lines sit cleanly on
/// top of them instead of z-fighting.
class MeshRenderer {
public:
    bool initialize(QOpenGLFunctions_3_3_Core* gl);
    /// Faces listed here are tinted as the selection/hover cue. Positions are
    /// packed relative to `reference`, which must be the point the view matrix
    /// was built around (`Camera::viewMatrixRelative`), so the float buffers
    /// keep their precision far from the world origin.
    void setMesh(QOpenGLFunctions_3_3_Core* gl, const wb::RenderMesh& mesh,
                 const std::vector<int>& highlightedFaces = {},
                 const glm::dvec3& reference = glm::dvec3(0.0));
    void draw(QOpenGLFunctions_3_3_Core* gl, const glm::mat4& viewProjection);

    /// X-ray: faces turn glassy and stop hiding the edges behind them, so the
    /// whole wireframe of the model is visible.
    void setXray(bool on) { xray_ = on; }
    bool xray() const { return xray_; }

    /// Screen-space decoration: tool previews and snap markers. Drawn without
    /// depth testing so the rubber band never hides behind the model.
    void setOverlay(QOpenGLFunctions_3_3_Core* gl, const std::vector<float>& interleaved);
    void setOverlayFill(QOpenGLFunctions_3_3_Core* gl,
                        const std::vector<float>& interleaved);
    void drawOverlay(QOpenGLFunctions_3_3_Core* gl, const glm::mat4& viewProjection);

    void destroy(QOpenGLFunctions_3_3_Core* gl);

    int triangleCount() const { return solidVertexCount_ / 3; }

private:
    QOpenGLShaderProgram solidProgram_;
    QOpenGLShaderProgram edgeProgram_;

    unsigned int solidVao_ = 0;
    unsigned int solidVbo_ = 0;
    int solidVertexCount_ = 0;

    unsigned int edgeVao_ = 0;
    unsigned int edgeVbo_ = 0;
    int edgeVertexCount_ = 0;

    QOpenGLShaderProgram overlayProgram_;
    unsigned int overlayVao_ = 0;
    unsigned int overlayVbo_ = 0;
    int overlayVertexCount_ = 0;

    unsigned int overlayFillVao_ = 0;
    unsigned int overlayFillVbo_ = 0;
    int overlayFillVertexCount_ = 0;

    bool xray_ = false;
};
