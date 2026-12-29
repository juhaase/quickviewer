#pragma once

#include <QCoreApplication>
#include <QSize>
#include <optional>

// Caption data for one displayed spread, in reading order. Both the
// viewer and the options preview can format it without holding pixels.
struct ImageString
{
    Q_DECLARE_TR_FUNCTIONS(ImageString)

public:
    struct Page {
        QString path;
        QString fullPath;
        QSize size;
        qreal scale;
        quint64 fileBytes;
        quint64 bitmapBytes;
    };

    QString volume;
    int index;
    int total;
    Page first;
    std::optional<Page> second;

    QString numbers() const;
    QString format(QStringView pattern, bool rightToLeft) const;
    static QString formatUsage();

private:
    static QString displaySize(quint64 bytes);
};
