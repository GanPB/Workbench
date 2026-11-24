#include "Viewport.h"

#include <QDebug>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QOpenGLContext>
#include <QRegularExpression>
#include <QStringList>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

#include "kernel/triangulate.h"

namespace {

constexpr float kInk[] = {0.13f, 0.14f, 0.17f};

glm::vec3 axisColor(const wb::Vec3& axis)
{
    if (std::abs(axis.x) > 0.5) return {0.78f, 0.16f, 0.16f};
    if (std::abs(axis.y) > 0.5) return {0.16f, 0.62f, 0.22f};
    return {0.15f, 0.32f, 0.80f};
}

glm::vec3 snapColor(wb::SnapKind kind, const wb::Vec3& axis)
{
    switch (kind) {
        case wb::SnapKind::Endpoint: return {0.06f, 0.62f, 0.24f};
        case wb::SnapKind::Midpoint: return {0.02f, 0.62f, 0.72f};
        case wb::SnapKind::OnEdge: return {0.72f, 0.16f, 0.16f};
        case wb::SnapKind::Axis: return axisColor(axis);
        case wb::SnapKind::OnFace: return {0.18f, 0.34f, 0.78f};
        case wb::SnapKind::None: break;
    }
    return {0.30f, 0.32f, 0.36f};
}

void appendLine(std::vector<float>& data, const wb::Vec3& a, const wb::Vec3& b,
                const glm::vec3& color)
{
    const wb::Vec3 points[2] = {a, b};
    for (const wb::Vec3& point : points) {
        data.push_back(static_cast<float>(point.x));
        data.push_back(static_cast<float>(point.y));
        data.push_back(static_cast<float>(point.z));
        data.push_back(color.r);
        data.push_back(color.g);
        data.push_back(color.b);
    }
}

/// Waits for `commit` and returns the parsed value, or -1 when the text is not
/// a positive number. Plain numbers are metres; m, cm and mm suffixes are
/// accepted because typing "250cm" is what people expect.
double parseLength(const QString& text, bool* ok, bool allowNegative = false)
{
    QString trimmed = text.trimmed().toLower();
    double scale = 1.0;

    if (trimmed.endsWith(QLatin1String("mm"))) {
        scale = 0.001;
        trimmed.chop(2);
    } else if (trimmed.endsWith(QLatin1String("cm"))) {
        scale = 0.01;
        trimmed.chop(2);
    } else if (trimmed.endsWith(QLatin1String("m"))) {
        scale = 1.0;
        trimmed.chop(1);
    }

    bool numeric = false;
    const double value = trimmed.trimmed().toDouble(&numeric);
    const bool usable = allowNegative ? (value != 0.0) : (value > 0.0);
    *ok = numeric && std::isfinite(value) && usable;
    return value * scale;
}

}  // namespace

Viewport::Viewport(QWidget* parent)
    : QOpenGLWidget(parent),
      lineTool_(document_),
      rectangleTool_(document_),
      pushPullTool_(document_)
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

    ready_ = grid_.initialize(this) && meshRenderer_.initialize(this);
    if (!ready_) {
        const QString reason = tr("The viewport shaders failed to compile.");
        qWarning() << "Viewport:" << reason;
        emit initializationFailed(reason);
        return;
    }

    rebuildModel();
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

    grid_.draw(this, camera_.viewProjection(), camera_.target(), camera_.viewHeight());

    const glm::mat4 viewProjection = camera_.viewProjection();
    meshRenderer_.draw(this, viewProjection);
    meshRenderer_.drawOverlay(this, viewProjection);
}

// ---------------------------------------------------------------------------
// Document and rendering
// ---------------------------------------------------------------------------

void Viewport::rebuildModel()
{
    if (!ready_) return;

    // initializeGL already holds the context; drawing input does not.
    const bool borrowed = QOpenGLContext::currentContext() != context();
    if (borrowed) makeCurrent();

    wb::RenderMesh render = wb::triangulate(document_.mesh());
    for (const wb::Segment& segment : document_.looseEdges()) {
        const wb::Vec3 points[2] = {segment.a, segment.b};
        for (const wb::Vec3& point : points) {
            render.linePositions.push_back(static_cast<float>(point.x));
            render.linePositions.push_back(static_cast<float>(point.y));
            render.linePositions.push_back(static_cast<float>(point.z));
        }
    }

    meshRenderer_.setMesh(this, render, highlightedFace_);
    if (borrowed) doneCurrent();

    emit documentChanged();
    update();
}

