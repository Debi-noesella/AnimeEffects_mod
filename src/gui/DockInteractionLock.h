#ifndef GUI_DOCKINTERACTIONLOCK_H
#define GUI_DOCKINTERACTIONLOCK_H

#include <QObject>
#include <QPointer>
#include <QAbstractButton>
#include <QDockWidget>
#include <QToolButton>

namespace gui {

class DockInteractionLock: public QObject {
    Q_OBJECT
public:
    explicit DockInteractionLock(QDockWidget& aDockWidget);
    QToolButton* lockButton() const { return mLockButton; }

private:
    bool eventFilter(QObject* aWatched, QEvent* aEvent) override;
    void attachButton();
    void updateButtonPosition();
    void updateDockBehavior();
    void updateToolTip();

    QDockWidget& mDockWidget;
    QPointer<QWidget> mContentWidget;
    QPointer<QAbstractButton> mFloatButton;
    QPointer<QToolButton> mLockButton;
    QDockWidget::DockWidgetFeatures mOriginalFeatures;
    Qt::DockWidgetAreas mOriginalAllowedAreas;
    bool mOriginalFloatButtonEnabled;
    bool mLocked;
    bool mUpdating;
    QIcon mLockedIcon;
    QIcon mUnlockedIcon;
};

} // namespace gui

#endif // GUI_DOCKINTERACTIONLOCK_H
