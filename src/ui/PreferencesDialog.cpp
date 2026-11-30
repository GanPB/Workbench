#include "PreferencesDialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QPushButton>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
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
    defaultShortcuts_ = current.defaultShortcuts;

    // --- Camera -------------------------------------------------------------
    auto* cameraTab = new QWidget(this);
    auto* cameraLayout = new QVBoxLayout(cameraTab);
    auto* cameraBox = new QGroupBox(tr("Speed"), cameraTab);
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

    auto* cameraNote = new QLabel(
        tr("Middle-drag orbits, Shift + middle-drag pans and the wheel zooms. These speeds "
           "scale each gesture; they do not change which gesture does what."),
        cameraTab);
    cameraNote->setWordWrap(true);
    cameraLayout->addWidget(cameraBox);
    cameraLayout->addWidget(cameraNote);
    cameraLayout->addStretch(1);

    // --- Display ------------------------------------------------------------
    auto* displayTab = new QWidget(this);
    auto* displayLayout = new QVBoxLayout(displayTab);
    auto* displayBox = new QGroupBox(tr("Scene"), displayTab);
    auto* displayBoxLayout = new QVBoxLayout(displayBox);
    xray_ = new QCheckBox(tr("X-ray: draw faces as glass"), displayBox);
    xray_->setChecked(current.xray);
    xray_->setObjectName(QStringLiteral("xray"));
    referenceLines_ = new QCheckBox(tr("Reference lines while drawing"), displayBox);
    referenceLines_->setChecked(current.referenceLines);
    referenceLines_->setObjectName(QStringLiteral("referenceLines"));
    cursorDot_ = new QCheckBox(tr("Cursor dot at the drawing hotspot"), displayBox);
    cursorDot_->setChecked(current.cursorDot);
    cursorDot_->setObjectName(QStringLiteral("cursorDot"));
    displayBoxLayout->addWidget(xray_);
    displayBoxLayout->addWidget(referenceLines_);
    displayBoxLayout->addWidget(cursorDot_);

    auto* displayNote = new QLabel(
        tr("These three also have entries in the Settings menu; the two stay in step."),
        displayTab);
    displayNote->setWordWrap(true);
    displayLayout->addWidget(displayBox);
    displayLayout->addWidget(displayNote);
    displayLayout->addStretch(1);

    // --- Key bindings -------------------------------------------------------
    auto* keysTab = new QWidget(this);
    auto* keysLayout = new QVBoxLayout(keysTab);
    auto* table = new QTableWidget(static_cast<int>(current.shortcuts.size()), 2, keysTab);
    table->setHorizontalHeaderLabels({tr("Tool"), tr("Key")});
    table->verticalHeader()->setVisible(false);
    table->horizontalHeader()->setStretchLastSection(true);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table->setSelectionMode(QAbstractItemView::NoSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setShowGrid(false);
    table->setObjectName(QStringLiteral("keyBindings"));

    for (int row = 0; row < static_cast<int>(current.shortcuts.size()); ++row) {
        const QPair<QString, QString>& entry = current.shortcuts[row];
        auto* name = new QTableWidgetItem(entry.first);
        name->setFlags(Qt::ItemIsEnabled);
        table->setItem(row, 0, name);

        auto* edit = new QKeySequenceEdit(QKeySequence(entry.second), table);
        edit->setClearButtonEnabled(true);
        edit->setObjectName(QStringLiteral("shortcut_%1").arg(entry.first));
        table->setCellWidget(row, 1, edit);
        shortcutEdits_.append({entry.first, edit});
    }
    table->resizeRowsToContents();

    auto* keysNote = new QLabel(
        tr("Tool keys work in the viewport. Clear a key to leave that tool to the palette "
           "alone; two tools on the same key will make one of them unreachable."),
        keysTab);
    keysNote->setWordWrap(true);
    keysLayout->addWidget(table);
    keysLayout->addWidget(keysNote);

    auto* tabs = new QTabWidget(this);
    tabs->setObjectName(QStringLiteral("preferenceTabs"));
    tabs->addTab(cameraTab, tr("Camera"));
    tabs->addTab(displayTab, tr("Display"));
    tabs->addTab(keysTab, tr("Key bindings"));

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    QPushButton* defaults = buttons->addButton(tr("Restore Defaults"),
                                               QDialogButtonBox::ResetRole);
    connect(defaults, &QPushButton::clicked, this, [this] { restoreDefaults(); });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(tabs);
    layout->addWidget(buttons);
    setMinimumWidth(460);
}

void PreferencesDialog::restoreDefaults()
{
    orbit_->setValue(Camera::kDefaultOrbitDegreesPerPixel);
    pan_->setValue(Camera::kDefaultPanSpeed);
    zoom_->setValue(Camera::kDefaultZoomSpeed);
    xray_->setChecked(false);
    referenceLines_->setChecked(false);
    cursorDot_->setChecked(false);

    // The shell passes the built-in keys, so the dialog does not carry a second
    // copy of the tool list that could drift from the palette.
    for (auto& entry : shortcutEdits_) {
        for (const auto& fallback : defaultShortcuts_) {
            if (fallback.first != entry.first) continue;
            entry.second->setKeySequence(QKeySequence(fallback.second));
            break;
        }
    }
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
    for (const auto& entry : shortcutEdits_) {
        chosen.shortcuts.append(
            {entry.first, entry.second->keySequence().toString(QKeySequence::PortableText)});
    }
    return chosen;
}
