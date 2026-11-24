#pragma once

#include <QMainWindow>

class Viewport;
class QAction;
class QLabel;
class QLineEdit;

enum class ToolKind;

/// Application shell: menus, tool bar, measurements box, status bar, and the
/// 3D viewport as the central widget.
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);

    Viewport* viewport() const { return viewport_; }

private slots:
    void resetView();
    void zoomExtents();
    void onMeasurementsEntered();
    void refreshStatus();
    void about();

private:
    void createActions();
    void createMenus();
    void createToolBar();
    void createBottomBar();
    void setProjection(bool orthographic);
    void activateTool(ToolKind tool);

    Viewport* viewport_ = nullptr;
    QLineEdit* measurements_ = nullptr;
    QLabel* modeLabel_ = nullptr;
    QAction* lineAct_ = nullptr;
    QAction* rectangleAct_ = nullptr;
    QAction* pushPullAct_ = nullptr;

    QAction* newAct_ = nullptr;
    QAction* openAct_ = nullptr;
    QAction* saveAct_ = nullptr;
    QAction* undoAct_ = nullptr;
    QAction* redoAct_ = nullptr;
    QAction* exitAct_ = nullptr;
    QAction* perspectiveAct_ = nullptr;
    QAction* parallelAct_ = nullptr;
    QAction* zoomExtentsAct_ = nullptr;
    QAction* resetViewAct_ = nullptr;
    QAction* aboutAct_ = nullptr;
};
