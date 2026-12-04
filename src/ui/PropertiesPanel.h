#pragma once

#include <QWidget>
#include <QString>

class QLabel;
class QLineEdit;

namespace wb {
class Document;
enum class Unit;
}

/// Information about the document and current selection, with editable text
/// properties for a single selected annotation.
class PropertiesPanel : public QWidget {
    Q_OBJECT

public:
    explicit PropertiesPanel(QWidget* parent = nullptr);

    void setDocument(const wb::Document& document, wb::Unit unit);

    /// Rebuilds the panel's own stylesheet from the active theme's colours, so a
    /// theme change reaches a card that styled itself when it was built.
    void restyle();

signals:
    void collapseRequested();
    void labelTextEdited(int index, const QString& text);

private:
    void applyStyle();

    QLabel* summary_ = nullptr;
    QLabel* details_ = nullptr;
    QLabel* labelTextKey_ = nullptr;
    QLineEdit* labelTextEditor_ = nullptr;
    int editingLabel_ = -1;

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
