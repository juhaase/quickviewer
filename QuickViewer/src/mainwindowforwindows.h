#ifndef MAINWINDOWFORWINDOWS_H
#define MAINWINDOWFORWINDOWS_H

#include "mainwindow.h"
#include <Windows.h>

class MainWindowForWindows : public MainWindow
{
    Q_OBJECT
public:
    using MainWindow::MainWindow;
    bool setStayOnTop(bool top) override;
    void setWindowTop(bool signalOnly) override;
    void setMailAttachment(QString path) override;
    bool eventFilter(QObject *obj, QEvent *event) override;
};

#endif // MAINWINDOWFORWINDOWS_H
