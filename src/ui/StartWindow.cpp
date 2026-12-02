#include "StartWindow.h"

#include <QAbstractItemView>
#include <QDir>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFrame>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QListView>
#include <QListWidget>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QStackedWidget>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>

#include "ProjectLibrary.h"

namespace {

/// Card metrics. The card's width comes from the column; these are the parts
/// that stay fixed. The preview keeps the cached image's 16:10 shape up to a
/// cap, so a wide column shows a wider picture rather than a cropped one.
constexpr int kCardMinWidth = 150;
constexpr int kCardGap = 10;
/// Icon mode adds a little margin around each item on top of the gap; without
/// this the last card in a row can overflow and wrap on its own.
constexpr int kGridReserve = 16;
constexpr int kCardPadding = 8;
constexpr int kPreviewMaxHeight = 190;
constexpr int kCardTextHeight = 56;  // gap + name + rule + detail + bottom padding
constexpr int kEmptyCardHeight = 180;

int previewHeightForWidth(int cardWidth)
{
    const int width = std::max(1, cardWidth - 2 * kCardPadding);
    return std::clamp(width * 5 / 8, 80, kPreviewMaxHeight);
}

int cardHeightForWidth(int cardWidth)
{
    return previewHeightForWidth(cardWidth) + kCardTextHeight;
}

/// The quiet line drawing a project with no preview shows: a cube, in the same
/// muted ink as the rest of the window's secondary text.
void paintCubePlaceholder(QPainter& painter, const QRectF& area)
{
    painter.fillRect(area, QColor(238, 243, 251));

    painter.setPen(QPen(QColor(154, 167, 184), 1.6, Qt::SolidLine, Qt::RoundCap,
                        Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);

    const QPointF center = area.center();
    const double s = std::clamp(area.height() * 0.18, 14.0, 24.0);
    const QPolygonF top{{center.x(), center.y() - s * 0.9},
                        {center.x() + s, center.y() - s * 0.35},
                        {center.x(), center.y() + s * 0.2},
                        {center.x() - s, center.y() - s * 0.35}};
    painter.drawPolygon(top);
    painter.drawLine(QPointF(center.x() - s, center.y() - s * 0.35),
                     QPointF(center.x() - s, center.y() + s * 0.55));
    painter.drawLine(QPointF(center.x() + s, center.y() - s * 0.35),
                     QPointF(center.x() + s, center.y() + s * 0.55));
    painter.drawLine(QPointF(center.x(), center.y() + s * 0.2),
                     QPointF(center.x(), center.y() + s * 1.1));
    painter.drawLine(QPointF(center.x() - s, center.y() + s * 0.55),
                     QPointF(center.x(), center.y() + s * 1.1));
    painter.drawLine(QPointF(center.x() + s, center.y() + s * 0.55),
                     QPointF(center.x(), center.y() + s * 1.1));
}

/// Draws a project as one card: a rounded white surface with the preview
/// filling its top, then the file name and its folder and date. The card is
/// drawn to the item's own width, which is what lets a row fill the column
/// instead of leaving a gap beside the action buttons.
class ProjectCardDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    /// Icon mode sizes an item from this hint rather than from the grid cell,
    /// so the width has to follow the column: otherwise a row of cards keeps a
    /// fixed narrow size and leaves the rest of the column empty. `width` is a
    /// whole grid cell; the card is drawn with the inter-card gap inside it.
    void setCellWidth(int width)
    {
        cellWidth_ = width;
    }

    QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override
    {
        return QSize(cellWidth_,
                     cardHeightForWidth(cellWidth_ - kCardGap) + kCardGap);
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);

        // The grid cell carries a gap on its right and bottom, so a row has air
        // between cards without indenting the first one from the heading.
        const QRectF card = QRectF(option.rect).adjusted(0.5, 0.5, -kCardGap, -kCardGap);
        QPainterPath rounded;
        rounded.addRoundedRect(card, 11.0, 11.0);

        const bool selected = option.state & QStyle::State_Selected;
        const bool hovered = option.state & QStyle::State_MouseOver;
        painter->fillPath(rounded, selected ? QColor(238, 243, 251)
                                            : hovered ? QColor(247, 250, 255)
                                                      : QColor(255, 255, 255));

        // --- Preview ------------------------------------------------------
        const QRectF preview(card.left() + kCardPadding, card.top() + kCardPadding,
                             card.width() - 2 * kCardPadding,
                             previewHeightForWidth(static_cast<int>(card.width())));
        QPainterPath previewShape;
        previewShape.addRoundedRect(preview, 7.0, 7.0);

        painter->save();
        painter->setClipPath(previewShape);
        const QImage image = index.data(Qt::DecorationRole).value<QImage>();
        if (!image.isNull()) {
            const QImage scaled = image.scaled(preview.size().toSize(),
                                               Qt::KeepAspectRatioByExpanding,
                                               Qt::SmoothTransformation);
            painter->drawImage(QPointF(preview.center().x() - scaled.width() / 2.0,
                                       preview.center().y() - scaled.height() / 2.0),
                               scaled);
        } else {
            paintCubePlaceholder(*painter, preview);
        }
        painter->restore();

        painter->setPen(QPen(QColor(214, 223, 235), 1.0));
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(previewShape);

        // --- Name and folder ----------------------------------------------
        QFont nameFont = option.font;
        nameFont.setPixelSize(12);
        nameFont.setWeight(QFont::DemiBold);
        painter->setFont(nameFont);
        painter->setPen(QColor(39, 52, 73));
        const QRectF nameRect(preview.left(), preview.bottom() + 7, preview.width(), 17);
        painter->drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter,
                          QFontMetrics(nameFont).elidedText(
                              index.data(Qt::DisplayRole).toString(), Qt::ElideMiddle,
                              static_cast<int>(nameRect.width())));

