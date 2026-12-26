/*
 * main.cpp — Entry point for Qucs-Smith.
 */
#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include <QApplication>
#include <QFont>
#include "qucssmith.h"

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("Qucs-Smith");
    app.setOrganizationName("Qucs");

    QucsSmith win;
    win.show();

    return app.exec();
}
