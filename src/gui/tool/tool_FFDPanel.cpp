#include "gui/tool/tool_FFDPanel.h"
#include "gui/tool/tool_ItemTable.h"

namespace {
int kButtonSize = 23;
int kButtonSpace = kButtonSize;
} // namespace

namespace gui {
namespace tool {

    FFDPanel::FFDPanel(QWidget* aParent, GUIResources& aResources):
        QGroupBox(aParent),
        mResources(aResources),
        mParam(),
        mTypeGroup(),
        mHardnessGroup(),
        mRadiusAmountLabel(),
        mRadiusAmount(),
        mRadius(),
        mPressure(),
        mBlur(),
        mEraseHardnessGroup(),
        mEraseRadius(),
        mErasePressure(),
        mSoftSelection(),
        mHullVertices(),
        mSoftRadius(),
        mSoftHardness() {
        this->setTitle(tr("Free Form Deform"));
        createBrush();
        updateTypeParam(mParam.type);
    }

    void FFDPanel::createBrush() {
        if (mResources.getTheme().contains("high_dpi")) {
            kButtonSize = 36;
            kButtonSpace = kButtonSize;
        }
        // type
        mTypeGroup.reset(new SingleOutItem(3, QSize(kButtonSpace, kButtonSpace), this));
        mTypeGroup->setChoice(mParam.type);
        mTypeGroup->setToolTips(QStringList() << tr("Move vertex") << tr("Deform mesh") << tr("Erase deformations"));
        mTypeGroup->setIcons(
            QVector<QIcon>() << mResources.icon("move") << mResources.icon("pencil") << mResources.icon("eraser")
        );
        mTypeGroup->connect([=](int aIndex) {
            this->mParam.type = (ctrl::FFDParam::Type)aIndex;
            this->updateTypeParam(this->mParam.type);
            this->onParamUpdated(true);
        });

        // hardness
        mHardnessGroup.reset(new SingleOutItem(3, QSize(kButtonSpace, kButtonSpace), this));
        mHardnessGroup->setChoice(mParam.hardness);
        mHardnessGroup->setToolTips(QStringList() << tr("Soft") << tr("Normal") << tr("Hard"));
        mHardnessGroup->setIcons(
            QVector<QIcon>() << mResources.icon("hardness1") << mResources.icon("hardness2")
                             << mResources.icon("hardness3")
        );
        mHardnessGroup->connect([=](int aIndex) {
            this->mParam.hardness = aIndex;
            this->onParamUpdated(false);
        });

        mRadiusAmountLabel = new QLabel(tr("Amount"), this);
        mRadiusAmount = new QSpinBox(this);
        mRadiusAmount->setRange(1, 100);
        mRadiusAmount->setValue(mParam.radiusAmount);
        mRadiusAmount->connect(mRadiusAmount, QOverload<int>::of(&QSpinBox::valueChanged), [=](int aValue) {
            this->mParam.radiusAmount = aValue;
            this->onParamUpdated(false);
        });

        static const int kScale = 100;

        // radius
        mRadius.reset(new SliderItem(tr("Radius"), this->palette(), this));
        mRadius->setAttribute(util::Range(5, 1000), mParam.radius, 50);
        mRadius->connectOnChanged([=](int aValue) {
            this->mParam.radius = aValue;
            this->onParamUpdated(false);
        });

        // pressure
        mPressure.reset(new SliderItem(tr("Pressure"), this->palette(), this));
        mPressure->setAttribute(util::Range(0, kScale), mParam.pressure * kScale, kScale / 10);
        mPressure->connectOnMoved([=](int aValue) {
            this->mParam.pressure = (float)aValue / kScale;
            this->onParamUpdated(false);
        });

        // blur
        mBlur.reset(new SliderItem(tr("Blur"), this->palette(), this));
        mBlur->setAttribute(util::Range(0, kScale), mParam.blur * kScale, kScale / 10);
        mBlur->connectOnMoved([=](int aValue) {
            this->mParam.blur = (float)aValue / kScale;
            this->onParamUpdated(false);
        });

        // erase hardness
        mEraseHardnessGroup.reset(new SingleOutItem(3, QSize(kButtonSpace, kButtonSpace), this));
        mEraseHardnessGroup->setChoice(mParam.eraseHardness);
        mEraseHardnessGroup->setToolTips(QStringList() << tr("Soft") << tr("Normal") << tr("Hard"));
        mEraseHardnessGroup->setIcons(
            QVector<QIcon>() << mResources.icon("hardness1") << mResources.icon("hardness2")
                             << mResources.icon("hardness3")
        );
        mEraseHardnessGroup->connect([=](int aIndex) {
            this->mParam.eraseHardness = aIndex;
            this->onParamUpdated(false);
        });

        // erase radius
        mEraseRadius.reset(new SliderItem(tr("Radius"), this->palette(), this));
        mEraseRadius->setAttribute(util::Range(5, 1000), mParam.eraseRadius, 50);
        mEraseRadius->connectOnChanged([=](int aValue) {
            this->mParam.eraseRadius = aValue;
            this->onParamUpdated(false);
        });

        // erase pressure
        mErasePressure.reset(new SliderItem(tr("Pressure"), this->palette(), this));
        mErasePressure->setAttribute(util::Range(0, kScale), mParam.erasePressure * kScale, kScale / 10);
        mErasePressure->connectOnMoved([=](int aValue) {
            this->mParam.erasePressure = (float)aValue / kScale;
            this->onParamUpdated(false);
        });

        mSoftSelection.reset(new CheckBoxItem(tr("Soft selection"), this));
        mSoftSelection->setChecked(mParam.softSelection);
        mSoftSelection->connect([=](bool aChecked) {
            this->mParam.softSelection = aChecked;
            this->updateTypeParam(this->mParam.type);
            this->onParamUpdated(false);
        });

        mSoftRadius.reset(new SliderItem(tr("Radius"), this->palette(), this));
        mSoftRadius->setAttribute(util::Range(5, 1000), mParam.softRadius, 50);
        mSoftRadius->enableVerticalDrag();
        mSoftRadius->connectOnChanged([=](int aValue) {
            this->mParam.softRadius = aValue;
            this->onParamUpdated(false);
        });

        mSoftHardness.reset(new SingleOutItem(3, QSize(kButtonSpace, kButtonSpace), this));
        mSoftHardness->setChoice(mParam.softHardness);
        mSoftHardness->setToolTips(QStringList() << tr("Soft") << tr("Normal") << tr("Hard"));
        mSoftHardness->setIcons(
            QVector<QIcon>() << mResources.icon("hardness1") << mResources.icon("hardness2")
                             << mResources.icon("hardness3")
        );
        mSoftHardness->connect([=](int aIndex) {
            this->mParam.softHardness = aIndex;
            this->onParamUpdated(false);
        });

        mHullVertices.reset(new CheckBoxItem(tr("Hull vertices"), this));
        mHullVertices->setToolTip(tr("Keep the soft-selection influence attached to the original vertex hull."));
        mHullVertices->setChecked(mParam.hullVertices);
        mHullVertices->connect([=](bool aChecked) {
            this->mParam.hullVertices = aChecked;
            this->onParamUpdated(false);
        });
    }

