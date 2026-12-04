#include "AppStyle.h"

#include <QApplication>
#include <QColor>
#include <QComboBox>
#include <QGuiApplication>
#include <QListView>
#include <QPalette>
#include <QString>

#include <algorithm>

namespace {

/// The colours the panels already used, gathered in one place so a menu and a
/// panel cannot drift apart: #273449 ink, #526176 muted text, #d7dfea borders,
/// #f7f9fc panels, and the tool palette's blue #3a60a8 with its #dce6f5 hover.
QString appStyleSheet(int chromeTranslucency)
{
    // The bar's background is white at an alpha the preference names, so the
    // window's own #eef1f6 shows through it by that much.
    const int transparency = std::clamp(chromeTranslucency, 0, 100);
    const int barAlpha = 255 - (255 * transparency + 50) / 100;

    return QStringLiteral(
        // --- Windows, menus, status bar, tooltips ---------------------------
        "QMainWindow, QDialog { background: #eef1f6; color: #273449; }"
        // QMessageBox can inherit a high-contrast/platform text colour while
        // the stylesheet supplies its light dialog surface (notably on Windows).
        "QMessageBox { background: #eef1f6; color: #273449; }"
        "QMessageBox QLabel { color: #273449; background: transparent; }"
        "QDialog QLabel { color: #273449; }"
        // Set text colours without replacing native combo/spin controls or their
        // arrows; Windows may otherwise supply a light foreground on a light
        // platform surface.
        "QComboBox, QSpinBox, QDoubleSpinBox, QCheckBox, QRadioButton { color: #273449; }"
        "QComboBox QAbstractItemView { background: #ffffff; color: #273449;"
        "  selection-background-color: #dce6f5; selection-color: #273449; }"
        "QMenuBar { background: #ffffff; color: #273449; border-bottom: 1px solid #e6ecf4; }"
        "QMenuBar::item { background: transparent; padding: 4px 10px; border-radius: 4px; }"
        "QMenuBar::item:selected { background: #dce6f5; }"
        "QMenu { background: #ffffff; border: 1px solid #d7dfea; padding: 4px; }"
        "QMenu::item { padding: 5px 24px 5px 20px; border-radius: 4px; color: #273449; }"
        "QMenu::item:selected { background: #dce6f5; }"
        "QMenu::item:disabled { color: #9aa7b8; }"
        "QMenu::separator { height: 1px; background: #e6ecf4; margin: 4px 8px; }"
        // Slightly translucent by default, so the bar reads as a sheet laid over
        // the window rather than another solid strip; the menus above it stay
        // opaque. Preferences sets the percentage.
        "QToolBar { background: rgba(255, 255, 255, %1); border: none;"
        "  border-bottom: 1px solid #e6ecf4; padding: 3px 6px; spacing: 2px; }"
        "QToolBar::separator { background: #e6ecf4; width: 1px; margin: 5px 6px; }"
        "QToolBar QToolButton { background: transparent; border: 1px solid transparent;"
        "  border-radius: 6px; padding: 3px; }"
        "QToolBar QToolButton:hover { background: #dce6f5; }"
        "QToolBar QToolButton:pressed { background: #cfdcef; }"
        "QToolBar QToolButton:disabled { background: transparent; }"
        "QStatusBar { background: #ffffff; color: #526176; border-top: 1px solid #e6ecf4; }"
        "QStatusBar::item { border: none; }"
        // The strip under the canvas, so the units and the measurements box read
        // as chrome rather than floating on the drawing.
        "#bottomBar { background: #ffffff; border-top: 1px solid #e6ecf4; }"
        "#bottomBar QLabel { color: #526176; }"
        "QToolTip { background: #273449; color: #ffffff; border: 1px solid #1c2534;"
        "  padding: 3px 6px; }"

        // --- Text inputs ----------------------------------------------------
        // Only the plain text fields are restyled. A spin box or a combo box
        // draws step buttons and a drop-down arrow as sub-controls, and styling
        // the field removes them unless each arrow is supplied as an image, so
        // those keep the platform's own look rather than losing their arrows.
        "QLineEdit, QKeySequenceEdit {"
        "  background: #ffffff; color: #273449; border: 1px solid #cfd9e6;"
        "  border-radius: 6px; padding: 3px 6px;"
        "  selection-background-color: #b8cdec; selection-color: #1c2534; }"
        "QLineEdit:focus, QKeySequenceEdit:focus { border: 1px solid #3a60a8; }"
        "QLineEdit:disabled { background: #f2f5fa; color: #9aa7b8; }"

        // --- Buttons --------------------------------------------------------
        "QPushButton { background: #eef3fb; color: #2b3a51; border: 1px solid #cfd9e6;"
        "  border-radius: 7px; padding: 4px 12px; }"
        "QPushButton:hover { background: #dce6f5; }"
        "QPushButton:pressed { background: #cfdcef; }"
        "QPushButton:default { border: 1px solid #3a60a8; }"
        "QPushButton:disabled { color: #9aa7b8; background: #f2f5fa; }"

        // --- Cards and lists ------------------------------------------------
        "QGroupBox { background: #ffffff; border: 1px solid #d7dfea; border-radius: 10px;"
        "  margin-top: 12px; padding: 12px 10px 8px 10px; color: #273449;"
        "  font-weight: 600; }"
        "QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left;"
        "  left: 10px; padding: 0 4px; }"
        "QListWidget, QTableWidget, QTreeWidget { background: #ffffff; color: #273449;"
        "  border: 1px solid #d7dfea; border-radius: 8px; }"
        "QHeaderView::section { background: #f2f5fa; color: #526176; border: none;"
        "  border-bottom: 1px solid #d7dfea; padding: 4px 8px; }"
        "QTableWidget QTableCornerButton::section { background: #f2f5fa; border: none; }"

        // --- Scroll bars ----------------------------------------------------
        "QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }"
        "QScrollBar::handle:vertical { background: #c8d3e2; border-radius: 5px;"
        "  min-height: 24px; }"
        "QScrollBar::handle:vertical:hover { background: #aebdd1; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
        "QScrollBar:horizontal { background: transparent; height: 10px; margin: 2px; }"
        "QScrollBar::handle:horizontal { background: #c8d3e2; border-radius: 5px;"
        "  min-width: 24px; }"
        "QScrollBar::handle:horizontal:hover { background: #aebdd1; }"
        "QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }"
        "QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }")
        .arg(barAlpha);
}

/// The same colours as the stylesheet, as a palette. Only the roles a control
/// paints itself with matter here, but the border and shadow roles are filled in
/// too so a native-drawn frame does not pick up a grey from the platform theme.
QPalette buildLightPalette()
{
    QPalette palette;
    palette.setColor(QPalette::Window, QColor(238, 241, 246));
    palette.setColor(QPalette::WindowText, QColor(39, 52, 73));
    palette.setColor(QPalette::Base, QColor(255, 255, 255));
    palette.setColor(QPalette::AlternateBase, QColor(247, 249, 252));
    palette.setColor(QPalette::Text, QColor(39, 52, 73));
    palette.setColor(QPalette::Button, QColor(238, 243, 251));
    palette.setColor(QPalette::ButtonText, QColor(43, 58, 81));
    palette.setColor(QPalette::BrightText, QColor(255, 255, 255));
    palette.setColor(QPalette::PlaceholderText, QColor(154, 167, 184));
    palette.setColor(QPalette::Highlight, QColor(58, 96, 168));
    palette.setColor(QPalette::HighlightedText, QColor(255, 255, 255));
    palette.setColor(QPalette::ToolTipBase, QColor(39, 52, 73));
    palette.setColor(QPalette::ToolTipText, QColor(255, 255, 255));
    palette.setColor(QPalette::Link, QColor(58, 96, 168));
    palette.setColor(QPalette::Light, QColor(255, 255, 255));
    palette.setColor(QPalette::Midlight, QColor(238, 243, 251));
    palette.setColor(QPalette::Mid, QColor(215, 223, 234));
    palette.setColor(QPalette::Dark, QColor(207, 217, 230));
    palette.setColor(QPalette::Shadow, QColor(154, 167, 184));

    // A disabled field is a pale surface with muted ink, the same as the
    // stylesheet's `QLineEdit:disabled` rule.
    palette.setColor(QPalette::Disabled, QPalette::WindowText, QColor(154, 167, 184));
    palette.setColor(QPalette::Disabled, QPalette::Text, QColor(154, 167, 184));
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(154, 167, 184));
    palette.setColor(QPalette::Disabled, QPalette::Base, QColor(242, 245, 250));
    palette.setColor(QPalette::Disabled, QPalette::Button, QColor(242, 245, 250));
    palette.setColor(QPalette::Disabled, QPalette::Highlight, QColor(220, 230, 245));
    palette.setColor(QPalette::Disabled, QPalette::HighlightedText, QColor(154, 167, 184));
    return palette;
}

}  // namespace

