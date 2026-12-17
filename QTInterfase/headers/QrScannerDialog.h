#ifndef QRSCANNERDIALOG_H
#define QRSCANNERDIALOG_H

#include "../../Headers/Storage.h"
#include "../../Headers/SerialScannerService.h"
#include <QDialog>
#include <QLineEdit>
#include <QLabel>
#include <QComboBox>
#include <QPushButton>
#include <QTimer>

#ifdef HAS_QT_MULTIMEDIA
#include <QCamera>
#include <QMediaCaptureSession>
#include <QVideoSink>
#include <QVideoFrame>
#endif

class QrScannerDialog : public QDialog {
    Q_OBJECT

private:
    const Storage& storage;
    SerialScannerService* serialScanner;
    unsigned int foundOrderId = 0;

    QLabel* scannerStatusLabel;
    QLabel* cameraStatusLabel;
    QLineEdit* codeEdit;
    QComboBox* cameraCombo;
    QPushButton* toggleCameraBtn;
    QLabel* previewLabel;
    QLabel* statusLabel;

#ifdef HAS_QT_MULTIMEDIA
    QCamera* camera = nullptr;
    QMediaCaptureSession* captureSession = nullptr;
    QVideoSink* videoSink = nullptr;
    QTimer decodeTimer;
    bool cameraActive = false;
    QImage latestFrame;
#endif

    void refreshDevicesStatus() const;
    void tryResolveCode(const QString& rawText, bool autoAcceptOnSuccess);
    void startCamera() const;
    void stopCamera() const;

private slots:
    void onToggleCamera() const;
    void onRescanDevices() const;
    void onOpenClicked();
    void onSerialStatusChanged(bool isConnected, const QString& statusText) const;
    void onSerialCodeScanned(const QString& payload);
    void onDecodeTimer() const;

public:
    explicit QrScannerDialog(const Storage& storageRef, SerialScannerService* scannerRef = nullptr, QWidget* parent = nullptr);
    ~QrScannerDialog() override;

    unsigned int getFoundOrderId() const;
};

#endif
