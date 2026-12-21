#include "../Headers/QrCodeGenerator.h"
#include <QByteArray>
#include <QBuffer>
#include <QPainter>
#include <QRegularExpression>
#include <array>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>

namespace {
    struct VersionSpec {
        int version;
        int size;
        int dataCodewords;
        int ecCodewords;
        int alignCenter;
    };

    constexpr std::array<VersionSpec, 4> kVersionSpecs = {{
        {1, 21, 19, 7, 0},
        {2, 25, 34, 10, 18},
        {3, 29, 55, 15, 22},
        {4, 33, 80, 20, 26}
    }};

    std::byte gfMul(std::byte a, std::byte b) {
        std::byte res{0};
        for (int i = 0; i < 8; ++i) {
            if ((b & std::byte{1}) != std::byte{0}) {
                res ^= a;
            }
            const bool hiBit = (a & std::byte{0x80}) != std::byte{0};
            a <<= 1;
            if (hiBit) {
                a ^= std::byte{0x1D};
            }
            b >>= 1;
        }
        return res;
    }

    std::vector<std::byte> rsGeneratorPoly(int degree) {
        std::vector gen(static_cast<std::size_t>(degree), std::byte{0});
        gen[static_cast<std::size_t>(degree - 1)] = std::byte{1};
        std::byte root{1};
        for (int i = 0; i < degree; ++i) {
            for (int j = 0; j < degree; ++j) {
                gen[static_cast<std::size_t>(j)] = gfMul(gen[static_cast<std::size_t>(j)], root);
                if (j + 1 < degree) {
                    gen[static_cast<std::size_t>(j)] ^= gen[static_cast<std::size_t>(j + 1)];
                }
            }
            root = gfMul(root, std::byte{2});
        }
        return gen;
    }

    std::vector<std::byte> rsComputeRemainder(const std::vector<std::byte>& data, int ecCount) {
        const auto gen = rsGeneratorPoly(ecCount);
        std::vector rem(static_cast<std::size_t>(ecCount), std::byte{0});
        for (const auto byteVal : data) {
            const auto factor = byteVal ^ rem[0];
            rem.erase(rem.begin());
            rem.push_back(std::byte{0});
            for (int i = 0; i < ecCount; ++i) {
                rem[static_cast<std::size_t>(i)] ^= gfMul(gen[static_cast<std::size_t>(i)], factor);
            }
        }
        return rem;
    }

    void appendBits(std::vector<bool>& bits, uint32_t value, int count) {
        for (int i = count - 1; i >= 0; --i) {
            bits.push_back(((value >> i) & 1U) != 0U);
        }
    }

    int computeFormatBits(int ecLevelBits, int maskId) {
        const int data = (ecLevelBits << 3) | maskId;
        int rem = data;
        for (int i = 0; i < 10; ++i) {
            rem = (rem << 1) ^ (((rem >> 9) & 1) * 0x537);
        }
        return ((data << 10) | rem) ^ 0x5412;
    }

    bool maskCondition(int maskId, int r, int c) {
        switch (maskId) {
            case 0: return ((r + c) % 2) == 0;
            case 1: return (r % 2) == 0;
            case 2: return (c % 3) == 0;
            case 3: return ((r + c) % 3) == 0;
            case 4: return (((r / 2) + (c / 3)) % 2) == 0;
            case 5: return (((r * c) % 2) + ((r * c) % 3)) == 0;
            case 6: return ((((r * c) % 2) + ((r * c) % 3)) % 2) == 0;
            case 7: return ((((r + c) % 2) + ((r * c) % 3)) % 2) == 0;
            default: return false;
        }
    }

    int scoreRunLength(int runLen) {
        return (runLen >= 5) ? (3 + (runLen - 5)) : 0;
    }

    int computeRowPenalty(const std::vector<bool>& modules, int size, int r) {
        int penalty = 0;
        int runLen = 1;
        for (int c = 1; c < size; ++c) {
            const auto idx = static_cast<std::size_t>(r * size + c);
            if (modules[idx] == modules[idx - 1]) {
                ++runLen;
            } else {
                penalty += scoreRunLength(runLen);
                runLen = 1;
            }
        }
        return penalty + scoreRunLength(runLen);
    }

