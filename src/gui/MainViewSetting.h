#ifndef GUI_MAINVIEWSETTING
#define GUI_MAINVIEWSETTING

#include <QColor>

namespace gui {

enum class OnionSkinBlendMode {
    Normal,
    Multiply,
    Difference
};

enum class OnionSkinMode {
    Normal,
    Fixed
};

enum class OnionSkinScope {
    Scene,
    CurrentLayerAndDescendants
};

enum class OnionSkinOrder {
    InFront,
    BehindCurrentFrame
};

enum class TimeLinePlaybackMode {
    AllTimeline,
    Boundaries
};

enum class TimeLineNavigationMode {
    AllTimeline,
    Boundaries
};

struct TimeLineBoundarySettings {
    TimeLineBoundarySettings():
        playbackMode(TimeLinePlaybackMode::AllTimeline),
        navigationMode(TimeLineNavigationMode::AllTimeline),
        startFrame(0),
        endFrame(0),
        hasStart(false),
        hasEnd(false) {}

    TimeLinePlaybackMode playbackMode;
    TimeLineNavigationMode navigationMode;
    int startFrame;
    int endFrame;
    bool hasStart;
    bool hasEnd;
};

struct OnionSkinSettings {
    static constexpr int kMaxFramesPerSide = 6;

    OnionSkinSettings():
        enabled(false),
        previousFrameCount(1),
        nextFrameCount(1),
        previousTint(Qt::red),
        nextTint(Qt::blue),
        mode(OnionSkinMode::Normal),
        fixedPreviousFrame(-1),
        fixedNextFrame(-1),
        initialOpacity(0.30f),
        opacityFalloff(0.05f),
        blendMode(OnionSkinBlendMode::Normal),
        scope(OnionSkinScope::Scene),
        order(OnionSkinOrder::InFront) {}

    bool enabled;
    int previousFrameCount;
    int nextFrameCount;
    QColor previousTint;
    QColor nextTint;
    OnionSkinMode mode;
    int fixedPreviousFrame;
    int fixedNextFrame;
    float initialOpacity;
    float opacityFalloff;
    OnionSkinBlendMode blendMode;
    OnionSkinScope scope;
    OnionSkinOrder order;

    float opacityForDistance(int aDistance) const {
        return qBound(0.0f, initialOpacity - (aDistance - 1) * opacityFalloff, 1.0f);
    }
};

class MainViewSetting {
public:
    MainViewSetting():
        showLayerMesh(),
        cutImagesByTheFrame(),
        rotateViewACW(),
        resetRotateView(),
        rotateViewCW(),
        onionSkin() {}

    bool showLayerMesh;
    bool cutImagesByTheFrame;
    bool rotateViewACW;
    bool resetRotateView;
    bool rotateViewCW;
    OnionSkinSettings onionSkin;
};

} // namespace gui

#endif // GUI_MAINVIEWSETTING
