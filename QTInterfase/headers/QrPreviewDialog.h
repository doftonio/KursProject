#ifndef QRPREVIEWDIALOG_H
#define QRPREVIEWDIALOG_H

#include "../../Headers/Order.h"
#include "../../Headers/SparePart.h"
#include <QDialog>
#include <QImage>
#include <QString>

class QrPreviewDialog : public QDialog {
    Q_OBJECT

private:
    QString titleText;
    QString filePrefix;
    QString payload;
    QImage qrImage;

    void buildUi();

private slots:
    void onCopyPayload();
    void onSavePng();
    void onPrintQr();

public:
    explicit QrPreviewDialog(const Order& order, QWidget* parent = nullptr);
    explicit QrPreviewDialog(const SparePart& part, QWidget* parent = nullptr);
    ~QrPreviewDialog() override = default;
};

#endif
