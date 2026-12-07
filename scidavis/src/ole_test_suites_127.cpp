#include "ole_test_common.h"
#include "CanvasInlineTextEditor.h"
#include "GraphInspectorDock.h"
#include "ScalePicker.h"
#include "TitlePicker.h"

#include <QCheckBox>
#include <QElapsedTimer>
#include <QImage>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QTabWidget>
#include <QTextCursor>
#include <QToolButton>
#include <QUndoStack>
#include <QWheelEvent>

#include <cmath>
#include <iostream>

// Suite 127: canvas direct editing (graph operation improvements,
// docs/ToriGraph_グラフ操作改善候補_2026-12-07.md, items 1, 5, 7, 10, 15, 17, 20, 23, 29, 30, 32).
// Every check drives the same entry point a user's click, wheel or key reaches.
namespace {
int failures127 = 0;
#define CHECK127(condition, message)                                                               \
    do {                                                                                          \
        if (!(condition)) {                                                                       \
            std::cerr << "[FAIL] 127: " << message << " (line " << __LINE__ << ")\n";             \
            ++failures127;                                                                         \
        }                                                                                         \
    } while (0)

void pump127(int ms = 60)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms)
        QApplication::processEvents(QEventLoop::AllEvents, 20);
}

Table *table127(ApplicationWindow *w, const QString &name, int rows, int cols)
{
    Table *t = w->newTable(name, rows, cols);
    return t;
}

void click127(QWidget *target, const QPoint &pos, Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    QMouseEvent press(QEvent::MouseButtonPress, pos, target->mapToGlobal(pos), Qt::LeftButton,
                      Qt::LeftButton, mods);
    QCoreApplication::sendEvent(target, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, pos, target->mapToGlobal(pos), Qt::LeftButton,
                        Qt::NoButton, mods);
    QCoreApplication::sendEvent(target, &release);
}

void key127(QWidget *target, int key, Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    QKeyEvent ev(QEvent::KeyPress, key, mods);
    QCoreApplication::sendEvent(target, &ev);
}

bool showBar127(GraphMiniToolbar *bar)
{
    // The popup timer would show the bar 180 ms later; run it now.
    QMetaObject::invokeMethod(bar, "onPopupTimerTimeout", Qt::DirectConnection);
    return !bar->isHidden();
}

template<typename T>
T *visibleChild127(QWidget *parent, const QString &name)
{
    for (T *w : parent->findChildren<T *>(name)) {
        if (!w->isHidden())
            return w;
    }
    return nullptr;
}

bool inputSize127(GraphMiniToolbar *bar, const char *slot, double size)
{
    bool found = false;
    QTimer::singleShot(0, qApp, [&]() {
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (auto *dialog = qobject_cast<QInputDialog *>(widget)) {
                if (!dialog->isVisible())
                    continue;
                found = true;
                dialog->setDoubleValue(size);
                dialog->accept();
                return;
            }
        }
    });
    QMetaObject::invokeMethod(bar, slot, Qt::DirectConnection);
    pump127();
    return found;
}

//! Counts pixels of the fixed selection colour (amber halo over white) in the canvas.
int accentPixels127(Graph *g)
{
    QWidget *canvas = g->plotWidget()->canvas();
    g->plotWidget()->replot();
    const QImage img = canvas->grab().toImage();
    int n = 0;
    for (int y = 0; y < img.height(); y += 1) {
        for (int x = 0; x < img.width(); x += 1) {
            const QColor c = img.pixelColor(x, y);
            if (c.red() > 225 && c.green() > 150 && c.green() < 225 && c.blue() < 160)
                ++n;
        }
    }
    return n;
}

double fontPt127(const QFont &f)
{
    return f.pointSizeF() > 0 ? f.pointSizeF() : double(f.pointSize());
}

void setPt127(Graph *g, int axis, double title, double ticks)
{
    QFont t = g->axisTitleFont(axis);
    t.setPointSizeF(title);
    g->setAxisTitleFont(axis, t);
    QFont n = g->axisFont(axis);
    n.setPointSizeF(ticks);
    g->setAxisFont(axis, n);
}
} // namespace

