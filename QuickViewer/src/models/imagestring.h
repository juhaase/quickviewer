#ifndef IMAGESTRING_H
#define IMAGESTRING_H

#include <QtCore>

#include "pagecontent.h"
#include "pagemanager.h"

struct ViewerProfile;

/**
 * @brief The ImageString class
 * Return outline information of the currently displayed image as text.
 *
 * These information are input as PageManager and PageContent,
 *  and are outputted as a model format character string dedicated to them.
 */
class ImageString : QObject
{
    Q_OBJECT
public:
    explicit ImageString(const ViewerProfile &profile) : m_profile(profile) {}
    void initialize(PageManagerProtocol* pm, PageContentProtocol* view);

    QString getTitleBarText();
    QString getStatusBarText();
    QString getFormatUsage();
    QString formatString(QString fmt);

private:
    const ViewerProfile &m_profile;
    PageManagerProtocol *m_pageManager = nullptr;
    const DisplayPages *m_pages = nullptr;
};



#endif // IMAGESTRING_H
