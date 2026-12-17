#include "../headers/WarehouseTab.h"
#include "../headers/UiHelpers.h"
#include "../../Headers/WorkshopSearchService.h"
#include "../../Headers/InputValidator.h"
#include "../../Headers/CsvService.h"
#include "../../Exeptions/AppException.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QHeaderView>
#include <QMessageBox>
#include <QDialog>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QFrame>
#include <QFileDialog>
#include <QColor>
#include <QLabel>

WarehouseTab::WarehouseTab(Storage& storageRef, QWidget* parent)
    : QWidget(parent), storage(storageRef) {
    buildUi();
    refreshTable();
}

void WarehouseTab::buildUi() {
    auto* mainLayout = makeOwned<QVBoxLayout>(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    auto* actionBar = makeOwned<QWidget>(this);
    auto* barLayout = makeOwned<QHBoxLayout>(actionBar);
    barLayout->setContentsMargins(10, 8, 10, 8);
    barLayout->setSpacing(8);

    auto* addPartBtn = makeOwned<QPushButton>("Добавить позицию", actionBar);
    addPartBtn->setObjectName("primaryBtn");
    restockBtn = makeOwned<QPushButton>("Пополнить остаток", actionBar);
    removeBtn = makeOwned<QPushButton>("Удалить позицию", actionBar);
    removeBtn->setObjectName("dangerBtn");

    auto* sep = makeOwned<QFrame>(actionBar);
    sep->setFrameShape(QFrame::VLine);
    sep->setFrameShadow(QFrame::Sunken);

    auto* importCsvBtn = makeOwned<QPushButton>("Импорт CSV...", actionBar);
    auto* exportCsvBtn = makeOwned<QPushButton>("Экспорт CSV...", actionBar);

    barLayout->addWidget(addPartBtn);
    barLayout->addWidget(restockBtn);
    barLayout->addWidget(removeBtn);
    barLayout->addStretch(1);
    barLayout->addWidget(sep);
    barLayout->addWidget(importCsvBtn);
    barLayout->addWidget(exportCsvBtn);

    auto* divider = makeOwned<QFrame>(this);
    divider->setFrameShape(QFrame::HLine);
    divider->setFrameShadow(QFrame::Sunken);

    auto* contentLayout = makeOwned<QVBoxLayout>();
    contentLayout->setContentsMargins(0, 6, 0, 0);
    contentLayout->setSpacing(6);

    auto* filterRow = makeOwned<QHBoxLayout>();
    filterRow->setContentsMargins(10, 0, 10, 0);
    searchEdit = makeOwned<QLineEdit>(this);
    searchEdit->setPlaceholderText("Поиск комплектующих по артикулу (SKU) или наименованию...");
    lowStockOnlyCheck = makeOwned<QCheckBox>("Только низкий остаток (≤ 2)", this);
    filterRow->addWidget(searchEdit, 1);
    filterRow->addWidget(lowStockOnlyCheck);

    partsTable = makeOwned<QTableWidget>(this);
    partsTable->setColumnCount(5);
    partsTable->setHorizontalHeaderLabels({"ID", "Артикул (SKU)", "Наименование", "Остаток (шт.)", "Цена (BYN)"});
    partsTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    partsTable->verticalHeader()->setVisible(false);
    partsTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    partsTable->setAlternatingRowColors(true);
    partsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    partsTable->setSelectionMode(QAbstractItemView::SingleSelection);
    partsTable->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);

    contentLayout->addLayout(filterRow);
    contentLayout->addWidget(partsTable, 1);

    mainLayout->addWidget(actionBar);
    mainLayout->addWidget(divider);
    mainLayout->addLayout(contentLayout, 1);

    connect(searchEdit, &QLineEdit::textChanged, this, &WarehouseTab::onSearchChanged);
    connect(lowStockOnlyCheck, &QCheckBox::toggled, this, [this](bool) { refreshTable(); });
    connect(partsTable, &QTableWidget::itemSelectionChanged, this, [this]() { updateSelectionButtons(); });
    connect(partsTable, &QTableWidget::cellChanged, this, &WarehouseTab::onPartCellChanged);
    connect(addPartBtn, &QPushButton::clicked, this, &WarehouseTab::onAddPart);
    connect(restockBtn, &QPushButton::clicked, this, &WarehouseTab::onRestockSelected);
    connect(removeBtn, &QPushButton::clicked, this, &WarehouseTab::onRemoveSelected);
    connect(importCsvBtn, &QPushButton::clicked, this, &WarehouseTab::onImportCsv);
    connect(exportCsvBtn, &QPushButton::clicked, this, &WarehouseTab::onExportCsv);
}

void WarehouseTab::updateSelectionButtons() {
    const bool hasSelection = (getSelectedPartId() > 0);
    restockBtn->setEnabled(hasSelection);
    removeBtn->setEnabled(hasSelection);
}

