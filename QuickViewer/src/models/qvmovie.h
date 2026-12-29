#ifndef MOVIE_H
#define MOVIE_H

#include <QtGui>

// Cached copies share encoded data. Only the displayed copy loads a QMovie
// on the GUI thread, shared by its model page and graphics page.
class QvMovie
{
public:
    QvMovie() = default;
    QvMovie(QByteArray bytes, QByteArray format)
        : m_bytes(std::move(bytes)), m_format(std::move(format)) {}
    void load();

    QMovie* data() const { return m_movie.data(); }
    bool isNull() const { return m_bytes.isNull(); }
    bool sharesSource(const QvMovie &other) const {
        return !isNull() && m_bytes.isSharedWith(other.m_bytes) && m_format == other.m_format;
    }
private:
    QSharedPointer<QMovie> m_movie;
    QByteArray m_bytes;
    QByteArray m_format;
};

#endif // MOVIE_H
