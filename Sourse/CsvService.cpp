#include "../Headers/CsvService.h"
#include "../Exeptions/FileStorageException.h"
#include "../Exeptions/AppException.h"
#include <QFile>
#include <QTextStream>
#include <QStringConverter>
#include <QStringList>
#include <algorithm>
#include <array>
#include <ranges>

namespace {
    QString escapeCsvField(const QString& value) {
        QString out = value;
        out.replace("\r\n", " ");
        out.replace('\n', ' ');
        out.replace('\r', ' ');
        if (out.contains(';') || out.contains('"') || out.contains(',')) {
            out.replace('"', "\"\"");
            return '"' + out + '"';
        }
        return out;
    }

    QStringList parseCsvLine(const QString& line, QChar delimiter) {
        QStringList fields;
        QString current;
        bool inQuotes = false;
        bool prevQuote = false;

        for (const QChar ch : line) {
            if (prevQuote) {
                prevQuote = false;
                if (ch == '"') {
                    current.append('"');
                    continue;
                }
                inQuotes = false;
            }
            if (ch == '"') {
                if (inQuotes) {
                    prevQuote = true;
                } else {
                    inQuotes = true;
                }
                continue;
            }
            if (!inQuotes && ch == delimiter) {
                fields.push_back(current.trimmed());
                current.clear();
                continue;
            }
            current.append(ch);
        }
        fields.push_back(current.trimmed());
        return fields;
    }

    void writeUtf8BomLines(const QString& filePath, const QStringList& lines) {
        QFile file(filePath);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            throw FileStorageException("Cannot open CSV file for writing: " + filePath.toStdString());
        }
        constexpr std::array<char, 3> kUtf8Bom = {static_cast<char>(0xEF), static_cast<char>(0xBB), static_cast<char>(0xBF)};
        file.write(kUtf8Bom.data(), static_cast<qint64>(kUtf8Bom.size()));
        QTextStream out(&file);
        out.setEncoding(QStringConverter::Utf8);
        for (const auto& line : lines) {
            out << line << "\n";
        }
        out.flush();
        file.close();
    }

    bool startsWithUtf8Bom(const QByteArray& raw) {
        return raw.size() >= 3 &&
               static_cast<unsigned char>(raw[0]) == 0xEFU &&
               static_cast<unsigned char>(raw[1]) == 0xBBU &&
               static_cast<unsigned char>(raw[2]) == 0xBFU;
    }
}

void CsvService::exportOrdersCsv(const Storage& storage, const std::vector<Order>& orders, const QString& filePath) {
    QStringList lines;
    lines << "ID;Дата приёма;Клиент;Телефон;Категория;Модель;Серийный номер;Работник;Статус;Стоимость работ (BYN);Запчасти (BYN);Итого (BYN)";
    for (const auto& o : orders) {
        const Client* c = storage.findClientById(o.getClientId());
        const Master* m = storage.findMasterById(o.getMasterId());
        const Device* d = o.getDevice();
        const QStringList row = {
            QString::number(o.getId()),
            escapeCsvField(o.getDateReceived()),
            escapeCsvField(c ? c->getName() : "Неизвестен"),
            escapeCsvField(c ? c->getPhone() : ""),
            escapeCsvField(d ? d->getCategory() : ""),
            escapeCsvField(d ? d->getModel() : ""),
            escapeCsvField(d ? d->getSerialNumber() : ""),
            escapeCsvField(m ? m->getName() : ""),
            escapeCsvField(o.getStatusText()),
            QString::number(o.getLaborCost(), 'f', 2).replace('.', ','),
            QString::number(o.calculatePartsCost(), 'f', 2).replace('.', ','),
            QString::number(o.calculateTotalCost(), 'f', 2).replace('.', ',')
        };
        lines << row.join(';');
    }
    writeUtf8BomLines(filePath, lines);
}

void CsvService::exportPartsCsv(const Storage& storage, const QString& filePath) {
    QStringList lines;
    lines << "SKU;Наименование;Остаток;Цена (BYN)";
    for (const auto& p : storage.getParts()) {
        const QStringList row = {
            escapeCsvField(p.getSku()),
            escapeCsvField(p.getName()),
            QString::number(p.getQuantity()),
            QString::number(p.getPrice(), 'f', 2).replace('.', ',')
        };
        lines << row.join(';');
    }
    writeUtf8BomLines(filePath, lines);
}

