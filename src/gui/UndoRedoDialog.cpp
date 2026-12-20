#include "gui/UndoRedoDialog.h"

#include <QHBoxLayout>
#include <QPushButton>
#include <QPixmap>
#include <QTransform>
#include "gui/GUIResources.h"
#include "gui/MainWindow.h"

namespace gui {

UndoRedoDialog::UndoRedoDialog(MainWindow& aMainWindow, GUIResources& aResources, QWidget* aParent):
    QDialog(aParent, Qt::WindowTitleHint | Qt::WindowSystemMenuHint | Qt::WindowCloseButtonHint),
    mResources(aResources),
    mUndoButton(new QPushButton(tr("Undo"), this)),
    mRedoButton(new QPushButton(tr("Redo"), this)) {
    this->setWindowTitle(tr("Undo/Redo Window"));
    this->setModal(false);

    auto layout = new QHBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(6);

    for (QPushButton* button : {mUndoButton, mRedoButton}) {
        button->setFixedSize(104, 48);
        button->setIconSize(QSize(32, 32));
        button->setFocusPolicy(Qt::NoFocus);
        layout->addWidget(button);
    }

    connect(mUndoButton, &QPushButton::clicked, &aMainWindow, &MainWindow::onUndoTriggered);
    connect(mRedoButton, &QPushButton::clicked, &aMainWindow, &MainWindow::onRedoTriggered);
    mResources.onThemeChanged.connect(this, &UndoRedoDialog::onThemeUpdated);
    updateIcons();

    this->adjustSize();
    this->setFixedSize(this->size());
}

void UndoRedoDialog::updateIcons() {
    QTransform transform;
    transform.rotate(90);
    QPixmap undoPixmap = mResources.icon("rotateac").pixmap(QSize(64, 64));
    mUndoButton->setIcon(QIcon(undoPixmap.transformed(transform, Qt::SmoothTransformation)));

    transform.reset();
    transform.rotate(-90);
    QPixmap redoPixmap = mResources.icon("rotatecw").pixmap(QSize(64, 64));
    mRedoButton->setIcon(QIcon(redoPixmap.transformed(transform, Qt::SmoothTransformation)));
}

void UndoRedoDialog::onThemeUpdated(::theme::Theme&) { updateIcons(); }

} // namespace gui