    int computeColPenalty(const std::vector<bool>& modules, int size, int c) {
        int penalty = 0;
        int runLen = 1;
        for (int r = 1; r < size; ++r) {
            const auto idx = static_cast<std::size_t>(r * size + c);
            const auto prev = static_cast<std::size_t>((r - 1) * size + c);
            if (modules[idx] == modules[prev]) {
                ++runLen;
            } else {
                penalty += scoreRunLength(runLen);
                runLen = 1;
            }
        }
        return penalty + scoreRunLength(runLen);
    }

    int computeBlockPenalty(const std::vector<bool>& modules, int size) {
        int penalty = 0;
        for (int r = 0; r < size - 1; ++r) {
            for (int c = 0; c < size - 1; ++c) {
                const auto i0 = static_cast<std::size_t>(r * size + c);
                const auto i1 = static_cast<std::size_t>((r + 1) * size + c);
                const bool v = modules[i0];
                if (v == modules[i0 + 1] && v == modules[i1] && v == modules[i1 + 1]) {
                    penalty += 3;
                }
            }
        }
        return penalty;
    }

    class QrBuilder {
    public:
        int size = 21;
        std::vector<bool> modules;
        std::vector<bool> isFunc;

        explicit QrBuilder(int dim)
            : size(dim),
              modules(static_cast<std::size_t>(dim * dim), false),
              isFunc(static_cast<std::size_t>(dim * dim), false) {}

        void setFunc(int r, int c, bool dark) {
            if (r < 0 || c < 0 || r >= size || c >= size) {
                return;
            }
            const auto idx = static_cast<std::size_t>(r * size + c);
            modules[idx] = dark;
            isFunc[idx] = true;
        }

        void drawFinder(int topR, int leftC) {
            for (int dr = -1; dr <= 7; ++dr) {
                for (int dc = -1; dc <= 7; ++dc) {
                    const bool inOuter = (dr >= 0 && dr <= 6 && dc >= 0 && dc <= 6);
                    const int dist = std::max(std::abs(dr - 3), std::abs(dc - 3));
                    setFunc(topR + dr, leftC + dc, inOuter && (dist != 2));
                }
            }
        }

        void drawAlignment(int centerR, int centerC) {
            for (int dr = -2; dr <= 2; ++dr) {
                for (int dc = -2; dc <= 2; ++dc) {
                    const int dist = std::max(std::abs(dr), std::abs(dc));
                    setFunc(centerR + dr, centerC + dc, dist != 1);
                }
            }
        }

        void drawFormatBits(int maskId) {
            const int bits = computeFormatBits(1, maskId);
            auto getBit = [bits](int i) { return ((bits >> i) & 1) != 0; };

            for (int i = 0; i <= 5; ++i) {
                setFunc(8, i, getBit(14 - i));
            }
            setFunc(8, 7, getBit(8));
            setFunc(8, 8, getBit(7));
            setFunc(7, 8, getBit(6));
            for (int i = 9; i < 15; ++i) {
                setFunc(14 - i, 8, getBit(14 - i));
            }

            for (int i = 0; i < 7; ++i) {
                setFunc(size - 1 - i, 8, getBit(14 - i));
            }
            for (int i = 7; i < 15; ++i) {
                setFunc(8, size - 15 + i, getBit(14 - i));
            }
            setFunc(size - 8, 8, true);
        }

        void placeBitAt(int r, int c, const std::vector<std::byte>& codewords, std::size_t& bitIndex, std::size_t totalBits) {
            const auto idx = static_cast<std::size_t>(r * size + c);
            if (isFunc[idx] || bitIndex >= totalBits) {
                return;
            }
            const auto cw = codewords[bitIndex >> 3];
            const auto shift = static_cast<int>(7 - (bitIndex & 7));
            modules[idx] = ((cw >> shift) & std::byte{1}) != std::byte{0};
            ++bitIndex;
        }

