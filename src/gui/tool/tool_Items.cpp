#include "XC.h"
#include "gui/tool/tool_Items.h"
#include "gui/tool/tool_ItemTable.h"
#include <QMouseEvent>

namespace gui {
namespace tool {

    namespace {
    class VerticalDragLabel: public QLabel {
    public:
        explicit VerticalDragLabel(QWidget* aParent): QLabel(aParent), mPixelsPerStep(0), mStartY(0), mStartValue(0) {
            setMouseTracking(true);
        }

        void setVerticalDrag(int aPixelsPerStep, const std::function<void(int)>& aSetValue) {
            mPixelsPerStep = aPixelsPerStep;
            mSetValue = aSetValue;
            setCursor(mPixelsPerStep > 0 ? Qt::SizeVerCursor : Qt::ArrowCursor);
            setToolTip(mPixelsPerStep > 0 ? tr("Drag vertically to adjust") : QString());
        }

    protected:
        void mousePressEvent(QMouseEvent* aEvent) override {
            if (mPixelsPerStep > 0 && aEvent->button() == Qt::LeftButton) {
                mStartY = aEvent->pos().y();
                mStartValue = mValue();
                aEvent->accept();
                return;
            }
            QLabel::mousePressEvent(aEvent);
        }

        void mouseMoveEvent(QMouseEvent* aEvent) override {
            if (mPixelsPerStep > 0 && (aEvent->buttons() & Qt::LeftButton)) {
                const int delta = (mStartY - aEvent->pos().y()) / mPixelsPerStep;
                mSetValue(mStartValue + delta);
                aEvent->accept();
                return;
            }
            QLabel::mouseMoveEvent(aEvent);
        }

    public:
        std::function<int()> mValue;
        std::function<void(int)> mSetValue;

    private:
        int mPixelsPerStep;
        int mStartY;
        int mStartValue;
    };
    } // namespace

    //-------------------------------------------------------------------------------------------------
    SingleOutItem::SingleOutItem(int aButtonCount, const QSize& aButtonSize, QWidget* aParent):
        mGroup(), mButtons(), mButtonSize(aButtonSize), mButtonNum(aButtonCount) {
        XC_PTR_ASSERT(aParent);
        mGroup = new QButtonGroup(aParent);
        mGroup->setExclusive(true);

        mButtons.resize(mButtonNum);

        for (int i = 0; i < mButtonNum; ++i) {
            mButtons[i] = new QPushButton(aParent);
            mButtons[i]->setCheckable(true);
            mButtons[i]->setFocusPolicy(Qt::NoFocus);
            mGroup->addButton(mButtons[i]);
        }
    }

    void SingleOutItem::setToolTips(const QStringList& aTips) {
        int i = 0;
        for (auto tip : aTips) {
            if (i < mButtons.size()) {
                mButtons.at(i)->setToolTip(tip);
                ++i;
            } else {
                break;
            }
        }
    }

    void SingleOutItem::setIcons(const QVector<QIcon*>& aIcons) {
        int i = 0;
        for (auto icon : aIcons) {
            if (i < mButtons.size()) {
                mButtons.at(i)->setIcon(*icon);
                mButtons.at(i)->setIconSize(mButtonSize);
                ++i;
            } else {
                break;
            }
        }
    }

    void SingleOutItem::setIcons(const QVector<QIcon>& aIcons) {
        int i = 0;
        for (auto icon : aIcons) {
            if (i < mButtons.size()) {
                mButtons.at(i)->setIcon(icon);
                mButtons.at(i)->setIconSize(mButtonSize);
                ++i;
            } else {
                break;
            }
        }
    }

    void SingleOutItem::setChoice(int aButtonIndex) { mButtons.at(aButtonIndex)->setChecked(true); }

    void SingleOutItem::connect(const std::function<void(int)>& aPressed) {
        for (int i = 0; i < mButtonNum; ++i) {
            mGroup->connect(mButtons[i], &QPushButton::pressed, [=]() { aPressed(i); });
        }
    }

