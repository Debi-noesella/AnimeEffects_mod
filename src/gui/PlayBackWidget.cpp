#include "gui/PlayBackWidget.h"
#include <QFile>
#include <QSignalBlocker>
#include <QTextStream>
#include <functional>
#include "XC.h"

namespace {
int kButtonSize = 28;
const int kButtonSpacing = 2;
const int kButtonMargin = 2;
} // namespace

namespace gui {

PlayBackWidget::PlayBackWidget(GUIResources& aResources, QWidget* aParent):
    QWidget(aParent),
    mGUIResources(aResources),
    mButtons(),
    mZoomOutButton(),
    mZoomInButton(),
    mOnionSkinButton(),
    mOnionSkinSetupButton() {
    if (mGUIResources.getTheme().contains("high_dpi")) {
        kButtonSize = 36;
    }
    const int buttonBarWidth = 2 * kButtonSize + kButtonSpacing + kButtonMargin * 2;
    const int buttonBarHeight = 5 * kButtonSize + 4 * kButtonSpacing + kButtonMargin * 2;
    this->setGeometry(0, 0, buttonBarWidth, buttonBarHeight);
    this->setMinimumWidth(buttonBarWidth);
    this->setMinimumHeight(buttonBarHeight);

    mButtons.push_back(createButton("rewind", false, 0, 0, tr("Return to initial frame")));
    mButtons.push_back(createButton("stepback", false, 1, 0, tr("One frame back")));
    mButtons.push_back(createButton("play", true, 2, 0, tr("Play")));
    mButtons.push_back(createButton("step", false, 1, 1, tr("One frame forward")));
    mButtons.push_back(createButton("fast", false, 0, 1, tr("Advance to final frame")));
    mButtons.push_back(createButton("loop", true, 2, 1, tr("Loop")));
    mZoomInButton = createZoomButton("+", 3, 0, tr("Zoom in timeline"));
    mZoomOutButton = createZoomButton("-", 3, 1, tr("Zoom out timeline"));
    mOnionSkinButton = createButton("animation", true, 4, 0, tr("Toggle onionskin"));
    mOnionSkinSetupButton = new QPushButton(this);
    mOnionSkinSetupButton->setObjectName("OnionSetup");
    mOnionSkinSetupButton->setIcon(mGUIResources.icon("OnionSetup"));
    mOnionSkinSetupButton->setIconSize(QSize(kButtonSize, kButtonSize));
    mOnionSkinSetupButton->setToolTip(tr("Onionskin setup"));
    mOnionSkinSetupButton->setFocusPolicy(Qt::NoFocus);
    mOnionSkinSetupButton->setGeometry(
        kButtonMargin + (kButtonSize + kButtonSpacing), kButtonMargin + 4 * (kButtonSize + kButtonSpacing),
        kButtonSize, kButtonSize
    );
    connect(mOnionSkinButton, &QPushButton::toggled, this, [this](bool aEnabled) {
        onOnionSkinToggled(aEnabled);
    });
    connect(mOnionSkinSetupButton, &QPushButton::clicked, this, [this]() { onOnionSkinSetupRequested(); });

    mGUIResources.onThemeChanged.connect(this, &PlayBackWidget::onThemeUpdated);
}

void PlayBackWidget::setPushDelegate(const PushDelegate& aDelegate) {
    PlayBackWidget* owner = this;
    mPushDelegate = aDelegate;

    this->connect(mButtons.at(2), &QPushButton::pressed, [=]() {
        const bool isChecked = owner->mButtons.at(2)->isChecked();
        const char* name = isChecked ? "play" : "pause";
        owner->mButtons.at(2)->setIcon(owner->mGUIResources.icon(name));
        owner->mButtons.at(2)->setToolTip(isChecked ? tr("Play") : tr("Pause"));
        owner->mPushDelegate(isChecked ? PushType_Pause : PushType_Play);
    });
    this->connect(mButtons.at(5), &QPushButton::pressed, [=]() {
        const bool isChecked = owner->mButtons.at(5)->isChecked();
        owner->mPushDelegate(isChecked ? PushType_NoLoop : PushType_Loop);
    });

    this->connect(mButtons.at(0), &QPushButton::pressed, [=]() { owner->mPushDelegate(PushType_Rewind); });
    this->connect(mButtons.at(1), &QPushButton::pressed, [=]() { owner->mPushDelegate(PushType_StepBack); });
    this->connect(mButtons.at(3), &QPushButton::pressed, [=]() { owner->mPushDelegate(PushType_Step); });
    this->connect(mButtons.at(4), &QPushButton::pressed, [=]() { owner->mPushDelegate(PushType_Fast); });
    this->connect(mZoomOutButton, &QPushButton::pressed, [=]() { owner->mPushDelegate(PushType_ZoomOut); });
    this->connect(mZoomInButton, &QPushButton::pressed, [=]() { owner->mPushDelegate(PushType_ZoomIn); });
}

bool PlayBackWidget::isLoopChecked() {
    PlayBackWidget* owner = this;
    bool isChecked = owner->mButtons.at(5)->isChecked();
    return isChecked;
}

void PlayBackWidget::checkLoop(bool checkStatus) {
    PlayBackWidget* owner = this;
    owner->mButtons.at(5)->setChecked(checkStatus);
}

void PlayBackWidget::PlayPause() {
    PlayBackWidget* owner = this;
    bool isChecked = owner->mButtons.at(2)->isChecked(
    ); // There are no functions currently available to check for playback, this'll do for now
    if (!isChecked) {
        auto name = "pause";
        owner->mButtons.at(2)->setIcon(owner->mGUIResources.icon(name));
        owner->mButtons.at(2)->setToolTip(tr("Pause"));
        owner->mPushDelegate(PushType_Play);
        owner->mButtons.at(2)->setChecked(true);
    } else {
        auto name = "play";
        owner->mButtons.at(2)->setIcon(owner->mGUIResources.icon(name));
        owner->mButtons.at(2)->setToolTip(tr("Play"));
        owner->mPushDelegate(PushType_Pause);
        owner->mButtons.at(2)->setChecked(false);
    }
}

int PlayBackWidget::constantWidth() const { return 2 * kButtonSize + kButtonSpacing + 10; }

void PlayBackWidget::pushPauseButton() {
    QPushButton* button = mButtons.at(2);
    if (button->isChecked()) {
        button->setIcon(mGUIResources.icon("play"));
        button->setChecked(false);
        mPushDelegate(PushType_Pause);
    }
}

void PlayBackWidget::setOnionSkinEnabled(bool aEnabled) {
    const QSignalBlocker blocker(mOnionSkinButton);
    mOnionSkinButton->setChecked(aEnabled);
}

QPushButton*
PlayBackWidget::createButton(
    const QString& aName, bool aIsCheckable, int aRow, int aColumn, const QString& aToolTip
) {
    QPushButton* button = new QPushButton(this);
    XC_PTR_ASSERT(button);
    button->setObjectName(aName);
    button->setIcon(mGUIResources.icon(aName));
    button->setIconSize(QSize(kButtonSize, kButtonSize));
    button->setCheckable(aIsCheckable);
    button->setToolTip(aToolTip);
    button->setFocusPolicy(Qt::NoFocus);
    const int x = kButtonMargin + aColumn * (kButtonSize + kButtonSpacing);
    const int y = kButtonMargin + aRow * (kButtonSize + kButtonSpacing);
    button->setGeometry(x, y, kButtonSize, kButtonSize);
    return button;
}

QPushButton* PlayBackWidget::createZoomButton(const QString& aText, int aRow, int aColumn, const QString& aToolTip) {
    QPushButton* button = new QPushButton(aText, this);
    XC_PTR_ASSERT(button);
    button->setObjectName(aText == "-" ? "zoomOut" : "zoomIn");
    button->setToolTip(aToolTip);
    button->setFocusPolicy(Qt::NoFocus);
    button->setFixedSize(kButtonSize, kButtonSize);
    const int x = kButtonMargin + aColumn * (kButtonSize + kButtonSpacing);
    const int y = kButtonMargin + aRow * (kButtonSize + kButtonSpacing);
    button->setGeometry(x, y, kButtonSize, kButtonSize);
    return button;
}

void PlayBackWidget::onThemeUpdated(theme::Theme& aTheme) {
    QFile stylesheet(aTheme.path() + "/stylesheet/playbackwidget.ssa");
    if (stylesheet.open(QIODevice::ReadOnly | QIODevice::Text)) {
        this->setStyleSheet(QTextStream(&stylesheet).readAll());
    }

    if (mButtons.size() > 0) {
        for (auto button : mButtons) {
            button->setIcon(mGUIResources.icon(button->objectName()));
        }
    }
    mOnionSkinButton->setIcon(mGUIResources.icon("animation"));
    mOnionSkinSetupButton->setIcon(mGUIResources.icon("OnionSetup"));
}

} // namespace gui
