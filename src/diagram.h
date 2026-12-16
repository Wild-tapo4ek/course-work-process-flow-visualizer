#pragma once
#include "network.h"
#include <QGraphicsView>
#include <QGraphicsPathItem>
#include <QTimer>

class Diagram : public QGraphicsView {
public:
    Diagram();
    void display(const Network &network, const Result &result);
    void colorByTemperature(bool enabled);
    bool exportPng(const QString &path) const;
    bool exportSvg(const QString &path) const;
protected:
    void resizeEvent(QResizeEvent *event) override;
private:
    struct Line {
        QGraphicsPathItem *path;
        QGraphicsPolygonItem *arrow;
        double flow, temperature, distance;
    };
    std::vector<Line> lines;
    QTimer timer;
    bool thermal = false;
};
