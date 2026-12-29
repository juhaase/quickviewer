#ifndef BOOKSHELFMANAGER_H
#define BOOKSHELFMANAGER_H

#include <QtGui>
#include <QtCore>
#include <QtConcurrent>

#include "qv_init.h"

/**
 * @brief The BookProgress class
 * the page progress of volume
 */
class BookProgress
{
public:
    QString Title;
    QString Path;
    QString CurrenPage;
    int Pages;
    int Current;
    bool Completed;
};

/**
 * @brief The BookshelfManager class
 * a manager contains the page progress of volumes, that saved into some local file(currently ./bookshelf.ini)
 */
class BookProgressManager : public QObject
{
    Q_OBJECT
public:
    typedef QMap<QString, BookProgress> BookProgressMap;

    BookProgressManager(QObject *parent, const QString &path);
    void save();

    static BookProgressMap load(const QString &path);

    bool contains(const QString &path) { return books().contains(path); }
    BookProgress at(const QString &path) { return books().value(path); }
    void insert(const QString &path, const BookProgress &value) { books().insert(path, value); }

signals:
    void aboutToSave();

private:
    BookProgressMap &books();
    const QString m_path;
    BookProgressMap m_books;
    QFuture<BookProgressMap> m_initial;
};

#endif // BOOKSHELFMANAGER_H
