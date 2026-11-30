#include "PreferencesDialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace {

/// A speed control: two decimals, one small step per click, and a suffix that
/// says what the number means.
QDoubleSpinBox* makeSpeedBox(QWidget* parent, double value, double minimum, double maximum,
                             double step, const QString& suffix, const QString& tooltip)
{
    auto* box = new QDoubleSpinBox(parent);
    box->setRange(minimum, maximum);
    box->setDecimals(2);
    box->setSingleStep(step);
    box->setValue(value);
    box->setSuffix(suffix);
    box->setToolTip(tooltip);
    return box;
}

}  // namespace

PreferencesDialog::PreferencesDialog(const Settings& current, QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Preferences"));
    setModal(true);

    auto* cameraBox = new QGroupBox(tr("Camera"), this);
    auto* cameraForm = new QFormLayout(cameraBox);

    orbit_ = makeSpeedBox(
        cameraBox, current.orbitDegreesPerPixel, 0.05, 1.50, 0.05, tr(" deg/px"),
        tr("How far the view turns for each pixel the middle mouse button is dragged.\n"
           "Lower is calmer."));
    orbit_->setObjectName(QStringLiteral("orbitSpeed"));
    cameraForm->addRow(tr("Orbit (middle-drag)"), orbit_);

    pan_ = makeSpeedBox(
        cameraBox, current.panSpeed, 0.20, 3.00, 0.05, QStringLiteral("x"),
        tr("How far the view slides for each pixel of a Shift + middle-drag, relative to\n"
           "the drag distance."));
    pan_->setObjectName(QStringLiteral("panSpeed"));
    cameraForm->addRow(tr("Pan (Shift + middle-drag)"), pan_);

    zoom_ = makeSpeedBox(cameraBox, current.zoomSpeed, 0.20, 3.00, 0.05, QStringLiteral("x"),
                         tr("How far one wheel notch zooms. Shift + wheel is a quarter notch\n"
                            "and follows this setting too."));
    zoom_->setObjectName(QStringLiteral("zoomSpeed"));
    cameraForm->addRow(tr("Zoom (wheel)"), zoom_);

    auto* displayBox = new QGroupBox(tr("Display"), this);
    auto* displayLayout = new QVBoxLayout(displayBox);
    xray_ = new QCheckBox(tr("X-ray: draw faces as glass"), displayBox);
    xray_->setChecked(current.xray);
    xray_->setObjectName(QStringLiteral("xray"));
    referenceLines_ = new QCheckBox(tr("Reference lines while drawing"), displayBox);
    referenceLines_->setChecked(current.referenceLines);
    referenceLines_->setObjectName(QStringLiteral("referenceLines"));
    cursorDot_ = new QCheckBox(tr("Cursor dot at the drawing hotspot"), displayBox);
    cursorDot_->setChecked(current.cursorDot);
    cursorDot_->setObjectName(QStringLiteral("cursorDot"));
    displayLayout->addWidget(xray_);
    displayLayout->addWidget(referenceLines_);
    displayLayout->addWidget(cursorDot_);

    auto* note = new QLabel(
        tr("Camera speed is saved and used the next time Workbench starts."), this);
    note->setWordWrap(true);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    QPushButton* defaults = buttons->addButton(tr("Restore Defaults"),
                                               QDialogButtonBox::ResetRole);
    connect(defaults, &QPushButton::clicked, this, [this] { restoreDefaults(); });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(cameraBox);
    layout->addWidget(displayBox);
    layout->addWidget(note);
    layout->addWidget(buttons);
}

void PreferencesDialog::restoreDefaults()
{
    orbit_->setValue(Camera::kDefaultOrbitDegreesPerPixel);
    pan_->setValue(Camera::kDefaultPanSpeed);
    zoom_->setValue(Camera::kDefaultZoomSpeed);
    xray_->setChecked(false);
    referenceLines_->setChecked(false);
    cursorDot_->setChecked(false);
}

PreferencesDialog::Settings PreferencesDialog::settings() const
{
    Settings chosen;
    chosen.orbitDegreesPerPixel = orbit_->value();
    chosen.panSpeed = pan_->value();
    chosen.zoomSpeed = zoom_->value();
    chosen.xray = xray_->isChecked();
    chosen.referenceLines = referenceLines_->isChecked();
    chosen.cursorDot = cursorDot_->isChecked();
    return chosen;
}
