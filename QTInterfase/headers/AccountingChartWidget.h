#ifndef ACCOUNTINGCHARTWIDGET_H
#define ACCOUNTINGCHARTWIDGET_H

#include "../../Headers/AccountingLedger.h"
#include "../../Headers/Master.h"
#include <QWidget>
#include <vector>

class AccountingChartWidget : public QWidget {
    Q_OBJECT

private:
    AccountingSummary summary;
    std::vector<Master> masters;

protected:
    void paintEvent(QPaintEvent* event) override;

public:
    explicit AccountingChartWidget(QWidget* parent = nullptr);
    ~AccountingChartWidget() override = default;

    void setData(const AccountingSummary& newSummary, const std::vector<Master>& newMasters);
};

#endif
