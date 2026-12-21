#ifndef WAREHOUSETAB_H
#define WAREHOUSETAB_H

#include "../../Headers/Storage.h"
#include <QWidget>
#include <QTableWidget>
#include <QLineEdit>
#include <QCheckBox>
#include <QPushButton>

class WarehouseTab : public QWidget {
    Q_OBJECT

private:
    Storage& storage;
    bool populatingTable = false;

    QLineEdit* searchEdit;
    QCheckBox* lowStockOnlyCheck;
    QTableWidget* partsTable;
    QPushButton* restockBtn;
    QPushButton* removeBtn;
    QPushButton* qrBtn;

    void buildUi();
    void updateSelectionButtons();
    unsigned int getSelectedPartId() const;

private slots:
    void onSearchChanged(const QString& text);
    void onAddPart();
    void onRestockSelected();
    void onRemoveSelected();
    void onPartCellChanged(int row, int column);
    void onShowPartQr();
    void onScanPartQr();
    void onExportCsv();
    void onImportCsv();

public:
    explicit WarehouseTab(Storage& storageRef, QWidget* parent = nullptr);
    ~WarehouseTab() override = default;

    void refreshTable();
};

#endif
