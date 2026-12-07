#include "ole_test_common.h"

#include <QElapsedTimer>
#include <QLabel>
#include <QMouseEvent>
#include <QSet>

#include <iostream>

// Suite 131: sample graphs and the legend under the mouse.
// サンプルデータの図で軸の題が軸からはみ出して見切れていた（S-N・Paris・Hall–Petch・
// Kissinger）ことと、Y 列が複数あると軸の題が "X"・"Y" に置き換わっていた（Hall–Petch・
// J-R）こと、そして凡例をマウスで掴んで動かせること（新しいグラフと応力ひずみのサンプル）を、
// 画面に出した状態で確かめる。
namespace {
int failures131 = 0;
#define CHECK131(condition, message)                                                               \
    do {                                                                                          \
        if (!(condition)) {                                                                       \
            std::cerr << "[FAIL] 131: " << message << " (line " << __LINE__ << ")\n";             \
            ++failures131;                                                                         \
        }                                                                                         \
    } while (0)

void pump131(int ms = 80)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms)
        QApplication::processEvents(QEventLoop::AllEvents, 20);
}

QList<MultiLayer *> graphWindows131(ApplicationWindow *window)
{
    QList<MultiLayer *> out;
    for (MyWidget *w : window->windowsList()) {
        if (auto *ml = qobject_cast<MultiLayer *>(w))
            out << ml;
    }
    return out;
}

// Every axis title must fit along its own axis: x titles within the axis width, y titles
// (drawn rotated) within the axis height. A longer title is cut off at the axis ends.
void checkAxisTitles131(const QString &where, MultiLayer *ml)
{
    for (Graph *g : ml->layersList()) {
        Plot *p = g ? g->plotWidget() : nullptr;
        if (!p)
            continue;
        for (int axis = 0; axis < QwtPlot::axisCnt; ++axis) {
            if (!p->axisEnabled(axis))
                continue;
            QwtScaleWidget *sw = p->axisWidget(axis);
            if (!sw)
                continue;
            const QwtText title = sw->title();
            const QString text = title.text().trimmed();
            if (text.isEmpty())
                continue;
            const bool horizontal = (axis == QwtPlot::xBottom || axis == QwtPlot::xTop);
            const int need = title.textSize(title.font()).width();
            const int room = horizontal ? sw->width() : sw->height();
            CHECK131(need <= room,
                     where.toStdString() << " / " << ml->objectName().toStdString() << ": axis "
                                         << axis << " title \"" << text.toStdString() << "\" needs "
                                         << need << " px but the axis is " << room << " px");
            CHECK131(text != QLatin1String("X") && text != QLatin1String("Y"),
                     where.toStdString() << " / " << ml->objectName().toStdString() << ": axis "
                                         << axis << " title fell back to \"" << text.toStdString()
                                         << "\"");
        }
    }
}

