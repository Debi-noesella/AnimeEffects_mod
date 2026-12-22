#include <QApplication>
#include <QAbstractButton>
#include <QDockWidget>
#include <QMainWindow>
#include <QToolButton>
#include <QWidget>
#include <QDebug>
#include "gui/DockInteractionLock.h"

int main(int argc, char* argv[]) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    QMainWindow window;
    QDockWidget dock(QStringLiteral("Test Dock"));
    dock.setFeatures(QDockWidget::DockWidgetFloatable | QDockWidget::DockWidgetMovable);
    dock.setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    dock.setWidget(new QWidget(&dock));
    window.addDockWidget(Qt::LeftDockWidgetArea, &dock);
    gui::DockInteractionLock interactionLock(dock);
    window.resize(500, 400);
    window.show();
    app.processEvents();

    QToolButton* lockButton = interactionLock.lockButton();
    if (!lockButton) {
        qCritical() << "Lock button was not attached";
        const auto children = dock.findChildren<QWidget*>();
        for (const auto* child : children) {
            qCritical() << child->objectName() << child->metaObject()->className();
        }
        return 1;
    }

    const auto originalFeatures = dock.features();
    const auto originalAreas = dock.allowedAreas();
    lockButton->click();
    app.processEvents();
    if (dock.features().testFlag(QDockWidget::DockWidgetMovable) ||
        dock.allowedAreas() != originalAreas) {
        qCritical() << "Docked lock state is incorrect" << dock.features() << dock.allowedAreas();
        return 1;
    }

    dock.setFloating(true);
    app.processEvents();
    QAbstractButton* floatButton = dock.findChild<QAbstractButton*>(QStringLiteral("qt_dockwidget_floatbutton"));
    if (!dock.isFloating() || dock.allowedAreas() != Qt::NoDockWidgetArea ||
        !floatButton || floatButton->isEnabled() || !lockButton->isEnabled() ||
        !lockButton->isVisible() || lockButton->parentWidget() != dock.widget()) {
        qCritical() << "Floating lock state is incorrect" << dock.isFloating() << dock.allowedAreas()
                    << floatButton << (floatButton ? floatButton->isEnabled() : false) << lockButton->isEnabled()
                    << lockButton->isVisible() << lockButton->parentWidget();
        return 1;
    }

    lockButton->click();
    app.processEvents();
    if (!dock.isFloating() || dock.features() != originalFeatures ||
        dock.allowedAreas() != originalAreas || !floatButton->isEnabled()) {
        qCritical() << "Unlocked state is incorrect" << dock.isFloating() << dock.features() << dock.allowedAreas()
                    << floatButton->isEnabled();
        return 1;
    }

    dock.setFloating(false);
    app.processEvents();
    return dock.features() == originalFeatures && dock.allowedAreas() == originalAreas &&
            lockButton->parentWidget() == &dock && lockButton->isVisible()
        ? 0
        : 1;
}
