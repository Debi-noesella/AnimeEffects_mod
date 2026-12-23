#include "gui/FlipAnimationWidget.h"

#include <QAction>
#include <QBuffer>
#include <QColorDialog>
#include <QComboBox>
#include <QDataStream>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QToolButton>
#include <QTransform>
#include <QVBoxLayout>
#include <iterator>
#include <QtMath>
#include "core/CameraInfo.h"
#include "core/Project.h"
#include "gui/TimeLineWidget.h"

namespace gui {
namespace {

const char kFlipAnimationMagic[] = "AEFLIP01";
const quint32 kFlipAnimationVersion = 1;
const qint64 kMaximumFlipFileSize = 512LL * 1024 * 1024;
const quint32 kMaximumFrameImageSize = 128 * 1024 * 1024;
const quint32 kMaximumDrawingCount = 100000;
const int kMaximumCanvasDimension = 16384;
const qint64 kMaximumCanvasPixels = 100LL * 1024 * 1024;
const int kTrackHeight = 30;

QImage tintedImage(const QImage& aImage, const QColor& aTint) {
    if (aImage.isNull())
        return QImage();
    QImage tinted(aImage.size(), QImage::Format_ARGB32_Premultiplied);
    tinted.fill(aTint);
    QPainter painter(&tinted);
    painter.setCompositionMode(QPainter::CompositionMode_DestinationIn);
    painter.drawImage(QPoint(), aImage);
    return tinted;
}

bool isValidCanvasSize(const QSize& aSize) {
    return aSize.width() > 0 && aSize.height() > 0 && aSize.width() <= kMaximumCanvasDimension &&
        aSize.height() <= kMaximumCanvasDimension &&
        static_cast<qint64>(aSize.width()) * aSize.height() <= kMaximumCanvasPixels;
}

} // namespace

class FlipAnimationWidget::TrackWidget: public QWidget {
public:
    explicit TrackWidget(FlipAnimationWidget& aOwner): QWidget(&aOwner), mOwner(aOwner) {
        setFixedHeight(kTrackHeight);
    }

protected:
    void paintEvent(QPaintEvent* aEvent) override {
        QPainter painter(this);
        painter.fillRect(rect(), QColor(38, 38, 38));
        painter.setRenderHint(QPainter::Antialiasing, false);

        const int frameCount = qMax(1, mOwner.mMaxFrame + 1);
        const int firstVisibleFrame = qMax(
            0, mOwner.mTimeLine.pixelToFrame(aEvent->rect().left()) - 1
        );
        const int lastVisibleFrame = qMin(
            frameCount - 1, mOwner.mTimeLine.pixelToFrame(aEvent->rect().right()) + 1
        );
        painter.setPen(QPen(QColor(80, 80, 80), 1));
        for (int frame = firstVisibleFrame; frame <= lastVisibleFrame; ++frame) {
            const int left = mOwner.mTimeLine.frameToPixel(frame);
            painter.drawLine(left, 0, left, height());
        }

        int activeExposure = -1;
        auto drawing = mOwner.mDrawings.lowerBound(firstVisibleFrame);
        if (drawing != mOwner.mDrawings.cbegin() && drawing.key() > firstVisibleFrame)
            --drawing;
        while (drawing != mOwner.mDrawings.cend()) {
            const int firstFrame = drawing.key();
            if (firstFrame > lastVisibleFrame)
                break;
            const int nextFrame = std::next(drawing) == mOwner.mDrawings.cend()
                ? frameCount
                : std::next(drawing).key();
            const int left = mOwner.mTimeLine.frameToPixel(firstFrame);
            const int right = mOwner.mTimeLine.frameToPixel(qMin(nextFrame, frameCount) - 1) +
                mOwner.mTimeLine.frameWidth();
            painter.fillRect(
                QRect(left + 1, 5, qMax(2, right - left - 2), height() - 10),
                QColor(100, 175, 220, 190)
            );
            painter.setPen(QColor(235, 245, 255));
            painter.drawLine(left + 1, 5, left + 1, height() - 5);
            painter.setPen(QPen(QColor(80, 80, 80), 1));
            if (mOwner.mCurrentFrame >= firstFrame && mOwner.mCurrentFrame < nextFrame)
                activeExposure = firstFrame;
            ++drawing;
        }

        const int currentX = mOwner.mTimeLine.frameToPixel(mOwner.mCurrentFrame);
        painter.setPen(QPen(QColor(255, 190, 64), 2));
        painter.drawLine(currentX, 0, currentX, height());
        if (activeExposure >= 0) {
            painter.setPen(QColor(255, 255, 255));
            painter.drawText(QRect(5, 0, 105, height()), Qt::AlignVCenter, tr("Drawing %1").arg(activeExposure + 1));
        } else {
            painter.setPen(QColor(195, 195, 195));
            painter.drawText(QRect(5, 0, 120, height()), Qt::AlignVCenter, tr("No drawing"));
        }
    }

