#include "window.h"
#include <QtWidgets>
#include <QtConcurrent>
#include <QSqlQuery>
#include <QSqlError>
#include <stdexcept>

static QJsonObject readFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) throw std::runtime_error(f.errorString().toStdString());
    QJsonParseError error;
    auto doc = QJsonDocument::fromJson(f.readAll(),&error);
    if (!doc.isObject()) throw std::runtime_error(("Ожидается объект JSON. " + error.errorString()).toStdString());
    return doc.object();
}

Window::Window()
{
    setWindowTitle("Технологическая схема — вариант № 5");
    resize(1140,740);
    auto *bar = addToolBar("Управление");
    bar->setMovable(false);
    open = bar->addAction("Открыть JSON");
    inputs = bar->addAction("Входы и доли");
    calculate = bar->addAction("Рассчитать");
    history = bar->addAction("История");
    bar->addSeparator();
    exportPngAction = bar->addAction("Экспорт PNG");
    exportSvgAction = bar->addAction("Экспорт SVG");
    exportPngAction->setEnabled(false);
    exportSvgAction->setEnabled(false);
    bar->addSeparator();
    bar->addWidget(new QLabel(" Допуск "));
    tolerance = new QDoubleSpinBox;
    tolerance->setDecimals(9);
    tolerance->setRange(1e-9,0.1);
    tolerance->setValue(1e-6);
    bar->addWidget(tolerance);
    auto *mode = new QComboBox;
    mode->addItems({"Цвет по расходу","Цвет по температуре"});
    bar->addSeparator();
    bar->addWidget(mode);
    bar->addWidget(new QLabel("  Мин. 🔵 → 🔴 Макс. "));
    auto *split = new QSplitter(Qt::Vertical);
    diagram = new Diagram;
    table = new QTableWidget(0,4);
    table->setHorizontalHeaderLabels({"Поток","Расход, кг/с","Температура, °C","Теплоёмкость, кДж/(кг·К)"});
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    split->addWidget(diagram);
    split->addWidget(table);
    split->setSizes({490,180});
    setCentralWidget(split);
    connect(mode,&QComboBox::currentIndexChanged,this,[this](int i){ diagram->colorByTemperature(i==1); });
    connect(open,&QAction::triggered,this,[this] {
        auto path = QFileDialog::getOpenFileName(this,"Открыть схему",{},"Схемы (*.json)");
        if (path.isEmpty()) return;
        try { load(readFile(path)); }
        catch (const std::exception &e) { QMessageBox::warning(this,"Ошибка схемы",QString::fromUtf8(e.what())); }
    });
    connect(calculate,&QAction::triggered,this,&Window::run);
    connect(inputs,&QAction::triggered,this,&Window::editInputs);
    connect(history,&QAction::triggered,this,&Window::showHistory);
    connect(exportPngAction,&QAction::triggered,this,[this]{ exportDiagram(false); });
    connect(exportSvgAction,&QAction::triggered,this,[this]{ exportDiagram(true); });
    connect(&watcher,&QFutureWatcher<Result>::finished,this,&Window::finish);
    auto dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(dir);
    db = QSqlDatabase::addDatabase("QSQLITE");
    db.setDatabaseName(dir+"/history.sqlite");
    bool databaseReady = db.open();
    QSqlQuery q(db);
    if (!databaseReady || !q.exec("CREATE TABLE IF NOT EXISTS runs(id INTEGER PRIMARY KEY, stamp TEXT, name TEXT, doc TEXT, tol REAL, summary TEXT)"))
        QMessageBox::warning(this,"История недоступна",db.lastError().text()+" "+q.lastError().text());
    load(readFile(":/examples/recycle.json"));
}

Window::~Window() { watcher.waitForFinished(); }

void Window::load(QJsonObject object)
{
    auto parsed = parse(object);
    network = std::move(parsed);
    document = object;
    setWindowTitle(network.name + " — Технологическая схема");
    run();
}

void Window::setBusy(bool busy)
{
    for (auto *action : {open,inputs,calculate,history}) action->setEnabled(!busy);
    const bool hasDiagram = !diagram->scene()->items().isEmpty();
    exportPngAction->setEnabled(!busy && hasDiagram);
    exportSvgAction->setEnabled(!busy && hasDiagram);
    tolerance->setEnabled(!busy);
}

void Window::run()
{
    setBusy(true);
    statusBar()->showMessage("Расчёт…");
    watcher.setFuture(QtConcurrent::run([n=network,t=tolerance->value()] { return solve(n,t); }));
}

