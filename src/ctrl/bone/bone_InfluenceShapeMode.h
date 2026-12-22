#ifndef CTRL_BONE_INFLUENCESHAPEMODE_H
#define CTRL_BONE_INFLUENCESHAPEMODE_H

#include "core/Project.h"
#include "core/ObjectNode.h"
#include "core/BoneKey.h"
#include "ctrl/bone/bone_IMode.h"
#include "ctrl/bone/bone_KeyOwner.h"
#include "ctrl/bone/bone_Target.h"
#include "ctrl/bone/bone_Focuser.h"
#include "ctrl/bone/bone_AssignInfluenceRegion.h"

namespace ctrl {
namespace bone {

    class InfluenceShapeMode: public IMode {
    public:
        InfluenceShapeMode(core::Project& aProject, const Target& aTarget, KeyOwner& aKey, bool aResetAutomatic);

        virtual bool updateCursor(const core::CameraInfo&, const core::AbstractCursor&);
        virtual void renderQt(const core::RenderInfo&, QPainter&);

    private:
        bool findHandle(
            const core::CameraInfo& aCamera, const QVector2D& aScreenPos, core::Bone2*& aBone, int& aIndex
        ) const;
        void assignShape(core::Bone2& aBone, const core::BoneShape& aShape);
        void resetShape(core::Bone2& aBone);

        core::Project& mProject;
        core::ObjectNode& mTarget;
        KeyOwner& mKeyOwner;
        QMatrix4x4 mTargetMtx;
        QMatrix4x4 mTargetInvMtx;
        Focuser mFocuser;
        core::Bone2* mDraggingBone;
        int mDraggingVertex;
        bool mResetAutomatic;
        AssignInfluenceRegion* mCommandRef;
    };

} // namespace bone
} // namespace ctrl

#endif // CTRL_BONE_INFLUENCESHAPEMODE_H
