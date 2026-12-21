#include <QApplication>
#include <QMessageBox>
#include <QIcon>
#include "../QTInterfase/headers/MainWindow.h"
#include "../QTInterfase/headers/ThemeManager.h"
#include "../Headers/ConsoleUI.h"
#include "../Headers/Logger.h"
#include "../Exeptions/AppException.h"
#include <iostream>
#include <cstring>
#include <stdexcept>

int main(int argc, char* argv[]) {
    bool consoleMode = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--console") == 0 || std::strcmp(argv[i], "-c") == 0) {
            consoleMode = true;
        }
    }

    Logger::instance().info("App", consoleMode ? "Запуск в консольном режиме" : "Запуск GUI-приложения");
    if (consoleMode) {
        try {
            Storage storage;
            ConsoleUI console(storage);
            console.run();
        } catch (const AppException& ex) {
            Logger::instance().error("App", QString("Критическая ошибка #%1: %2").arg(ex.getCode()).arg(QString::fromStdString(ex.what())));
            std::cerr << "[Fatal Error #" << ex.getCode() << "] " << ex.what() << "\n";
            return 1;
        }
        return 0;
    }

    QApplication app(argc, argv);
    QApplication::setWindowIcon(QIcon(":/app_icon.png"));
    try {
        ThemeManager themeManager;
        themeManager.loadAndApply();
        MainWindow window(themeManager);
        window.show();
        const int exitCode = QApplication::exec();
        Logger::instance().info("App", QString("Завершение работы приложения (код %1)").arg(exitCode));
        return exitCode;
    } catch (const AppException& ex) {
        QMessageBox::critical(
            nullptr,
            "Storage Initialization Error",
            QString("Error #%1:\n%2").arg(ex.getCode()).arg(QString::fromStdString(ex.what()))
        );
        return 1;
    } catch (const std::out_of_range& ex) {
        QMessageBox::critical(
            nullptr,
            "Range Error",
            QString::fromStdString(ex.what())
        );
        return 1;
    }
}
