#include <QApplication>
#include <QSurfaceFormat>

#include "ui/AppStyle.h"
#include "ui/MainWindow.h"

namespace {

/// Requested before the QApplication exists: QOpenGLWidget takes the context
/// format from here, so this must run before any widget is created.
void configureSurfaceFormat()
{
    QSurfaceFormat format;
    format.setRenderableType(QSurfaceFormat::OpenGL);
    format.setVersion(3, 3);
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setDepthBufferSize(24);
    format.setStencilBufferSize(8);
    format.setSamples(4);  // MSAA, so line work does not shimmer
    format.setSwapInterval(1);
    QSurfaceFormat::setDefaultFormat(format);
}

}  // namespace

int main(int argc, char** argv)
{
    configureSurfaceFormat();

    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Workbench"));
    QApplication::setApplicationVersion(QStringLiteral(WORKBENCH_VERSION));
    QApplication::setOrganizationName(QStringLiteral("Workbench"));
    applyAppStyle(app);

    MainWindow window;
    window.resize(1280, 800);
    window.show();

    return app.exec();
}