    int SingleOutItem::updateGeometry(const QPoint& aPos, int aWidth) {
        // type
        ItemTable table(aPos, aWidth, mButtonSize);
        for (auto button : mButtons) {
            table.pushGeometry(*button);
        }
        return table.height();
    }

    //-------------------------------------------------------------------------------------------------
    SliderItem::SliderItem(const QString& aLabel, const QPalette& aPalette, QWidget* aParent):
        mLabel(), mSlider(), mText(aLabel) {
        XC_PTR_ASSERT(aParent);

        auto label = new VerticalDragLabel(aParent);
        mLabel = label;
        mLabel->setPalette(aPalette);
        mLabel->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);

        mSlider = new QSlider(Qt::Horizontal, aParent);
        mSlider->setFocusPolicy(Qt::NoFocus);
        mSlider->connect(mSlider, &QSlider::valueChanged, [=](int aValue) { this->updateText(aValue); });
        label->mValue = [=]() { return mSlider->value(); };
        label->mSetValue = [=](int aValue) { mSlider->setValue(aValue); };
    }

    void SliderItem::setAttribute(const util::Range& aRange, int aValue, int aPageStep, int aStep) {
        mSlider->setRange(aRange.min(), aRange.max());
        mSlider->setSingleStep(aStep);
        mSlider->setPageStep(aPageStep);
        mSlider->setValue(aValue);
        updateText(aValue);
    }

    void SliderItem::connectOnChanged(const std::function<void(int)>& aValueChanged) {
        mSlider->connect(mSlider, &QSlider::valueChanged, aValueChanged);
    }

    void SliderItem::connectOnMoved(const std::function<void(int)>& aSliderMoved) {
        mSlider->connect(mSlider, &QSlider::sliderMoved, aSliderMoved);
    }

    void SliderItem::enableVerticalDrag(int aPixelsPerStep) {
        XC_ASSERT(aPixelsPerStep > 0);
        auto label = static_cast<VerticalDragLabel*>(mLabel);
        label->setVerticalDrag(aPixelsPerStep, [=](int aValue) { mSlider->setValue(aValue); });
    }

    int SliderItem::updateGeometry(const QPoint& aPos, int aWidth) {
        static const int kLabelHeight = 16;
        static const int kSliderHeight = 16;
        mLabel->setGeometry(aPos.x(), aPos.y(), aWidth, kLabelHeight);
        mSlider->setGeometry(aPos.x(), aPos.y() + kLabelHeight, aWidth, kSliderHeight);
        return kLabelHeight + kSliderHeight;
    }

    void SliderItem::updateText(int aValue) { mLabel->setText(mText + ":  " + QString::number(aValue)); }

    //-------------------------------------------------------------------------------------------------
    CheckBoxItem::CheckBoxItem(const QString& aLabel, QWidget* aParent): mCheckBox() {
        XC_PTR_ASSERT(aParent);

        mCheckBox = new QCheckBox(aLabel, aParent);
        mCheckBox->setObjectName("checkItem");
        mCheckBox->setFocusPolicy(Qt::NoFocus);
    }

    void CheckBoxItem::setToolTip(const QString& aTip) { mCheckBox->setToolTip(aTip); }

    void CheckBoxItem::setChecked(bool aChecked) { mCheckBox->setChecked(aChecked); }

    void CheckBoxItem::connect(const std::function<void(bool)>& aValueChanged) {
        mCheckBox->connect(mCheckBox, &QCheckBox::clicked, aValueChanged);
    }

    int CheckBoxItem::updateGeometry(const QPoint& aPos, int aWidth) {
        // qDebug() << mCheckBox->width() << mCheckBox->height() << mCheckBox->sizeHint();
        // const int height = mCheckBox->height();
        const int height = mCheckBox->sizeHint().height();
        // const int height = 16;
        mCheckBox->setGeometry(aPos.x(), aPos.y(), aWidth, height);
        return height;
    }

} // namespace tool
} // namespace gui
