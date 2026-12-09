#include "ui/MainWindow.h"
#include <QApplication>
#include <QIcon>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("VituixCAD");
    app.setOrganizationName("VituixCAD");
    app.setWindowIcon(QIcon(":/assets/logo.png"));

    vtx::MainWindow w;
    if (argc >= 3 && QString::fromLocal8Bit(argv[1]) == "--screenshot") {
        w.show();
        QApplication::processEvents();
        w.saveVerificationScreenshots(QString::fromLocal8Bit(argv[2]));
        return 0;
    }
    if (argc > 1) {
        w.openProjectFile(QString::fromLocal8Bit(argv[1]));
    }
    w.show();
    return app.exec();
}
