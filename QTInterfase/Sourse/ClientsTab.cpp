#include "../headers/ClientsTab.h"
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
#include <QFrame>
#include <QPushButton>

ClientsTab::ClientsTab(Storage& storageRef, QWidget* parent)
    : QWidget(parent), storage(storageRef) {
    buildUi();
    refreshTable();
}

unsigned int ClientsTab::getLastAddedClientId() const {
    return lastAddedClientId;
}

void ClientsTab::buildUi() {
    auto shell = buildStandardTabShell(
        this,
        "Поиск клиента по ФИО или номеру телефона...",
        {"ID", "ФИО клиента", "Телефон", "Примечание"},
        QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed
    );
    searchEdit = shell.searchEdit;
    clientsTable = shell.table;

    auto* addBtn = makeOwned<QPushButton>("Добавить клиента", this);
    addBtn->setObjectName("primaryBtn");
    shell.actionBarLayout->addWidget(addBtn);
    shell.actionBarLayout->addStretch(1);

    connect(searchEdit, &QLineEdit::textChanged, this, &ClientsTab::onSearchChanged);
    connect(clientsTable, &QTableWidget::cellChanged, this, &ClientsTab::onClientCellChanged);
    connect(addBtn, &QPushButton::clicked, this, &ClientsTab::onAddClient);
}

void ClientsTab::refreshTable() {
    populatingTable = true;
    std::vector<Client> list = WorkshopSearchService::searchClients(storage, searchEdit->text());
    clientsTable->setRowCount(static_cast<int>(list.size()));
    for (int row = 0; row < static_cast<int>(list.size()); ++row) {
        const Client& c = list[static_cast<std::size_t>(row)];

        auto* idItem = makeOwned<QTableWidgetItem>(QString::number(c.getId()));
        idItem->setData(Qt::UserRole, c.getId());
        idItem->setFlags(idItem->flags() & ~Qt::ItemIsEditable);

        auto* nameItem = makeOwned<QTableWidgetItem>(c.getName());
        auto* phoneItem = makeOwned<QTableWidgetItem>(c.getPhone());
        auto* noteItem = makeOwned<QTableWidgetItem>(c.getNote());

        clientsTable->setItem(row, 0, idItem);
        clientsTable->setItem(row, 1, nameItem);
        clientsTable->setItem(row, 2, phoneItem);
        clientsTable->setItem(row, 3, noteItem);
    }
    populatingTable = false;
}

void ClientsTab::onSearchChanged(const QString&) {
    refreshTable();
}

void ClientsTab::onClientCellChanged(int row, int) {
    if (populatingTable || row < 0) {
        return;
    }
    const QTableWidgetItem* idItem = clientsTable->item(row, 0);
    const QTableWidgetItem* nameItem = clientsTable->item(row, 1);
    const QTableWidgetItem* phoneItem = clientsTable->item(row, 2);
    const QTableWidgetItem* noteItem = clientsTable->item(row, 3);
    if (!idItem || !nameItem || !phoneItem || !noteItem) {
        return;
    }

    const auto clientId = idItem->data(Qt::UserRole).toUInt();
    try {
        storage.updateClientDetails(clientId, nameItem->text(), phoneItem->text(), noteItem->text());
        refreshTable();
    } catch (const AppException& ex) {
        QMessageBox::warning(this, "Ошибка редактирования", QString::fromStdString(ex.what()));
        refreshTable();
    }
}

void ClientsTab::onAddClient() {
    QDialog dlg(this);
    dlg.setWindowTitle("Регистрация нового клиента");
    dlg.setMinimumWidth(420);

    QVBoxLayout layout(&dlg);
    QFormLayout form;

    auto* nameEdit = makeOwned<QLineEdit>(&dlg);
    nameEdit->setPlaceholderText("ФИО заказчика");

    auto* phoneEdit = makeOwned<QLineEdit>(&dlg);
    InputValidator::setupPhoneMask(phoneEdit);

    auto* noteEdit = makeOwned<QLineEdit>(&dlg);
    noteEdit->setPlaceholderText("Примечание (необязательно)");

    form.addRow("ФИО заказчика *:", nameEdit);
    form.addRow("Телефон *:", phoneEdit);
    form.addRow("Примечание:", noteEdit);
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
    connect(saveBtn, &QPushButton::clicked, &dlg, [this, &dlg, nameEdit, phoneEdit, noteEdit]() {
        try {
            const Client& created = storage.addClient(nameEdit->text(), phoneEdit->text(), noteEdit->text());
            lastAddedClientId = created.getId();
            dlg.accept();
        } catch (const AppException& ex) {
            QMessageBox::warning(&dlg, "Ошибка регистрации клиента", QString::fromStdString(ex.what()));
        }
    });

    if (dlg.exec() == QDialog::Accepted) {
        refreshTable();
    }
}