QPalette appLightPalette()
{
    return buildLightPalette();
}

namespace {

/// Watches the application for a palette the platform has replaced — Windows
/// sends one when the system theme changes — and puts the light palette back.
/// The stylesheet cannot draw the native-drawn parts of a control, so once the
/// application palette is dark they go dark inside Workbench's light surfaces.
class LightPaletteKeeper : public QObject {
public:
    using QObject::QObject;

    bool eventFilter(QObject*, QEvent* event) override
    {
        if (event->type() != QEvent::ApplicationPaletteChange) return false;
        // Replacing the palette is what this filter does, so it must not react to
        // its own change.
        static bool restoring = false;
        if (restoring) return false;
        if (QGuiApplication::palette() == appLightPalette()) return false;
        restoring = true;
        QGuiApplication::setPalette(appLightPalette());
        restoring = false;
        return false;
    }
};

}  // namespace

void applyAppStyle(QApplication& app, int chromeTranslucency)
{
    app.setStyleSheet(appStyleSheet(chromeTranslucency));
    // The palette is what the controls the stylesheet does not draw use, and on
    // Windows it is otherwise the system's (dark, when the OS is), which leaves
    // their dark ink on dark fields unreadable. Setting it also means a control
    // added later inherits it rather than the platform's.
    app.setPalette(appLightPalette());

    // Switching the system theme while Workbench runs replaces the application
    // palette, and with it every control the stylesheet leaves alone. The
    // keeper puts the light palette back. Installed once: applyChromeTranslucency
    // re-applies the style whenever the translucency preference changes.
    if (!app.property("wbLightPaletteInstalled").toBool()) {
        app.setProperty("wbLightPaletteInstalled", true);
        app.installEventFilter(new LightPaletteKeeper(&app));
    }
}

