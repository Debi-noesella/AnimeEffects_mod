#include <QCoreApplication>
#include <QDebug>
#include <QFile>
#include <QTextStream>
#include "gui/CrashReporter.h"

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("AnimeEffectsProjectTest");
    QCoreApplication::setApplicationName("CrashReporterTest");

    CrashReporter reporter;
    QString error;
    if (!reporter.initialize(&error)) {
        qCritical().noquote() << error;
        return 1;
    }

    qWarning("Crash reporter test diagnostic");

    QFile log(reporter.logFilePath());
    if (!log.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return 1;
    }

    const QString contents = QString::fromUtf8(log.readAll());
    return contents.contains("Crash reporter test diagnostic") ? 0 : 1;
}
