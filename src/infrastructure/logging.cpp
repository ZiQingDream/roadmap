#include "logging.hpp"

#include <QByteArray>
#include <QDateTime>
#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QThread>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <utility>

namespace {

struct LogState {
    std::mutex mutex;
    LogSettings settings;
    std::atomic<LogLevel> minimum{LogLevel::Info};
    QtMessageHandler previousHandler = nullptr;
    QLoggingCategory::CategoryFilter previousFilter = nullptr;
};

LogState &state() {
    static LogState instance;
    return instance;
}

bool isWorkbenchCategory(const char *name) {
    return name && std::strncmp(name, "roadmap.", 8) == 0;
}

void filterCategory(QLoggingCategory *category) {
    const auto &log = state();
    if (!isWorkbenchCategory(category->categoryName())) {
        if (log.previousFilter) log.previousFilter(category);
        return;
    }
    const auto minimum = log.minimum.load();
    category->setEnabled(QtDebugMsg, minimum <= LogLevel::Debug);
    category->setEnabled(QtInfoMsg, minimum <= LogLevel::Info);
    category->setEnabled(QtWarningMsg, minimum <= LogLevel::Warning);
    category->setEnabled(QtCriticalMsg, minimum <= LogLevel::Error);
}

const char *severity(QtMsgType type) {
    switch (type) {
    case QtDebugMsg: return "DEBUG";
    case QtInfoMsg: return "INFO";
    case QtWarningMsg: return "WARN";
    case QtCriticalMsg: return "ERROR";
    case QtFatalMsg: return "FATAL";
    }
    return "UNKNOWN";
}

QByteArray logLine(QtMsgType type, const char *category, const QString &message) {
    const auto now = QDateTime::currentDateTime();
    QString line = now.toOffsetFromUtc(now.offsetFromUtc()).toString(Qt::ISODateWithMs)
                   + QLatin1Char(' ') + QLatin1String(severity(type))
                   + QLatin1String(" [") + QLatin1String(category) + QLatin1String("] ");

    // Bound one message so it fits in the smallest supported log file.
    constexpr int maxMessageLength = 64 * 1024;
    const auto text = message.left(maxMessageLength);
    for (const auto character : text) {
        switch (character.category()) {
        case QChar::Other_Control:
        case QChar::Separator_Line:
        case QChar::Separator_Paragraph:
            line += QStringLiteral("\\u%1").arg(character.unicode(), 4, 16, QLatin1Char('0'));
            break;
        default:
            line += character;
        }
    }
    if (text.size() < message.size()) line += QLatin1String(" [truncated]");
    line += QLatin1Char('\n');
    return line.toUtf8();
}

void writeStderr(const QByteArray &line) {
    std::fwrite(line.constData(), 1, size_t(line.size()), stderr);
    std::fflush(stderr);
}

QString backupPath(const QString &path, int index) {
    return path + QLatin1Char('.') + QString::number(index);
}

QString fileIdentity(const QString &path) {
    QFileInfo file(path);
    for (int linkCount = 0; linkCount < 64; ++linkCount) {
        const auto canonical = file.canonicalFilePath();
        if (!canonical.isEmpty()) return canonical;
        if (!file.isSymLink()) {
            const auto parent = file.absoluteDir().canonicalPath();
            return parent.isEmpty() ? file.absoluteFilePath() : QDir(parent).filePath(file.fileName());
        }
        // Rotation temporarily removes the target, but its aliases must keep the same lock.
        file.setFile(file.symLinkTarget());
    }
    return {};
}

bool aliasesFile(const QString &path, const QString &identity) {
    if (fileIdentity(path) == identity) return true;
    // Existing hard links may have different canonical names.
    std::error_code error;
    return std::filesystem::equivalent(std::filesystem::u8path(path.toUtf8().constData()),
                                       std::filesystem::u8path(identity.toUtf8().constData()), error);
}

bool conflicts(const QString &path, const QString &logPath) {
    if (path.isEmpty() || logPath.isEmpty()) return false;
    const auto identity = fileIdentity(path);
    if (identity.isEmpty()) return false;
    const auto lockPath = logPath + QStringLiteral(".lock");
    if (aliasesFile(logPath, identity) || aliasesFile(lockPath, identity) ||
        aliasesFile(lockPath + QStringLiteral(".rmlock"), identity)) return true;
    for (int index = 1; index <= LogSettings::maxBackups; ++index) {
        if (aliasesFile(backupPath(logPath, index), identity)) return true;
    }
    return false;
}

bool exists(const QString &path) {
    const QFileInfo info(path);
    return info.exists() || info.isSymLink();
}

bool containsWorkbenchLog(QFile &file) {
    if (file.size() == 0) return true;
    static const QRegularExpression record(QStringLiteral(
        "\\A[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}\\.[0-9]{3}"
        "(?:Z|[+-][0-9]{2}:[0-9]{2}) (?:DEBUG|INFO|WARN|ERROR|FATAL) \\[roadmap\\."));
    return file.seek(0) && record.match(QString::fromLatin1(file.peek(128))).hasMatch();
}

bool isWorkbenchLogFile(const QString &path) {
    QFile file(path);
    return QFileInfo(path).isFile() && file.open(QIODevice::ReadOnly) && containsWorkbenchLog(file);
}

bool rotate(const LogSettings &settings) {
    const auto &path = settings.filePath;
    for (int index = 1; index <= LogSettings::maxBackups; ++index) {
        const auto backup = backupPath(path, index);
        if (exists(backup) && !isWorkbenchLogFile(backup)) return false;
    }
    for (int index = LogSettings::maxBackups; index >= settings.backups; --index) {
        const auto backup = backupPath(path, index);
        if (exists(backup) && !QFile::remove(backup)) return false;
    }
    for (int index = settings.backups - 1; index >= 1; --index) {
        const auto backup = backupPath(path, index);
        if (exists(backup) && !QFile::rename(backup, backupPath(path, index + 1))) return false;
    }
    return isWorkbenchLogFile(path) && QFile::rename(path, backupPath(path, 1));
}

bool lockLogFile(QLockFile &lock) {
    // Qt's increasing retry delay can miss short per-message lock holds.
    const QDeadlineTimer deadline(1000);
#ifdef Q_OS_WIN
    int permissionRetries = 0;
#endif
    while (!lock.tryLock()) {
        if (deadline.hasExpired()) return false;
        bool retry = lock.error() == QLockFile::LockFailedError;
#ifdef Q_OS_WIN
        // Between writers, Windows can report access denied while the previous
        // lock file is pending deletion. Bound the delay for genuine ACL errors.
        if (lock.error() == QLockFile::PermissionError) retry = ++permissionRetries <= 4;
#endif
        if (!retry) return false;
        QThread::msleep(3);
    }
    return true;
}

QString writeLogFile(const LogSettings &settings, const QByteArray &line) {
    const auto &path = settings.filePath;
    QLockFile lock(path + QStringLiteral(".lock"));
    // A slow writer still owns the lock. QLockFile can recover a dead local writer.
    lock.setStaleLockTime(0);
    if (!lockLogFile(lock)) return QStringLiteral("stage=lock reason=lock_error_%1").arg(int(lock.error()));

    const QFileInfo info(path);
    if ((info.exists() || info.isSymLink()) && !info.isFile()) {
        return QStringLiteral("stage=open reason=not_regular_file");
    }
    QFile file(path);
    constexpr auto mode = QIODevice::ReadWrite | QIODevice::Append | QIODevice::Unbuffered;
    if (!file.open(mode)) return QStringLiteral("stage=open reason=%1").arg(file.errorString());
    if (!containsWorkbenchLog(file)) return QStringLiteral("stage=open reason=existing_file_not_log");
    if (line.isEmpty()) return {}; // Verify the sink at startup even when INFO is disabled.

    if (file.size() > settings.maxBytes - line.size()) {
        file.close();
        if (!rotate(settings)) return QStringLiteral("stage=rotate reason=backup_update_failed");
        if (!file.open(mode)) return QStringLiteral("stage=rotate reason=%1").arg(file.errorString());
        if (!containsWorkbenchLog(file)) return QStringLiteral("stage=rotate reason=existing_file_not_log");
    }
    const auto previousSize = file.size();
    if (!file.seek(previousSize)) return QStringLiteral("stage=write reason=%1").arg(file.errorString());
    if (file.write(line) != line.size() || !file.flush()) {
        const auto reason = file.errorString();
        if (previousSize >= 0 && file.size() > previousSize) file.resize(previousSize);
        return QStringLiteral("stage=write reason=%1").arg(reason);
    }
    return {};
}

void reportFileFailure(LogSettings &settings, const QString &error) {
    settings.filePath.clear();
    // The handler cannot recursively send a Qt message about its own sink.
    writeStderr(logLine(QtCriticalMsg, "roadmap.log", QStringLiteral("operation=log.file result=failed ") + error));
}

void handleMessage(QtMsgType type, const QMessageLogContext &context, const QString &message) {
    auto &log = state();
    const bool workbenchMessage = isWorkbenchCategory(context.category);
    if (!workbenchMessage) {
        if (log.previousHandler) log.previousHandler(type, context, message);
        if (type != QtFatalMsg) return;
    }

    const auto line = workbenchMessage
        ? logLine(type, context.category, message)
        : logLine(type, "roadmap.app", QStringLiteral("operation=app.fatal result=failed reason=qt_fatal"));
    const std::lock_guard<std::mutex> guard(log.mutex);
    writeStderr(line);
    if (!log.settings.filePath.isEmpty()) {
        const auto error = writeLogFile(log.settings, line);
        if (!error.isEmpty()) reportFileFailure(log.settings, error);
    }
}

} // namespace

