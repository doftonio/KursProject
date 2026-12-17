#include "../Headers/SerialScannerService.h"
#include "../Headers/QrCodeGenerator.h"

#ifdef HAS_QT_SERIALPORT
#include <QSerialPortInfo>
#endif

SerialScannerService::SerialScannerService(QObject* parent)
    : QObject(parent),
      currentStatusText("COM-сканер: не обнаружен") {
    pollTimer.setInterval(2000);
    connect(&pollTimer, &QTimer::timeout, this, &SerialScannerService::onPollTimer);

#ifdef HAS_QT_SERIALPORT
    connect(&serialPort, &QSerialPort::readyRead, this, &SerialScannerService::onReadyRead);
    connect(&serialPort, &QSerialPort::errorOccurred, this, &SerialScannerService::onSerialError);
#endif
}

SerialScannerService::~SerialScannerService() {
    pollTimer.stop();
#ifdef HAS_QT_SERIALPORT
    closePort();
#endif
}

void SerialScannerService::startMonitoring() {
    rescanNow();
#ifdef HAS_QT_SERIALPORT
    if (!pollTimer.isActive()) {
        pollTimer.start();
    }
#endif
}

bool SerialScannerService::isConnected() const {
    return connected;
}

QString SerialScannerService::getStatusText() const {
    return currentStatusText;
}

QString SerialScannerService::getPortName() const {
    return currentPortName;
}

#ifdef HAS_QT_SERIALPORT
QString SerialScannerService::detectScannerPortName() const {
    const auto ports = QSerialPortInfo::availablePorts();
    if (ports.isEmpty()) {
        return {};
    }

    QString bestPort;
    int bestScore = 0;

    for (const auto& info : ports) {
        const QString desc = (info.description() + " " + info.manufacturer()).toLower();
        int score = 0;
        if (desc.contains("barcode") || desc.contains("scanner") || desc.contains("honeywell") ||
            desc.contains("zebra") || desc.contains("symbol") || desc.contains("datalogic") ||
            desc.contains("newland") || desc.contains("pos")) {
            score = 100;
        } else if (desc.contains("cdc") || desc.contains("ch340") || desc.contains("cp210") ||
                   desc.contains("ftdi") || desc.contains("usb serial")) {
            score = 50;
        } else if (!info.isNull() && !info.portName().isEmpty()) {
            score = 10;
        }
        if (score > bestScore) {
            bestScore = score;
            bestPort = info.portName();
        }
    }
    return bestPort;
}

void SerialScannerService::openPort(const QString& portName) {
    closePort();
    serialPort.setPortName(portName);
    serialPort.setBaudRate(QSerialPort::Baud9600);
    serialPort.setDataBits(QSerialPort::Data8);
    serialPort.setParity(QSerialPort::NoParity);
    serialPort.setStopBits(QSerialPort::OneStop);
    serialPort.setFlowControl(QSerialPort::NoFlowControl);

    if (serialPort.open(QIODevice::ReadOnly)) {
        connected = true;
        currentPortName = portName;
        currentStatusText = QString("COM-сканер: подключён (%1)").arg(portName);
        emit statusChanged(true, currentStatusText);
    } else {
        connected = false;
        currentPortName.clear();
        currentStatusText = QString("COM-сканер: занят (%1)").arg(portName);
        emit statusChanged(false, currentStatusText);
    }
}

void SerialScannerService::closePort() {
    if (serialPort.isOpen()) {
        serialPort.close();
    }
    readBuffer.clear();
}
#endif

void SerialScannerService::rescanNow() {
#ifdef HAS_QT_SERIALPORT
    if (connected && serialPort.isOpen()) {
        bool stillPresent = false;
        for (const auto& info : QSerialPortInfo::availablePorts()) {
            if (info.portName() == currentPortName) {
                stillPresent = true;
                break;
            }
        }
        if (!stillPresent) {
            closePort();
            connected = false;
            currentPortName.clear();
            currentStatusText = "COM-сканер: не обнаружен";
            emit statusChanged(false, currentStatusText);
        }
        return;
    }

    const QString detected = detectScannerPortName();
    if (!detected.isEmpty()) {
        openPort(detected);
    } else if (connected || currentStatusText != "COM-сканер: не обнаружен") {
        connected = false;
        currentPortName.clear();
        currentStatusText = "COM-сканер: не обнаружен";
        emit statusChanged(false, currentStatusText);
    } else {
        emit statusChanged(false, currentStatusText);
    }
#else
    connected = false;
    currentPortName.clear();
    currentStatusText = "COM-сканер: модуль SerialPort не установлен";
    emit statusChanged(false, currentStatusText);
#endif
}

void SerialScannerService::onPollTimer() {
    rescanNow();
}

void SerialScannerService::onReadyRead() {
#ifdef HAS_QT_SERIALPORT
    const QByteArray chunk = serialPort.readAll();
    if (chunk.isEmpty()) {
        return;
    }
    readBuffer.append(QString::fromUtf8(chunk));
    readBuffer.replace('\r', '\n');

    while (readBuffer.contains('\n')) {
        const int nl = readBuffer.indexOf('\n');
        const QString line = readBuffer.left(nl).trimmed();
        readBuffer.remove(0, nl + 1);
        if (!line.isEmpty()) {
            emit codeScanned(QrCodeGenerator::normalizeScannerLayout(line));
        }
    }
#endif
}

void SerialScannerService::onSerialError() {
#ifdef HAS_QT_SERIALPORT
    if (serialPort.error() == QSerialPort::ResourceError || serialPort.error() == QSerialPort::PermissionError) {
        closePort();
        connected = false;
        currentPortName.clear();
        currentStatusText = "COM-сканер: отключён";
        emit statusChanged(false, currentStatusText);
    }
#endif
}