// Press, move and release the way the window system would deliver them: the press goes to
// the widget under the cursor (the canvas, or the selection frame lying over it) and the
// moves and the release follow that widget (Qt's implicit mouse grab).
void dragOnCanvas131(QWidget *canvas, const QPoint &from, const QPoint &to)
{
    QWidget *target = canvas->childAt(from);
    if (!target)
        target = canvas;
    auto send = [&](QEvent::Type type, const QPoint &canvasPos, Qt::MouseButton button,
                    Qt::MouseButtons buttons) {
        const QPoint local = target->mapFrom(canvas, canvasPos);
        QMouseEvent ev(type, local, target->mapToGlobal(local), button, buttons, Qt::NoModifier);
        QCoreApplication::sendEvent(target, &ev);
        pump131(20);
    };
    send(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
    const int steps = 6;
    for (int i = 1; i <= steps; ++i)
        send(QEvent::MouseMove, from + (to - from) * i / steps, Qt::NoButton, Qt::LeftButton);
    send(QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
}

// Drag the legend by its middle, twice (the second time it is already selected), and check
// it ends where it was dropped and stays there after a replot and a window resize.
void checkLegendDrag131(const QString &where, MultiLayer *ml)
{
    Graph *g = ml ? ml->activeGraph() : nullptr;
    Legend *leg = g ? g->legend() : nullptr;
    CHECK131(g && leg && leg->isVisible(), where.toStdString() << ": no visible legend");
    if (!g || !leg || !leg->isVisible())
        return;
    QWidget *canvas = g->plotWidget()->canvas();
    g->deselect();
    pump131();

    const QPoint deltas[2] = { QPoint(40, 30), QPoint(25, 20) };
    for (int round = 0; round < 2; ++round) {
        leg = g->legend();
        const QPoint before = leg->rect().topLeft();
        const QPoint grab = leg->rect().center();
        // Toward the middle of the canvas, so the legend never leaves it.
        const QPoint mid = canvas->rect().center();
        const QPoint delta(grab.x() > mid.x() ? -deltas[round].x() : deltas[round].x(),
                           grab.y() > mid.y() ? -deltas[round].y() : deltas[round].y());
        dragOnCanvas131(canvas, grab, grab + delta);
        pump131();
        g = ml->activeGraph();
        leg = g ? g->legend() : nullptr;
        if (!leg)
            break;
        const QPoint moved = leg->rect().topLeft() - before;
        CHECK131((moved - delta).manhattanLength() <= 2,
                 where.toStdString() << ": drag " << (round + 1) << " moved the legend by ("
                                     << moved.x() << ", " << moved.y() << "), expected ("
                                     << delta.x() << ", " << delta.y() << ")");
        CHECK131(!g->plotWidget()->property("_toriLegendAnchor").isValid(),
                 where.toStdString() << ": the legend kept its automatic corner after a drag");
    }
    if (!leg)
        return;

    const QPoint dropped = leg->rect().topLeft();
    g->replot();
    pump131();
    CHECK131(g->legend() && g->legend()->rect().topLeft() == dropped,
             where.toStdString() << ": a replot moved the dragged legend back");
    if (QWidget *sub = ml->parentWidget()) {
        sub->resize(sub->size() + QSize(40, 30));
        pump131(200);
        sub->resize(sub->size() - QSize(40, 30));
        pump131(200);
    }
    g = ml->activeGraph();
    CHECK131(g && !g->plotWidget()->property("_toriLegendAnchor").isValid(),
             where.toStdString() << ": resizing the window put the legend back in its corner");
}
} // namespace

int runSuite131SampleGraphsAndLegendDrag(ApplicationWindow *)
{
    std::cout << "[INFO] Running Suite 131: sample graph titles and legend drag...\n";
    failures131 = 0;
    const QVariant previousInteractive = qApp->property("torigraph_noninteractive");
    const bool previousQuit = QApplication::quitOnLastWindowClosed();
    QApplication::setQuitOnLastWindowClosed(false);
    qApp->setProperty("torigraph_noninteractive", true);

    auto *window = new ApplicationWindow();
    window->applyUserSettings();
    window->confirmCloseTable = false;
    window->confirmClosePlot2D = false;
    window->confirmCloseFolder = false;
    window->resize(1280, 900);
    window->show();
    pump131();

    // 131a: every sample graph keeps its axis titles inside the axes.
    QSet<MultiLayer *> seen;
    for (const auto &info : CurveMathTools::listSampleDatasets()) {
        CurveMathTools::loadSampleDataset(window, info.id, true);
        pump131(120);
        for (MultiLayer *ml : graphWindows131(window)) {
            if (seen.contains(ml))
                continue;
            seen.insert(ml);
            checkAxisTitles131(info.id, ml);
        }
    }
    CurveMathTools::analyzeKissinger(window, { 100.0, 200.0, 400.0 }, { 150.0, 162.0, 175.0 },
                                     true, true, true);
    pump131(120);
    for (MultiLayer *ml : graphWindows131(window)) {
        if (!seen.contains(ml))
            checkAxisTitles131(QStringLiteral("kissinger"), ml);
        seen.insert(ml);
    }
    CHECK131(seen.size() >= 20, "only " << seen.size() << " sample graphs were made");

    // 131b: the legend of a plain new graph moves with the mouse.
    {
        Table *t = window->newTable(QStringLiteral("Legend131"), 6, 3);
        for (int r = 0; r < 6; ++r) {
            t->setCell(r, 0, r + 1);
            t->setCell(r, 1, 2.0 * (r + 1));
            t->setCell(r, 2, 0.5 * (r + 1) * (r + 1));
        }
        MultiLayer *ml = window->multilayerPlot(
                t, QStringList() << t->colName(1) << t->colName(2), Graph::LineSymbols);
        pump131(200);
        checkLegendDrag131(QStringLiteral("new graph"), ml);

        // A legend reaching a few px past the right edge (as a frameless legend in the
        // bottom-right corner does) still drags from inside the canvas.
        Graph *g = ml ? ml->activeGraph() : nullptr;
        if (g && g->legend()) {
            QWidget *canvas = g->plotWidget()->canvas();
            const QRect r0 = g->legend()->rect();
            g->legend()->setOrigin(QPoint(canvas->width() - r0.width() + 4, 60));
            g->replot();
            g->deselect();
            pump131();
            const QPoint before = g->legend()->rect().topLeft();
            const QPoint grab = g->legend()->rect().center();
            dragOnCanvas131(canvas, grab, grab + QPoint(-50, 30));
            pump131();
            g = ml->activeGraph();
            const QPoint moved = g && g->legend() ? g->legend()->rect().topLeft() - before
                                                  : QPoint();
            CHECK131((moved - QPoint(-50, 30)).manhattanLength() <= 2,
                     "legend 4 px past the right edge moved by (" << moved.x() << ", "
                                                                   << moved.y()
                                                                   << "), expected (-50, 30)");
        }
    }

    // 131c: so does the legend of the stress-strain sample.
    {
        MultiLayer *ml = CurveMathTools::loadSampleDataset(window, QStringLiteral("tensile_alznmg"),
                                                           true);
        pump131(200);
        checkLegendDrag131(QStringLiteral("tensile_alznmg"), ml);
    }

    window->savedProject();
    delete window;
    QApplication::processEvents();
    qApp->setProperty("torigraph_noninteractive", previousInteractive);
    QApplication::setQuitOnLastWindowClosed(previousQuit);
    if (failures131 == 0)
        std::cout << "[PASS] Suite 131 passed.\n";
    return failures131;
}
