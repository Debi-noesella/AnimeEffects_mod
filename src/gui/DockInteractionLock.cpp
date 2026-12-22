#include "gui/DockInteractionLock.h"

#include <QApplication>
#include <QEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QStyle>
#include <QTimer>

namespace gui {

namespace {
QIcon makeLockIcon(const QColor& aColor, bool aLocked) {
    QPixmap pixmap(24, 24);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(aColor, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);

    QPainterPath shackle;
    if (aLocked) {
        shackle.moveTo(7.5, 10.0);
        shackle.lineTo(7.5, 7.5);
        shackle.cubicTo(7.5, 2.5, 16.5, 2.5, 16.5, 7.5);
        shackle.lineTo(16.5, 10.0);
    } else {
        shackle.moveTo(7.5, 10.0);
        shackle.lineTo(7.5, 7.5);
        shackle.cubicTo(7.5, 2.5, 16.5, 2.5, 16.5, 7.5);
    }
    painter.drawPath(shackle);
    painter.drawRoundedRect(QRectF(5.0, 10.0, 14.0, 11.0), 1.5, 1.5);
    return QIcon(pixmap);
}
} // namespace

DockInteractionLock::DockInteractionLock(QDockWidget& aDockWidget):
    QObject(&aDockWidget),
    mDockWidget(aDockWidget),
    mContentWidget(aDockWidget.widget()),
    mFloatButton(),
    mLockButton(),
    mOriginalFeatures(aDockWidget.features()),
    mOriginalAllowedAreas(aDockWidget.allowedAreas()),
    mOriginalFloatButtonEnabled(false),
    mLocked(false),
    mUpdating(false),
    mLockedIcon(),
    mUnlockedIcon() {
    mDockWidget.installEventFilter(this);
    if (mContentWidget) {
        mContentWidget->installEventFilter(this);
    }
    connect(&mDockWidget, &QDockWidget::topLevelChanged, this, [this](bool) {
        updateDockBehavior();
        updateToolTip();
        updateButtonPosition();
    });
    QTimer::singleShot(0, this, [this]() { attachButton(); });
}

bool DockInteractionLock::eventFilter(QObject* aWatched, QEvent* aEvent) {
    if (aWatched == &mDockWidget &&
        (aEvent->type() == QEvent::Resize || aEvent->type() == QEvent::LayoutRequest ||
         aEvent->type() == QEvent::Show || aEvent->type() == QEvent::ChildAdded)) {
        QTimer::singleShot(0, this, [this]() {
            if (!mFloatButton || !mLockButton) {
                attachButton();
            } else {
                updateButtonPosition();
            }
        });
    } else if (aWatched == mContentWidget &&
               (aEvent->type() == QEvent::Resize || aEvent->type() == QEvent::Show)) {
        QTimer::singleShot(0, this, [this]() { updateButtonPosition(); });
    } else if (aWatched == mFloatButton &&
               (aEvent->type() == QEvent::Resize || aEvent->type() == QEvent::Move || aEvent->type() == QEvent::Show)) {
        QTimer::singleShot(0, this, [this]() { updateButtonPosition(); });
    }

    return QObject::eventFilter(aWatched, aEvent);
}

void DockInteractionLock::attachButton() {
    if (!mFloatButton) {
        mFloatButton = mDockWidget.findChild<QAbstractButton*>(QStringLiteral("qt_dockwidget_floatbutton"));
        if (!mFloatButton) {
            return;
        }
        mOriginalFloatButtonEnabled = mFloatButton->isEnabled();
        mFloatButton->installEventFilter(this);
    }

    if (!mLockButton) {
        mLockButton = new QToolButton(&mDockWidget);
        mLockButton->setObjectName(QStringLiteral("dockInteractionLockButton"));
        mLockButton->setAutoRaise(true);
        mLockButton->setCheckable(true);
        mLockButton->setFocusPolicy(Qt::NoFocus);
        const QSize nativeButtonSize = mFloatButton->size();
        mLockButton->setIconSize(QSize(qRound(nativeButtonSize.width() * 0.6), qRound(nativeButtonSize.height() * 0.6)));
        mLockButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
        mLockButton->setStyle(mFloatButton->style());
        const QColor iconColor = mFloatButton->palette().color(QPalette::ButtonText);
        mLockedIcon = makeLockIcon(iconColor, true);
        mUnlockedIcon = makeLockIcon(iconColor, false);
        connect(mLockButton, &QToolButton::toggled, this, [this](bool aLocked) {
            mLocked = aLocked;
            updateDockBehavior();
            updateToolTip();
        });
    }

    updateToolTip();
    updateDockBehavior();
    updateButtonPosition();
}

void DockInteractionLock::updateButtonPosition() {
    if (!mLockButton) {
        return;
    }

    if (mDockWidget.isFloating()) {
        if (!mContentWidget) {
            mLockButton->hide();
            return;
        }
        if (mLockButton->parentWidget() != mContentWidget) {
            mLockButton->setParent(mContentWidget);
        }
        const QSize buttonSize = mFloatButton ? mFloatButton->size() : QSize(24, 24);
        mLockButton->setGeometry(
            mContentWidget->width() - buttonSize.width() - 4,
            4,
            buttonSize.width(),
            buttonSize.height()
        );
        mLockButton->raise();
        mLockButton->show();
        return;
    }

    if (mLockButton->parentWidget() != &mDockWidget) {
        mLockButton->setParent(&mDockWidget);
    }
    if (!mFloatButton || !mFloatButton->isVisible()) {
        mLockButton->hide();
        return;
    }

    const QPoint floatButtonPos = mFloatButton->mapTo(&mDockWidget, QPoint(0, 0));
    const QSize buttonSize = mFloatButton->size();
    const int gap = QApplication::style()->pixelMetric(QStyle::PM_LayoutHorizontalSpacing) / 2;
    mLockButton->setGeometry(
        floatButtonPos.x() - buttonSize.width() - gap,
        floatButtonPos.y(),
        buttonSize.width(),
        buttonSize.height()
    );
    mLockButton->raise();
    mLockButton->show();
}

void DockInteractionLock::updateDockBehavior() {
    if (mUpdating) {
        return;
    }

    mUpdating = true;
    if (!mLocked) {
        mDockWidget.setFeatures(mOriginalFeatures);
        mDockWidget.setAllowedAreas(mOriginalAllowedAreas);
    } else if (mDockWidget.isFloating()) {
        // A floating dock remains draggable as a window, but cannot be docked again.
        mDockWidget.setFeatures(mOriginalFeatures | QDockWidget::DockWidgetMovable);
        mDockWidget.setAllowedAreas(Qt::NoDockWidgetArea);
    } else {
        // Keep the native float button available while preventing dock rearrangement.
        mDockWidget.setFeatures(mOriginalFeatures & ~QDockWidget::DockWidgetMovable);
        mDockWidget.setAllowedAreas(mOriginalAllowedAreas);
    }
    if (mFloatButton) {
        mFloatButton->setEnabled(mLocked && mDockWidget.isFloating() ? false : mOriginalFloatButtonEnabled);
    }
    mUpdating = false;
}

void DockInteractionLock::updateToolTip() {
    if (!mLockButton) {
        return;
    }

    mLockButton->setIcon(mLocked ? mLockedIcon : mUnlockedIcon);
    if (!mLocked) {
        mLockButton->setToolTip(tr("Allow moving and docking this panel"));
    } else if (mDockWidget.isFloating()) {
        mLockButton->setToolTip(tr("Panel can move but cannot be docked; click to allow docking"));
    } else {
        mLockButton->setToolTip(tr("Panel position is locked; click to allow moving"));
    }
}

} // namespace gui
