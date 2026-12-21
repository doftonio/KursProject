#ifndef LOGGER_H
#define LOGGER_H

#include <QString>
#include <QFile>
#include <QMutex>

enum class LogLevel {
    Info = 0,
    Warning = 1,
    Error = 2,
    Action = 3
};

class Logger {
private:
    QString logFilePath;
    QMutex mutex;

    explicit Logger(const QString& filePath = "data/repair_workshop.log");
    static QString levelToString(LogLevel level);
    void ensureLogDirectory() const;

public:
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    static Logger& instance();

    void setLogFilePath(const QString& filePath);
    QString getLogFilePath() const;

    void log(LogLevel level, const QString& category, const QString& message);
    void info(const QString& category, const QString& message);
    void warning(const QString& category, const QString& message);
    void error(const QString& category, const QString& message);
    void action(const QString& category, const QString& message);
};

#endif
