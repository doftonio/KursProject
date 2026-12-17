#include "../headers/AccountingChartWidget.h"
#include <QPainter>
#include <QPainterPath>
#include <QFontMetrics>
#include <algorithm>
#include <array>

AccountingChartWidget::AccountingChartWidget(QWidget* parent)
    : QWidget(parent) {
    setMinimumHeight(175);
    setMaximumHeight(220);
}

void AccountingChartWidget::setData(const AccountingSummary& newSummary, const std::vector<Master>& newMasters) {
    summary = newSummary;
    masters = newMasters;
    update();
}

void AccountingChartWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const bool isNight = palette().window().color().lightness() < 128;
    const QColor cardBg = isNight ? QColor("#1B202B") : QColor("#FFFFFF");
    const QColor borderCol = isNight ? QColor("#2E3748") : QColor("#CBD5E1");
    const QColor textCol = isNight ? QColor("#E2E8F0") : QColor("#1E293B");
    const QColor mutedCol = isNight ? QColor("#94A3B8") : QColor("#64748B");
    const QColor gridCol = isNight ? QColor("#2A3345") : QColor("#E2E8F0");
    const QColor trackCol = isNight ? QColor("#262D3D") : QColor("#E2E8F0");

    const QRectF full = rect().adjusted(1, 1, -1, -1);
    p.setPen(QPen(borderCol, 1.0));
    p.setBrush(cardBg);
    p.drawRoundedRect(full, 6, 6);

    const qreal splitX = full.left() + full.width() * 0.50;
    p.setPen(QPen(gridCol, 1.0));
    p.drawLine(QPointF(splitX, full.top() + 12), QPointF(splitX, full.bottom() - 12));

    QFont titleFont = font();
    titleFont.setBold(true);
    titleFont.setPointSize(9);

    QFont labelFont = font();
    labelFont.setPointSize(8);

    const QRectF leftRect(full.left() + 14, full.top() + 10, splitX - full.left() - 28, full.height() - 20);
    p.setFont(titleFont);
    p.setPen(textCol);
    p.drawText(QRectF(leftRect.left(), leftRect.top(), leftRect.width(), 20), Qt::AlignLeft | Qt::AlignVCenter, "Финансовые показатели (BYN)");

    const QRectF plotRect(leftRect.left() + 6, leftRect.top() + 34, leftRect.width() - 12, leftRect.height() - 56);
    struct BarItem {
        QString label;
        double value;
        QColor color;
    };
    const std::array<BarItem, 3> bars = {{
        {"Доход", summary.grossRevenue, QColor("#2563EB")},
        {"Расходы", summary.totalExpenses, QColor("#F59E0B")},
        {"Прибыль", std::max(0.0, summary.netIncome), summary.netIncome >= 0.0 ? QColor("#10B981") : QColor("#EF4444")}
    }};

    double maxVal = 1.0;
    for (const auto& b : bars) {
        maxVal = std::max(maxVal, std::abs(b.value));
    }

    p.setPen(QPen(gridCol, 1.0, Qt::DashLine));
    for (int i = 0; i <= 3; ++i) {
        const qreal gy = plotRect.bottom() - (plotRect.height() * i / 3.0);
        p.drawLine(QPointF(plotRect.left(), gy), QPointF(plotRect.right(), gy));
    }

    const qreal slotW = plotRect.width() / static_cast<qreal>(bars.size());
    const qreal barW = std::min(68.0, slotW * 0.56);
    p.setFont(labelFont);

    for (std::size_t i = 0; i < bars.size(); ++i) {
        const auto& item = bars[i];
        const qreal cx = plotRect.left() + slotW * (static_cast<qreal>(i) + 0.5);
        const qreal ratio = std::clamp(std::abs(item.value) / maxVal, 0.0, 1.0);
        const qreal h = std::max(3.0, plotRect.height() * ratio);
        const QRectF bRect(cx - barW / 2.0, plotRect.bottom() - h, barW, h);

        p.setPen(Qt::NoPen);
        p.setBrush(item.color);
        p.drawRoundedRect(bRect, 4, 4);

        const double displayVal = (i == 2) ? summary.netIncome : item.value;
        p.setPen(textCol);
        p.drawText(QRectF(cx - slotW / 2.0, bRect.top() - 18, slotW, 16), Qt::AlignCenter, QString::number(displayVal, 'f', 0));
        p.setPen(mutedCol);
        p.drawText(QRectF(cx - slotW / 2.0, plotRect.bottom() + 4, slotW, 18), Qt::AlignCenter, item.label);
    }

    const QRectF rightRect(splitX + 14, full.top() + 10, full.right() - splitX - 28, full.height() - 20);
    p.setFont(titleFont);
    p.setPen(textCol);
    p.drawText(QRectF(rightRect.left(), rightRect.top(), rightRect.width(), 20), Qt::AlignLeft | Qt::AlignVCenter, "Загрузка работников");

    p.setFont(labelFont);
    if (masters.empty()) {
        p.setPen(mutedCol);
        p.drawText(rightRect.adjusted(0, 26, 0, 0), Qt::AlignCenter, "Нет данных о работниках");
        return;
    }

    const std::size_t shown = std::min<std::size_t>(masters.size(), 5);
    const qreal availH = rightRect.height() - 30;
    const qreal rowH = availH / static_cast<qreal>(shown);
    const qreal labelW = 115.0;
    const qreal countW = 44.0;
    const qreal trackW = std::max(40.0, rightRect.width() - labelW - countW - 12);

    for (std::size_t i = 0; i < shown; ++i) {
        const auto& m = masters[i];
        const qreal ry = rightRect.top() + 28 + static_cast<qreal>(i) * rowH;
        const qreal cy = ry + rowH * 0.5;

        const QString surname = m.getName().section(' ', 0, 0);
        p.setPen(textCol);
        p.drawText(QRectF(rightRect.left(), cy - 10, labelW, 20), Qt::AlignLeft | Qt::AlignVCenter, surname);

        const qreal barH = std::min(12.0, rowH * 0.45);
        const QRectF tRect(rightRect.left() + labelW + 4, cy - barH / 2.0, trackW, barH);
        p.setPen(Qt::NoPen);
        p.setBrush(trackCol);
        p.drawRoundedRect(tRect, barH / 2.0, barH / 2.0);

        const double ratio = std::clamp(static_cast<double>(m.getActiveOrdersCount()) / static_cast<double>(Master::maxOrdersPerMaster), 0.0, 1.0);
        if (ratio > 0.0) {
            QColor fillCol("#10B981");
            if (ratio >= 0.9) {
                fillCol = QColor("#EF4444");
            } else if (ratio >= 0.6) {
                fillCol = QColor("#F59E0B");
            }
            const QRectF fRect(tRect.left(), tRect.top(), std::max(barH, trackW * ratio), barH);
            p.setBrush(fillCol);
            p.drawRoundedRect(fRect, barH / 2.0, barH / 2.0);
        }

        p.setPen(mutedCol);
        p.drawText(
            QRectF(tRect.right() + 6, cy - 10, countW, 20),
            Qt::AlignRight | Qt::AlignVCenter,
            QString("%1/%2").arg(m.getActiveOrdersCount()).arg(Master::maxOrdersPerMaster)
        );
    }
}
