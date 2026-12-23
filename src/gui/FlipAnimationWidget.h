#ifndef GUI_FLIPANIMATIONWIDGET_H
#define GUI_FLIPANIMATIONWIDGET_H

#include <QColor>
#include <QImage>
#include <QMap>
#include <QPointF>
#include <QSize>
#include <QWidget>
#include "util/Signaler.h"

class QComboBox;
class QLabel;
class QPainter;
class QScrollArea;
class QSpinBox;
class QToolButton;

namespace core {
class CameraInfo;
class Project;
}

namespace gui {

class TimeLineWidget;

class FlipAnimationWidget: public QWidget {
public:
    explicit FlipAnimationWidget(TimeLineWidget& aTimeLine, QWidget* aParent);

    void setProject(core::Project* aProject);
    void setCurrentFrame(int aFrame);
    bool isDrawingEnabled() const;
    void renderOverlay(QPainter& aPainter, const core::CameraInfo& aCamera, int aFrame) const;
    void beginStroke(int aFrame, const QPointF& aWorldPos, const QSize& aProjectCanvasSize, float aPressure);
    void continueStroke(const QPointF& aWorldPos, const QSize& aProjectCanvasSize, float aPressure);
    void endStroke();

    util::Signaler<void()> onChanged;

private:
    class TrackWidget;

    QImage* ensureDrawing(int aFrame, const QSize& aProjectCanvasSize);
    const QImage* drawingAt(int aFrame, int* aKeyFrame = nullptr) const;
    void drawSegment(const QPointF& aWorldPos, const QSize& aProjectCanvasSize, float aPressure);
    void updateTrack();
    void updateTrackGeometry();
    bool confirmDiscardChanges();
    void createNewAnimation();
    void createBlankDrawing();
    void deleteCurrentDrawing();
    void openAnimation();
    void saveAnimation();
    void saveAnimationAs();
    bool loadAnimation(const QString& aPath);
    bool writeAnimation(const QString& aPath);
    void setModified(bool aModified);

    TimeLineWidget& mTimeLine;
    QScrollArea* mTrackScroll;
    TrackWidget* mTrack;
    QToolButton* mDrawButton;
    QToolButton* mShowButton;
    QToolButton* mOnionButton;
    QComboBox* mToolBox;
    QSpinBox* mBrushSizeBox;
    QToolButton* mColorButton;
    QLabel* mFileLabel;
    QMap<int, QImage> mDrawings;
    QSize mCanvasSize;
    int mFPS;
    int mMaxFrame;
    int mCurrentFrame;
    int mStrokeFrame;
    QPointF mStrokePosition;
    QColor mBrushColor;
    QString mFilePath;
    bool mModified;
    bool mStrokeActive;
};

} // namespace gui

#endif // GUI_FLIPANIMATIONWIDGET_H
