#ifndef FILEVOLUMEDIRECTORY_H
#define FILEVOLUMEDIRECTORY_H

#include "fileloader.h"
#include <optional>

class FileLoaderDirectory : public IFileLoader
{
public:
    using Version = QPair<qint64, qint64>; // byte count and modification time
    struct Listing {
        QStringList images;
        QStringList directories;
        QStringList subArchives;
        QHash<QString, Version> versions;
    };

    FileLoaderDirectory(QObject *parent, QString path, bool recursive = false);
    bool isArchive() override { return false; }
    bool isValid() override { return m_valid; }
    bool hasSubDirectories() override { return m_recursive; }
    QString volumePath() override { return m_volumepath; }
    QString realVolumePath() override { return m_directory.path(); }
    QStringList contents() override { return m_listing.images; }
    QStringList subArchives() override { return m_listing.subArchives; }
    QByteArray getFile(QString filename, QMutex &mutex) override;
    static bool openImage(QFile &file);
    static QByteArray readFile(const QString &path);
    InflateCacheMode getCacheMode() override { return InflateNoCached; }

    static Version version(const QFileInfo &info);
    static std::optional<Version> currentVersion(const QString &path);
    static Listing scan(const QString &path, bool recursive);
    const Listing &listing() const { return m_listing; }
    void setListing(Listing listing) { m_listing = std::move(listing); }

private:
    QString m_volumepath;
    QDir m_directory;
    bool m_valid;
    bool m_recursive;
    Listing m_listing;
};

#endif // FILEVOLUMEDIRECTORY_H
