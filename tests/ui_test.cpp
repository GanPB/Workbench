#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QSettings>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QToolBar>

#include <cstdio>
#include <string>

#include "io/document_io.h"
#include "model/document.h"
#include "render/Viewport.h"
#include "ui/MainWindow.h"

namespace {

int failures = 0;

void check(bool condition, const char* what)
{
    if (condition) return;
    std::printf("ui_test: FAILED %s\n", what);
    ++failures;
}

}  // namespace

/// The window as a whole: it is built, its command bar is there, and a document
/// opens into it. The viewport only makes a GL context when it is shown, so this
/// needs no display — and it is the only check that runs the shell's own wiring.
int main(int argc, char** argv)
{
    QApplication app(argc, argv);

    // The window reads and writes QSettings while it is being built, so those go
    // to a scratch directory rather than to the machine's real settings.
    QTemporaryDir scratch;
    check(scratch.isValid(), "a scratch directory for the settings");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, scratch.path());
    QCoreApplication::setApplicationName(QStringLiteral("Workbench"));
    QCoreApplication::setOrganizationName(QStringLiteral("Workbench"));

    // Building the shell is the check that matters: loading the preferences
    // raises a status message, and that once reached a label the constructor had
    // not made yet, so every start crashed (session 135).
    MainWindow window;
    check(window.viewport() != nullptr, "the shell builds with a viewport");
    check(window.statusBar() != nullptr, "the window has a status bar");

    QToolBar* bar = window.findChild<QToolBar*>(QStringLiteral("mainToolBar"));
    check(bar != nullptr, "the command bar is there");
    if (bar) {
        int commands = 0;
        bool everyCommandHasAnIcon = true;
        for (QAction* action : bar->actions()) {
            if (action->isSeparator()) continue;
            ++commands;
            if (action->icon().isNull()) everyCommandHasAnIcon = false;
        }
        check(commands == 5, "the bar holds save, save as, undo, redo and zoom extents");
        check(everyCommandHasAnIcon, "every command on the bar has an icon");
    }

    // Opening a document is the path the crash was first reported against.
    wb::Document document;
    const QString path = scratch.filePath(QStringLiteral("ui-test.wb"));
    std::string error;
    check(wb::saveDocumentFile(document, path.toStdString(), &error),
          "a document is written to the scratch directory");
    check(window.openProject(path), "the window opens that document");
    check(window.viewport()->document().mesh().faceCount() == 0,
          "the opened document is the empty one that was written");

    if (failures == 0) std::printf("ui_test: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
