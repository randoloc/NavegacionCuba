#include <QApplication>

#include "MainWindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("NavegacionCuba"));
    app.setOrganizationName(QStringLiteral("NavegacionCuba"));

    MainWindow ventana;
    ventana.show();
    return app.exec();
}
