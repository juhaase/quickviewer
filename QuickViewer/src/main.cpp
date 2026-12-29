#include <QtCore>

#include "qv_init.h"
#include "qvapplication.h"
#include "thumbnailmanager.h"

#if defined(Q_OS_WIN)
  #include <QLocalServer>
  #include <QLocalSocket>
  #include "mainwindowforwindows.h"

// Windows permits multiple listeners with the same name. Only serialize
// the decision to connect or listen, never the lifetime of the viewer.
static bool forwardOrListen(QLocalServer &server, const QByteArray &request)
{
    const auto name = qEnvironmentVariable("USERNAME") + '-' + QCoreApplication::applicationName();
    QLockFile startup(QDir::temp().filePath(name + ".lock"));
    if (!startup.tryLock(2000))
        return false;

    QLocalSocket client;
    client.connectToServer(name);
    if (!client.waitForConnected(1000)) {
        server.setSocketOptions(QLocalServer::UserAccessOption);
        if (!server.listen(name))
            qWarning() << "Cannot listen for viewer requests" << server.errorString();
        return false;
    }

    // Only the launching client waits. If forwarding fails, open locally.
    if (client.write(request) != request.size())
        return false;
    QDeadlineTimer deadline(2000);
    while (client.bytesToWrite() && !deadline.hasExpired()) {
        if (!client.waitForBytesWritten(int(deadline.remainingTime())))
            return false;
    }
    return client.bytesToWrite() == 0;
}
#else
  #include "qnamedpipe.h"
  #include "mainwindow.h"
#endif

int main(int argc, char *argv[])
{
#ifdef Q_OS_WIN
    // Qt selects its platform before the QApplication constructor returns.
    // Read the same Unicode profile as QVApplication, unless the caller
    // already chose a platform (for example an offscreen test run).
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        QCoreApplication::setApplicationName(APP_NAME);
        std::wstring program(32768, L'\0');
        const DWORD length = GetModuleFileNameW(nullptr, program.data(), DWORD(program.size()));
        if (length && length < program.size()) {
            const auto directory = QFileInfo(QString::fromWCharArray(program.data(), int(length))).absolutePath();
            const auto path = QDir(QVApplication::settingsDirectory(directory)).filePath(APP_INI);
            QSettings settings(path, QSettings::IniFormat);
            if (settings.value(ViewerProfile::direct2DKey).toBool())
                qputenv("QT_QPA_PLATFORM", "direct2d");
        }
    }
#elif defined(Q_OS_MAC)
    {
        // hide icons on application menu.
        QApplication::instance()->setAttribute(Qt::AA_DontShowIconsInMenus, true);
    }
#endif

    QVApplication app(argc, argv);
    // Forwarding clients return before exec(). Finish progress and directory reads
    // while the application and its settings are still alive on every exit path.
    const auto finishReads = qScopeGuard([] { QThreadPool::globalInstance()->waitForDone(); });
    app.setEffectEnabled(Qt::UI_AnimateCombo, false);
    app.myInstallTranslator();
    int result = 0;
    {
        // The receiving viewer may have a different working directory.
        const auto args = app.arguments();
        const auto request = args.size() > 1
            ? QFileInfo(args.last()).absoluteFilePath().toUtf8() : QByteArray("b");
#ifdef Q_OS_WIN
        QLocalServer server;
        if (app.profile().ui.singleInstance && forwardOrListen(server, request))
            return 0;
        MainWindowForWindows w;
#else
        QNamedPipe pipe(app.applicationName(), app.profile().ui.singleInstance);
        if (!pipe.isServerMode()) {
            pipe.send(request);
            return 0;
        }
        pipe.waitAsync();
        MainWindow w;
#endif
        QString dbpath = app.catalogDatabasePath();
        ThumbnailManager manager(&w, dbpath);
        w.setThumbnailManager(&manager);
        const auto receive = [&w](const QByteArray &bytes) {
            if (bytes.size() == 1)
                w.setWindowTop(false);
            else if (!bytes.isEmpty())
                w.loadVolumeWithAssoc(QString::fromUtf8(bytes));
        };
#ifdef Q_OS_WIN
        // A client sends one request and closes. Read the complete UTF-8
        // path even when Qt received it in multiple chunks.
        QObject::connect(&server, &QLocalServer::newConnection, &w, [&server, &w, receive] {
            while (auto *client = server.nextPendingConnection()) {
                QObject::connect(client, &QLocalSocket::readChannelFinished, &w, [client, receive] {
                    client->deleteLater();
                    receive(client->readAll());
                });
            }
        });
#else
        QObject::connect(&pipe, &QNamedPipe::received, &w, receive);
#endif
        if(app.profile().window.startFullscreen){
            w.showFullScreen();
        } else {
            w.show();
        }
        result = app.exec();
    }
    return result;
}
