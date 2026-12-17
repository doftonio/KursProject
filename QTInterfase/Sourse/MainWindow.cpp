#include "../headers/MainWindow.h"
#include "../headers/OrderDialog.h"
#include "../headers/SettingsDialog.h"
#include "../headers/QrScannerDialog.h"
#include "../headers/UiHelpers.h"
#include "../../Headers/WorkshopSearchService.h"
#include "../../Headers/WorkshopReportService.h"
#include "../../Headers/QrCodeGenerator.h"
#include "../../Headers/CsvService.h"
#include <QShortcut>
#include <QKeySequence>
#include "../../Exeptions/AppException.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QHeaderView>
#include <QMessageBox>
#include <QFileDialog>
#include <QPrinter>
#include <QTextDocument>
#include <QDialog>
#include <QIcon>

namespace {
    QString formatStatusRu(OrderStatus status) {
        using enum OrderStatus;
        switch (status) {
            case Accepted: return "Принят";
            case Diagnostics: return "Диагностика";
            case WaitingParts: return "Ожидание запчастей";
            case Completed: return "Завершён";
            case Issued: return "Выдан (в архиве)";
            default: return "Неизвестно";
        }
    }

    QString formatCategoryRu(const QString& category) {
        if (category == "Computer") {
            return "Компьютерная техника";
        }
        if (category == "Household") {
            return "Бытовая техника";
        }
        if (category == "Electronics") {
            return "Радиоэлектроника";
        }
        return category;
    }

    void configureOrdersTable(QTableWidget* table) {
        table->setColumnCount(8);
        table->setHorizontalHeaderLabels({
            "№", "Дата приёма", "Клиент", "Устройство", "Серийный №", "Работник", "Статус", "Итого (BYN)"
        });
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        table->verticalHeader()->setVisible(false);
        table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
        table->setAlternatingRowColors(true);
        table->setSelectionBehavior(QAbstractItemView::SelectRows);
        table->setSelectionMode(QAbstractItemView::SingleSelection);
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    }

    void exportHtmlToPdf(QWidget* parent, const QString& dialogTitle, const QString& defaultFileName, const QString& htmlContent, const QString& successMessage) {
        QString defaultPath = buildDefaultSavePath(defaultFileName);
        QString fileName = QFileDialog::getSaveFileName(
            parent,
            dialogTitle,
            defaultPath,
            "PDF-документы (*.pdf)"
        );
        if (fileName.isEmpty()) {
            return;
        }
        rememberSaveDirectory(fileName);

        QPrinter printer(QPrinter::HighResolution);
        printer.setOutputFormat(QPrinter::PdfFormat);
        printer.setOutputFileName(fileName);

        QTextDocument doc;
        doc.setHtml(htmlContent);
        doc.print(&printer);
        QMessageBox::information(parent, "Экспорт завершён", successMessage);
    }
}

MainWindow::MainWindow(ThemeManager& themeRef, QWidget* parent)
    : QMainWindow(parent), themeManager(themeRef) {
    buildUi();
    setupConnections();
    refreshOrdersTables();
    onTabChanged(0);
    serialScanner.startMonitoring();
}



