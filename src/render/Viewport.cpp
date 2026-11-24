#include "Viewport.h"

#include <QDebug>
#include <QMouseEvent>
#include <QWheelEvent>

#include <algorithm>

#include "kernel/shapes.h"
#include "kernel/triangulate.h"

Viewport::Viewport(QWidget* parent)
    : QOpenGLWidget(parent)
{
    // Repaint the whole widget every frame: no partial-update bookkeeping
    // while the renderer is still simple.
    setUpdateBehavior(QOpenGLWidget::NoPartialUpdate);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setMinimumSize(320, 240);
}

Viewport::~Viewport()
{
    if (!ready_) return;
    makeCurrent();
    grid_.destroy(this);
    meshRenderer_.destroy(this);
    doneCurrent();
}

void Viewport::initializeGL()
{
    // Headless platforms (Qt's "offscreen" plugin) cannot back a QOpenGLWidget
    // with a real context; bail out instead of calling through null pointers.
    if (!initializeOpenGLFunctions()) {
        const QString reason = tr("OpenGL 3.3 core is not available on this system.");
        qWarning() << "Viewport:" << reason;
        ready_ = false;
        emit initializationFailed(reason);
        return;
    }

    glVersion_ = QString::fromLatin1(reinterpret_cast<const char*>(glGetString(GL_VERSION)));
    glRenderer_ = QString::fromLatin1(reinterpret_cast<const char*>(glGetString(GL_RENDERER)));
    qInfo().noquote() << "OpenGL" << glVersion_ << "|" << glRenderer_;

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_CULL_FACE);

    ready_ = grid_.initialize(this);
    if (!ready_) {
        const QString reason = tr("The viewport shaders failed to compile.");
        qWarning() << "Viewport:" << reason;
        emit initializationFailed(reason);
        return;
    }

    buildScene();
}

void Viewport::resizeGL(int w, int h)
{
    camera_.setViewport(w, h);
}

void Viewport::paintGL()
{
    if (!ready_) return;

    const int pixelWidth = static_cast<int>(width() * devicePixelRatioF());
    const int pixelHeight = static_cast<int>(height() * devicePixelRatioF());
    glViewport(0, 0, std::max(1, pixelWidth), std::max(1, pixelHeight));

    glClearColor(0.925f, 0.945f, 0.960f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glLineWidth(1.0f);

    grid_.draw(this, camera_.viewProjection(), camera_.target(), camera_.distance());

    if (sceneReady_) meshRenderer_.draw(this, camera_.viewProjection());

    // Future: overlay pass for inference graphics and selection.
}

void Viewport::buildScene()
{
    // Placeholder content until the document exists (M3): a 1 m cube standing
    // on the ground plane. Everything below this line is what the document will
    // feed once there is one.
    mesh_ = wb::makeBox(wb::Vec3(-0.5, -0.5, 0.0), wb::Vec3(0.5, 0.5, 1.0));

    sceneReady_ = meshRenderer_.initialize(this);
    if (!sceneReady_) {
        const QString reason = tr("The model shaders failed to compile.");
        qWarning() << "Viewport:" << reason;
        emit initializationFailed(reason);
        return;
    }
    meshRenderer_.setMesh(this, wb::triangulate(mesh_));

    if (!framed_) {
        wb::Vec3 min;
        wb::Vec3 max;
        mesh_.bounds(min, max);
        camera_.frame(0.5 * (min + max), 0.5 * glm::length(max - min));
        framed_ = true;
    }
}

void Viewport::zoomExtents()
{
    if (mesh_.vertexCount() == 0) {
        camera_.reset();
    } else {
        wb::Vec3 min;
        wb::Vec3 max;
        mesh_.bounds(min, max);
        camera_.frame(0.5 * (min + max), std::max(0.5 * glm::length(max - min), 1e-3));
    }
    emit viewChanged();
    update();
}

void Viewport::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::MiddleButton) {
        lastMouse_ = event->position().toPoint();
        const bool shift = event->modifiers().testFlag(Qt::ShiftModifier);
        panning_ = shift;
        orbiting_ = !shift;
        event->accept();
        return;
    }
    QOpenGLWidget::mousePressEvent(event);
}

void Viewport::mouseMoveEvent(QMouseEvent* event)
{
    if (orbiting_ || panning_) {
        const QPoint now = event->position().toPoint();
        const double dx = now.x() - lastMouse_.x();
        const double dy = now.y() - lastMouse_.y();
        lastMouse_ = now;

        if (panning_)
            camera_.pan(dx, dy);
        else
            camera_.orbit(dx, dy);

        emit viewChanged();
        update();
        event->accept();
        return;
    }
    QOpenGLWidget::mouseMoveEvent(event);
}

void Viewport::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::MiddleButton && (orbiting_ || panning_)) {
        orbiting_ = false;
        panning_ = false;
        event->accept();
        return;
    }
    QOpenGLWidget::mouseReleaseEvent(event);
}

void Viewport::wheelEvent(QWheelEvent* event)
{
    const double steps = static_cast<double>(event->angleDelta().y()) / 120.0;
    if (steps == 0.0) {
        event->ignore();
        return;
    }

    const QPointF pos = event->position();
    camera_.zoom(steps, glm::dvec2(pos.x(), pos.y()));
    emit viewChanged();
    update();
    event->accept();
}