    void mousePressEvent(QMouseEvent* aEvent) override {
        if (aEvent->button() == Qt::LeftButton) {
            const int pixel = aEvent->pos().x() + mOwner.mTrackScroll->horizontalScrollBar()->value();
            mOwner.mTimeLine.setFrame(core::Frame(mOwner.mTimeLine.pixelToFrame(pixel)));
            aEvent->accept();
            return;
        }
        QWidget::mousePressEvent(aEvent);
    }

private:
    FlipAnimationWidget& mOwner;
};

FlipAnimationWidget::FlipAnimationWidget(TimeLineWidget& aTimeLine, QWidget* aParent):
    QWidget(aParent),
    mTimeLine(aTimeLine),
    mTrackScroll(new QScrollArea(this)),
    mTrack(new TrackWidget(*this)),
    mDrawButton(new QToolButton(this)),
    mShowButton(new QToolButton(this)),
    mOnionButton(new QToolButton(this)),
    mToolBox(new QComboBox(this)),
    mBrushSizeBox(new QSpinBox(this)),
    mColorButton(new QToolButton(this)),
    mFileLabel(new QLabel(tr("No .flipanim file"), this)),
    mDrawings(),
    mCanvasSize(),
    mFPS(24),
    mMaxFrame(qMax(0, aTimeLine.maxFrame())),
    mCurrentFrame(aTimeLine.currentFrame().get()),
    mStrokeFrame(-1),
    mStrokePosition(),
    mBrushColor(Qt::black),
    mFilePath(),
    mModified(false),
    mStrokeActive(false) {
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);

    auto controls = new QHBoxLayout();
    controls->setContentsMargins(2, 0, 2, 0);

    auto newAnimationButton = new QPushButton(tr("New"), this);
    newAnimationButton->setToolTip(tr("Create a new empty reference animation"));
    auto newButton = new QPushButton(tr("New blank"), this);
    newButton->setToolTip(tr("Create a blank drawing at the current frame"));
    auto deleteButton = new QPushButton(tr("Delete drawing"), this);
    auto openButton = new QPushButton(tr("Open .flipanim"), this);
    auto saveButton = new QPushButton(tr("Save .flipanim"), this);
    mDrawButton->setText(tr("Draw"));
    mDrawButton->setCheckable(true);
    mDrawButton->setToolTip(tr("Enable drawing on the reference animation"));
    mShowButton->setText(tr("Show"));
    mShowButton->setCheckable(true);
    mShowButton->setChecked(true);
    mShowButton->setToolTip(tr("Show reference drawings over the canvas"));
    mOnionButton->setText(tr("Onion"));
    mOnionButton->setCheckable(true);
    mOnionButton->setChecked(true);
    mOnionButton->setToolTip(tr("Show previous and next reference drawings"));
    mToolBox->addItem(tr("Pencil"));
    mToolBox->addItem(tr("Eraser"));
    mToolBox->setToolTip(tr("Reference drawing tool"));
    mBrushSizeBox->setRange(1, 256);
    mBrushSizeBox->setValue(4);
    mBrushSizeBox->setPrefix(tr("Size "));
    mColorButton->setText(mBrushColor.name());
    mColorButton->setToolTip(tr("Pencil color"));