LoggingSession::LoggingSession() {
    auto &log = state();
    log.minimum = LogLevel::Info;
    log.previousFilter = QLoggingCategory::installFilter(filterCategory);
    log.previousHandler = qInstallMessageHandler(handleMessage);
}

LoggingSession::~LoggingSession() {
    auto &log = state();
    qInstallMessageHandler(log.previousHandler);
    QLoggingCategory::installFilter(log.previousFilter);
}

void LoggingSession::configure(LogSettings settings, const QStringList &protectedFiles) {
    auto &log = state();
    log.minimum = settings.level;
    QLoggingCategory::installFilter(filterCategory);
    const std::lock_guard<std::mutex> guard(log.mutex);
    log.settings = std::move(settings);
    auto &path = log.settings.filePath;
    if (path.isEmpty()) return;

    path = fileIdentity(path);
    if (path.isEmpty()) {
        reportFileFailure(log.settings, QStringLiteral("stage=open reason=unresolved_log_path"));
        return;
    }
    for (const auto &protectedFile : protectedFiles) {
        if (conflicts(protectedFile, path)) {
            reportFileFailure(log.settings, QStringLiteral("stage=open reason=output_path_conflict"));
            return;
        }
    }
    const auto parent = QFileInfo(path).absoluteDir();
    if (!QDir().mkpath(parent.absolutePath())) {
        reportFileFailure(log.settings, QStringLiteral("stage=open reason=directory_create_failed"));
        return;
    }
    const auto error = writeLogFile(log.settings, {});
    if (!error.isEmpty()) reportFileFailure(log.settings, error);
}

void LoggingSession::protectFile(const QString &path) {
    auto &log = state();
    const std::lock_guard<std::mutex> guard(log.mutex);
    if (conflicts(path, log.settings.filePath)) {
        reportFileFailure(log.settings, QStringLiteral("stage=open reason=output_path_conflict"));
    }
}
