#include "qvmovie.h"

QvMovie::QvMovie(QByteArray bytes, QString format, QObject* parent)
    : QObject(parent)
    , m_bytes(bytes)
    , m_format(format)
{
}

QvMovie::QvMovie(QObject *parent)
    : QObject(parent)
{

}

void QvMovie::load()
{
    // The movie owns its input, including the shared bytes, through destruction.
    m_movie.reset(new QMovie);
    auto *buffer = new QBuffer(m_movie.data());
    buffer->setData(m_bytes);
    buffer->open(QIODevice::ReadOnly);
    m_movie->setFormat(m_format.toUtf8());
    m_movie->setDevice(buffer);
}
