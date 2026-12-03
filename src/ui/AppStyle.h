#pragma once

class QApplication;
class QComboBox;

/// How much of the window shows through the command bar, as a percentage of
/// transparency: 0 draws it solid. The tool palette takes the same number, so
/// the two bars always agree; see MainWindow::applyChromeTranslucency.
inline constexpr int kDefaultChromeTranslucency = 20;

/// Applies Workbench's own look to the whole application: one palette of ink,
/// muted text, borders and the palette's blue, used by the menus, the status
/// bar, buttons, inputs, group boxes, lists and scroll bars.
///
/// The panels and the floating tool palettes keep their own stylesheets, which
/// are more specific and win over this one. This is the floor, not the ceiling:
/// anything that would otherwise be the platform's default grey comes from here.
///
/// `chromeTranslucency` is the percentage of the window left visible through the
/// command bar (0-100). The menus, the status bar and the bottom strip stay
/// opaque whatever it is.
void applyAppStyle(QApplication& app, int chromeTranslucency = kDefaultChromeTranslucency);

/// Gives combo-box popup lists explicit colours, since some Windows styles
/// ignore the application palette while drawing the popup.
void styleComboBoxPopup(QComboBox* combo);
