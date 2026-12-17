#ifndef CSVSERVICE_H
#define CSVSERVICE_H

#include "Storage.h"
#include "AccountingLedger.h"
#include <QString>
#include <vector>

struct PartImportResult {
    int added = 0;
    int updated = 0;
    int skipped = 0;
};

class CsvService {
public:
    static void exportOrdersCsv(const Storage& storage, const std::vector<Order>& orders, const QString& filePath);
    static void exportPartsCsv(const Storage& storage, const QString& filePath);
    static void exportAccountingCsv(const Storage& storage, const AccountingLedger& ledger, const QString& filePath);
    static PartImportResult importPartsCsv(Storage& storage, const QString& filePath);
};

#endif
