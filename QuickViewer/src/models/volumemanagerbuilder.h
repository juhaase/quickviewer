#pragma once

#include <memory>
#include "volumemanager.h"

// A worker gets its own request and a snapshot of the viewer's preferences.
// Only successful opens transfer ownership to the page manager.
class VolumeManagerBuilder
{
public:
    explicit VolumeManagerBuilder(QString path, PageManager *pages = nullptr,
                                  VolumeOptions options = VolumeOptions::current())
        : m_path(std::move(path)), m_pages(pages), m_options(std::move(options)) {}

    std::unique_ptr<VolumeManager> build(bool onlyCover) const;
    VolumeManager *buildAsync(bool onlyCover) const;
    VolumeManager *buildForAssoc(QSize viewport) const;
    ImageContent thumbnail() const;

private:
    std::unique_ptr<VolumeManager> create(const QString &path, bool thumbnail = false) const;
    QString m_path;
    PageManager *m_pages;
    VolumeOptions m_options;
};
