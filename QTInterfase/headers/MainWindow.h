#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include "../../Headers/Storage.h"
#include "../../Headers/SerialScannerService.h"
#include "ThemeManager.h"
#include "WorkersTab.h"
#include "ClientsTab.h"
#include "WarehouseTab.h"
#include "AccountingTab.h"
#include <QMainWindow>
#include <QTabBar>
#include <QStackedWidget>
#include <QTableWidget>
#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QFrame>
#include <vector>

struct OrderActionWidgets {
    QWidget* bar = nullptr;
    QFrame* divider = nullptr;
    QPushButton* addBtn = nullptr;
    QPushButton* editBtn = nullptr;
    QPushButton* statusBtn = nullptr;
    QPushButton* receiptBtn = nullptr;
    QPushButton* warrantyBtn = nullptr;
    QPushButton* scanQrBtn = nullptr;
    QPushButton* exportCsvBtn = nullptr;
};

class MainWindow : public QMainWindow {
    Q_OBJECT

private:
    Storage storage;
    ThemeManager& themeManager;
    SerialScannerService serialScanner;

    QTabBar* mainTabBar;
    QStackedWidget* mainStack;
    QTableWidget* currentOrdersTable;
    QTableWidget* archivedOrdersTable;
    WorkersTab* workersTab;
    ClientsTab* clientsTab;
    WarehouseTab* warehouseTab;
    AccountingTab* accountingTab;

    QComboBox* statusFilterCombo;
    QLineEdit* searchEdit;
    QLineEdit* archiveSearchEdit;
    QLabel* statsLabel;
    QLabel* archiveStatsLabel;
    QLabel* scannerStatusLabel;
    OrderActionWidgets orderActions;

    void buildUi();
    QWidget* createTopActionBar();
    QWidget* createSystemCornerBar();
    QWidget* createCurrentOrdersTab();
    QWidget* createArchiveOrdersTab();
    void configureOrdersTable(QTableWidget* table) const;
    void populateOrdersTable(QTableWidget* table, const std::vector<Order>& ordersList) const;
    void setupConnections();
    void refreshOrdersTables();
    void refreshAllTabs();
    void updateOrderActionButtonsState();
    unsigned int getSelectedOrderId() const;
    void exportHtmlToPdf(const QString& dialogTitle, const QString& defaultFileName, const QString& htmlContent, const QString& successMessage);
    static QString formatStatusRu(OrderStatus status);
    static QString formatCategoryRu(const QString& category);

private slots:
    void onTabChanged(int index);
    void onOrderSelectionChanged();
    void onAddOrder();
    void onEditOrder();
    void onChangeOrderStatus();
    void onFilterChanged();
    void onSearchReturnPressed();
    void onScanQr();
    void onSerialScannerStatusChanged(bool isConnected, const QString& statusText);
    void onSerialCodeScanned(const QString& payload);
    void onExportOrdersCsv();
    void onExportAcceptanceReceiptPdf();
    void onExportWarrantyPdf();
    void onBackupDatabase();
    void onOpenSettings();

public:
    explicit MainWindow(ThemeManager& themeRef, QWidget* parent = nullptr);
    ~MainWindow() override = default;
};

#endif
