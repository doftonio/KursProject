#ifndef UIHELPERS_H
#define UIHELPERS_H

#include <QString>
#include <QSettings>
#include <QStandardPaths>
#include <QDir>
#include <QFileInfo>
#include <memory>
#include <utility>

template <typename T, typename... Args>
T* makeOwned(Args&&... args) {
    return std::make_unique<T>(std::forward<Args>(args)...).release();
}

inline QString getLastSaveDirectory(const QString& configPath = "data/ui_theme.ini") {
    QSettings settings(configPath, QSettings::IniFormat);
    QString defaultDir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (defaultDir.isEmpty()) {
        defaultDir = QDir::homePath();
    }
    QString saved = settings.value("lastSaveDir", defaultDir).toString();
    if (saved.isEmpty() || !QDir(saved).exists()) {
        return defaultDir;
    }
    return saved;
}

inline QString buildDefaultSavePath(const QString& fileName, const QString& configPath = "data/ui_theme.ini") {
    return QDir(getLastSaveDirectory(configPath)).filePath(fileName);
}

inline void rememberSaveDirectory(const QString& selectedPath, const QString& configPath = "data/ui_theme.ini") {
    if (selectedPath.isEmpty()) {
        return;
    }
    QFileInfo info(selectedPath);
    QString dirPath = info.isDir() ? info.absoluteFilePath() : info.absolutePath();
    if (!dirPath.isEmpty()) {
        QSettings settings(configPath, QSettings::IniFormat);
        settings.setValue("lastSaveDir", dirPath);
    }
}

#endif