        void placeData(const std::vector<std::byte>& codewords) {
            std::size_t bitIndex = 0;
            const std::size_t totalBits = codewords.size() * 8;
            int right = size - 1;
            while (right >= 1) {
                if (right == 6) {
                    right = 5;
                }
                const bool upward = (((right + 1) & 2) == 0);
                for (int vert = 0; vert < size; ++vert) {
                    const int r = upward ? (size - 1 - vert) : vert;
                    placeBitAt(r, right, codewords, bitIndex, totalBits);
                    placeBitAt(r, right - 1, codewords, bitIndex, totalBits);
                }
                right -= 2;
            }
        }

        void applyMask(int maskId) {
            for (int r = 0; r < size; ++r) {
                for (int c = 0; c < size; ++c) {
                    const auto idx = static_cast<std::size_t>(r * size + c);
                    if (!isFunc[idx] && maskCondition(maskId, r, c)) {
                        modules[idx] = !modules[idx];
                    }
                }
            }
        }

        int computePenalty() const {
            int penalty = 0;
            for (int i = 0; i < size; ++i) {
                penalty += computeRowPenalty(modules, size, i);
                penalty += computeColPenalty(modules, size, i);
            }
            penalty += computeBlockPenalty(modules, size);
            const auto darkCount = static_cast<int>(std::ranges::count(modules, true));
            const int total = size * size;
            const int k = std::abs(darkCount * 20 - total * 10) / total;
            return penalty + k * 10;
        }
    };

    struct PixelBounds {
        int minX = 0;
        int maxX = -1;
        int minY = 0;
        int maxY = -1;
        int threshold = 128;
        bool valid = false;
    };

    PixelBounds findDarkBounds(const QImage& gray) {
        PixelBounds b;
        const int w = gray.width();
        const int h = gray.height();
        int minLum = 255;
        int maxLum = 0;
        for (int y = 0; y < h; ++y) {
            const auto* line = gray.constScanLine(y);
            for (int x = 0; x < w; ++x) {
                minLum = std::min(minLum, static_cast<int>(line[x]));
                maxLum = std::max(maxLum, static_cast<int>(line[x]));
            }
        }
        if (maxLum - minLum < 30) {
            return b;
        }
        b.threshold = std::midpoint(minLum, maxLum);
        b.minX = w;
        b.minY = h;
        for (int y = 0; y < h; ++y) {
            const auto* line = gray.constScanLine(y);
            for (int x = 0; x < w; ++x) {
                if (static_cast<int>(line[x]) < b.threshold) {
                    b.minX = std::min(b.minX, x);
                    b.maxX = std::max(b.maxX, x);
                    b.minY = std::min(b.minY, y);
                    b.maxY = std::max(b.maxY, y);
                }
            }
        }
        b.valid = (b.maxX > b.minX && b.maxY > b.minY);
        return b;
    }

    bool checkFinderAt(const QrBuilder& decoded, int topR, int leftC) {
        for (int dr = 0; dr < 7; ++dr) {
            for (int dc = 0; dc < 7; ++dc) {
                const int dist = std::max(std::abs(dr - 3), std::abs(dc - 3));
                const bool expected = (dist != 2);
                const bool actual = decoded.modules[static_cast<std::size_t>((topR + dr) * decoded.size + (leftC + dc))];
                if (actual != expected) {
                    return false;
                }
            }
        }
        return true;
    }

    int readFormatMaskId(const QrBuilder& decoded) {
        auto readMod = [&decoded](int r, int c) {
            return decoded.modules[static_cast<std::size_t>(r * decoded.size + c)] ? 1 : 0;
        };
        int fmtBits = 0;
        for (int i = 0; i <= 5; ++i) {
            fmtBits |= (readMod(8, i) << (14 - i));
        }
        fmtBits |= (readMod(8, 7) << 8);
        fmtBits |= (readMod(8, 8) << 7);
        fmtBits |= (readMod(7, 8) << 6);
        for (int i = 9; i < 15; ++i) {
            fmtBits |= (readMod(14 - i, 8) << (14 - i));
        }
        return ((fmtBits ^ 0x5412) >> 10) & 0x7;
    }

