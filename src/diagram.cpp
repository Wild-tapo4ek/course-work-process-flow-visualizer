#include "diagram.h"
#include <QGraphicsScene>
#include <QPainter>
#include <QImage>
#include <QSvgGenerator>
#include <QFileInfo>
#include <cmath>
#include <algorithm>

static QRectF exportRect(const QGraphicsScene *scene)
{
    return scene->itemsBoundingRect().adjusted(-30,-30,30,30);
}

static QSize exportSize(const QRectF &rect, int longestSide)
{
    double scale = longestSide / std::max(rect.width(),rect.height());
    return {std::max(1,int(std::ceil(rect.width()*scale))),
            std::max(1,int(std::ceil(rect.height()*scale)))};
}

class Equipment : public QGraphicsItem {
    Node node;
public:
    explicit Equipment(const Node &n) : node(n) { setPos(n.position); setZValue(2); }
    QRectF boundingRect() const override { return {-60,-30,120,60}; }
    void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override {
        p->setPen(QPen(QColor("#314d64"),2));
        p->setBrush(QColor(node.splitter ? "#ffe5b7" : "#d4efed"));
        p->drawRoundedRect(boundingRect().adjusted(1,1,-1,-1), node.splitter ? 5 : 25,22);
        p->drawText(QRectF(-56,-25,112,26),Qt::AlignCenter,node.id);
        p->drawText(QRectF(-56,0,112,24),Qt::AlignCenter,node.splitter ? "Делитель" : "Смеситель");
    }
};

Diagram::Diagram()
{
    setScene(new QGraphicsScene(this));
    setRenderHint(QPainter::Antialiasing);
    setBackgroundBrush(QColor("#f5f8fa"));
    connect(&timer,&QTimer::timeout,this,[this] {
        double peak = 0;
        for (auto &line : lines) peak = std::max(peak,line.flow);
        for (auto &line : lines) {
            if (line.flow <= 0) continue;
            auto path = line.path->path();
            double length = path.length();
            if (length < 1) continue;
            line.distance = std::fmod(line.distance + (thermal ? 2 : 0.5+3*line.flow/peak), length);
            double t = path.percentAtLength(line.distance);
            line.arrow->setPos(path.pointAtPercent(t));
            line.arrow->setRotation(-path.angleAtPercent(t));
        }
    });
    timer.start(35);
}

void Diagram::display(const Network &n,const Result &r)
{
    lines.clear();
    scene()->clear();
    for (auto &node : n.nodes) scene()->addItem(new Equipment(node));
    for (int i=0; i<int(n.streams.size()); ++i) {
        auto &s = n.streams[i];
        auto state = r.streams[i];
        QPointF a,b;
        if (s.to >= 0) b = n.nodes[s.to].position - QPointF(60,0);
        if (s.from >= 0) a = n.nodes[s.from].position + QPointF(60,0);
        if (s.from < 0) {
            auto &ports = n.nodes[s.to].incoming;
            auto slot = std::find(ports.begin(),ports.end(),i)-ports.begin();
            a = b + QPointF(-170,70*(double(slot)-0.5*(ports.size()-1)));
        }
        if (s.to < 0) {
            auto &ports = n.nodes[s.from].outgoing;
            auto slot = std::find(ports.begin(),ports.end(),i)-ports.begin();
            b = a + QPointF(170,70*(double(slot)-0.5*(ports.size()-1)));
        }
        QPainterPath path(a);
        if (a.x() >= b.x() && s.to >= 0 && s.from >= 0) {
            a = n.nodes[s.from].position+QPointF(0,30);
            b = n.nodes[s.to].position+QPointF(0,30);
            path = QPainterPath(a);
            double bottom = std::max(a.y(),b.y())+145;
            path.cubicTo({a.x()+45,bottom},{b.x()-45,bottom},b);
        } else path.cubicTo(a+QPointF(60,0),b-QPointF(60,0),b);
        auto *curve = scene()->addPath(path);
        auto *arrow = scene()->addPolygon(QPolygonF{{8,0},{-6,-5},{-6,5}},QPen(Qt::black,1.2));
        arrow->setPos(a);
        arrow->setVisible(state.flow>0);
        arrow->setZValue(3);
        QString info = QString("%1   %2 кг/с   %3 °C").arg(s.id).arg(state.flow,0,'g',5)
            .arg(state.flow ? QString::number(state.temperature(),'g',5) : QString("—"));
        curve->setToolTip(info);
        auto *label = scene()->addSimpleText(s.id);
        label->setBrush(QColor("#193244"));
        label->setPos(path.pointAtPercent(0.5)-QPointF(label->boundingRect().width()/2,23));
        label->setToolTip(info);
        lines.push_back({curve,arrow,state.flow,state.temperature(),0});
    }
    colorByTemperature(thermal);
    scene()->setSceneRect(scene()->itemsBoundingRect().adjusted(-25,-30,25,30));
    fitInView(sceneRect(),Qt::KeepAspectRatio);
}

void Diagram::colorByTemperature(bool enabled)
{
    thermal = enabled;
    double low = INFINITY, high = -INFINITY;
    double peakFlow = 0;
    for (auto &l : lines) {
        peakFlow = std::max(peakFlow,l.flow);
        if (!l.flow) continue;
        double v = thermal ? l.temperature : l.flow;
        low = std::min(low,v); high = std::max(high,v);
    }
    for (auto &l : lines) {
        double v = thermal ? l.temperature : l.flow;
        double t = high>low ? std::clamp((v-low)/(high-low),0.,1.) : 0.5;
        auto c = l.flow ? QColor::fromHsvF((1-t)*0.61,0.85,0.76) : QColor("#a4afb5");
        double width = l.flow > 0 && peakFlow > 0 ? 2.0+6.0*std::sqrt(l.flow/peakFlow) : 1.5;
        QPen pen(c,width);
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        l.path->setPen(pen);
        l.arrow->setBrush(c);
        l.arrow->setPen(QPen(Qt::black,1.2));
    }
}

bool Diagram::exportPng(const QString &path) const
{
    const auto rect = exportRect(scene());
    if (rect.isEmpty()) return false;
    QImage image(exportSize(rect,2400),QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor("#f5f8fa"));
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    scene()->render(&painter,QRectF(QPointF(0,0),image.size()),rect,Qt::KeepAspectRatio);
    painter.end();
    return image.save(path,"PNG");
}

bool Diagram::exportSvg(const QString &path) const
{
    const auto rect = exportRect(scene());
    if (rect.isEmpty()) return false;
    QSvgGenerator generator;
    generator.setFileName(path);
    generator.setSize(exportSize(rect,2400));
    generator.setViewBox(QRect(QPoint(0,0),generator.size()));
    generator.setTitle("Технологическая схема");
    generator.setDescription("Экспорт технологической схемы FlowScheme");
    QPainter painter;
    if (!painter.begin(&generator)) return false;
    painter.fillRect(QRectF(QPointF(0,0),generator.size()),QColor("#f5f8fa"));
    scene()->render(&painter,QRectF(QPointF(0,0),generator.size()),rect,Qt::KeepAspectRatio);
    painter.end();
    return QFileInfo::exists(path) && QFileInfo(path).size() > 0;
}

void Diagram::resizeEvent(QResizeEvent *e)
{
    QGraphicsView::resizeEvent(e);
    if (!lines.empty()) fitInView(sceneRect(),Qt::KeepAspectRatio);
}
