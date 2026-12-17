#include "../headers/WorkersTab.h"
#include "../headers/UiHelpers.h"
#include "../../Headers/WorkshopSearchService.h"
#include "../../Headers/InputValidator.h"
#include "../../Exeptions/AppException.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QHeaderView>
#include <QMessageBox>
#include <QDialog>
#include <QComboBox>
#include <QFrame>

WorkersTab::WorkersTab(Storage& storageRef, QWidget* parent)
    : QWidget(parent), storage(storageRef) {
    buildUi();
    refreshTable();
}

QString WorkersTab::formatSpecRu(const QString& spec) {
    if (spec == "Computer") {
        return "Компьютерная техника";
    }
    if (spec == "Household") {
        return "Бытовая техника";
    }
    if (spec == "Electronics") {
        return "Радиоэлектроника";
    }
    return spec;
}

QString WorkersTab::parseSpecFromLabel(const QString& label) {
    QString trimmed = label.trimmed();
    if (trimmed.compare("Компьютерная техника", Qt::CaseInsensitive) == 0 || trimmed.compare("Computer", Qt::CaseInsensitive) == 0) {
        return "Computer";
    }
    if (trimmed.compare("Бытовая техника", Qt::CaseInsensitive) == 0 || trimmed.compare("Household", Qt::CaseInsensitive) == 0) {
        return "Household";
    }
    if (trimmed.compare("Радиоэлектроника", Qt::CaseInsensitive) == 0 || trimmed.compare("Electronics", Qt::CaseInsensitive) == 0) {
        return "Electronics";
    }
    return trimmed;
}

void WorkersTab::buildUi() {
    auto* mainLayout = makeOwned<QVBoxLayout>(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    auto* actionBar = makeOwned<QWidget>(this);
    auto* barLayout = makeOwned<QHBoxLayout>(actionBar);
    barLayout->setContentsMargins(10, 8, 10, 8);
    barLayout->setSpacing(8);

    auto* addBtn = makeOwned<QPushButton>("Добавить работника", actionBar);
    addBtn->setObjectName("primaryBtn");
    removeBtn = makeOwned<QPushButton>("Удалить выбранного", actionBar);
    removeBtn->setObjectName("dangerBtn");

    barLayout->addWidget(addBtn);
    barLayout->addWidget(removeBtn);
    barLayout->addStretch(1);

    auto* divider = makeOwned<QFrame>(this);
    divider->setFrameShape(QFrame::HLine);
    divider->setFrameShadow(QFrame::Sunken);

    auto* contentLayout = makeOwned<QVBoxLayout>();
    contentLayout->setContentsMargins(0, 6, 0, 0);
    contentLayout->setSpacing(6);

    auto* filterRow = makeOwned<QHBoxLayout>();
    filterRow->setContentsMargins(10, 0, 10, 0);
    searchEdit = makeOwned<QLineEdit>(this);
    searchEdit->setPlaceholderText("Поиск работника по ФИО, телефону или профилю...");
    filterRow->addWidget(searchEdit, 1);

    workersTable = makeOwned<QTableWidget>(this);
    workersTable->setColumnCount(5);
    workersTable->setHorizontalHeaderLabels({"ID", "ФИО работника", "Телефон", "Профиль", "Активных заказов"});
    workersTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    workersTable->verticalHeader()->setVisible(false);
    workersTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    workersTable->setAlternatingRowColors(true);
    workersTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    workersTable->setSelectionMode(QAbstractItemView::SingleSelection);
    workersTable->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);

    contentLayout->addLayout(filterRow);
    contentLayout->addWidget(workersTable, 1);

    mainLayout->addWidget(actionBar);
    mainLayout->addWidget(divider);
    mainLayout->addLayout(contentLayout, 1);

    connect(searchEdit, &QLineEdit::textChanged, this, &WorkersTab::onSearchChanged);
    connect(workersTable, &QTableWidget::itemSelectionChanged, this, [this]() { updateSelectionButtons(); });
    connect(workersTable, &QTableWidget::cellChanged, this, &WorkersTab::onWorkerCellChanged);
    connect(addBtn, &QPushButton::clicked, this, &WorkersTab::onAddWorker);
    connect(removeBtn, &QPushButton::clicked, this, &WorkersTab::onRemoveWorker);
}

void WorkersTab::updateSelectionButtons() {
    removeBtn->setEnabled(getSelectedWorkerId() > 0);
}

