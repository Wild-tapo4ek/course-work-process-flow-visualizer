#include "network.h"
#include <QHash>
#include <QSet>
#include <QJsonArray>
#include <cmath>
#include <algorithm>
#include <stdexcept>
#include <omp.h>

static void require(bool condition, const QString &message)
{
    if (!condition) throw std::runtime_error(message.toStdString());
}

static QString label(const QJsonObject &o, const QString &key)
{
    auto value = o.value(key).toString().trimmed();
    require(!value.isEmpty(), "Требуется строка " + key);
    return value;
}

static double number(const QJsonObject &o, const QString &key)
{
    require(o.value(key).isDouble(), "Требуется число " + key);
    return o.value(key).toDouble();
}

Network parse(const QJsonObject &o)
{
    Network n;
    n.name = o.value("name").toString("Технологическая схема");
    QHash<QString,int> index;
    for (auto v : o.value("nodes").toArray()) {
        auto item = v.toObject();
        auto id = label(item,"id"), type = label(item,"type");
        require(!index.contains(id), "Повтор узла " + id);
        require(type == "mixer" || type == "splitter", "Неизвестный тип узла " + id);
        index.insert(id, int(n.nodes.size()));
        n.nodes.push_back({id, type == "splitter", {number(item,"x"), number(item,"y")}, {}, {}});
    }
    require(!n.nodes.empty(), "Список узлов пуст");
    QSet<QString> ids;
    auto endpoint = [&](const QJsonObject &item, const QString &key) {
        auto name = label(item,key);
        require(index.contains(name), "Неизвестный узел " + name);
        return index.value(name);
    };
    for (bool input : {true,false}) {
        auto entries = o.value(input ? "inputs" : "streams").toArray();
        require(!entries.isEmpty(), "Нужны входные и выходные потоки");
        for (auto v : entries) {
            auto item = v.toObject();
            Stream s{label(item,"id"), -1, -1, 1, {}};
            require(!ids.contains(s.id), "Повтор потока " + s.id);
            ids.insert(s.id);
            if (input || item.contains("to")) s.to = endpoint(item,"to");
            if (input) {
                double flow = number(item,"flow"), cp = number(item,"cp");
                require(flow >= 0 && cp > 0, "Недопустимый расход или теплоёмкость " + s.id);
                s.feed = {flow, flow*cp, flow*cp*number(item,"temperature")};
            } else {
                s.from = endpoint(item,"from");
                if (n.nodes[s.from].splitter || item.contains("fraction"))
                    s.fraction = number(item,"fraction");
                require(s.fraction >= 0 && s.fraction <= 1, "Доля вне диапазона " + s.id);
                n.nodes[s.from].outgoing.push_back(int(n.streams.size()));
            }
            if (s.to >= 0) n.nodes[s.to].incoming.push_back(int(n.streams.size()));
            n.streams.push_back(s);
        }
    }
    for (const auto &node : n.nodes) {
        require(!node.incoming.empty(), "Нет входа у " + node.id);
        require(node.splitter ? node.incoming.size()==1 && node.outgoing.size()>=2 : node.outgoing.size()==1,
                "Проверьте число входов и выходов у " + node.id);
        double sum = 0;
        for (int i : node.outgoing) sum += n.streams[i].fraction;
        require(std::abs(sum-1)<1e-10, "Сумма выходных долей должна равняться 1 у " + node.id);
    }
    return n;
}

Result solve(const Network &n, double tolerance, int limit)
{
    Result r;
    for (const auto &s : n.streams) r.streams.push_back(s.feed);
    auto next = r.streams;
    for (int k=1; k<=limit; ++k) {
        // Every node owns its outgoing slots and reads the previous iteration.
        #pragma omp parallel for if(n.nodes.size() >= 32)
        for (int j=0; j<int(n.nodes.size()); ++j) {
            State sum;
            for (int i : n.nodes[j].incoming) {
                const auto &v = r.streams[i];
                sum.flow += v.flow;
                sum.capacity += v.capacity;
                sum.heat += v.heat;
            }
            for (int i : n.nodes[j].outgoing) {
                double f = n.streams[i].fraction;
                next[i] = {f*sum.flow, f*sum.capacity, f*sum.heat};
            }
        }
        r.flowError = r.tempError = 0;
        r.cpError = 0;
        for (size_t i=0; i<next.size(); ++i) {
            auto &a = next[i], &b = r.streams[i];
            require(std::isfinite(a.flow) && std::isfinite(a.heat) && std::isfinite(a.capacity) &&
                    std::isfinite(a.temperature()), "Переполнение в расчёте");
            r.flowError = std::max(r.flowError, std::abs(a.flow-b.flow));
            r.tempError = std::max(r.tempError, std::abs(a.temperature()-b.temperature()));
            double cpA = a.flow ? a.capacity/a.flow : 0;
            double cpB = b.flow ? b.capacity/b.flow : 0;
            r.cpError = std::max(r.cpError, std::abs(cpA-cpB));
        }
        r.iterations = k;
        r.streams.swap(next);
        r.converged = std::max({r.flowError,r.tempError,r.cpError}) <= tolerance;
        if (r.converged) break;
    }
    return r;
}