QWidget* MainWindow::createTopActionBar() {
    auto* actionFrame = makeOwned<QWidget>(this);
    orderActions.bar = actionFrame;
    auto* barLayout = makeOwned<QHBoxLayout>(actionFrame);
    barLayout->setContentsMargins(10, 8, 10, 8);
    barLayout->setSpacing(8);

    orderActions.addBtn = makeOwned<QPushButton>("Новый заказ", actionFrame);
    orderActions.addBtn->setObjectName("primaryBtn");
    orderActions.editBtn = makeOwned<QPushButton>("Открыть карточку заказа", actionFrame);
    orderActions.statusBtn = makeOwned<QPushButton>("Изменить статус", actionFrame);

    auto* sepFirst = makeOwned<QFrame>(actionFrame);
    sepFirst->setFrameShape(QFrame::VLine);
    sepFirst->setFrameShadow(QFrame::Sunken);

    orderActions.receiptBtn = makeOwned<QPushButton>("Квитанция приёма", actionFrame);
    orderActions.warrantyBtn = makeOwned<QPushButton>("Гарантийный акт", actionFrame);
    orderActions.scanQrBtn = makeOwned<QPushButton>("Сканировать QR", actionFrame);
    orderActions.exportCsvBtn = makeOwned<QPushButton>("Экспорт CSV...", actionFrame);

    barLayout->addWidget(orderActions.addBtn);
    barLayout->addWidget(orderActions.editBtn);
    barLayout->addWidget(orderActions.statusBtn);
    barLayout->addWidget(sepFirst);
    barLayout->addWidget(orderActions.receiptBtn);
    barLayout->addWidget(orderActions.warrantyBtn);
    barLayout->addStretch(1);
    barLayout->addWidget(orderActions.scanQrBtn);
    barLayout->addWidget(orderActions.exportCsvBtn);

    connect(orderActions.addBtn, &QPushButton::clicked, this, &MainWindow::onAddOrder);
    connect(orderActions.editBtn, &QPushButton::clicked, this, &MainWindow::onEditOrder);
    connect(orderActions.statusBtn, &QPushButton::clicked, this, &MainWindow::onChangeOrderStatus);
    connect(orderActions.receiptBtn, &QPushButton::clicked, this, &MainWindow::onExportAcceptanceReceiptPdf);
    connect(orderActions.warrantyBtn, &QPushButton::clicked, this, &MainWindow::onExportWarrantyPdf);
    connect(orderActions.scanQrBtn, &QPushButton::clicked, this, &MainWindow::onScanQr);
    connect(orderActions.exportCsvBtn, &QPushButton::clicked, this, &MainWindow::onExportOrdersCsv);

    return actionFrame;
}

QWidget* MainWindow::createSystemCornerBar() {
    auto* cornerWrap = makeOwned<QWidget>(this);
    auto* cornerLayout = makeOwned<QHBoxLayout>(cornerWrap);
    cornerLayout->setContentsMargins(0, 0, 0, 0);
    cornerLayout->setSpacing(0);

    scannerStatusLabel = makeOwned<QLabel>("Сканер: не обнаружен", cornerWrap);
    scannerStatusLabel->setStyleSheet("padding: 0 10px; font-weight: 600; color: #64748B;");

    auto* backupBtn = makeOwned<QPushButton>("Резервная копия", cornerWrap);
    backupBtn->setObjectName("cornerLeftBtn");
    auto* settingsBtn = makeOwned<QPushButton>("Настройки программы", cornerWrap);
    settingsBtn->setObjectName("cornerRightBtn");

    cornerLayout->addWidget(scannerStatusLabel);
    cornerLayout->addWidget(backupBtn);
    cornerLayout->addWidget(settingsBtn);

    connect(backupBtn, &QPushButton::clicked, this, &MainWindow::onBackupDatabase);
    connect(settingsBtn, &QPushButton::clicked, this, &MainWindow::onOpenSettings);

    return cornerWrap;
}

QWidget* MainWindow::createCurrentOrdersTab() {
    auto* tab = makeOwned<QWidget>(this);
    auto* layout = makeOwned<QVBoxLayout>(tab);
    layout->setContentsMargins(0, 6, 0, 0);
    layout->setSpacing(6);

    auto* filterLayout = makeOwned<QHBoxLayout>();
    filterLayout->setContentsMargins(10, 0, 10, 0);
    statusFilterCombo = makeOwned<QComboBox>(tab);
    statusFilterCombo->addItem("Все текущие", -1);
    statusFilterCombo->addItem("Принят", 0);
    statusFilterCombo->addItem("Диагностика", 1);
    statusFilterCombo->addItem("Ожидание запчастей", 2);
    statusFilterCombo->addItem("Завершён", 3);

    searchEdit = makeOwned<QLineEdit>(tab);
    searchEdit->setPlaceholderText("Поиск по № заказа, модели, серийному номеру, ФИО или телефону клиента...");

    statsLabel = makeOwned<QLabel>(tab);
    statsLabel->setObjectName("statsBadge");

    filterLayout->addWidget(makeOwned<QLabel>("Статус:", tab));
    filterLayout->addWidget(statusFilterCombo);
    filterLayout->addWidget(searchEdit, 1);
    filterLayout->addWidget(statsLabel);

    currentOrdersTable = makeOwned<QTableWidget>(tab);
    configureOrdersTable(currentOrdersTable);

    layout->addLayout(filterLayout);
    layout->addWidget(currentOrdersTable, 1);
    return tab;
}

