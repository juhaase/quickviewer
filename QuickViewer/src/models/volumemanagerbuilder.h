#pragma once

#include <memory>
#include <stop_token>
#include "volumemanager.h"

// A worker gets its own request and a snapshot of the viewer's preferences.
// Only successful opens transfer ownership to the page manager.
class VolumeManagerBuilder
{
public:
    VolumeManagerBuilder(QString path, VolumeOptions options)
        : m_path(std::move(path)), m_options(std::move(options)) {}

    std::unique_ptr<VolumeManager> build(bool onlyCover) const;
    VolumeManager *buildAsync(bool onlyCover) const;
    std::unique_ptr<VolumeManager> buildForAssoc(const QString &member, QSize viewport,
                                                 const DirectoryImage &source, std::stop_token stop = {}) const;
    ImageContent thumbnail() const;

private:
    std::unique_ptr<VolumeManager> create(const QString &path, bool thumbnail = false) const;
    QString m_path;
    // Only the owning thread receives completed volumes, never a borrowed widget.
    QThread *m_owner = QThread::currentThread();
    VolumeOptions m_options;
};
