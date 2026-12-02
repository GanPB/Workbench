#pragma once

#include <QDialog>
#include <QString>

class QEvent;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QStackedWidget;
class QWidget;

/// The window shown once at startup, before the main window exists: the recent
/// projects as preview cards, plus New project and Open project. It never
/// touches a Viewport; a project with no cached preview is rendered offscreen
/// from its file.
class StartWindow : public QDialog {
    Q_OBJECT

public:
    explicit StartWindow(QWidget* parent = nullptr);

    /// The file the user chose, or an empty string for "New project". Only
    /// meaningful when exec() returned Accepted.
    QString selectedProject() const { return selectedProject_; }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void populateRecents();
    void openRecent(QListWidgetItem* item);
    void browseForProject();
    /// Chooses how many cards fit across the recent column and sizes the grid
    /// so a row fills it. Runs on every resize of the list's viewport, because
    /// the scroll bar appearing changes the usable width.
    void updateCardGrid();

    QListWidget* recentList_ = nullptr;
    QStackedWidget* recentStack_ = nullptr;
    QWidget* emptyPage_ = nullptr;
    QLabel* emptyState_ = nullptr;
    QString selectedProject_;
};
