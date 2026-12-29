#ifndef MOVIE_H
#define MOVIE_H

#include <QtGui>

class QvMovie : public QObject
{
    Q_OBJECT
public:
    QvMovie(QByteArray bytes, QString format, QObject* parent=nullptr);
    QvMovie(QObject* parent=nullptr);
    QvMovie(const QvMovie& rhs)
        : QObject(nullptr)
        , m_movie(rhs.m_movie)
        , m_bytes(rhs.m_bytes)
        , m_format(rhs.m_format)
    {}
    inline QvMovie& operator=(const QvMovie &rhs)
    {
        m_movie = rhs.m_movie;
        m_bytes = rhs.m_bytes;
        m_format = rhs.m_format;
        return *this;
    }
    void load();

    QMovie* data() { return m_movie.data(); }
    bool isNull() { return m_bytes.isNull(); }
private:
    QSharedPointer<QMovie> m_movie;
    QByteArray m_bytes;
    QString m_format;
};

#endif // MOVIE_H
