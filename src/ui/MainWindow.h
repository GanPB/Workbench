#pragma once

#include <QList>
#include <QMainWindow>
#include <QString>

class Viewport;
class QAction;
class QComboBox;
class QEvent;
class QFrame;
class QGridLayout;
class QLabel;
class QLineEdit;
class QToolButton;

enum class ToolKind;

/// Application shell: menus, tool bar, measurements box, status bar, and the
/// 3D viewport as the central widget.
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);

    Viewport* viewport() const { return viewport_; }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void newDocument();
    void openDocument();
    void saveDocument();
    void saveDocumentAs();
    void showGroups();
    void resetView();
    void zoomExtents();
    void onMeasurementsEntered();
    void onMeasurementTyped(const QString& text);
    void onMeasurementBackspace();
    void onMeasurementsEdited(const QString& text);
    void onUnitsChanged(int index);
    void refreshStatus();
    void about();

private:
    void createActions();
    void createMenus();
    void createToolBar();
    void layoutToolPalette();
    void createBottomBar();
    void setProjection(bool orthographic);
    void activateTool(ToolKind tool);
    void updateMeasurementPreview();

    Viewport* viewport_ = nullptr;
    /// The floating tool palette, a child of the viewport so it overlays the
    /// scene instead of taking a column of its own.
    QFrame* toolPalette_ = nullptr;
    QGridLayout* paletteLayout_ = nullptr;
    QList<QToolButton*> paletteButtons_;
    /// Column count the palette is currently arranged in, so a resize only
    /// rebuilds the grid when the arrangement actually has to change.
    int paletteColumns_ = 0;
    int paletteRows_ = 0;
    QString currentPath_;
    QLineEdit* measurements_ = nullptr;
    QComboBox* units_ = nullptr;
    QLabel* modeLabel_ = nullptr;
    QAction* lineAct_ = nullptr;
    QAction* rectangleAct_ = nullptr;
    QAction* pushPullAct_ = nullptr;
    /// Tool shortcuts, disabled while the Text tool is running so letters can
    /// be typed into a label instead of switching tools.
    QList<QAction*> shortcutActions_;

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
