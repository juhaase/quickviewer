#pragma once

#include <QStringList>

namespace ImageFormats {
// The Qt plugin search path is fixed before the first reader is opened.
// Discover it once per process, including when catalog workers get here first.
const QStringList &extensions();
bool isImage(const QString &path);
bool hasRawMetadata(const QString &path);

QByteArray hint(const QString &path);
QByteArray pageHint(const QString &path);
inline constexpr char turboJpeg[] = "turbojpeg";
}
