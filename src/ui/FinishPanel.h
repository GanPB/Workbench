#pragma once

#include <QWidget>

#include "kernel/mesh.h"

class QLabel;
class QPushButton;
class QButtonGroup;

namespace wb {
class Document;
}

/// Floating card that finishes the selected faces: plain, or a procedural wood
/// plank. It reads the selection from the document and reports the chosen
/// finish back to the shell, which owns the undo step and the redraw; the panel
/// itself only says what is selected and what it already carries.
class FinishPanel : public QWidget {
    Q_OBJECT

public:
    explicit FinishPanel(QWidget* parent = nullptr);

    /// Reads the selection's finishes and matches the buttons to them: one
    /// checked when every selected face agrees, none when they differ. A
    /// selection with no faces disables both buttons.
    void setDocument(const wb::Document& document);

    /// Rebuilds the panel's own stylesheet from the active theme's colours, so a
    /// theme change reaches a card that styled itself when it was built.
    void restyle();

signals:
    void collapseRequested();
    /// The user asked for every selected face to take `finish`.
    void finishRequested(wb::FaceFinish finish);

private:
    void applyStyle();

    QLabel* status_ = nullptr;
    QLabel* hint_ = nullptr;
    QPushButton* plainButton_ = nullptr;
    QPushButton* woodButton_ = nullptr;
    QButtonGroup* choices_ = nullptr;
};
