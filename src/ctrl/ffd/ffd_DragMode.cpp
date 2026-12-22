#include "cmnd/ScopedMacro.h"
#include "cmnd/BasicCommands.h"
#include "gl/Global.h"
#include "ctrl/TimeLineUtil.h"
#include "ctrl/CmndName.h"
#include "ctrl/ffd/ffd_DragMode.h"
#include <cmath>

namespace {
static const float kFocusRadius = 5.0f;
static const float kMinFocusRadius = 1.0f;
} // namespace

using namespace core;

namespace ctrl {
namespace ffd {

    //-------------------------------------------------------------------------------------------------
    DragMode::DragMode(core::Project& aProject, Targets& aTargets):
        mProject(aProject),
        mTargets(aTargets),
        mParam(),
        mState(State_Idle),
        mFocusing(),
        mIsAdjustingRadius(),
        mFocusTarget(),
        mFocusIndex(),
        mFocusPos(),
        mHullWeights(),
        mCommandRef(),
        mSoftCommandRef() {}

    void DragMode::updateParam(const FFDParam& aParam) { mParam = aParam; }

    void DragMode::setRadiusAdjustmentActive(bool aIsActive) { mIsAdjustingRadius = aIsActive; }

    bool DragMode::updateCursor(const core::CameraInfo& aCamera, const core::AbstractCursor& aCursor) {
        if (mIsAdjustingRadius) {
            mFocusPos = aCursor.worldPos();
            mFocusing = true;
            return true;
        }

        bool modified = false;
        auto prevFocus = mFocusing;
        auto prevFocusPos = mFocusPos;

        {
            auto rawRadius = aCamera.toWorldLength(kFocusRadius);
            auto addRadius = std::max(0.0f, 0.2f * (kFocusRadius - rawRadius));
            mParam.focusRadius = std::max(kMinFocusRadius, rawRadius) + addRadius;
        }

        if (mState == State_Idle) {
            mFocusing = executeFocusTask(aCursor.worldPos());

            if (aCursor.emitsLeftPressedEvent()) {
                if (mFocusing) {
                    mState = State_Drag;
                } else {
                    mState = State_Miss;
                }
            }
        } else if (mState == State_Drag) {
            auto move = aCursor.worldVel();
            if (mFocusTarget && !move.isNull()) {
                executeDragTask(move);
                modified = true;
            }

            if (aCursor.emitsLeftReleasedEvent()) {
                mState = State_Idle;
                clearState();
            }
        } else if (mState == State_Miss) {
            if (aCursor.emitsLeftReleasedEvent()) {
                mState = State_Idle;
                clearState();
            }
        }

        return modified || (mFocusing != prevFocus) || (mFocusPos != prevFocusPos);
    }

    void DragMode::clearState() {
        mFocusing = false;
        mFocusTarget = nullptr;
        mFocusIndex = -1;
        mFocusPos = QVector2D();
        mHullWeights.clear();
        mCommandRef = nullptr;
        mSoftCommandRef = nullptr;
    }

    bool DragMode::executeFocusTask(const QVector2D& aPos) {
        // setup input buffers
        gl::Global::makeCurrent();

        // request gl task
        for (int i = 0; i < mTargets.size(); ++i) {
            auto task = mTargets[i]->task.data();
            ObjectNode* node = mTargets[i]->node;
            LayerMesh* mesh = mTargets[i]->keyOwner.getParentMesh(node);
            ffd::KeyOwner& owner = mTargets[i]->keyOwner;
            FFDKey* key = owner.key;
            XC_PTR_ASSERT(node);
            XC_PTR_ASSERT(mesh);
            XC_PTR_ASSERT(key);
            XC_ASSERT(mesh->vertexCount() == key->data().count());

            // set task type
            task->setType(Task::Type_Focuser);

            // write vertex positions
            task->writeSrc(node->timeLine()->current(), key->data().positions(), *mesh, mParam);

            // set brush
            task->setBrush(aPos, QVector2D());

            // execute
            task->request();
        }

        bool found = false;
        for (int i = 0; i < mTargets.size(); ++i) {
            ffd::Task* task = mTargets[i]->task.data();

            // wait end of task
            task->finish();

            if (!found) {
                auto focusIndex = task->focusIndex();
                if (focusIndex >= 0) {
                    mFocusTarget = mTargets[i];
                    mFocusIndex = focusIndex;
                    mFocusPos = (task->dstMesh())[focusIndex].pos2D();
                    found = true;
                }
            }
        }

        if (found && mParam.softSelection && mParam.hullVertices) {
            const gl::Vector3* positions = mFocusTarget->task->dstMesh();
            const int count = mFocusTarget->keyOwner.key->data().count();
            const float radius = std::max(1.0f, (float)mParam.softRadius);
            const float exponent = 2.0f + 2.0f * mParam.softHardness;
            mHullWeights.resize(count);
            for (int i = 0; i < count; ++i) {
                const float distanceRate = std::min((positions[i].pos2D() - mFocusPos).length() / radius, 1.0f);
                mHullWeights[i] = 1.0f - std::pow(distanceRate, exponent);
            }
        } else {
            mHullWeights.clear();
        }
        return found;
    }

