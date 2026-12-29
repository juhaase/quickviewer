#include "imagestring.h"
#include <QFileInfo>
#include <utility>

static void addString(QStringList& tags, QString key, QString value)
{
    tags << "<tr><th>" << key << "</th><td>-</td><td>" << value << "</td></tr>";
}


QString ImageString::formatUsage()
{
    QStringList tags = {"<table>"};
    addString(tags, "%v", tr("Volume name (only folder/archive name), e.g. 'Sample Book')", "Format tag of text displayed in title bar and status bar"));
    addString(tags, "%V", tr("Volume full path, e.g. 'C:/Users/qv/Desktop/Sample Book'", "Format tag of text displayed in title bar and status bar"));
    addString(tags, "%p", tr("Image file name (only file name), e.g. 'page01.jpg'", "Format tag of text displayed in title bar and status bar"));
    addString(tags, "%P", tr("Image file path in volume, e.g. 'subpath/page01.jpg'", "Format tag of text displayed in title bar and status bar"));
    addString(tags, "%Q", tr("Image file full path in volume, e.g. 'C:/Users/qv/Desktop/Sample Book/subpath/page01.jpg'", "Format tag of text displayed in title bar and status bar"));
    addString(tags, "%s", tr("Image size, e.g. '1920x1080'", "Format tag of text displayed in title bar and status bar"));
    addString(tags, "%m", tr("Display magnification of image, e.g. '25%'", "Format tag of text displayed in title bar and status bar"));
    addString(tags, "%f", tr("Image file size with usefull, e.g. '63.23 KB'", "Format tag of text displayed in title bar and status bar"));
    addString(tags, "%F", tr("Image file size as correct number of bytes, e.g. '1,154,340 Bytes'", "Format tag of text displayed in title bar and status bar"));
    addString(tags, "%b", tr("Image bitmap size with useful, e.g. '1.59 MB'", "Format tag of text displayed in title bar and status bar"));
    addString(tags, "%n", tr("Current page number of the volume e.g. '33/100' or '33-34/100'", "Format tag of text displayed in title bar and status bar"));
    addString(tags, "%2", tr("Second image format separator(when 2 page spread viewing is valid)", "Format tag of text displayed in title bar and status bar"));
    tags << "</table>";
    return tags.join("");
}

QString ImageString::numbers() const
{
    return second ? QString("%1-%2/%3").arg(index + 1).arg(index + 2).arg(total)
                  : QString("%1/%2").arg(index + 1).arg(total);
}

QString ImageString::displaySize(quint64 bytes)
{
    if (bytes < 1024)
        return tr("%1 Bytes").arg(bytes);
    if (bytes < 1024 * 1024)
        return tr("%1 KB").arg(bytes / 1024.0, 0, 'f', 2);
    return tr("%1 MB").arg(bytes / (1024.0 * 1024), 0, 'f', 2);
}

QString ImageString::format(QStringView pattern, bool rightToLeft) const
{
    const Page *page = &first;
    const Page *next = second ? &*second : nullptr;
    if (next && rightToLeft)
        std::swap(page, next);

    QString result;
    result.reserve(pattern.size());
    while (!pattern.isEmpty()) {
        const auto pos = pattern.indexOf(u'%');
        if (pos < 0 || pos + 1 == pattern.size()) {
            result += pattern;
            break;
        }
        result += pattern.first(pos);
        const auto tag = pattern[pos + 1];
        pattern = pattern.sliced(pos + 2);
        switch (tag.unicode()) {
        case u'v': result += QFileInfo(volume).fileName(); break;
        case u'V': result += volume; break;
        case u'p': result += QFileInfo(page->path).fileName(); break;
        case u'P': result += page->path; break;
        case u'Q': result += page->fullPath; break;
        case u's': result += QString("%1x%2").arg(page->size.width()).arg(page->size.height()); break;
        case u'm': result += QString::number(int(100 * page->scale)) + u'%'; break;
        case u'f': result += displaySize(page->fileBytes); break;
        case u'F': result += tr("%L1 Bytes").arg(page->fileBytes); break;
        case u'b': result += displaySize(page->bitmapBytes); break;
        case u'n': result += numbers(); break;
        case u'2':
            if (!next)
                return result;
            page = std::exchange(next, nullptr);
            break;
        default: result += u'%'; result += tag; break;
        }
    }
    return result;
}
