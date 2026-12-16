#include "network.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <cmath>
#include <iostream>
#include <stdexcept>

int main(int argc, char **argv)
{
    if (argc != 2) return 1;
    QFile file(QString::fromLocal8Bit(argv[1]));
    if (!file.open(QIODevice::ReadOnly)) return 1;
    auto doc = QJsonDocument::fromJson(file.readAll()).object();
    for (double recycle : {0.,0.25,0.75,0.95,1.}) {
        auto edges = doc["streams"].toArray();
        auto branch = edges[1].toObject(), product = edges[2].toObject();
        branch["fraction"] = recycle;
        product["fraction"] = 1-recycle;
        edges[1] = branch;
        edges[2] = product;
        doc["streams"] = edges;
        auto n = parse(doc);
        auto r = solve(n,1e-6);
        std::cout << recycle << " " << r.iterations << " " << r.flowError << " "
                  << r.tempError << " " << r.cpError << "\n";
        if (recycle == 1) {
            if (r.converged || r.iterations!=10000 || r.flowError<=1e-6) return 2;
        } else {
            const auto &out = r.streams.back();
            if (!r.converged || std::abs(out.flow-100)>2e-6 ||
                std::abs(out.temperature()-35)>1e-8 ||
                std::abs(r.streams[3].flow-100*recycle/(1-recycle))>3e-5 ||
                r.flowError>1e-6 || r.tempError>1e-6 || r.cpError>1e-6) return 3;
        }
    }
    return 0;
}