    controls->addWidget(newAnimationButton);
    controls->addWidget(newButton);
    controls->addWidget(deleteButton);
    controls->addWidget(openButton);
    controls->addWidget(saveButton);
    controls->addWidget(mDrawButton);
    controls->addWidget(mShowButton);
    controls->addWidget(mOnionButton);
    controls->addWidget(mToolBox);
    controls->addWidget(mBrushSizeBox);
    controls->addWidget(mColorButton);
    controls->addWidget(mFileLabel, 1);
    layout->addLayout(controls);

    mTrackScroll->setWidget(mTrack);
    mTrackScroll->setWidgetResizable(false);
    mTrackScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    mTrackScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    mTrackScroll->setFixedHeight(kTrackHeight + 2);
    layout->addWidget(mTrackScroll);
    setMinimumHeight(kTrackHeight + 36);

    connect(newAnimationButton, &QPushButton::clicked, this, [this]() { createNewAnimation(); });
    connect(newButton, &QPushButton::clicked, this, [this]() { createBlankDrawing(); });
    connect(deleteButton, &QPushButton::clicked, this, [this]() { deleteCurrentDrawing(); });
    connect(openButton, &QPushButton::clicked, this, [this]() { openAnimation(); });
    connect(saveButton, &QPushButton::clicked, this, [this]() { saveAnimation(); });
    connect(mShowButton, &QToolButton::toggled, this, [this]() { onChanged(); });
    connect(mOnionButton, &QToolButton::toggled, this, [this]() { onChanged(); });
    connect(mDrawButton, &QToolButton::toggled, this, [this]() { onChanged(); });
    connect(mColorButton, &QToolButton::clicked, this, [this]() {
        const QColor color = QColorDialog::getColor(mBrushColor, this, tr("Reference pencil color"));
        if (color.isValid()) {
            mBrushColor = color;
            mColorButton->setText(color.name());
        }
    });

    connect(mTimeLine.horizontalScrollBar(), &QScrollBar::valueChanged, this, [this](int aValue) {
        mTrackScroll->horizontalScrollBar()->setValue(aValue);
    });
    connect(mTrackScroll->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this](int aValue) {
        mTimeLine.horizontalScrollBar()->setValue(aValue);
    });
    mTimeLine.onTimelineGeometryChanged.connect([this]() { updateTrackGeometry(); });
    mTimeLine.onFrameUpdated.connect([this]() {
        setCurrentFrame(mTimeLine.currentFrame().get());
    });
    updateTrackGeometry();
}

void FlipAnimationWidget::setProject(core::Project* aProject) {
    if (aProject) {
        if (mFilePath.isEmpty() && mDrawings.isEmpty())
            mFPS = aProject->attribute().fps();
        mMaxFrame = qMax(mMaxFrame, qMax(0, aProject->attribute().maxFrame()));
        if (mCanvasSize.isEmpty())
            mCanvasSize = aProject->attribute().imageSize();
    } else {
        mMaxFrame = qMax(mMaxFrame, mDrawings.isEmpty() ? 0 : mDrawings.lastKey());
    }
    setCurrentFrame(mTimeLine.currentFrame().get());
    updateTrackGeometry();
    updateTrack();
    onChanged();
}

void FlipAnimationWidget::setCurrentFrame(int aFrame) {
    mCurrentFrame = qBound(0, aFrame, qMax(0, mMaxFrame));
    updateTrack();
}

bool FlipAnimationWidget::isDrawingEnabled() const { return mDrawButton->isChecked(); }

const QImage* FlipAnimationWidget::drawingAt(int aFrame, int* aKeyFrame) const {
    auto it = mDrawings.upperBound(qMax(0, aFrame));
    if (it == mDrawings.begin())
        return nullptr;
    --it;
    if (aKeyFrame)
        *aKeyFrame = it.key();
    return &it.value();
}

