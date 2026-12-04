#include "CollectionsPanel.h"

#include "ui/AppStyle.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <string>

#include "kernel/mesh.h"
#include "model/document.h"

namespace {

constexpr int kIdRole = Qt::UserRole;
constexpr int kComponentRole = Qt::UserRole + 1;

}  // namespace

void CollectionsPanel::applyStyle()
{
    setStyleSheet(themedStyleSheet(QStringLiteral(
        "#collectionsPanel { background: @panel; border: 1px solid @panelBorder; "
        "border-radius: 15px; }"
        "QLabel#collectionsTitle { color: @ink; font-size: 14px; font-weight: 600; }"
        "QListWidget { background: @surface; border: 1px solid @border; border-radius: 8px; "
        "color: @ink; font-size: 12px; }"
        "QPushButton { background: @control; border: 1px solid @border; border-radius: 7px; "
        "color: @controlText; padding: 4px 10px; }"
        "QPushButton:hover { background: @hover; }"
        "QToolButton { border: none; color: @muted; font-size: 16px; padding: 1px 6px; }"
        "QToolButton:hover { background: @hover; border-radius: 4px; }")));
}

void CollectionsPanel::restyle()
{
    applyStyle();
}

CollectionsPanel::CollectionsPanel(QWidget* parent)
    : QWidget(parent)
{
    setMinimumWidth(235);
    setMaximumWidth(420);
    setObjectName(QStringLiteral("collectionsPanel"));
    setAttribute(Qt::WA_StyledBackground, true);
    applyStyle();

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 12, 14, 14);
    layout->setSpacing(8);

    auto* header = new QHBoxLayout();
    header->setContentsMargins(0, 0, 0, 0);
    auto* title = new QLabel(tr("Groups & Components"), this);
    title->setObjectName(QStringLiteral("collectionsTitle"));
    auto* collapse = new QToolButton(this);
    collapse->setText(QStringLiteral("−"));
    collapse->setToolTip(tr("Minimize groups and components"));
    collapse->setAccessibleName(tr("Minimize groups and components"));
    connect(collapse, &QToolButton::clicked, this, &CollectionsPanel::collapseRequested);
    header->addWidget(title);
    header->addStretch(1);
    header->addWidget(collapse);
    layout->addLayout(header);

    auto* separator = new QFrame(this);
    separator->setFrameShape(QFrame::HLine);
    separator->setFrameShadow(QFrame::Plain);
    layout->addWidget(separator);

    list_ = new QListWidget(this);
    list_->setAlternatingRowColors(true);
    layout->addWidget(list_, 1);

    auto* buttons = new QHBoxLayout();
    buttons->setContentsMargins(0, 0, 0, 0);
    auto* selectButton = new QPushButton(tr("Select"), this);
    auto* renameButton = new QPushButton(tr("Rename…"), this);
    auto* removeButton = new QPushButton(tr("Remove"), this);
    buttons->addWidget(selectButton);
    buttons->addWidget(renameButton);
    buttons->addWidget(removeButton);
    buttons->addStretch(1);
    layout->addLayout(buttons);

    // The two roles every action needs: which collection, and which kind.
    const auto current = [this](int* id, bool* component) {
        *id = -1;
        *component = false;
        QListWidgetItem* item = list_->currentItem();
        if (!item) return false;
        *id = item->data(kIdRole).toInt();
        *component = item->data(kComponentRole).toBool();
        return *id >= 0;
    };

    connect(selectButton, &QPushButton::clicked, this, [this, current] {
        int id = -1;
        bool component = false;
        if (!document_ || !current(&id, &component)) return;

        std::vector<int> faces;
        const auto addFaces = [this, &faces](const std::vector<int>& faceIds) {
            for (int faceId : faceIds) {
                const int face = document_->mesh().faceIndexById(faceId);
                if (face >= 0) faces.push_back(face);
            }
        };
        if (component) {
            for (const wb::Component& entry : document_->components())
                if (entry.id == id) addFaces(entry.faceIds);
        } else {
            for (const wb::Group& entry : document_->groups())
                if (entry.id == id) addFaces(entry.faceIds);
        }
        emit facesSelected(faces);
    });

    connect(renameButton, &QPushButton::clicked, this, [this, current] {
        int id = -1;
        bool component = false;
        if (!document_ || !current(&id, &component)) return;

        QString oldName;
        if (component) {
            for (const wb::Component& entry : document_->components())
                if (entry.id == id) oldName = QString::fromStdString(entry.name);
        } else {
            for (const wb::Group& entry : document_->groups())
                if (entry.id == id) oldName = QString::fromStdString(entry.name);
        }

        bool accepted = false;
        const QString name = QInputDialog::getText(
            this, component ? tr("Rename Component") : tr("Rename Group"), tr("Name:"),
            QLineEdit::Normal, oldName, &accepted);
        if (!accepted || name.trimmed().isEmpty()) return;

        if (component)
            document_->renameComponent(id, name.trimmed().toStdString());
        else
            document_->renameGroup(id, name.trimmed().toStdString());

        refresh();
        emit documentEdited();
    });

    connect(removeButton, &QPushButton::clicked, this, [this, current] {
        int id = -1;
        bool component = false;
        if (!document_ || !current(&id, &component)) return;

        if (component)
            document_->removeComponent(id);
        else
            document_->removeGroup(id);

        refresh();
        emit documentEdited();
    });
}

void CollectionsPanel::setDocument(wb::Document* document)
{
    document_ = document;
    refresh();
}

void CollectionsPanel::refresh()
{
    if (!list_) return;

    const int previousId =
        list_->currentItem() ? list_->currentItem()->data(kIdRole).toInt() : -1;
    list_->clear();
    if (!document_) return;

    for (const wb::Group& group : document_->groups()) {
        auto* item = new QListWidgetItem(
            tr("Group · %1 — %n face(s)", nullptr, static_cast<int>(group.faceIds.size()))
                .arg(QString::fromStdString(group.name)),
            list_);
        item->setData(kIdRole, group.id);
        item->setData(kComponentRole, false);
    }
    for (const wb::Component& component : document_->components()) {
        auto* item = new QListWidgetItem(
            tr("Component · %1 — %n face(s)", nullptr,
               static_cast<int>(component.faceIds.size()))
                .arg(QString::fromStdString(component.name)),
            list_);
        item->setData(kIdRole, component.id);
        item->setData(kComponentRole, true);
    }

    if (list_->count() == 0) return;

    // Keep the row the user was on when the list is merely being refreshed.
    for (int row = 0; row < list_->count(); ++row) {
        if (list_->item(row)->data(kIdRole).toInt() == previousId) {
            list_->setCurrentRow(row);
            return;
        }
    }
    list_->setCurrentRow(0);
}
