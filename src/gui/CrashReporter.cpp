#include "gui/CrashReporter.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QMutexLocker>
#include <QStandardPaths>
#include <cstdio>
#include <cstring>

#if defined(Q_OS_WIN)
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <Windows.h>
    #include <DbgHelp.h>
#endif

namespace {
const char* messageTypeName(QtMsgType aType) {
    switch (aType) {
    case QtDebugMsg:
        return "DEBUG";
    case QtInfoMsg:
        return "INFO";
    case QtWarningMsg:
        return "WARNING";
    case QtCriticalMsg:
        return "CRITICAL";
    case QtFatalMsg:
        return "FATAL";
    }
    return "UNKNOWN";
}

#if defined(Q_OS_WIN)
CrashReporter* gCrashReporter = nullptr;
LPTOP_LEVEL_EXCEPTION_FILTER gPreviousExceptionFilter = nullptr;

LONG WINAPI handleUnhandledException(EXCEPTION_POINTERS* aExceptionPointers) {
    if (gCrashReporter) {
        return static_cast<LONG>(gCrashReporter->writeCrashDump(aExceptionPointers));
    }
    return EXCEPTION_EXECUTE_HANDLER;
}
#endif
} // namespace

CrashReporter* CrashReporter::sInstance = nullptr;
QtMessageHandler CrashReporter::sPreviousMessageHandler = nullptr;

CrashReporter::CrashReporter():
    mLogFile(), mMutex(), mDumpFilePath(),
#if defined(Q_OS_WIN)
    mLogFilePathWide(), mDumpFilePathWide(),
#endif
    mInitialized(false) {}

CrashReporter::~CrashReporter() {
    if (!mInitialized) {
        return;
    }

    qInstallMessageHandler(sPreviousMessageHandler);
#if defined(Q_OS_WIN)
    SetUnhandledExceptionFilter(gPreviousExceptionFilter);
    gCrashReporter = nullptr;
#endif
    sInstance = nullptr;
}

bool CrashReporter::initialize(QString* aError) {
    if (mInitialized) {
        return true;
    }

    const QString appDataPath = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (appDataPath.isEmpty()) {
        if (aError) {
            *aError = "Unable to determine the application data directory.";
        }
        return false;
    }

    const QString logDirectory = appDataPath + "/crash-logs";
    if (!QDir().mkpath(logDirectory)) {
        if (aError) {
            *aError = "Unable to create the crash log directory: " + logDirectory;
        }
        return false;
    }

    const QString stamp = QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss-zzz");
    const QString baseName = QString("AnimeEffects-%1-%2").arg(stamp).arg(QCoreApplication::applicationPid());
    mLogFile.setFileName(logDirectory + "/" + baseName + ".log");
    if (!mLogFile.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        if (aError) {
            *aError = "Unable to open the crash log file: " + mLogFile.fileName();
        }
        return false;
    }

#if defined(Q_OS_WIN)
    mDumpFilePath = logDirectory + "/" + baseName + ".dmp";
    mLogFilePathWide = mLogFile.fileName().toStdWString();
    mDumpFilePathWide = mDumpFilePath.toStdWString();
    gCrashReporter = this;
    gPreviousExceptionFilter = SetUnhandledExceptionFilter(handleUnhandledException);
#endif

    sInstance = this;
    sPreviousMessageHandler = qInstallMessageHandler(messageHandler);
    mInitialized = true;

    const QString startupMessage =
        QString("Crash logging started. Log: %1").arg(mLogFile.fileName());
    writeMessage(QtInfoMsg, QMessageLogContext(), startupMessage);
#if defined(Q_OS_WIN)
    writeMessage(QtInfoMsg, QMessageLogContext(), QString("Windows crash dump: %1").arg(mDumpFilePath));
#endif
    return true;
}

void CrashReporter::messageHandler(
    QtMsgType aType, const QMessageLogContext& aContext, const QString& aMessage
) {
    if (sInstance) {
        sInstance->writeMessage(aType, aContext, aMessage);
    }

    if (sPreviousMessageHandler && sPreviousMessageHandler != messageHandler) {
        sPreviousMessageHandler(aType, aContext, aMessage);
    } else if (aType >= QtWarningMsg) {
        const QByteArray output = QString("%1: %2\n").arg(messageTypeName(aType), aMessage).toLocal8Bit();
        std::fwrite(output.constData(), 1, static_cast<size_t>(output.size()), stderr);
        std::fflush(stderr);
    }
}

void CrashReporter::writeMessage(
    QtMsgType aType, const QMessageLogContext& aContext, const QString& aMessage
) {
    QMutexLocker lock(&mMutex);
    if (!mLogFile.isOpen()) {
        return;
    }

    QString line = QString("[%1] %2: %3")
                       .arg(QDateTime::currentDateTime().toString(Qt::ISODateWithMs),
                            QString::fromLatin1(messageTypeName(aType)),
                            aMessage);
    if (aContext.file && *aContext.file) {
        line += QString(" (%1:%2)").arg(QString::fromUtf8(aContext.file)).arg(aContext.line);
    }
    line += '\n';

    const QByteArray encoded = line.toUtf8();
    mLogFile.write(encoded);
    mLogFile.flush();
}

#if defined(Q_OS_WIN)
long CrashReporter::writeCrashDump(void* aExceptionPointers) {
    char details[160];
    EXCEPTION_POINTERS* exceptionPointers = static_cast<EXCEPTION_POINTERS*>(aExceptionPointers);
    const DWORD code = exceptionPointers && exceptionPointers->ExceptionRecord
        ? exceptionPointers->ExceptionRecord->ExceptionCode
        : 0;
    const void* address = exceptionPointers && exceptionPointers->ExceptionRecord
        ? exceptionPointers->ExceptionRecord->ExceptionAddress
        : nullptr;
    std::snprintf(
        details,
        sizeof(details),
        "Unhandled Windows exception 0x%08lx at %p. A minidump will be written.\r\n",
        static_cast<unsigned long>(code),
        address
    );

    HANDLE logFile = CreateFileW(
        mLogFilePathWide.c_str(),
        FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );
    if (logFile != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(logFile, details, static_cast<DWORD>(std::strlen(details)), &written, nullptr);
        FlushFileBuffers(logFile);
        CloseHandle(logFile);
    }

    HANDLE dumpFile = CreateFileW(
        mDumpFilePathWide.c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );

    if (dumpFile != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION exceptionInfo;
        exceptionInfo.ThreadId = GetCurrentThreadId();
        exceptionInfo.ExceptionPointers = exceptionPointers;
        exceptionInfo.ClientPointers = FALSE;
        const BOOL written = MiniDumpWriteDump(
            GetCurrentProcess(),
            GetCurrentProcessId(),
            dumpFile,
            MiniDumpNormal,
            exceptionPointers ? &exceptionInfo : nullptr,
            nullptr,
            nullptr
        );
        CloseHandle(dumpFile);
        if (!written) {
            return EXCEPTION_CONTINUE_SEARCH;
        }
    }

    if (gPreviousExceptionFilter) {
        return gPreviousExceptionFilter(exceptionPointers);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}
#endif