void WorkersTab::refreshTable() {
    populatingTable = true;
    std::vector<Master> list = WorkshopSearchService::searchMasters(storage, searchEdit->text());
    workersTable->setRowCount(static_cast<int>(list.size()));
    for (int row = 0; row < static_cast<int>(list.size()); ++row) {
        const Master& m = list[static_cast<std::size_t>(row)];

        auto* idItem = makeOwned<QTableWidgetItem>(QString::number(m.getId()));
        idItem->setData(Qt::UserRole, m.getId());
        idItem->setFlags(idItem->flags() & ~Qt::ItemIsEditable);

        auto* nameItem = makeOwned<QTableWidgetItem>(m.getName());
        auto* phoneItem = makeOwned<QTableWidgetItem>(m.getPhone());
        auto* specItem = makeOwned<QTableWidgetItem>(formatSpecRu(m.getSpecialization()));

        auto* activeItem = makeOwned<QTableWidgetItem>(QString("%1 / %2").arg(m.getActiveOrdersCount()).arg(Master::maxOrdersPerMaster));
        activeItem->setFlags(activeItem->flags() & ~Qt::ItemIsEditable);

        workersTable->setItem(row, 0, idItem);
        workersTable->setItem(row, 1, nameItem);
        workersTable->setItem(row, 2, phoneItem);
        workersTable->setItem(row, 3, specItem);
        workersTable->setItem(row, 4, activeItem);
    }
    workersTable->clearSelection();
    populatingTable = false;
    updateSelectionButtons();
}

unsigned int WorkersTab::getSelectedWorkerId() const {
    int row = workersTable->currentRow();
    if (row < 0) {
        return 0;
    }
    const QTableWidgetItem* item = workersTable->item(row, 0);
    return item ? item->data(Qt::UserRole).toUInt() : 0;
}

void WorkersTab::onSearchChanged(const QString&) {
    refreshTable();
}

void WorkersTab::onAddWorker() {
    QDialog dlg(this);
    dlg.setWindowTitle("Приём нового работника");
    dlg.setMinimumWidth(420);

    QVBoxLayout layout(&dlg);
    QFormLayout form;

    auto* nameEdit = makeOwned<QLineEdit>(&dlg);
    nameEdit->setPlaceholderText("ФИО работника");

    auto* phoneEdit = makeOwned<QLineEdit>(&dlg);
    InputValidator::setupPhoneMask(phoneEdit);

    auto* specCombo = makeOwned<QComboBox>(&dlg);
    specCombo->addItem("Компьютерная техника", "Computer");
    specCombo->addItem("Бытовая техника", "Household");
    specCombo->addItem("Радиоэлектроника", "Electronics");

    form.addRow("ФИО работника *:", nameEdit);
    form.addRow("Телефон *:", phoneEdit);
    form.addRow("Профиль *:", specCombo);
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
    connect(saveBtn, &QPushButton::clicked, &dlg, [this, &dlg, nameEdit, phoneEdit, specCombo]() {
        try {
            storage.addMaster(nameEdit->text(), phoneEdit->text(), specCombo->currentData().toString());
            dlg.accept();
        } catch (const AppException& ex) {
            QMessageBox::warning(&dlg, "Ошибка добавления работника", QString::fromStdString(ex.what()));
        }
    });

    if (dlg.exec() == QDialog::Accepted) {
        refreshTable();
    }
}

void WorkersTab::onWorkerCellChanged(int row, int) {
    if (populatingTable || row < 0) {
        return;
    }
    const QTableWidgetItem* idItem = workersTable->item(row, 0);
    const QTableWidgetItem* nameItem = workersTable->item(row, 1);
    const QTableWidgetItem* phoneItem = workersTable->item(row, 2);
    const QTableWidgetItem* specItem = workersTable->item(row, 3);
    if (!idItem || !nameItem || !phoneItem || !specItem) {
        return;
    }

    const auto workerId = idItem->data(Qt::UserRole).toUInt();
    try {
        const auto parsedSpec = parseSpecFromLabel(specItem->text());
        storage.updateMasterDetails(workerId, nameItem->text(), phoneItem->text(), parsedSpec);
        refreshTable();
    } catch (const AppException& ex) {
        QMessageBox::warning(this, "Ошибка редактирования", QString::fromStdString(ex.what()));
        refreshTable();
    }
}

void WorkersTab::onRemoveWorker() {
    unsigned int selectedId = getSelectedWorkerId();
    if (selectedId == 0) {
        return;
    }
    const Master* m = storage.findMasterById(selectedId);
    if (!m) {
        return;
    }
    if (auto reply = QMessageBox::question(
            this,
            "Подтверждение удаления",
            QString("Удалить работника «%1» из штата мастерской?").arg(m->getName()),
            QMessageBox::Yes | QMessageBox::No
        ); reply != QMessageBox::Yes) {
        return;
    }
    try {
        storage.removeMaster(selectedId);
        refreshTable();
    } catch (const AppException& ex) {
        QMessageBox::warning(this, "Невозможно удалить работника", QString::fromStdString(ex.what()));
    }
}
