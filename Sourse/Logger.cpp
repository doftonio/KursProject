#include "../Headers/Logger.h"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QTextStream>
#include <QStringConverter>
#include <QMutexLocker>

Logger::Logger(const QString& filePath)
    : logFilePath(filePath) {
    ensureLogDirectory();
}

Logger& Logger::instance() {
    static Logger loggerInstance;
    return loggerInstance;
}

void Logger::ensureLogDirectory() const {
    const QFileInfo info(logFilePath);
    if (QDir dir; !dir.exists(info.path())) {
        dir.mkpath(info.path());
    }
}

void Logger::setLogFilePath(const QString& filePath) {
    const QMutexLocker locker(&mutex);
    logFilePath = filePath;
    ensureLogDirectory();
}

QString Logger::getLogFilePath() const {
    return logFilePath;
}

QString Logger::levelToString(LogLevel level) {
    using enum LogLevel;
    switch (level) {
        case Info: return "INFO";
        case Warning: return "WARN";
        case Error: return "ERROR";
        case Action: return "ACTION";
        default: return "INFO";
    }
}

void Logger::log(LogLevel level, const QString& category, const QString& message) {
    const QMutexLocker locker(&mutex);
    ensureLogDirectory();

    QFile file(logFilePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        return;
    }

    QTextStream out(&file);
    out.setEncoding(QStringConverter::Utf8);
    const QString timestamp = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss.zzz");
    out << QString("[%1] [%2] [%3] %4\n")
        .arg(timestamp, levelToString(level), category, message);
    out.flush();
    file.close();
}

void Logger::info(const QString& category, const QString& message) {
    log(LogLevel::Info, category, message);
}

void Logger::warning(const QString& category, const QString& message) {
    log(LogLevel::Warning, category, message);
}

void Logger::error(const QString& category, const QString& message) {
    log(LogLevel::Error, category, message);
}

void Logger::action(const QString& category, const QString& message) {
    log(LogLevel::Action, category, message);
}
