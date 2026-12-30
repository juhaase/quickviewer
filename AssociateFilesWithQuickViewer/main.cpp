#include "fileassocdialog.h"
#include <QApplication>
#include "qlanguageselector.h"

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    const auto path = a.applicationDirPath() + "/translations";
    QLanguageSelector selector("quickviewer_", path);
    selector.initialize();
    selector.resetTranslator(a.arguments().value(1));
    QLanguageSelector widgets("qt_", path);
    widgets.copyLanguages(selector.Languages());
    widgets.resetTranslator(selector.language());

    FileAssocDialog w;
    w.show();

    return a.exec();
}
