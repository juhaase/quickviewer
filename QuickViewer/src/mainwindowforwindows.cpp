#include <Windows.h>
#include <mapi.h>
#include <Shellapi.h>
#include <QtCore>

#include "mainwindowforwindows.h"

bool MainWindowForWindows::setStayOnTop(bool top)
{
    auto hwnd = reinterpret_cast<HWND>(winId());
    if(!hwnd) return false;
    // Place window A on top
    if(top)
        ::SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOSIZE|SWP_NOMOVE);
    else
        ::SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOSIZE|SWP_NOMOVE);
    return true;
}

void MainWindowForWindows::setWindowTop(bool signalOnly)
{
    auto hwnd = reinterpret_cast<HWND>(winId());
    if(!hwnd) return;
    if(!isMaximized())
        ::ShowWindow(hwnd,SW_RESTORE);
//    ::SwitchToThisWindow(hwnd, false);
    int foregroundID;
    if(!signalOnly) {
        foregroundID = ::GetWindowThreadProcessId( ::GetForegroundWindow(), NULL);
        ::AttachThreadInput( ::GetCurrentThreadId(), foregroundID, TRUE);
    }

    ::SetForegroundWindow(hwnd);
    ::SetActiveWindow(hwnd);
    ::SetFocus(hwnd);
    ::SetWindowPos(hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOSIZE|SWP_NOMOVE);

    if(!signalOnly) {
        ::AttachThreadInput( ::GetCurrentThreadId(), foregroundID, FALSE);
    }
}

static LPSTR qStringToLPSTR(const QString& qString)
{
    // return qString.toLocal8Bit().data();
    return qString.toLatin1().data();
}

static QString mapi32path()
{
    // // try to determine default Simple MAPI handler
    // // first, look for current user's default client
    // registry::tstring default_client =  registry::const_key(HKEY_CURRENT_USER, "Software\\Clients\\Mail")[""].reg_sz("");
    //
    // if (default_client.empty()) {
    // 	// then look for machine-wide settings
    // 	default_client =  registry::const_key(HKEY_LOCAL_MACHINE, "Software\\Clients\\Mail")[""].reg_sz("");
    // }
    //
    // if (!default_client.empty()) {
    // 	registry::const_key regClient(HKEY_LOCAL_MACHINE, registry::tstring("Software\\Clients\\Mail\\" + default_client).c_str());
    // 	registry::tstring s = regClient["DLLPath"].reg_sz("");
    //
    // 	if (s.empty())
    // 		s = regClient["DLLPathEx"].reg_sz("");
    //
    // 	if (!s.empty())
    // 		dllpath = s;
    // }

    return "mapi32";
}

void MainWindowForWindows::setMailAttachment(QString path)
{
    QLibrary lib("mapi32");
#ifdef _MSC_VER
    if( LPMAPISENDMAILW mapi = LPMAPISENDMAILW(lib.resolve("MAPISendMailW")) )
    {
        QString filePath = QDir::toNativeSeparators( path );
        QString fileName = QFileInfo( path ).fileName();
//        QString subject = q.queryItemValue( "subject", QUrl::FullyDecoded );
        MapiFileDescW doc = { 0, 0, 0, 0, 0, 0 };
        doc.nPosition = -1;
        doc.lpszPathName = PWSTR(filePath.utf16());
        doc.lpszFileName = PWSTR(fileName.utf16());
        MapiMessageW message = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
//        message.lpszSubject = PWSTR(subject.utf16());
//        message.lpszNoteText = L"";
        message.nFileCount = 1;
        message.lpFiles = lpMapiFileDescW(&doc);
        switch( mapi( NULL, 0, &message, MAPI_LOGON_UI|MAPI_DIALOG, 0 ) )
        {
        case SUCCESS_SUCCESS:
        case MAPI_E_USER_ABORT:
        case MAPI_E_LOGIN_FAILURE:
            return;
        default: break;
        }
    }
    else
#endif
        if( LPMAPISENDMAIL mapi = LPMAPISENDMAIL(lib.resolve("MAPISendMail")) )
    {
        QByteArray filePath = QDir::toNativeSeparators( path ).toLocal8Bit();
        QByteArray fileName = QFileInfo( path ).fileName().toLocal8Bit();
//        QByteArray subject = q.queryItemValue( "subject", QUrl::FullyDecoded ).toLocal8Bit();
        MapiFileDesc doc = { 0, 0, 0, 0, 0, 0 };
        doc.nPosition = -1;
        std::string flpath = filePath.toStdString();
        std::string flname = fileName.toStdString();
        doc.lpszPathName = LPSTR(flpath.c_str());
        doc.lpszFileName = LPSTR(flname.c_str());
        MapiMessage message = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
//        message.lpszSubject = LPSTR(subject.constData());
//        message.lpszNoteText = "";
        message.nFileCount = 1;
        message.lpFiles = lpMapiFileDesc(&doc);
        switch( mapi( NULL, 0, &message, MAPI_LOGON_UI|MAPI_DIALOG, 0 ) )
        {
        case SUCCESS_SUCCESS:
        case MAPI_E_USER_ABORT:
        case MAPI_E_LOGIN_FAILURE:
            return;
        default: break;
        }
        }
}

bool MainWindowForWindows::eventFilter(QObject *obj, QEvent *event)
{
    if (event->type() == QEvent::Leave)
        return QObject::eventFilter(obj, event);
    return MainWindow::eventFilter(obj, event);
}
