#include "../Headers/QrCodeGenerator.h"
#include <QByteArray>
#include <QBuffer>
#include <QPainter>
#include <QRegularExpression>
#include <array>
#include <algorithm>
#include <cstdint>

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

    uint8_t gfMul(uint8_t a, uint8_t b) {
        uint8_t res = 0;
        for (int i = 0; i < 8; ++i) {
            if ((b & 1U) != 0U) {
                res ^= a;
            }
            const bool hiBit = (a & 0x80U) != 0U;
            a = static_cast<uint8_t>(a << 1U);
            if (hiBit) {
                a ^= 0x1DU;
            }
            b = static_cast<uint8_t>(b >> 1U);
        }
        return res;
    }

    std::vector<uint8_t> rsGeneratorPoly(int degree) {
        std::vector<uint8_t> gen(static_cast<std::size_t>(degree), 0);
        gen[static_cast<std::size_t>(degree - 1)] = 1;
        uint8_t root = 1;
        for (int i = 0; i < degree; ++i) {
            for (int j = 0; j < degree; ++j) {
                gen[static_cast<std::size_t>(j)] = gfMul(gen[static_cast<std::size_t>(j)], root);
                if (j + 1 < degree) {
                    gen[static_cast<std::size_t>(j)] ^= gen[static_cast<std::size_t>(j + 1)];
                }
            }
            root = gfMul(root, 2);
        }
        return gen;
    }

    std::vector<uint8_t> rsComputeRemainder(const std::vector<uint8_t>& data, int ecCount) {
        const auto gen = rsGeneratorPoly(ecCount);
        std::vector<uint8_t> rem(static_cast<std::size_t>(ecCount), 0);
        for (uint8_t byte : data) {
            const uint8_t factor = static_cast<uint8_t>(byte ^ rem[0]);
            rem.erase(rem.begin());
            rem.push_back(0);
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
                    const int r = topR + dr;
                    const int c = leftC + dc;
                    const bool inOuter = (dr >= 0 && dr <= 6 && dc >= 0 && dc <= 6);
                    bool dark = false;
                    if (inOuter) {
                        const int dist = std::max(std::abs(dr - 3), std::abs(dc - 3));
                        dark = (dist != 2);
                    }
                    setFunc(r, c, dark);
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
                setFunc(8, i, getBit(i));
            }
            setFunc(8, 7, getBit(6));
            setFunc(8, 8, getBit(7));
            setFunc(7, 8, getBit(8));
            for (int i = 9; i < 15; ++i) {
                setFunc(14 - i, 8, getBit(i));
            }

            for (int i = 0; i < 8; ++i) {
                setFunc(size - 1 - i, 8, getBit(i));
            }
            for (int i = 8; i < 15; ++i) {
                setFunc(8, size - 15 + i, getBit(i));
            }
            setFunc(size - 8, 8, true);
        }

        void placeData(const std::vector<uint8_t>& codewords) {
            std::size_t bitIndex = 0;
            const std::size_t totalBits = codewords.size() * 8;
            for (int right = size - 1; right >= 1; right -= 2) {
                if (right == 6) {
                    right = 5;
                }
                for (int vert = 0; vert < size; ++vert) {
                    for (int j = 0; j < 2; ++j) {
                        const int c = right - j;
                        const bool upward = (((right + 1) & 2) == 0);
                        const int r = upward ? (size - 1 - vert) : vert;
                        const auto idx = static_cast<std::size_t>(r * size + c);
                        if (!isFunc[idx] && bitIndex < totalBits) {
                            const bool dark = ((codewords[bitIndex >> 3] >> (7 - (bitIndex & 7))) & 1U) != 0U;
                            modules[idx] = dark;
                            ++bitIndex;
                        }
                    }
                }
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
            for (int r = 0; r < size; ++r) {
                int runLen = 1;
                for (int c = 1; c < size; ++c) {
                    if (modules[static_cast<std::size_t>(r * size + c)] == modules[static_cast<std::size_t>(r * size + c - 1)]) {
                        ++runLen;
                    } else {
                        if (runLen >= 5) {
                            penalty += 3 + (runLen - 5);
                        }
                        runLen = 1;
                    }
                }
                if (runLen >= 5) {
                    penalty += 3 + (runLen - 5);
                }
            }
            for (int c = 0; c < size; ++c) {
                int runLen = 1;
                for (int r = 1; r < size; ++r) {
                    if (modules[static_cast<std::size_t>(r * size + c)] == modules[static_cast<std::size_t>((r - 1) * size + c)]) {
                        ++runLen;
                    } else {
                        if (runLen >= 5) {
                            penalty += 3 + (runLen - 5);
                        }
                        runLen = 1;
                    }
                }
                if (runLen >= 5) {
                    penalty += 3 + (runLen - 5);
                }
            }
            for (int r = 0; r < size - 1; ++r) {
                for (int c = 0; c < size - 1; ++c) {
                    const bool v = modules[static_cast<std::size_t>(r * size + c)];
                    if (v == modules[static_cast<std::size_t>(r * size + c + 1)] &&
                        v == modules[static_cast<std::size_t>((r + 1) * size + c)] &&
                        v == modules[static_cast<std::size_t>((r + 1) * size + c + 1)]) {
                        penalty += 3;
                    }
                }
            }
            int darkCount = 0;
            for (bool m : modules) {
                if (m) {
                    ++darkCount;
                }
            }
            const int total = size * size;
            const int k = std::abs(darkCount * 20 - total * 10) / total;
            penalty += k * 10;
            return penalty;
        }
    };
}