unsigned int WarehouseTab::getSelectedPartId() const {
    const int row = partsTable->currentRow();
    if (row < 0) {
        return 0;
    }
    const QTableWidgetItem* item = partsTable->item(row, 0);
    return item ? item->data(Qt::UserRole).toUInt() : 0;
}

void WarehouseTab::refreshTable() {
    populatingTable = true;
    std::vector<SparePart> list = WorkshopSearchService::searchParts(storage, searchEdit->text());
    if (lowStockOnlyCheck->isChecked()) {
        std::vector<SparePart> filtered;
        for (const auto& p : list) {
            if (p.getQuantity() <= 2) {
                filtered.push_back(p);
            }
        }
        list = std::move(filtered);
    }

    const bool isNight = palette().window().color().lightness() < 128;
    const QColor zeroBg = isNight ? QColor("#4A1D24") : QColor("#FEE2E2");
    const QColor lowBg = isNight ? QColor("#423315") : QColor("#FEF3C7");

    partsTable->setRowCount(static_cast<int>(list.size()));
    for (int row = 0; row < static_cast<int>(list.size()); ++row) {
        const SparePart& p = list[static_cast<std::size_t>(row)];
        auto* idItem = makeOwned<QTableWidgetItem>(QString::number(p.getId()));
        idItem->setData(Qt::UserRole, p.getId());
        idItem->setFlags(idItem->flags() & ~Qt::ItemIsEditable);

        auto* skuItem = makeOwned<QTableWidgetItem>(p.getSku());
        skuItem->setFlags(skuItem->flags() & ~Qt::ItemIsEditable);

        auto* nameItem = makeOwned<QTableWidgetItem>(p.getName());
        auto* qtyItem = makeOwned<QTableWidgetItem>(QString::number(p.getQuantity()));
        auto* priceItem = makeOwned<QTableWidgetItem>(QString::number(p.getPrice(), 'f', 2));

        partsTable->setItem(row, 0, idItem);
        partsTable->setItem(row, 1, skuItem);
        partsTable->setItem(row, 2, nameItem);
        partsTable->setItem(row, 3, qtyItem);
        partsTable->setItem(row, 4, priceItem);

        if (p.getQuantity() == 0 || p.getQuantity() <= 2) {
            const QColor tint = (p.getQuantity() == 0) ? zeroBg : lowBg;
            for (int col = 0; col < 5; ++col) {
                partsTable->item(row, col)->setBackground(tint);
            }
        }
    }
    partsTable->clearSelection();
    populatingTable = false;
    updateSelectionButtons();
}

void WarehouseTab::onSearchChanged(const QString&) {
    refreshTable();
}

void WarehouseTab::onAddPart() {
    QDialog dlg(this);
    dlg.setWindowTitle("Оприходование новой номенклатуры");
    dlg.setMinimumWidth(420);

    QVBoxLayout layout(&dlg);
    QFormLayout form;

    auto* skuEdit = makeOwned<QLineEdit>(&dlg);
    skuEdit->setPlaceholderText("Артикул (напр. CAP-100UF)");
    InputValidator::setupSkuValidator(skuEdit);

    auto* nameEdit = makeOwned<QLineEdit>(&dlg);
    nameEdit->setPlaceholderText("Наименование детали");

    auto* qtySpin = makeOwned<QSpinBox>(&dlg);
    qtySpin->setRange(0, 10000);

    auto* priceSpin = makeOwned<QDoubleSpinBox>(&dlg);
    priceSpin->setRange(0.01, 5000.0);
    priceSpin->setDecimals(2);
    priceSpin->setSuffix(" BYN");

    form.addRow("Артикул (SKU) *:", skuEdit);
    form.addRow("Наименование *:", nameEdit);
    form.addRow("Начальный остаток:", qtySpin);
    form.addRow("Цена *:", priceSpin);
    layout.addLayout(&form);

    QHBoxLayout btnRow;
    auto* saveBtn = makeOwned<QPushButton>("Добавить", &dlg);
    saveBtn->setObjectName("primaryBtn");
    auto* cancelBtn = makeOwned<QPushButton>("Отмена", &dlg);
    btnRow.addStretch(1);
    btnRow.addWidget(saveBtn);
    btnRow.addWidget(cancelBtn);
    layout.addLayout(&btnRow);

    connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    connect(saveBtn, &QPushButton::clicked, &dlg, [this, &dlg, skuEdit, nameEdit, qtySpin, priceSpin]() {
        try {
            storage.addPart(skuEdit->text(), nameEdit->text(), qtySpin->value(), priceSpin->value());
            dlg.accept();
        } catch (const AppException& ex) {
            QMessageBox::warning(&dlg, "Ошибка склада", QString::fromStdString(ex.what()));
        }
    });

    if (dlg.exec() == QDialog::Accepted) {
        refreshTable();
    }
}

