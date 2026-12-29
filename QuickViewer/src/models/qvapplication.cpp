#include <QtGui>

#include "qvapplication.h"
#include "viewertrace.h"

namespace {
constexpr char forceTextKey[] = "Others/ForceUseText";
}

QVApplication::QVApplication(int &argc, char **argv)
    : QApplication(argc, argv)
    , m_languageSelector("quickviewer_", getTranslationPath())
    , m_qtbaseLanguageSelector("qt_", getTranslationPath())
{
    QV_TRACE(Application);
    setApplicationVersion(APP_VERSION);
    setApplicationName(APP_NAME);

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
    const QSettings settings(getFilePathOfApplicationSetting(APP_INI), QSettings::IniFormat);
    m_profile = ViewerProfile::read(settings, primaryScreen()->geometry().width());
    m_languageSelector.setForceUseText(settings.value(forceTextKey, m_languageSelector.ForceUseText()).toBool());
    setUiTheme(m_profile.ui.theme);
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

QString QVApplication::catalogDatabasePath()
{
    if (!m_profile.catalog.databasePath.isEmpty())
        return getFilePathOfApplicationSetting(m_profile.catalog.databasePath);
#ifdef Q_OS_WIN
    return getFilePathOfApplicationSetting(m_settingsDirectory == applicationDirPath() ? "database/" QV_THUMBNAILS : QV_THUMBNAILS);
#else
    return getFilePathOfApplicationSetting(QV_DATADIR "/" QV_THUMBNAILS);
#endif
}

void QVApplication::myInstallTranslator()
{
    m_languageSelector.resetTranslator(m_profile.ui.language);
    if (m_profile.ui.language.isEmpty())
        m_profile.ui.language = m_languageSelector.language();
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
    m_profile.ui.theme = name;
    setStyleSheet(QString::fromUtf8(file.readAll()));
}

void QVApplication::saveSettings()
{
    QSettings settings(getFilePathOfApplicationSetting(APP_INI), QSettings::IniFormat);
    m_profile.write(settings);
    settings.setValue(forceTextKey, m_languageSelector.ForceUseText());
    settings.sync();
    if (m_profile.files.saveProgress)
        m_bookshelfManager->save();
}
