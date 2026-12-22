#ifndef GUI_CRASHREPORTER_H
#define GUI_CRASHREPORTER_H

#include <QFile>
#include <QMutex>
#include <QString>
#include <QtGlobal>
#include <string>

class CrashReporter {
public:
    CrashReporter();
    ~CrashReporter();

    bool initialize(QString* aError = nullptr);
    QString logFilePath() const { return mLogFile.fileName(); }

#if defined(Q_OS_WIN)
    long writeCrashDump(void* aExceptionPointers);
#endif

private:
    static void messageHandler(QtMsgType aType, const QMessageLogContext& aContext, const QString& aMessage);
    void writeMessage(QtMsgType aType, const QMessageLogContext& aContext, const QString& aMessage);

    static CrashReporter* sInstance;
    static QtMessageHandler sPreviousMessageHandler;
    QFile mLogFile;
    QMutex mMutex;
    QString mDumpFilePath;
#if defined(Q_OS_WIN)
    std::wstring mLogFilePathWide;
    std::wstring mDumpFilePathWide;
#endif
    bool mInitialized;
};

#endif // GUI_CRASHREPORTER_H
