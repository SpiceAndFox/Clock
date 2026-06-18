#include "mainwindow.h"

#include <QApplication>

int main(int argc, char *argv[])
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif
    QApplication::setOrganizationName("Personal");
    QApplication::setApplicationName("Clock");

    QApplication a(argc, argv);
    a.setQuitOnLastWindowClosed(false);
    a.setStyle("Fusion");

    MainWindow w;
    w.show();
    return a.exec();
}
