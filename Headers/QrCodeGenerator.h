#ifndef QRCODEGENERATOR_H
#define QRCODEGENERATOR_H

#include "Order.h"
#include <QString>
#include <QImage>
#include <vector>

struct QrMatrix {
    int size = 0;
    std::vector<bool> modules;

    bool get(int row, int col) const {
        if (row < 0 || col < 0 || row >= size || col >= size) {
            return false;
        }
        return modules[static_cast<std::size_t>(row * size + col)];
    }
};

class QrCodeGenerator {
public:
    static QrMatrix encodeText(const QString& text);
    static QImage renderImage(const QString& text, int moduleScale = 6, int quietZone = 3);
    static QString renderPngDataUri(const QString& text, int moduleScale = 5, int quietZone = 3);
    static QString renderSvg(const QString& text, int pixelSize = 140, int quietZone = 3);
    static QString buildOrderQrPayload(const Order& order);
    static QString normalizeScannerLayout(const QString& text);
    static QChar mapKeyEventToAscii(int key, int nativeScanCode, bool shiftPressed, const QString& fallbackText);
    static QString buildPartQrPayload(const SparePart& part);
    static unsigned int parseOrderIdFromQrPayload(const QString& text);
    static unsigned int parsePartIdFromQrPayload(const QString& text);
    static QString decodeFromImage(const QImage& image);
};

#endif
