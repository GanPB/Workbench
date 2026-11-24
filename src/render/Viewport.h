#pragma once

#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLWidget>
#include <QPoint>
#include <QString>

#include "Camera.h"
#include "Grid.h"
#include "MeshRenderer.h"
#include "kernel/mesh.h"

/// The 3D viewport: owns the GL context, the camera and (later) the model
/// renderer. Input here is camera-only; tool input arrives with M3.
class Viewport : public QOpenGLWidget, protected QOpenGLFunctions_3_3_Core {
    Q_OBJECT

public:
    explicit Viewport(QWidget* parent = nullptr);
    ~Viewport() override;

    Camera& camera() { return camera_; }
    const Camera& camera() const { return camera_; }

    /// True once the GL context and shaders are up.
    bool ready() const { return ready_; }

    /// Frames the whole scene, or the origin when there is nothing in it.
    void zoomExtents();

    QString glVersion() const { return glVersion_; }
    QString glRenderer() const { return glRenderer_; }

signals:
    /// Emitted whenever the view changes, so the shell can refresh its readouts.
    void viewChanged();

    /// Emitted when the GL context or shaders could not be brought up, so the
    /// shell can say so instead of showing an empty window.
    void initializationFailed(const QString& reason);

protected:
    void initializeGL() override;
    void resizeGL(int w, int h) override;
    void paintGL() override;

    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    void buildScene();

    Camera camera_;
    Grid grid_;
    MeshRenderer meshRenderer_;
    wb::Mesh mesh_;
    bool ready_ = false;
    bool sceneReady_ = false;
    bool framed_ = false;
    QString glVersion_;
    QString glRenderer_;

    QPoint lastMouse_;
    bool orbiting_ = false;
    bool panning_ = false;
};