void Viewport::zoomExtents()
{
    if (document_.empty()) {
        camera_.reset();
    } else {
        wb::Vec3 min;
        wb::Vec3 max;
        document_.bounds(min, max);
        camera_.frame(0.5 * (min + max), std::max(0.5 * glm::length(max - min), 1e-3));
    }
    emit viewChanged();
    update();
}

// ---------------------------------------------------------------------------
// Tools
// ---------------------------------------------------------------------------

const wb::SnapHit& Viewport::activeSnap() const
{
    static const wb::SnapHit kNone;
    if (tool_ == ToolKind::Line) return lineTool_.snap();
    if (tool_ == ToolKind::Rectangle) return rectangleTool_.snap();
    return kNone;  // push/pull has no snap marker
}

const std::vector<wb::Vec3>& Viewport::activePreview() const
{
    static const std::vector<wb::Vec3> kNone;
    if (tool_ == ToolKind::Line) return lineTool_.previewLines();
    if (tool_ == ToolKind::Rectangle) return rectangleTool_.previewLines();
    if (tool_ == ToolKind::PushPull) return pushPullTool_.previewLines();
    return kNone;
}

int Viewport::highlightFace() const
{
    return tool_ == ToolKind::PushPull ? pushPullTool_.highlightFace() : -1;
}

void Viewport::updateHighlight()
{
    const int face = highlightFace();
    if (face == highlightedFace_) return;
    highlightedFace_ = face;
    if (ready_) rebuildModel();
}

void Viewport::setTool(ToolKind tool)
{
    lineTool_.activate();
    rectangleTool_.activate();
    pushPullTool_.activate();
    tool_ = tool;
    highlightedFace_ = -1;
    setCursor(tool_ == ToolKind::None ? Qt::ArrowCursor : Qt::CrossCursor);
    rebuildModel();
    updateOverlay();
    emitToolStatus();
    update();
}

void Viewport::cancelTool()
{
    lineTool_.cancel();
    rectangleTool_.cancel();
    pushPullTool_.cancel();
    updateHighlight();
    updateOverlay();
    emitToolStatus();
    update();
}

bool Viewport::undo()
{
    if (!document_.undo()) return false;

    lineTool_.activate();
    rectangleTool_.activate();
    pushPullTool_.activate();
    highlightedFace_ = -1;

    rebuildModel();
    updateOverlay();
    emitToolStatus();
    return true;
}

bool Viewport::redo()
{
    if (!document_.redo()) return false;

    lineTool_.activate();
    rectangleTool_.activate();
    pushPullTool_.activate();
    highlightedFace_ = -1;

    rebuildModel();
    updateOverlay();
    emitToolStatus();
    return true;
}

wb::InferQuery Viewport::inferQueryAt(const QPointF& position) const
{
    wb::InferQuery query;
    query.mesh = &document_.mesh();
    query.segments = &document_.looseEdges();
    query.camera = &camera_;

    // Mouse events are in logical pixels; the camera works in its own pixel
    // space, which is the same on a 1x display and possibly not on HiDPI.
    const glm::dvec2 viewport = camera_.viewportSize();
    const double sx = viewport.x / std::max(1.0, static_cast<double>(width()));
    const double sy = viewport.y / std::max(1.0, static_cast<double>(height()));
    query.screen = {position.x() * sx, position.y() * sy};
    return query;
}

void Viewport::hoverTool(const QPointF& position)
{
    if (tool_ == ToolKind::None) return;

    const wb::InferQuery query = inferQueryAt(position);
    if (tool_ == ToolKind::Line)
        lineTool_.hover(query);
    else if (tool_ == ToolKind::Rectangle)
        rectangleTool_.hover(query);
    else
        pushPullTool_.hover(query);

    updateHighlight();
    updateOverlay();
    emitToolStatus();
    update();
}

void Viewport::updateOverlay()
{
    if (!ready_) return;

    std::vector<float> overlay;
    if (tool_ != ToolKind::None) {
        const wb::SnapHit& snap = activeSnap();
        const std::vector<wb::Vec3>& preview = activePreview();

        glm::vec3 color(kInk[0], kInk[1], kInk[2]);
        if (snap.valid && snap.kind == wb::SnapKind::Axis) color = axisColor(snap.axis);

        for (std::size_t i = 0; i + 1 < preview.size(); i += 2)
            appendLine(overlay, preview[i], preview[i + 1], color);

        if (snap.valid) {
            // A screen-sized cross on the snap point, coloured by what it is.
            const double size = 5.0 * camera_.worldPerPixel();
            const glm::vec3 marker = snapColor(snap.kind, snap.axis);
            const wb::Vec3 point = snap.point;
            appendLine(overlay, point - wb::Vec3(size, 0.0, 0.0),
                       point + wb::Vec3(size, 0.0, 0.0), marker);
            appendLine(overlay, point - wb::Vec3(0.0, size, 0.0),
                       point + wb::Vec3(0.0, size, 0.0), marker);
            appendLine(overlay, point - wb::Vec3(0.0, 0.0, size),
                       point + wb::Vec3(0.0, 0.0, size), marker);
        }
    }

    const bool borrowed = QOpenGLContext::currentContext() != context();
    if (borrowed) makeCurrent();
    meshRenderer_.setOverlay(this, overlay);
    if (borrowed) doneCurrent();
}

