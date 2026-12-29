#include <QtGui>

#include "qvapplication.h"
#include "qv_init.h"

QVApplication::QVApplication(int &argc, char **argv)
    : QApplication(argc, argv)
    , m_innerFrameShowing(false)
    , m_bookshelfManager(nullptr)
    , m_languageSelector("quickviewer_", getTranslationPath())
    , m_qtbaseLanguageSelector("qt_", getTranslationPath())
{
    setApplicationVersion(APP_VERSION);
    setApplicationName(APP_NAME);
    //setOrganizationName(APP_ORGANIZATION);
//    qDebug() << "TranslationsPath" << QLibraryInfo::location(QLibraryInfo::TranslationsPath);

#ifdef Q_OS_WIN
    m_settingsDirectory = settingsDirectory(applicationDirPath());
#endif

    m_languageSelector.initialize();
    m_qtbaseLanguageSelector.copyLanguages(m_languageSelector.Languages());
    // Text translations are optional. A preference for an installed text
    // file must not disable binary translations for other languages.
    const QDir translations(getTranslationPath());
    for (auto &language : m_languageSelector.Languages()) {
        if (!language.OpenTextEditor && !language.TextFile.isEmpty() && !translations.exists(language.TextFile))
            language.TextFile.clear();
    }
    connect(&m_languageSelector, SIGNAL(languageChanged(QString)), &m_qtbaseLanguageSelector, SLOT(resetTranslator(QString)));
    transferSettings(ProfileMode::Load);
    m_bookshelfManager = new BookProgressManager(this, getFilePathOfApplicationSetting(PROGRESS_INI));

    // Qt6 has a limit on loading large images, but this is inconvenient,
    // so we will relax this limit (and in the future make it a configurable value).
    QImageReader::setAllocationLimit(1024);
}

QVApplication::~QVApplication() = default;

QString QVApplication::getApplicationFilePath(QString subFilePath)
{
    return QDir::toNativeSeparators(QString("%1/%2").arg(applicationDirPath()).arg(subFilePath));
}

#ifdef Q_OS_WIN
QString QVApplication::settingsDirectory(const QString &appDir)
{
    if (isProgramFilesDirectory(appDir, qEnvironmentVariable("ProgramFiles")))
        return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return appDir;
}

bool QVApplication::isProgramFilesDirectory(QString path, QString base)
{
    if (base.isEmpty())
        return false;
    path = QDir::cleanPath(QDir::fromNativeSeparators(path));
    base = QDir::cleanPath(QDir::fromNativeSeparators(base));
    return path.compare(base, Qt::CaseInsensitive) == 0 || path.startsWith(base + '/', Qt::CaseInsensitive);
}
#endif

QString QVApplication::getFilePathOfApplicationSetting(QString subFilePath)
{
    if (QDir::isAbsolutePath(subFilePath))
        return QDir::toNativeSeparators(subFilePath);
#ifdef Q_OS_WIN
    return QDir::toNativeSeparators(QDir(m_settingsDirectory).filePath(subFilePath));
#else
    return getUserHomeFilePath(subFilePath);
#endif
}

QString QVApplication::getUserHomeFilePath(QString subFilePath)
{
    return QDir::toNativeSeparators(QString("%1/%2").arg(QString(qgetenv("HOME"))).arg(subFilePath));
}

QString QVApplication::getTranslationPath()
{
    const auto local = getApplicationFilePath("translations");
    if (QFileInfo::exists(QDir(local).filePath("languages.ini")))
        return local;
    return QLibraryInfo::path(QLibraryInfo::TranslationsPath);
}

QString QVApplication::CatalogDatabasePath()
{
    if (!m_catalogDatabasePath.isEmpty())
        return getFilePathOfApplicationSetting(m_catalogDatabasePath);
#ifdef Q_OS_WIN
    return getFilePathOfApplicationSetting(m_settingsDirectory == applicationDirPath() ? "database/" QV_THUMBNAILS : QV_THUMBNAILS);
#else
    return getFilePathOfApplicationSetting(QV_DATADIR "/" QV_THUMBNAILS);
#endif
}

void QVApplication::myInstallTranslator()
{
    m_languageSelector.resetTranslator(UiLanguage());
    // It is "" when it is started for the first time,
    // but it is better to set the value in order to cause unnecessary processing
    if(m_uiLanguage.isEmpty())
        setUiLanguage(m_languageSelector.language());
}

void QVApplication::addHistory(QString path)
{
    const QString unixpath = QDir::fromNativeSeparators(path);
    if(m_history.contains(unixpath)) {
        m_history.removeOne(unixpath);
    }
    m_history.push_front(unixpath);
    while(m_history.size() > m_maxHistoryCount)
        m_history.pop_back();
}

void QVApplication::addBookMark(QString path, bool canDumplication)
{
    const QString unixpath = QDir::fromNativeSeparators(path);
    if(canDumplication) {
        m_bookmarks.push_front(unixpath);
        return;
    }
    if(m_bookmarks.contains(unixpath)) {
        m_bookmarks.removeOne(unixpath);
    }
    m_bookmarks.push_front(unixpath);
    while(m_bookmarks.size() > m_maxBookmarkCount)
        m_bookmarks.pop_back();
}


void QVApplication::setUiTheme(QString name)
{
    QFile file(":/themes/" + name + ".qss");
    if (!file.open(QFile::ReadOnly)) {
        name = "Default";
        file.setFileName(":/themes/Default.qss");
        if (!file.open(QFile::ReadOnly))
            return;
    }
    m_uiTheme = name;
    setStyleSheet(QString::fromUtf8(file.readAll()));
}

void QVApplication::saveSettings()
{
    transferSettings(ProfileMode::Save);
    if (SaveReadProgress())
        m_bookshelfManager->save();
}
