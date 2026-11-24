#include "MainWindow.h"

#include <QAction>
#include <QActionGroup>
#include <QDebug>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>
#include <QWidget>

#include "render/Viewport.h"

namespace {

/// Tools the finished app will offer. They are listed now so the shell
/// documents its own scope; each one is wired up in a later milestone.
struct PlannedTool {
    const char* name;
    const char* milestone;
};

const PlannedTool kPlannedTools[] = {
    {"Select", "M3"},
    {"Eraser", "M4"},
    {"Line", "M3"},
    {"Rectangle", "M3"},
    {"Circle", "M4"},
    {"Polygon", "M4"},
    {"Push/Pull", "M4"},
    {"Move", "M5"},
    {"Rotate", "M5"},
    {"Scale", "M5"},
    {"Tape Measure", "M5"},
    {"Offset", "M6"},
    {"Text", "M5"},
};

}  // namespace

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
{
    setWindowTitle(tr("Workbench"));

    viewport_ = new Viewport(this);

    createActions();
    createMenus();
    createToolBar();
    createBottomBar();

    statusBar()->showMessage(
        tr("Middle-drag to orbit  ·  Shift+middle-drag to pan  ·  Wheel to zoom"));

    connect(viewport_, &Viewport::viewChanged, this, &MainWindow::refreshStatus);

    // Deferred: a modal dialog must not open from inside initializeGL.
    connect(viewport_, &Viewport::initializationFailed, this, [this](const QString& reason) {
        QTimer::singleShot(0, this, [this, reason] {
            QMessageBox::critical(this, tr("Workbench"),
                                  tr("The 3D viewport could not start.\n\n%1\n\n"
                                     "Update your graphics driver, or run on a machine with "
                                     "OpenGL 3.3 support.")
                                      .arg(reason));
        });
    });
}

void MainWindow::createActions()
{
    newAct_ = new QAction(tr("&New"), this);
    newAct_->setShortcut(QKeySequence::New);
    newAct_->setEnabled(false);
    newAct_->setStatusTip(tr("Documents and file I/O arrive in M6."));

    openAct_ = new QAction(tr("&Open…"), this);
    openAct_->setShortcut(QKeySequence::Open);
    openAct_->setEnabled(false);
    openAct_->setStatusTip(tr("Documents and file I/O arrive in M6."));

    saveAct_ = new QAction(tr("&Save"), this);
    saveAct_->setShortcut(QKeySequence::Save);
    saveAct_->setEnabled(false);
    saveAct_->setStatusTip(tr("Documents and file I/O arrive in M6."));

    exitAct_ = new QAction(tr("E&xit"), this);
    exitAct_->setShortcut(QKeySequence::Quit);
    connect(exitAct_, &QAction::triggered, this, &QWidget::close);

    perspectiveAct_ = new QAction(tr("&Perspective"), this);
    perspectiveAct_->setCheckable(true);
    perspectiveAct_->setChecked(true);
    connect(perspectiveAct_, &QAction::triggered, this, [this] { setProjection(false); });

    parallelAct_ = new QAction(tr("Pa&rallel"), this);
    parallelAct_->setCheckable(true);
    connect(parallelAct_, &QAction::triggered, this, [this] { setProjection(true); });

    auto* projectionGroup = new QActionGroup(this);
    projectionGroup->addAction(perspectiveAct_);
    projectionGroup->addAction(parallelAct_);

    zoomExtentsAct_ = new QAction(tr("Zoom E&xtents"), this);
    zoomExtentsAct_->setShortcut(QKeySequence(tr("Ctrl+Shift+E")));
    connect(zoomExtentsAct_, &QAction::triggered, this, &MainWindow::zoomExtents);

    resetViewAct_ = new QAction(tr("&Reset View"), this);
    resetViewAct_->setShortcut(QKeySequence(tr("Ctrl+0")));
    connect(resetViewAct_, &QAction::triggered, this, &MainWindow::resetView);

    aboutAct_ = new QAction(tr("&About Workbench"), this);
    connect(aboutAct_, &QAction::triggered, this, &MainWindow::about);
}

