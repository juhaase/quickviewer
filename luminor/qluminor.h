#pragma once

#include <QImage>

namespace QLuminor {
QImage toLuminor(const QImage &src, float brightness, float contrast, float gamma);
}
