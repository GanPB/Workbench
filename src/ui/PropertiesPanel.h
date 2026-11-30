#pragma once

#include <QWidget>

class QLabel;

namespace wb {
class Document;
enum class Unit;
}

/// Read-only information about the document and the current selection: what the
/// model holds overall, and what the selected entity measures. Nothing here
/// edits anything; it is the panel you look at to know what you are holding.
class PropertiesPanel : public QWidget {
    Q_OBJECT

public:
    explicit PropertiesPanel(QWidget* parent = nullptr);

    void setDocument(const wb::Document& document, wb::Unit unit);

signals:
    void collapseRequested();

private:
    QLabel* summary_ = nullptr;
    QLabel* details_ = nullptr;

    QLabel* facesValue_ = nullptr;
    QLabel* edgesValue_ = nullptr;
    QLabel* verticesValue_ = nullptr;
    QLabel* linesValue_ = nullptr;
    QLabel* guidesValue_ = nullptr;
    QLabel* pointsValue_ = nullptr;
    QLabel* labelsValue_ = nullptr;
    QLabel* groupsValue_ = nullptr;
    QLabel* componentsValue_ = nullptr;
    QLabel* extentValue_ = nullptr;
    QLabel* unitValue_ = nullptr;
    QLabel* editingValue_ = nullptr;
};
