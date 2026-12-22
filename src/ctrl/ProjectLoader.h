#ifndef CTRL_PROJECTLOADER_H
#define CTRL_PROJECTLOADER_H

#include <QStringList>
#include <QVersionNumber>
#include "util/StreamReader.h"
#include "util/IProgressReporter.h"
#include "gl/DeviceInfo.h"
#include "core/Project.h"

namespace ctrl {

class ProjectLoader {
public:
    ProjectLoader();

    bool load(
        const QString& aPath,
        core::Project& aProject,
        const gl::DeviceInfo& aGLDeviceInfo,
        util::IProgressReporter& aReporter
    );
    bool loadLayers(
        const QString& aPath,
        core::Project& aProject,
        core::ShaderHolder& aShaderHolder,
        const gl::DeviceInfo& aGLDeviceInfo,
        util::IProgressReporter& aReporter
    );

    const QStringList& log() const { return mLog; }

private:
    bool loadFile(
        const QString& aPath,
        core::Project& aProject,
        const gl::DeviceInfo& aGLDeviceInfo,
        util::IProgressReporter& aReporter,
        bool aLoadLayers,
        core::ShaderHolder* aShaderHolder
    );
    bool readHeader(util::LEStreamReader& aReader);
    bool readGlobalBlock(util::LEStreamReader& aReader, core::Project& aProject);
    QStringList mLog;
    QVersionNumber mVersion;
};

} // namespace ctrl

#endif // CTRL_PROJECTLOADER_H