QWidget* MainWindow::createArchiveOrdersTab() {
    auto* tab = makeOwned<QWidget>(this);
    auto* layout = makeOwned<QVBoxLayout>(tab);
    layout->setContentsMargins(0, 6, 0, 0);
    layout->setSpacing(6);

    auto* topRow = makeOwned<QHBoxLayout>();
    topRow->setContentsMargins(10, 0, 10, 0);
    auto* noticeLabel = makeOwned<QLabel>("Выданные заказы (редактирование заблокировано)", tab);
    noticeLabel->setObjectName("archiveNotice");

    archiveSearchEdit = makeOwned<QLineEdit>(tab);
    archiveSearchEdit->setPlaceholderText("Поиск в архиве по № заказа, модели, серийному номеру, ФИО или телефону...");

    archiveStatsLabel = makeOwned<QLabel>(tab);
    archiveStatsLabel->setObjectName("statsBadge");

    topRow->addWidget(noticeLabel);
    topRow->addWidget(archiveSearchEdit, 1);
    topRow->addWidget(archiveStatsLabel);

    archivedOrdersTable = makeOwned<QTableWidget>(tab);
    configureOrdersTable(archivedOrdersTable);

    layout->addLayout(topRow);
    layout->addWidget(archivedOrdersTable, 1);
    return tab;
}

void MainWindow::buildUi() {
    setWindowTitle("Система управления ремонтной мастерской");
    setWindowIcon(QIcon(":/app_icon.png"));
    resize(1340, 740);

    auto* central = makeOwned<QWidget>(this);
    central->setObjectName("mainCentral");
    auto* mainLayout = makeOwned<QVBoxLayout>(central);
    mainLayout->setSpacing(0);
    mainLayout->setContentsMargins(10, 10, 10, 10);

    workersTab = makeOwned<WorkersTab>(storage, this);
    clientsTab = makeOwned<ClientsTab>(storage, this);
    warehouseTab = makeOwned<WarehouseTab>(storage, this);
    accountingTab = makeOwned<AccountingTab>(storage, this);

    mainTabBar = makeOwned<QTabBar>(this);
    mainTabBar->setDrawBase(false);
    mainTabBar->setExpanding(false);
    mainTabBar->addTab("Текущие заказы");
    mainTabBar->addTab("Архив заказов");
    mainTabBar->addTab("Работники");
    mainTabBar->addTab("Клиенты");
    mainTabBar->addTab("Склад");
    mainTabBar->addTab("Бухгалтерия");

    auto* unifiedPane = makeOwned<QFrame>(this);
    unifiedPane->setObjectName("mainStackPane");
    auto* paneLayout = makeOwned<QVBoxLayout>(unifiedPane);
    paneLayout->setSpacing(0);
    paneLayout->setContentsMargins(0, 0, 0, 0);

    orderActions.divider = makeOwned<QFrame>(unifiedPane);
    orderActions.divider->setFrameShape(QFrame::HLine);
    orderActions.divider->setFrameShadow(QFrame::Sunken);

    mainStack = makeOwned<QStackedWidget>(unifiedPane);
    mainStack->addWidget(createCurrentOrdersTab());
    mainStack->addWidget(createArchiveOrdersTab());
    mainStack->addWidget(workersTab);
    mainStack->addWidget(clientsTab);
    mainStack->addWidget(warehouseTab);
    mainStack->addWidget(accountingTab);

    paneLayout->addWidget(createTopActionBar());
    paneLayout->addWidget(orderActions.divider);
    paneLayout->addWidget(mainStack, 1);

    auto* topHeaderRow = makeOwned<QHBoxLayout>();
    topHeaderRow->setSpacing(10);
    topHeaderRow->setContentsMargins(0, 0, 0, 0);
    topHeaderRow->addWidget(mainTabBar, 0, Qt::AlignBottom);
    topHeaderRow->addStretch(1);
    topHeaderRow->addWidget(createSystemCornerBar(), 0, Qt::AlignVCenter);

    mainLayout->addLayout(topHeaderRow);
    mainLayout->addSpacing(4);
    mainLayout->addWidget(unifiedPane, 1);

    setCentralWidget(central);
}

