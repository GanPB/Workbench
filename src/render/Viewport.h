#pragma once

#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLWidget>
#include <QPoint>
#include <QString>

#include "Camera.h"
#include "Grid.h"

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

    QString glVersion() const { return glVersion_; }
    QString glRenderer() const { return glRenderer_; }

signals:
    /// Emitted whenever the view changes, so the shell can refresh its readouts.
    void viewChanged();

protected:
    void initializeGL() override;
    void resizeGL(int w, int h) override;
    void paintGL() override;

    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    Camera camera_;
    Grid grid_;
    bool ready_ = false;
    QString glVersion_;
    QString glRenderer_;

    QPoint lastMouse_;
    bool orbiting_ = false;
    bool panning_ = false;
};
