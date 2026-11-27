#include <QApplication>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QMainWindow>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QMainWindow window;
    auto *scene = new QGraphicsScene(&window);
    window.setCentralWidget(new QGraphicsView(scene, &window));
    window.setWindowTitle(QStringLiteral("Технологическая схема — вариант № 5"));
    window.resize(960, 640);
    window.show();
    return app.exec();
}