void WarehouseTab::onRestockSelected() {
    const unsigned int partId = getSelectedPartId();
    if (partId == 0) {
        return;
    }

    QDialog dlg(this);
    dlg.setWindowTitle("Пополнение остатка");
    dlg.setMinimumWidth(340);

    QVBoxLayout layout(&dlg);
    QFormLayout form;
    auto* restockSpin = makeOwned<QSpinBox>(&dlg);
    restockSpin->setRange(1, 10000);
    restockSpin->setValue(1);
    form.addRow("Добавить количество:", restockSpin);
    layout.addLayout(&form);

    QHBoxLayout btnRow;
    auto* applyBtn = makeOwned<QPushButton>("Пополнить", &dlg);
    applyBtn->setObjectName("primaryBtn");
    auto* cancelBtn = makeOwned<QPushButton>("Отмена", &dlg);
    btnRow.addStretch(1);
    btnRow.addWidget(applyBtn);
    btnRow.addWidget(cancelBtn);
    layout.addLayout(&btnRow);

    connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    connect(applyBtn, &QPushButton::clicked, &dlg, &QDialog::accept);

    if (dlg.exec() == QDialog::Accepted) {
        try {
            storage.restockPart(partId, restockSpin->value());
            refreshTable();
        } catch (const AppException& ex) {
            QMessageBox::warning(this, "Ошибка пополнения", QString::fromStdString(ex.what()));
        }
    }
}

void WarehouseTab::onRemoveSelected() {
    const unsigned int partId = getSelectedPartId();
    if (partId == 0) {
        return;
    }
    if (auto reply = QMessageBox::question(
            this,
            "Подтверждение удаления",
            "Удалить выбранную позицию со склада?",
            QMessageBox::Yes | QMessageBox::No
        ); reply != QMessageBox::Yes) {
        return;
    }
    try {
        storage.removePart(partId);
        refreshTable();
    } catch (const AppException& ex) {
        QMessageBox::warning(this, "Невозможно удалить позицию", QString::fromStdString(ex.what()));
    }
}

void WarehouseTab::onPartCellChanged(int row, int) {
    if (populatingTable || row < 0) {
        return;
    }
    const QTableWidgetItem* idItem = partsTable->item(row, 0);
    const QTableWidgetItem* nameItem = partsTable->item(row, 2);
    const QTableWidgetItem* qtyItem = partsTable->item(row, 3);
    const QTableWidgetItem* priceItem = partsTable->item(row, 4);
    if (!idItem || !nameItem || !qtyItem || !priceItem) {
        return;
    }

    const unsigned int partId = idItem->data(Qt::UserRole).toUInt();
    bool okQty = false;
    bool okPrice = false;
    const int qtyVal = qtyItem->text().toInt(&okQty);
    const double priceVal = priceItem->text().replace(',', '.').toDouble(&okPrice);
    if (!okQty || !okPrice) {
        QMessageBox::warning(this, "Ошибка ввода", "Введите корректные числовые значения для остатка и цены.");
        refreshTable();
        return;
    }
    try {
        storage.updatePartDetails(partId, nameItem->text(), qtyVal, priceVal);
        refreshTable();
    } catch (const AppException& ex) {
        QMessageBox::warning(this, "Ошибка сохранения", QString::fromStdString(ex.what()));
        refreshTable();
    }
}

void WarehouseTab::onExportCsv() {
    const QString defaultPath = buildDefaultSavePath("Склад_запчасти.csv");
    const QString fileName = QFileDialog::getSaveFileName(
        this,
        "Экспорт склада в CSV",
        defaultPath,
        "Таблицы CSV (*.csv)"
    );
    if (fileName.isEmpty()) {
        return;
    }
    rememberSaveDirectory(fileName);
    try {
        CsvService::exportPartsCsv(storage, fileName);
        QMessageBox::information(this, "Экспорт завершён", "Номенклатура склада сохранена в файл CSV.");
    } catch (const AppException& ex) {
        QMessageBox::warning(this, "Ошибка экспорта", QString::fromStdString(ex.what()));
    }
}

void WarehouseTab::onImportCsv() {
    const QString fileName = QFileDialog::getOpenFileName(
        this,
        "Импорт номенклатуры склада из CSV",
        getLastSaveDirectory(),
        "Таблицы CSV (*.csv)"
    );
    if (fileName.isEmpty()) {
        return;
    }
    rememberSaveDirectory(fileName);
    try {
        const PartImportResult res = CsvService::importPartsCsv(storage, fileName);
        refreshTable();
        QMessageBox::information(
            this,
            "Импорт завершён",
            QString("Добавлено: %1\nОбновлено: %2\nПропущено: %3").arg(res.added).arg(res.updated).arg(res.skipped)
        );
    } catch (const AppException& ex) {
        QMessageBox::warning(this, "Ошибка импорта", QString::fromStdString(ex.what()));
    }
}
