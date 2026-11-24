// Headless render check. Creates a real GL context on an offscreen surface,
// draws the grid and axes into an FBO with the same Camera and Grid used by the
// app, and asserts that the expected geometry shows up with the expected
// colours — at several zoom levels, and with the view panned off the origin.
//
// Run with QT_QPA_PLATFORM=offscreen (ctest sets this). Writes one PNG per case.

#include <QGuiApplication>
#include <QImage>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions_3_3_Core>
#include <QSurfaceFormat>

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include <glm/glm.hpp>

#include "render/Camera.h"
#include "render/Grid.h"

namespace {

constexpr int kWidth = 1280;
constexpr int kHeight = 800;
constexpr QRgb kClear = qRgb(236, 241, 245);

int fail(const char* message)
{
    std::printf("render_smoke: FAIL - %s\n", message);
    std::fflush(stdout);
    return 1;
}

enum class Axis { X, Y, Z };

/// Project a world point through the camera; false when it lands off-screen.
bool projectToPixel(const glm::mat4& viewProjection, const glm::dvec3& world, int& outX,
                    int& outY)
{
    const glm::vec4 clip = viewProjection * glm::vec4(world, 1.0);
    if (clip.w <= 0.0) return false;
    const glm::vec3 ndc = glm::vec3(clip) / clip.w;
    if (ndc.x < -1.0f || ndc.x > 1.0f || ndc.y < -1.0f || ndc.y > 1.0f) return false;
    outX = static_cast<int>((ndc.x * 0.5f + 0.5f) * static_cast<float>(kWidth));
    outY = static_cast<int>((1.0f - (ndc.y * 0.5f + 0.5f)) * static_cast<float>(kHeight));
    return true;
}

/// A thin 1px line may land on either of two pixels; look at the 3x3 neighbourhood.
bool axisColourNear(const QImage& image, int px, int py, Axis axis)
{
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const int x = px + dx;
            const int y = py + dy;
            if (x < 0 || y < 0 || x >= image.width() || y >= image.height()) continue;
            const QRgb pixel = image.pixel(x, y);
            int dominant = qBlue(pixel);
            int other1 = qRed(pixel);
            int other2 = qGreen(pixel);
            if (axis == Axis::X) {
                dominant = qRed(pixel);
                other1 = qGreen(pixel);
                other2 = qBlue(pixel);
            } else if (axis == Axis::Y) {
                dominant = qGreen(pixel);
                other1 = qRed(pixel);
                other2 = qBlue(pixel);
            }
            if (dominant > 70 && dominant - other1 > 40 && dominant - other2 > 40) return true;
        }
    }
    return false;
}

void renderFrame(QOpenGLFunctions_3_3_Core& gl, Grid& grid, const Camera& camera)
{
    gl.glViewport(0, 0, kWidth, kHeight);
    gl.glClearColor(0.925f, 0.945f, 0.960f, 1.0f);
    gl.glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    gl.glEnable(GL_DEPTH_TEST);
    gl.glDepthFunc(GL_LEQUAL);
    gl.glEnable(GL_BLEND);
    gl.glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    gl.glLineWidth(1.0f);

    grid.draw(&gl, camera.viewProjection(), camera.target(), camera.distance());
    gl.glFinish();
}

/// Pixels that differ from the clear colour, i.e. everything actually drawn.
long drawnPixels(const QImage& rgb)
{
    long drawn = 0;
    for (int y = 0; y < rgb.height(); ++y) {
        const auto* line = reinterpret_cast<const QRgb*>(rgb.constScanLine(y));
        for (int x = 0; x < rgb.width(); ++x) {
            const int delta = std::abs(qRed(line[x]) - qRed(kClear)) +
                              std::abs(qGreen(line[x]) - qGreen(kClear)) +
                              std::abs(qBlue(line[x]) - qBlue(kClear));
            if (delta > 6) ++drawn;
        }
    }
    return drawn;
}

/// The grid should always show a sane number of cells across the view.
bool spacingStaysUsable()
{
    constexpr double kTanHalfFov = 0.3153;  // tan(35 degrees / 2)
    for (double distance = 0.05; distance < 20000.0; distance *= 1.7) {
        const double visibleHeight = 2.0 * distance * kTanHalfFov;
        const double cells = visibleHeight / Grid::spacingFor(distance);
        if (cells < 15.0 || cells > 60.0) {
            std::printf("render_smoke: spacing %g at distance %g gives %g cells\n",
                        Grid::spacingFor(distance), distance, cells);
            return false;
        }
    }
    return true;
}

}  // namespace

