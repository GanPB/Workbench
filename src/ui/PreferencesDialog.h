#pragma once

#include <QDialog>

#include "render/Camera.h"

class QCheckBox;
class QDoubleSpinBox;

/// Options that change how the program feels rather than what the document
/// contains: how fast the camera orbits, pans and zooms, and the display
/// toggles that also live in the Settings menu. The shell owns the values: it
/// loads them with QSettings at start, applies them to the live camera, and
/// saves whatever this dialog returns.
class PreferencesDialog : public QDialog {
    Q_OBJECT

public:
    struct Settings {
        double orbitDegreesPerPixel = Camera::kDefaultOrbitDegreesPerPixel;
        double panSpeed = Camera::kDefaultPanSpeed;
        double zoomSpeed = Camera::kDefaultZoomSpeed;
        bool xray = false;
        bool referenceLines = false;
        bool cursorDot = false;
    };

    explicit PreferencesDialog(const Settings& current, QWidget* parent = nullptr);

    /// The values as they stand in the dialog. Only read them after exec()
    /// returned Accepted; Cancel leaves the shell's settings alone.
    Settings settings() const;

private:
    void restoreDefaults();

    QDoubleSpinBox* orbit_ = nullptr;
    QDoubleSpinBox* pan_ = nullptr;
    QDoubleSpinBox* zoom_ = nullptr;
    QCheckBox* xray_ = nullptr;
    QCheckBox* referenceLines_ = nullptr;
    QCheckBox* cursorDot_ = nullptr;
};
