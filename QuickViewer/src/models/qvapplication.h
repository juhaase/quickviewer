#pragma once

#include <QApplication>
#include "bookprogressmanager.h"
#include "qlanguageselector.h"
#include "viewerprofile.h"

#if defined(qApp)
#undef qApp
#endif
#define qApp (static_cast<QVApplication *>(QCoreApplication::instance()))

class QVApplication : public QApplication
{
    Q_OBJECT
public:
    explicit QVApplication(int &argc, char **argv);
    ~QVApplication() override;
#ifdef QV_PROFILE_VIEWER
    bool notify(QObject *object, QEvent *event) override;
#endif

    ViewerProfile &profile() { return m_profile; }
    BookProgressManager *bookshelfManager() { return m_bookshelfManager; }
    QLanguageSelector *languageSelector() { return &m_languageSelector; }

    QString getApplicationFilePath(QString subFilePath);
#ifdef Q_OS_WIN
    static bool isProgramFilesDirectory(QString path, QString base);
    static QString settingsDirectory(const QString &appDir);
#endif
    QString getFilePathOfApplicationSetting(QString subFilePath);
    QString getUserHomeFilePath(QString subFilePath);
    QString getTranslationPath();
    QString catalogDatabasePath();
    void myInstallTranslator();
    void setUiTheme(QString name);
    void saveSettings();

private:
    ViewerProfile m_profile;
    BookProgressManager *m_bookshelfManager = nullptr;
    QLanguageSelector m_languageSelector;
    QLanguageSelector m_qtbaseLanguageSelector;
#ifdef Q_OS_WIN
    QString m_settingsDirectory;
#endif
};