    void extractBitAt(int r, int c, int dim, int maskId, const QrBuilder& decoded, const QrBuilder& maskHelper, std::vector<bool>& bits) {
        const auto idx = static_cast<std::size_t>(r * dim + c);
        if (maskHelper.isFunc[idx]) {
            return;
        }
        bool dark = decoded.modules[idx];
        if (maskCondition(maskId, r, c)) {
            dark = !dark;
        }
        bits.push_back(dark);
    }

    std::vector<bool> extractDataBits(const QrBuilder& decoded, const VersionSpec& spec, int maskId) {
        const int dim = spec.size;
        QrBuilder maskHelper(dim);
        maskHelper.drawFinder(0, 0);
        maskHelper.drawFinder(0, dim - 7);
        maskHelper.drawFinder(dim - 7, 0);
        for (int i = 8; i < dim - 8; ++i) {
            maskHelper.setFunc(6, i, (i % 2) == 0);
            maskHelper.setFunc(i, 6, (i % 2) == 0);
        }
        if (spec.alignCenter > 0) {
            maskHelper.drawAlignment(spec.alignCenter, spec.alignCenter);
        }
        maskHelper.drawFormatBits(maskId);

        std::vector<bool> bits;
        int right = dim - 1;
        while (right >= 1) {
            if (right == 6) {
                right = 5;
            }
            const bool upward = (((right + 1) & 2) == 0);
            for (int vert = 0; vert < dim; ++vert) {
                const int r = upward ? (dim - 1 - vert) : vert;
                extractBitAt(r, right, dim, maskId, decoded, maskHelper, bits);
                extractBitAt(r, right - 1, dim, maskId, decoded, maskHelper, bits);
            }
            right -= 2;
        }
        return bits;
    }

    QString tryDecodeVersion(const QImage& gray, const PixelBounds& bounds, const VersionSpec& spec) {
        const int dim = spec.size;
        const double cellX = static_cast<double>(bounds.maxX - bounds.minX + 1) / static_cast<double>(dim);
        const double cellY = static_cast<double>(bounds.maxY - bounds.minY + 1) / static_cast<double>(dim);
        if (cellX < 1.0 || cellY < 1.0) {
            return {};
        }

        QrBuilder decoded(dim);
        for (int r = 0; r < dim; ++r) {
            const int py = std::clamp(bounds.minY + static_cast<int>((static_cast<double>(r) + 0.5) * cellY), 0, gray.height() - 1);
            const auto* line = gray.constScanLine(py);
            for (int c = 0; c < dim; ++c) {
                const int px = std::clamp(bounds.minX + static_cast<int>((static_cast<double>(c) + 0.5) * cellX), 0, gray.width() - 1);
                decoded.modules[static_cast<std::size_t>(r * dim + c)] = (static_cast<int>(line[px]) < bounds.threshold);
            }
        }

        if (!checkFinderAt(decoded, 0, 0) || !checkFinderAt(decoded, 0, dim - 7) || !checkFinderAt(decoded, dim - 7, 0)) {
            return {};
        }

        const int maskId = readFormatMaskId(decoded);
        const std::vector<bool> bits = extractDataBits(decoded, spec, maskId);

        if (bits.size() < 12) {
            return {};
        }
        auto readBits = [&bits](std::size_t pos, int count) {
            uint32_t val = 0;
            for (int i = 0; i < count; ++i) {
                val = (val << 1U) | (bits[pos + static_cast<std::size_t>(i)] ? 1U : 0U);
            }
            return val;
        };

        if (const auto mode = readBits(0, 4); mode != 0b0100U) {
            return {};
        }
        const auto length = readBits(4, 8);
        if (12U + length * 8U > static_cast<uint32_t>(bits.size())) {
            return {};
        }
        QByteArray outBytes;
        outBytes.reserve(static_cast<int>(length));
        for (uint32_t i = 0; i < length; ++i) {
            outBytes.append(static_cast<char>(readBits(12 + static_cast<std::size_t>(i) * 8, 8)));
        }
        return QString::fromUtf8(outBytes);
    }
}