        QFont detailFont = option.font;
        detailFont.setPixelSize(11);
        painter->setFont(detailFont);
        painter->setPen(QColor(123, 136, 153));
        const QRectF detailRect(nameRect.left(), nameRect.bottom() + 1, nameRect.width(),
                                14);
        painter->drawText(detailRect, Qt::AlignLeft | Qt::AlignVCenter,
                          QFontMetrics(detailFont).elidedText(
                              index.data(Qt::UserRole + 1).toString(), Qt::ElideRight,
                              static_cast<int>(detailRect.width())));

        painter->setPen(QPen(selected ? QColor(58, 96, 168) : QColor(215, 223, 234), 1.0));
        painter->drawPath(rounded);
        painter->restore();
    }

private:
    int cellWidth_ = kCardMinWidth + kCardGap;
};

/// The second line of a card: the folder and the last-saved date, shortened so
/// a deep path cannot push the file name off the card.
QString cardDetail(const QFileInfo& info)
{
    QString folder = info.absolutePath();
    const QString home = QDir::homePath();
    if (!home.isEmpty() && folder.startsWith(home))
        folder = QStringLiteral("~") + folder.mid(home.size());
    if (folder.size() > 32) folder = QStringLiteral("…") + folder.right(31);

    return folder + QStringLiteral("  ·  ") +
           info.lastModified().toString(QStringLiteral("d MMM yyyy"));
}

QLabel* sectionLabel(const QString& text, QWidget* parent)
{
    auto* label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("startSection"));
    return label;
}

}  // namespace