void FlipAnimationWidget::renderOverlay(QPainter& aPainter, const core::CameraInfo& aCamera, int aFrame) const {
    if (!mShowButton->isChecked() || mDrawings.isEmpty() || aCamera.imageSize().isEmpty())
        return;

    int currentKey = -1;
    const QImage* current = drawingAt(aFrame, &currentKey);
    if (!current)
        return;

    const int frameCount = qMax(1, mMaxFrame + 1);
    const int previousKey = mDrawings.lowerBound(currentKey) == mDrawings.begin()
        ? -1
        : std::prev(mDrawings.lowerBound(currentKey)).key();
    const auto nextIt = mDrawings.upperBound(currentKey);
    const int nextKey = nextIt == mDrawings.end() || nextIt.key() >= frameCount ? -1 : nextIt.key();

    QTransform transform;
    const QVector2D center = aCamera.center();
    transform.translate(center.x(), center.y());
    transform.rotate(qRadiansToDegrees(aCamera.rotate()));
    transform.scale(aCamera.scale(), aCamera.scale());
    transform.translate(-aCamera.imageSize().width() * 0.5, -aCamera.imageSize().height() * 0.5);

    aPainter.save();
    aPainter.setWorldTransform(transform, true);
    const QRectF targetRect(QPointF(0.0, 0.0), QSizeF(aCamera.imageSize()));
    if (mOnionButton->isChecked()) {
        if (previousKey >= 0) {
            aPainter.setOpacity(0.35);
            aPainter.drawImage(targetRect, tintedImage(mDrawings.value(previousKey), QColor(255, 70, 70)));
        }
        if (nextKey >= 0) {
            aPainter.setOpacity(0.35);
            aPainter.drawImage(targetRect, tintedImage(mDrawings.value(nextKey), QColor(70, 145, 255)));
        }
    }
    aPainter.setOpacity(1.0);
    aPainter.drawImage(targetRect, *current);
    aPainter.restore();
}

QImage* FlipAnimationWidget::ensureDrawing(int aFrame, const QSize& aProjectCanvasSize) {
    const int frame = qBound(0, aFrame, qMax(0, mMaxFrame));
    auto existing = mDrawings.find(frame);
    if (existing != mDrawings.end())
        return &existing.value();

    QImage image;
    const QImage* heldDrawing = drawingAt(frame);
    if (heldDrawing) {
        image = heldDrawing->copy();
    } else {
        QSize size = mCanvasSize.isEmpty() ? aProjectCanvasSize : mCanvasSize;
        if (!isValidCanvasSize(size))
            return nullptr;
        image = QImage(size, QImage::Format_ARGB32_Premultiplied);
        if (image.isNull())
            return nullptr;
        image.fill(Qt::transparent);
        if (mCanvasSize.isEmpty())
            mCanvasSize = size;
    }
    auto inserted = mDrawings.insert(frame, image);
    setModified(true);
    updateTrack();
    return &inserted.value();
}

void FlipAnimationWidget::beginStroke(
    int aFrame, const QPointF& aWorldPos, const QSize& aProjectCanvasSize, float aPressure
) {
    QImage* image = ensureDrawing(aFrame, aProjectCanvasSize);
    if (!image)
        return;
    mStrokeFrame = qBound(0, aFrame, qMax(0, mMaxFrame));
    mStrokePosition = QPointF(
        aWorldPos.x() * image->width() / qMax(1, aProjectCanvasSize.width()),
        aWorldPos.y() * image->height() / qMax(1, aProjectCanvasSize.height())
    );
    mStrokeActive = true;
    drawSegment(aWorldPos, aProjectCanvasSize, aPressure);
}

void FlipAnimationWidget::continueStroke(
    const QPointF& aWorldPos, const QSize& aProjectCanvasSize, float aPressure
) {
    if (mStrokeActive)
        drawSegment(aWorldPos, aProjectCanvasSize, aPressure);
}

