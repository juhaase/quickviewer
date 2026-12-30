#pragma once

#include "fileloader.h"
#include <functional>

class FileLoaderArchive final : public IFileLoader
{
public:
    FileLoaderArchive(QObject *parent, const QString &path, bool cacheSolid = false);

    QString volumePath() override { return m_path; }
    QString realVolumePath() override { return m_path; }
    bool isArchive() override { return true; }
    bool isValid() override { return m_valid; }
    bool hasSubDirectories() override { return true; }
    QStringList contents() override { return m_images; }
    QStringList subArchives() override { return m_books; }
    QByteArray getFile(QString name) override;
    // A thumbnail can outlive the active volume. Capture a single entry,
    // with no borrowed loader, open file or mutable archive cursor.
    std::function<QByteArray()> detachedRead(const QString &name) const;
    quint64 getFileSize(QString name) override { return m_entries.value(name).size; }
    QDateTime getFileModified(QString name) override { return m_entries.value(name).modified; }
    InflateCacheMode getCacheMode() override { return m_cachePath.isEmpty() ? InflateNoCached : InflateCached; }

private:
    struct Entry {
        qint64 index = 0;
        qint64 size = 0;
        QDateTime modified;
        qint64 offset = -1;

        QByteArray read(const QString &name, const QString &path, const QStringList &parts,
                        const QString &cachePath, bool solidRar) const;
    };

    bool scan(bool cacheSolid);
    bool scanSolidRar();
    void addEntry(const QString &name, const Entry &entry);

    QSemaphore m_readers{1};
    QString m_path;
    QStringList m_parts;
    QStringList m_images, m_books;
    QHash<QString, Entry> m_entries;
    QString m_cachePath;
    bool m_solidRar = false;
    bool m_valid = false;
};