StartWindow::StartWindow(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Workbench"));
    setObjectName(QStringLiteral("startWindow"));
    setMinimumSize(720, 480);
    resize(980, 620);
    setStyleSheet(QStringLiteral(
        "#startWindow { background: #eef1f6; }"
        "QLabel#startTitle { color: #273449; font-size: 30px; font-weight: 600; }"
        "QLabel#startSubtitle { color: #526176; font-size: 14px; }"
        "QLabel#startSection { color: #7b8899; font-size: 11px; font-weight: 600;"
        "  letter-spacing: 1px; }"
        "QListWidget#recentProjects { background: transparent; border: none; padding: 0px; }"
        "QLabel#recentEmpty { color: #7b8899; font-size: 14px; background: #ffffff;"
        "  border: 1px dashed #cfd9e6; border-radius: 11px; padding: 24px; }"
        "QPushButton#newProject { background: #3a60a8; color: #ffffff;"
        "  border: 1px solid #30518f; border-radius: 8px; padding: 11px 16px;"
        "  font-size: 14px; font-weight: 600; }"
        "QPushButton#newProject:hover { background: #345992; }"
        "QPushButton#newProject:pressed { background: #2e4f83; }"
        "QPushButton#openProject { padding: 9px 16px; }"
        "QLabel#startHint { color: #7b8899; font-size: 12px; }"
        "QLabel#startVersion { color: #9aa7b8; font-size: 11px; }"));

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(30, 26, 30, 24);
    outer->setSpacing(20);

    auto* heading = new QVBoxLayout();
    heading->setSpacing(1);
    auto* title = new QLabel(tr("Workbench"), this);
    title->setObjectName(QStringLiteral("startTitle"));
    auto* subtitle = new QLabel(tr("Sketch in 3D: draw a shape, then push it into a solid."),
                                this);
    subtitle->setObjectName(QStringLiteral("startSubtitle"));
    heading->addWidget(title);
    heading->addWidget(subtitle);
    outer->addLayout(heading);

    auto* body = new QHBoxLayout();
    body->setSpacing(22);

    // --- Recent projects --------------------------------------------------
    auto* recentColumn = new QVBoxLayout();
    recentColumn->setSpacing(9);
    recentColumn->addWidget(sectionLabel(tr("RECENT PROJECTS"), this));

    recentList_ = new QListWidget(this);
    recentList_->setObjectName(QStringLiteral("recentProjects"));
    recentList_->setAccessibleName(tr("Recent projects"));
    recentList_->setViewMode(QListView::IconMode);
    recentList_->setItemDelegate(new ProjectCardDelegate(recentList_));
    recentList_->setMovement(QListView::Static);
    recentList_->setResizeMode(QListView::Adjust);
    recentList_->setUniformItemSizes(true);
    recentList_->setWordWrap(false);
    recentList_->setSpacing(0);
    recentList_->setMouseTracking(true);
    recentList_->setSelectionMode(QAbstractItemView::SingleSelection);
    recentList_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    recentList_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    recentList_->setFrameShape(QFrame::NoFrame);

    emptyState_ = new QLabel(
        tr("No recent projects yet.\nStart a new project, or open one from your files."), this);
    emptyState_->setObjectName(QStringLiteral("recentEmpty"));
    emptyState_->setAlignment(Qt::AlignCenter);
    emptyState_->setWordWrap(true);
    emptyState_->setFixedHeight(kEmptyCardHeight);

    emptyPage_ = new QWidget(this);
    auto* emptyLayout = new QVBoxLayout(emptyPage_);
    emptyLayout->setContentsMargins(0, 0, 0, 0);
    emptyLayout->addWidget(emptyState_);
    emptyLayout->addStretch(1);

    recentStack_ = new QStackedWidget(this);
    recentStack_->addWidget(recentList_);
    recentStack_->addWidget(emptyPage_);
    recentColumn->addWidget(recentStack_, 1);

    // --- New / Open -------------------------------------------------------
    // The same section heading sits above both columns, so the first row of
    // cards and the New button start on one line.
    auto* actionColumn = new QWidget(this);
    actionColumn->setFixedWidth(248);
    auto* actionLayout = new QVBoxLayout(actionColumn);
    actionLayout->setContentsMargins(0, 0, 0, 0);
    actionLayout->setSpacing(9);

    auto* newButton = new QPushButton(tr("New project"), actionColumn);
    newButton->setObjectName(QStringLiteral("newProject"));
    newButton->setDefault(true);
    auto* openButton = new QPushButton(tr("Open project…"), actionColumn);
    openButton->setObjectName(QStringLiteral("openProject"));
    auto* hint = new QLabel(
        tr("A project holds everything you draw. Double-click a recent project to open it."),
        actionColumn);
    hint->setObjectName(QStringLiteral("startHint"));
    hint->setWordWrap(true);
    auto* version =
        new QLabel(tr("Workbench %1").arg(QStringLiteral(WORKBENCH_VERSION)), actionColumn);
    version->setObjectName(QStringLiteral("startVersion"));

    actionLayout->addWidget(sectionLabel(tr("START A PROJECT"), actionColumn));
    actionLayout->addWidget(newButton);
    actionLayout->addWidget(openButton);
    actionLayout->addStretch(1);
    actionLayout->addWidget(hint);
    actionLayout->addWidget(version);

    body->addLayout(recentColumn, 1);
    body->addWidget(actionColumn);
    outer->addLayout(body, 1);

    connect(newButton, &QPushButton::clicked, this, [this] {
        selectedProject_.clear();
        accept();
    });
    connect(openButton, &QPushButton::clicked, this, &StartWindow::browseForProject);
    connect(recentList_, &QListWidget::itemDoubleClicked, this, &StartWindow::openRecent);
    connect(recentList_, &QListWidget::itemActivated, this, &StartWindow::openRecent);

        recentList_->viewport()->installEventFilter(this);
    updateCardGrid();
    populateRecents();
}

