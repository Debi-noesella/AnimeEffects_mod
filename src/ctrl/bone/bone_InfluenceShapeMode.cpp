#include "cmnd/ScopedMacro.h"
#include "ctrl/CmndName.h"
#include "ctrl/bone/bone_InfluenceShapeMode.h"
#include "ctrl/bone/bone_Renderer.h"
#include "ctrl/bone/bone_Notifier.h"

using namespace core;

namespace ctrl {
namespace bone {

    namespace {
    QPointF getScreenPoint(const CameraInfo& aCamera, const QMatrix4x4& aTargetMtx, const QVector2D& aPoint) {
        return aCamera.toScreenPos(aTargetMtx * QVector3D(aPoint)).toPointF();
    }

    void renderRegions(
        const Bone2* aBone, const CameraInfo& aCamera, const QMatrix4x4& aTargetMtx, QPainter& aPainter
    ) {
        if (!aBone) {
            return;
        }

        for (const Bone2* child : aBone->children()) {
            if (child->shape().isValid() && child->shape().editableInfluenceRegionLocal().count() == 4) {
                const QPolygonF region = child->shape().editableInfluenceRegion();
                QPolygonF screenRegion;
                for (const QPointF& point : region) {
                    screenRegion.append(getScreenPoint(aCamera, aTargetMtx, QVector2D(point)));
                }

                const QColor color = child->isSelected() ? QColor(255, 190, 80, 72) : QColor(255, 90, 128, 48);
                aPainter.setBrush(QBrush(color));
                aPainter.setPen(QPen(QColor(255, 100, 140, 230), 1.5));
                aPainter.drawPolygon(screenRegion);

                aPainter.setBrush(QBrush(QColor(255, 235, 190, 255)));
                aPainter.setPen(QPen(QColor(100, 55, 75, 255), 1.0));
                for (const QPointF& point : screenRegion) {
                    aPainter.drawEllipse(point, 5.0, 5.0);
                }
            }

            renderRegions(child, aCamera, aTargetMtx, aPainter);
        }
    }
    } // namespace

    InfluenceShapeMode::InfluenceShapeMode(
        Project& aProject, const Target& aTarget, KeyOwner& aKey, bool aResetAutomatic
    ):
        mProject(aProject),
        mTarget(*aTarget.node),
        mKeyOwner(aKey),
        mTargetMtx(aTarget.mtx),
        mTargetInvMtx(aTarget.invMtx),
        mFocuser(),
        mDraggingBone(),
        mDraggingVertex(-1),
        mResetAutomatic(aResetAutomatic),
        mCommandRef() {
        XC_PTR_ASSERT(mKeyOwner.key);
        mFocuser.setTopBones(mKeyOwner.key->data().topBones());
        mFocuser.setFocusConnector(true);
        mFocuser.setTargetMatrix(mTargetMtx);
    }

    bool InfluenceShapeMode::updateCursor(const CameraInfo& aCamera, const AbstractCursor& aCursor) {
        Bone2* focus = mFocuser.update(aCamera, aCursor.screenPos());
        bool updated = mFocuser.focusChanged();

        if (aCursor.emitsLeftPressedEvent()) {
            mCommandRef = nullptr;
            mDraggingBone = nullptr;
            mDraggingVertex = -1;
            mFocuser.clearSelection();

            if (mResetAutomatic) {
                Bone2* target = focus;
                Bone2* handleBone = nullptr;
                int handleIndex = -1;
                if (findHandle(aCamera, aCursor.screenPos(), handleBone, handleIndex)) {
                    target = handleBone;
                }
                if (target && target->parent()) {
                    mFocuser.select(*target);
                    resetShape(*target);
                }
            } else {
                Bone2* handleBone = nullptr;
                int handleIndex = -1;
                if (findHandle(aCamera, aCursor.screenPos(), handleBone, handleIndex)) {
                    mDraggingBone = handleBone;
                    mDraggingVertex = handleIndex;
                    mFocuser.select(*handleBone);
                } else if (focus && focus->parent()) {
                    mFocuser.select(*focus);
                }
            }
            updated = true;
        } else if (aCursor.emitsLeftDraggedEvent()) {
            if (!mResetAutomatic && mDraggingBone && mDraggingVertex >= 0) {
                const QVector2D targetPos =
                    (mTargetInvMtx * QVector3D(aCursor.worldPos())).toVector2D();
                BoneShape shape = mDraggingBone->shape();
                QPolygonF localRegion = shape.editableInfluenceRegionLocal();
                localRegion[mDraggingVertex] = shape.influenceRegionPointToLocal(targetPos).toPointF();
                if (shape.setCustomInfluenceRegion(localRegion)) {
                    assignShape(*mDraggingBone, shape);
                }
            }
            updated = true;
        } else if (aCursor.emitsLeftReleasedEvent()) {
            mCommandRef = nullptr;
            mDraggingBone = nullptr;
            mDraggingVertex = -1;
            mFocuser.clearSelection();
            updated = true;
        }

        return updated;
    }

