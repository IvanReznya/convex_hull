#pragma once
#include "app_support.h"
#include "geometry/polygons.h"

class HullCanvas : public QWidget {
  public:
    std::vector<QPointF> points;
    QPolygonF hull;
    int dragged = -1;
    std::function<void()> changed;

  protected:
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button() != Qt::LeftButton)
            return;
        auto p = mousePosition(e);
        dragged = -1;
        if (!(e->modifiers() & Qt::ShiftModifier))
            for (size_t i = 0; i < points.size(); ++i)
                if (QLineF(p, points[i]).length() < 12) {
                    dragged = int(i);
                    return;
                }
        points.push_back(p);
        if (changed)
            changed();
        update();
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (dragged < 0 || !(e->buttons() & Qt::LeftButton))
            return;
        auto p = mousePosition(e);
        points[size_t(dragged)] = {std::clamp(p.x(), 0., double(width())),
                                   std::clamp(p.y(), 0., double(height()))};
        if (changed)
            changed();
        update();
    }
    void mouseReleaseEvent(QMouseEvent *) override {
        dragged = -1;
    }
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        canvasBackground(painter, rect());
        painter.setPen(QPen(QColor("#16a34a"), 3));
        painter.setBrush(hull.size() >= 3 ? QBrush(QColor(22, 163, 74, 30)) : QBrush(Qt::NoBrush));
        if (hull.size() >= 3)
            painter.drawPolygon(hull);
        else if (hull.size() == 2)
            painter.drawLine(hull[0], hull[1]);
        for (size_t i = 0; i < points.size(); ++i) {
            painter.setPen(QPen(QColor("#1d4ed8"), 1));
            painter.setBrush(QColor("#2563eb"));
            painter.drawEllipse(points[i], 5.5, 5.5);
            painter.setPen(QColor("#0f172a"));
            painter.drawText(points[i] + QPointF(8, -8), QString("P%1").arg(qulonglong(i + 1)));
        }
    }
};
class TaskWindow : public QMainWindow {
  public:
    HullCanvas *canvas = new HullCanvas;
    QCheckBox *online = new QCheckBox("Онлайн-пересчёт");
    QTextBrowser *result = new QTextBrowser;
    std::vector<geometry::Point> calculatedHull;
    TaskWindow() {
        QVBoxLayout *controls;
        setupWindow(*this, "Выпуклая оболочка", canvas, controls);
        auto *hint =
            new QLabel("Левая кнопка — добавить точку.\nПотяните точку для перемещения.\nShift + "
                       "клик — добавить точку даже рядом с существующей.\n\nОболочка — зелёная. "
                       "Все исходные точки, включая внутренние, остаются синими.");
        hint->setWordWrap(true);
        controls->addWidget(hint);
        online->setChecked(true);
        controls->addWidget(online);
        addButton(controls, "Построить оболочку", [this]() { calculate(); });
        addButton(controls, "Пример", [this]() { example(); });
        addButton(controls, "Очистить", [this]() {
            canvas->points.clear();
            canvas->dragged = -1;
            calculatedHull.clear();
            canvas->hull.clear();
            result->setPlainText("Холст очищен. Добавьте точки.");
            canvas->update();
        });
        controls->addWidget(result, 1);
        canvas->changed = [this]() {
            if (online->isChecked())
                calculate();
            else {
                calculatedHull.clear();
                canvas->hull.clear();
                result->setPlainText("Точки изменены. Нажмите «Построить оболочку».");
                canvas->update();
            }
        };
        connect(online, &QCheckBox::toggled, this, [this](bool enabled) {
            if (enabled)
                calculate();
        });
        calculate();
    }
    void calculate() {
        std::vector<geometry::Point> input;
        for (auto p : canvas->points)
            input.push_back(geometry_qt::toGeometryPoint(p));
        calculatedHull = geometry::convexHull(input);
        canvas->hull.clear();
        for (auto p : calculatedHull)
            canvas->hull << geometry_qt::toQPointF(p);
        QString text = QString("Исходных точек: %1\nВершин оболочки: %2\n\n")
                           .arg(qulonglong(input.size()))
                           .arg(qulonglong(calculatedHull.size()));
        if (calculatedHull.empty())
            text += "Добавьте точки кликами.";
        else if (calculatedHull.size() == 1)
            text += "Оболочка — одна точка. Дубли не создают лишних вершин.";
        else if (calculatedHull.size() == 2)
            text += QString("Оболочка — отрезок. Точки коллинеарны.\nДлина: %1 px.")
                        .arg(geometry::distance(calculatedHull[0], calculatedHull[1]), 0, 'f', 2);
        else
            text += QString("Площадь: %1 px²\nПериметр: %2 px\n\nАлгоритм Эндрю: сортировка и две "
                            "цепочки. Внутренние точки сохраняются.")
                        .arg(geometry::polygonArea(calculatedHull), 0, 'f', 2)
                        .arg(geometry::polygonPerimeter(calculatedHull), 0, 'f', 2);
        result->setPlainText(text);
        canvas->update();
    }
    void example() {
        canvas->points = {{100, 360}, {140, 100}, {360, 80},  {530, 210},
                          {420, 400}, {280, 230}, {220, 200}, {360, 280}};
        calculate();
    }
    void smokeTest() {
        for (auto p : {QPointF(100, 100), QPointF(400, 100), QPointF(400, 350), QPointF(100, 350),
                       QPointF(250, 200)})
            simulateClick(canvas, p);
        ensure(calculatedHull.size() == 4 && canvas->points.size() == 5,
               "hull keeps internal input point");
        online->setChecked(false);
        simulateDrag(canvas, {250, 200}, {600, 250});
        ensure(calculatedHull.empty() && canvas->hull.empty(), "stale hull hidden");
        calculate();
        ensure(calculatedHull.size() == 5, "manual rebuild after moving point outside");
        online->setChecked(true);
        simulateDrag(canvas, {600, 250}, {250, 200});
        ensure(calculatedHull.size() == 4, "online rebuild while dragging");
        canvas->points = {{100, 100}, {100, 100}, {200, 200}, {300, 300}};
        calculate();
        ensure(calculatedHull.size() == 2, "collinear duplicates are safe");
        canvas->points = {{100, 100}, {100, 100}};
        calculate();
        ensure(calculatedHull.size() == 1, "identical points are safe");
        example();
    }
};