    void FFDPanel::updateTypeParam(ctrl::FFDParam::Type aType) {
        const bool showPencil = (aType == ctrl::FFDParam::Type_Pencil);
        const bool showEraser = (aType == ctrl::FFDParam::Type_Eraser);

        mHardnessGroup->setVisible(showPencil);
        mRadiusAmountLabel->setVisible(showPencil || showEraser);
        mRadiusAmount->setVisible(showPencil || showEraser);
        mRadius->setVisible(showPencil);
        mPressure->setVisible(showPencil);
        mBlur->setVisible(showPencil);

        mEraseHardnessGroup->setVisible(showEraser);
        mEraseRadius->setVisible(showEraser);
        mErasePressure->setVisible(showEraser);

        const bool showSoftSelection = aType == ctrl::FFDParam::Type_Drag;
        mSoftSelection->setVisible(showSoftSelection);
        mSoftRadius->setVisible(showSoftSelection && mParam.softSelection);
        mSoftHardness->setVisible(showSoftSelection && mParam.softSelection);
        mHullVertices->setVisible(showSoftSelection && mParam.softSelection);
    }

    int FFDPanel::updateGeometry(const QPoint& aPos, int aWidth) {
        static const int kItemLeft = 8;
        static const int kItemTop = 26;

        const int itemWidth = aWidth - kItemLeft * 2;
        QPoint curPos(kItemLeft, kItemTop);

        // type
        curPos.setY(mTypeGroup->updateGeometry(curPos, itemWidth) + curPos.y() + 5);

        if (mParam.type == ctrl::FFDParam::Type_Drag) {
            curPos.setY(mSoftSelection->updateGeometry(curPos, itemWidth) + curPos.y() + 5);
            if (mParam.softSelection) {
                curPos.setY(mSoftRadius->updateGeometry(curPos, itemWidth) + curPos.y() + 5);
                curPos.setY(mSoftHardness->updateGeometry(curPos, itemWidth) + curPos.y() + 5);
                curPos.setY(mHullVertices->updateGeometry(curPos, itemWidth) + curPos.y() + 5);
            }
        } else if (mParam.type == ctrl::FFDParam::Type_Pencil) {
            // hardness
            curPos.setY(mHardnessGroup->updateGeometry(curPos, itemWidth) + curPos.y() + 5);
            mRadiusAmountLabel->setGeometry(curPos.x(), curPos.y(), itemWidth - 76, 24);
            mRadiusAmount->setGeometry(curPos.x() + itemWidth - 72, curPos.y(), 72, 24);
            curPos.setY(curPos.y() + 29);
            // radius
            curPos.setY(mRadius->updateGeometry(curPos, itemWidth) + curPos.y() + 5);
            // pressure
            curPos.setY(mPressure->updateGeometry(curPos, itemWidth) + curPos.y() + 5);
            // blur
            curPos.setY(mBlur->updateGeometry(curPos, itemWidth) + curPos.y() + 5);
        } else if (mParam.type == ctrl::FFDParam::Type_Eraser) {
            // erase hardness
            curPos.setY(mEraseHardnessGroup->updateGeometry(curPos, itemWidth) + curPos.y() + 5);
            mRadiusAmountLabel->setGeometry(curPos.x(), curPos.y(), itemWidth - 76, 24);
            mRadiusAmount->setGeometry(curPos.x() + itemWidth - 72, curPos.y(), 72, 24);
            curPos.setY(curPos.y() + 29);
            // eraseRadius
            curPos.setY(mEraseRadius->updateGeometry(curPos, itemWidth) + curPos.y() + 5);
            // erasePressure
            curPos.setY(mErasePressure->updateGeometry(curPos, itemWidth) + curPos.y() + 5);
        }

        this->setGeometry(aPos.x(), aPos.y(), aWidth, curPos.y());

        return aPos.y() + curPos.y();
    }

    void FFDPanel::adjustBrushRadiusBySteps(int aSteps) {
        if (aSteps == 0)
            return;

        if (mParam.type == ctrl::FFDParam::Type_Pencil) {
            mRadius->setValue(mParam.radius + aSteps * mParam.radiusAmount);
        } else if (mParam.type == ctrl::FFDParam::Type_Eraser) {
            mEraseRadius->setValue(mParam.eraseRadius + aSteps * mParam.radiusAmount);
        } else if (mParam.type == ctrl::FFDParam::Type_Drag && mParam.softSelection) {
            mSoftRadius->setValue(mParam.softRadius + aSteps * mParam.radiusAmount);
        }
    }

} // namespace tool
} // namespace gui