    void InfluenceShapeMode::renderQt(const RenderInfo& aInfo, QPainter& aPainter) {
        aPainter.setRenderHint(QPainter::Antialiasing, true);
        for (auto bone : mKeyOwner.key->data().topBones()) {
            renderRegions(bone, aInfo.camera, mTargetMtx, aPainter);
        }

        bone::Renderer renderer(aPainter, aInfo);
        renderer.setAntialiasing(true);
        renderer.setFocusConnector(true);
        renderer.setTargetMatrix(mTargetMtx);
        for (auto bone : mKeyOwner.key->data().topBones()) {
            renderer.renderBones(bone);
        }
    }

    bool InfluenceShapeMode::findHandle(
        const CameraInfo& aCamera, const QVector2D& aScreenPos, Bone2*& aBone, int& aIndex
    ) const {
        static const float kHandleRadiusSquared = 10.0f * 10.0f;
        float nearestDistanceSquared = kHandleRadiusSquared;
        aBone = nullptr;
        aIndex = -1;

        for (auto topBone : mKeyOwner.key->data().topBones()) {
            Bone2::Iterator itr(topBone);
            while (itr.hasNext()) {
                Bone2* bone = itr.next();
                if (!bone->parent() || !bone->shape().isValid()) {
                    continue;
                }

                const QPolygonF region = bone->shape().editableInfluenceRegion();
                for (int i = 0; i < region.count(); ++i) {
                    const QVector2D screenPos(getScreenPoint(aCamera, mTargetMtx, QVector2D(region[i])));
                    const float distanceSquared = (screenPos - aScreenPos).lengthSquared();
                    if (distanceSquared < nearestDistanceSquared) {
                        nearestDistanceSquared = distanceSquared;
                        aBone = bone;
                        aIndex = i;
                    }
                }
            }
        }

        return aBone != nullptr;
    }

    void InfluenceShapeMode::assignShape(Bone2& aBone, const BoneShape& aShape) {
        XC_ASSERT(!mKeyOwner.owns());
        cmnd::Stack& stack = mProject.commandStack();
        const auto eventType = TimeLineEvent::Type_ChangeKeyValue;

        if (mCommandRef && stack.isModifiable(mCommandRef)) {
            mCommandRef->modifyValue(aShape);
            Notifier notifier(mProject, mTarget, *mKeyOwner.key, eventType);
            notifier.notify();
        } else {
            cmnd::ScopedMacro macro(stack, CmndName::tr("Edit bone influence region"));
            macro.grabListener(new Notifier(mProject, mTarget, *mKeyOwner.key, eventType));
            mCommandRef = new AssignInfluenceRegion(&aBone, aShape);
            stack.push(mCommandRef);
        }
    }

    void InfluenceShapeMode::resetShape(Bone2& aBone) {
        if (!aBone.shape().hasCustomInfluenceRegion()) {
            return;
        }

        BoneShape shape = aBone.shape();
        shape.setAutomaticInfluenceRegion();
        assignShape(aBone, shape);
    }

} // namespace bone
} // namespace ctrl