QrMatrix QrCodeGenerator::encodeText(const QString& text) {
    QByteArray utf8 = text.toUtf8();
    const VersionSpec* chosen = &kVersionSpecs.back();
    for (const auto& spec : kVersionSpecs) {
        const int maxBytes = spec.dataCodewords - 2;
        if (utf8.size() <= maxBytes) {
            chosen = &spec;
            break;
        }
    }
    const int maxPayload = chosen->dataCodewords - 2;
    if (utf8.size() > maxPayload) {
        utf8.truncate(maxPayload);
    }

    std::vector<bool> bits;
    appendBits(bits, 0b0100U, 4);
    appendBits(bits, static_cast<uint32_t>(utf8.size()), 8);
    for (char ch : utf8) {
        appendBits(bits, static_cast<uint8_t>(ch), 8);
    }

    const int capacityBits = chosen->dataCodewords * 8;
    const int terminator = std::min(4, capacityBits - static_cast<int>(bits.size()));
    appendBits(bits, 0, terminator);
    while ((bits.size() % 8) != 0) {
        bits.push_back(false);
    }

    std::vector<uint8_t> dataBytes;
    dataBytes.reserve(static_cast<std::size_t>(chosen->dataCodewords));
    for (std::size_t i = 0; i < bits.size(); i += 8) {
        uint8_t b = 0;
        for (int j = 0; j < 8; ++j) {
            b = static_cast<uint8_t>((b << 1) | (bits[i + static_cast<std::size_t>(j)] ? 1U : 0U));
        }
        dataBytes.push_back(b);
    }
    constexpr std::array<uint8_t, 2> kPadBytes = {0xECU, 0x11U};
    std::size_t padIdx = 0;
    while (static_cast<int>(dataBytes.size()) < chosen->dataCodewords) {
        dataBytes.push_back(kPadBytes[padIdx % 2]);
        ++padIdx;
    }

    const auto ecBytes = rsComputeRemainder(dataBytes, chosen->ecCodewords);
    std::vector<uint8_t> allCodewords = dataBytes;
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

    int bestMask = 0;
    int bestPenalty = 1000000;
    QrBuilder best = base;
    for (int m = 0; m < 8; ++m) {
        QrBuilder candidate = base;
        candidate.applyMask(m);
        candidate.drawFormatBits(m);
        const int p = candidate.computePenalty();
        if (p < bestPenalty) {
            bestPenalty = p;
            bestMask = m;
            best = std::move(candidate);
        }
    }
    (void)bestMask;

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
    static const QString ruLower = QString::fromUtf8("йцукенгшщзхъфывапролджэячсмитьбю");
    static const QString enLower = QStringLiteral("qwertyuiop[]asdfghjkl;'zxcvbnm,.");
    static const QString ruUpper = QString::fromUtf8("ЙЦУКЕНГШЩЗХЪФЫВАПРОЛДЖЭЯЧСМИТЬБЮ");
    static const QString enUpper = QStringLiteral("QWERTYUIOP{}ASDFGHJKL:\"ZXCVBNM<>");

    QString out;
    out.reserve(text.size());
    for (const QChar ch : text) {
        if (const int idx = ruLower.indexOf(ch); idx >= 0) {
            out.append(enLower[idx]);
        } else if (const int idxU = ruUpper.indexOf(ch); idxU >= 0) {
            out.append(enUpper[idxU]);
        } else if (ch == QChar(0x2116)) {
            out.append('#');
        } else if (ch == QChar('\\')) {
            out.append('|');
        } else {
            out.append(ch);
        }
    }
    return out;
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
        return {};
    }
    const int threshold = (minLum + maxLum) / 2;

    int minX = w;
    int maxX = -1;
    int minY = h;
    int maxY = -1;
    for (int y = 0; y < h; ++y) {
        const auto* line = gray.constScanLine(y);
        for (int x = 0; x < w; ++x) {
            if (static_cast<int>(line[x]) < threshold) {
                minX = std::min(minX, x);
                maxX = std::max(maxX, x);
                minY = std::min(minY, y);
                maxY = std::max(maxY, y);
            }
        }
    }
    if (maxX <= minX || maxY <= minY) {
        return {};
    }

    const int boxW = maxX - minX + 1;
    const int boxH = maxY - minY + 1;

    for (const auto& spec : kVersionSpecs) {
        const int dim = spec.size;
        const double cellX = static_cast<double>(boxW) / static_cast<double>(dim);
        const double cellY = static_cast<double>(boxH) / static_cast<double>(dim);
        if (cellX < 1.0 || cellY < 1.0) {
            continue;
        }

        QrBuilder decoded(dim);
        for (int r = 0; r < dim; ++r) {
            const int py = std::clamp(minY + static_cast<int>((static_cast<double>(r) + 0.5) * cellY), 0, h - 1);
            const auto* line = gray.constScanLine(py);
            for (int c = 0; c < dim; ++c) {
                const int px = std::clamp(minX + static_cast<int>((static_cast<double>(c) + 0.5) * cellX), 0, w - 1);
                decoded.modules[static_cast<std::size_t>(r * dim + c)] = (static_cast<int>(line[px]) < threshold);
            }
        }

        bool finderOk = true;
        auto checkFinder = [&decoded](int topR, int leftC) {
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
        };

        if (!checkFinder(0, 0) || !checkFinder(0, dim - 7) || !checkFinder(dim - 7, 0)) {
            finderOk = false;
        }
        if (!finderOk) {
            continue;
        }

        int fmtBits = 0;
        auto readMod = [&decoded](int r, int c) {
            return decoded.modules[static_cast<std::size_t>(r * decoded.size + c)] ? 1 : 0;
        };
        for (int i = 0; i <= 5; ++i) {
            fmtBits |= (readMod(8, i) << i);
        }
        fmtBits |= (readMod(8, 7) << 6);
        fmtBits |= (readMod(8, 8) << 7);
        fmtBits |= (readMod(7, 8) << 8);
        for (int i = 9; i < 15; ++i) {
            fmtBits |= (readMod(14 - i, 8) << i);
        }
        const int unmaskedFmt = fmtBits ^ 0x5412;
        const int maskId = (unmaskedFmt >> 10) & 0x7;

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
        for (int right = dim - 1; right >= 1; right -= 2) {
            if (right == 6) {
                right = 5;
            }
            for (int vert = 0; vert < dim; ++vert) {
                for (int j = 0; j < 2; ++j) {
                    const int c = right - j;
                    const bool upward = (((right + 1) & 2) == 0);
                    const int r = upward ? (dim - 1 - vert) : vert;
                    const auto idx = static_cast<std::size_t>(r * dim + c);
                    if (!maskHelper.isFunc[idx]) {
                        bool dark = decoded.modules[idx];
                        if (maskCondition(maskId, r, c)) {
                            dark = !dark;
                        }
                        bits.push_back(dark);
                    }
                }
            }
        }

        if (bits.size() < 12) {
            continue;
        }
        auto readBits = [&bits](std::size_t pos, int count) {
            uint32_t val = 0;
            for (int i = 0; i < count; ++i) {
                val = (val << 1U) | (bits[pos + static_cast<std::size_t>(i)] ? 1U : 0U);
            }
            return val;
        };

        const uint32_t mode = readBits(0, 4);
        if (mode != 0b0100U) {
            continue;
        }
        const uint32_t length = readBits(4, 8);
        if (12U + length * 8U > static_cast<uint32_t>(bits.size())) {
            continue;
        }
        QByteArray outBytes;
        outBytes.reserve(static_cast<int>(length));
        for (uint32_t i = 0; i < length; ++i) {
            outBytes.append(static_cast<char>(readBits(12 + static_cast<std::size_t>(i) * 8, 8)));
        }
        return QString::fromUtf8(outBytes);
    }

    return {};
}
