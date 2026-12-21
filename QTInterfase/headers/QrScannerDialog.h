#ifndef QRSCANNERDIALOG_H
#define QRSCANNERDIALOG_H

#include "../../Headers/Storage.h"
#include <QDialog>
#include <QLabel>
#include <QTimer>
#include <QKeyEvent>
#include <QEvent>

class QrScannerDialog : public QDialog {
    Q_OBJECT

public:
    enum class ScanMode {
        Orders,
        Parts
    };

private:
    const Storage& storage;
    ScanMode mode;
    unsigned int foundOrderId = 0;
    unsigned int foundPartId = 0;
    QString scanBuffer;
    QTimer idleTimer;

    QLabel* stateLabel;
    QLabel* resultLabel;

    void handleKeyPress(const QKeyEvent* event);
    void processBuffer();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void showEvent(QShowEvent* event) override;

private slots:
    void onIdleTimeout();

public:
    explicit QrScannerDialog(const Storage& storageRef, ScanMode scanMode = ScanMode::Orders, QWidget* parent = nullptr);
    ~QrScannerDialog() override;

    unsigned int getFoundOrderId() const;
    unsigned int getFoundPartId() const;
};

#endif