void Viewport::emitToolStatus()
{
    if (tool_ == ToolKind::None) {
        emit toolStatusChanged(tr("Middle-drag to orbit  ·  Shift+middle-drag to pan  ·  "
                                  "Wheel to zoom"));
        return;
    }

    const std::string prompt = tool_ == ToolKind::Line       ? lineTool_.prompt()
                               : tool_ == ToolKind::Rectangle ? rectangleTool_.prompt()
                                                             : pushPullTool_.prompt();
    QString status = QString::fromStdString(prompt);

    const wb::SnapHit& snap = activeSnap();
    if (snap.valid) {
        status += tr("  ·  %1").arg(QString::fromLatin1(wb::snapLabel(snap.kind)));
        status += tr(" (inferred)");
    }
    emit toolStatusChanged(status);
}

bool Viewport::submitMeasurement(const QString& text, QString* error)
{
    const auto fail = [error](const QString& message) {
        if (error) *error = message;
        return false;
    };

    if (tool_ == ToolKind::None) return fail(tr("No drawing tool is active."));

    const QStringList parts =
        text.split(QRegularExpression(QStringLiteral("[\\s,;xX]+")), Qt::SkipEmptyParts);
    if (parts.isEmpty()) return fail(tr("Type a number first."));

    const bool signedInput = tool_ == ToolKind::PushPull;
    std::vector<double> values;
    for (const QString& part : parts) {
        bool ok = false;
        const double value = parseLength(part, &ok, signedInput);
        if (!ok) return fail(tr("\"%1\" is not a usable length.").arg(part));
        values.push_back(value);
    }

    bool changed = false;
    if (tool_ == ToolKind::Line) {
        if (values.size() != 1) return fail(tr("The line tool takes a single length."));
        if (!lineTool_.hasAnchor()) return fail(tr("Click a start point first."));
        changed = lineTool_.applyLength(values.front());
    } else if (tool_ == ToolKind::Rectangle) {
        if (values.size() != 2) return fail(tr("Type width,depth — for example 2.5,1.2"));
        if (!rectangleTool_.hasCorner()) return fail(tr("Click the first corner first."));
        changed = rectangleTool_.applySize(values[0], values[1]);
    } else {
        if (values.size() != 1)
            return fail(tr("Push/Pull takes a single distance — negative pushes in."));
        if (!pushPullTool_.hasFace()) return fail(tr("Click a face first."));
        changed = pushPullTool_.applyDistance(values.front());
    }

    if (!changed) return fail(tr("Those dimensions were not usable."));

    rebuildModel();
    updateHighlight();
    updateOverlay();
    emitToolStatus();
    return true;
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------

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

    if (event->button() == Qt::LeftButton && tool_ != ToolKind::None) {
        const wb::InferQuery query = inferQueryAt(event->position());        const bool changed = tool_ == ToolKind::Line        ? lineTool_.click(query)
                             : tool_ == ToolKind::Rectangle ? rectangleTool_.click(query)
                                                            : pushPullTool_.click(query);
        if (changed) rebuildModel();
        updateHighlight();
        updateOverlay();
        emitToolStatus();
        update();
        event->accept();
        return;
    }

    if (event->button() == Qt::RightButton && tool_ != ToolKind::None) {
        cancelTool();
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

    hoverTool(event->position());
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
    const glm::dvec2 viewport = camera_.viewportSize();
    const double sx = viewport.x / std::max(1.0, static_cast<double>(width()));
    const double sy = viewport.y / std::max(1.0, static_cast<double>(height()));
    camera_.zoom(steps, glm::dvec2(pos.x() * sx, pos.y() * sy));
    emit viewChanged();
    update();
    event->accept();
}

void Viewport::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape && tool_ != ToolKind::None) {
        cancelTool();
        event->accept();
        return;
    }
    QOpenGLWidget::keyPressEvent(event);
}