void Window::finish()
{
    setBusy(false);
    try {
        auto r = watcher.result();
        diagram->display(network,r);
        exportPngAction->setEnabled(true);
        exportSvgAction->setEnabled(true);
        table->setRowCount(int(r.streams.size()));
        auto status = QString("%1   •   Итераций %2   •   ΔG %3 кг/с   •   ΔT %4 °C   •   Δcp %5 кДж/(кг·К)")
            .arg(r.converged ? "Сошлось" : "Достигнут предел итераций").arg(r.iterations)
            .arg(r.flowError,0,'g',4).arg(r.tempError,0,'g',4).arg(r.cpError,0,'g',4);
        QString summary = status+"\n\n";
        for (int i=0; i<table->rowCount(); ++i) {
            auto s = r.streams[i];
            QStringList row{network.streams[i].id,QString::number(s.flow,'g',10),
                s.flow ? QString::number(s.temperature(),'g',10) : QString("—"),
                s.flow ? QString::number(s.capacity/s.flow,'g',10) : QString("—")};
            for (int j=0; j<4; ++j) table->setItem(i,j,new QTableWidgetItem(row[j]));
            summary += QString("%1   %2 кг/с   %3 °C   cp %4 кДж/(кг·К)\n").arg(row[0],row[1],row[2],row[3]);
        }
        QSqlQuery q(db);
        q.prepare("INSERT INTO runs(stamp,name,doc,tol,summary) VALUES (?,?,?,?,?)");
        q.addBindValue(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"));
        q.addBindValue(network.name);
        q.addBindValue(QString::fromUtf8(QJsonDocument(document).toJson(QJsonDocument::Compact)));
        q.addBindValue(tolerance->value());
        q.addBindValue(summary);
        if (!q.exec()) status += "   Ошибка записи истории: "+q.lastError().text();
        statusBar()->showMessage(status);
    } catch (...) {
        diagram->scene()->clearSelection();
        table->setRowCount(0);
        diagram->hide();
        exportPngAction->setEnabled(false);
        exportSvgAction->setEnabled(false);
        statusBar()->showMessage("Расчёт прерван. Проверьте диапазон параметров.");
        return;
    }
    diagram->show();
}

void Window::exportDiagram(bool svg)
{
    const QString suffix = svg ? "svg" : "png";
    const QString path = QFileDialog::getSaveFileName(this,"Экспорт схемы",network.name+"."+suffix,
        svg ? "SVG (*.svg)" : "PNG (*.png)");
    if (path.isEmpty()) return;
    const bool saved = svg ? diagram->exportSvg(path) : diagram->exportPng(path);
    if (!saved) QMessageBox::warning(this,"Экспорт схемы","Не удалось сохранить файл. Проверьте путь и права доступа.");
}

void Window::editInputs()
{
    QDialog dialog(this);
    dialog.setWindowTitle("Параметры схемы");
    QFormLayout layout(&dialog);
    QJsonObject changed = document;
    struct Field { QString array,key; int index; QLineEdit *edit; };
    std::vector<Field> fields;
    auto add = [&](QString array,int i,QString key,QString description) {
        auto obj = document[array].toArray()[i].toObject();
        auto *edit = new QLineEdit(QString::number(obj[key].toDouble(),'g',16));
        layout.addRow(obj["id"].toString()+" · "+description,edit);
        fields.push_back({array,key,i,edit});
    };
    for (int i=0;i<document["inputs"].toArray().size();++i) {
        add("inputs",i,"flow","Расход, кг/с");
        add("inputs",i,"temperature","Температура, °C");
        add("inputs",i,"cp","Теплоёмкость, кДж/(кг·К)");
    }
    for (int i=0;i<document["streams"].toArray().size();++i)
        if (document["streams"].toArray()[i].toObject().contains("fraction"))
            add("streams",i,"fraction","Доля");
    QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    layout.addRow(&buttons);
    connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(&buttons,&QDialogButtonBox::accepted,&dialog,[&] {
        try {
            for (auto &f : fields) {
                bool ok;
                double value = f.edit->text().trimmed().replace(',','.').toDouble(&ok);
                if (!ok || !std::isfinite(value)) throw std::runtime_error("Введите конечное число");
                auto array = changed[f.array].toArray();
                auto obj = array[f.index].toObject();
                obj[f.key] = value;
                array[f.index] = obj;
                changed[f.array] = array;
            }
            load(changed);
            dialog.accept();
        } catch (const std::exception &e) { QMessageBox::warning(&dialog,"Параметры",QString::fromUtf8(e.what())); }
    });
    dialog.exec();
}

void Window::showHistory()
{
    QDialog dialog(this);
    dialog.setWindowTitle("История расчётов");
    dialog.resize(910,490);
    QVBoxLayout layout(&dialog);
    auto *views = new QSplitter;
    layout.addWidget(views);
    QSqlQuery q(db);
    if (!q.exec("SELECT id,stamp,name,doc,tol,summary FROM runs ORDER BY id DESC")) {
        QMessageBox::warning(this,"История",q.lastError().text());
        return;
    }
    struct Entry { QString title,summary; QJsonObject doc; double tol; };
    QList<Entry> records;
    while (q.next()) {
        records.append({q.value(0).toString()+" · "+q.value(1).toString()+" · "+q.value(2).toString(),
            q.value(5).toString(),QJsonDocument::fromJson(q.value(3).toByteArray()).object(),q.value(4).toDouble()});
    }
    if (records.isEmpty()) { QMessageBox::information(this,"История","Пока нет сохранённых расчётов."); return; }
    QComboBox *first = nullptr;
    for (int col=0; col<2; ++col) {
        auto *panel = new QWidget;
        auto *box = new QVBoxLayout(panel);
        auto *select = new QComboBox;
        if (!col) first = select;
        for (const auto &record : records) select->addItem(record.title);
        box->addWidget(select);
        auto *detail = new QPlainTextEdit;
        detail->setReadOnly(true);
        box->addWidget(detail);
        views->addWidget(panel);
        auto update = [&,detail](int i) {
            detail->setPlainText(records[i].summary+"\nДопуск "+QString::number(records[i].tol)+"\n\n"+
                QString::fromUtf8(QJsonDocument(records[i].doc).toJson()));
        };
        connect(select,&QComboBox::currentIndexChanged,&dialog,update);
        select->setCurrentIndex(std::min(col,int(records.size()-1)));
        update(select->currentIndex());
    }
    auto *restore = new QPushButton("Открыть левую запись и пересчитать");
    layout.addWidget(restore);
    connect(restore,&QPushButton::clicked,&dialog,&QDialog::accept);
    if (dialog.exec()==QDialog::Accepted) {
        auto record = records[first->currentIndex()];
        tolerance->setValue(record.tol);
        load(record.doc);
    }
}
