#ifndef GUI_UNDOREDODIALOG_H
#define GUI_UNDOREDODIALOG_H

#include <QDialog>

class QPushButton;
namespace theme {
class Theme;
}

namespace gui {

class GUIResources;
class MainWindow;

class UndoRedoDialog: public QDialog {
public:
    UndoRedoDialog(MainWindow& aMainWindow, GUIResources& aResources, QWidget* aParent);

private:
    void updateIcons();
    void onThemeUpdated(::theme::Theme& aTheme);

    GUIResources& mResources;
    QPushButton* mUndoButton;
    QPushButton* mRedoButton;
};

} // namespace gui

#endif // GUI_UNDOREDODIALOG_H