void FlipAnimationWidget::drawSegment(
    const QPointF& aWorldPos, const QSize& aProjectCanvasSize, float aPressure
) {
    auto it = mDrawings.find(mStrokeFrame);
    if (it == mDrawings.end() || aProjectCanvasSize.isEmpty())
        return;

    const QPointF imagePos(
        aWorldPos.x() * it->width() / aProjectCanvasSize.width(),
        aWorldPos.y() * it->height() / aProjectCanvasSize.height()
    );
    const float pressure = qBound(0.05f, aPressure, 1.0f);
    const qreal scaleX = static_cast<qreal>(it->width()) / aProjectCanvasSize.width();
    const qreal scaleY = static_cast<qreal>(it->height()) / aProjectCanvasSize.height();
    const qreal brushWidth = qMax<qreal>(1.0, mBrushSizeBox->value() * pressure * (scaleX + scaleY) * 0.5);

    QPainter painter(&it.value());
    painter.setRenderHint(QPainter::Antialiasing);
    if (mToolBox->currentIndex() == 1) {
        painter.setCompositionMode(QPainter::CompositionMode_DestinationOut);
    } else {
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    }
    QPen pen(mBrushColor, brushWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter.setPen(pen);
    if (mStrokePosition == imagePos)
        painter.drawPoint(imagePos);
    else
        painter.drawLine(mStrokePosition, imagePos);
    mStrokePosition = imagePos;
    setModified(true);
    onChanged();
}

void FlipAnimationWidget::endStroke() {
    mStrokeActive = false;
    mStrokeFrame = -1;
    updateTrack();
}

void FlipAnimationWidget::updateTrack() {
    mTrack->update();
    onChanged();
}

void FlipAnimationWidget::updateTrackGeometry() {
    mTrack->setFixedWidth(qMax(mTimeLine.timelineContentWidth(), mTrackScroll->viewport()->width()));
    mTrackScroll->horizontalScrollBar()->setValue(mTimeLine.horizontalScrollBar()->value());
    mTrack->update();
}

bool FlipAnimationWidget::confirmDiscardChanges() {
    if (!mModified)
        return true;
    return QMessageBox::question(
               this, tr("Unsaved reference animation"), tr("Discard unsaved changes to the reference animation?")
           ) == QMessageBox::Yes;
}

void FlipAnimationWidget::createNewAnimation() {
    if (!confirmDiscardChanges())
        return;
    mDrawings.clear();
    mFilePath.clear();
    mCanvasSize = mTimeLine.projectCanvasSize();
    mFPS = mTimeLine.projectFPS();
    mMaxFrame = qMax(0, mTimeLine.maxFrame());
    setModified(false);
    mFileLabel->setText(tr("Untitled .flipanim"));
    updateTrack();
}

void FlipAnimationWidget::createBlankDrawing() {
    if (mCanvasSize.isEmpty())
        mCanvasSize = mTimeLine.projectCanvasSize();
    if (!isValidCanvasSize(mCanvasSize)) {
        QMessageBox::warning(this, tr("Drawing error"), tr("The project canvas size is not supported."));
        return;
    }

    QImage image(mCanvasSize, QImage::Format_ARGB32_Premultiplied);
    if (image.isNull()) {
        QMessageBox::warning(this, tr("Drawing error"), tr("Could not allocate a reference drawing."));
        return;
    }
    image.fill(Qt::transparent);
    mDrawings.insert(qBound(0, mCurrentFrame, qMax(0, mMaxFrame)), image);
    setModified(true);
    updateTrack();
}

void FlipAnimationWidget::deleteCurrentDrawing() {
    int keyFrame = -1;
    if (!drawingAt(mCurrentFrame, &keyFrame))
        return;
    mDrawings.remove(keyFrame);
    setModified(true);
    updateTrack();
}

void FlipAnimationWidget::openAnimation() {
    if (!confirmDiscardChanges())
        return;
    const QString path = QFileDialog::getOpenFileName(this, tr("Open reference animation"), QString(),
                                                       tr("Flip animation (*.flipanim)"));
    if (!path.isEmpty())
        loadAnimation(path);
}

void FlipAnimationWidget::saveAnimation() {
    if (mFilePath.isEmpty()) {
        saveAnimationAs();
        return;
    }
    if (writeAnimation(mFilePath)) {
        setModified(false);
        mFileLabel->setText(QFileInfo(mFilePath).fileName());
    }
}

void FlipAnimationWidget::saveAnimationAs() {
    QString path = QFileDialog::getSaveFileName(this, tr("Save reference animation"), QString(),
                                                 tr("Flip animation (*.flipanim)"));
    if (path.isEmpty())
        return;
    if (QFileInfo(path).suffix().isEmpty())
        path += ".flipanim";
    if (writeAnimation(path)) {
        mFilePath = path;
        setModified(false);
        mFileLabel->setText(QFileInfo(path).fileName());
    }
}

bool FlipAnimationWidget::loadAnimation(const QString& aPath) {
    QFile file(aPath);
    if (!file.open(QIODevice::ReadOnly) || file.size() > kMaximumFlipFileSize) {
        QMessageBox::warning(this, tr("Open error"), tr("Could not open this .flipanim file."));
        return false;
    }

    QDataStream in(&file);
    in.setVersion(QDataStream::Qt_5_15);
    char magic[sizeof(kFlipAnimationMagic) - 1];
    if (in.readRawData(magic, sizeof(magic)) != sizeof(magic) ||
        QByteArray(magic, sizeof(magic)) != QByteArray(kFlipAnimationMagic, sizeof(magic))) {
        QMessageBox::warning(this, tr("Open error"), tr("This is not a supported .flipanim file."));
        return false;
    }

    quint32 version = 0;
    qint32 width = 0;
    qint32 height = 0;
    qint32 fps = 0;
    qint32 maxFrame = 0;
    quint32 drawingCount = 0;
    in >> version >> width >> height >> fps >> maxFrame >> drawingCount;
    if (in.status() != QDataStream::Ok || version != kFlipAnimationVersion || width <= 0 || height <= 0 ||
        width > kMaximumCanvasDimension || height > kMaximumCanvasDimension ||
        static_cast<qint64>(width) * height > kMaximumCanvasPixels || fps < 1 || fps > 240 ||
        maxFrame < 0 || maxFrame > 1000000 || drawingCount > kMaximumDrawingCount ||
        drawingCount > static_cast<quint32>(maxFrame + 1)) {
        QMessageBox::warning(this, tr("Open error"), tr("The .flipanim file contains invalid metadata."));
        return false;
    }

    QMap<int, QImage> drawings;
    qint64 totalDecodedPixels = 0;
    for (quint32 i = 0; i < drawingCount; ++i) {
        qint32 frame = -1;
        quint32 dataSize = 0;
        in >> frame >> dataSize;
        if (in.status() != QDataStream::Ok || frame < 0 || frame > maxFrame ||
            dataSize == 0 || dataSize > kMaximumFrameImageSize || dataSize > static_cast<quint32>(file.bytesAvailable())) {
            QMessageBox::warning(this, tr("Open error"), tr("The .flipanim file contains invalid frame data."));
            return false;
        }
        QByteArray data(static_cast<int>(dataSize), '\0');
        if (in.readRawData(data.data(), static_cast<int>(dataSize)) != static_cast<int>(dataSize)) {
            QMessageBox::warning(this, tr("Open error"), tr("The .flipanim file is incomplete."));
            return false;
        }
        totalDecodedPixels += static_cast<qint64>(width) * height;
        if (totalDecodedPixels > 128LL * 1024 * 1024) {
            QMessageBox::warning(this, tr("Open error"), tr("The .flipanim file contains too much image data."));
            return false;
        }
        QBuffer imageBuffer(&data);
        if (!imageBuffer.open(QIODevice::ReadOnly)) {
            QMessageBox::warning(this, tr("Open error"), tr("A drawing in the .flipanim file is invalid."));
            return false;
        }
        QImageReader imageReader(&imageBuffer, "PNG");
        if (imageReader.size() != QSize(width, height)) {
            QMessageBox::warning(this, tr("Open error"), tr("A drawing in the .flipanim file is invalid."));
            return false;
        }
        QImage image;
        if (!imageReader.read(&image) || image.size() != QSize(width, height)) {
            QMessageBox::warning(this, tr("Open error"), tr("A drawing in the .flipanim file is invalid."));
            return false;
        }
        if (drawings.contains(frame)) {
            QMessageBox::warning(this, tr("Open error"), tr("The .flipanim file contains duplicate frame numbers."));
            return false;
        }
        drawings.insert(frame, image.convertToFormat(QImage::Format_ARGB32_Premultiplied));
    }

    if (in.status() != QDataStream::Ok || !file.atEnd()) {
        QMessageBox::warning(this, tr("Open error"), tr("The .flipanim file contains invalid trailing data."));
        return false;
    }

    mDrawings = drawings;
    mCanvasSize = QSize(width, height);
    mFPS = fps;
    mMaxFrame = qMax(maxFrame, mTimeLine.maxFrame());
    mFilePath = aPath;
    setModified(false);
    mFileLabel->setText(QFileInfo(aPath).fileName());
    updateTrackGeometry();
    updateTrack();
    return true;
}

bool FlipAnimationWidget::writeAnimation(const QString& aPath) {
    if (!isValidCanvasSize(mCanvasSize)) {
        QMessageBox::warning(this, tr("Save error"), tr("The reference animation canvas size is invalid."));
        return false;
    }

    QSaveFile file(aPath);
    if (!file.open(QIODevice::WriteOnly)) {
        QMessageBox::warning(this, tr("Save error"), tr("Could not write the .flipanim file."));
        return false;
    }

    QDataStream out(&file);
    out.setVersion(QDataStream::Qt_5_15);
    if (out.writeRawData(kFlipAnimationMagic, sizeof(kFlipAnimationMagic) - 1) != sizeof(kFlipAnimationMagic) - 1) {
        file.cancelWriting();
        QMessageBox::warning(this, tr("Save error"), tr("Could not write the .flipanim header."));
        return false;
    }
    out << kFlipAnimationVersion << qint32(mCanvasSize.width()) << qint32(mCanvasSize.height())
        << qint32(mFPS) << qint32(qMax(mMaxFrame, mDrawings.isEmpty() ? 0 : mDrawings.lastKey()))
        << quint32(mDrawings.size());

    for (auto it = mDrawings.cbegin(); it != mDrawings.cend(); ++it) {
        QByteArray imageData;
        QBuffer buffer(&imageData);
        if (!buffer.open(QIODevice::WriteOnly) || !it.value().save(&buffer, "PNG") ||
            imageData.isEmpty() || imageData.size() > static_cast<int>(kMaximumFrameImageSize)) {
            file.cancelWriting();
            QMessageBox::warning(this, tr("Save error"), tr("Could not encode a drawing in the .flipanim file."));
            return false;
        }
        if (file.pos() + 8 + imageData.size() > kMaximumFlipFileSize) {
            file.cancelWriting();
            QMessageBox::warning(this, tr("Save error"), tr("The .flipanim file would exceed the supported size."));
            return false;
        }
        out << qint32(it.key()) << quint32(imageData.size());
        if (out.writeRawData(imageData.constData(), imageData.size()) != imageData.size()) {
            file.cancelWriting();
            QMessageBox::warning(this, tr("Save error"), tr("Could not write drawing data to the .flipanim file."));
            return false;
        }
    }

    if (out.status() != QDataStream::Ok || !file.commit()) {
        QMessageBox::warning(this, tr("Save error"), tr("Could not finish writing the .flipanim file."));
        return false;
    }
    return true;
}

void FlipAnimationWidget::setModified(bool aModified) {
    mModified = aModified;
    if (mFilePath.isEmpty()) {
        mFileLabel->setText(aModified ? tr("Untitled .flipanim *") : tr("Untitled .flipanim"));
    } else {
        mFileLabel->setText(QFileInfo(mFilePath).fileName() + (aModified ? " *" : ""));
    }
}

} // namespace gui
