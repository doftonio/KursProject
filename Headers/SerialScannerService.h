#ifndef SERIALSCANNERSERVICE_H
#define SERIALSCANNERSERVICE_H

#include <QObject>
#include <QString>
#include <QTimer>

#ifdef HAS_QT_SERIALPORT
#include <QSerialPort>
#endif

class SerialScannerService : public QObject {
    Q_OBJECT

private:
    QTimer pollTimer;
    bool connected = false;
    QString currentPortName;
    QString currentStatusText = "COM-сканер: не обнаружен";
    QString readBuffer;

#ifdef HAS_QT_SERIALPORT
    QSerialPort serialPort;
    QString detectScannerPortName() const;
    void openPort(const QString& portName);
    void closePort();
#endif

private slots:
    void onPollTimer();
    void onReadyRead();
    void onSerialError();

signals:
    void statusChanged(bool isConnected, const QString& statusText);
    void codeScanned(const QString& payload);

public:
    explicit SerialScannerService(QObject* parent = nullptr);
    ~SerialScannerService() override;

    void startMonitoring();
    void rescanNow();
    bool isConnected() const;
    QString getStatusText() const;
    QString getPortName() const;
};

#endif