bool StartWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (recentList_ && watched == recentList_->viewport() &&
        event->type() == QEvent::Resize) {
        updateCardGrid();
    }
    return QDialog::eventFilter(watched, event);
}

void StartWindow::updateCardGrid()
{
    const int available = recentList_->viewport()->width();
    if (available <= 0) return;

    // Three cards at most: wider columns make each preview of a millimetre-scale
    // sketch either huge or heavily cropped. Narrow windows fall back to fewer
    // columns rather than one giant card.
    int columns = (available - kGridReserve) / (kCardMinWidth + kCardGap);
    columns = std::clamp(columns, 1, 3);
    const int cellWidth =
        (available - kGridReserve - (columns - 1) * kCardGap) / columns;

    if (auto* delegate = static_cast<ProjectCardDelegate*>(recentList_->itemDelegate()))
        delegate->setCellWidth(cellWidth);
    recentList_->setGridSize(QSize(
        cellWidth, cardHeightForWidth(cellWidth - kCardGap) + kCardGap));
}

void StartWindow::populateRecents()
{
    recentList_->clear();

    const QStringList paths = recentProjects();
    for (const QString& path : paths) {
        const QFileInfo info(path);
        auto* item = new QListWidgetItem(info.fileName(), recentList_);
        item->setData(Qt::DecorationRole, projectPreview(path));
        item->setData(Qt::UserRole, path);
        item->setData(Qt::UserRole + 1, cardDetail(info));
        item->setToolTip(path);
        recentList_->addItem(item);
    }

    recentStack_->setCurrentWidget(paths.isEmpty() ? emptyPage_ : recentList_);
}

void StartWindow::openRecent(QListWidgetItem* item)
{
    if (!item) return;

    const QString path = item->data(Qt::UserRole).toString();
    if (path.isEmpty() || !QFileInfo::exists(path)) return;

    selectedProject_ = path;
    accept();
}

void StartWindow::browseForProject()
{
    const QStringList paths = recentProjects();
    const QString folder = paths.isEmpty() ? QString()
                                           : QFileInfo(paths.first()).absolutePath();
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Open Workbench Document"), folder,
        tr("Workbench documents (*.wb);;All files (*)"));
    if (path.isEmpty()) return;

    selectedProject_ = path;
    accept();
}
