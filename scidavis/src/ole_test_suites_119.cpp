#include "ole_test_common.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QUndoStack>
#include <QWheelEvent>

#include <cmath>
#include <iomanip>

// =============================================================================
// Suite 119: Graph-window mouse / keyboard interaction regressions
//   119a SelectionMoveResizer::add() ignores a target that is already selected
//        (Shift+click in a layer's margin / on a selected legend used to list it twice,
//        so a drag or arrow-key nudge moved it twice as far)
//   119b Enter during a selection drag commits it as one undo step, and the still-held
//        button does not start a second drag
//   119c Esc during an axis-label pan keeps the whole pan undoable in one step
//   119d A wheel zoom still waiting for its 300 ms undo timer is pushed before Undo,
//        so Ctrl+Z reverts the zoom and not the step before it
//   119e Data reader "Move" tool: a plain click (or a click after a rescale) does not
//        rewrite the point with a pixel-rounded value
//   119f Data reader "Mask" tool: a click on the line between two distant points does
//        not mask a point that is far from the cursor
// =============================================================================

namespace {

int g119Failures = 0;

#define CHECK119(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] " << msg << " (line " << __LINE__ << ")" << std::endl;            \
            ++g119Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractiveGuard119
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractiveGuard119()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractiveGuard119()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppWinGuard119
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard119(ApplicationWindow *ptr) : w(ptr)
    {
        if (w) {
            w->applyUserSettings();
            w->confirmCloseTable = false;
            w->confirmCloseMatrix = false;
            w->confirmClosePlot2D = false;
            w->confirmClosePlot3D = false;
            w->confirmCloseFolder = false;
            w->confirmCloseNotes = false;
            MultiLayer::setNewGraphStylePresetId(QString());
            w->resize(1280, 860);
            w->show();
            QApplication::processEvents();
        }
    }
    ~AppWinGuard119()
    {
        if (w) {
            w->savedProject();
            w->setOleEmbeddedMode(true);
            delete w;
        }
        QApplication::processEvents();
    }
    ApplicationWindow *operator->() const { return w; }
    operator ApplicationWindow *() const { return w; }
};

void sendMouse119(QWidget *target, QEvent::Type type, const QPoint &pos, Qt::MouseButton button,
                  Qt::MouseButtons buttons, Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    QMouseEvent ev(type, pos, target->mapToGlobal(pos), button, buttons, mods);
    QCoreApplication::sendEvent(target, &ev);
}

void sendKey119(QWidget *target, int key, Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    QKeyEvent ev(QEvent::KeyPress, key, mods);
    QCoreApplication::sendEvent(target, &ev);
}

// A table with x in column 1, y in column 2 and one line+symbol graph of it.
MultiLayer *makeGraph119(ApplicationWindow *w, const QString &name, const QVector<double> &xs,
                         const QVector<double> &ys, Table **tOut = nullptr)
{
    Table *t = w->newTable(name, xs.size(), 2);
    if (!t)
        return nullptr;
    for (int i = 0; i < xs.size(); ++i) {
        t->setCell(i, 0, xs[i]);
        t->setCell(i, 1, ys[i]);
    }
    if (tOut)
        *tOut = t;
    MultiLayer *ml = w->multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols);
    if (!ml)
        return nullptr;
    w->activateSubWindow(ml);
    ml->resize(640, 520);
    ml->show();
    QApplication::processEvents();
    if (Graph *g = ml->activeGraph())
        g->replot();
    QApplication::processEvents();
    return ml;
}

long legendKey119(Graph *g)
{
    if (!g || !g->legend())
        return -1;
    for (int k : g->textMarkerKeys()) {
        if (g->textMarker(k) == g->legend())
            return k;
    }
    return -1;
}

double xMin119(Graph *g)
{
    const QwtScaleDiv *d = g->plotWidget()->axisScaleDiv(QwtPlot::xBottom);
    return d ? qMin(d->lowerBound(), d->upperBound()) : std::nan("");
}

double xMax119(Graph *g)
{
    const QwtScaleDiv *d = g->plotWidget()->axisScaleDiv(QwtPlot::xBottom);
    return d ? qMax(d->lowerBound(), d->upperBound()) : std::nan("");
}

bool near119(double a, double b)
{
    return std::fabs(a - b) <= 1e-9 * qMax(1.0, qMax(std::fabs(a), std::fabs(b)));
}

} // namespace

