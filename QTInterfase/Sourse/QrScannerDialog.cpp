#include "../headers/QrScannerDialog.h"
#include "../headers/UiHelpers.h"
#include "../../Headers/QrCodeGenerator.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QPixmap>

#ifdef HAS_QT_MULTIMEDIA
#include <QMediaDevices>
#include <QCameraDevice>
#endif

QrScannerDialog::QrScannerDialog(const Storage& storageRef, SerialScannerService* scannerRef, QWidget* parent)
    : QDialog(parent), storage(storageRef), serialScanner(scannerRef) {
    setWindowTitle("Сканирование QR-кода заказа");
    setMinimumWidth(500);

    auto* layout = makeOwned<QVBoxLayout>(this);
    layout->setSpacing(10);

    auto* devicesGroup = makeOwned<QGroupBox>("Автоопределение устройств", this);
    auto* devLayout = makeOwned<QVBoxLayout>(devicesGroup);
    devLayout->setSpacing(6);

    scannerStatusLabel = makeOwned<QLabel>(devicesGroup);
    cameraStatusLabel = makeOwned<QLabel>(devicesGroup);
    auto* rescanBtn = makeOwned<QPushButton>("Обновить поиск устройств", devicesGroup);

    devLayout->addWidget(scannerStatusLabel);
    devLayout->addWidget(cameraStatusLabel);
    devLayout->addWidget(rescanBtn, 0, Qt::AlignLeft);
    layout->addWidget(devicesGroup);

    auto* hidGroup = makeOwned<QGroupBox>("USB-сканер (HID / клавиатурный ввод) или ручной ввод", this);
    auto* hidLayout = makeOwned<QVBoxLayout>(hidGroup);
    auto* hint = makeOwned<QLabel>(
        "Наведите сканер на QR-код (раскладка клавиатуры определяется автоматически) или введите номер заказа:",
        hidGroup
    );
    hint->setWordWrap(true);
    codeEdit = makeOwned<QLineEdit>(hidGroup);
    codeEdit->setPlaceholderText("Например: RW|ID:4|SN:876456|ST:0|SUM:62.50 или номер 4");
    hidLayout->addWidget(hint);
    hidLayout->addWidget(codeEdit);
    layout->addWidget(hidGroup);

    auto* camGroup = makeOwned<QGroupBox>("Сканирование с камеры", this);
    auto* camLayout = makeOwned<QVBoxLayout>(camGroup);

    auto* camTopRow = makeOwned<QHBoxLayout>();
    cameraCombo = makeOwned<QComboBox>(camGroup);
    toggleCameraBtn = makeOwned<QPushButton>("Включить камеру", camGroup);
    camTopRow->addWidget(cameraCombo, 1);
    camTopRow->addWidget(toggleCameraBtn);

    previewLabel = makeOwned<QLabel>(camGroup);
    previewLabel->setAlignment(Qt::AlignCenter);
    previewLabel->setMinimumHeight(210);
    previewLabel->setText("Камера выключена");
    previewLabel->setStyleSheet("border: 1px dashed #94A3B8; border-radius: 6px; padding: 8px;");

    camLayout->addLayout(camTopRow);
    camLayout->addWidget(previewLabel);
    layout->addWidget(camGroup);

    statusLabel = makeOwned<QLabel>(this);
    statusLabel->setWordWrap(true);
    layout->addWidget(statusLabel);

    auto* btnRow = makeOwned<QHBoxLayout>();
    auto* openBtn = makeOwned<QPushButton>("Открыть заказ", this);
    openBtn->setObjectName("primaryBtn");
    auto* cancelBtn = makeOwned<QPushButton>("Закрыть", this);

    btnRow->addStretch(1);
    btnRow->addWidget(openBtn);
    btnRow->addWidget(cancelBtn);
    layout->addLayout(btnRow);

    connect(rescanBtn, &QPushButton::clicked, this, &QrScannerDialog::onRescanDevices);
    connect(toggleCameraBtn, &QPushButton::clicked, this, &QrScannerDialog::onToggleCamera);
    connect(openBtn, &QPushButton::clicked, this, &QrScannerDialog::onOpenClicked);
    connect(codeEdit, &QLineEdit::returnPressed, this, &QrScannerDialog::onOpenClicked);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);

    if (serialScanner != nullptr) {
        connect(serialScanner, &SerialScannerService::statusChanged, this, &QrScannerDialog::onSerialStatusChanged);
        connect(serialScanner, &SerialScannerService::codeScanned, this, &QrScannerDialog::onSerialCodeScanned);
    }

#ifdef HAS_QT_MULTIMEDIA
    decodeTimer.setInterval(180);
    connect(&decodeTimer, &QTimer::timeout, this, &QrScannerDialog::onDecodeTimer);
#endif

    refreshDevicesStatus();
    codeEdit->setFocus();
}

QrScannerDialog::~QrScannerDialog() {
    stopCamera();
}

unsigned int QrScannerDialog::getFoundOrderId() const {
    return foundOrderId;
}

