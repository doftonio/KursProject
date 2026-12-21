#include "../headers/QrPreviewDialog.h"
#include "../headers/UiHelpers.h"
#include "../../Headers/QrCodeGenerator.h"
#include "../../Headers/Logger.h"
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
#include <QPrinter>
#include <QPrintDialog>
#include <QPainter>

QrPreviewDialog::QrPreviewDialog(const Order& order, QWidget* parent)
    : QDialog(parent),
      titleText(QString("QR-код заказа №%1").arg(order.getId())),
      filePrefix(QString("Заказ_%1_QR").arg(order.getId())),
      payload(QrCodeGenerator::buildOrderQrPayload(order)),
      qrImage(QrCodeGenerator::renderImage(payload, 8, 3)) {
    buildUi();
}

QrPreviewDialog::QrPreviewDialog(const SparePart& part, QWidget* parent)
    : QDialog(parent),
      titleText(QString("QR-код детали [%1]").arg(part.getSku())),
      filePrefix(QString("Деталь_%1_QR").arg(part.getSku())),
      payload(QrCodeGenerator::buildPartQrPayload(part)),
      qrImage(QrCodeGenerator::renderImage(payload, 8, 3)) {
    buildUi();
}

void QrPreviewDialog::buildUi() {
    setWindowTitle(titleText);
    setMinimumWidth(380);

    auto* layout = makeOwned<QVBoxLayout>(this);
    layout->setSpacing(10);

    auto* imageLabel = makeOwned<QLabel>(this);
    imageLabel->setAlignment(Qt::AlignCenter);
    imageLabel->setPixmap(QPixmap::fromImage(qrImage));
    imageLabel->setStyleSheet("background-color: #FFFFFF; border: 1px solid #CBD5E1; border-radius: 6px; padding: 8px;");
    layout->addWidget(imageLabel, 0, Qt::AlignCenter);

    auto* payloadEdit = makeOwned<QLineEdit>(payload, this);
    payloadEdit->setReadOnly(true);
    layout->addWidget(payloadEdit);

    auto* btnRow = makeOwned<QHBoxLayout>();
    auto* copyBtn = makeOwned<QPushButton>("Копировать", this);
    auto* saveBtn = makeOwned<QPushButton>("Сохранить PNG...", this);
    auto* printBtn = makeOwned<QPushButton>("Печать QR...", this);
    auto* closeBtn = makeOwned<QPushButton>("Закрыть", this);
    closeBtn->setObjectName("primaryBtn");

    btnRow->addWidget(copyBtn);
    btnRow->addWidget(saveBtn);
    btnRow->addWidget(printBtn);
    btnRow->addStretch(1);
    btnRow->addWidget(closeBtn);
    layout->addLayout(btnRow);

    connect(copyBtn, &QPushButton::clicked, this, &QrPreviewDialog::onCopyPayload);
    connect(saveBtn, &QPushButton::clicked, this, &QrPreviewDialog::onSavePng);
    connect(printBtn, &QPushButton::clicked, this, &QrPreviewDialog::onPrintQr);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
}

void QrPreviewDialog::onCopyPayload() {
    if (QClipboard* cb = QGuiApplication::clipboard(); cb != nullptr) {
        cb->setText(payload);
    }
    QMessageBox::information(this, "Скопировано", "Строка QR-кода скопирована в буфер обмена.");
}

void QrPreviewDialog::onSavePng() {
    const QString defaultPath = buildDefaultSavePath(filePrefix + ".png");
    const QString fileName = QFileDialog::getSaveFileName(
        this,
        "Сохранить QR-код",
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

void QrPreviewDialog::onPrintQr() {
    QPrinter printer(QPrinter::HighResolution);
    QPrintDialog printDialog(&printer, this);
    printDialog.setWindowTitle("Печать QR-кода");
    if (printDialog.exec() != QDialog::Accepted) {
        return;
    }

    QPainter painter(&printer);
    if (!painter.isActive()) {
        QMessageBox::warning(this, "Ошибка печати", "Не удалось начать печать на выбранном принтере.");
        return;
    }

    const QRect pageRect = printer.pageRect(QPrinter::DevicePixel).toRect();
    const int targetSize = std::min(pageRect.width(), pageRect.height()) / 3;
    const QImage scaled = qrImage.scaled(targetSize, targetSize, Qt::KeepAspectRatio, Qt::FastTransformation);
    const int x = pageRect.x() + (pageRect.width() - scaled.width()) / 2;
    const int y = pageRect.y() + (pageRect.height() - scaled.height()) / 4;
    painter.drawImage(x, y, scaled);
    painter.end();
    Logger::instance().action("QR", QString("Отправлен на печать QR-код: %1").arg(payload));
}
