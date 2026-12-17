#ifndef QRPREVIEWDIALOG_H
#define QRPREVIEWDIALOG_H

#include "../../Headers/Order.h"
#include <QDialog>
#include <QImage>
#include <QString>

class QrPreviewDialog : public QDialog {
    Q_OBJECT

private:
    unsigned int orderId;
    QString payload;
    QImage qrImage;

private slots:
    void onCopyPayload();
    void onSavePng();

public:
    explicit QrPreviewDialog(const Order& order, QWidget* parent = nullptr);
    ~QrPreviewDialog() override = default;
};

#endif