int main(int argc, char** argv)
{
    QSurfaceFormat format;
    format.setRenderableType(QSurfaceFormat::OpenGL);
    format.setVersion(3, 3);
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setDepthBufferSize(24);
    QSurfaceFormat::setDefaultFormat(format);

    QGuiApplication app(argc, argv);

    if (!spacingStaysUsable()) return fail("grid spacing left the usable range");

    QOffscreenSurface surface;
    surface.setFormat(format);
    surface.create();
    if (!surface.isValid()) return fail("could not create an offscreen surface");

    QOpenGLContext context;
    context.setFormat(format);
    if (!context.create() || !context.makeCurrent(&surface))
        return fail("could not create a GL context");

    QOpenGLFunctions_3_3_Core gl;
    if (!gl.initializeOpenGLFunctions()) return fail("OpenGL 3.3 core is unavailable");

    std::printf("render_smoke: GL %s | %s\n",
                reinterpret_cast<const char*>(gl.glGetString(GL_VERSION)),
                reinterpret_cast<const char*>(gl.glGetString(GL_RENDERER)));

    QOpenGLFramebufferObjectFormat fboFormat;
    fboFormat.setAttachment(QOpenGLFramebufferObject::CombinedDepthStencil);
    QOpenGLFramebufferObject fbo(kWidth, kHeight, fboFormat);
    if (!fbo.isValid()) return fail("could not create the framebuffer object");
    if (!fbo.bind()) return fail("could not bind the framebuffer object");

    Grid grid;
    if (!grid.initialize(&gl)) return fail("grid shaders failed to build");

    // --- Axis colours at the default view ------------------------------------
    Camera camera;
    camera.setViewport(kWidth, kHeight);
    renderFrame(gl, grid, camera);

    const QImage defaultFrame = fbo.toImage().convertToFormat(QImage::Format_RGB32);
    defaultFrame.save(QStringLiteral("render_smoke.png"));

    const glm::mat4 viewProjection = camera.viewProjection();
    struct Probe {
        Axis axis;
        glm::dvec3 world;
        const char* label;
    };
    const Probe probes[] = {
        {Axis::X, {30.0, 0.0, 0.0}, "X axis at (30,0,0)"},
        {Axis::Y, {0.0, 45.0, 0.0}, "Y axis at (0,45,0)"},
        {Axis::Z, {0.0, 0.0, 8.0}, "Z axis at (0,0,8)"},
    };

    bool ok = true;
    for (const Probe& probe : probes) {
        int px = 0;
        int py = 0;
        if (!projectToPixel(viewProjection, probe.world, px, py)) {
            std::printf("render_smoke: %s projects off-screen\n", probe.label);
            ok = false;
            continue;
        }
        const bool found = axisColourNear(defaultFrame, px, py, probe.axis);
        std::printf("render_smoke: %-22s -> pixel (%d,%d): %s\n", probe.label, px, py,
                    found ? "ok" : "MISSING");
        ok = ok && found;
    }

    const long defaultDrawn = drawnPixels(defaultFrame);
    std::printf("render_smoke: default view, %ld drawn pixels\n", defaultDrawn);
    if (defaultDrawn < 20000) {
        std::printf("render_smoke: grid appears not to have been drawn\n");
        ok = false;
    }

    // --- The grid must survive zooming in and panning -------------------------
    // Regression test: the grid used to be built around the world origin with a
    // radius proportional to the camera distance, so zooming in shrank it to
    // nothing and panning away removed it entirely.
    struct Case {
        const char* label;
        glm::dvec3 target;
        double distance;
        long minPixels;
        const char* file;
    };
    const Case cases[] = {
        {"zoomed to distance 10", {0.0, 0.0, 0.0}, 10.0, 20000, "render_zoom_10.png"},
        {"zoomed to distance 1", {0.0, 0.0, 0.0}, 1.0, 20000, "render_zoom_1.png"},
        {"zoomed to distance 0.1", {0.0, 0.0, 0.0}, 0.1, 20000, "render_zoom_0.1.png"},
        {"zoomed to distance 0.01", {0.0, 0.0, 0.0}, 0.01, 20000, "render_zoom_0.01.png"},
        {"panned to (500,500)", {500.0, 500.0, 0.0}, 2.0, 20000, "render_panned.png"},
    };

    for (const Case& testCase : cases) {
        camera.setTarget(testCase.target);
        camera.setDistance(testCase.distance);
        renderFrame(gl, grid, camera);

        const QImage frame = fbo.toImage().convertToFormat(QImage::Format_RGB32);
        frame.save(QString::fromLatin1(testCase.file));

        const long drawn = drawnPixels(frame);
        const bool enough = drawn >= testCase.minPixels;
        std::printf("render_smoke: %-24s %ld drawn pixels: %s\n", testCase.label, drawn,
                    enough ? "ok" : "TOO EMPTY");
        ok = ok && enough;
    }

    std::printf("render_smoke: %s\n", ok ? "PASS" : "FAIL");
    std::fflush(stdout);
    return ok ? 0 : 1;
}