void MainWindow::setupConnections() {
    connect(mainTabBar, &QTabBar::currentChanged, mainStack, &QStackedWidget::setCurrentIndex);
    connect(mainTabBar, &QTabBar::currentChanged, this, &MainWindow::onTabChanged);
    connect(currentOrdersTable, &QTableWidget::itemSelectionChanged, this, &MainWindow::onOrderSelectionChanged);
    connect(archivedOrdersTable, &QTableWidget::itemSelectionChanged, this, &MainWindow::onOrderSelectionChanged);
    connect(currentOrdersTable, &QTableWidget::itemDoubleClicked, this, &MainWindow::onEditOrder);
    connect(archivedOrdersTable, &QTableWidget::itemDoubleClicked, this, &MainWindow::onEditOrder);
    connect(statusFilterCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &MainWindow::onFilterChanged);
    connect(searchEdit, &QLineEdit::textChanged, this, &MainWindow::onFilterChanged);
    connect(archiveSearchEdit, &QLineEdit::textChanged, this, &MainWindow::onFilterChanged);
    connect(&serialScanner, &SerialScannerService::statusChanged, this, &MainWindow::onSerialScannerStatusChanged);
    connect(&serialScanner, &SerialScannerService::codeScanned, this, &MainWindow::onSerialCodeScanned);
    connect(searchEdit, &QLineEdit::returnPressed, this, &MainWindow::onSearchReturnPressed);
    connect(archiveSearchEdit, &QLineEdit::returnPressed, this, &MainWindow::onSearchReturnPressed);
    const auto* findShortcut = makeOwned<QShortcut>(QKeySequence::Find, this);
    connect(findShortcut, &QShortcut::activated, this, [this]() {
        if (mainTabBar->currentIndex() == 0) {
            searchEdit->setFocus();
            searchEdit->selectAll();
        } else if (mainTabBar->currentIndex() == 1) {
            archiveSearchEdit->setFocus();
            archiveSearchEdit->selectAll();
        }
    });
}

void MainWindow::populateOrdersTable(QTableWidget* table, const std::vector<Order>& ordersList) const {
    table->setRowCount(static_cast<int>(ordersList.size()));
    for (int row = 0; row < static_cast<int>(ordersList.size()); ++row) {
        const Order& order = ordersList[static_cast<std::size_t>(row)];
        const Client* client = storage.findClientById(order.getClientId());
        const Master* worker = storage.findMasterById(order.getMasterId());

        QString clientText = client ? QString("%1 (%2)").arg(client->getName(), client->getPhone()) : "Неизвестен";
        QString workerText = worker ? worker->getName() : "Не назначен";
        QString modelText = order.getDevice()
            ? QString("[%1] %2").arg(formatCategoryRu(order.getDevice()->getCategory()), order.getDevice()->getModel())
            : "Н/Д";
        QString serialText = order.getDevice() ? order.getDevice()->getSerialNumber() : "Н/Д";

        auto* idItem = makeOwned<QTableWidgetItem>(QString::number(order.getId()));
        idItem->setData(Qt::UserRole, order.getId());

        table->setItem(row, 0, idItem);
        table->setItem(row, 1, makeOwned<QTableWidgetItem>(order.getDateReceived()));
        table->setItem(row, 2, makeOwned<QTableWidgetItem>(clientText));
        table->setItem(row, 3, makeOwned<QTableWidgetItem>(modelText));
        table->setItem(row, 4, makeOwned<QTableWidgetItem>(serialText));
        table->setItem(row, 5, makeOwned<QTableWidgetItem>(workerText));
        table->setItem(row, 6, makeOwned<QTableWidgetItem>(formatStatusRu(order.getStatus())));
        table->setItem(row, 7, makeOwned<QTableWidgetItem>(QString::number(order.calculateTotalCost(), 'f', 2)));
    }
    table->clearSelection();
}

void MainWindow::refreshOrdersTables() {
    int statusFilter = statusFilterCombo->currentData().toInt();
    std::vector<Order> currentList = WorkshopSearchService::filterCurrentOrders(storage, statusFilter, searchEdit->text());
    populateOrdersTable(currentOrdersTable, currentList);

    std::vector<Order> archivedList = WorkshopSearchService::filterArchivedOrders(storage, archiveSearchEdit->text());
    populateOrdersTable(archivedOrdersTable, archivedList);

    int archivedCount = storage.countArchivedOrders();
    mainTabBar->setTabText(1, QString("Архив заказов (%1)").arg(archivedCount));
    statsLabel->setText(QString("Активных заказов: %1 / %2").arg(storage.countActiveOrders()).arg(Storage::maxActiveOrdersLimit));
    archiveStatsLabel->setText(QString("В архиве: %1").arg(archivedCount));
    updateOrderActionButtonsState();
}