void MainWindow::createMenus()
{
    QMenu* fileMenu = menuBar()->addMenu(tr("&File"));
    fileMenu->addAction(newAct_);
    fileMenu->addAction(openAct_);
    fileMenu->addSeparator();
    fileMenu->addAction(saveAct_);
    fileMenu->addSeparator();
    fileMenu->addAction(exitAct_);

    QMenu* editMenu = menuBar()->addMenu(tr("&Edit"));
    auto* undoAct = editMenu->addAction(tr("&Undo"));
    undoAct->setShortcut(QKeySequence::Undo);
    undoAct->setEnabled(false);
    auto* redoAct = editMenu->addAction(tr("&Redo"));
    redoAct->setShortcut(QKeySequence::Redo);
    redoAct->setEnabled(false);

    QMenu* viewMenu = menuBar()->addMenu(tr("&View"));
    viewMenu->addAction(perspectiveAct_);
    viewMenu->addAction(parallelAct_);
    viewMenu->addSeparator();
    viewMenu->addAction(zoomExtentsAct_);
    viewMenu->addAction(resetViewAct_);

    QMenu* helpMenu = menuBar()->addMenu(tr("&Help"));
    helpMenu->addAction(aboutAct_);
}

void MainWindow::createToolBar()
{
    auto* toolBar = addToolBar(tr("Tools"));
    toolBar->setMovable(false);

    for (const PlannedTool& tool : kPlannedTools) {
        auto* action = new QAction(QString::fromUtf8(tool.name), this);
        action->setEnabled(false);
        action->setToolTip(tr("%1 — planned for %2").arg(QString::fromUtf8(tool.name),
                                                          QString::fromUtf8(tool.milestone)));
        toolBar->addAction(action);
    }
}

void MainWindow::createBottomBar()
{
    auto* bar = new QWidget(this);
    auto* layout = new QHBoxLayout(bar);
    layout->setContentsMargins(8, 4, 8, 4);
    layout->setSpacing(6);

    auto* label = new QLabel(tr("Measurements:"), bar);

    measurements_ = new QLineEdit(bar);
    measurements_->setFixedWidth(170);
    measurements_->setAlignment(Qt::AlignRight);
    measurements_->setPlaceholderText(tr("—"));
    measurements_->setToolTip(tr("Exact dimensions. Consumed by the drawing tools in M3."));
    connect(measurements_, &QLineEdit::returnPressed, this,
            &MainWindow::onMeasurementsEntered);

    layout->addStretch(1);
    layout->addWidget(label);
    layout->addWidget(measurements_);

    // A bottom dock area would eat vertical space reserved for the canvas, so
    // the measurements box lives in its own strip under the viewport.
    auto* container = new QWidget(this);
    auto* outer = new QVBoxLayout(container);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(viewport_, 1);
    outer->addWidget(bar);

    setCentralWidget(container);
}

void MainWindow::setProjection(bool orthographic)
{
    viewport_->camera().setOrthographic(orthographic);
    viewport_->update();
    refreshStatus();
}

void MainWindow::resetView()
{
    viewport_->camera().reset();
    viewport_->update();
    refreshStatus();
}

void MainWindow::zoomExtents()
{
    viewport_->zoomExtents();
    refreshStatus();
}

void MainWindow::onMeasurementsEntered()
{
    statusBar()->showMessage(tr("No tool is active yet — numeric input is used by the drawing "
                                "tools from M3 onward."),
                             4000);
    measurements_->clear();
}

void MainWindow::refreshStatus()
{
    const Camera& camera = viewport_->camera();
    const QString mode = camera.orthographic() ? tr("Parallel") : tr("Perspective");
    statusBar()->showMessage(tr("%1  ·  distance %2").arg(mode).arg(camera.distance(), 0, 'f', 1));
}

void MainWindow::about()
{
    QMessageBox::about(this, tr("About Workbench"),
                       tr("<b>Workbench %1</b><br><br>"
                          "A focused 3D sketching tool: draw, push/pull, measure.<br><br>"
                          "Shell milestone (M1) — camera and viewport only.")
                           .arg(QStringLiteral(WORKBENCH_VERSION)));
}
