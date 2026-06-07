#include <QApplication>
#include "mainwindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName("NPO_Kolibri_Test");
    QCoreApplication::setApplicationName("XorFileProcessor");

    MainWindow w;
    w.show();
    return app.exec();
}