QrMatrix QrCodeGenerator::encodeText(const QString& text) {
    QByteArray utf8 = text.toUtf8();
    const VersionSpec* chosen = &kVersionSpecs.back();
    for (const auto& spec : kVersionSpecs) {
        if (const int maxBytes = spec.dataCodewords - 2; utf8.size() <= maxBytes) {
            chosen = &spec;
            break;
        }
    }
    if (const int maxPayload = chosen->dataCodewords - 2; utf8.size() > maxPayload) {
        utf8.truncate(maxPayload);
    }

    std::vector<bool> bits;
    appendBits(bits, 0b0100U, 4);
    appendBits(bits, static_cast<uint32_t>(utf8.size()), 8);
    for (const char ch : utf8) {
        appendBits(bits, static_cast<unsigned char>(ch), 8);
    }

    const int capacityBits = chosen->dataCodewords * 8;
    appendBits(bits, 0, std::min(4, capacityBits - static_cast<int>(bits.size())));
    while ((bits.size() % 8) != 0) {
        bits.push_back(false);
    }

    std::vector<std::byte> dataBytes;
    dataBytes.reserve(static_cast<std::size_t>(chosen->dataCodewords));
    for (std::size_t i = 0; i < bits.size(); i += 8) {
        std::byte b{0};
        for (int j = 0; j < 8; ++j) {
            b = (b << 1) | (bits[i + static_cast<std::size_t>(j)] ? std::byte{1} : std::byte{0});
        }
        dataBytes.push_back(b);
    }
    constexpr std::array<std::byte, 2> kPadBytes = {std::byte{0xEC}, std::byte{0x11}};
    std::size_t padIdx = 0;
    while (static_cast<int>(dataBytes.size()) < chosen->dataCodewords) {
        dataBytes.push_back(kPadBytes[padIdx % 2]);
        ++padIdx;
    }

    const auto ecBytes = rsComputeRemainder(dataBytes, chosen->ecCodewords);
    std::vector<std::byte> allCodewords = dataBytes;
    allCodewords.insert(allCodewords.end(), ecBytes.begin(), ecBytes.end());

    QrBuilder base(chosen->size);
    base.drawFinder(0, 0);
    base.drawFinder(0, chosen->size - 7);
    base.drawFinder(chosen->size - 7, 0);

    for (int i = 8; i < chosen->size - 8; ++i) {
        base.setFunc(6, i, (i % 2) == 0);
        base.setFunc(i, 6, (i % 2) == 0);
    }
    if (chosen->alignCenter > 0) {
        base.drawAlignment(chosen->alignCenter, chosen->alignCenter);
    }
    base.drawFormatBits(0);
    base.placeData(allCodewords);

    int bestPenalty = 1000000;
    QrBuilder best = base;
    for (int m = 0; m < 8; ++m) {
        QrBuilder candidate = base;
        candidate.applyMask(m);
        candidate.drawFormatBits(m);
        if (const int p = candidate.computePenalty(); p < bestPenalty) {
            bestPenalty = p;
            best = std::move(candidate);
        }
    }

    QrMatrix out;
    out.size = best.size;
    out.modules = std::move(best.modules);
    return out;
}

QImage QrCodeGenerator::renderImage(const QString& text, int moduleScale, int quietZone) {
    const QrMatrix qr = encodeText(text);
    const int scale = std::max(2, moduleScale);
    const int qz = std::max(1, quietZone);
    const int imgDim = (qr.size + qz * 2) * scale;

    QImage image(imgDim, imgDim, QImage::Format_RGB32);
    image.fill(Qt::white);

    QPainter painter(&image);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::black);
    for (int r = 0; r < qr.size; ++r) {
        for (int c = 0; c < qr.size; ++c) {
            if (qr.get(r, c)) {
                painter.drawRect((c + qz) * scale, (r + qz) * scale, scale, scale);
            }
        }
    }
    painter.end();
    return image;
}

QString QrCodeGenerator::renderPngDataUri(const QString& text, int moduleScale, int quietZone) {
    const QImage img = renderImage(text, moduleScale, quietZone);
    QByteArray pngBytes;
    QBuffer buffer(&pngBytes);
    buffer.open(QIODevice::WriteOnly);
    img.save(&buffer, "PNG");
    return QString("data:image/png;base64,") + QString::fromLatin1(pngBytes.toBase64());
}

