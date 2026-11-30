#pragma once

class QApplication;

/// Applies Workbench's own look to the whole application: one palette of ink,
/// muted text, borders and the palette's blue, used by the menus, the status
/// bar, buttons, inputs, group boxes, lists and scroll bars.
///
/// The panels and the floating tool palettes keep their own stylesheets, which
/// are more specific and win over this one. This is the floor, not the ceiling:
/// anything that would otherwise be the platform's default grey comes from here.
void applyAppStyle(QApplication& app);