void MainWindow::refreshAllTabs() {
    refreshOrdersTables();
    workersTab->refreshTable();
    clientsTab->refreshTable();
    warehouseTab->refreshTable();
    accountingTab->refreshAccounting();
}

unsigned int MainWindow::getSelectedOrderId() const {
    int tabIndex = mainTabBar->currentIndex();
    if (tabIndex != 0 && tabIndex != 1) {
        return 0;
    }
    const QTableWidget* activeTable = (tabIndex == 1) ? archivedOrdersTable : currentOrdersTable;
    int currentRow = activeTable->currentRow();
    if (currentRow < 0) {
        return 0;
    }
    const QTableWidgetItem* item = activeTable->item(currentRow, 0);
    return item ? item->data(Qt::UserRole).toUInt() : 0;
}

void MainWindow::updateOrderActionButtonsState() {
    int tabIndex = mainTabBar->currentIndex();
    bool isCurrentOrders = (tabIndex == 0);
    bool isArchiveOrders = (tabIndex == 1);
    bool isOrderTab = isCurrentOrders || isArchiveOrders;
    bool hasSelectedOrder = isOrderTab && (getSelectedOrderId() > 0);

    orderActions.bar->setVisible(isOrderTab);
    orderActions.divider->setVisible(isOrderTab);

    orderActions.addBtn->setVisible(isCurrentOrders);
    orderActions.addBtn->setEnabled(isCurrentOrders);

    orderActions.editBtn->setVisible(isOrderTab);
    orderActions.editBtn->setText(isArchiveOrders ? "Просмотр архивного заказа" : "Открыть карточку заказа");
    orderActions.editBtn->setEnabled(hasSelectedOrder);

    orderActions.statusBtn->setVisible(isCurrentOrders);
    orderActions.statusBtn->setEnabled(isCurrentOrders && hasSelectedOrder);

    orderActions.receiptBtn->setVisible(isOrderTab);
    orderActions.receiptBtn->setEnabled(hasSelectedOrder);

    orderActions.warrantyBtn->setVisible(isOrderTab);
    orderActions.warrantyBtn->setEnabled(hasSelectedOrder);

    orderActions.exportCsvBtn->setVisible(isOrderTab);
    orderActions.scanQrBtn->setVisible(isOrderTab);
    orderActions.scanQrBtn->setEnabled(isOrderTab);
    orderActions.exportCsvBtn->setVisible(isOrderTab);
    orderActions.exportCsvBtn->setEnabled(isOrderTab);
}

void MainWindow::onTabChanged(int index) {
    if (index == 0 || index == 1) {
        refreshOrdersTables();
    } else if (index == 2) {
        workersTab->refreshTable();
    } else if (index == 3) {
        clientsTab->refreshTable();
    } else if (index == 4) {
        warehouseTab->refreshTable();
    } else if (index == 5) {
        accountingTab->refreshAccounting();
    }
    updateOrderActionButtonsState();
}

void MainWindow::onOrderSelectionChanged() {
    updateOrderActionButtonsState();
}

void MainWindow::onAddOrder() {
    try {
        storage.checkActiveOrdersLimit();
        OrderDialog dialog(storage, 0, this);
        if (dialog.exec() == QDialog::Accepted) {
            mainTabBar->setCurrentIndex(0);
            refreshOrdersTables();
            workersTab->refreshTable();
            clientsTab->refreshTable();
        }
    } catch (const AppException& ex) {
        QMessageBox::warning(this, "Ошибка регистрации", QString::fromStdString(ex.what()));
    }
}

void MainWindow::onEditOrder() {
    unsigned int selectedId = getSelectedOrderId();
    if (selectedId == 0) {
        return;
    }
    OrderDialog dialog(storage, selectedId, this);
    dialog.exec();
    refreshOrdersTables();
    workersTab->refreshTable();
    warehouseTab->refreshTable();
}