QString QrCodeGenerator::renderSvg(const QString& text, int pixelSize, int quietZone) {
    const QrMatrix qr = encodeText(text);
    const int qz = std::max(1, quietZone);
    const int total = qr.size + qz * 2;

    QString path;
    for (int r = 0; r < qr.size; ++r) {
        for (int c = 0; c < qr.size; ++c) {
            if (qr.get(r, c)) {
                path += QString("M%1,%2h1v1h-1z").arg(c + qz).arg(r + qz);
            }
        }
    }
    return QString(
        "<svg xmlns='http://www.w3.org/2000/svg' width='%1' height='%1' viewBox='0 0 %2 %2' shape-rendering='crispEdges'>"
        "<rect width='100%' height='100%' fill='#ffffff'/>"
        "<path d='%3' fill='#000000'/>"
        "</svg>"
    ).arg(pixelSize).arg(total).arg(path);
}

QString QrCodeGenerator::buildOrderQrPayload(const Order& order) {
    QString serial = order.getDevice() ? order.getDevice()->getSerialNumber().trimmed() : QString("NA");
    serial.replace('|', '/');
    if (serial.size() > 20) {
        serial = serial.left(20);
    }
    return QString("RW|ID:%1|SN:%2|ST:%3|SUM:%4")
        .arg(order.getId())
        .arg(serial)
        .arg(order.getStatusCode())
        .arg(order.calculateTotalCost(), 0, 'f', 2);
}

QString QrCodeGenerator::normalizeScannerLayout(const QString& text) {
    static const auto ruLower = QString::fromUtf8("йцукенгшщзхъфывапролджэячсмитьбюё");
    static const auto enLower = QStringLiteral("qwertyuiop[]asdfghjkl;'zxcvbnm,.`");
    static const auto ruUpper = QString::fromUtf8("ЙЦУКЕНГШЩЗХЪФЫВАПРОЛДЖЭЯЧСМИТЬБЮЁ");
    static const auto enUpper = QStringLiteral("QWERTYUIOP{}ASDFGHJKL:\"ZXCVBNM<>~");

    QString out;
    out.reserve(text.size());
    for (const QChar ch : text) {
        if (const int idx = ruLower.indexOf(ch); idx >= 0) {
            out.append(enLower[idx]);
        } else if (const int idxU = ruUpper.indexOf(ch); idxU >= 0) {
            out.append(enUpper[idxU]);
        } else if (ch == QChar(0x2116)) {
            out.append('#');
        } else if (ch == QChar('\\') || ch == QChar('/')) {
            out.append('|');
        } else if (ch == QChar(',')) {
            out.append('.');
        } else {
            out.append(ch);
        }
    }
    return out;
}

