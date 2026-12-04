#include "FinishPanel.h"

#include "ui/AppStyle.h"

#include <QButtonGroup>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

#include "model/document.h"

namespace {

/// The little sample on each choice: a plain grey card, or a board with two
/// grain lines. It is painted rather than an asset, like every other icon here,
/// and its colours are the material's rather than the theme's, so the same two
/// swatches read in either interface.
QIcon finishSwatch(wb::FaceFinish finish)
{
    constexpr int logical = 18;
    QPixmap pixmap(logical * 2, logical * 2);
    pixmap.setDevicePixelRatio(2.0);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QRectF board(2.0, 2.0, 14.0, 14.0);

    if (finish == wb::FaceFinish::Wood) {
        painter.setPen(QPen(QColor(146, 96, 54), 1.0));
        painter.setBrush(QColor(201, 148, 96));
        painter.drawRoundedRect(board, 3.0, 3.0);

        // Two shallow arcs, the way the shader's rings run across a plank.
        painter.setPen(QPen(QColor(160, 108, 62), 1.0, Qt::SolidLine, Qt::RoundCap));
        painter.setBrush(Qt::NoBrush);
        QPainterPath grain;
        grain.moveTo(5.0, 7.0);
        grain.cubicTo(7.0, 5.4, 10.0, 8.2, 13.0, 6.6);
        grain.moveTo(5.0, 11.0);
        grain.cubicTo(7.5, 9.4, 10.0, 12.4, 13.0, 10.8);
        painter.drawPath(grain);
    } else {
        painter.setPen(QPen(QColor(170, 176, 186), 1.0));
        painter.setBrush(QColor(230, 232, 236));
        painter.drawRoundedRect(board, 3.0, 3.0);
    }

    painter.end();
    return QIcon(pixmap);
}

}  // namespace

void FinishPanel::applyStyle()
{
    setStyleSheet(themedStyleSheet(QStringLiteral(
        "#finishPanel { background: @panel; border: 1px solid @panelBorder; "
        "border-radius: 15px; }"
        "QLabel#finishTitle { color: @ink; font-size: 14px; font-weight: 600; }"
        "QLabel#finishStatus { color: @ink; font-size: 12px; }"
        "QLabel#finishHint { color: @hint; font-size: 11px; }"
        "QPushButton { background: @control; border: 1px solid @border; border-radius: 7px; "
        "color: @controlText; padding: 4px 8px; text-align: left; }"
        "QPushButton:hover { background: @hover; }"
        "QPushButton:checked { background: @selected; border: 1px solid @accent; }"
        "QPushButton:disabled { color: @faint; background: @disabledSurface; }"
        "QToolButton { border: none; color: @muted; font-size: 16px; padding: 1px 6px; }"
        "QToolButton:hover { background: @hover; border-radius: 4px; }")));
}

void FinishPanel::restyle()
{
    applyStyle();
}

FinishPanel::FinishPanel(QWidget* parent)
    : QWidget(parent)
{
    setMinimumWidth(235);
    setMaximumWidth(420);
    setObjectName(QStringLiteral("finishPanel"));
    setAttribute(Qt::WA_StyledBackground, true);
    applyStyle();

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 12, 14, 14);
    layout->setSpacing(7);

    auto* header = new QHBoxLayout();
    header->setContentsMargins(0, 0, 0, 0);
    auto* title = new QLabel(tr("Finish"), this);
    title->setObjectName(QStringLiteral("finishTitle"));
    auto* collapse = new QToolButton(this);
    collapse->setText(QStringLiteral("−"));
    collapse->setToolTip(tr("Minimize finish"));
    collapse->setAccessibleName(tr("Minimize finish"));
    connect(collapse, &QToolButton::clicked, this, &FinishPanel::collapseRequested);
    header->addWidget(title);
    header->addStretch(1);
    header->addWidget(collapse);
    layout->addLayout(header);

    auto* separator = new QFrame(this);
    separator->setFrameShape(QFrame::HLine);
    separator->setFrameShadow(QFrame::Plain);
    layout->addWidget(separator);

    auto* choices = new QHBoxLayout();
    choices->setContentsMargins(0, 0, 0, 0);
    choices->setSpacing(6);

    plainButton_ = new QPushButton(finishSwatch(wb::FaceFinish::Plain), tr("Plain"), this);
    plainButton_->setObjectName(QStringLiteral("finishPlain"));
    plainButton_->setToolTip(tr("Clear the finish and go back to the face's own colour."));
    woodButton_ = new QPushButton(finishSwatch(wb::FaceFinish::Wood), tr("Wood"), this);
    woodButton_->setObjectName(QStringLiteral("finishWood"));
    woodButton_->setToolTip(tr("Give the selection a procedural oak plank."));

    choices_ = new QButtonGroup(this);
    choices_->setExclusive(true);
    choices_->addButton(plainButton_);
    choices_->addButton(woodButton_);
    for (QPushButton* button : {plainButton_, woodButton_}) {
        button->setCheckable(true);
        button->setIconSize(QSize(18, 18));
        button->setFocusPolicy(Qt::NoFocus);
        button->setCursor(Qt::PointingHandCursor);
        choices->addWidget(button);
    }
    layout->addLayout(choices);

    status_ = new QLabel(this);
    status_->setObjectName(QStringLiteral("finishStatus"));
    status_->setWordWrap(true);
    layout->addWidget(status_);

    hint_ = new QLabel(tr("Applies to every selected face, as one undo step."), this);
    hint_->setObjectName(QStringLiteral("finishHint"));
    hint_->setWordWrap(true);
    layout->addWidget(hint_);

    connect(woodButton_, &QPushButton::clicked, this,
            [this] { emit finishRequested(wb::FaceFinish::Wood); });
    connect(plainButton_, &QPushButton::clicked, this,
            [this] { emit finishRequested(wb::FaceFinish::Plain); });

    setDocument(wb::Document());
}

void FinishPanel::setDocument(const wb::Document& document)
{
    const wb::Mesh& mesh = document.mesh();
    const std::vector<int>& faces = document.selection().faces;

    int total = 0;
    int wood = 0;
    for (int face : faces) {
        if (face < 0 || face >= mesh.faceCount()) continue;
        ++total;
        if (mesh.faceFinish(face) == wb::FaceFinish::Wood) ++wood;
    }

    // Clearing the checked state means going through the group with exclusivity
    // off: an exclusive group will not let the last button be unchecked.
    choices_->setExclusive(false);
    plainButton_->setChecked(false);
    woodButton_->setChecked(false);
    plainButton_->setEnabled(total > 0);
    woodButton_->setEnabled(total > 0);
    choices_->setExclusive(true);

    if (total == 0) {
        status_->setText(tr("Select faces to finish."));
        return;
    }
    if (wood == 0) {
        plainButton_->setChecked(true);
        status_->setText(tr("Plain · %n face(s)", nullptr, total));
    } else if (wood == total) {
        woodButton_->setChecked(true);
        status_->setText(tr("Wood · %n face(s)", nullptr, total));
    } else {
        status_->setText(tr("Mixed finishes · %n face(s)", nullptr, total));
    }
}
