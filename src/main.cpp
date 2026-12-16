#include "mainwindow.h"
#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName("IPTVBrowser");
    app.setOrganizationName("IPTV");

    MainWindow w;
    w.show();

    return app.exec();
}
