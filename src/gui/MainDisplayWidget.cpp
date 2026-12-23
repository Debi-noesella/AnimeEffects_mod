#include <functional>
#include <array>
#include <utility>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QOpenGLFunctions>
#include <QGuiApplication>
#include <QEvent>
#include <QApplication>
#include <QSignalBlocker>
#include "XC.h"
#include "util/Finally.h"
#include "gl/Util.h"
#include "gl/Framebuffer.h"
#include "gl/Texture.h"
#include "core/ClippingFrame.h"
#include "core/LayerNode.h"
#include "gui/MainDisplayWidget.h"
#include "gui/FlipAnimationWidget.h"
#include "gui/ProjectHook.h"
#include "gui/ViaPoint.h"
#include "gui/ProjectTabBar.h"
#include "gui/KeyCommandMap.h"
#include "gui/MouseSetting.h"

namespace gui {

constexpr int OnionSkinSettings::kMaxFramesPerSide;

//-------------------------------------------------------------------------------------------------
MainDisplayWidget::MainDisplayWidget(ViaPoint& aViaPoint, QWidget* aParent):
    QOpenGLWidget(aParent),
    mViaPoint(aViaPoint),
    mGLDeviceInfo(),
    mProject(),
    mGLRoot(),
    mGLContextAccessor(this),
    mDefaultVAO(),
    mFramebuffer(),
    mOnionFramebuffer(),
    mOnionCompositeFramebuffer(),
    mCurrentFrameFramebuffer(),
    mOnionSkinShader(),
    mOnionBlendShader(),
    mClippingFrame(),
    mDestinationTexturizer(),
    mTextureDrawer(),
    mPainterHandle(),
    mRenderingLock(),
    mRenderInfo(),
    mAbstractCursor(),
    mDriver(),
    mProjectTabBar(),
    mFlipAnimation(),
    mFlipStrokeActive(false),
    mUsingTablet(false),
    mViewSetting(),
    mCanvasMover(),
    mZoomSlider(new QSlider(Qt::Vertical, this)),
    mLayerHoverLabel(new QLabel(this)),
    mLayerHoverActive(),
    mLayerPickerCacheDirty(true),
    mLayerHoverPosition(),
    mHoveredLayerName(),
    mMovingCanvasByTool(false),
    mMovingCanvasByKey(false),
    mMovingCanvasByMiddleMouseButton(false),
    mIsAdjustingBrushRadius(false),
    mIsSuppressingBrushStroke(false),
    mBrushRadiusDragRemainder(0),
    mDevicePixelRatio(1.0) {
    this->setObjectName(QStringLiteral("MainDisplayWidget"));
    this->setMouseTracking(true);
    this->setAutoFillBackground(false); // avoid autofill on QPainter::begin()

    mZoomSlider->setObjectName(QStringLiteral("canvasZoomSlider"));
    mZoomSlider->setRange(mCanvasMover.minScaleIndex(), mCanvasMover.maxScaleIndex());
    mZoomSlider->setSingleStep(30);
    mZoomSlider->setPageStep(120);
    mZoomSlider->setToolTip(tr("Zoom"));
    mZoomSlider->setStyleSheet(
        "QSlider#canvasZoomSlider { background: transparent; }"
        "QSlider#canvasZoomSlider::groove:vertical {"
        "  background: rgba(40, 40, 40, 105); width: 6px; border-radius: 3px;"
        "}"
        "QSlider#canvasZoomSlider::handle:vertical {"
        "  background: rgba(225, 225, 225, 210); border: 1px solid rgba(50, 50, 50, 190);"
        "  height: 14px; margin: 0 -5px; border-radius: 7px;"
        "}"
        "QSlider#canvasZoomSlider::sub-page:vertical,"
        "QSlider#canvasZoomSlider::add-page:vertical { background: transparent; }"
    );
    connect(mZoomSlider, &QSlider::valueChanged, this, &MainDisplayWidget::setZoomFromSlider);
    mZoomSlider->hide();

    mLayerHoverLabel->setObjectName(QStringLiteral("layerHoverLabel"));
    mLayerHoverLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    mLayerHoverLabel->setFocusPolicy(Qt::NoFocus);
    mLayerHoverLabel->setStyleSheet(
        "QLabel#layerHoverLabel {"
        "  color: white; background: rgba(35, 35, 35, 220);"
        "  padding: 3px 6px; border: none;"
        "}"
    );
    mLayerHoverLabel->hide();
    qApp->installEventFilter(this);

    // key binding
    if (mViaPoint.keyCommandMap()) {
        // move canvas
        {
            auto key = mViaPoint.keyCommandMap()->get("MoveCanvas");
            if (key) {
                key->invoker = [=]() {
                    mAbstractCursor.suspendEvent([=]() { updateCursor(); });
                    mMovingCanvasByKey = true;
                    mCanvasMover.setDragAndMove(mMovingCanvasByKey || mMovingCanvasByTool);
                };
                key->releaser = [=]() {
                    mMovingCanvasByKey = false;
                    mCanvasMover.setDragAndMove(mMovingCanvasByKey || mMovingCanvasByTool);
                    mAbstractCursor.resumeEvent();
                };
            }
        }

        // rotate canvas
        {
            auto key = mViaPoint.keyCommandMap()->get("RotateCanvas");
            if (key) {
                key->invoker = [=]() {
                    mAbstractCursor.suspendEvent([=]() { updateCursor(); });
                    mCanvasMover.setDragAndRotate(true);
                };
                key->releaser = [=]() {
                    mCanvasMover.setDragAndRotate(false);
                    mAbstractCursor.resumeEvent();
                };
            }
        }

        // rotate canvas clockwise
        {
            auto key = mViaPoint.keyCommandMap()->get("RotateCanvas15Clockwise");
            if (key) {

                key->invoker = [=]() {
                    mCanvasMover.rotate(qDegreesToRadians(15.0f));
                    updateRender();
                };
            }
        }

        // rotate canvas anti-clockwise
        {
            auto key = mViaPoint.keyCommandMap()->get("RotateCanvas15AntiClockwise");
            if (key) {

                key->invoker = [=]() {
                    mCanvasMover.rotate(qDegreesToRadians(-15.0f));
                    updateRender();
                };
            }
        }

        // reset canvas angle
        {
            auto key = mViaPoint.keyCommandMap()->get("ResetCanvasAngle");
            if (key) {
                key->invoker = [=]() {
                    mViaPoint.mainViewSetting().resetRotateView = true;
                    onViewSettingChanged(mViaPoint.mainViewSetting());
                    mViaPoint.mainViewSetting().resetRotateView = false;
                };
            }
        }
    }
}

MainDisplayWidget::~MainDisplayWidget() {
    qApp->removeEventFilter(this);
    mPainterHandle.reset();
    mTextureDrawer.reset();
    mOnionSkinShader.reset();
    mDestinationTexturizer.reset();
    mClippingFrame.reset();
    mOnionFramebuffer.reset();
    mCurrentFrameFramebuffer.reset();
    mFramebuffer.reset();
    mDefaultVAO.reset();

    gl::DeviceInfo::setInstance(nullptr);
    gl::Global::clearFunctions();
}

void MainDisplayWidget::setProject(core::Project* aProject) {
    if (mFlipStrokeActive)
        endFlipAnimationStroke();
    mProject.reset();
    mLayerPickerCacheDirty = true;
    mHoveredLayerName.clear();

    mRenderInfo = nullptr;
    mAbstractCursor = core::AbstractCursor();

    if (aProject) {
        mProject = aProject->pointee();
        mRenderInfo = &(static_cast<ProjectHook*>(mProject->hook())->renderInfo());
        mRenderInfo->camera.setDevicePixelRatio(this->devicePixelRatioF());
        mRenderInfo->camera.setScreenSize(this->size());
        mRenderInfo->camera.setImageSize(mProject->attribute().imageSize());
        mCanvasMover.setCamera(&(mRenderInfo->camera));
        updateZoomSlider();
    }
    mZoomSlider->setVisible(aProject != nullptr);
    updateZoomSliderGeometry();

    updateRender();
}

void MainDisplayWidget::setDriver(ctrl::Driver* aDriver) { mDriver = aDriver; }

void MainDisplayWidget::setFlipAnimationWidget(FlipAnimationWidget* aWidget) {
    mFlipAnimation = aWidget;
    updateRender();
}

void MainDisplayWidget::resetCamera() {
    if (mRenderInfo) {
        auto& camera = mRenderInfo->camera;
        auto scrSize = this->size();
        auto imgSize = camera.imageSize();
        camera.setCenter(QVector2D(scrSize.width() * 0.5f, scrSize.height() * 0.5f));
        if (scrSize.width() > 0 && scrSize.height() > 0 && imgSize.width() > 0 && imgSize.height() > 0) {
            auto scaleX = (float)scrSize.width() / imgSize.width();
            auto scaleY = (float)scrSize.height() / imgSize.height();
            auto minScale = scaleX < scaleY ? scaleX : scaleY;
            camera.setScale(minScale);
        }

        mCanvasMover.setCamera(&camera);
        updateZoomSlider();
    }
}

void MainDisplayWidget::setProjectTabBar(ProjectTabBar* aTabBar) { mProjectTabBar = aTabBar; }

void MainDisplayWidget::updateRender() { this->update(); }

void MainDisplayWidget::initializeGL() {
    if (!this->context()->isValid()) {
        XC_FATAL_ERROR("OpenGL Error", "Invalid opengl context.", "");
    }
    // check version
    {
        auto version = this->format().version();
        if (version < gl::Global::kVersion) {
            auto obtainedVersion = QString::number(version.first) + "." + QString::number(version.second);
            auto requiredVersion =
                QString::number(gl::Global::kVersion.first) + "." + QString::number(gl::Global::kVersion.second);
            XC_FATAL_ERROR(
                "OpenGL Error",
                QString("Failed to get the correct OpenGL version.\n"
                        "The obtained version is %1,\n"
                        "but the required version is %2.")
                    .arg(obtainedVersion)
                    .arg(requiredVersion),
                ""
            );
        }
    }
    // initialize opengl functions
    auto functions = this->context()->versionFunctions<gl::Global::Functions>();
    if (!functions) {
        XC_FATAL_ERROR("OpenGL Error", "Failed to get opengl functions.", "");
    }
    if (!functions->initializeOpenGLFunctions()) {
        XC_FATAL_ERROR("OpenGL Error", "Failed to initialize opengl functions.", "");
    }

    // setup global info
    gl::Global::setContext(*this);
    gl::Global::setFunctions(*functions);

    // setup gl root
    mGLRoot.setContextAccessor(mGLContextAccessor);
    mGLRoot.setFunctions(*functions);

    // initialize opengl device info
    mGLDeviceInfo.load();
    gl::DeviceInfo::setInstance(&mGLDeviceInfo);
    mViaPoint.setGLDeviceInfo(mGLDeviceInfo);

#ifdef USE_GL_CORE_PROFILE
    // initialize default vao
    mDefaultVAO.reset(new gl::VertexArrayObject());
    mDefaultVAO->bind(); // keep binding
#endif

    mDevicePixelRatio = this->devicePixelRatioF();

    // create framebuffer for display
    mFramebuffer.reset(new QOpenGLFramebufferObject(deviceSize()));

    // create clipping buffer
    mClippingFrame.reset(new core::ClippingFrame());
    mClippingFrame->resize(deviceSize());

    // create texturizer for destination colors of the framebuffer
    mDestinationTexturizer.reset(new core::DestinationTexturizer());
    mDestinationTexturizer->resize(deviceSize());

    // create texture drawer for copying framebuffer to display
    mTextureDrawer.reset(new gl::EasyTextureDrawer());
    if (!mTextureDrawer->init()) {
        XC_FATAL_ERROR("OpenGL Error", "Failed to initialize texture drawer.", "");
    }

    mOnionSkinShader.reset(new gl::EasyShaderProgram());
    static const char* kOnionVertexShader =
        "#version 330 \n"
        "in vec2 inPosition;"
        "in vec2 inTexCoord;"
        "out vec2 vTexCoord;"
        "void main(void){"
        "  gl_Position = vec4(inPosition, 0.0, 1.0);"
        "  vTexCoord = inTexCoord;"
        "}";
    static const char* kOnionFragmentShader =
        "#version 330 \n"
        "uniform sampler2D uTexture;"
        "uniform vec3 uTint;"
        "uniform float uOpacity;"
        "in vec2 vTexCoord;"
        "layout(location = 0, index = 0) out vec4 oFragColor;"
        "void main(void){"
        "  vec4 color = texture(uTexture, vTexCoord);"
        "  oFragColor = vec4(color.rgb * uTint * uOpacity, color.a * uOpacity);"
        "}";
    if (!mOnionSkinShader->setVertexSource(QString(kOnionVertexShader)) ||
        !mOnionSkinShader->setFragmentSource(QString(kOnionFragmentShader)) || !mOnionSkinShader->link()) {
        XC_FATAL_ERROR("OpenGL Error", "Failed to initialize onionskin shader.", mOnionSkinShader->log());
    }

    mOnionBlendShader.reset(new gl::EasyShaderProgram());
    static const char* kOnionBlendFragmentShader =
        "#version 330 \n"
        "uniform sampler2D uSource;"
        "uniform sampler2D uDestination;"
        "uniform vec3 uTint;"
        "uniform float uOpacity;"
        "uniform int uBlendMode;"
        "in vec2 vTexCoord;"
        "layout(location = 0, index = 0) out vec4 oFragColor;"
        "void main(void){"
        "  vec4 source = texture(uSource, vTexCoord);"
        "  vec4 destination = texture(uDestination, vTexCoord);"
        "  float sourceAlpha = clamp(source.a * uOpacity, 0.0, 1.0);"
        "  vec3 sourceColor = source.a > 0.00001 ? source.rgb / source.a : vec3(0.0);"
        "  sourceColor *= uTint;"
        "  vec3 destinationColor = destination.a > 0.00001 ? destination.rgb / destination.a : vec3(0.0);"
        "  vec3 blendedColor = sourceColor;"
        "  if (uBlendMode == 1) blendedColor = sourceColor * destinationColor;"
        "  else if (uBlendMode == 2) blendedColor = abs(sourceColor - destinationColor);"
        "  vec3 resultColor = (1.0 - sourceAlpha) * destination.rgb"
        "      + sourceAlpha * (1.0 - destination.a) * sourceColor"
        "      + sourceAlpha * destination.a * blendedColor;"
        "  float resultAlpha = sourceAlpha + destination.a * (1.0 - sourceAlpha);"
        "  oFragColor = vec4(resultColor, resultAlpha);"
        "}";
    if (!mOnionBlendShader->setVertexSource(QString(kOnionVertexShader)) ||
        !mOnionBlendShader->setFragmentSource(QString(kOnionBlendFragmentShader)) || !mOnionBlendShader->link()) {
        XC_FATAL_ERROR("OpenGL Error", "Failed to initialize onionskin blend shader.", mOnionBlendShader->log());
    }

    mPainterHandle.reset(new ctrl::PainterHandle());

    GL_CHECK_ERROR();
}

void MainDisplayWidget::paintGL() {
    gl::Global::Functions& ggl = gl::Global::functions();
    GLuint displayTexture = mFramebuffer->texture();

    if (mProject && mDriver && mViewSetting.onionSkin.enabled) {
        ensureOnionFramebuffer();
        if (mViewSetting.onionSkin.order == OnionSkinOrder::BehindCurrentFrame) {
            ensureOnionCompositeFramebuffer();
        }
        ensureCurrentFrameFramebuffer();
        clearFramebuffer(*mFramebuffer, false);

        const auto currentTime = mProject->currentTimeInfo();
        const int currentFrame = currentTime.frame.get();
        const auto& settings = mViewSetting.onionSkin;
        const int frameCount = qMax(1, currentTime.frameMax + 1);
        const int previousCount = qMin(
            qBound(0, settings.previousFrameCount, OnionSkinSettings::kMaxFramesPerSide), qMax(0, frameCount - 1)
        );
        const int nextCount = qMin(
            qBound(0, settings.nextFrameCount, OnionSkinSettings::kMaxFramesPerSide), qMax(0, frameCount - 1)
        );

        clearFramebuffer(*mCurrentFrameFramebuffer, true);
        renderScene(currentTime, *mCurrentFrameFramebuffer, mViewSetting.showLayerMesh);
        updateLayerHover();

        const bool behindCurrentFrame = settings.order == OnionSkinOrder::BehindCurrentFrame;
        if (!behindCurrentFrame) {
            drawOnionSkinTexture(mCurrentFrameFramebuffer->texture(), Qt::white, 1.0f);
        }

        QOpenGLFramebufferObject* destinationFramebuffer = mFramebuffer.data();
        QOpenGLFramebufferObject* targetFramebuffer =
            behindCurrentFrame ? mOnionCompositeFramebuffer.data() : mCurrentFrameFramebuffer.data();
        core::ObjectNode* onionRenderRoot =
            settings.scope == OnionSkinScope::CurrentLayerAndDescendants ? mDriver->currentTarget() : nullptr;
        const auto renderOnionFrame = [&](int aFrame, const QColor& aTint, int aDistance) {
            auto time = currentTime;
            time.frame.set(aFrame);
            clearFramebuffer(*mOnionFramebuffer, true);
            if (settings.scope == OnionSkinScope::Scene || onionRenderRoot) {
                renderScene(time, *mOnionFramebuffer, false, onionRenderRoot);
            }
            compositeOnionSkinTexture(
                *targetFramebuffer, mOnionFramebuffer->texture(), destinationFramebuffer->texture(),
                aTint, settings.opacityForDistance(aDistance), settings.blendMode
            );
            std::swap(destinationFramebuffer, targetFramebuffer);
        };

        if (settings.mode == OnionSkinMode::Fixed) {
            const int previousFrame = qBound(0, settings.fixedPreviousFrame, frameCount - 1);
            const int nextFrame = qBound(0, settings.fixedNextFrame, frameCount - 1);
            if (previousFrame != currentFrame) {
                renderOnionFrame(previousFrame, settings.previousTint, 1);
            }
            if (nextFrame != currentFrame) {
                renderOnionFrame(nextFrame, settings.nextTint, 1);
            }
        } else {
            for (int distance = qMax(previousCount, nextCount); distance > 0; --distance) {
                const int previousFrame = (currentFrame - distance + frameCount) % frameCount;
                if (distance <= previousCount) {
                    renderOnionFrame(previousFrame, settings.previousTint, distance);
                }

                const int nextFrame = (currentFrame + distance) % frameCount;
                if (distance <= nextCount) {
                    renderOnionFrame(nextFrame, settings.nextTint, distance);
                }
            }
        }

        if (behindCurrentFrame) {
            QOpenGLFramebufferObject* currentFrameTarget =
                destinationFramebuffer == mFramebuffer.data()
                    ? mOnionCompositeFramebuffer.data()
                    : mFramebuffer.data();
            compositeOnionSkinTexture(
                *currentFrameTarget, mCurrentFrameFramebuffer->texture(), destinationFramebuffer->texture(),
                Qt::white, 1.0f, OnionSkinBlendMode::Normal
            );
            destinationFramebuffer = currentFrameTarget;
        }

        displayTexture = destinationFramebuffer->texture();
        mRenderInfo->time = currentTime;
        mRenderInfo->framebuffer = destinationFramebuffer->handle();
        mRenderInfo->dest = destinationFramebuffer->texture();
    } else {
        mClippingFrame->clearTexture();
        mClippingFrame->resetClippingId();
        GL_CHECK_ERROR();

        mDestinationTexturizer->clearTexture();
        GL_CHECK_ERROR();

        if (!mFramebuffer->bind()) {
            XC_FATAL_ERROR("OpenGL Error", "Failed to bind framebuffer.", "");
        }

        gl::Util::setViewportAsActualPixels(deviceSize());
        gl::Util::clearColorBuffer(0.25f, 0.25f, 0.25f, 1.0f);
        gl::Util::resetRenderState();
        GL_CHECK_ERROR();

        if (mProject) {
            XC_PTR_ASSERT(mRenderInfo);
            mRenderInfo->time = mProject->currentTimeInfo();
            mRenderInfo->framebuffer = mFramebuffer->handle();
            mRenderInfo->dest = mFramebuffer->texture();
            mRenderInfo->isGrid = false;
            mRenderInfo->nonPosed = false;
            mRenderInfo->clippingId = 0;
            mRenderInfo->clippingFrame = mClippingFrame.data();
            mRenderInfo->destTexturizer = mDestinationTexturizer.data();
            XC_ASSERT(mRenderInfo->framebuffer != 0);
            XC_ASSERT(mRenderInfo->dest != 0);
        }

        if (mDriver) {
            XC_PTR_ASSERT(mRenderInfo);
            auto gridTarget = mViewSetting.showLayerMesh ? mDriver->currentTarget() : nullptr;
            mDriver->renderGL(*mRenderInfo, gridTarget);
            GL_CHECK_ERROR();
        }
        updateLayerHover();

        if (!mFramebuffer->release()) {
            XC_FATAL_ERROR("OpenGL Error", "Failed to unbind framebuffer.", "");
        }
    }

    ggl.glBindFramebuffer(GL_FRAMEBUFFER, this->defaultFramebufferObject());

    if (mViewSetting.cutImagesByTheFrame && mProject) {
        XC_PTR_ASSERT(mRenderInfo);
        gl::Util::clearColorBuffer(0.25f, 0.25f, 0.25f, 1.0f);

        auto imageQuad = mRenderInfo->camera.screenImageQuadangle();
        const QSize screenSize = mRenderInfo->camera.screenSize();

        mTextureDrawer->draw(displayTexture, imageQuad, screenSize, imageQuad, screenSize);
    } else {
        mTextureDrawer->draw(displayTexture);
    }

    ggl.glFlush();
    GL_CHECK_ERROR();
}

void MainDisplayWidget::clearFramebuffer(QOpenGLFramebufferObject& aFramebuffer, bool aTransparent) {
    if (!aFramebuffer.bind()) {
        XC_FATAL_ERROR("OpenGL Error", "Failed to bind framebuffer.", "");
    }
    gl::Util::setViewportAsActualPixels(deviceSize());
    gl::Util::resetRenderState();
    if (aTransparent) {
        gl::Util::clearColorBuffer(0.0f, 0.0f, 0.0f, 0.0f);
    } else {
        gl::Util::clearColorBuffer(0.25f, 0.25f, 0.25f, 1.0f);
    }
    if (!aFramebuffer.release()) {
        XC_FATAL_ERROR("OpenGL Error", "Failed to unbind framebuffer.", "");
    }
}

void MainDisplayWidget::renderScene(
    const core::TimeInfo& aTime, QOpenGLFramebufferObject& aFramebuffer, bool aShowLayerMesh,
    core::ObjectNode* aRenderRoot
) {
    mClippingFrame->clearTexture();
    mClippingFrame->resetClippingId();
    mDestinationTexturizer->clearTexture();

    if (!aFramebuffer.bind()) {
        XC_FATAL_ERROR("OpenGL Error", "Failed to bind framebuffer.", "");
    }
    gl::Util::setViewportAsActualPixels(deviceSize());
    gl::Util::resetRenderState();

    XC_PTR_ASSERT(mRenderInfo);
    mRenderInfo->time = aTime;
    mRenderInfo->framebuffer = aFramebuffer.handle();
    mRenderInfo->dest = aFramebuffer.texture();
    mRenderInfo->isGrid = false;
    mRenderInfo->nonPosed = false;
    mRenderInfo->clippingId = 0;
    mRenderInfo->clippingFrame = mClippingFrame.data();
    mRenderInfo->destTexturizer = mDestinationTexturizer.data();
    XC_ASSERT(mRenderInfo->framebuffer != 0);
    XC_ASSERT(mRenderInfo->dest != 0);

    auto gridTarget = aShowLayerMesh ? mDriver->currentTarget() : nullptr;
    mDriver->renderGL(*mRenderInfo, gridTarget, aRenderRoot);
    GL_CHECK_ERROR();

    if (!aFramebuffer.release()) {
        XC_FATAL_ERROR("OpenGL Error", "Failed to unbind framebuffer.", "");
    }
}

void MainDisplayWidget::drawOnionSkinTexture(GLuint aTexture, const QColor& aTint, float aOpacity) {
    if (!mFramebuffer->bind()) {
        XC_FATAL_ERROR("OpenGL Error", "Failed to bind framebuffer.", "");
    }
    gl::Util::setViewportAsActualPixels(deviceSize());
    gl::Util::resetRenderState();

    static const std::array<gl::Vector2, 4> kPositions = [] {
        std::array<gl::Vector2, 4> positions;
        positions[0].set(-1.0f, -1.0f);
        positions[1].set(-1.0f, 1.0f);
        positions[2].set(1.0f, -1.0f);
        positions[3].set(1.0f, 1.0f);
        return positions;
    }();
    static const std::array<gl::Vector2, 4> kTexCoords = [] {
        std::array<gl::Vector2, 4> texCoords;
        texCoords[0].set(0.0f, 0.0f);
        texCoords[1].set(0.0f, 1.0f);
        texCoords[2].set(1.0f, 0.0f);
        texCoords[3].set(1.0f, 1.0f);
        return texCoords;
    }();

    auto& ggl = gl::Global::functions();
    ggl.glEnable(GL_BLEND);
    ggl.glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    ggl.glActiveTexture(GL_TEXTURE0);
    ggl.glBindTexture(GL_TEXTURE_2D, aTexture);
    mOnionSkinShader->bind();
    mOnionSkinShader->setAttributeArray("inPosition", kPositions.data(), 4);
    mOnionSkinShader->setAttributeArray("inTexCoord", kTexCoords.data(), 4);
    mOnionSkinShader->setUniformValue("uTexture", 0);
    mOnionSkinShader->setUniformValue("uTint", QVector3D(aTint.redF(), aTint.greenF(), aTint.blueF()));
    mOnionSkinShader->setUniformValue("uOpacity", aOpacity);
    ggl.glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    mOnionSkinShader->release();
    ggl.glBindTexture(GL_TEXTURE_2D, 0);
    ggl.glDisable(GL_BLEND);
    if (!mFramebuffer->release()) {
        XC_FATAL_ERROR("OpenGL Error", "Failed to unbind framebuffer.", "");
    }
    GL_CHECK_ERROR();
}

void MainDisplayWidget::compositeOnionSkinTexture(
    QOpenGLFramebufferObject& aTarget, GLuint aSourceTexture, GLuint aDestinationTexture, const QColor& aTint,
    float aOpacity, OnionSkinBlendMode aBlendMode
) {
    if (!aTarget.bind()) {
        XC_FATAL_ERROR("OpenGL Error", "Failed to bind onionskin composite framebuffer.", "");
    }
    gl::Util::setViewportAsActualPixels(deviceSize());
    gl::Util::resetRenderState();

    static const std::array<gl::Vector2, 4> kPositions = [] {
        std::array<gl::Vector2, 4> positions;
        positions[0].set(-1.0f, -1.0f);
        positions[1].set(-1.0f, 1.0f);
        positions[2].set(1.0f, -1.0f);
        positions[3].set(1.0f, 1.0f);
        return positions;
    }();
    static const std::array<gl::Vector2, 4> kTexCoords = [] {
        std::array<gl::Vector2, 4> texCoords;
        texCoords[0].set(0.0f, 0.0f);
        texCoords[1].set(0.0f, 1.0f);
        texCoords[2].set(1.0f, 0.0f);
        texCoords[3].set(1.0f, 1.0f);
        return texCoords;
    }();

    auto& ggl = gl::Global::functions();
    ggl.glDisable(GL_BLEND);
    ggl.glActiveTexture(GL_TEXTURE0);
    ggl.glBindTexture(GL_TEXTURE_2D, aSourceTexture);
    ggl.glActiveTexture(GL_TEXTURE1);
    ggl.glBindTexture(GL_TEXTURE_2D, aDestinationTexture);
    mOnionBlendShader->bind();
    mOnionBlendShader->setAttributeArray("inPosition", kPositions.data(), 4);
    mOnionBlendShader->setAttributeArray("inTexCoord", kTexCoords.data(), 4);
    mOnionBlendShader->setUniformValue("uSource", 0);
    mOnionBlendShader->setUniformValue("uDestination", 1);
    mOnionBlendShader->setUniformValue("uTint", QVector3D(aTint.redF(), aTint.greenF(), aTint.blueF()));
    mOnionBlendShader->setUniformValue("uOpacity", aOpacity);
    mOnionBlendShader->setUniformValue("uBlendMode", static_cast<int>(aBlendMode));
    ggl.glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    mOnionBlendShader->release();
    ggl.glActiveTexture(GL_TEXTURE1);
    ggl.glBindTexture(GL_TEXTURE_2D, 0);
    ggl.glActiveTexture(GL_TEXTURE0);
    ggl.glBindTexture(GL_TEXTURE_2D, 0);
    if (!aTarget.release()) {
        XC_FATAL_ERROR("OpenGL Error", "Failed to unbind onionskin composite framebuffer.", "");
    }
    GL_CHECK_ERROR();
}

void MainDisplayWidget::ensureOnionFramebuffer() {
    const QSize size = deviceSize();
    if (!mOnionFramebuffer || mOnionFramebuffer->size() != size) {
        mOnionFramebuffer.reset(new QOpenGLFramebufferObject(size));
        if (!mOnionFramebuffer->isValid()) {
            XC_FATAL_ERROR("OpenGL Error", "Failed to create onionskin framebuffer.", "");
        }
    }
}

void MainDisplayWidget::ensureOnionCompositeFramebuffer() {
    const QSize size = deviceSize();
    if (!mOnionCompositeFramebuffer || mOnionCompositeFramebuffer->size() != size) {
        mOnionCompositeFramebuffer.reset(new QOpenGLFramebufferObject(size));
        if (!mOnionCompositeFramebuffer->isValid()) {
            XC_FATAL_ERROR("OpenGL Error", "Failed to create onionskin composite framebuffer.", "");
        }
    }
}

void MainDisplayWidget::ensureCurrentFrameFramebuffer() {
    const QSize size = deviceSize();
    if (!mCurrentFrameFramebuffer || mCurrentFrameFramebuffer->size() != size) {
        mCurrentFrameFramebuffer.reset(new QOpenGLFramebufferObject(size));
        if (!mCurrentFrameFramebuffer->isValid()) {
            XC_FATAL_ERROR("OpenGL Error", "Failed to create current-frame framebuffer.", "");
        }
    }
}

void MainDisplayWidget::paintEvent(QPaintEvent* aEvent) {
    // try lock rendering!!
    if (!mRenderingLock.tryLockForRead())
        return;
    util::Finally unlocker([=]() { this->mRenderingLock.unlock(); });

    QOpenGLWidget::paintEvent(aEvent);

    QPainter* painter = mPainterHandle->begin(*this);
    painter->setRenderHint(QPainter::Antialiasing);

    if (mDriver) {
        XC_PTR_ASSERT(mRenderInfo);
        mDriver->renderQt(*mRenderInfo, *painter);
        GL_CHECK_ERROR();
    }
    if (mFlipAnimation && mRenderInfo) {
        mFlipAnimation->renderOverlay(*painter, mRenderInfo->camera, mRenderInfo->time.frame.get());
    }
    // we must call end function
    mPainterHandle->end();
}

void MainDisplayWidget::resizeGL(int w, int h) {
    // currrent device pixel ratio (Attention that it is variable.)
    mDevicePixelRatio = this->devicePixelRatioF();
    const QSize devSize(mDevicePixelRatio * w, mDevicePixelRatio * h); // device pixel size
    const QSize absSize(w, h); // abstract pixel size

    if (mRenderInfo) {
        mRenderInfo->camera.setDevicePixelRatio(mDevicePixelRatio);
        mRenderInfo->camera.setScreenSize(absSize);
        mCanvasMover.onScreenResized();
    }
    mFramebuffer.reset();
    mFramebuffer.reset(new QOpenGLFramebufferObject(devSize.width(), devSize.height()));

    mClippingFrame.reset();
    mClippingFrame.reset(new core::ClippingFrame());
    mClippingFrame->resize(devSize);

    mDestinationTexturizer->resize(devSize);

    if (mProjectTabBar) {
        mProjectTabBar->updateTabPosition(absSize);
    }
    updateZoomSliderGeometry();
    GL_CHECK_ERROR();
}

void MainDisplayWidget::mouseMoveEvent(QMouseEvent* aEvent) {
    const bool hoverActive = aEvent->modifiers().testFlag(Qt::AltModifier);
    const bool hoverChanged = mLayerHoverActive != hoverActive || mLayerHoverPosition != aEvent->pos();
    mLayerHoverActive = hoverActive;
    mLayerHoverPosition = aEvent->pos();
    if (!mLayerHoverActive) {
        mHoveredLayerName.clear();
        mLayerHoverLabel->hide();
    }
    if (hoverChanged)
        updateRender();

    if (mRenderInfo) {
        if (mAbstractCursor.setMouseMove(aEvent, mRenderInfo->camera)) {
            if (mFlipStrokeActive) {
                continueFlipAnimationStroke(mAbstractCursor.pressure());
                updateRender();
                aEvent->accept();
                return;
            }
            if (mIsAdjustingBrushRadius) {
                const Qt::KeyboardModifiers modifiers = aEvent->modifiers();
                const bool rightButtonAdjust = (aEvent->buttons() & Qt::RightButton);
                const bool legacyLeftButtonAdjust =
                    modifiers.testFlag(Qt::ControlModifier) && modifiers.testFlag(Qt::ShiftModifier) &&
                    (aEvent->buttons() & Qt::LeftButton);
                if (mDriver && mDriver->canAdjustBrushRadius() &&
                    (rightButtonAdjust || legacyLeftButtonAdjust)) {
                    const float dragDelta = rightButtonAdjust ? -mAbstractCursor.screenVel().y()
                                                              : mAbstractCursor.screenVel().x();
                    mBrushRadiusDragRemainder += qRound(dragDelta);
                    const int steps = mBrushRadiusDragRemainder / 5;
                    if (steps != 0) {
                        mBrushRadiusDragRemainder -= steps * 5;
                        onFFDBrushRadiusAdjust(steps);
                    }
                } else {
                    if (mDriver) {
                        mDriver->endBrushRadiusAdjustment();
                    }
                    mIsAdjustingBrushRadius = false;
                }
            }

            if (!mIsSuppressingBrushStroke || mIsAdjustingBrushRadius) {
                updateCursor();
            }
            // if (!mUsingTablet) qDebug() << "move" << aEvent->pos();
        }

        const bool changed = !mIsAdjustingBrushRadius && (
            mMovingCanvasByKey && mAbstractCursor.isPressedRight()
                ? mCanvasMover.updateByDragZoom(mAbstractCursor.screenPos(), mAbstractCursor.screenVel())
                : mCanvasMover.updateByMove(
                      mAbstractCursor.screenPos(),
                      mAbstractCursor.screenVel(),
                      mAbstractCursor.isPressedLeft(),
                      mAbstractCursor.isPressedMiddle(),
                      mAbstractCursor.isPressedRight()
                  )
        );
        if (changed) {
            updateZoomSlider();
            updateRender();
        }
    }
}

void MainDisplayWidget::updateLayerHover() {
    if (!mLayerHoverActive || !mProject || !mDriver || !mRenderInfo) {
        mHoveredLayerName.clear();
        mLayerHoverLabel->hide();
        return;
    }

    core::LayerNode* layer = mProject->objectTree().pickLayerAt(
        QVector2D(mLayerHoverPosition), mRenderInfo->camera, mRenderInfo->time, mLayerPickerCacheDirty
    );
    mLayerPickerCacheDirty = false;
    mHoveredLayerName = layer ? layer->name() : QString();
    if (mHoveredLayerName.isEmpty()) {
        mLayerHoverLabel->hide();
        return;
    }

    mLayerHoverLabel->setText(mHoveredLayerName);
    mLayerHoverLabel->adjustSize();
    QRect labelRect(mLayerHoverPosition + QPoint(14, -60), mLayerHoverLabel->size());
    if (labelRect.right() >= width())
        labelRect.moveRight(width() - 1);
    if (labelRect.left() < 0)
        labelRect.moveLeft(0);
    if (labelRect.top() < 0)
        labelRect.moveTop(0);
    if (labelRect.bottom() >= height())
        labelRect.moveBottom(height() - 1);
    mLayerHoverLabel->setGeometry(labelRect);
    mLayerHoverLabel->show();
    mLayerHoverLabel->raise();
}

bool MainDisplayWidget::eventFilter(QObject* aObject, QEvent* aEvent) {
    Q_UNUSED(aObject);
    if (mLayerHoverActive &&
        ((aEvent->type() == QEvent::KeyRelease && static_cast<QKeyEvent*>(aEvent)->key() == Qt::Key_Alt) ||
         aEvent->type() == QEvent::ApplicationDeactivate || aEvent->type() == QEvent::WindowDeactivate)) {
        mLayerHoverActive = false;
        mHoveredLayerName.clear();
        mLayerHoverLabel->hide();
        updateRender();
    }
    return false;
}

void MainDisplayWidget::mousePressEvent(QMouseEvent* aEvent) {
    if (aEvent->button() == Qt::LeftButton && aEvent->modifiers().testFlag(Qt::AltModifier)) {
        mLayerHoverActive = true;
        mLayerHoverPosition = aEvent->pos();
        mHoveredLayerName.clear();
        mLayerHoverLabel->hide();

        if (mProject && mDriver && mRenderInfo && isValid()) {
            makeCurrent();
            core::LayerNode* layer = mProject->objectTree().pickLayerAt(
                QVector2D(aEvent->pos()), mRenderInfo->camera, mRenderInfo->time, mLayerPickerCacheDirty
            );
            mLayerPickerCacheDirty = false;
            if (layer) {
                mHoveredLayerName = layer->name();
                onLayerSelectionRequested(layer);
            }
            doneCurrent();
        }
        aEvent->accept();
        updateRender();
        return;
    }

    if (mRenderInfo) {
        if (mAbstractCursor.setMousePress(aEvent, mRenderInfo->camera)) {
            if (aEvent->button() == Qt::LeftButton && mFlipAnimation &&
                mFlipAnimation->isDrawingEnabled()) {
                beginFlipAnimationStroke(mAbstractCursor.pressure());
                aEvent->accept();
                return;
            }
            const bool rightButtonAdjust = aEvent->button() == Qt::RightButton && mDriver &&
                mDriver->beginBrushRadiusAdjustment();
            const bool legacyLeftButtonAdjust = aEvent->button() == Qt::LeftButton &&
                aEvent->modifiers().testFlag(Qt::ControlModifier) &&
                aEvent->modifiers().testFlag(Qt::ShiftModifier) && mDriver &&
                mDriver->beginBrushRadiusAdjustment();
            if (rightButtonAdjust || legacyLeftButtonAdjust) {
                mIsAdjustingBrushRadius = true;
                mIsSuppressingBrushStroke = true;
                mBrushRadiusDragRemainder = 0;
            }

            updateCursor();
            // if (!mUsingTablet) qDebug() << "press";

            if (mViaPoint.mouseSetting().middleMouseMoveCanvas && aEvent->button() == Qt::MouseButton::MidButton) {
                mMovingCanvasByMiddleMouseButton = true;
                mCanvasMover.setDragAndMove(
                    mMovingCanvasByKey || mMovingCanvasByTool || mMovingCanvasByMiddleMouseButton
                );
            }
        }
    }
}

void MainDisplayWidget::mouseReleaseEvent(QMouseEvent* aEvent) {
    if (mRenderInfo) {
        const bool cursorUpdated = mAbstractCursor.setMouseRelease(aEvent, mRenderInfo->camera);
        if (mFlipStrokeActive && aEvent->button() == Qt::LeftButton) {
            endFlipAnimationStroke();
            aEvent->accept();
            return;
        }
        if (cursorUpdated) {
            if (!mIsSuppressingBrushStroke || mIsAdjustingBrushRadius) {
                updateCursor();
            }
            // if (!mUsingTablet) qDebug() << "release";

            if (aEvent->button() == Qt::MouseButton::MidButton) {
                mMovingCanvasByMiddleMouseButton = false;
                mCanvasMover.setDragAndMove(
                    mMovingCanvasByKey || mMovingCanvasByTool || mMovingCanvasByMiddleMouseButton
                );
            }
        }
    }

    if ((aEvent->button() == Qt::LeftButton || aEvent->button() == Qt::RightButton) &&
        mIsSuppressingBrushStroke) {
        if (mDriver) {
            mDriver->endBrushRadiusAdjustment();
        }
        mIsAdjustingBrushRadius = false;
        mIsSuppressingBrushStroke = false;
        mBrushRadiusDragRemainder = 0;
    }
}

void MainDisplayWidget::wheelEvent(QWheelEvent* aEvent) {
    if (mCanvasMover.updateByWheel(
            QVector2D(aEvent->position()), aEvent->angleDelta().y(), mViaPoint.mouseSetting().invertMainViewScaling
        )) {
        updateZoomSlider();
        updateRender();
    }
}

void MainDisplayWidget::updateZoomSlider() {
    if (!mZoomSlider)
        return;

    const QSignalBlocker blocker(mZoomSlider);
    mZoomSlider->setValue(mCanvasMover.scaleIndex());
    if (mRenderInfo) {
        mZoomSlider->setToolTip(tr("Zoom: %1%").arg(qRound(mRenderInfo->camera.scale() * 100.0f)));
    }
}

void MainDisplayWidget::updateZoomSliderGeometry() {
    if (!mZoomSlider)
        return;

    const int margin = 18;
    const int width = 24;
    const int height = qMin(160, qMax(80, this->height() - 2 * margin));
    mZoomSlider->setGeometry(
        qMax(0, this->width() - width - margin), qMax(0, this->height() - height - margin), width, height
    );
    mZoomSlider->raise();
}

void MainDisplayWidget::setZoomFromSlider(int aScaleIndex) {
    if (!mRenderInfo)
        return;

    mCanvasMover.setScaleIndex(aScaleIndex, mRenderInfo->camera.screenCenter());
    updateZoomSlider();
    updateRender();
}

void MainDisplayWidget::tabletEvent(QTabletEvent* aEvent) {
    /// Tablet behavior is difference between mac and windows. It's Qt's bug?
    /// In windows, Duplicate mouse events occur while operating a tablet.
#ifdef Q_OS_MAC
    if (mRenderInfo) {
        if (mAbstractCursor.setTabledEvent(aEvent, mRenderInfo->camera)) {
            if (mFlipStrokeActive && mAbstractCursor.eventType() == core::AbstractCursor::Event_Move) {
                continueFlipAnimationStroke(mAbstractCursor.pressure());
                updateRender();
            } else if (
                mFlipStrokeActive && mAbstractCursor.eventType() == core::AbstractCursor::Event_Release &&
                mAbstractCursor.eventButton() == core::AbstractCursor::Button_Left
            ) {
                endFlipAnimationStroke();
            } else if (
                !mFlipStrokeActive && mFlipAnimation && mFlipAnimation->isDrawingEnabled() &&
                mAbstractCursor.eventType() == core::AbstractCursor::Event_Press &&
                mAbstractCursor.eventButton() == core::AbstractCursor::Button_Left
            ) {
                beginFlipAnimationStroke(mAbstractCursor.pressure());
            } else {
                updateCursor();
            }
        }
    }
    if (mCanvasMover.updateByMove(
            mAbstractCursor.screenPos(),
            mAbstractCursor.screenVel(),
            mAbstractCursor.isPressedLeft(),
            mAbstractCursor.isPressedMiddle(),
            mAbstractCursor.isPressedRight()
        )) {
        updateRender();
    }
#else
    mAbstractCursor.setTabletPressure(aEvent);
#endif
    aEvent->accept();
}

void MainDisplayWidget::onVisualUpdated() {
    mLayerPickerCacheDirty = true;
    updateRender();
}

void MainDisplayWidget::onToolChanged(ctrl::ToolType aType) {
    mLayerPickerCacheDirty = true;
    if (mIsSuppressingBrushStroke) {
        if (mDriver) {
            mDriver->endBrushRadiusAdjustment();
        }
        mIsAdjustingBrushRadius = false;
    }

    if (aType == ctrl::ToolType_Cursor) {
        this->setCursor(Qt::OpenHandCursor);
        mMovingCanvasByTool = true;
        mCanvasMover.setDragAndMove(mMovingCanvasByKey || mMovingCanvasByTool);
    } else {
        this->setCursor(Qt::ArrowCursor);
        mMovingCanvasByTool = false;
        mCanvasMover.setDragAndMove(mMovingCanvasByKey || mMovingCanvasByTool);
    }
}

void MainDisplayWidget::onFinalizeTool(ctrl::ToolType) {
    mAbstractCursor.suspendEvent([=]() { updateCursor(); });
    mAbstractCursor.resumeEvent();
}

void MainDisplayWidget::onViewSettingChanged(const MainViewSetting& aSetting) {
    mViewSetting = aSetting;

    if (mViewSetting.resetRotateView) {
        mCanvasMover.resetRotation();
    } else if (mViewSetting.rotateViewACW) {
        mCanvasMover.rotate(qDegreesToRadians(-15.0f));
    } else if (mViewSetting.rotateViewCW) {
        mCanvasMover.rotate(qDegreesToRadians(15.0f));
    }

    updateRender();
}

void MainDisplayWidget::onProjectAttributeUpdated() {
    if (mProject && mRenderInfo) {
        const QSize newSize = mProject->attribute().imageSize();
        if (newSize != mRenderInfo->camera.imageSize()) {
            mRenderInfo->camera.setImageSize(newSize);
        }
    }
}

void MainDisplayWidget::updateCursor() {
    if (mDriver) {
        XC_PTR_ASSERT(mRenderInfo);
        if (mDriver->updateCursor(mAbstractCursor, mRenderInfo->camera)) {
            updateRender();
        }
    }
}

void MainDisplayWidget::beginFlipAnimationStroke(float aPressure) {
    if (!mFlipAnimation || !mRenderInfo)
        return;
    const QVector2D worldPos = mAbstractCursor.worldPos();
    mFlipAnimation->beginStroke(
        mRenderInfo->time.frame.get(), QPointF(worldPos.x(), worldPos.y()), mRenderInfo->camera.imageSize(), aPressure
    );
    mFlipStrokeActive = true;
    updateRender();
}

void MainDisplayWidget::continueFlipAnimationStroke(float aPressure) {
    if (!mFlipAnimation || !mRenderInfo)
        return;
    const QVector2D worldPos = mAbstractCursor.worldPos();
    mFlipAnimation->continueStroke(
        QPointF(worldPos.x(), worldPos.y()), mRenderInfo->camera.imageSize(), aPressure
    );
}

void MainDisplayWidget::endFlipAnimationStroke() {
    if (mFlipAnimation)
        mFlipAnimation->endStroke();
    mFlipStrokeActive = false;
    updateRender();
}

} // namespace gui
