// Headless render check. Creates a real GL context on an offscreen surface,
// draws the grid and axes into an FBO with the same Camera used by the app,
// and asserts that the expected geometry shows up with the expected colours.
//
// Run with QT_QPA_PLATFORM=offscreen (ctest sets this). Writes
// render_smoke.png for eyeballing.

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

int fail(const char* message)
{
    std::printf("render_smoke: FAIL - %s\n", message);
    std::fflush(stdout);
    return 1;
}

enum class Axis { X, Y, Z };

/// Project a world point through the camera; false when it lands off-screen.
bool projectToPixel(const glm::mat4& viewProjection, const glm::dvec3& world, int width,
                    int height, int& outX, int& outY)
{
    const glm::vec4 clip = viewProjection * glm::vec4(world, 1.0);
    if (clip.w <= 0.0) return false;
    const glm::vec3 ndc = glm::vec3(clip) / clip.w;
    if (ndc.x < -1.0f || ndc.x > 1.0f || ndc.y < -1.0f || ndc.y > 1.0f) return false;
    outX = static_cast<int>((ndc.x * 0.5f + 0.5f) * static_cast<float>(width));
    outY = static_cast<int>((1.0f - (ndc.y * 0.5f + 0.5f)) * static_cast<float>(height));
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
            const int r = qRed(pixel);
            const int g = qGreen(pixel);
            const int b = qBlue(pixel);
            int dominant = b;
            int other1 = r;
            int other2 = g;
            if (axis == Axis::X) {
                dominant = r;
                other1 = g;
                other2 = b;
            } else if (axis == Axis::Y) {
                dominant = g;
                other1 = r;
                other2 = b;
            }
            if (dominant > 70 && dominant - other1 > 40 && dominant - other2 > 40) return true;
        }
    }
    return false;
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

    gl.glViewport(0, 0, kWidth, kHeight);
    gl.glClearColor(0.925f, 0.945f, 0.960f, 1.0f);
    gl.glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    gl.glEnable(GL_DEPTH_TEST);
    gl.glDepthFunc(GL_LEQUAL);
    gl.glEnable(GL_BLEND);
    gl.glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    gl.glLineWidth(1.0f);

    Grid grid;
    if (!grid.initialize(&gl)) return fail("grid shaders failed to build");

    Camera camera;
    camera.setViewport(kWidth, kHeight);

    grid.draw(&gl, camera.viewProjection(), camera.distance());
    gl.glFinish();

    const QImage image = fbo.toImage().convertToFormat(QImage::Format_RGB32);
    if (image.width() != kWidth || image.height() != kHeight)
        return fail("framebuffer readback had the wrong size");

    // The ground plane covers the whole frame, so compare against the known
    // clear colour rather than sampling a "background" pixel.
    const QRgb clear = qRgb(236, 241, 245);
    long drawn = 0;
    for (int y = 0; y < image.height(); ++y) {
        const auto* line = reinterpret_cast<const QRgb*>(image.constScanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const int delta = std::abs(qRed(line[x]) - qRed(clear)) +
                              std::abs(qGreen(line[x]) - qGreen(clear)) +
                              std::abs(qBlue(line[x]) - qBlue(clear));
            if (delta > 6) ++drawn;
        }
    }

    image.save(QStringLiteral("render_smoke.png"));

    // Sample each axis at a point that should be comfortably on screen and
    // check that the projected pixel really carries that axis's colour.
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

    bool allAxes = true;
    for (const Probe& probe : probes) {
        int px = 0;
        int py = 0;
        if (!projectToPixel(viewProjection, probe.world, kWidth, kHeight, px, py)) {
            std::printf("render_smoke: %s projects off-screen\n", probe.label);
            allAxes = false;
            continue;
        }
        const bool found = axisColourNear(image, px, py, probe.axis);
        std::printf("render_smoke: %-22s -> pixel (%d,%d): %s\n", probe.label, px, py,
                    found ? "ok" : "MISSING");
        allAxes = allAxes && found;
    }

    const bool enoughPixels = drawn > 20000;
    std::printf("render_smoke: %ld non-background pixels\n", drawn);
    if (!enoughPixels) std::printf("render_smoke: grid appears not to have been drawn\n");

    const bool ok = allAxes && enoughPixels;
    std::printf("render_smoke: %s\n", ok ? "PASS" : "FAIL");
    std::fflush(stdout);
    return ok ? 0 : 1;
}