void styleComboBoxPopup(QComboBox* combo)
{
    if (!combo) return;

    auto* view = new QListView(combo);
    QPalette comboPalette = appLightPalette();
    for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive,
                                              QPalette::Disabled}) {
        comboPalette.setColor(group, QPalette::Base, QColor(255, 255, 255));
        comboPalette.setColor(group, QPalette::Window, QColor(255, 255, 255));
        comboPalette.setColor(group, QPalette::Button, QColor(255, 255, 255));
        comboPalette.setColor(group, QPalette::Text, QColor(39, 52, 73));
        comboPalette.setColor(group, QPalette::WindowText, QColor(39, 52, 73));
        comboPalette.setColor(group, QPalette::ButtonText, QColor(39, 52, 73));
    }
    combo->setPalette(comboPalette);

    QPalette palette = comboPalette;
    for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive,
                                              QPalette::Disabled}) {
        palette.setColor(group, QPalette::Highlight, QColor(58, 96, 168));
        palette.setColor(group, QPalette::HighlightedText, QColor(255, 255, 255));
    }
    view->setPalette(palette);
    view->setStyleSheet(QStringLiteral(
        "QListView { background: #ffffff; color: #273449; outline: none; }"
        "QListView::item { color: #273449; padding: 4px 8px; min-height: 22px; }"
        "QListView::item:hover { background: #e8edf5; color: #273449; }"
        "QListView::item:selected { background: #3a60a8; color: #ffffff; }"));
    combo->setView(view);
}
