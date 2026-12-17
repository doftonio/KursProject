#include "../headers/QrPreviewDialog.h"
#include "../headers/UiHelpers.h"
#include "../../Headers/QrCodeGenerator.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QPixmap>
#include <QGuiApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QMessageBox>

QrPreviewDialog::QrPreviewDialog(const Order& order, QWidget* parent)
    : QDialog(parent),
      orderId(order.getId()),
      payload(QrCodeGenerator::buildOrderQrPayload(order)),
      qrImage(QrCodeGenerator::renderImage(payload, 8, 3)) {
    setWindowTitle(QString("QR-код заказа №%1").arg(orderId));
    setMinimumWidth(360);

    auto* layout = makeOwned<QVBoxLayout>(this);
    layout->setSpacing(10);

    auto* imageLabel = makeOwned<QLabel>(this);
    imageLabel->setAlignment(Qt::AlignCenter);
    imageLabel->setPixmap(QPixmap::fromImage(qrImage));
    imageLabel->setStyleSheet("background-color: #FFFFFF; border: 1px solid #CBD5E1; border-radius: 6px; padding: 8px;");
    layout->addWidget(imageLabel, 0, Qt::AlignCenter);

    auto* hint = makeOwned<QLabel>("Код для сканирования или быстрого поиска в строке фильтра (Ctrl+F):", this);
    hint->setWordWrap(true);
    layout->addWidget(hint);

    auto* payloadEdit = makeOwned<QLineEdit>(payload, this);
    payloadEdit->setReadOnly(true);
    layout->addWidget(payloadEdit);

    auto* btnRow = makeOwned<QHBoxLayout>();
    auto* copyBtn = makeOwned<QPushButton>("Копировать код", this);
    auto* saveBtn = makeOwned<QPushButton>("Сохранить PNG...", this);
    auto* closeBtn = makeOwned<QPushButton>("Закрыть", this);
    closeBtn->setObjectName("primaryBtn");

    btnRow->addWidget(copyBtn);
    btnRow->addWidget(saveBtn);
    btnRow->addStretch(1);
    btnRow->addWidget(closeBtn);
    layout->addLayout(btnRow);

    connect(copyBtn, &QPushButton::clicked, this, &QrPreviewDialog::onCopyPayload);
    connect(saveBtn, &QPushButton::clicked, this, &QrPreviewDialog::onSavePng);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
}

void QrPreviewDialog::onCopyPayload() {
    if (QClipboard* cb = QGuiApplication::clipboard(); cb != nullptr) {
        cb->setText(payload);
    }
    QMessageBox::information(this, "Скопировано", "Строка QR-кода скопирована в буфер обмена.");
}

void QrPreviewDialog::onSavePng() {
    const QString defaultPath = buildDefaultSavePath(QString("Заказ_%1_QR.png").arg(orderId));
    const QString fileName = QFileDialog::getSaveFileName(
        this,
        "Сохранить QR-код заказа",
        defaultPath,
        "Изображения PNG (*.png)"
    );
    if (fileName.isEmpty()) {
        return;
    }
    rememberSaveDirectory(fileName);
    if (qrImage.save(fileName, "PNG")) {
        QMessageBox::information(this, "Сохранено", "QR-код успешно сохранён в файл PNG.");
    } else {
        QMessageBox::warning(this, "Ошибка", "Не удалось сохранить файл изображения.");
    }
}