    void DragMode::executeDragTask(const QVector2D& aMove) {
        XC_PTR_ASSERT(mFocusTarget);

        // setup input buffers
        gl::Global::makeCurrent();

        // request gl task
        {
            auto task = mFocusTarget->task.data();
            ObjectNode* node = mFocusTarget->node;
            LayerMesh* mesh = mFocusTarget->keyOwner.getParentMesh(node);
            ffd::KeyOwner& owner = mFocusTarget->keyOwner;
            FFDKey* key = owner.key;
            XC_PTR_ASSERT(node);
            XC_PTR_ASSERT(mesh);
            XC_PTR_ASSERT(key);
            XC_ASSERT(mesh->vertexCount() == key->data().count());

            // set task type
            const bool softSelection = mParam.softSelection;
            task->setType(softSelection ? Task::Type_SoftDragger : Task::Type_Dragger);
            if (!softSelection) {
                task->setDragIndex(mFocusIndex);
            }
            task->setHullWeights(mHullWeights.constData(), mHullWeights.size());

            // write vertex positions
            task->writeSrc(node->timeLine()->current(), key->data().positions(), *mesh, mParam);

            // set brush
            task->setBrush(mFocusPos, aMove);

            // execute
            task->request();

            // wait end of task
            task->finish();

            if (softSelection) {
                assignSoftDragging(task->dstMesh());
            } else {
                assignDragging(task->dragMove());
            }

            mFocusPos += aMove;
        }
    }

    void DragMode::assignSoftDragging(const gl::Vector3* aPositions) {
        XC_PTR_ASSERT(mFocusTarget);
        XC_PTR_ASSERT(aPositions);
        cmnd::Stack& stack = mProject.commandStack();
        const int frame = mProject.animator().currentFrame().get();

        auto& target = *mFocusTarget;
        auto node = target.node;
        auto timeLine = node->timeLine();
        FFDKey* key = target.keyOwner.key;
        XC_PTR_ASSERT(timeLine);
        XC_PTR_ASSERT(key);

        if (!mSoftCommandRef || !stack.isModifiable(mSoftCommandRef)) {
            cmnd::ScopedMacro macro(stack, CmndName::tr("Soft-select FFD vertices"));
            auto notifier = new TimeLineUtil::Notifier(mProject);
            macro.grabListener(notifier);
            notifier->event().setType(target.keyOwner.owns() ? TimeLineEvent::Type_PushKey
                                                              : TimeLineEvent::Type_ChangeKeyValue);
            notifier->event().pushTarget(*node, TimeKeyType_FFD, frame);

            if (target.keyOwner.owns()) {
                target.keyOwner.pushOwnsKey(stack, *timeLine, frame);
                key = target.keyOwner.key;
            }

            mSoftCommandRef = new MoveVertices();
            mSoftCommandRef->push(new cmnd::AssignMemory(
                key->data().positions(), aPositions, sizeof(gl::Vector3) * key->data().count()
            ));
            stack.push(mSoftCommandRef);
        } else {
            auto assign = mSoftCommandRef->assign(0);
            XC_ASSERT(assign->size() == sizeof(gl::Vector3) * key->data().count());
            XC_ASSERT(assign->target() == key->data().positions());
            assign->modifyValue(aPositions);

            TimeLineEvent event;
            event.setType(TimeLineEvent::Type_ChangeKeyValue);
            event.pushTarget(*node, TimeKeyType_FFD, frame);
            mProject.onTimeLineModified(event, false);
        }
    }

    void DragMode::assignDragging(const QVector2D& aMove) {
        XC_PTR_ASSERT(mFocusTarget);
        cmnd::Stack& stack = mProject.commandStack();
        const int frame = mProject.animator().currentFrame().get();

        auto ownsKey = mFocusTarget->keyOwner.owns();
        auto node = mFocusTarget->node;
        auto timeLine = node->timeLine();
        XC_PTR_ASSERT(timeLine);
        auto key = mFocusTarget->keyOwner.key;
        auto dstPosPtr = key->data().positions() + mFocusIndex;
        auto newPos = *dstPosPtr + gl::Vector3::make(aMove.x(), aMove.y(), 0.0f);

        if (!mCommandRef || !stack.isModifiable(mCommandRef)) {
            cmnd::ScopedMacro macro(stack, CmndName::tr("Move FFD key vertex"));

            // set notifier
            auto notifier = new TimeLineUtil::Notifier(mProject);
            macro.grabListener(notifier);
            notifier->event().setType(ownsKey ? TimeLineEvent::Type_PushKey : TimeLineEvent::Type_ChangeKeyValue);
            notifier->event().pushTarget(*node, TimeKeyType_FFD, frame);

            // push owns key
            if (ownsKey) {
                mFocusTarget->keyOwner.pushOwnsKey(stack, *timeLine, frame);
            }

            // create command
            mCommandRef = new cmnd::ModifiableAssign<gl::Vector3>(dstPosPtr, newPos);

            stack.push(mCommandRef);
        } else {
            // modify value
            mCommandRef->modifyValue(newPos);

            // notify
            TimeLineEvent event;
            event.setType(TimeLineEvent::Type_ChangeKeyValue);
            event.pushTarget(*node, TimeKeyType_FFD, frame);
            mProject.onTimeLineModified(event, false);
        }
    }

    void DragMode::renderQt(const core::RenderInfo& aInfo, QPainter& aPainter) {
        if (mFocusing && mParam.softSelection) {
            aPainter.setPen(QPen(QColor(255, 255, 255, 192), 1.0f, Qt::DashLine));
            aPainter.setBrush(Qt::NoBrush);
            const QVector2D center = aInfo.camera.toScreenPos(mFocusPos);
            const float radius = aInfo.camera.toScreenLength((float)mParam.softRadius);
            aPainter.drawEllipse(center.toPointF(), radius, radius);
        }
        if (mFocusing) {
            aPainter.setPen(QPen(QColor(255, 255, 255, 255), 1.0f));
            aPainter.setBrush(QColor(64, 64, 255, 255));

            const QVector2D center = aInfo.camera.toScreenPos(mFocusPos);
            aPainter.drawEllipse(center.toPointF(), kFocusRadius, kFocusRadius);
        }
    }

} // namespace ffd
} // namespace ctrl
