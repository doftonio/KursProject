#include "../headers/QrScannerDialog.h"
#include "../headers/UiHelpers.h"
#include "../../Headers/QrCodeGenerator.h"
#include "../../Headers/Logger.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QFrame>
#include <QApplication>
#include <QShowEvent>

QrScannerDialog::QrScannerDialog(const Storage& storageRef, ScanMode scanMode, QWidget* parent)
    : QDialog(parent), storage(storageRef), mode(scanMode) {
    setWindowTitle(mode == ScanMode::Parts ? "Сканирование QR-кода детали" : "Сканирование QR-кода заказа");
    setMinimumSize(460, 260);
    setFocusPolicy(Qt::StrongFocus);

    auto* layout = makeOwned<QVBoxLayout>(this);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(10);

    auto* card = makeOwned<QFrame>(this);
    card->setStyleSheet("border: 2px dashed #2563EB; border-radius: 10px;");
    auto* cardLayout = makeOwned<QVBoxLayout>(card);
    cardLayout->setContentsMargins(20, 20, 20, 20);
    cardLayout->setSpacing(8);
    cardLayout->addStretch(1);

    stateLabel = makeOwned<QLabel>("Ожидание сканирования...", card);
    stateLabel->setAlignment(Qt::AlignCenter);
    stateLabel->setStyleSheet("font-size: 14pt; font-weight: bold; color: #2563EB; border: none;");

    const QString hintText = (mode == ScanMode::Parts)
        ? "Наведите USB-сканер на QR-код детали."
        : "Наведите USB-сканер на QR-код заказа.";
    auto* hintLabel = makeOwned<QLabel>(hintText, card);
    hintLabel->setAlignment(Qt::AlignCenter);
    hintLabel->setWordWrap(true);
    hintLabel->setStyleSheet("border: none; color: #64748B;");

    cardLayout->addWidget(stateLabel);
    cardLayout->addWidget(hintLabel);
    cardLayout->addStretch(1);
    layout->addWidget(card, 1);

    resultLabel = makeOwned<QLabel>(this);
    resultLabel->setAlignment(Qt::AlignCenter);
    resultLabel->setWordWrap(true);
    layout->addWidget(resultLabel);

    auto* btnRow = makeOwned<QHBoxLayout>();
    auto* cancelBtn = makeOwned<QPushButton>("Закрыть", this);
    cancelBtn->setFocusPolicy(Qt::NoFocus);
    btnRow->addStretch(1);
    btnRow->addWidget(cancelBtn);
    layout->addLayout(btnRow);

    idleTimer.setSingleShot(true);
    idleTimer.setInterval(1000);
    connect(&idleTimer, &QTimer::timeout, this, &QrScannerDialog::onIdleTimeout);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);

    if (qApp != nullptr) {
        qApp->installEventFilter(this);
    }
}

QrScannerDialog::~QrScannerDialog() {
    if (qApp != nullptr) {
        qApp->removeEventFilter(this);
    }
}

void QrScannerDialog::showEvent(QShowEvent* event) {
    QDialog::showEvent(event);
    activateWindow();
    setFocus(Qt::ActiveWindowFocusReason);
}

unsigned int QrScannerDialog::getFoundOrderId() const {
    return foundOrderId;
}

unsigned int QrScannerDialog::getFoundPartId() const {
    return foundPartId;
}

bool QrScannerDialog::eventFilter(QObject* watched, QEvent* event) {
    if (isVisible() && isActiveWindow() && event->type() == QEvent::KeyPress) {
        const auto* keyEvent = static_cast<const QKeyEvent*>(event);
        if (!keyEvent->isAutoRepeat()) {
            handleKeyPress(keyEvent);
        }
        return true;
    }
    return QDialog::eventFilter(watched, event);
}

void QrScannerDialog::keyPressEvent(QKeyEvent* event) {
    handleKeyPress(event);
}

void QrScannerDialog::handleKeyPress(const QKeyEvent* event) {
    if (event->key() == Qt::Key_Escape) {
        reject();
        return;
    }

    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        idleTimer.stop();
        processBuffer();
        return;
    }

    if (event->key() == Qt::Key_Shift || event->key() == Qt::Key_Control ||
        event->key() == Qt::Key_Alt || event->key() == Qt::Key_CapsLock ||
        event->key() == Qt::Key_Meta || event->key() == Qt::Key_Tab) {
        return;
    }

    const bool shiftPressed = (event->modifiers() & Qt::ShiftModifier) != 0;
    const QChar ch = QrCodeGenerator::mapKeyEventToAscii(
        event->key(),
        static_cast<int>(event->nativeScanCode()),
        shiftPressed,
        event->text()
    );
    if (!ch.isNull() && ch.isPrint()) {
        scanBuffer.append(ch);
        stateLabel->setText("Чтение кода...");
        resultLabel->clear();
        idleTimer.start();
    }
}

void QrScannerDialog::onIdleTimeout() {
    processBuffer();
}

void QrScannerDialog::processBuffer() {
    const QString raw = scanBuffer.trimmed();
    scanBuffer.clear();
    stateLabel->setText("Ожидание сканирования...");

    if (raw.isEmpty()) {
        return;
    }

    const QString normalized = QrCodeGenerator::normalizeScannerLayout(raw);

    if (mode == ScanMode::Parts) {
        unsigned int partId = QrCodeGenerator::parsePartIdFromQrPayload(normalized);
        if (partId == 0U) {
            bool ok = false;
            const unsigned int parsedNum = normalized.toUInt(&ok);
            if (ok && parsedNum > 0U) {
                partId = parsedNum;
            }
        }
        if (partId == 0U) {
            resultLabel->setStyleSheet("color: #DC2626; font-weight: 600;");
            resultLabel->setText(QString("Код детали не распознан: %1").arg(normalized.left(40)));
            return;
        }
        if (storage.getParts().findById(partId) == nullptr) {
            resultLabel->setStyleSheet("color: #DC2626; font-weight: 600;");
            resultLabel->setText(QString("Деталь ID %1 не найдена на складе.").arg(partId));
            return;
        }
        foundPartId = partId;
        Logger::instance().action("QR", QString("Сканирована деталь ID #%1").arg(partId));
        accept();
        return;
    }

    unsigned int orderId = QrCodeGenerator::parseOrderIdFromQrPayload(normalized);
    if (orderId == 0U) {
        bool ok = false;
        const unsigned int parsedNum = normalized.toUInt(&ok);
        if (ok && parsedNum > 0U) {
            orderId = parsedNum;
        }
    }

    if (orderId == 0U) {
        resultLabel->setStyleSheet("color: #DC2626; font-weight: 600;");
        resultLabel->setText(QString("Код не распознан: %1").arg(normalized.left(40)));
        return;
    }

    if (storage.findOrderById(orderId) == nullptr) {
        resultLabel->setStyleSheet("color: #DC2626; font-weight: 600;");
        resultLabel->setText(QString("Заказ №%1 не найден в базе данных.").arg(orderId));
        return;
    }

    foundOrderId = orderId;
    Logger::instance().action("QR", QString("Сканирован заказ №%1").arg(orderId));
    accept();
}