int runSuite127CanvasDirectEditing(ApplicationWindow *)
{
    std::cout << "[INFO] Running Suite 127: canvas direct editing...\n";
    failures127 = 0;
    const QVariant previousInteractive = qApp->property("torigraph_noninteractive");
    const bool previousQuit = QApplication::quitOnLastWindowClosed();
    const bool previousMini = GraphMiniToolbar::isMiniToolbarEnabled();
    QApplication::setQuitOnLastWindowClosed(false);
    qApp->setProperty("torigraph_noninteractive", true);

    auto *window = new ApplicationWindow();
    window->applyUserSettings();
    window->confirmCloseTable = false;
    window->confirmClosePlot2D = false;
    window->confirmCloseFolder = false;
    window->resize(1280, 900);
    window->show();
    pump127();

    // Overlapping curves: two identical series, plus an error column for the third.
    Table *t = table127(window, QStringLiteral("Canvas127"), 6, 4);
    for (int r = 0; r < 6; ++r) {
        t->setCell(r, 0, r + 1);
        t->setCell(r, 1, 2.0 * (r + 1));
        t->setCell(r, 2, 2.0 * (r + 1));
        t->setCell(r, 3, 3.0);
    }
    t->setColPlotDesignation(3, SciDAVis::yErr);
    MultiLayer *ml = window->multilayerPlot(
            t, QStringList() << t->colName(1) << t->colName(2), Graph::LineSymbols);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    GraphInspectorDock *dock = window->graphInspectorDock();
    CHECK127(ml && g, "test graph missing");
    if (!ml || !g) {
        delete window;
        qApp->setProperty("torigraph_noninteractive", previousInteractive);
        QApplication::setQuitOnLastWindowClosed(previousQuit);
        return 1;
    }
    window->activateSubWindow(ml);
    ml->show();
    ml->resize(760, 640);
    if (dock) {
        dock->setTargetMultiLayer(ml, true);
        dock->show();
        dock->switchToInspectorPage(GraphInspectorDock::PageTabAxis);
    }
    pump127(150);
    g = ml->activeGraph();
    Plot *p = g->plotWidget();
    QwtScaleWidget *xAxisW = p->axisWidget(QwtPlot::xBottom);

    qApp->setProperty("torigraph_noninteractive", QVariant());
    GraphMiniToolbar::setMiniToolbarEnabled(true);
    GraphMiniToolbar *bar = GraphMiniToolbar::instance();

    // ---------------------------------------------------------------------------------------
    // 5. A plain wheel over an axis scrolls the page; Alt (or Shift) + wheel zooms the axis.
    {
        QString status;
        const QMetaObject::Connection conn =
                QObject::connect(g, &Graph::cursorInfo, [&status](const QString &s) { status = s; });
        const double lo0 = p->axisScaleDiv(QwtPlot::xBottom)->lowerBound();
        const double hi0 = p->axisScaleDiv(QwtPlot::xBottom)->upperBound();
        const QPoint at = g->scalePicker->scaleRect(xAxisW).center();
        QWheelEvent plain(QPointF(at), QPointF(xAxisW->mapToGlobal(at)), QPoint(), QPoint(0, 120),
                          Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(xAxisW, &plain);
        CHECK127(std::fabs(p->axisScaleDiv(QwtPlot::xBottom)->lowerBound() - lo0) < 1e-12
                         && std::fabs(p->axisScaleDiv(QwtPlot::xBottom)->upperBound() - hi0) < 1e-12,
                 "5: a plain wheel over the axis changed the axis range");
        CHECK127(status == ScalePicker::axisWheelHint(),
                 "5: a plain wheel over the axis did not show the Alt+wheel hint");
        CHECK127(xAxisW->toolTip() == ScalePicker::axisToolTip()
                         && xAxisW->toolTip().contains(QStringLiteral("Alt")),
                 "5: the axis tooltip does not explain Alt+wheel");
        // Alt+wheel on Windows arrives as a horizontal wheel: both forms zoom.
        QWheelEvent alt(QPointF(at), QPointF(xAxisW->mapToGlobal(at)), QPoint(), QPoint(120, 0),
                        Qt::NoButton, Qt::AltModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(xAxisW, &alt);
        const double lo1 = p->axisScaleDiv(QwtPlot::xBottom)->lowerBound();
        const double hi1 = p->axisScaleDiv(QwtPlot::xBottom)->upperBound();
        CHECK127((hi1 - lo1) < (hi0 - lo0) - 1e-9, "5: Alt+wheel did not zoom the axis");
        QWheelEvent shift(QPointF(at), QPointF(xAxisW->mapToGlobal(at)), QPoint(), QPoint(0, -120),
                          Qt::NoButton, Qt::ShiftModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(xAxisW, &shift);
        CHECK127(p->axisScaleDiv(QwtPlot::xBottom)->upperBound()
                                 - p->axisScaleDiv(QwtPlot::xBottom)->lowerBound()
                         > (hi1 - lo1) + 1e-9,
                 "5: Shift+wheel did not zoom the axis");
        g->scalePicker->flushPendingWheelUndo();
        QObject::disconnect(conn);
        ml->undoStack()->undo();
        pump127();
        g = ml->activeGraph();
        p = g->plotWidget();
        xAxisW = p->axisWidget(QwtPlot::xBottom);
    }

    // ---------------------------------------------------------------------------------------
    // 1 + 10. Mini toolbar axis text sizes: title and tick numbers apart ("Title 14 / Ticks
    // 12"), all four axes while the Inspector's "All 4 axes" is on, the frame never moves.
    {
        for (int a = 0; a < QwtPlot::axisCnt; ++a)
            setPt127(g, a, 14.0, 12.0);
        g->replot();
        pump127();
        bar->popupForAxis(g, QwtPlot::xBottom, QPoint(200, 200));
        CHECK127(showBar127(bar), "10: axis mini toolbar did not show");
        QToolButton *titleLbl = visibleChild127<QToolButton>(bar, "MiniAxisTitleFontSize");
        QToolButton *tickLbl = visibleChild127<QToolButton>(bar, "MiniAxisFontSize");
        CHECK127(titleLbl && tickLbl, "10: axis title / tick number readouts missing");
        if (titleLbl && tickLbl) {
            CHECK127(titleLbl->text().contains(QStringLiteral("14"))
                             && tickLbl->text().contains(QStringLiteral("12"))
                             && titleLbl->text() != tickLbl->text(),
                     "10: readouts do not show title 14 and ticks 12 apart: "
                             << titleLbl->text().toStdString() << " / "
                             << tickLbl->text().toStdString());
        }
        QToolButton *titleInc = visibleChild127<QToolButton>(bar, "MiniAxisTitleFontInc");
        QToolButton *tickInc = visibleChild127<QToolButton>(bar, "MiniAxisTickFontInc");
        CHECK127(titleInc && tickInc && titleInc->toolTip() != tickInc->toolTip(),
                 "10: the +/- buttons do not say whether they change the title or the ticks");

        const QRect frame0 = MultiLayer::layerFrameRect(g);
        const int undo0 = ml->undoStack()->index();
        for (int i = 0; i < 4; ++i) {
            QMetaObject::invokeMethod(bar, "onAxisTitleFontInc", Qt::DirectConnection);
            QMetaObject::invokeMethod(bar, "onAxisFontInc", Qt::DirectConnection);
        }
        pump127();
        CHECK127(std::fabs(fontPt127(g->axisTitleFont(QwtPlot::xBottom)) - 18.0) < 1e-6
                         && std::fabs(fontPt127(g->axisFont(QwtPlot::xBottom)) - 16.0) < 1e-6,
                 "10: title / ticks did not step apart (title "
                         << fontPt127(g->axisTitleFont(QwtPlot::xBottom)) << ", ticks "
                         << fontPt127(g->axisFont(QwtPlot::xBottom)) << ")");
        CHECK127(std::fabs(fontPt127(g->axisTitleFont(QwtPlot::yLeft)) - 18.0) < 1e-6
                         && std::fabs(fontPt127(g->axisFont(QwtPlot::yLeft)) - 16.0) < 1e-6,
                 "10: All 4 axes (default) did not change the left axis too");
        CHECK127(MultiLayer::layerFrameRect(g) == frame0,
                 "1: larger axis text moved or shrank the plot frame");
        CHECK127(ml->undoStack()->index() > undo0, "10: no Undo step for the size change");
        CHECK127(inputSize127(bar, "onAxisPickTitleFontSize", 15.5),
                 "10: axis title size dialog missing");
        CHECK127(std::fabs(fontPt127(g->axisTitleFont(QwtPlot::xBottom)) - 15.5) < 1e-6
                         && std::fabs(fontPt127(g->axisFont(QwtPlot::xBottom)) - 16.0) < 1e-6,
                 "10: entering the title size changed the tick numbers");
        CHECK127(MultiLayer::layerFrameRect(g) == frame0,
                 "1: entering a title size moved the plot frame");

        QCheckBox *all4 = window->findChild<QCheckBox *>(QStringLiteral("InspectorLockAllAxesFont"));
        if (all4) {
            all4->setChecked(false);
            CHECK127(!bar->axisFontAppliesToAllAxes(), "10: toolbar ignored the All 4 axes box");
            QMetaObject::invokeMethod(bar, "onAxisFontDec", Qt::DirectConnection);
            CHECK127(std::fabs(fontPt127(g->axisFont(QwtPlot::xBottom)) - 15.0) < 1e-6
                             && std::fabs(fontPt127(g->axisFont(QwtPlot::yLeft)) - 16.0) < 1e-6,
                     "10: with All 4 axes off, the tick size did not change this axis only");
            all4->setChecked(true);
        } else {
            std::cout << "[INFO] 127: Inspector All 4 axes box not built; scope check skipped\n";
        }
        bar->cancelScheduledAndHide();
        for (int a = 0; a < QwtPlot::axisCnt; ++a)
            setPt127(g, a, 14.0, 12.0);
        g->replot();
        pump127();
    }

    // ---------------------------------------------------------------------------------------
    // 23. Clicking an axis title or the graph title brings up the text toolbar.
    {
        g->setAxisTitle(QwtPlot::xBottom, QStringLiteral("Strain"));
        g->setTitle(QStringLiteral("Graph 127"));
        g->replot();
        pump127();
        xAxisW = p->axisWidget(QwtPlot::xBottom);
        const QRect tr = g->scalePicker->titleRect(xAxisW);
        CHECK127(tr.isValid() && !tr.isEmpty(), "23: axis title has no area");
        click127(xAxisW, tr.center());
        CHECK127(bar->currentTarget() == GraphMiniToolbar::TargetAxisTitle
                         && bar->currentAxisId() == QwtPlot::xBottom,
                 "23: clicking the axis title did not target the title toolbar");
        CHECK127(showBar127(bar), "23: axis title toolbar did not show");
        CHECK127(visibleChild127<QToolButton>(bar, "MiniTitleFontSize")
                         && visibleChild127<QToolButton>(bar, "MiniTitleTextColor")
                         && visibleChild127<QToolButton>(bar, "MiniTitleSubscript"),
                 "23: title toolbar lacks size / colour / format buttons");
        const QRect frame0 = MultiLayer::layerFrameRect(g);
        QMetaObject::invokeMethod(bar, "onTitleFontInc", Qt::DirectConnection);
        CHECK127(std::fabs(fontPt127(g->axisTitleFont(QwtPlot::xBottom)) - 15.0) < 1e-6,
                 "23: title toolbar + did not enlarge the axis title");
        CHECK127(MultiLayer::layerFrameRect(g) == frame0, "23: axis title + moved the frame");
        bar->cancelScheduledAndHide();

        QWidget *titleLabel = p->titleLabel();
        CHECK127(titleLabel && titleLabel->isVisible(), "23: graph title label missing");
        if (titleLabel) {
            click127(titleLabel, titleLabel->rect().center());
            CHECK127(bar->currentTarget() == GraphMiniToolbar::TargetGraphTitle,
                     "23: clicking the graph title did not target the title toolbar");
            CHECK127(showBar127(bar), "23: graph title toolbar did not show");
            const double before = fontPt127(p->title().font());
            const QRect f1 = MultiLayer::layerFrameRect(g);
            QMetaObject::invokeMethod(bar, "onTitleFontInc", Qt::DirectConnection);
            CHECK127(std::fabs(fontPt127(p->title().font()) - (before + 1.0)) < 1e-6,
                     "23: graph title + did not enlarge the title");
            CHECK127(MultiLayer::layerFrameRect(g) == f1, "23: graph title + moved the frame");
            bar->cancelScheduledAndHide();
        }
        g->deselect();
    }

    // ---------------------------------------------------------------------------------------
    // 15. Overlapping curves: clicking the same place again selects the next curve; the
    // selection halo has one fixed colour; the toolbar names the curve and steps with < >.
    {
        g->setTitle(QString());
        g->replot();
        pump127();
        QWidget *canvas = p->canvas();
        const QPoint pt(p->canvasMap(QwtPlot::xBottom).transform(3.0),
                        p->canvasMap(QwtPlot::yLeft).transform(6.0));
        g->deselect();
        const int accent0 = accentPixels127(g);
        click127(canvas, pt);
        const int first = g->currentSelection().primaryId;
        CHECK127(g->currentSelection().kind == Graph::GraphSelection::Curve && first >= 0,
                 "15: clicking a point did not select a curve");
        click127(canvas, pt);
        const int second = g->currentSelection().primaryId;
        CHECK127(second >= 0 && second != first,
                 "15: clicking the same place again did not select the other curve");
        click127(canvas, pt);
        CHECK127(g->currentSelection().primaryId == first,
                 "15: a third click did not come back to the first curve");
        const int accentSel = accentPixels127(g);
        CHECK127(accentSel > accent0 + 20, "15: the selected curve has no fixed-colour halo: "
                                                   << accent0 << " -> " << accentSel);
        g->deselect();
        g->setCurrentSelection({ Graph::GraphSelection::None, -1, -1 });
        const int accentOff = accentPixels127(g);
        CHECK127(accentOff <= accent0 + 2, "15: halo colour appears without a selection: "
                                               << accent0 << " / " << accentOff);

        bar->popupForCurve(g, first, QPoint(220, 220));
        CHECK127(showBar127(bar), "15: curve toolbar did not show");
        QLabel *name = visibleChild127<QLabel>(bar, "MiniCurveName");
        QToolButton *next = visibleChild127<QToolButton>(bar, "MiniCurveNext");
        QToolButton *prev = visibleChild127<QToolButton>(bar, "MiniCurvePrev");
        CHECK127(name && !name->text().trimmed().isEmpty(), "15: toolbar does not name the curve");
        CHECK127(next && prev && next->toolTip().contains(QStringLiteral("]"))
                         && prev->toolTip().contains(QStringLiteral("[")),
                 "15: toolbar lacks < > with the [ ] key hint");
        const QString name0 = name ? name->text() : QString();
        QMetaObject::invokeMethod(bar, "onCurveNext", Qt::DirectConnection);
        pump127();
        CHECK127(bar->currentCurveIndex() != first
                         && g->currentSelection().primaryId == bar->currentCurveIndex(),
                 "15: > did not select the next curve");
        name = visibleChild127<QLabel>(bar, "MiniCurveName");
        CHECK127(name && name->text() != name0, "15: curve name did not follow the selection: "
                         << name0.toStdString() << " -> "
                         << (name ? name->text().toStdString() : std::string("(none)")));
        QMetaObject::invokeMethod(bar, "onCurvePrev", Qt::DirectConnection);
        CHECK127(bar->currentCurveIndex() == first, "15: < did not come back");
        bar->cancelScheduledAndHide();
        g->deselect();
    }

    // ---------------------------------------------------------------------------------------
    // 7 + 29 + 15(error bars). Error bars: colour follows the curve, double-click opens the
    // error bar settings, a selected error bar curve shows the halo.
    {
        const int masterIdx = 0;
        CHECK127(g->addErrorBars(t->colName(1), t, t->colName(3), QwtErrorPlotCurve::Vertical),
                 "7: could not add error bars");
        g->replot();
        pump127();
        int errIdx = -1;
        for (int i = 0; i < g->curves(); ++i) {
            if (dynamic_cast<QwtErrorPlotCurve *>(g->curve(i)))
                errIdx = i;
        }
        auto *er = errIdx >= 0 ? dynamic_cast<QwtErrorPlotCurve *>(g->curve(errIdx)) : nullptr;
        CHECK127(er != nullptr, "7: error bar curve missing");
        if (er) {
            // 7: pick red from the mini toolbar palette
            bar->popupForCurve(g, masterIdx, QPoint(220, 220));
            showBar127(bar);
            bool picked = false;
            QTimer::singleShot(0, qApp, [&]() {
                if (auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget())) {
                    for (QToolButton *sw : menu->findChildren<QToolButton *>()) {
                        if (sw->toolTip() == QStringLiteral("#DC2626")) {
                            picked = true;
                            sw->click();
                            return;
                        }
                    }
                    menu->close();
                }
            });
            QMetaObject::invokeMethod(bar, "onCurvePickColor", Qt::DirectConnection);
            pump127();
            g = ml->activeGraph();
            p = g->plotWidget();
            er = dynamic_cast<QwtErrorPlotCurve *>(g->curve(errIdx));
            CHECK127(picked && g->curve(masterIdx)->pen().color() == QColor(0xDC, 0x26, 0x26),
                     "7: palette pick did not recolour the curve");
            CHECK127(er && er->color() == QColor(0xDC, 0x26, 0x26),
                     "7: the error bars did not take the new curve colour");
            bar->cancelScheduledAndHide();

            // 29: double-click on the bar (off the marker) asks for the error bar settings
            const QPoint onBar(p->canvasMap(QwtPlot::xBottom).transform(4.0),
                               p->canvasMap(QwtPlot::yLeft).transform(8.0 + 2.4));
            // The dialog opens for the active window (as when the user double-clicks it).
            window->activateSubWindow(ml);
            pump127();
            int asked = -2;
            const QMetaObject::Connection conn = QObject::connect(
                    g, &Graph::showPlotDialog, [&asked](int key) { asked = key; });
            QMouseEvent dbl(QEvent::MouseButtonDblClick, onBar, p->canvas()->mapToGlobal(onBar),
                            Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QCoreApplication::sendEvent(p->canvas(), &dbl);
            pump127();
            QObject::disconnect(conn);
            CHECK127(asked == g->curveKey(errIdx),
                     "29: double-clicking an error bar did not open the error bar settings (key "
                             << asked << ", expected " << g->curveKey(errIdx) << ")");
            PlotDialog *pd = nullptr;
            QElapsedTimer waitDlg;
            waitDlg.start();
            while (!pd && waitDlg.elapsed() < 3000) {
                for (QWidget *w : QApplication::topLevelWidgets()) {
                    if (auto *d = qobject_cast<PlotDialog *>(w); d && d->isVisible())
                        pd = d;
                }
                if (!pd)
                    pump127(30);
            }
            CHECK127(pd != nullptr, "29: the plot details dialog did not open");
            if (pd) {
                QTabWidget *tabs = nullptr;
                for (QTabWidget *tw : pd->findChildren<QTabWidget *>()) {
                    if (tw->isVisible() && tw->count() > 0)
                        tabs = tw;
                }
                const QString errTab = QCoreApplication::translate("PlotDialog", "Error Bars");
                bool onErrTab = false;
                for (QTabWidget *tw : pd->findChildren<QTabWidget *>()) {
                    if (tw->currentIndex() >= 0 && tw->tabText(tw->currentIndex()) == errTab)
                        onErrTab = true;
                }
                CHECK127(tabs && onErrTab, "29: the dialog did not open on the Error Bars tab");
                pd->close();
                pump127();
            }

            // 15: a selected error bar curve shows the halo too
            g->setCurrentSelection({ Graph::GraphSelection::ErrorBars, errIdx, -1 });
            CHECK127(accentPixels127(g) > 10, "15: selected error bars show no halo");
            g->setCurrentSelection({ Graph::GraphSelection::None, -1, -1 });
        }
    }

    // ---------------------------------------------------------------------------------------
    // 15(bars). A selected bar series shows the halo.
    {
        Table *bt = table127(window, QStringLiteral("Bars127"), 4, 2);
        for (int r = 0; r < 4; ++r) {
            bt->setCell(r, 0, r + 1);
            bt->setCell(r, 1, r + 2);
        }
        MultiLayer *bml =
                window->multilayerPlot(bt, QStringList() << bt->colName(1), Graph::VerticalBars);
        Graph *bg = bml ? bml->activeGraph() : nullptr;
        CHECK127(bg != nullptr, "15: bar graph missing");
        if (bg) {
            bml->show();
            pump127(120);
            bg->setCurrentSelection({ Graph::GraphSelection::Curve, 0, -1 });
            CHECK127(accentPixels127(bg) > 20, "15: selected bars show no halo");
            bg->setCurrentSelection({ Graph::GraphSelection::None, -1, -1 });
            bml->askOnCloseEvent(false);
            bml->close();
            pump127();
        }
        window->activateSubWindow(ml);
        pump127();
    }

    // ---------------------------------------------------------------------------------------
    // 17 + 20. A text placed on the canvas and cancelled (Esc) or left unchanged disappears;
    // a typed text is one Undo step. The editor names its keys.
    long typedTextKey = -1;
    {
        g = ml->activeGraph();
        p = g->plotWidget();
        QWidget *canvas = p->canvas();
        const int texts0 = g->textMarkerKeys().size();
        const int undo0 = ml->undoStack()->index();
        auto placeText = [&](const QPoint &at) -> CanvasInlineTextEditor * {
            g->drawText(true);
            QMouseEvent press(QEvent::MouseButtonPress, at, canvas->mapToGlobal(at),
                              Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QCoreApplication::sendEvent(canvas, &press);
            pump127();
            return CanvasInlineTextEditor::activeEditor();
        };
        CanvasInlineTextEditor *ed = placeText(QPoint(60, 50));
        CHECK127(ed != nullptr && g->textMarkerKeys().size() == texts0 + 1,
                 "17: placing a text did not open the inline editor");
        if (ed) {
            QLabel *hint = ed->findChild<QLabel *>(QStringLiteral("InlineEditorKeyHint"));
            CHECK127(hint && hint->isVisible() && hint->text().contains(QStringLiteral("Esc"))
                             && hint->text().contains(QStringLiteral("Shift+Enter")),
                     "20: the text editor does not show Enter / Shift+Enter / Esc");
            QPlainTextEdit *te = ed->findChild<QPlainTextEdit *>();
            CHECK127(te != nullptr, "17: text editor field missing");
            if (te)
                key127(te, Qt::Key_Escape);
            pump127();
            CHECK127(g->textMarkerKeys().size() == texts0,
                     "17: Esc left the placeholder text on the canvas");
            CHECK127(ml->undoStack()->index() == undo0, "17: cancelled text left an Undo step");
        }
        ed = placeText(QPoint(60, 50));
        if (ed) {
            ed->close();
            pump127();
            CHECK127(g->textMarkerKeys().size() == texts0 && ml->undoStack()->index() == undo0,
                     "17: closing the editor unchanged left the placeholder text");
        }
        ed = placeText(QPoint(80, 60));
        if (ed) {
            QPlainTextEdit *te = ed->findChild<QPlainTextEdit *>();
            if (te) {
                te->setPlainText(QStringLiteral("H2O"));
                key127(te, Qt::Key_Return);
            }
            pump127();
            CHECK127(g->textMarkerKeys().size() == texts0 + 1
                             && ml->undoStack()->index() == undo0 + 1,
                     "17: typing a new text was not exactly one Undo step ("
                             << ml->undoStack()->index() - undo0 << " steps)");
            ml->undoStack()->undo();
            pump127();
            g = ml->activeGraph();
            CHECK127(g->textMarkerKeys().size() == texts0,
                     "17: one Undo did not take the new text away");
            ml->undoStack()->redo();
            pump127();
            g = ml->activeGraph();
            p = g->plotWidget();
            CHECK127(g->textMarkerKeys().size() == texts0 + 1, "17: Redo did not bring the text back");
            for (long k : g->textMarkerKeys()) {
                if (Legend *l = g->textMarker(k); l && l->text() == QStringLiteral("H2O"))
                    typedTextKey = k;
            }
        }
        g->drawText(false);
        // 20: single-line editors name Enter / Esc
        CanvasInlineTextEditor *axEd = CanvasInlineTextEditor::openForAxisTitle(
                g, QwtPlot::xBottom, QRect(200, 200, 100, 20));
        if (axEd) {
            QLabel *hint = axEd->findChild<QLabel *>(QStringLiteral("InlineEditorKeyHint"));
            CHECK127(hint && hint->text().contains(QStringLiteral("Enter"))
                             && hint->text().contains(QStringLiteral("Esc")),
                     "20: the axis title editor does not show its keys");
            if (QLineEdit *le = axEd->findChild<QLineEdit *>())
                key127(le, Qt::Key_Escape);
            pump127();
        }
    }

    // ---------------------------------------------------------------------------------------
    // 30. x2 / x^2 in the mini toolbar open the text and act on the characters chosen there.
    {
        Legend *txt = typedTextKey >= 0 ? g->textMarker(typedTextKey) : nullptr;
        CHECK127(txt != nullptr, "30: typed text missing");
        if (txt) {
            bar->popupForLegend(g, txt, QPoint(240, 240));
            showBar127(bar);
            QToolButton *sub = visibleChild127<QToolButton>(bar, "MiniLegendSubscript");
            CHECK127(sub != nullptr, "30: subscript button missing for a text");
            const int undo0 = ml->undoStack()->index();
            QMetaObject::invokeMethod(bar, "onLegendToggleSubscript", Qt::DirectConnection);
            pump127();
            CanvasInlineTextEditor *ed = CanvasInlineTextEditor::activeEditor();
            CHECK127(ed != nullptr, "30: x2 did not open the text in place");
            CHECK127(txt->text() == QStringLiteral("H2O") && ml->undoStack()->index() == undo0,
                     "30: x2 changed the text by guessing");
            if (ed) {
                QToolButton *edSub = ed->findChild<QToolButton *>(QStringLiteral("InlineSubscriptButton"));
                CHECK127(edSub && !edSub->styleSheet().isEmpty(),
                         "30: the editor does not point at its subscript button");
                QPlainTextEdit *te = ed->findChild<QPlainTextEdit *>();
                if (te && edSub) {
                    QTextCursor cur = te->textCursor();
                    cur.setPosition(1);
                    cur.setPosition(2, QTextCursor::KeepAnchor);
                    te->setTextCursor(cur);
                    edSub->click();
                    key127(te, Qt::Key_Return);
                }
                pump127();
                g = ml->activeGraph();
                Legend *after = g->textMarker(typedTextKey);
                CHECK127(after && after->text() == QStringLiteral("H<sub>2</sub>O"),
                         "30: subscript was not applied to the chosen character: "
                                 << (after ? after->text().toStdString() : std::string("-")));
            }
            bar->cancelScheduledAndHide();
        }
    }

    // ---------------------------------------------------------------------------------------
    // 32. Empty axis / graph titles: a faint "click to add" shows while the axis is selected
    // (or the layer, for the graph title), and clicking it types the title.
    {
        g = ml->activeGraph();
        p = g->plotWidget();
        g->setAxisTitle(QwtPlot::xBottom, QString());
        g->setTitle(QString());
        g->replot();
        pump127();
        xAxisW = p->axisWidget(QwtPlot::xBottom);
        g->scalePicker->selectLabels(xAxisW, true);
        pump127();
        QLabel *ph = g->scalePicker->emptyTitlePlaceholder();
        CHECK127(ph && ph->isVisible() && g->scalePicker->emptyTitlePlaceholderAxis()
                                                  == QwtPlot::xBottom,
                 "32: no placeholder for the empty x axis title");
        if (ph) {
            CHECK127(!p->isAncestorOf(ph) && !g->isAncestorOf(ph),
                     "32: placeholder is part of the plot (it would be printed)");
            click127(ph, ph->rect().center());
            pump127();
            CanvasInlineTextEditor *ed = CanvasInlineTextEditor::activeEditor();
            CHECK127(ed != nullptr && !ph->isVisible(),
                     "32: clicking the placeholder did not open the title editor");
            if (ed) {
                if (QLineEdit *le = ed->findChild<QLineEdit *>()) {
                    le->setText(QStringLiteral("Strain (%)"));
                    key127(le, Qt::Key_Return);
                }
                pump127();
                g = ml->activeGraph();
                p = g->plotWidget();
                CHECK127(g->axisTitle(QwtPlot::xBottom).contains(QStringLiteral("Strain")),
                         "32: the typed axis title was not set");
            }
        }
        g->deselect();
        g->setCurrentSelection({ Graph::GraphSelection::Layer, -1, -1 });
        pump127();
        QLabel *tph = g->titlePicker->emptyTitlePlaceholder();
        CHECK127(tph && tph->isVisible(), "32: no placeholder for the empty graph title");
        if (tph) {
            click127(tph, tph->rect().center());
            pump127();
            CanvasInlineTextEditor *ed = CanvasInlineTextEditor::activeEditor();
            CHECK127(ed != nullptr, "32: clicking the graph title placeholder opened no editor");
            if (ed) {
                if (QLineEdit *le = ed->findChild<QLineEdit *>()) {
                    le->setText(QStringLiteral("Title 127"));
                    key127(le, Qt::Key_Return);
                }
                pump127();
                g = ml->activeGraph();
                CHECK127(g->plotWidget()->title().text() == QStringLiteral("Title 127"),
                         "32: the typed graph title was not set");
            }
            g->setCurrentSelection({ Graph::GraphSelection::Layer, -1, -1 });
            pump127();
            CHECK127(!g->titlePicker->emptyTitlePlaceholder()
                             || !g->titlePicker->emptyTitlePlaceholder()->isVisible(),
                     "32: placeholder still shown after the title was added");
        }
    }

    bar->cancelScheduledAndHide();
    GraphMiniToolbar::setMiniToolbarEnabled(previousMini);
    qApp->setProperty("torigraph_noninteractive", true);
    window->savedProject();
    window->setOleEmbeddedMode(true);
    delete window;
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    qApp->setProperty("torigraph_noninteractive", previousInteractive);
    QApplication::setQuitOnLastWindowClosed(previousQuit);
    if (failures127 == 0) {
        std::cout << "[PASS] Suite 127 canvas direct editing passed\n";
        return 0;
    }
    std::cerr << "[FAIL] Suite 127: " << failures127 << " check(s) failed\n";
    return 1;
}
