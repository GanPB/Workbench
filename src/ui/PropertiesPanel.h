#pragma once

#include <QWidget>

namespace wb {
class Document;
enum class Unit;
}

class QLabel;

/// Read-only information about the current model selection.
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
};
