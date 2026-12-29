#include "catalogtitle.h"
#include <utility>

// In "[Publisher(Author)] Title (tag)" the first bracketed group stays
// in the title. A leading '#' makes the last prefix group the byline.
CatalogTitle CatalogTitle::parse(QStringView fileName)
{
    CatalogTitle title;
    title.name.reserve(fileName.size());
    QString stack = " "; // Sentinel for plain text and unmatched closers.
    QString tag;
    bool prefixed = false;
    bool hasByline = false;
    TagKind kind = TagKind::Label;
    auto add = [&](QString name, TagKind type) {
        title.tags.append(TagRecord{std::move(name), type});
    };
    for (qsizetype index = 0; index < fileName.size(); ++index) {
        const auto c = fileName.at(index);
        const auto context = stack.back();
        switch (c.unicode()) {
        case '#':
            if (index == 0) {
                prefixed = true;
                stack += c;
            } else if (context == '#') {
                tag += c;
            } else {
                title.name += c;
            }
            break;
        case '[':
            stack += c;
            if (!tag.isEmpty()) {
                add(tag.startsWith('[') ? tag.mid(1, tag.size() - 2) : tag, kind);
                tag.clear();
            }
            kind = prefixed ? TagKind::Label : TagKind::Publisher;
            tag += c;
            break;
        case ']':
            if (stack.size() == 1)
                break;
            stack.chop(1);
            tag += c;
            if (!prefixed && !hasByline) {
                title.name += tag;
                add(tag.mid(1, tag.size() - 2), kind);
                kind = TagKind::Label;
                tag.clear();
                hasByline = true;
            }
            break;
        case '(':
            if (context == '[' && tag.size() >= 2) {
                add(tag.mid(1), TagKind::Publisher);
                kind = TagKind::Byline;
                tag += c;
            } else {
                tag.clear();
                if (context == '#') {
                    stack.chop(1);
                    prefixed = false;
                }
                stack += c;
            }
            break;
        case ')':
            if (stack.size() == 1)
                break;
            if (context == '[') {
                add(tag.mid(tag.indexOf('(') + 1), TagKind::Author);
                tag += c;
            } else {
                if (!tag.isEmpty())
                    add(std::exchange(tag, {}), TagKind::Label);
                stack.chop(1);
            }
            break;
        default:
            if (context == '[') {
                tag += c;
            } else if (context == '#') {
                if (c == ' ')
                    stack.chop(1);
                else
                    tag += c;
            } else if (prefixed && c != ' ' && !tag.isEmpty()) {
                add(tag.mid(1, tag.size() - 2), tag.indexOf('(') > 0 ? TagKind::Byline : TagKind::Publisher);
                title.name += tag;
                title.name += ' ';
                title.name += c;
                tag.clear();
                prefixed = false;
            } else if (context == '(') {
                tag += c;
            } else {
                title.name += c;
            }
        }
    }
    title.name = std::move(title.name).trimmed();
    return title;
}