int runSuite119GraphMouseKeyboardInteraction(ApplicationWindow * /*mw*/)
{
    std::cout << "[INFO] Running Suite 119: Graph-window mouse / keyboard interaction "
                 "regressions...\n";
    g119Failures = 0;
    NonInteractiveGuard119 niGuard;

    const QVector<double> xs { 1.0, 2.0, 3.0, 4.0, 5.0, 6.0 };
    const QVector<double> ys { 0.1234567891, 0.9876543217, 0.3141592653, 0.7182818284,
                               0.5772156649, 0.4142135623 };

    // -------------------------------------------------------------------------
    // 119a: a target selected twice is moved once
    // -------------------------------------------------------------------------
    {
        AppWinGuard119 w(new ApplicationWindow());
        MultiLayer *ml = makeGraph119(w, QStringLiteral("GG119a"), xs, ys);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK119(g != nullptr, "119a: graph not created");
        if (g) {
            // Layer: click on the layer, then Shift+click in its 5 px margin (same layer).
            QWidget *layerCanvas = g->parentWidget();
            const QRect geo0 = g->geometry();
            const QPoint inLayer = layerCanvas->mapTo(ml, geo0.center());
            const QPoint inMargin = layerCanvas->mapTo(ml, QPoint(geo0.right() + 2, geo0.center().y()));
            sendMouse119(ml, QEvent::MouseButtonPress, inLayer, Qt::LeftButton, Qt::LeftButton);
            sendMouse119(ml, QEvent::MouseButtonRelease, inLayer, Qt::LeftButton, Qt::NoButton);
            sendMouse119(ml, QEvent::MouseButtonPress, inMargin, Qt::LeftButton, Qt::LeftButton,
                         Qt::ShiftModifier);
            sendMouse119(ml, QEvent::MouseButtonRelease, inMargin, Qt::LeftButton, Qt::NoButton,
                         Qt::ShiftModifier);
            QApplication::processEvents();
            SelectionMoveResizer *layerSel = nullptr;
            for (SelectionMoveResizer *s :
                 layerCanvas->findChildren<SelectionMoveResizer *>(QString(),
                                                                   Qt::FindDirectChildrenOnly)) {
                if (s && s->contains(g))
                    layerSel = s;
            }
            CHECK119(layerSel != nullptr, "119a: clicking the layer did not create a layer selector");
            if (layerSel) {
                const QPoint before = g->geometry().topLeft();
                sendKey119(layerSel, Qt::Key_Right);
                QApplication::processEvents();
                const QPoint delta = g->geometry().topLeft() - before;
                CHECK119(delta == QPoint(2, 0),
                         "119a: Shift+click in the layer margin listed the layer twice; a 2 px "
                         "nudge moved it by " << delta.x() << " px");
                ml->clearLayerSelector();
                QApplication::processEvents();
            }

            // Legend: selected, then Shift-added again (same marker).
            const long lk = legendKey119(g);
            CHECK119(lk >= 0, "119a: graph has no legend");
            if (lk >= 0) {
                g->legend()->setOrigin(QPoint(80, 40));
                g->replot();
                g->setSelectedMarker(lk, false);
                g->setSelectedMarker(lk, true);
                QApplication::processEvents();
                SelectionMoveResizer *sel =
                        g->plotWidget()->canvas()->findChild<SelectionMoveResizer *>();
                CHECK119(sel != nullptr, "119a: no marker selector for the legend");
                if (sel) {
                    const QPoint before = g->legend()->rect().topLeft();
                    sendKey119(sel, Qt::Key_Down);
                    QApplication::processEvents();
                    const QPoint delta = g->legend()->rect().topLeft() - before;
                    CHECK119(delta == QPoint(0, 2),
                             "119a: legend selected twice; a 2 px nudge moved it by "
                                     << delta.y() << " px");
                }
                g->deselectMarker();
                QApplication::processEvents();
            }
        }
    }

    // -------------------------------------------------------------------------
    // 119b: Enter during a legend drag = one undo step, no second drag
    // -------------------------------------------------------------------------
    {
        AppWinGuard119 w(new ApplicationWindow());
        MultiLayer *ml = makeGraph119(w, QStringLiteral("GG119b"), xs, ys);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        const long lk = legendKey119(g);
        CHECK119(g && lk >= 0 && ml->undoStack(), "119b: graph / legend / undo stack missing");
        if (g && lk >= 0 && ml->undoStack()) {
            QWidget *canvas = g->plotWidget()->canvas();
            g->legend()->setOrigin(QPoint(60, 40));
            g->replot();
            QApplication::processEvents();
            g->setSelectedMarker(lk, false);
            QApplication::processEvents();
            SelectionMoveResizer *sel = canvas->findChild<SelectionMoveResizer *>();
            CHECK119(sel != nullptr, "119b: no selector for the legend");
            if (sel) {
                const QPoint orig = g->legend()->rect().topLeft();
                const QPoint p0 = g->legend()->rect().center();
                const int count0 = ml->undoStack()->count();
                sendMouse119(sel, QEvent::MouseButtonPress, p0, Qt::LeftButton, Qt::LeftButton);
                sendMouse119(sel, QEvent::MouseMove, p0 + QPoint(20, 0), Qt::NoButton,
                             Qt::LeftButton);
                sendMouse119(sel, QEvent::MouseMove, p0 + QPoint(40, 0), Qt::NoButton,
                             Qt::LeftButton);
                sendKey119(sel, Qt::Key_Return);
                QApplication::processEvents();
                // Button still held: further moves must not start another drag.
                sendMouse119(sel, QEvent::MouseMove, p0 + QPoint(50, 0), Qt::NoButton,
                             Qt::LeftButton);
                sendMouse119(sel, QEvent::MouseMove, p0 + QPoint(70, 0), Qt::NoButton,
                             Qt::LeftButton);
                sendMouse119(sel, QEvent::MouseButtonRelease, p0 + QPoint(70, 0), Qt::LeftButton,
                             Qt::NoButton);
                QApplication::processEvents();
                const QPoint moved = g->legend()->rect().topLeft() - orig;
                CHECK119(moved == QPoint(40, 0),
                         "119b: Enter at +40 px then release at +70 px left the legend at +"
                                 << moved.x() << " px (expected +40)");
                CHECK119(ml->undoStack()->count() == count0 + 1,
                         "119b: drag committed with Enter pushed "
                                 << (ml->undoStack()->count() - count0)
                                 << " undo steps (expected 1)");
                w->activateSubWindow(ml);
                w->undo();
                QApplication::processEvents();
                g = ml->activeGraph();
                CHECK119(g && g->legend() && g->legend()->rect().topLeft() == orig,
                         "119b: Undo did not put the legend back after an Enter-committed drag");
            }
        }
    }

    // -------------------------------------------------------------------------
    // 119c: Esc during an axis pan keeps the whole pan in one undo step
    // -------------------------------------------------------------------------
    {
        AppWinGuard119 w(new ApplicationWindow());
        MultiLayer *ml = makeGraph119(w, QStringLiteral("GG119c"), xs, ys);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK119(g && g->scalePicker && ml->undoStack(), "119c: graph / scale picker missing");
        if (g && g->scalePicker && ml->undoStack()) {
            QwtScaleWidget *sw = g->plotWidget()->axisWidget(QwtPlot::xBottom);
            CHECK119(sw != nullptr, "119c: no xBottom scale widget");
            if (sw) {
                const double lo0 = xMin119(g);
                const double hi0 = xMax119(g);
                const QRect ticks = g->scalePicker->scaleRect(sw);
                const QPoint p0(ticks.left() + ticks.width() / 3, ticks.center().y());
                const int count0 = ml->undoStack()->count();
                sendMouse119(sw, QEvent::MouseButtonPress, p0, Qt::LeftButton, Qt::LeftButton);
                sendMouse119(sw, QEvent::MouseMove, p0 + QPoint(30, 0), Qt::NoButton,
                             Qt::LeftButton);
                sendMouse119(sw, QEvent::MouseMove, p0 + QPoint(80, 0), Qt::NoButton,
                             Qt::LeftButton);
                const double loPanned = xMin119(g);
                CHECK119(!near119(loPanned, lo0), "119c: dragging the axis labels did not pan");
                sendKey119(sw, Qt::Key_Escape);
                sendMouse119(sw, QEvent::MouseMove, p0 + QPoint(100, 0), Qt::NoButton,
                             Qt::LeftButton);
                sendMouse119(sw, QEvent::MouseButtonRelease, p0 + QPoint(100, 0), Qt::LeftButton,
                             Qt::NoButton);
                QApplication::processEvents();
                CHECK119(near119(xMin119(g), loPanned),
                         "119c: the axis kept panning after Esc while the button was held");
                CHECK119(ml->undoStack()->count() == count0 + 1,
                         "119c: pan ended with Esc pushed " << (ml->undoStack()->count() - count0)
                                                            << " undo steps (expected 1)");
                w->activateSubWindow(ml);
                w->undo();
                QApplication::processEvents();
                g = ml->activeGraph();
                CHECK119(g && near119(xMin119(g), lo0) && near119(xMax119(g), hi0),
                         "119c: Undo after an Esc-ended pan did not restore the original x range ["
                                 << lo0 << ", " << hi0 << "], got [" << (g ? xMin119(g) : 0.0)
                                 << ", " << (g ? xMax119(g) : 0.0) << "]");
            }
        }
    }

    // -------------------------------------------------------------------------
    // 119d: Ctrl+Z right after a wheel zoom undoes the zoom (canvas and axis wheel)
    // -------------------------------------------------------------------------
    for (int variant = 0; variant < 2; ++variant) {
        AppWinGuard119 w(new ApplicationWindow());
        MultiLayer *ml = makeGraph119(w, QStringLiteral("GG119d%1").arg(variant), xs, ys);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK119(g && ml->undoStack(), "119d: graph / undo stack missing");
        if (!g || !ml->undoStack())
            continue;
        // Step A: an undoable change before the zoom.
        {
            const QString before = ml->captureUndoSnapshot();
            Graph::ReferenceLineSpec spec;
            spec.orientation = 0;
            spec.value = 0.5;
            spec.label = QStringLiteral("A");
            g->addReferenceLine(spec);
            ml->pushUndoSnapshot(QStringLiteral("Step A"), before);
        }
        CHECK119(g->referenceLines().size() == 1, "119d: step A not applied");
        const double lo0 = xMin119(g);
        QWidget *target = (variant == 0)
                ? static_cast<QWidget *>(g->plotWidget()->canvas())
                : static_cast<QWidget *>(g->plotWidget()->axisWidget(QwtPlot::xBottom));
        const QPoint at = (variant == 0) ? target->rect().center()
                                         : g->scalePicker->scaleRect(
                                                   g->plotWidget()->axisWidget(QwtPlot::xBottom))
                                                   .center();
        // On an axis only Alt/Shift + wheel zooms (a plain wheel scrolls the page, Suite 127).
        QWheelEvent we(QPointF(at), QPointF(target->mapToGlobal(at)), QPoint(), QPoint(0, 120),
                       Qt::NoButton, variant == 0 ? Qt::NoModifier : Qt::AltModifier,
                       Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(target, &we);
        CHECK119(!near119(xMin119(g), lo0),
                 "119d: wheel did not zoom (" << (variant == 0 ? "canvas" : "axis") << ")");
        // Undo at once, before the 300 ms timer pushed the zoom step.
        w->activateSubWindow(ml);
        w->undo();
        QApplication::processEvents();
        g = ml->activeGraph();
        CHECK119(g && g->referenceLines().size() == 1,
                 "119d: Ctrl+Z right after a " << (variant == 0 ? "canvas" : "axis")
                                               << " wheel zoom undid the step before it");
        CHECK119(g && near119(xMin119(g), lo0),
                 "119d: Ctrl+Z right after a " << (variant == 0 ? "canvas" : "axis")
                                               << " wheel zoom did not undo the zoom");
    }

    // -------------------------------------------------------------------------
    // 119e: Move tool, a plain click keeps the exact value
    // -------------------------------------------------------------------------
    {
        AppWinGuard119 w(new ApplicationWindow());
        Table *t = nullptr;
        MultiLayer *ml = makeGraph119(w, QStringLiteral("GG119e"), xs, ys, &t);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK119(g && t, "119e: graph not created");
        if (g && t) {
            Plot *p = g->plotWidget();
            QWidget *canvas = p->canvas();
            g->setActiveTool(new DataPickerTool(g, w, DataPickerTool::Move));
            QApplication::processEvents();
            const int row = 2;
            auto pointPx = [&]() {
                return QPoint(p->transform(QwtPlot::xBottom, t->cell(row, 0)),
                              p->transform(QwtPlot::yLeft, t->cell(row, 1)));
            };
            auto click = [&](const QPoint &pt) {
                sendMouse119(canvas, QEvent::MouseButtonPress, pt, Qt::LeftButton, Qt::LeftButton);
                sendMouse119(canvas, QEvent::MouseButtonRelease, pt, Qt::LeftButton, Qt::NoButton);
                QApplication::processEvents();
            };
            const double x0 = t->cell(row, 0);
            const double y0 = t->cell(row, 1);
            click(pointPx());
            CHECK119(t->cell(row, 0) == x0 && t->cell(row, 1) == y0,
                     "119e: a plain click with the Move tool rewrote the point: ("
                             << t->cell(row, 0) << ", " << std::setprecision(12)
                             << t->cell(row, 1) << ") instead of (" << x0 << ", " << y0 << ")");

            // Rescale, then click the same point again: it must not jump to the old pixel.
            p->setAxisScale(QwtPlot::yLeft, -1.0, 2.0);
            p->replot();
            QApplication::processEvents();
            click(pointPx());
            CHECK119(t->cell(row, 0) == x0 && t->cell(row, 1) == y0,
                     "119e: clicking the same point after a rescale moved it to ("
                             << std::setprecision(12) << t->cell(row, 0) << ", "
                             << t->cell(row, 1) << ")");

            // Positive control: a real drag does move the point.
            const QPoint start = pointPx();
            sendMouse119(canvas, QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
            sendMouse119(canvas, QEvent::MouseMove, start + QPoint(0, -15), Qt::NoButton,
                         Qt::LeftButton);
            sendMouse119(canvas, QEvent::MouseMove, start + QPoint(0, -40), Qt::NoButton,
                         Qt::LeftButton);
            sendMouse119(canvas, QEvent::MouseButtonRelease, start + QPoint(0, -40),
                         Qt::LeftButton, Qt::NoButton);
            QApplication::processEvents();
            CHECK119(t->cell(row, 1) > y0 + 1e-6,
                     "119e: dragging the point 40 px up with the Move tool did not move it");
            g->setActiveTool(nullptr);
            QApplication::processEvents();
        }
    }

    // -------------------------------------------------------------------------
    // 119f: Mask tool, a click on the line far from both points masks nothing
    // -------------------------------------------------------------------------
    {
        AppWinGuard119 w(new ApplicationWindow());
        Table *t = nullptr;
        const QVector<double> fx { 0.0, 10.0 };
        const QVector<double> fy { 0.0, 10.0 };
        MultiLayer *ml = makeGraph119(w, QStringLiteral("GG119f"), fx, fy, &t);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK119(g && t && g->curves() >= 1, "119f: graph not created");
        if (g && t && g->curves() >= 1) {
            Plot *p = g->plotWidget();
            p->setAxisScale(QwtPlot::xBottom, -1.0, 11.0);
            p->setAxisScale(QwtPlot::yLeft, -1.0, 11.0);
            p->replot();
            QApplication::processEvents();
            // Pixel positions are computed right before each click (as in 119e): under load the
            // canvas can still be resized while the tool is activated, and positions computed
            // earlier then point next to the data points.
            auto pointPx = [&](double x, double y) {
                return QPoint(p->transform(QwtPlot::xBottom, x), p->transform(QwtPlot::yLeft, y));
            };
            g->setActiveTool(new DataPickerTool(g, w, DataPickerTool::Mask));
            QApplication::processEvents();
            QWidget *canvas = p->canvas();
            const QPoint a = pointPx(0.0, 0.0);
            const QPoint mid = (a + pointPx(10.0, 10.0)) / 2;
            CHECK119((mid - a).manhattanLength() > 60,
                     "119f: precondition: points should be far apart on screen");
            sendMouse119(canvas, QEvent::MouseButtonPress, mid, Qt::LeftButton, Qt::LeftButton);
            sendMouse119(canvas, QEvent::MouseButtonRelease, mid, Qt::LeftButton, Qt::NoButton);
            QApplication::processEvents();
            DataCurve *dc = dynamic_cast<DataCurve *>(g->curve(0));
            CHECK119(dc != nullptr, "119f: curve 0 is not a DataCurve");
            if (dc) {
                CHECK119(!dc->isPointMasked(0) && !dc->isPointMasked(1),
                         "119f: a click on the middle of the line masked a point "
                                 << (mid - a).manhattanLength() << " px away");
                // Positive control: a click on a point does mask it.
                const QPoint b = pointPx(10.0, 10.0);
                sendMouse119(canvas, QEvent::MouseButtonPress, b, Qt::LeftButton, Qt::LeftButton);
                sendMouse119(canvas, QEvent::MouseButtonRelease, b, Qt::LeftButton, Qt::NoButton);
                QApplication::processEvents();
                CHECK119(dc->isPointMasked(1), "119f: a click on point 2 did not mask it");
            }
            g->setActiveTool(nullptr);
            QApplication::processEvents();
        }
    }

    if (g119Failures == 0)
        std::cout << "[PASS] Suite 119: graph-window mouse / keyboard interaction regressions\n";
    else
        std::cerr << "[FAIL] Suite 119: " << g119Failures << " failure(s)\n";
    return g119Failures == 0 ? 0 : 1;
}
