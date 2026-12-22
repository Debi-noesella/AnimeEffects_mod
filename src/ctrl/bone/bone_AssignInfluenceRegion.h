#ifndef CTRL_BONE_ASSIGNINFLUENCEREGION_H
#define CTRL_BONE_ASSIGNINFLUENCEREGION_H

#include "cmnd/Stable.h"
#include "core/Bone2.h"

namespace ctrl {
namespace bone {

    class AssignInfluenceRegion: public cmnd::Stable {
        core::Bone2* mTarget;
        core::BoneShape mPrev;
        core::BoneShape mNext;
        bool mDone;

    public:
        AssignInfluenceRegion(core::Bone2* aTarget, const core::BoneShape& aNext):
            mTarget(aTarget), mPrev(), mNext(aNext), mDone(false) {}

        void modifyValue(const core::BoneShape& aNext) {
            mNext = aNext;
            if (mDone) {
                redo();
            }
        }

        virtual void exec() {
            mPrev = mTarget->shape();
            redo();
        }

        virtual void undo() {
            mTarget->setShape(mPrev);
            mDone = false;
        }

        virtual void redo() {
            mTarget->setShape(mNext);
            mDone = true;
        }
    };

} // namespace bone
} // namespace ctrl

#endif // CTRL_BONE_ASSIGNINFLUENCEREGION_H
