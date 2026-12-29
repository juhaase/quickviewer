#include "qvmovie.h"

void QvMovie::load()
{
    // The movie owns its input, including the shared bytes, through destruction.
    m_movie.reset(new QMovie);
    auto *buffer = new QBuffer(m_movie.data());
    buffer->setData(m_bytes);
    buffer->open(QIODevice::ReadOnly);
    m_movie->setFormat(m_format);
    m_movie->setDevice(buffer);
}
