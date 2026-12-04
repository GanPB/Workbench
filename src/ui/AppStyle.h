#pragma once

#include <QPalette>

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

/// The palette behind the stylesheet: the same surfaces and ink, as a QPalette.
///
/// The stylesheet cannot reach the controls that draw themselves (a spin box's
/// field and arrows, a check box's indicator, a combo box's closed field), and
/// those take their colours from the palette. Windows in its dark theme hands
/// the application a dark palette, which turns those parts dark inside
/// Workbench's light surfaces, with dark ink on them. `applyAppStyle` therefore
/// installs this palette for the whole application, and puts it back when the
/// platform replaces it.
QPalette appLightPalette();

/// Gives combo-box popup lists explicit colours, since some Windows styles
/// ignore the application palette while drawing the popup.
void styleComboBoxPopup(QComboBox* combo);