QChar QrCodeGenerator::mapKeyEventToAscii(int key, int nativeScanCode, bool shiftPressed, const QString& fallbackText) {
    switch (nativeScanCode) {
        case 0x02: return shiftPressed ? '!' : '1';
        case 0x03: return shiftPressed ? '@' : '2';
        case 0x04: return shiftPressed ? '#' : '3';
        case 0x05: return shiftPressed ? '$' : '4';
        case 0x06: return shiftPressed ? '%' : '5';
        case 0x07: return shiftPressed ? '^' : '6';
        case 0x08: return shiftPressed ? '&' : '7';
        case 0x09: return shiftPressed ? '*' : '8';
        case 0x0A: return shiftPressed ? '(' : '9';
        case 0x0B: return shiftPressed ? ')' : '0';
        case 0x0C: return shiftPressed ? '_' : '-';
        case 0x0D: return shiftPressed ? '+' : '=';
        case 0x10: return shiftPressed ? 'Q' : 'q';
        case 0x11: return shiftPressed ? 'W' : 'w';
        case 0x12: return shiftPressed ? 'E' : 'e';
        case 0x13: return shiftPressed ? 'R' : 'r';
        case 0x14: return shiftPressed ? 'T' : 't';
        case 0x15: return shiftPressed ? 'Y' : 'y';
        case 0x16: return shiftPressed ? 'U' : 'u';
        case 0x17: return shiftPressed ? 'I' : 'i';
        case 0x18: return shiftPressed ? 'O' : 'o';
        case 0x19: return shiftPressed ? 'P' : 'p';
        case 0x1A: return shiftPressed ? '{' : '[';
        case 0x1B: return shiftPressed ? '}' : ']';
        case 0x1E: return shiftPressed ? 'A' : 'a';
        case 0x1F: return shiftPressed ? 'S' : 's';
        case 0x20: return shiftPressed ? 'D' : 'd';
        case 0x21: return shiftPressed ? 'F' : 'f';
        case 0x22: return shiftPressed ? 'G' : 'g';
        case 0x23: return shiftPressed ? 'H' : 'h';
        case 0x24: return shiftPressed ? 'J' : 'j';
        case 0x25: return shiftPressed ? 'K' : 'k';
        case 0x26: return shiftPressed ? 'L' : 'l';
        case 0x27: return shiftPressed ? ':' : ';';
        case 0x28: return shiftPressed ? '"' : '\'';
        case 0x29: return shiftPressed ? '~' : '`';
        case 0x2B: return shiftPressed ? '|' : '\\';
        case 0x2C: return shiftPressed ? 'Z' : 'z';
        case 0x2D: return shiftPressed ? 'X' : 'x';
        case 0x2E: return shiftPressed ? 'C' : 'c';
        case 0x2F: return shiftPressed ? 'V' : 'v';
        case 0x30: return shiftPressed ? 'B' : 'b';
        case 0x31: return shiftPressed ? 'N' : 'n';
        case 0x32: return shiftPressed ? 'M' : 'm';
        case 0x33: return shiftPressed ? '<' : ',';
        case 0x34: return shiftPressed ? '>' : '.';
        case 0x35: return shiftPressed ? '?' : '/';
        case 0x39: return ' ';
        default: break;
    }
    if (key >= 0x20 && key <= 0x7E) {
        return QChar(key);
    }
    if (!fallbackText.isEmpty()) {
        return normalizeScannerLayout(fallbackText).at(0);
    }
    return QChar();
}

unsigned int QrCodeGenerator::parseOrderIdFromQrPayload(const QString& text) {
    const QString trimmed = normalizeScannerLayout(text.trimmed());
    static const QRegularExpression kRegex(R"(^RW\|ID:(\d+)\b)", QRegularExpression::CaseInsensitiveOption);
    if (const auto match = kRegex.match(trimmed); match.hasMatch()) {
        bool ok = false;
        const unsigned int parsed = match.captured(1).toUInt(&ok);
        return ok ? parsed : 0U;
    }
    return 0U;
}

QString QrCodeGenerator::decodeFromImage(const QImage& image) {
    if (image.isNull() || image.width() < 21 || image.height() < 21) {
        return {};
    }
    const QImage gray = image.convertToFormat(QImage::Format_Grayscale8);
    const PixelBounds bounds = findDarkBounds(gray);
    if (!bounds.valid) {
        return {};
    }
    for (const auto& spec : kVersionSpecs) {
        if (const QString res = tryDecodeVersion(gray, bounds, spec); !res.isEmpty()) {
            return res;
        }
    }
    return {};
}

QString QrCodeGenerator::buildPartQrPayload(const SparePart& part) {
    QString sku = part.getSku().trimmed();
    sku.replace('|', '/');
    if (sku.size() > 20) {
        sku = sku.left(20);
    }
    return QString("RWP|ID:%1|SKU:%2")
        .arg(part.getId())
        .arg(sku);
}

unsigned int QrCodeGenerator::parsePartIdFromQrPayload(const QString& text) {
    const QString trimmed = normalizeScannerLayout(text.trimmed());
    static const QRegularExpression kRegex(R"(^RWP\|ID:(\d+)\b)", QRegularExpression::CaseInsensitiveOption);
    if (const auto match = kRegex.match(trimmed); match.hasMatch()) {
        bool ok = false;
        const unsigned int parsed = match.captured(1).toUInt(&ok);
        return ok ? parsed : 0U;
    }
    return 0U;
}
