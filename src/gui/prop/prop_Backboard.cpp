#include "gui/prop/prop_Backboard.h"

#include <QEvent>
#include <QGroupBox>
#include <QMouseEvent>
#include <QScrollArea>
#include <QScrollBar>

namespace gui {
namespace prop {

    Backboard::Backboard(ViaPoint& aViaPoint, QScrollArea* aParent):
        QWidget(aParent),
        mViaPoint(aViaPoint),
        mScrollArea(aParent),
        mProject(),
        mLayout(),
        mConstantPanel(),
        mDefaultKeyPanel(),
        mCurrentKeyPanel(),
        mIsDraggingScroll(),
        mLastDragY() {
        resetLayout();
        this->installEventFilter(this);
        mScrollArea->installEventFilter(this);
        mScrollArea->viewport()->installEventFilter(this);
    }

    bool Backboard::eventFilter(QObject* aWatched, QEvent* aEvent) {
        if (aEvent->type() == QEvent::MouseButtonPress) {
            auto* mouseEvent = static_cast<QMouseEvent*>(aEvent);
            if (mouseEvent->button() == Qt::RightButton) {
                mIsDraggingScroll = true;
                mLastDragY = mouseEvent->globalPos().y();
            }
        } else if (aEvent->type() == QEvent::MouseMove && mIsDraggingScroll) {
            auto* mouseEvent = static_cast<QMouseEvent*>(aEvent);
            if (mouseEvent->buttons() & Qt::RightButton) {
                const int currentY = mouseEvent->globalPos().y();
                const int deltaY = currentY - mLastDragY;
                QScrollBar* scrollBar = mScrollArea->verticalScrollBar();
                scrollBar->setValue(scrollBar->value() - deltaY);
                mLastDragY = currentY;
                return true;
            }
            mIsDraggingScroll = false;
        } else if (aEvent->type() == QEvent::MouseButtonRelease && mIsDraggingScroll) {
            auto* mouseEvent = static_cast<QMouseEvent*>(aEvent);
            if (mouseEvent->button() == Qt::RightButton) {
                mIsDraggingScroll = false;
                return true;
            }
        }

        return QWidget::eventFilter(aWatched, aEvent);
    }

    void Backboard::resetLayout() {
        if (mLayout)
            delete mLayout;
        mLayout = new QVBoxLayout();
        mLayout->setSizeConstraint(QLayout::SetMinAndMaxSize);
        mLayout->setSpacing(0);
        mLayout->setContentsMargins(2, 2, 2, 2);
        this->setLayout(mLayout);
    }

    void Backboard::setProject(core::Project* aProject) {
        mConstantPanel.reset();
        mDefaultKeyPanel.reset();
        mCurrentKeyPanel.reset();

        resetLayout();

        mProject = aProject;

        if (mProject) {
            mConstantPanel.reset(new ConstantPanel(mViaPoint, *mProject, "Null", this));
            mLayout->addWidget(mConstantPanel.data());
            mLayout->setAlignment(mConstantPanel.data(), Qt::AlignTop);

            mDefaultKeyPanel.reset(new DefaultKeyPanel(mViaPoint, *mProject, "Null", this));
            mLayout->addWidget(mDefaultKeyPanel.data());
            mLayout->setAlignment(mDefaultKeyPanel.data(), Qt::AlignTop);

            mCurrentKeyPanel.reset(new CurrentKeyPanel(mViaPoint, *mProject, "Null", this));
            mLayout->addWidget(mCurrentKeyPanel.data());
            mLayout->setAlignment(mCurrentKeyPanel.data(), Qt::AlignTop);
        }
        mLayout->addStretch();

        for (QGroupBox* group : findChildren<QGroupBox*>()) {
            group->installEventFilter(this);
        }
    }

    void Backboard::setTarget(core::ObjectNode* aNode) {
        if (mConstantPanel) {
            mConstantPanel->setTarget(aNode);
        }
        if (mDefaultKeyPanel) {
            mDefaultKeyPanel->setTarget(aNode);
        }
        if (mCurrentKeyPanel) {
            mCurrentKeyPanel->setTarget(aNode);
        }
    }

    void Backboard::setPlayBackActivity(bool aIsActive) {
        this->setEnabled(!aIsActive);

        if (mConstantPanel) {
            mConstantPanel->setPlayBackActivity(aIsActive);
        }
        if (mDefaultKeyPanel) {
            mDefaultKeyPanel->setPlayBackActivity(aIsActive);
        }
        if (mCurrentKeyPanel) {
            mCurrentKeyPanel->setPlayBackActivity(aIsActive);
        }
    }

    void Backboard::updateAttribute() {
        if (mConstantPanel) {
            mConstantPanel->updateAttribute();
        }
    }

    void Backboard::updateKey(bool aUpdateKey, bool aUpdateDefaultKey) {
        if (aUpdateDefaultKey && mDefaultKeyPanel) {
            mDefaultKeyPanel->updateKey();
        }
        if (aUpdateKey && mCurrentKeyPanel) {
            mCurrentKeyPanel->updateKey();
        }
    }

    void Backboard::updateFrame() {
        if (mCurrentKeyPanel) {
            mCurrentKeyPanel->updateFrame();
        }
    }

} // namespace prop
} // namespace gui