void QrScannerDialog::refreshDevicesStatus() const {
    if (serialScanner != nullptr) {
        onSerialStatusChanged(serialScanner->isConnected(), serialScanner->getStatusText());
    } else {
        scannerStatusLabel->setStyleSheet("color: #64748B;");
        scannerStatusLabel->setText("COM-сканер: не обнаружен (доступен USB HID ввод)");
    }

#ifdef HAS_QT_MULTIMEDIA
    cameraCombo->clear();
    const auto cameras = QMediaDevices::videoInputs();
    if (cameras.isEmpty()) {
        cameraCombo->addItem("Камера не найдена");
        cameraCombo->setEnabled(false);
        toggleCameraBtn->setEnabled(false);
        cameraStatusLabel->setStyleSheet("color: #DC2626;");
        cameraStatusLabel->setText("Камера: не обнаружена");
    } else {
        for (const auto& cam : cameras) {
            cameraCombo->addItem(cam.description(), cam.id());
        }
        cameraCombo->setEnabled(true);
        toggleCameraBtn->setEnabled(true);
        cameraStatusLabel->setStyleSheet("color: #059669;");
        cameraStatusLabel->setText(QString("Камера: обнаружена (%1 шт.)").arg(cameras.size()));
    }
#else
    cameraCombo->clear();
    cameraCombo->addItem("Модуль Qt Multimedia не установлен");
    cameraCombo->setEnabled(false);
    toggleCameraBtn->setEnabled(false);
    cameraStatusLabel->setStyleSheet("color: #D97706;");
    cameraStatusLabel->setText("Камера: модуль Qt Multimedia не установлен при сборке");
#endif
}

void QrScannerDialog::onRescanDevices() const {
    if (serialScanner != nullptr) {
        serialScanner->rescanNow();
    }
    refreshDevicesStatus();
}

void QrScannerDialog::onSerialStatusChanged(bool isConnected, const QString& statusText) const {
    scannerStatusLabel->setStyleSheet(isConnected ? "color: #059669; font-weight: bold;" : "color: #64748B;");
    scannerStatusLabel->setText(statusText);
}

void QrScannerDialog::onSerialCodeScanned(const QString& payload) {
    codeEdit->setText(payload);
    tryResolveCode(payload, true);
}

void QrScannerDialog::startCamera() const {
#ifdef HAS_QT_MULTIMEDIA
    const auto cameras = QMediaDevices::videoInputs();
    const int idx = cameraCombo->currentIndex();
    if (idx < 0 || idx >= cameras.size()) {
        return;
    }

    stopCamera();
    camera = makeOwned<QCamera>(cameras[idx], this);
    captureSession = makeOwned<QMediaCaptureSession>(this);
    videoSink = makeOwned<QVideoSink>(this);

    captureSession->setCamera(camera);
    captureSession->setVideoSink(videoSink);

    connect(videoSink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame& frame) {
        if (!frame.isValid()) {
            return;
        }
        QImage img = frame.toImage();
        if (!img.isNull()) {
            latestFrame = img;
            previewLabel->setPixmap(QPixmap::fromImage(img).scaled(
                previewLabel->size(),
                Qt::KeepAspectRatio,
                Qt::FastTransformation
            ));
        }
    });

    camera->start();
    cameraActive = true;
    toggleCameraBtn->setText("Остановить камеру");
    statusLabel->setStyleSheet("color: #2563EB;");
    statusLabel->setText("Наведите камеру на QR-код заказа...");
    decodeTimer.start();
#endif
}

void QrScannerDialog::stopCamera() const {
#ifdef HAS_QT_MULTIMEDIA
    decodeTimer.stop();
    if (camera != nullptr) {
        camera->stop();
        camera->deleteLater();
        camera = nullptr;
    }
    if (captureSession != nullptr) {
        captureSession->deleteLater();
        captureSession = nullptr;
    }
    if (videoSink != nullptr) {
        videoSink->deleteLater();
        videoSink = nullptr;
    }
    latestFrame = QImage();
    cameraActive = false;
    toggleCameraBtn->setText("Включить камеру");
    previewLabel->clear();
    previewLabel->setText("Камера выключена");
#endif
}

void QrScannerDialog::onToggleCamera() const {
#ifdef HAS_QT_MULTIMEDIA
    if (cameraActive) {
        stopCamera();
    } else {
        startCamera();
    }
#endif
}

void QrScannerDialog::onDecodeTimer() const {
#ifdef HAS_QT_MULTIMEDIA
    if (!cameraActive || latestFrame.isNull()) {
        return;
    }
    const QString decoded = QrCodeGenerator::decodeFromImage(latestFrame);
    if (!decoded.isEmpty()) {
        codeEdit->setText(decoded);
        tryResolveCode(decoded, true);
    }
#endif
}

void QrScannerDialog::tryResolveCode(const QString& rawText, bool autoAcceptOnSuccess) {
    const QString normalized = QrCodeGenerator::normalizeScannerLayout(rawText.trimmed());
    if (normalized.isEmpty()) {
        statusLabel->setStyleSheet("color: #DC2626;");
        statusLabel->setText("Введите строку QR-кода или наведите сканер/камеру.");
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
        statusLabel->setStyleSheet("color: #DC2626;");
        statusLabel->setText("Не удалось распознать номер заказа в коде.");
        return;
    }

    if (storage.findOrderById(orderId) == nullptr) {
        statusLabel->setStyleSheet("color: #DC2626;");
        statusLabel->setText(QString("Заказ №%1 не найден в базе данных.").arg(orderId));
        return;
    }

    foundOrderId = orderId;
    statusLabel->setStyleSheet("color: #059669;");
    statusLabel->setText(QString("Найден заказ №%1.").arg(orderId));
    if (autoAcceptOnSuccess) {
        stopCamera();
        accept();
    }
}

void QrScannerDialog::onOpenClicked() {
    tryResolveCode(codeEdit->text(), true);
}
