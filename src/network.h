#pragma once
#include <QJsonObject>
#include <QPointF>
#include <QString>
#include <vector>

struct State {
    double flow = 0, capacity = 0, heat = 0;
    double temperature() const { return capacity > 0 ? heat / capacity : 0; }
};
struct Stream {
    QString id;
    int from, to;
    double fraction;
    State feed;
};
struct Node {
    QString id;
    bool splitter;
    QPointF position;
    std::vector<int> incoming, outgoing;
};
struct Network {
    QString name;
    std::vector<Node> nodes;
    std::vector<Stream> streams;
};
struct Result {
    std::vector<State> streams;
    int iterations = 0;
    double flowError = 0, tempError = 0, cpError = 0;
    bool converged = false;
};
Network parse(const QJsonObject &object);
Result solve(const Network &network, double tolerance, int limit = 10000);
