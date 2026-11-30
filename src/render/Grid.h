#pragma once

#include <glm/glm.hpp>

#include <QOpenGLShaderProgram>

class QOpenGLFunctions_3_3_Core;

/// The ground reference: an antialiased procedural grid on the XY plane whose
/// spacing adapts to the camera distance (so it never turns into moire at any
/// zoom level), plus the three colored world axes. Z is up.
class Grid {
public:
    bool initialize(QOpenGLFunctions_3_3_Core* gl);

    /// `focus` is the ground point under the centre of the view, in world
    /// coordinates; the grid is built around it so it is always present under
    /// the view, at any zoom level. `viewHeight` is the height of the view
    /// projected onto the ground there (see `Camera::groundFrame`), which is
    /// what makes the cells subdivide when zooming in and keeps them the right
    /// size when the target is above the ground. `viewProjection` and
    /// `reference` must come from `Camera::viewProjectionRelative(reference)`:
    /// the pattern and the axes are then drawn around that point, so the f32
    /// maths stays precise far from the world origin. The patch is the world
    /// ground, z = 0, whatever the reference's height is.
    void draw(QOpenGLFunctions_3_3_Core* gl, const glm::mat4& viewProjection,
              const glm::dvec3& focus, double viewHeight,
              const glm::dvec3& reference = glm::dvec3(0.0));

    void destroy(QOpenGLFunctions_3_3_Core* gl);

    /// Grid cell size in world units for a given visible height. Exposed for
    /// testing: it should follow a 1-2-5 ladder and stay in a sane screen range.
    static double spacingFor(double viewHeight);

private:
    bool buildPlane(QOpenGLFunctions_3_3_Core* gl);
    bool buildAxes(QOpenGLFunctions_3_3_Core* gl);

    QOpenGLShaderProgram planeProgram_;
    QOpenGLShaderProgram lineProgram_;

    unsigned int planeVao_ = 0;
    unsigned int planeVbo_ = 0;

    unsigned int axisVao_ = 0;
    unsigned int axisVbo_ = 0;
    int axisVertexCount_ = 0;
};
