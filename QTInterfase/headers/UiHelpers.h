#ifndef UIHELPERS_H
#define UIHELPERS_H

#include <QString>
#include <QSettings>
#include <QStandardPaths>
#include <QDir>
#include <QFileInfo>
#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFrame>
#include <QTableWidget>
#include <QHeaderView>
#include <QLineEdit>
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


struct TabShellWidgets {
    QHBoxLayout* actionBarLayout = nullptr;
    QHBoxLayout* filterRowLayout = nullptr;
    QLineEdit* searchEdit = nullptr;
    QTableWidget* table = nullptr;
};

inline TabShellWidgets buildStandardTabShell(
    QWidget* owner,
    const QString& searchPlaceholder,
    const QStringList& headers,
    QAbstractItemView::EditTriggers editTriggers
) {
    TabShellWidgets shell;
    auto* mainLayout = makeOwned<QVBoxLayout>(owner);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    auto* actionBar = makeOwned<QWidget>(owner);
    shell.actionBarLayout = makeOwned<QHBoxLayout>(actionBar);
    shell.actionBarLayout->setContentsMargins(10, 8, 10, 8);
    shell.actionBarLayout->setSpacing(8);

    auto* divider = makeOwned<QFrame>(owner);
    divider->setFrameShape(QFrame::HLine);
    divider->setFrameShadow(QFrame::Sunken);

    auto* contentLayout = makeOwned<QVBoxLayout>();
    contentLayout->setContentsMargins(0, 6, 0, 0);
    contentLayout->setSpacing(6);

    shell.filterRowLayout = makeOwned<QHBoxLayout>();
    shell.filterRowLayout->setContentsMargins(10, 0, 10, 0);
    shell.searchEdit = makeOwned<QLineEdit>(owner);
    shell.searchEdit->setPlaceholderText(searchPlaceholder);
    shell.filterRowLayout->addWidget(shell.searchEdit, 1);

    shell.table = makeOwned<QTableWidget>(owner);
    shell.table->setColumnCount(static_cast<int>(headers.size()));
    shell.table->setHorizontalHeaderLabels(headers);
    shell.table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    shell.table->verticalHeader()->setVisible(false);
    shell.table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    shell.table->setAlternatingRowColors(true);
    shell.table->setSelectionBehavior(QAbstractItemView::SelectRows);
    shell.table->setSelectionMode(QAbstractItemView::SingleSelection);
    shell.table->setEditTriggers(editTriggers);

    contentLayout->addLayout(shell.filterRowLayout);
    contentLayout->addWidget(shell.table, 1);

    mainLayout->addWidget(actionBar);
    mainLayout->addWidget(divider);
    mainLayout->addLayout(contentLayout, 1);
    return shell;
}

#endif