void MainWindow::onChangeOrderStatus() {
    if (mainTabBar->currentIndex() != 0) {
        return;
    }
    unsigned int selectedId = getSelectedOrderId();
    if (selectedId == 0) {
        return;
    }
    const Order* order = storage.findOrderById(selectedId);
    if (!order) {
        return;
    }

    QDialog dlg(this);
    dlg.setWindowTitle(QString("Изменение статуса заказа №%1").arg(selectedId));
    dlg.resize(440, 220);

    QVBoxLayout layout(&dlg);
    QFormLayout form;

    QString deviceInfo = order->getDevice() ? order->getDevice()->getModel() : "Устройство";
    auto* infoLabel = makeOwned<QLabel>(
        QString("<b>%1</b><br>Текущий статус: %2").arg(deviceInfo.toHtmlEscaped(), formatStatusRu(order->getStatus())),
        &dlg
    );
    layout.addWidget(infoLabel);

    auto* statusSelect = makeOwned<QComboBox>(&dlg);
    statusSelect->addItem("Принят", 0);
    statusSelect->addItem("Диагностика", 1);
    statusSelect->addItem("Ожидание запчастей", 2);
    statusSelect->addItem("Завершён", 3);
    statusSelect->addItem("Выдан (переместить в архив)", 4);

    if (int currentIdx = statusSelect->findData(order->getStatusCode()); currentIdx >= 0) {
        statusSelect->setCurrentIndex(currentIdx);
    }

    auto* commentEdit = makeOwned<QLineEdit>(&dlg);
    commentEdit->setPlaceholderText("Комментарий работника (необязательно)...");

    form.addRow("Новый статус:", statusSelect);
    form.addRow("Примечание:", commentEdit);
    layout.addLayout(&form);

    QHBoxLayout btnRow;
    auto* applyBtn = makeOwned<QPushButton>("Применить статус", &dlg);
    applyBtn->setObjectName("primaryBtn");
    auto* cancelBtn = makeOwned<QPushButton>("Отмена", &dlg);
    btnRow.addStretch(1);
    btnRow.addWidget(applyBtn);
    btnRow.addWidget(cancelBtn);
    layout.addLayout(&btnRow);

    connect(applyBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);

    if (dlg.exec() == QDialog::Accepted) {
        try {
            auto newStatus = static_cast<OrderStatus>(statusSelect->currentData().toInt());
            if (newStatus == OrderStatus::Issued) {
                if (auto confirm = QMessageBox::question(
                        this,
                        "Перемещение в архив",
                        QString("После перевода заказа №%1 в статус «Выдан» он будет перемещён в архив и заблокирован для редактирования.\nПродолжить?").arg(selectedId),
                        QMessageBox::Yes | QMessageBox::No
                    ); confirm != QMessageBox::Yes) {
                    return;
                }
            }
            if (!commentEdit->text().trimmed().isEmpty()) {
                storage.appendOrderNote(selectedId, commentEdit->text());
            }
            if (order->getStatus() != newStatus) {
                storage.changeOrderStatus(selectedId, newStatus);
            }
            refreshOrdersTables();
            workersTab->refreshTable();
        } catch (const AppException& ex) {
            QMessageBox::warning(this, "Ошибка смены статуса", QString::fromStdString(ex.what()));
        }
    }
}

void MainWindow::onFilterChanged() {
    refreshOrdersTables();
}

void MainWindow::onExportAcceptanceReceiptPdf() {
    unsigned int selectedId = getSelectedOrderId();
    if (selectedId == 0) {
        return;
    }
    try {
        QString html = WorkshopReportService::generateAcceptanceReceiptHtml(storage, selectedId);
        exportHtmlToPdf(
            this,
            "Сохранить приёмную квитанцию в PDF",
            QString("Заказ_%1_Квитанция_приема.pdf").arg(selectedId),
            html,
            "Приёмная квитанция (акт приёма-передачи в ремонт) успешно сохранена в файл PDF."
        );
    } catch (const AppException& ex) {
        QMessageBox::warning(this, "Ошибка экспорта", QString::fromStdString(ex.what()));
    }
}

void MainWindow::onExportWarrantyPdf() {
    unsigned int selectedId = getSelectedOrderId();
    if (selectedId == 0) {
        return;
    }
    try {
        QString html = WorkshopReportService::generateWarrantyActHtml(storage, selectedId);
        exportHtmlToPdf(
            this,
            "Сохранить расчётно-гарантийный акт в PDF",
            QString("Заказ_%1_Гарантийный_акт.pdf").arg(selectedId),
            html,
            "Расчётно-гарантийный акт выполненных работ успешно сохранён в файл PDF."
        );
    } catch (const AppException& ex) {
        QMessageBox::warning(this, "Ошибка экспорта", QString::fromStdString(ex.what()));
    }
}