void CsvService::exportAccountingCsv(const Storage& storage, const AccountingLedger& ledger, const QString& filePath) {
    QStringList lines;
    lines << "ID;ФИО работника;Должность;Оклад (BYN);Сдельно (BYN);Ставка;Итого к выплате (BYN)";

    const auto payroll = ledger.buildPayrollList(storage);
    const auto& staffCfg = ledger.getStaffEmployees();
    for (const auto& emp : payroll) {
        double fixedVal = 0.0;
        double pieceVal = 0.0;
        if (auto found = std::ranges::find_if(staffCfg, [&emp](const StaffEmployee& s) {
                return s.getId() == emp->getId();
            }); found != staffCfg.end()) {
            fixedVal = found->getBaseSalary();
        }
        if (const auto* me = dynamic_cast<const MasterEmployee*>(emp.get()); me != nullptr) {
            pieceVal = me->getPieceworkEarnings();
        }
        const double total = (fixedVal + pieceVal) * emp->getRateMultiplier();
        const QStringList row = {
            QString::number(emp->getId()),
            escapeCsvField(emp->getName()),
            escapeCsvField(emp->getPosition()),
            QString::number(fixedVal, 'f', 2).replace('.', ','),
            QString::number(pieceVal, 'f', 2).replace('.', ','),
            QString::number(emp->getRateMultiplier(), 'f', 2).replace('.', ','),
            QString::number(total, 'f', 2).replace('.', ',')
        };
        lines << row.join(';');
    }

    const AccountingSummary sum = ledger.calculateSummary(storage);
    lines << "";
    lines << "Показатель;Значение (BYN)";
    lines << QString("Валовый доход;%1").arg(QString::number(sum.grossRevenue, 'f', 2).replace('.', ','));
    lines << QString("Расходы на запчасти;%1").arg(QString::number(sum.partsExpense, 'f', 2).replace('.', ','));
    lines << QString("Сдельная часть;%1").arg(QString::number(sum.mastersPayroll, 'f', 2).replace('.', ','));
    lines << QString("Оклады и ставки;%1").arg(QString::number(sum.staffPayroll, 'f', 2).replace('.', ','));
    lines << QString("Общие расходы;%1").arg(QString::number(sum.totalExpenses, 'f', 2).replace('.', ','));
    lines << QString("Чистая прибыль;%1").arg(QString::number(sum.netIncome, 'f', 2).replace('.', ','));

    writeUtf8BomLines(filePath, lines);
}

PartImportResult CsvService::importPartsCsv(Storage& storage, const QString& filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        throw FileStorageException("Cannot open CSV file for reading: " + filePath.toStdString());
    }
    QByteArray raw = file.readAll();
    file.close();
    if (startsWithUtf8Bom(raw)) {
        raw.remove(0, 3);
    }

    const QString text = QString::fromUtf8(raw);
    const QStringList lines = text.split('\n', Qt::SkipEmptyParts);
    PartImportResult result;

    bool firstLine = true;
    for (QString line : lines) {
        line = line.trimmed();
        if (line.isEmpty()) {
            continue;
        }
        const QChar delimiter = line.contains(';') ? QChar(';') : QChar(',');
        const QStringList cols = parseCsvLine(line, delimiter);
        if (firstLine) {
            firstLine = false;
            if (!cols.isEmpty() && (cols[0].compare("SKU", Qt::CaseInsensitive) == 0 || cols[0].compare("Артикул", Qt::CaseInsensitive) == 0)) {
                continue;
            }
        }
        if (cols.size() < 4) {
            ++result.skipped;
            continue;
        }

        const QString sku = cols[0].trimmed().toUpper();
        const QString name = cols[1].trimmed();
        bool okQty = false;
        bool okPrice = false;
        const int qty = cols[2].toInt(&okQty);
        QString priceStr = cols[3];
        priceStr.replace(',', '.');
        const double price = priceStr.toDouble(&okPrice);
        if (!okQty || !okPrice || sku.isEmpty() || name.isEmpty() || qty < 0 || price <= 0.0) {
            ++result.skipped;
            continue;
        }

        try {
            if (const SparePart* existing = storage.findPartBySku(sku); existing != nullptr) {
                storage.updatePartDetails(existing->getId(), name, qty, price);
                ++result.updated;
            } else {
                storage.addPart(sku, name, qty, price);
                ++result.added;
            }
        } catch (const AppException&) {
            ++result.skipped;
        }
    }
    return result;
}
