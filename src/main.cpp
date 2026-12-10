#include <QApplication>
#include "window.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName("FlowScheme");
    Window window;
    window.show();
    return app.exec();
}
