#include <QClipboard>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeData>
#include "cmnd/BasicCommands.h"
#include "cmnd/ScopedMacro.h"
#include "core/ImageKey.h"
#include "core/TimeKeyExpans.h"
#include "core/TimeKeyGatherer.h"
#include "core/ObjectNodeUtil.h"
#include "ctrl/MeshEditor.h"
#include "ctrl/CmndName.h"
#include "gl/Global.h"
#include "ctrl/mesh/mesh_CreateMode.h"
#include "ctrl/mesh/mesh_DeleteMode.h"
#include "ctrl/mesh/mesh_Notifier.h"
#include "ctrl/mesh/mesh_SplitMode.h"

using namespace core;

namespace ctrl {

namespace {
const char* kMeshDataMimeType = "application/x-animeeffects-mesh-data";

class CurrentGLContext {
public:
    CurrentGLContext() { gl::Global::makeCurrent(); }
    ~CurrentGLContext() { gl::Global::doneCurrent(); }
};

bool hasSameMeshGeometry(const MeshKey::Data& aLeft, const MeshKey::Data& aRight) {
    if (aLeft.vertexCount() != aRight.vertexCount() || aLeft.indexCount() != aRight.indexCount() ||
        aLeft.originOffset() != aRight.originOffset()) {
        return false;
    }

    for (int i = 0; i < aLeft.vertexCount(); ++i) {
        const gl::Vector3& left = aLeft.positions()[i];
        const gl::Vector3& right = aRight.positions()[i];
        if (left.x != right.x || left.y != right.y || left.z != right.z) {
            return false;
        }
    }

    for (GLsizei i = 0; i < aLeft.indexCount(); ++i) {
        if (aLeft.indices()[i] != aRight.indices()[i]) {
            return false;
        }
    }
    return true;
}
}

MeshEditor::MeshEditor(Project& aProject, UILogger& aUILogger):
    mProject(aProject), mUILogger(aUILogger), mParam(), mCurrent(), mTarget(), mKeyOwner() {}

MeshEditor::~MeshEditor() { finalize(); }

bool MeshEditor::setTarget(core::ObjectNode* aTarget) {
    auto prev = mTarget.node;

    finalize();

    if (!aTarget || !aTarget->timeLine())
        return false;

    auto group = UILog::tr("Mesh Editor : ");

    // for layer only
    if (aTarget->type() != ObjectType_Layer) {
        mUILogger.pushLog(group + UILog::tr("The object can't own a mesh key."), UILogType_Info);
        return false;
    }

    QString message;

    resetTarget(prev, aTarget, &message);

    if (!message.isEmpty()) {
        mUILogger.pushLog(group + message, UILogType_Warn);
    }

    return mTarget && mKeyOwner;
}

void MeshEditor::updateParam(const MeshParam& aParam) {
    const MeshParam prev = mParam;
    mParam = aParam;

    if (prev.mode != mParam.mode) {
        resetCurrentTarget();
    }

    if (mCurrent) {
        mCurrent->updateParam(mParam);
    }
}

bool MeshEditor::copyImageMeshData() {
    if (!mTarget || !mTarget->timeLine()) {
        mUILogger.pushLog(UILog::tr("Select a layer before copying mesh data."), UILogType_Info);
        return false;
    }

    TimeLine& line = *mTarget->timeLine();
    const TimeInfo time = mProject.currentTimeInfo();
    auto imageKey = static_cast<ImageKey*>(TimeKeyGatherer::findLastKey(line.map(TimeKeyType_Image), time.frame));
    if (!imageKey) {
        imageKey = static_cast<ImageKey*>(line.defaultKey(TimeKeyType_Image));
    }
    if (!imageKey) {
        mUILogger.pushLog(UILog::tr("The layer has no image mesh to copy."), UILogType_Info);
        return false;
    }

    CurrentGLContext context;
    MeshKey meshData;
    if (!meshData.data().copyFrom(imageKey->data().gridMesh())) {
        mUILogger.pushLog(UILog::tr("The image mesh could not be copied."), UILogType_Warn);
        return false;
    }

    auto mimeData = new QMimeData();
    mimeData->setData(kMeshDataMimeType, QJsonDocument(meshData.data().serializeToJson()).toJson());
    QGuiApplication::clipboard()->setMimeData(mimeData);
    mUILogger.pushLog(UILog::tr("Image mesh data copied to the clipboard."), UILogType_Info);
    return true;
}

bool MeshEditor::pasteMeshData() {
    if (!mTarget || !mTarget->timeLine()) {
        mUILogger.pushLog(UILog::tr("Select a layer before pasting mesh data."), UILogType_Info);
        return false;
    }

    const QMimeData* mimeData = QGuiApplication::clipboard()->mimeData();
    if (!mimeData->hasFormat(kMeshDataMimeType)) {
        mUILogger.pushLog(UILog::tr("The clipboard does not contain mesh data."), UILogType_Info);
        return false;
    }

    const QJsonDocument document = QJsonDocument::fromJson(mimeData->data(kMeshDataMimeType));
    if (!document.isObject()) {
        mUILogger.pushLog(UILog::tr("The clipboard mesh data is invalid."), UILogType_Warn);
        return false;
    }

    TimeLine& line = *mTarget->timeLine();
    const int frame = mProject.animator().currentFrame().get();
    MeshKey* key = static_cast<MeshKey*>(line.timeKey(TimeKeyType_Mesh, frame));
    const bool createKey = !key;
    if (createKey) {
        key = new MeshKey();
    }

    CurrentGLContext context;
    MeshKey::Data nextData = key->data();
    if (!nextData.deserializeFromJson(document.object())) {
        if (createKey) {
            delete key;
        }
        mUILogger.pushLog(UILog::tr("The clipboard mesh data could not be loaded."), UILogType_Warn);
        return false;
    }
    if (!createKey && !key->children().empty() && !hasSameMeshGeometry(key->data(), nextData)) {
        mUILogger.pushLog(
            UILog::tr("The mesh cannot be replaced because dependent keys use its current topology."), UILogType_Warn
        );
        return false;
    }

    cmnd::Stack& stack = mProject.commandStack();
    cmnd::ScopedMacro macro(stack, CmndName::tr("Paste mesh data"));
    macro.grabListener(new mesh::Notifier(
        mProject, *mTarget.node, *key, createKey ? TimeLineEvent::Type_PushKey : TimeLineEvent::Type_ChangeKeyValue
    ));

    if (createKey) {
        key->data() = nextData;
        stack.push(new cmnd::GrabNewObject<MeshKey>(key));
        stack.push(line.createPusher(TimeKeyType_Mesh, frame, key));
    } else {
        MeshKey::Data previousData = key->data();
        stack.push(new cmnd::Delegatable(
            [key, nextData]() { key->data() = nextData; },
            [key, previousData]() { key->data() = previousData; }
        ));
    }

    mUILogger.pushLog(UILog::tr("Mesh data pasted at the current frame."), UILogType_Info);
    return true;
}

bool MeshEditor::updateCursor(const core::CameraInfo& aCamera, const core::AbstractCursor& aCursor) {
    if (mCurrent) {
        return mCurrent->updateCursor(aCamera, aCursor);
    }
    return false;
}

void MeshEditor::updateEvent(EventType) { resetCurrentTarget(); }

void MeshEditor::renderQt(const core::RenderInfo& aInfo, QPainter& aPainter) {
    if (mCurrent) {
        return mCurrent->renderQt(aInfo, aPainter);
    }
}

void MeshEditor::finalize() {
    mCurrent.reset();
    mKeyOwner.deleteOwnsKey();
    mTarget.clear();
}

void MeshEditor::resetTarget(ObjectNode* aPrev, ObjectNode* aNext, QString* aMessage) {
    (void)aPrev;
    mTarget.node = aNext;
    mCurrent.reset();
    mKeyOwner.deleteOwnsKey();

    // read srt matrix
    if (mTarget) {
        XC_PTR_ASSERT(mTarget->timeLine());

        bool success = false;
        mTarget.mtx = mTarget->timeLine()->current().srt().worldCSRTMatrix();
        const int frame = mProject.animator().currentFrame().get();
        MeshKey* meshKey = static_cast<MeshKey*>(mTarget->timeLine()->timeKey(TimeKeyType_Mesh, frame));
        if (meshKey) {
            mTarget.mtx.translate(meshKey->data().originOffset());
        }

        mTarget.invMtx = mTarget.mtx.inverted(&success);
        if (!success) {
            mTarget.node = nullptr;
            if (aMessage) {
                *aMessage = UILog::tr("An object with invalid pose was given.");
            }
        }
    }

    if (mTarget) {
        initializeKey(*mTarget->timeLine());
        createMode();
    }
}

void MeshEditor::resetCurrentTarget() { resetTarget(mTarget.node, mTarget.node); }

void MeshEditor::createMode() {
    mCurrent.reset();

    if (!mTarget || !mKeyOwner.key)
        return;

    switch (mParam.mode) {
    case 0:
        mCurrent.reset(new mesh::CreateMode(mProject, mTarget, mKeyOwner));
        break;
    case 1:
        mCurrent.reset(new mesh::DeleteMode(mProject, mTarget, mKeyOwner));
        break;
    case 2:
        mCurrent.reset(new mesh::SplitMode(mProject, mTarget, mKeyOwner));
        break;

    default:
        break;
    }

    if (mCurrent) {
        mCurrent->updateParam(mParam);
    }
}

void MeshEditor::initializeKey(TimeLine& aLine) {
    const TimeLine::MapType& map = aLine.map(TimeKeyType_Mesh);
    const int frame = mProject.animator().currentFrame().get();

    if (map.contains(frame)) {
        // a key is exists
        mKeyOwner.key = static_cast<MeshKey*>(map.value(frame));
        XC_PTR_ASSERT(mKeyOwner.key);
        mKeyOwner.ownsKey = false;
    } else {
        // create new key
        mKeyOwner.key = new MeshKey();
        mKeyOwner.ownsKey = true;
    }
}

} // namespace ctrl
