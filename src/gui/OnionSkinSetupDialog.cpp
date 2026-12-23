#include "gui/OnionSkinSetupDialog.h"

#include <QColorDialog>
#include <QComboBox>
#include <QFrame>
#include <QFormLayout>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>

namespace gui {

OnionSkinSetupDialog::OnionSkinSetupDialog(
    OnionSkinSettings& aSettings, const std::function<void()>& aOnChanged, QWidget* aParent
):
    QDialog(aParent, Qt::WindowTitleHint | Qt::WindowSystemMenuHint | Qt::WindowCloseButtonHint),
    mSettings(aSettings),
    mOnChanged(aOnChanged),
    mPreviousTintButton(new QPushButton(this)),
    mNextTintButton(new QPushButton(this)),
    mOpacityBox(new QSpinBox(this)),
    mBlendModeBox(new QComboBox(this)),
    mModeBox(new QComboBox(this)),
    mScopeBox(new QComboBox(this)),
    mOrderBox(new QComboBox(this)) {
    setWindowTitle(tr("Onioskin Setup"));
    setModal(false);

    auto layout = new QFormLayout(this);
    mPreviousTintButton->setFixedSize(48, 24);
    mNextTintButton->setFixedSize(48, 24);
    updateTintButton(mPreviousTintButton, mSettings.previousTint);
    updateTintButton(mNextTintButton, mSettings.nextTint);

    connect(mPreviousTintButton, &QPushButton::clicked, this, [this]() { chooseTint(true); });
    connect(mNextTintButton, &QPushButton::clicked, this, [this]() { chooseTint(false); });
    layout->addRow(tr("Previous"), mPreviousTintButton);
    layout->addRow(tr("Next"), mNextTintButton);

    mOpacityBox->setRange(0, 100);
    mOpacityBox->setSuffix("%");
    mOpacityBox->setValue(qRound(mSettings.initialOpacity * 100.0f));
    connect(mOpacityBox, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged), this, [this](int aValue) {
        mSettings.initialOpacity = aValue / 100.0f;
        mOnChanged();
    });
    layout->addRow(tr("Opacity"), mOpacityBox);

    mBlendModeBox->addItem(tr("Normal"), static_cast<int>(OnionSkinBlendMode::Normal));
    mBlendModeBox->addItem(tr("Multiply"), static_cast<int>(OnionSkinBlendMode::Multiply));
    mBlendModeBox->addItem(tr("Difference"), static_cast<int>(OnionSkinBlendMode::Difference));
    mBlendModeBox->setCurrentIndex(mBlendModeBox->findData(static_cast<int>(mSettings.blendMode)));
    connect(
        mBlendModeBox, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
        [this](int aIndex) {
            mSettings.blendMode = static_cast<OnionSkinBlendMode>(mBlendModeBox->itemData(aIndex).toInt());
            mOnChanged();
        }
    );
    layout->addRow(tr("Effect"), mBlendModeBox);

    auto separator = new QFrame(this);
    separator->setFrameShape(QFrame::HLine);
    separator->setFrameShadow(QFrame::Sunken);
    layout->addRow(separator);

    mModeBox->addItem(tr("Normal"), static_cast<int>(OnionSkinMode::Normal));
    mModeBox->addItem(tr("Fixed"), static_cast<int>(OnionSkinMode::Fixed));
    mModeBox->setCurrentIndex(mModeBox->findData(static_cast<int>(mSettings.mode)));
    connect(mModeBox, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this, [this](int aIndex) {
        mSettings.mode = static_cast<OnionSkinMode>(mModeBox->itemData(aIndex).toInt());
        mOnChanged();
    });
    layout->addRow(tr("Mode"), mModeBox);

    mScopeBox->addItem(tr("Entire scene"), static_cast<int>(OnionSkinScope::Scene));
    mScopeBox->addItem(
        tr("Current layer and descendants"), static_cast<int>(OnionSkinScope::CurrentLayerAndDescendants)
    );
    mScopeBox->setCurrentIndex(mScopeBox->findData(static_cast<int>(mSettings.scope)));
    connect(
        mScopeBox, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
        [this](int aIndex) {
            mSettings.scope = static_cast<OnionSkinScope>(mScopeBox->itemData(aIndex).toInt());
            mOnChanged();
        }
    );
    layout->addRow(tr("Layers"), mScopeBox);

    mOrderBox->addItem(tr("In front of current frame"), static_cast<int>(OnionSkinOrder::InFront));
    mOrderBox->addItem(tr("Behind current frame"), static_cast<int>(OnionSkinOrder::BehindCurrentFrame));
    mOrderBox->setCurrentIndex(mOrderBox->findData(static_cast<int>(mSettings.order)));
    connect(
        mOrderBox, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this,
        [this](int aIndex) {
            mSettings.order = static_cast<OnionSkinOrder>(mOrderBox->itemData(aIndex).toInt());
            mOnChanged();
        }
    );
    layout->addRow(tr("Render order"), mOrderBox);

    adjustSize();
    setFixedSize(size());
}

void OnionSkinSetupDialog::setMode(OnionSkinMode aMode) {
    const QSignalBlocker blocker(mModeBox);
    mModeBox->setCurrentIndex(mModeBox->findData(static_cast<int>(aMode)));
}

void OnionSkinSetupDialog::chooseTint(bool aPrevious) {
    QColor& tint = aPrevious ? mSettings.previousTint : mSettings.nextTint;
    const QColor color = QColorDialog::getColor(tint, this, aPrevious ? tr("Previous tint") : tr("Next tint"));
    if (!color.isValid())
        return;

    tint = color;
    updateTintButton(aPrevious ? mPreviousTintButton : mNextTintButton, tint);
    mOnChanged();
}

void OnionSkinSetupDialog::updateTintButton(QPushButton* aButton, const QColor& aColor) {
    aButton->setStyleSheet(QString("QPushButton { background-color: %1; }").arg(aColor.name()));
}

} // namespace gui
