#pragma once
#include "diagram.h"
#include <QMainWindow>
#include <QFutureWatcher>
#include <QSqlDatabase>
class QTableWidget;
class QDoubleSpinBox;
class QAction;
class Window : public QMainWindow {
public:
    Window();
    ~Window();
private:
    Diagram *diagram;
    QTableWidget *table;
    QDoubleSpinBox *tolerance;
    QAction *open, *inputs, *calculate, *history, *exportPngAction, *exportSvgAction;
    QJsonObject document;
    Network network;
    QFutureWatcher<Result> watcher;
    QSqlDatabase db;
    void load(QJsonObject object);
    void run();
    void finish();
    void editInputs();
    void showHistory();
    void exportDiagram(bool svg);
    void setBusy(bool busy);
};
