#pragma once

#include <QString>
#include <QStringList>

enum class LogLevel { Debug, Info, Warning, Error };

struct LogSettings {
    static constexpr qint64 bytesPerMiB = 1024 * 1024;
    static constexpr int maxBackups = 20;

    LogLevel level = LogLevel::Info;
    QString filePath;
    qint64 maxBytes = 5 * bytesPerMiB;
    int backups = 3;
};

// Install before QApplication and restore Qt's handlers after it has finished.
class LoggingSession {
public:
    LoggingSession();
    ~LoggingSession();
    LoggingSession(const LoggingSession &) = delete;
    LoggingSession &operator=(const LoggingSession &) = delete;

    void configure(LogSettings settings, const QStringList &protectedFiles = {});
    static void protectFile(const QString &path);
};