void MainWindow::onBackupDatabase() {
    QString targetRoot = QFileDialog::getExistingDirectory(
        this,
        "Выберите папку для сохранения резервной копии",
        getLastSaveDirectory()
    );
    if (targetRoot.isEmpty()) {
        return;
    }
    rememberSaveDirectory(targetRoot);

    try {
        QString path = storage.backupDatabase(targetRoot);
        QMessageBox::information(this, "Резервное копирование", "Резервная копия базы данных сохранена в каталог:\n" + path);
    } catch (const AppException& ex) {
        QMessageBox::critical(this, "Ошибка резервного копирования", QString::fromStdString(ex.what()));
    }
}

void MainWindow::onOpenSettings() {
    SettingsDialog dialog(themeManager, storage, this);
    connect(&dialog, &SettingsDialog::databaseRestored, this, &MainWindow::refreshAllTabs);
    dialog.exec();
}

void MainWindow::onSearchReturnPressed() {
    const QLineEdit* activeEdit = (mainTabBar->currentIndex() == 1) ? archiveSearchEdit : searchEdit;
    const unsigned int qrOrderId = QrCodeGenerator::parseOrderIdFromQrPayload(QrCodeGenerator::normalizeScannerLayout(activeEdit->text()));
    if (qrOrderId > 0 && storage.findOrderById(qrOrderId) != nullptr) {
        OrderDialog dialog(storage, qrOrderId, this);
        dialog.exec();
        refreshOrdersTables();
        workersTab->refreshTable();
        warehouseTab->refreshTable();
    }
}

void MainWindow::onExportOrdersCsv() {
    const bool isArchive = (mainTabBar->currentIndex() == 1);
    const QString defaultFile = isArchive ? "Заказы_архив.csv" : "Заказы_текущие.csv";
    const QString fileName = QFileDialog::getSaveFileName(
        this,
        "Экспорт заказов в CSV",
        buildDefaultSavePath(defaultFile),
        "Таблицы CSV (*.csv)"
    );
    if (fileName.isEmpty()) {
        return;
    }
    rememberSaveDirectory(fileName);
    try {
        const auto orders = isArchive
            ? WorkshopSearchService::filterArchivedOrders(storage, archiveSearchEdit->text())
            : WorkshopSearchService::filterCurrentOrders(storage, statusFilterCombo->currentData().toInt(), searchEdit->text());
        CsvService::exportOrdersCsv(storage, orders, fileName);
        QMessageBox::information(this, "Экспорт завершён", "Список заказов успешно сохранён в файл CSV.");
    } catch (const AppException& ex) {
        QMessageBox::warning(this, "Ошибка экспорта", QString::fromStdString(ex.what()));
    }
}

void MainWindow::onScanQr() {
    QrScannerDialog scanner(storage, &serialScanner, this);
    if (scanner.exec() == QDialog::Accepted) {
        const unsigned int orderId = scanner.getFoundOrderId();
        if (orderId > 0 && storage.findOrderById(orderId) != nullptr) {
            OrderDialog dialog(storage, orderId, this);
            dialog.exec();
            refreshOrdersTables();
            workersTab->refreshTable();
            warehouseTab->refreshTable();
        }
    }
}

void MainWindow::onSerialScannerStatusChanged(bool isConnected, const QString& statusText) {
    if (scannerStatusLabel == nullptr) {
        return;
    }
    scannerStatusLabel->setStyleSheet(
        isConnected
            ? "padding: 0 10px; font-weight: bold; color: #059669;"
            : "padding: 0 10px; font-weight: 600; color: #64748B;"
    );
    scannerStatusLabel->setText(statusText);
}

void MainWindow::onSerialCodeScanned(const QString& payload) {
    if (isActiveWindow()) {
        const unsigned int qrOrderId = QrCodeGenerator::parseOrderIdFromQrPayload(payload);
        if (qrOrderId > 0 && storage.findOrderById(qrOrderId) != nullptr) {
            OrderDialog dialog(storage, qrOrderId, this);
            dialog.exec();
            refreshOrdersTables();
            workersTab->refreshTable();
            warehouseTab->refreshTable();
        }
    }
}
