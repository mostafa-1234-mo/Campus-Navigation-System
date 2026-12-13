#include <QApplication>
#include <QStyleFactory>

#include "MainWindow.h"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setStyle(QStyleFactory::create("Fusion"));  // same look on every OS

    MainWindow window;
    window.showMaximized();
    return app.exec();
}
