#pragma once

#include <QByteArrayView>
#include <QSizeF>

class QImage;

// Original pixels per inch on each axis. An empty size means no physical units.
namespace PrintResolution {
QSizeF fromTiff(QByteArrayView tiff);
QSizeF fromJfif(QByteArrayView segment);
QSizeF fromImage(QByteArrayView bytes, const QImage &decoded);
}
