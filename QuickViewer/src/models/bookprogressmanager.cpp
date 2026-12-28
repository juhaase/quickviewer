
#include "bookprogressmanager.h"
#include "qvapplication.h"

BookProgressManager::BookProgressManager(QObject *parent)
    : QObject(parent)
{
    m_initial = QtConcurrent::run(&BookProgressManager::initializeAsync);
}

static QString getProgressIniPath()
{
    return qApp->getFilePathOfApplicationSetting(PROGRESS_INI);
}


void BookProgressManager::save()
{
    QSettings settings(getProgressIniPath(), QSettings::IniFormat, this);
    //settings.setIniCodec(QTextCodec::codecForName("UTF-8"));

    const auto &current = books();
    QSet<QString> titles;
    for (const BookProgress &book : current) {
        QString group = QString("Volume_%1").arg(titles.size()+1,4,10,QChar('0'));
        settings.beginGroup(group);
        settings.setValue("Title", book.Title);
        settings.setValue("Path", book.Path);
        settings.setValue("CurrenPage", book.CurrenPage);
        settings.setValue("Pages", book.Pages);
        settings.setValue("Current", book.Current);
        settings.setValue("Completed", book.Completed);
        settings.endGroup();
        titles << group;
    }
    // After skipping incomplete or duplicate records, a later old copy can
    // shadow the freshly saved position. Leave unrelated settings untouched.
    for (const auto &group : settings.childGroups()) {
        if (group.startsWith("Volume_") && !titles.contains(group)
                && current.contains(QDir::fromNativeSeparators(settings.value(group + "/Path").toString())))
            settings.remove(group);
    }
    settings.sync();
}

BookProgressManager::BookProgressMap BookProgressManager::initializeAsync()
{
    QSettings settings(getProgressIniPath(), QSettings::IniFormat);
    //settings.setIniCodec(QTextCodec::codecForName("UTF-8"));

    BookProgressMap result;
    QStringList groups = settings.childGroups();
    foreach(const QString g, groups) {
        settings.beginGroup(g);
        QString path = settings.value("Path", "").toString();
        QString title = settings.value("Title", "").toString();
        QString currentPage = settings.value("CurrenPage", "").toString();
        int pages = settings.value("Pages", 0).toInt();
        int current = settings.value("Current", 0).toInt();
        bool completed = settings.value("Completed", false).toBool();
        settings.endGroup();
        if (path.isEmpty() || pages <= 0 || current < 0 || current >= pages)
            continue;
        BookProgress book = {
          title, path, currentPage, pages, current, completed
        };
        result[QDir::fromNativeSeparators(path)] = book;
    }
    return result;
}

BookProgressManager::BookProgressMap &BookProgressManager::books()
{
    // A window can open (or close) before queued startup signals are delivered.
    // Adopt the snapshot once, before the GUI thread's first read or write.
    if (m_initial.isValid()) {
        m_books = m_initial.result();
        m_initial = {};
    }
    return m_books;
}

