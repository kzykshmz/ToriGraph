/***************************************************************************
    File                 : ole_test_suites_227.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 227: graph rendering, layout and export.
                           One lettered block per fixed defect (227a, 227b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "AssociationsDialog.h"
#include "AxesDialog.h"
#include "CurveStyleOps.h"
#include "CurvesDialog.h"
#include "ExpDecayDialog.h"
#include "ExtraPlotTypes.h"
#include "FunctionCurve.h"
#include "FunctionDialog.h"
#include "GraphInspectorDock.h"
#include "GraphMiniToolbar.h"
#include "GraphStatsAndSurfaceFit.h"
#include "ImageExportDialog.h"
#include "IntDialog.h"
#include "LayoutLint.h"
#include "PlotDialog.h"
#include "QwtErrorPlotCurve.h"
#include "QwtHistogram.h"
#include "QwtPieCurve.h"
#include "RangeSelectorTool.h"
#include "SelectionMoveResizer.h"

#include <QRegularExpression>
#include <QTimer>
#include <gsl/gsl_statistics.h>

namespace {
int g227Failures = 0;

void check227(bool ok, const QString &what)
{
    if (ok)
        return;
    ++g227Failures;
    std::cerr << "Suite 227 FAIL: " << what.toStdString() << std::endl;
}

Table *table227(ApplicationWindow *mw, const QString &name, const QVector<double> &x,
                const QVector<double> &y)
{
    Table *t = mw->newTable(name, x.size(), 2);
    for (int r = 0; r < x.size(); ++r) {
        t->setCell(r, 0, x[r]);
        t->setCell(r, 1, y[r]);
    }
    return t;
}

void close227(MyWidget *w)
{
    if (!w)
        return;
    w->askOnCloseEvent(false);
    w->close();
}

//! Legends that list curves (free text markers are not counted).
QStringList curveLegends227(Graph *g)
{
    QStringList found;
    for (int key : g->textMarkerKeys()) {
        Legend *leg = g->textMarker(key);
        if (leg && leg->text().contains(QStringLiteral("\\c{")))
            found << leg->text();
    }
    return found;
}

// 227a: a box / whisker / notch bound <= 0 on a log axis must not drop the rest of the box
void testBoxOnLogAxis227(ApplicationWindow *mw)
{
    QVector<double> x, y;
    for (int i = 0; i < 20; ++i) {
        x << i + 1;
        y << std::exp(i / 3.0);
    }
    Table *t = table227(mw, QStringLiteral("S227Box"), x, y);
    MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Box);
    BoxCurve *bc = ml ? dynamic_cast<BoxCurve *>(ml->activeGraph()->curve(0)) : nullptr;
    check227(bc != nullptr, "227a: box plot created");
    if (!bc)
        return;

    const double q25 = gsl_stats_quantile_from_sorted_data(y.constData(), 1, y.size(), 0.25);
    const double q50 = gsl_stats_median_from_sorted_data(y.constData(), 1, y.size());
    const double q75 = gsl_stats_quantile_from_sorted_data(y.constData(), 1, y.size(), 0.75);
    const double mean = gsl_stats_mean(y.constData(), 1, y.size());
    const double sd = gsl_stats_sd(y.constData(), 1, y.size());
    check227(q50 - 1.57 * (q75 - q25) / std::sqrt(20.0) < 0.0 && mean - sd < 0.0,
             "227a: the data must have a lower notch bound and mean - SD below 0");

    QwtScaleMap xMap, yMap;
    xMap.setScaleInterval(bc->x(0) - 1.0, bc->x(0) + 1.0);
    xMap.setPaintInterval(0, 200);
    yMap.setTransformation(new QwtScaleTransformation(QwtScaleTransformation::Log10));
    yMap.setScaleInterval(0.5, 1000.0);
    yMap.setPaintInterval(600, 0);
    auto render = [&]() {
        QImage img(200, 601, QImage::Format_RGB32);
        img.fill(Qt::white);
        QPainter p(&img);
        static_cast<QwtPlotItem *>(bc)->draw(&p, xMap, yMap, QRect(0, 0, 200, 601));
        return img;
    };
    auto isFill = [&](const QImage &img, int px, double v) {
        return img.pixelColor(px, yMap.transform(v)) == QColor(Qt::red);
    };
    auto hasInk = [&](const QImage &img, int px, double v) {
        for (int d = -1; d <= 1; ++d) // the pen may land on a neighbouring row / column
            if (img.pixelColor(px, yMap.transform(v) + d) != QColor(Qt::white)
                || img.pixelColor(px + d, yMap.transform(v)) != QColor(Qt::white))
                return true;
        return false;
    };

    bc->setBrush(QBrush(Qt::red));
    bc->setPen(QPen(Qt::black, 1.0));
    bc->setBoxStyle(BoxCurve::Notch);
    bc->setBoxRange(BoxCurve::r25_75, 75.0);
    bc->setWhiskersRange(BoxCurve::Tukey15IQR, 1.5);
    const QImage notch = render();
    check227(isFill(notch, 70, q25 * 1.1), "227a: notched box is filled just above Q1");
    check227(isFill(notch, 70, q75 / 1.1), "227a: notched box is filled just below Q3");
    check227(!isFill(notch, 70, q50), "227a: the notch cuts in at the median");
    check227(!isFill(notch, 70, q25 / 1.2) && !isFill(notch, 70, q75 * 1.2),
             "227a: nothing is filled outside the notched box");

    bc->setBoxStyle(BoxCurve::Rect);
    bc->setWhiskersRange(BoxCurve::SD, 1.0);
    const QImage sdWhisker = render();
    check227(hasInk(sdWhisker, 92, mean + sd), "227a: the upper SD whisker keeps its cap");
    check227(hasInk(sdWhisker, 100, 1.0), "227a: the lower SD whisker runs down to the axis end");
    check227(isFill(sdWhisker, 70, q25 * 1.1), "227a: the box beside SD whiskers is drawn");

    bc->setWhiskersRange(BoxCurve::None, 0.0);
    bc->setBoxRange(BoxCurve::SD, 1.0);
    const QImage sdBox = render();
    check227(isFill(sdBox, 70, 100.0) && isFill(sdBox, 70, 1.0),
             "227a: a mean +/- SD box is drawn from the axis end up to mean + SD");
    check227(!isFill(sdBox, 70, (mean + sd) * 1.2), "227a: the SD box ends at mean + SD");
    close227(ml);
    close227(t);
}

// 227b: Pareto and Q-Q plots carry one legend that lists both curves
void testOneLegend227(ApplicationWindow *mw)
{
    Table *t = table227(mw, QStringLiteral("S227Legend"), { 1, 2, 3, 4, 5, 6 },
                        { 15, 80, 35, 50, 20, 42 });
    for (int kind = 0; kind < 2; ++kind) {
        const QString what = kind == 0 ? QStringLiteral("Pareto") : QStringLiteral("Q-Q");
        t->deselectAll();
        t->setCellsSelected(0, 1, 5, 1, true);
        mw->activateSubWindow(t);
        if (kind == 0)
            mw->plotPareto();
        else
            mw->plotQQ();
        MultiLayer *ml = qobject_cast<MultiLayer *>(mw->windowsList().last());
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check227(g && g->curves() == 2, "227b: " + what + " plot has two curves");
        if (!g)
            continue;
        const QStringList legends = curveLegends227(g);
        check227(legends.size() == 1,
                 QStringLiteral("227b: %1 plot has %2 legends").arg(what).arg(legends.size()));
        check227(!legends.isEmpty() && legends.first().contains(QLatin1String("\\c{1}"))
                         && legends.first().contains(QLatin1String("\\c{2}")),
                 "227b: the " + what + " legend lists both curves");
        close227(ml);
    }
}

// 227c: analysis dialogs offer the range of the data, not of the drawn symbols
void testAnalysisRange227(ApplicationWindow *mw)
{
    QVector<double> x, y;
    for (int i = 0; i <= 10; ++i) {
        x << i + 5;
        y << 2.0 * i + 3.0;
    }
    Table *t = table227(mw, QStringLiteral("S227Range"), x, y);
    for (int style : { int(Graph::LineSymbols), int(Graph::VerticalBars) }) {
        MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), style);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check227(g && g->curves() == 1, "227c: graph created");
        if (!g)
            continue;
        g->replot();
        double lo = 0.0, hi = 0.0;
        g->range(0, lo, hi);
        check227(lo == 5.0 && hi == 15.0,
                 QStringLiteral("227c: style %1 range %2..%3, expected 5..15")
                         .arg(style).arg(lo, 0, 'g', 12).arg(hi, 0, 'g', 12));

        IntDialog dlg(mw);
        dlg.setGraph(g);
        const QList<QLineEdit *> edits = dlg.findChildren<QLineEdit *>();
        check227(edits.size() == 2 && edits[0]->text() == QLatin1String("5")
                         && edits[1]->text() == QLatin1String("15"),
                 "227c: integration limits " + (edits.size() == 2 ? edits[0]->text() + ".."
                                 + edits[1]->text() : QString()));
        if (edits.size() == 2) { // "max" typed into the upper limit
            edits[1]->setText(QStringLiteral("max"));
            dlg.accept();
            check227(edits[1]->text() == QLatin1String("15"),
                     "227c: 'max' becomes " + edits[1]->text());
        }

        ExpDecayDialog decay(1, mw);
        decay.setGraph(g);
        QStringList shown;
        for (QLineEdit *e : decay.findChildren<QLineEdit *>())
            shown << e->text();
        // amplitude 23 - 3, start 5, y offset 3
        check227(shown.contains(QStringLiteral("20")) && shown.contains(QStringLiteral("5"))
                         && shown.contains(QStringLiteral("3")),
                 "227c: exponential fit fields " + shown.join(QStringLiteral(" | ")));
        close227(ml);
    }
    close227(t);

    // Limits shown rounded to the display digits still take in the first and the last point.
    Table *t2 = table227(mw, QStringLiteral("S227Round"), { 5.0000567, 6, 7, 10.1234321 },
                         { 1, 2, 3, 4 });
    for (int style : { int(Graph::Line), int(Graph::LineSymbols) }) {
        MultiLayer *ml = mw->multilayerPlot(t2, QStringList() << t2->colName(1), style);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        if (!g)
            continue;
        g->replot();
        IntDialog dlg(mw);
        dlg.setGraph(g);
        dlg.accept();
        QwtPlotCurve *res = g->curves() == 2 ? g->curve(1) : nullptr;
        check227(res && res->dataSize() == 4,
                 QStringLiteral("227c: style %1: integral over %2 of 4 points")
                         .arg(style).arg(res ? int(res->dataSize()) : 0));

        // a limit may be an expression
        const QList<QLineEdit *> edits = dlg.findChildren<QLineEdit *>();
        const int before = g->curves();
        if (edits.size() == 2) {
            edits[0]->setText(QStringLiteral("5+1"));
            dlg.accept();
        }
        res = g->curves() == before + 1 ? g->curve(before) : nullptr;
        check227(res && res->dataSize() == 3,
                 QStringLiteral("227c: integral from 5+1 over %1 of 3 points")
                         .arg(res ? int(res->dataSize()) : 0));
        close227(ml);
    }
    close227(t2);

    // The end of the range is the last point itself, not first + width (one rounding below it).
    Table *t3 = table227(mw, QStringLiteral("S227Exact"), { 0.2, 0.5, 0.9 }, { 1, 2, 3 });
    if (MultiLayer *ml = mw->multilayerPlot(t3, QStringList() << t3->colName(1), Graph::Line)) {
        double lo = 0.0, hi = 0.0;
        ml->activeGraph()->range(0, lo, hi);
        check227(lo == 0.2 && hi == 0.9,
                 QStringLiteral("227c: the range ends %1 off the last point").arg(hi - 0.9));
        close227(ml);
    }
    close227(t3);
}

// 227d: data selectors left at the two ends of a curve with symbols are still "the whole curve"
void testWholeCurveSelection227(ApplicationWindow *mw)
{
    Table *t = table227(mw, QStringLiteral("S227Sel"), { 5, 6, 7, 8, 9, 10 },
                        { 1, 4, 2, 5, 3, 6 });
    MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    check227(g && g->enableRangeSelectors(), "227d: data selectors enabled");
    if (g) {
        QDialog host(mw);
        XFunctionDialogFrame frame(QStringLiteral("S227"), mw, &host);
        QVBoxLayout lay(&host);
        frame.addToLayout(&lay, nullptr);
        frame.initializeInput(g, nullptr);
        check227(frame.isRangeAuto(), "227d: the whole curve stays an automatic range");
        g->disableTools();
    }
    close227(ml);
    close227(t);
}

// 227e: "a<b" is a comparison, not the start of a <b> tag
void testLessThanInTitles227(ApplicationWindow *mw)
{
    MultiLayer *ml = mw->newGraph(QStringLiteral("S227Title"));
    Graph *g = ml ? ml->activeGraph() : nullptr;
    check227(g != nullptr, "227e: graph created");
    if (!g)
        return;
    for (const QString &title : { QStringLiteral("a<b"), QStringLiteral("n (x<i)") }) {
        g->setAxisTitle(QwtPlot::xBottom, title);
        const QString drawn = g->plotWidget()->axisTitle(QwtPlot::xBottom).text();
        check227(!Qt::mightBeRichText(drawn) && drawn == title,
                 "227e: '" + title + "' is drawn from '" + drawn + "'");
        check227(g->axisTitle(QwtPlot::xBottom) == title, "227e: title reads back");
    }
    const QString rich = QStringLiteral("<i>T</i> / K");
    g->setAxisTitle(QwtPlot::xBottom, rich);
    check227(Qt::mightBeRichText(g->plotWidget()->axisTitle(QwtPlot::xBottom).text())
                     && g->axisTitle(QwtPlot::xBottom) == rich,
             "227e: real markup is still rich text");
    close227(ml);

    Matrix *m = mw->newMatrix(QStringLiteral("S227Mat"), 4, 4);
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            m->setCell(r, c, r + c);
    MultiLayer *mlMap = mw->plotColorMap(m);
    Graph *gMap = mlMap ? mlMap->activeGraph() : nullptr;
    Spectrogram *sp = gMap ? dynamic_cast<Spectrogram *>(gMap->plotItem(0)) : nullptr;
    check227(sp != nullptr, "227e: heat map created");
    if (sp) {
        sp->setColorBarTitle(QStringLiteral("a<b"));
        const QString drawn = gMap->plotWidget()->axisTitle(sp->colorScaleAxis()).text();
        check227(drawn == QLatin1String("a<b"), "227e: colour bar title is '" + drawn + "'");
    }
    close227(mlMap);
    close227(m);
}

//! Line and number colour of an axis, as "#rrggbb #rrggbb".
QString axisInk227(Graph *g, int axis)
{
    const QPalette pal = g->plotWidget()->axisWidget(axis)->palette();
    return pal.color(QPalette::Active, QPalette::WindowText).name() + QLatin1Char(' ')
            + pal.color(QPalette::Active, QPalette::Text).name();
}

// 227f: a style sheet set on a parent widget must not turn the coloured axes and frame black
void testAxisColorsAfterRepolish227(ApplicationWindow *mw)
{
    Table *t = table227(mw, QStringLiteral("S227Ink"), { 1, 2, 3, 4 }, { 3, 5, 4, 6 });
    MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    check227(g != nullptr, "227f: graph created");
    if (!g)
        return;
    const QColor line(0x11, 0x22, 0x33), numbers(0xaa, 0x00, 0x55), frame(0x00, 0xaa, 0x55);
    g->setAxesColors(QStringList() << line.name() << line.name() << line.name() << line.name());
    g->setAxesNumColors(QStringList() << numbers.name() << numbers.name() << numbers.name()
                                      << numbers.name());
    g->drawCanvasFrame(true, 2, frame);
    const auto verify = [&](const QString &when) {
        for (int a = 0; a < QwtPlot::axisCnt; ++a)
            check227(axisInk227(g, a) == line.name() + QLatin1Char(' ') + numbers.name(),
                     QStringLiteral("227f: axis %1 is '%2' %3").arg(a).arg(axisInk227(g, a), when));
        check227(g->canvasFrameColor() == frame,
                 "227f: the frame is " + g->canvasFrameColor().name() + " " + when);
    };
    verify(QStringLiteral("at first"));
    const QString sheet = ml->styleSheet();
    ml->setStyleSheet(QStringLiteral("QWidget { background: #f0f0f0; }"));
    QApplication::processEvents();
    verify(QStringLiteral("after a style sheet change"));
    ml->setStyleSheet(sheet);
    const double zoom = ml->pageZoom();
    ml->setPageZoom(zoom * 1.5);
    ml->setPageZoom(zoom);
    QApplication::processEvents();
    verify(QStringLiteral("after zooming the page"));
    close227(ml);
    close227(t);
}

// 227g: the rotation of the Y tick labels is stored after the two fields of older projects
void testLabelRotationFields227(ApplicationWindow *mw)
{
    MultiLayer *ml = mw->newGraph(QStringLiteral("S227Rot"));
    Graph *g = ml ? ml->activeGraph() : nullptr;
    check227(g != nullptr, "227g: graph created");
    if (!g)
        return;
    const int want[QwtPlot::axisCnt] = { 45, -45, 30, 60 }; // yLeft, yRight, xBottom, xTop
    for (int a = 0; a < QwtPlot::axisCnt; ++a)
        g->setAxisLabelRotation(a, want[a]);
    const QString saved = ml->captureUndoSnapshot();
    const QString line = QStringLiteral("LabelsRotation\t30\t60\t45\t-45\n");
    check227(saved.contains(line), "227g: all four rotations are saved");

    const auto rotations = [&]() {
        QStringList r;
        for (int a = 0; a < QwtPlot::axisCnt; ++a)
            r << QString::number(ml->activeGraph()->labelsRotation(a));
        return r.join(QLatin1Char(','));
    };
    for (int a = 0; a < QwtPlot::axisCnt; ++a)
        g->setAxisLabelRotation(a, 0);
    check227(ml->restoreSnapshotInPlace(mw, saved) && rotations() == QLatin1String("45,-45,30,60"),
             "227g: restored rotations are " + rotations());
    QString old = saved;
    old.replace(line, QStringLiteral("LabelsRotation\t30\t60\n"));
    check227(ml->restoreSnapshotInPlace(mw, old) && rotations() == QLatin1String("0,0,30,60"),
             "227g: rotations from an older project are " + rotations());
    close227(ml);
}

// 227h: the copy of a polar curve (no table, but not of type Function either) in the dialogs that
// list the curves of a graph, and in a project
void testPlainCurve227(ApplicationWindow *mw)
{
    Table *t = table227(mw, QStringLiteral("S227Plain"), { 1, 2, 3 }, { 1, 4, 9 });
    MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    check227(g != nullptr, "227h: line plot created");
    if (!g)
        return;
    const double x[] = { 1.0, 1.0 / 3.0, 2.5 }, y[] = { 0.1, -2.0, 3.0 };
    PlotCurve *pc = new PlotCurve(QStringLiteral("100%1 <r> \"q\""));
    pc->setType(Graph::Scatter);
    pc->setData(x, y, 3);
    pc->setPen(QPen(QColor(1, 2, 3), 2.5, Qt::DashLine));
    pc->setBrush(QBrush(QColor(4, 5, 6, 70), Qt::DiagCrossPattern));
    pc->setSymbol(QwtSymbol(QwtSymbol::Rect, QBrush(Qt::red), QPen(Qt::blue), QSize(9, 9)));
    pc->setAxis(QwtPlot::xBottom, QwtPlot::yRight);
    pc->setVisible(false);
    g->insertPlotItem(pc, Graph::Scatter);
    QStringList names { g->curve(0)->title().text(), pc->title().text() };
    pc->setStackOffset(0.5, 0.25);

    AssociationsDialog assoc(mw);
    assoc.setGraph(g);
    const QListWidget *shown = assoc.findChild<QListWidget *>();
    check227(shown && shown->count() == 1, "227h: one curve with a table is listed");
    CurvesDialog curves(mw);
    curves.setGraph(g);
    QMetaObject::invokeMethod(&curves, "showCurveRange", Q_ARG(bool, true));

    const QString saved = ml->captureUndoSnapshot();
    check227(ml->restoreSnapshotInPlace(mw, saved), "227h: snapshot restored");
    g = ml->activeGraph();
    PlotCurve *back = g && g->curves() == 2 ? dynamic_cast<PlotCurve *>(g->curve(1)) : nullptr;
    check227(back != nullptr, "227h: the curve without a table comes back");
    if (back) {
        check227(back->title().text() == names[1] && g->curve(0)->title().text() == names[0],
                 "227h: titles and order");
        check227(back->dataSize() == 3 && back->x(1) == 1.0 / 3.0 + 0.5 && back->y(1) == -1.75,
                 "227h: points and offset");
        check227(back->type() == Graph::Scatter && g->curveType(1) == Graph::Scatter, "227h: type");
        check227(back->yAxis() == QwtPlot::yRight && !back->isVisible(), "227h: axis, hidden");
        check227(back->pen().widthF() == 2.5 && back->pen().style() == Qt::DashLine
                         && back->pen().color() == QColor(1, 2, 3)
                         && back->brush().color() == QColor(4, 5, 6, 70)
                         && back->brush().style() == Qt::DiagCrossPattern,
                 "227h: line and fill");
        check227(back->symbol().style() == QwtSymbol::Rect && back->symbol().size() == QSize(9, 9)
                         && back->symbol().brush().color() == QColor(Qt::red),
                 "227h: symbol");
    }
    close227(ml);
}

// 227i: "#ff000000" is no background in projects written before black could be chosen
void testTextBackground227(ApplicationWindow *mw)
{
    Table *t = table227(mw, QStringLiteral("S227Text"), { 1, 2, 3 }, { 1, 4, 9 });
    MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    check227(g != nullptr, "227i: line plot created");
    if (!g)
        return;
    Legend text(g->plotWidget());
    text.setText(QStringLiteral("S227 note"));
    check227(text.backgroundColor().alpha() == 0, "227i: a new text has no background");
    text.setBackgroundColor(QColor(Qt::black));
    text.setOriginCoord(1.5, 5.0);
    g->insertTextMarker(&text);
    const auto background = [&]() {
        for (int key : ml->activeGraph()->textMarkerKeys()) {
            Legend *leg = ml->activeGraph()->textMarker(key);
            if (leg && leg->text() == QLatin1String("S227 note"))
                return leg->backgroundColor().name(QColor::HexArgb);
        }
        return QStringLiteral("no text");
    };
    const QString saved = ml->captureUndoSnapshot();
    check227(saved.count(QStringLiteral("\tblack\t255\t")) == 1, "227i: black is saved by name");
    check227(ml->restoreSnapshotInPlace(mw, saved) && background() == QLatin1String("#ff000000"),
             "227i: chosen black comes back as " + background());
    QString old = saved;
    old.replace(QStringLiteral("\tblack\t255\t"), QStringLiteral("\t#ff000000\t255\t"));
    check227(ml->restoreSnapshotInPlace(mw, old) && background() == QLatin1String("#00ffffff"),
             "227i: no background of an older project comes back as " + background());
    close227(ml);
}
//! The curve as QwtPlot would draw it, on axes from 0 to xMax and 0 to yMax.
QImage drawn227(QwtPlotItem *item, double xMax, double yMax)
{
    QwtScaleMap xMap, yMap;
    xMap.setScaleInterval(0.0, xMax);
    xMap.setPaintInterval(0, 200);
    yMap.setScaleInterval(0.0, yMax);
    yMap.setPaintInterval(300, 0);
    QImage img(200, 301, QImage::Format_RGB32);
    img.fill(Qt::white);
    QPainter p(&img);
    item->draw(&p, xMap, yMap, QRect(0, 0, 200, 301));
    return img;
}

// 227j: whiskers, outliers and violins of small values are those of the same values x 2^n
void testBoxOfSmallValues227(ApplicationWindow *mw)
{
    QVector<double> x, y;
    for (int i = 0; i < 20; ++i) {
        x << i + 1;
        y << 8.0 + 0.2 * i + (i == 19 ? 6.0 : 0.0);
    }
    for (int kind = 0; kind < 3; ++kind) { // whiskers with an outlier, violin, equal values
        QImage expected;
        for (int e : { 0, -20, -40, -50, -60 }) { // powers of 2 scale without rounding
            const double f = std::ldexp(1.0, e);
            QVector<double> ys;
            for (double v : y)
                ys << (kind == 2 ? 2.0 : v) * f;
            Table *t = table227(mw, mw->generateUniqueName(QStringLiteral("S227Small")), x, ys);
            MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Box);
            BoxCurve *bc = ml ? dynamic_cast<BoxCurve *>(ml->activeGraph()->curve(0)) : nullptr;
            check227(bc != nullptr, "227j: box plot created");
            if (bc) {
                bc->setBoxRange(BoxCurve::r25_75, 75.0);
                bc->setWhiskersRange(BoxCurve::Tukey15IQR, 1.5);
                bc->setViolinMode(kind > 0);
                const QImage img = drawn227(bc, 2.0 * bc->x(0), 20.0 * f);
                if (f == 1.0)
                    expected = img;
                check227(img == expected,
                         QStringLiteral("227j: kind %1 x %2 is drawn like x 1").arg(kind).arg(f));
            }
            close227(ml);
            close227(t);
        }
    }
}

// 227k: a stacked area leaves out rows without X, and names no category after a row number
void testStackedAreaWithoutX227(ApplicationWindow *mw)
{
    for (bool text : { false, true }) {
        Table *t = mw->newTable(QStringLiteral("S227Area"), 6, 3);
        t->column(1)->setPlotDesignation(SciDAVis::Y);
        t->column(2)->setPlotDesignation(SciDAVis::Y);
        if (text)
            t->column(0)->setColumnMode(SciDAVis::ColumnMode::Text);
        for (int r = 0; r < 4; ++r) {
            if (r != 2) {
                if (text)
                    t->setText(r, 0, QStringLiteral("c%1").arg(r));
                else
                    t->setCell(r, 0, 300.0 + 100.0 * r);
            }
            t->setCell(r, 1, 10.0 * (r + 1));
            t->setCell(r, 2, 5.0);
        }
        t->selectAll();
        mw->activateSubWindow(t);
        mw->plotStackedArea();
        MultiLayer *ml = qobject_cast<MultiLayer *>(mw->activeWindow());
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check227(g && g->curves() == 2, "227k: stacked area created");
        if (g && g->curves() == 2) {
            QStringList points;
            for (int i = 0; i < g->curve(0)->dataSize(); ++i)
                points << QString::number(g->curve(0)->x(i));
            check227(points.join(' ') == QLatin1String(text ? "1 2 3 4" : "300 400 600"),
                     "227k: the area has points at x = " + points.join(' '));
            if (text) {
                const QString third = g->plotWidget()->axisScaleDraw(QwtPlot::xBottom)->label(3.0).text();
                const QString last = g->plotWidget()->axisScaleDraw(QwtPlot::xBottom)->label(6.0).text();
                check227(third.trimmed().isEmpty() && last.trimmed().isEmpty(),
                         "227k: rows without a name are called '" + third + "' and '" + last + "'");
            }
        }
        close227(ml);
        close227(t);
    }
}

// 227l: Plot details keeps a small custom Z range when only the palette is changed
void testSmallCustomZRange227(ApplicationWindow *mw)
{
    Matrix *m = mw->newMatrix(QStringLiteral("S227Z"), 8, 8);
    for (int r = 0; r < 8; ++r)
        for (int c = 0; c < 8; ++c)
            m->setCell(r, c, 1.8e-7 * (r + c) / 14.0);
    MultiLayer *ml = mw->plotColorMap(m);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    Spectrogram *sp = nullptr;
    for (QwtPlotItem *it : g ? g->plotWidget()->itemList() : QwtPlotItemList())
        if (auto *s = dynamic_cast<Spectrogram *>(it))
            sp = s;
    check227(sp != nullptr, "227l: heat map created");
    if (!sp)
        return;
    sp->setCustomValueRange(true, 2.5e-8, 9.5e-8);
    mw->activateSubWindow(ml);
    QPointer<PlotDialog> pd = new PlotDialog(true, mw);
    pd->setAttribute(Qt::WA_DeleteOnClose);
    pd->setMultiLayer(ml);
    pd->selectCurve(0);
    pd->show();
    QCoreApplication::processEvents();
    QList<QDoubleSpinBox *> zBoxes;
    for (QDoubleSpinBox *b : pd->findChildren<QDoubleSpinBox *>())
        if (b->maximum() >= 1e299)
            zBoxes << b;
    QCheckBox *reverse = nullptr;
    for (QCheckBox *b : pd->findChildren<QCheckBox *>())
        if (b->text() == QCoreApplication::translate("PlotDialog", "Reverse Palette"))
            reverse = b;
    check227(zBoxes.size() == 2 && reverse, "227l: Z range fields found");
    if (zBoxes.size() == 2 && reverse) {
        check227(zBoxes[0]->value() == 2.5e-8 && zBoxes[1]->value() == 9.5e-8,
                 "227l: the fields show " + zBoxes[0]->text() + " and " + zBoxes[1]->text());
        reverse->click();
        bool ok = false;
        QMetaObject::invokeMethod(pd, "acceptParams", Qt::DirectConnection, Q_RETURN_ARG(bool, ok));
        check227(ok && sp->reversePalette(), "227l: the palette is reversed");
        check227(sp->customZMin() == 2.5e-8 && sp->customZMax() == 9.5e-8,
                 QStringLiteral("227l: the Z range became %1 .. %2")
                         .arg(sp->customZMin())
                         .arg(sp->customZMax()));
        for (const char *typed : { "3.25e-08", "0.0000000325" }) {
            zBoxes[0]->findChild<QLineEdit *>()->setText(QString::fromLatin1(typed));
            zBoxes[0]->interpretText();
            check227(zBoxes[0]->value() == 3.25e-8,
                     QStringLiteral("227l: %1 typed gives %2").arg(typed).arg(zBoxes[0]->value()));
        }
        QMetaObject::invokeMethod(pd, "acceptParams", Qt::DirectConnection, Q_RETURN_ARG(bool, ok));
        check227(ok && sp->customZMin() == 3.25e-8, "227l: a typed small Z minimum is used");
    }
    if (pd)
        pd->close();
    QCoreApplication::processEvents();
    close227(ml);
    close227(m);
}

// 227m: wheel zoom, legend, custom labels and markers behave alike for data x 10^n
void testGraphOfSmallValues227(ApplicationWindow *mw)
{
    QString expected;
    for (double f : { 1.0, 1e-9, 1e-15, 1e-20 }) {
        Table *t = table227(mw, QStringLiteral("S227Scale"), { 1 * f, 2 * f, 3 * f, 4 * f },
                            { 3 * f, 8 * f, 5 * f, 11 * f });
        MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check227(g != nullptr, "227m: line plot created");
        if (!g)
            return;
        Plot *p = g->plotWidget();
        for (int a = 0; a < QwtPlot::axisCnt; ++a)
            p->enableAxis(a, false); // tick labels of another width would change the canvas
        g->setScale(QwtPlot::xBottom, 0.0, 5 * f);
        g->setScale(QwtPlot::yLeft, 0.0, 20 * f);
        p->updateLayout();
        QStringList seen;
        auto range = [&](int axis) {
            const QwtScaleDiv *d = p->axisScaleDiv(axis);
            seen << QStringLiteral("%1..%2").arg(d->lowerBound() / f, 0, 'g', 4)
                            .arg(d->upperBound() / f, 0, 'g', 4);
        };
        auto legendPos = [&]() {
            seen << QStringLiteral("legend %1").arg(p->canvasMap(QwtPlot::yLeft)
                                                            .transform(g->legend()->yValue())
                                                    / 4);
        };
        g->legend()->setOrigin(QPoint(40, 100));
        legendPos();
        g->setScale(QwtPlot::yLeft, 0.0, 40 * f);
        p->updateLayout();
        legendPos(); // the legend keeps its place on the page
        p->zoomAxisAroundPos(QwtPlot::yLeft, p->canvas()->height() / 2, 0.5);
        range(QwtPlot::yLeft);
        g->setCustomTickLabels(QwtPlot::yLeft, { 12 * f, 20 * f }, { "low", "high" });
        for (double v : { 12.0, 16.0, 20.0 })
            seen << p->axisScaleDraw(QwtPlot::yLeft)->label(v * f).text();
        g->setCustomTickLabels(QwtPlot::yLeft, {}, {});
        Graph::AxisBreakSpec brk;
        brk.enabled = true;
        brk.breakFrom = 1 * f;
        brk.breakTo = 3 * f;
        g->setAxisBreak(QwtPlot::xBottom, brk);
        seen << QString::number(p->canvasMap(QwtPlot::xBottom).xTransform(3 * f) / p->canvas()->width(),
                                'f', 2);
        g->clearAxisBreak(QwtPlot::xBottom);
        if (f == 1.0)
            expected = seen.join(' ');
        check227(seen.join(' ') == expected,
                 QStringLiteral("227m: data x %1 gives '%2', x 1 '%3'").arg(f).arg(seen.join(' '), expected));
        close227(ml);
        close227(t);
    }
}

//! Extent of the red pixels along the vertical (horizontal) direction.
int redExtent227(const QImage &img, bool vertical)
{
    int lo = INT_MAX, hi = -1;
    for (int y = 0; y < img.height(); ++y) {
        for (int x = 0; x < img.width(); ++x) {
            const QColor c = img.pixelColor(x, y);
            if (c.red() > 150 && c.green() < 110 && c.blue() < 110) {
                lo = qMin(lo, vertical ? y : x);
                hi = qMax(hi, vertical ? y : x);
            }
        }
    }
    return hi < 0 ? 0 : hi - lo + 1;
}

//! The title of the axis, drawn in red, is as long in print and on the screen as its text.
void checkWholeTitle227(Graph *g, int axis)
{
    Plot *p = g->plotWidget();
    const bool vertical = axis == QwtPlot::yLeft || axis == QwtPlot::yRight;
    const QColor color = g->axisTitleColor(axis);
    g->setAxisTitleColor(axis, QColor(255, 0, 0));
    p->updateLayout();
    const QwtScaleWidget *sw = p->axisWidget(axis);
    const int length = sw->title().textSize(sw->font()).width();
    QImage printed(p->size(), QImage::Format_RGB32);
    printed.fill(Qt::white);
    QPainter painter(&printed);
    p->print(&painter, p->rect());
    painter.end();
    const int extents[] = { redExtent227(printed, vertical),
                            redExtent227(p->grab().toImage(), vertical) };
    for (int k = 0; k < 2; ++k)
        check227(extents[k] > length - 10,
                 QStringLiteral("227n: '%1' of %2 px is %3 over %4 px")
                         .arg(sw->title().text().left(40)).arg(length)
                         .arg(k == 0 ? "printed" : "shown").arg(extents[k]));
    g->setAxisTitleColor(axis, color);
}

// 227n: a title longer than its axis is drawn past the ends of the axis, not cut off there
void testTitleLongerThanAxis227(ApplicationWindow *mw)
{
    Table *t = table227(mw, QStringLiteral("S227Title"), { 1, 2, 3 }, { 1, 2, 3 });
    MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    check227(g != nullptr, "227n: line plot created");
    if (!g)
        return;
    if (g->hasLegend())
        g->removeLegend();
    Plot *p = g->plotWidget();
    g->setIgnoreResizeEvents(false);
    g->setAutoscaleFonts(false);
    g->resize(400, 400);
    p->resize(400, 400);
    QFont numbers(QStringLiteral("Arial"));
    numbers.setPointSizeF(30); // leaves room beside the ends of both axes
    for (int axis : { QwtPlot::yLeft, QwtPlot::xBottom })
        g->setAxisFont(axis, numbers);
    for (int axis : { QwtPlot::yLeft, QwtPlot::xBottom }) {
        const bool vertical = axis == QwtPlot::yLeft;
        const int other = vertical ? QwtPlot::xBottom : QwtPlot::yLeft;
        g->setAxisTitle(other, QString());
        QFont font(QStringLiteral("Arial"));
        font.setPointSizeF(20);
        g->setAxisTitleFont(axis, font);
        QString text = QStringLiteral("I");
        const auto measure = [&] {
            g->setAxisTitle(axis, text);
            p->updateLayout();
            return p->axisWidget(axis)->title().textSize(p->axisWidget(axis)->font()).width();
        };
        const auto axisLength = [&] {
            const QRect canvas = p->plotLayout()->canvasRect();
            return vertical ? canvas.height() : canvas.width();
        };
        while (measure() < axisLength() + 20 && text.size() < 200)
            text += QStringLiteral("I");
        const int length = measure();
        check227(length > axisLength() && length < (vertical ? p->height() : p->width()),
                 "227n: the title fits only the layer");

        checkWholeTitle227(g, axis);
        g->setAxisTitle(axis, QString());
    }
    close227(ml);
    close227(t);

    // graphs with titles of the program: every title fits the layer in both languages
    t = table227(mw, QStringLiteral("S227Km"), { 2, 3, 3, 5, 8 }, { 1, 1, 0, 1, 1 });
    const QVector<MultiLayer *> graphs = {
        GraphStatsAndSurfaceFit::plotKaplanMeier(mw, t, t->colName(0), t->colName(1)),
        GraphStatsAndSurfaceFit::plotPairedComparison(mw, t, t->colName(0), t->colName(1), false,
                                                      nullptr),
    };
    for (MultiLayer *made : graphs) {
        Graph *mg = made ? made->activeGraph() : nullptr;
        check227(mg != nullptr, "227n: analysis graph created");
        if (!mg)
            continue;
        Plot *mp = mg->plotWidget();
        mp->updateLayout();
        for (int axis : { QwtPlot::yLeft, QwtPlot::xBottom }) {
            const QwtScaleWidget *sw = mp->axisWidget(axis);
            const int length = sw->title().textSize(sw->font()).width();
            const int room = axis == QwtPlot::yLeft ? mp->height() - mp->plotLayout()->titleRect().height()
                                                    : mp->width();
            check227(length <= room,
                     QStringLiteral("227n: '%1' needs %2 of %3 px in %4")
                             .arg(sw->title().text()).arg(length).arg(room).arg(made->name()));
        }
        check227(mp->plotLayout()->canvasRect().height() > mp->height() / 4,
                 QStringLiteral("227n: the canvas of %1 is %2 of %3 px high")
                         .arg(made->name())
                         .arg(mp->plotLayout()->canvasRect().height())
                         .arg(mp->height()));
        // a small layer, where the frame is shorter than the Y title
        made->setPageSizePhysical(85.0, 85.0, MultiLayer::UnitMm);
        mg->setIgnoreResizeEvents(false);
        mg->setAutoscaleFonts(false);
        made->arrangeLayers(false, false);
        checkWholeTitle227(mg, QwtPlot::yLeft);
        close227(made);
    }
    close227(t);
}
// 227o: a frame preset keeps the axis a curve is read off
void testFramePresetKeepsCurveAxes227(ApplicationWindow *mw)
{
    Table *t = mw->newTable(QStringLiteral("S227Frame"), 5, 3);
    for (int r = 0; r < 5; ++r) {
        t->setCell(r, 0, r - 2.0);
        t->setCell(r, 1, r - 2.0);
        t->setCell(r, 2, 100.0 * (r + 1));
    }
    t->column(2)->setPlotDesignation(SciDAVis::Y);
    MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1) << t->colName(2),
                                        Graph::Line);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    check227(g && g->curves() == 2, "227o: line plot created");
    if (!g || g->curves() != 2)
        return;
    const auto shown = [&](int axis) {
        return g->plotWidget()->axisEnabled(axis) && g->hasTickLabelsOnAxis(axis)
                && g->plotWidget()->getMajorTicksType().value(axis) != ScaleDraw::None;
    };
    for (bool dialog : { false, true }) {
        for (bool second : { false, true }) { // the second curve on the right and top axes
            g->curve(1)->setAxis(second ? QwtPlot::xTop : QwtPlot::xBottom,
                                 second ? QwtPlot::yRight : QwtPlot::yLeft);
            g->applyFramePreset(Graph::FrameBoxInwardTicks);
            if (dialog) {
                AxesDialog dlg;
                dlg.setGraph(g);
                QMetaObject::invokeMethod(&dlg, "applyPresetZeroCrossed");
                dlg.updatePlot();
            } else {
                g->applyFramePreset(Graph::FrameZeroCrossed);
            }
            const QString how = QStringLiteral("227o: dialog %1, second axes %2: ")
                                        .arg(dialog).arg(second);
            check227(shown(QwtPlot::yLeft) && shown(QwtPlot::xBottom), how + "main axes hidden");
            for (int axis : { QwtPlot::yRight, QwtPlot::xTop }) {
                check227(g->plotWidget()->axisEnabled(axis) == second,
                         how + QStringLiteral("axis %1 enabled = %2")
                                       .arg(axis).arg(g->plotWidget()->axisEnabled(axis)));
                check227(!second || shown(axis),
                         how + QStringLiteral("axis %1 without numbers or ticks").arg(axis));
            }
        }
    }
    close227(ml);
    close227(t);
}

// 227p: a value on a bin edge is counted in the bin above it, whatever the edge rounds to
void testValuesOnBinEdges227(ApplicationWindow *mw)
{
    for (double shift : { 0.0, -0.5, 1000.0 }) {
        QVector<double> v;
        for (int i = 1; i <= 10; ++i)
            for (int k = 0; k < 5; ++k)
                v << QString::number(shift + 0.1 * i, 'f', 1).toDouble();
        Table *t = table227(mw, QStringLiteral("S227Edges"), v, v);
        MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Histogram);
        auto *h = ml ? dynamic_cast<QwtHistogram *>(ml->activeGraph()->curve(0)) : nullptr;
        check227(h != nullptr, "227p: histogram created");
        if (!h)
            return;
        const auto counts = [&] {
            QStringList c;
            for (int i = 0; i < h->dataSize(); ++i)
                c << QString::number(h->y(i));
            return c.join(' ');
        };
        const QString automatic = counts().remove(QStringLiteral("0 ")).remove(QStringLiteral(" 0"));
        check227(automatic == QStringLiteral("5 5 5 5 5 5 5 5 5 5"),
                 QStringLiteral("227p: automatic bins from %1: %2").arg(shift).arg(counts()));
        h->setBinning(false, 0.1, shift, shift + 1.2);
        h->loadData();
        check227(counts() == QLatin1String("0 5 5 5 5 5 5 5 5 5 5 0"),
                 QStringLiteral("227p: bins of 0.1 from %1: %2").arg(shift).arg(counts()));
        // values inside the bins stay there, right up to the edge
        h->setBinning(false, 0.1 + 1e-7, shift, shift + 1.2);
        h->loadData();
        check227(counts().startsWith(QLatin1String("5 5 5 5")),
                 QStringLiteral("227p: bins just wider than 0.1 from %1: %2").arg(shift).arg(counts()));
        close227(ml);
        close227(t);
    }

    QVector<double> x, y;
    for (int i = 1; i <= 10; ++i) {
        for (int j = 1; j <= 10; ++j) {
            x << QString::number(0.1 * i, 'f', 1).toDouble();
            y << QString::number(0.1 * j - 0.6, 'f', 1).toDouble();
        }
    }
    for (bool width : { true, false }) {
        const ExtraPlotTypes::Density2DResult r = width
                ? ExtraPlotTypes::binDensity2D(x, y, 0, 0, 0.1, 0.1)
                : ExtraPlotTypes::binDensity2D(x, y, 10, 10);
        check227(r.valid && r.binsX == 10 && r.binsY == 10 && r.counts.count(1.0) == 100,
                 QStringLiteral("227p: density with a bin %1: %2 x %3 bins, %4 cells of 1 point")
                         .arg(width ? "width" : "number").arg(r.binsX).arg(r.binsY)
                         .arg(r.counts.count(1.0)));
    }
}

// 227q: a tick label formula may call functions whose name contains an x
void testTickFormula227(ApplicationWindow *mw)
{
    Table *t = table227(mw, QStringLiteral("S227Formula"), { 0, 1, 2, 3 }, { 0, 1, 2, 3 });
    MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    check227(g != nullptr, "227q: line plot created");
    if (!g)
        return;
    struct Case
    {
        int row, axis;
        const char *formula;
        double at2;
    };
    const Case cases[] = {
        { 1, QwtPlot::yLeft, "exp(y)", std::exp(2.0) }, { 1, QwtPlot::yLeft, "max(y,1)+y", 4.0 },
        { 1, QwtPlot::yLeft, "10^y", 100.0 },           { 0, QwtPlot::xBottom, "exp(x)", std::exp(2.0) },
        { 0, QwtPlot::xBottom, "2*x", 4.0 },
    };
    for (const Case &c : cases) {
        AxesDialog dlg;
        dlg.setGraph(g);
        auto *list = dlg.findChild<QListWidget *>(QStringLiteral("AxesDialogAxisTitlesList"));
        QCheckBox *on = nullptr;
        for (QCheckBox *b : dlg.findChildren<QCheckBox *>())
            if (b->text() == AxesDialog::tr("For&mula"))
                on = b;
        check227(list && on, "227q: formula box found");
        if (!list || !on)
            break;
        for (QTabWidget *tabs : dlg.findChildren<QTabWidget *>())
            for (int i = 0; i < tabs->count(); ++i)
                if (tabs->widget(i)->isAncestorOf(on))
                    tabs->setCurrentIndex(i);
        list->setCurrentRow(c.row);
        if (on->isChecked())
            on->click();
        on->click();
        for (QTextEdit *e : on->parentWidget()->findChildren<QTextEdit *>())
            if (!e->acceptRichText() && !e->isHidden())
                e->setPlainText(QString::fromLatin1(c.formula));
        check227(dlg.updatePlot(), QStringLiteral("227q: '%1' is refused").arg(c.formula));
        check227(g->getAxesFormulas().value(c.axis) == QLatin1String(c.formula),
                 "227q: the axis has the formula " + g->getAxesFormulas().value(c.axis));
        const auto *sd = dynamic_cast<const ScaleDraw *>(g->plotWidget()->axisScaleDraw(c.axis));
        check227(sd && qAbs(sd->transformValue(2.0) - c.at2) < 1e-9,
                 QStringLiteral("227q: '%1' of 2 is %2").arg(c.formula)
                         .arg(sd ? sd->transformValue(2.0) : -1.0));
    }
    close227(ml);
    close227(t);
}

// 227r: the legend and the dialog of a polar / parametric function follow its formulas
void testFunctionFormulas227(ApplicationWindow *mw)
{
    for (int type : { int(FunctionCurve::Normal), int(FunctionCurve::Parametric),
                      int(FunctionCurve::Polar) }) {
        MultiLayer *ml = mw->newGraph(QStringLiteral("S227Fn"));
        Graph *g = ml ? ml->activeGraph() : nullptr;
        if (!g)
            continue;
        const bool one = type == FunctionCurve::Normal;
        const QString var = one ? QStringLiteral("x") : QStringLiteral("t");
        const QStringList before = one ? QStringList { QStringLiteral("sin(x)") }
                                       : QStringList { QStringLiteral("1+cos(t)"), QStringLiteral("t") };
        const QStringList after = one ? QStringList { QStringLiteral("cos(x)") }
                                      : QStringList { QStringLiteral("2+sin(t)"), QStringLiteral("2*t") };
        QList<double> range { 0.0, 6.0 };
        g->newLegend();
        check227(g->addFunctionCurve(mw, type, before, var, range, 50), "227r: function plotted");
        const QString old = g->legend()->text();
        check227(old.contains(before[0]), "227r: legend at first '" + old + "'");

        FunctionDialog dlg(mw);
        dlg.setCurveToModify(g, 0);
        if (!one) {
            QStringList formulas;
            for (QComboBox *b : dlg.findChildren<QStackedWidget *>().value(0)->currentWidget()
                                        ->findChildren<QComboBox *>())
                formulas << b->currentText();
            check227(formulas == before,
                     QStringLiteral("227r: type %1: the dialog shows '%2'")
                             .arg(type).arg(formulas.join(QStringLiteral("' and '"))));
        }

        check227(g->modifyFunctionCurve(mw, 0, type, after, var, range, 50), "227r: changed");
        const QString now = g->legend()->text();
        check227(now.contains(after[0]) && !now.contains(before[0]),
                 QStringLiteral("227r: type %1: legend after the change '%2'").arg(type).arg(now));
        const FunctionCurve *fc = dynamic_cast<const FunctionCurve *>(g->curve(0));
        g->modifyFunctionCurve(mw, 0, type, before, var, range, 50);
        check227(fc && g->legend()->text() == old,
                 "227r: legend after changing back '" + g->legend()->text() + "'");
        close227(ml);
    }
}
// 227s: a text column never becomes an invented error (it gave the number of the row)
void testErrorsFromText227(ApplicationWindow *mw)
{
    Table *t = mw->newTable(QStringLiteral("S227Err"), 3, 3);
    for (int r = 0; r < 3; ++r) {
        t->setCell(r, 0, r);
        t->setCell(r, 1, 10.0 + r);
    }
    t->column(2)->setColumnMode(SciDAVis::ColumnMode::Text);
    t->column(2)->setTextAt(0, QString::fromUtf8("\xc2\xb1" "0.5"));
    t->column(2)->setTextAt(1, QStringLiteral("0.4"));
    t->column(2)->setTextAt(2, QStringLiteral("n/a"));
    MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Scatter);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    check227(g && g->addErrorBars(t->colName(1), t, t->colName(2)), "227s: error bars added");
    if (!g)
        return;
    const auto *er = dynamic_cast<const QwtErrorPlotCurve *>(g->curve(1));
    check227(er && er->dataSize() == 3 && std::isnan(er->errors()[0])
                     && qAbs(er->errors()[1] - 0.4) < 1e-12 && std::isnan(er->errors()[2]),
             "227s: errors read from a text column");
    close227(ml);
    close227(t);
}
// 227t: a curve keeps its error bars when it is turned into bars and back
void testErrorBarsOfConvertedCurve227(ApplicationWindow *mw)
{
    Table *t = table227(mw, QStringLiteral("S227Conv"), { 1, 2, 3 }, { 10, 20, 15 });
    t->addColumns(1);
    for (int r = 0; r < 3; ++r)
        t->setCell(r, 2, 0.5 + r);
    MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Scatter);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    check227(g && g->addErrorBars(t->colName(1), t, t->colName(2)), "227t: error bars added");
    if (!g)
        return;
    for (int type : { Graph::VerticalBars, Graph::HorizontalBars, Graph::VerticalBars,
                      Graph::LineSymbols }) {
        const int now = CurveStyleOps::convertCurveTypeKeepingStyle(g, 0, Graph::CurveType(type));
        check227(now == 0 && g->curves() == 2 && g->curveType(0) == type,
                 "227t: type " + QString::number(type) + ": curve " + QString::number(now) + " of "
                         + QString::number(g->curves()));
        auto *er = dynamic_cast<QwtErrorPlotCurve *>(g->curve(1));
        check227(er && er->masterCurve() == g->curve(0) && er->dataSize() == 3
                         && er->x(1) == g->curve(0)->x(1) && er->y(1) == g->curve(0)->y(1)
                         && er->errorValue(1) == 1.5
                         && er->xErrors() == (type == Graph::HorizontalBars),
                 "227t: type " + QString::number(type) + ": error bars of the converted curve");
    }
    close227(ml);
    close227(t);
}
// 227u: the axis shows the whole whiskers of a box whose whiskers are a number of SD or SE
void testLongWhiskersInRange227(ApplicationWindow *mw)
{
    Table *t = table227(mw, QStringLiteral("S227Whisk"), { 1, 2, 3 }, { 10, 11, 12 });
    MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Box);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    auto *box = g ? dynamic_cast<BoxCurve *>(g->curve(0)) : nullptr;
    check227(box, "227u: box plot");
    if (!box)
        return;
    const auto shows = [&](double lo, double hi) {
        g->plotWidget()->replot();
        const QwtScaleDiv *d = g->plotWidget()->axisScaleDiv(QwtPlot::yLeft);
        return d->lowerBound() <= lo && d->upperBound() >= hi;
    };
    box->setWhiskersRange(BoxCurve::SD, 3.0); // mean 11, SD 1
    check227(shows(8.0, 14.0), "227u: whiskers of 3 SD are cut off");
    box->setWhiskersRange(BoxCurve::None, 0.0);
    box->setBoxRange(BoxCurve::SD, 4.0);
    check227(shows(7.0, 15.0), "227u: a box of 4 SD is cut off");
    close227(ml);
    close227(t);
}

//! Saves the project, opens it in a second window and closes that window after \a look.
void reopened227(ApplicationWindow *mw, const QString &what,
                 const std::function<void(ApplicationWindow *)> &look)
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("s227.sciprj"));
    check227(mw->writeProjectFile(mw->projectFolder(), path), what + QStringLiteral(": save"));
    ApplicationWindow *back = mw->openProject(path);
    check227(back && back != mw, what + QStringLiteral(": reopen"));
    if (!back || back == mw)
        return;
    look(back);
    back->savedProject();
    back->setOleEmbeddedMode(true);
    delete back;
}

Graph *graph227(ApplicationWindow *app, const QString &name)
{
    for (MyWidget *w : app->windowsList())
        if (auto *ml = qobject_cast<MultiLayer *>(w))
            if (ml->name() == name)
                return ml->activeGraph();
    return nullptr;
}

//! The parts of the graph computed from another curve: helper-table curves, bands, test results.
QString derivedParts227(Graph *g)
{
    QStringList parts;
    if (!g)
        return QStringLiteral("no graph");
    const auto num = [](double v) { return QString::number(v, 'g', 8); };
    for (QwtPlotItem *it : g->plotWidget()->itemList()) {
        if (it->rtti() == QwtPlotItem::Rtti_PlotUserItem + 43) {
            const QwtDoubleRect r = it->boundingRect();
            parts << QStringLiteral("band %1 %2 %3 %4").arg(num(r.left()), num(r.right()), num(r.top()), num(r.bottom()));
        } else if (auto *dc = dynamic_cast<DataCurve *>(it)) {
            if (!dc->title().text().contains(QRegularExpression("NormalOverlay|FillBetween|HistCum")))
                continue;
            double sx = 0.0, sy = 0.0;
            for (int i = 0; i < dc->dataSize(); ++i) {
                sx += dc->x(i);
                sy += dc->y(i) * (i + 1);
            }
            parts << QStringLiteral("curve %1 %2 %3").arg(dc->dataSize()).arg(num(sx), num(sy));
            for (int c = 0; c < dc->table()->numCols(); ++c) {
                double sum = 0.0;
                Column *col = dc->table()->column(c);
                for (int r = 0; r < col->rowCount(); ++r)
                    sum += col->isInvalid(r) ? 0.0 : col->valueAt(r) * (r + 1);
                parts << num(sum);
            }
        }
    }
    for (int key : g->textMarkerKeys())
        if (g->textMarker(key) && g->textMarker(key)->text().contains(QStringLiteral("AD A*2")))
            parts << g->textMarker(key)->text();
    return parts.join(QStringLiteral(" | "));
}

// 227v: a distribution or cumulative curve over a histogram and the band between two curves show
// the data of the curves beside them after an edit, Undo, clone and reopen.
void testDerivedPartsFollowData227(ApplicationWindow *mw)
{
    const QVector<double> a { 1.0, 2.0, 2.5, 3.0, 3.0, 3.5, 4.0, 4.0, 5.0, 6.0, 7.0, 9.0 };
    QVector<double> x;
    for (int i = 0; i < a.size(); ++i)
        x << i;
    const auto name = [](Table *t, int c) { return t->colName(c); };
    struct Case
    {
        QString what;
        std::function<MultiLayer *(Table *)> make;
    };
    const QVector<Case> cases {
        { QStringLiteral("band"),
          [&](Table *t) {
              MultiLayer *ml = mw->multilayerPlot(t, QStringList() << name(t, 1) << name(t, 2), Graph::Line);
              CurveMathTools::fillBetweenCurves(mw, ml->activeGraph(), name(t, 1), name(t, 2), QColor(30, 102, 184, 55));
              return ml;
          } },
        { QStringLiteral("normality"),
          [&](Table *t) {
              MultiLayer *ml = mw->multilayerPlot(t, QStringList() << name(t, 1), Graph::Histogram);
              GraphStatsAndSurfaceFit::runNormalityTest(mw, t, t->colLabel(1), ml->activeGraph());
              return ml;
          } },
        { QStringLiteral("cumulative"),
          [&](Table *t) { return ExtraPlotTypes::plotHistogramCumulative(mw, t, name(t, 1)).plot; } },
    };
    for (const Case &c : cases) {
        const QString at = QStringLiteral("227v %1: ").arg(c.what);
        Table *t = mw->newTable(QStringLiteral("S227Der"), a.size(), 3);
        for (int r = 0; r < a.size(); ++r) {
            t->setCell(r, 0, x[r]);
            t->setCell(r, 1, a[r]);
            t->setCell(r, 2, 10.0 - a[r]);
        }
        MultiLayer *ml = c.make(t);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check227(g != nullptr, at + "no graph");
        if (!g)
            continue;
        // what a graph made from the present data shows
        const auto fresh = [&]() {
            MultiLayer *m = c.make(t);
            const QString s = derivedParts227(m ? m->activeGraph() : nullptr);
            close227(m);
            return s;
        };
        const auto same = [&](const QString &got, const QString &want, const char *when) {
            check227(got == want, at + QLatin1String(when) + "\n  shows " + got + "\n  data  " + want);
        };
        const QString first = derivedParts227(g);
        check227(!first.isEmpty(), at + "nothing derived");
        t->setCell(11, 1, 30.0);
        const QString edited = fresh();
        check227(first != edited, at + "the edit must matter");
        same(derivedParts227(g), edited, "after an edit");

        QUndoStack *us = mw->project()->undoStack();
        t->setCell(11, 1, 9.0);
        us->undo();
        same(derivedParts227(g), edited, "after Undo in the table");
        us->redo();
        same(derivedParts227(g), first, "after Redo in the table");

        const QString before = ml->captureUndoSnapshot();
        g->setTitle(QStringLiteral("later"));
        ml->pushUndoSnapshot(QStringLiteral("title"), before);
        t->setCell(11, 1, 30.0);
        ml->undoStack()->undo();
        g = ml->activeGraph();
        same(derivedParts227(g), edited, "after Undo in the graph");

        auto *copy = qobject_cast<MultiLayer *>(mw->clone(ml));
        t->setCell(11, 1, -4.0);
        const QString again = fresh();
        same(derivedParts227(g), again, "after a second edit");
        same(derivedParts227(copy ? copy->activeGraph() : nullptr), again, "in a clone");
        close227(copy);

        // no value left to show, and back
        for (int r = 0; r < a.size(); ++r)
            t->column(1)->setInvalid(r, true);
        for (int r = 0; r < a.size(); ++r)
            t->setCell(r, 1, a[r]);
        same(derivedParts227(g), first, "after the column was emptied and filled again");

        t->setCell(11, 1, 30.0);
        t->setCell(10, 1, -20.0);
        const QString last = fresh();
        t->setCell(10, 1, 7.0);
        reopened227(mw, at + "file", [&](ApplicationWindow *back) {
            Graph *r = graph227(back, ml->name());
            same(derivedParts227(r), edited, "reopened");
            if (Table *bt = back->table(t->name()))
                bt->setCell(10, 1, -20.0);
            same(derivedParts227(r), last, "after an edit of the reopened project");
        });

        if (c.what == QLatin1String("band")) { // lies between the curves where they are shown
            g->setStackOffsets(0, 50.0, 0.0, false);
            std::vector<double> xs, ya, yb;
            CurveMathTools::sampleBetweenCurves(g->curve(0), g->curve(1), true, xs, ya, yb);
            for (QwtPlotItem *it : g->plotWidget()->itemList()) {
                if (it->rtti() != QwtPlotItem::Rtti_PlotUserItem + 43)
                    continue;
                const double top = qMax(*std::max_element(ya.begin(), ya.end()), *std::max_element(yb.begin(), yb.end()));
                check227(qAbs(it->boundingRect().bottom() - top) < 1e-9,
                         at + QStringLiteral("stacked curves reach %1, the band %2").arg(top).arg(it->boundingRect().bottom()));
            }
        } else {
            const auto binned = [&]() {
                auto *h = dynamic_cast<QwtHistogram *>(g->curve(0));
                QVector<double> hx, hy, pct;
                if (c.what == QLatin1String("cumulative"))
                    ExtraPlotTypes::histogramCumulative(h, hx, pct, hy);
                else
                    GraphStatsAndSurfaceFit::normalityOverHistogram(h, hx, hy);
                QwtPlotCurve *over = g->curve(1);
                bool same = over->dataSize() == hx.size();
                for (int i = 0; same && i < hx.size(); ++i)
                    same = qAbs(over->x(i) - hx[i]) < 1e-9 && qAbs(over->y(i) - hy[i]) < 1e-9;
                return QStringLiteral("%1 bins, %2 points").arg(h->dataSize()).arg(over->dataSize())
                        + (same ? QString() : QStringLiteral(": not those of the bars"));
            };
            const QString was = binned();
            PlotDialog dlg(true, mw);
            dlg.setMultiLayer(ml);
            dlg.selectCurve(0);
            QCheckBox *automatic = nullptr;
            for (QCheckBox *b : dlg.findChildren<QCheckBox *>())
                if (b->text() == PlotDialog::tr("Automatic Binning"))
                    automatic = b;
            check227(automatic, at + "no page for the bins");
            if (automatic) {
                for (QTabWidget *tabs : dlg.findChildren<QTabWidget *>())
                    for (int i = 0; i < tabs->count(); ++i)
                        if (tabs->widget(i)->isAncestorOf(automatic))
                            tabs->setCurrentIndex(i);
                if (automatic->isChecked())
                    automatic->click();
                automatic->parentWidget()->findChildren<QLineEdit *>().value(0)->setText(QStringLiteral("3"));
                QMetaObject::invokeMethod(&dlg, "acceptParams", Qt::DirectConnection);
                const QString now = binned();
                check227(now != was && !now.contains(QLatin1String("not those")), at + "wider bins: " + was + " -> " + now);
            }
        }

        // a text the user wrote stays
        for (int key : g->textMarkerKeys()) {
            Legend *box = g->textMarker(key);
            if (!box || !box->text().contains(QStringLiteral("AD A*2")))
                continue;
            box->setText(QStringLiteral("my note"));
            t->setCell(10, 1, 8.0);
            check227(box->text() == QStringLiteral("my note"), at + "the user's text was replaced");
        }
        close227(ml);
        close227(t);
    }
}

// 227w: the confidence ellipse of a curve on the right axis belongs to the right axis
void testEllipseAxes227(ApplicationWindow *mw)
{
    Table *t = mw->newTable(QStringLiteral("S227Ell"), 8, 3);
    for (int r = 0; r < 8; ++r) {
        t->setCell(r, 0, r);
        t->setCell(r, 1, r % 3);
        t->setCell(r, 2, 1000.0 + 40.0 * r + 30.0 * (r % 2));
    }
    MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1) << t->colName(2), Graph::Scatter);
    Graph *g = ml->activeGraph();
    g->enableAxis(QwtPlot::yRight, true);
    g->curve(1)->setAxis(QwtPlot::xBottom, QwtPlot::yRight);
    g->updatePlot();
    const double leftTop = g->plotWidget()->axisScaleDiv(QwtPlot::yLeft)->upperBound();
    QwtPlotCurve *e = GraphStatsAndSurfaceFit::addConfidenceEllipse(mw, g, t->colName(2), 0.95, true);
    check227(e && e->yAxis() == QwtPlot::yRight, "227w: the ellipse is not on the axis of its curve");
    const double now = g->plotWidget()->axisScaleDiv(QwtPlot::yLeft)->upperBound();
    check227(qAbs(now - leftTop) < 1e-9,
             QStringLiteral("227w: the left axis went from %1 to %2").arg(leftTop).arg(now));
    close227(ml);
    close227(t);
}

// 227x: arrows, texts and images keep their stacking order, bands their place under the grid
void testStackingOrderKept227(ApplicationWindow *mw)
{
    Table *t = table227(mw, QStringLiteral("S227Z"), { 0, 10 }, { 0, 10 });
    MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
    const auto arrow = [](Graph *g, double y) {
        ArrowMarker a;
        a.setStartPoint(1.0, y);
        a.setEndPoint(9.0, y);
        g->addArrow(&a);
    };
    const auto order = [](Graph *g) {
        QStringList l;
        if (!g)
            return QString();
        for (QwtPlotItem *it : g->plotWidget()->itemList()) {
            if (auto *a = dynamic_cast<ArrowMarker *>(it))
                l << QStringLiteral("arrow%1").arg(a->startPointCoord().y());
            else if (auto *leg = dynamic_cast<Legend *>(it)) {
                if (leg != g->legend())
                    l << leg->text();
            } else if (dynamic_cast<ImageMarker *>(it))
                l << QStringLiteral("image");
            else if (it->rtti() == QwtPlotItem::Rtti_PlotUserItem + 43)
                l << QStringLiteral("band%1").arg(it->z());
        }
        return l.join(' ');
    };
    Graph *g = ml->activeGraph();
    g->addShadedBand({ 0, 10 }, { 1, 1 }, { 3, 3 }, QColor(200, 0, 0, 40), QString())->setZ(1.0);
    // as the PCA biplot does: an arrow, its text, the next arrow ...
    arrow(g, 1.0);
    g->newLegend(QStringLiteral("one"));
    arrow(g, 2.0);
    g->newLegend(QStringLiteral("two"));
    QImage img(8, 8, QImage::Format_RGB32);
    img.fill(Qt::red);
    g->addImage(img, QStringLiteral("img"));
    const QString made = order(g);
    check227(made == "band1 arrow1 one arrow2 two image", "227x: made as " + made);

    const auto kept = [&](const QString &want, const char *when) {
        const QString before = ml->captureUndoSnapshot();
        ml->activeGraph()->setTitle(QStringLiteral("later"));
        ml->pushUndoSnapshot(QStringLiteral("title"), before);
        ml->undoStack()->undo();
        check227(order(ml->activeGraph()) == want, QStringLiteral("227x %1, undone: ").arg(when) + order(ml->activeGraph()));
        auto *copy = qobject_cast<MultiLayer *>(mw->clone(ml));
        check227(copy && order(copy->activeGraph()) == want,
                 QStringLiteral("227x %1, cloned: ").arg(when) + order(copy ? copy->activeGraph() : nullptr));
        close227(copy);
        reopened227(mw, QStringLiteral("227x"), [&](ApplicationWindow *back) {
            const QString got = order(graph227(back, ml->name()));
            check227(got == want, QStringLiteral("227x %1, reopened: ").arg(when) + got);
        });
    };
    kept(made, "as made");

    g = ml->activeGraph();
    auto *smr = new SelectionMoveResizer(g->arrow(g->lineMarkerKeys().value(0)));
    check227(smr->bringTargetsToFront(), "227x: Bring to Front");
    delete smr;
    const QString front = order(g);
    check227(front.endsWith(QLatin1String("arrow1")), "227x: brought to front: " + front);
    kept(front, "Bring to Front");
    close227(ml);
    close227(t);
}

// 227y: the alignment of the title of a hidden axis, and the width of contour lines, are saved
void testHiddenAxisTitleAndContourWidth227(ApplicationWindow *mw)
{
    Table *t = table227(mw, QStringLiteral("S227Al"), { 0, 10 }, { 0, 10 });
    MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
    Graph *g = ml->activeGraph();
    g->setYAxisTitleAlignment(Qt::AlignLeft);
    g->setXAxisTitleAlignment(Qt::AlignRight);
    g->enableAxis(QwtPlot::yLeft, false);
    g->enableAxis(QwtPlot::xBottom, false);

    Matrix *m = mw->newMatrix(QStringLiteral("S227Con"), 6, 6);
    for (int r = 0; r < 6; ++r)
        for (int c = 0; c < 6; ++c)
            m->setCell(r, c, r * c);
    MultiLayer *mc = mw->plotSpectrogram(m, Graph::ContourMap);
    const auto spec = [](Graph *gr) { return gr ? dynamic_cast<Spectrogram *>(gr->plotItem(0)) : nullptr; };
    check227(spec(mc->activeGraph()), "227y: no contour graph");
    spec(mc->activeGraph())->setDefaultContourPen(QPen(Qt::black, 1.2));

    reopened227(mw, QStringLiteral("227y"), [&](ApplicationWindow *back) {
        if (Graph *r = graph227(back, ml->name())) {
            r->enableAxis(QwtPlot::yLeft, true);
            r->enableAxis(QwtPlot::xBottom, true);
            const int y = r->axisTitleAlignment(QwtPlot::yLeft), x = r->axisTitleAlignment(QwtPlot::xBottom);
            check227((y & Qt::AlignHorizontal_Mask) == Qt::AlignLeft && (x & Qt::AlignHorizontal_Mask) == Qt::AlignRight,
                     QStringLiteral("227y: titles aligned %1 and %2 when shown again").arg(y).arg(x));
        } else {
            check227(false, "227y: graph not reopened");
        }
        Spectrogram *sp = spec(graph227(back, mc->name()));
        check227(sp && qAbs(sp->defaultContourPen().widthF() - 1.2) < 1e-9,
                 QStringLiteral("227y: contour lines 1.2 wide reopened %1 wide").arg(sp ? sp->defaultContourPen().widthF() : -1.0));
    });
    {
        PlotDialog dlg(true, mw);
        dlg.setMultiLayer(mc);
        dlg.selectCurve(0);
        for (QTabWidget *tabs : dlg.findChildren<QTabWidget *>())
            for (int i = 0; i < tabs->count(); ++i)
                tabs->setCurrentIndex(i); // every page is applied
        QMetaObject::invokeMethod(&dlg, "acceptParams", Qt::DirectConnection);
        const QPen pen = spec(mc->activeGraph())->defaultContourPen();
        check227(qAbs(pen.widthF() - 1.2) < 1e-9 && pen.style() == Qt::SolidLine,
                 QStringLiteral("227y: contour lines %1 wide after OK in Plot Details").arg(pen.widthF()));
    }
    close227(ml);
    close227(t);
    close227(mc);
    close227(m);
}

// 227z: the Intersect gadget gives the crossing of the data, also while the curves are stacked
void testIntersectOfStackedCurves227(ApplicationWindow *mw)
{
    Table *t = mw->newTable(QStringLiteral("S227Int"), 11, 3);
    for (int r = 0; r < 11; ++r) {
        t->setCell(r, 0, r);
        t->setCell(r, 1, r);
        t->setCell(r, 2, 8.0 - r);
    }
    MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1) << t->colName(2), Graph::Line);
    Graph *g = ml->activeGraph();
    const auto crossing = [&]() {
        RoiGadgetTool *gt = RoiGadgetTool::attachGadget(mw, g, RoiGadgetTool::Intersect);
        gt->setRoiRect(QRectF(QPointF(-50.0, -50.0), QPointF(50.0, 50.0)));
        gt->recalculate();
        Table *out = gt->createOutputTable();
        const QString s = QStringLiteral("%1: %2, %3").arg(gt->primaryMetric())
                                  .arg(out ? out->cell(0, 2) : -1.0).arg(out ? out->cell(0, 3) : -1.0);
        RoiGadgetTool::clearGadget(g);
        close227(out);
        return s;
    };
    const QVector<QPointF> hits = CurveMathTools::findCurveIntersections(g, t->colName(1), t->colName(2), false);
    check227(hits.size() == 1, "227z: Curve Math finds one crossing");
    const QString plain = crossing();
    check227(plain == "1: 4, 4", "227z: crossing at " + plain);
    g->setStackOffsets(1, 20.0, 10.0, false);
    check227(crossing() == plain, "227z: stacked: " + crossing());
    g->setStackOffsets(1, 20.0, 0.0, true);
    check227(crossing() == plain, "227z: normalised: " + crossing());
    close227(ml);
    close227(t);
}

//! The labels drawn on the bottom axis; a check fails where two of them overlap.
QStringList shownLabels227(Graph *g, const char *what)
{
    Plot *plot = g->plotWidget();
    plot->replot();
    const QwtScaleDraw *sd = plot->axisScaleDraw(QwtPlot::xBottom);
    const QFont font = plot->axisWidget(QwtPlot::xBottom)->font();
    const double turn = std::sin(std::abs(sd->labelRotation()) * 3.14159265358979 / 180.0);
    QStringList shown;
    double end = -1e9;
    for (double v : sd->scaleDiv().ticks(QwtScaleDiv::MajorTick)) {
        const QwtText text = sd->label(v);
        if (!sd->scaleDiv().contains(v) || text.text().isEmpty())
            continue;
        const QSize size = text.textSize(font);
        const double room = turn == 0.0 ? size.width() : size.height() / turn - 2.0;
        const double at = plot->transform(QwtPlot::xBottom, v);
        check227(at - 0.5 * room >= end,
                 QStringLiteral("%1: '%2' overlaps '%3'")
                         .arg(QLatin1String(what), text.text(), shown.value(shown.size() - 1)));
        end = at + 0.5 * room;
        shown << text.text();
    }
    return shown;
}

// 227v: numbers on the default page do not run into each other
void testCrowdedNumbers227(ApplicationWindow *mw)
{
    const auto labels = [mw](double from, double to) {
        QVector<double> x, y;
        for (int i = 0; i <= 40; ++i) {
            x << from + (to - from) * i / 40.0;
            y << i;
        }
        Table *t = table227(mw, QStringLiteral("S227Num"), x, y);
        MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
        const QStringList shown = shownLabels227(ml->activeGraph(), "227A");
        const int ticks = ml->activeGraph()
                                  ->plotWidget()
                                  ->axisScaleDiv(QwtPlot::xBottom)
                                  ->ticks(QwtScaleDiv::MajorTick)
                                  .size();
        check227(shown.size() >= 3 && ticks >= shown.size(), "227A: labels " + shown.join(' '));
        close227(ml);
        close227(t);
        return shown;
    };
    const QStringList field = labels(-20000, 20000);
    check227(field.contains(QStringLiteral("0")) && field.contains(QStringLiteral("10000"))
                     && field.contains(QStringLiteral("-10000")),
             "227A: the round numbers stay: " + field.join(' '));
    labels(0, 5e5);
    labels(4000, 0);
    const QStringList few = labels(0, 8);
    check227(few.size() == 9 || few.size() == 5, "227A: labels with room all stay: " + few.join(' '));
}

// 227w: category names that have no room side by side are turned; an angle of the user stays
void testCrowdedCategories227(ApplicationWindow *mw)
{
    const auto bars = [mw](const QStringList &names) {
        Table *t = mw->newTable(QStringLiteral("S227Cat"), names.size(), 2);
        t->column(0)->setColumnMode(SciDAVis::ColumnMode::Text);
        for (int r = 0; r < names.size(); ++r) {
            t->setText(r, 0, names[r]);
            t->setCell(r, 1, r + 1);
        }
        return mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::VerticalBars);
    };
    const int ax = QwtPlot::xBottom;
    const QStringList few { QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C") };
    const QStringList alloys { QStringLiteral("As-cast"), QStringLiteral("Homogenized"),
                               QStringLiteral("Extruded"), QStringLiteral("Overaged"),
                               QStringLiteral("Solutionized"), QStringLiteral("Retrogressed") };
    const QStringList japanese { QString::fromUtf8("鋳造まま"), QString::fromUtf8("均質化処理"),
                                 QString::fromUtf8("熱間押出"), QString::fromUtf8("人工時効"),
                                 QString::fromUtf8("過時効処理"), QString::fromUtf8("溶体化処理") };
    QStringList many;
    for (int i = 1; i <= 40; ++i)
        many << QStringLiteral("Sample %1").arg(i);

    MultiLayer *ml = bars(few);
    check227(shownLabels227(ml->activeGraph(), "227B few") == few
                     && ml->activeGraph()->labelsRotation(ax) == 0,
             "227B: short names stay level");
    close227(ml);
    for (const QStringList &names : { alloys, japanese }) {
        ml = bars(names);
        Graph *g = ml->activeGraph();
        const QStringList shown = shownLabels227(g, "227B names");
        check227(shown == names && g->labelsRotation(ax) < 0,
                 QStringLiteral("227B: angle %1: ").arg(g->labelsRotation(ax)) + shown.join(' '));
        auto *copy = qobject_cast<MultiLayer *>(mw->clone(ml));
        check227(copy && copy->activeGraph()->labelsRotation(ax) == g->labelsRotation(ax),
                 "227B: angle of a copy");
        close227(copy);
        g->setAxisLabelRotation(ax, -20);
        g->plotWidget()->replot();
        check227(g->labelsRotation(ax) == -20, "227B: the angle the user has set stays");
        close227(ml);
    }
    ml = bars(many);
    const QStringList shown = shownLabels227(ml->activeGraph(), "227B many");
    check227(shown.size() >= 8 && shown.size() < 40, "227B: 40 names: " + shown.join(' '));
    close227(ml);
}

// 227x: the labels of a date axis are dates for whole days, and never overlap or leave the page
void testDateLabels227(ApplicationWindow *mw)
{
    const auto labels = [mw](qint64 stepSeconds, int n) {
        Table *t = mw->newTable(QStringLiteral("S227Date"), n, 2);
        const QString y = t->colName(1);
        auto *when = new Column(QStringLiteral("when"), SciDAVis::ColumnMode::DateTime);
        for (int r = 0; r < n; ++r)
            when->setDateTimeAt(r, QDateTime(QDate(2025, 1, 1), QTime(0, 0)).addSecs(r * stepSeconds));
        when->setPlotDesignation(SciDAVis::X);
        t->d_future_table->removeColumns(0, 1);
        t->d_future_table->insertColumns(0, QList<Column *>() << when);
        for (int r = 0; r < n; ++r)
            t->setCell(r, 1, r);
        MultiLayer *ml = mw->multilayerPlot(t, QStringList() << y, Graph::Line);
        Graph *g = ml->activeGraph();
        const QStringList shown = shownLabels227(g, "227C");
        // a tracker still tells the whole time
        const QDateTime at(QDate(2025, 1, 1), QTime(0, 0, 0));
        check227(stepSeconds >= 86400
                         || axisValueText(g->plotWidget()->axisScaleDraw(QwtPlot::xBottom),
                                          at.addMSecs(1234).toMSecsSinceEpoch() / 86400000.0
                                                  + 2440587.5)
                                    == QLatin1String("2025-01-01 00:00:01.234"),
                 "227C: picked value "
                         + axisValueText(g->plotWidget()->axisScaleDraw(QwtPlot::xBottom),
                                         g->curve(0)->x(1)));
        const LayoutLint::Report report = LayoutLint::check(ml);
        for (const LayoutLint::TextElement &e : report.elements) {
            check227(e.kind != LayoutLint::ElementKind::TickLabel || e.axis != QwtPlot::xBottom
                             || (e.rect.left() >= report.page.left() && e.rect.right() <= report.page.right()),
                     "227C: the label " + e.text + " leaves the page");
        }
        close227(ml);
        close227(t);
        return shown;
    };
    const QRegularExpression date(QStringLiteral("^\\d{4}-\\d\\d-\\d\\d$"));
    const qint64 day = 86400;
    for (qint64 step : { day, 30 * day, 1500 * day }) {
        QStringList shown = labels(step, step == day ? 4 : 12);
        check227(shown.size() >= 2 && shown.filter(date).size() == shown.size(),
                 "227C: whole days: " + shown.join(' '));
        check227(shown.removeDuplicates() == 0, "227C: a date twice: " + shown.join(' '));
    }
    for (qint64 step : { qint64(5), qint64(600), qint64(7200) }) {
        const QStringList shown = labels(step, 13);
        check227(shown.size() >= 2 && shown.filter(QStringLiteral(":")).size() == shown.size(),
                 "227C: times: " + shown.join(' '));
        check227(step == 5 || shown.filter(QStringLiteral(".")).isEmpty(),
                 "227C: milliseconds that are all zero: " + shown.join(' '));
    }
}

// 227aa: a change of the axes, titles or the legend made in the window keeps a locked frame in its
// shape, does not move a layer the user has placed, and gives the frames the saved project has
void testLockedFrameAfterEdits227(ApplicationWindow *mw)
{
    Table *t = table227(mw, QStringLiteral("S227Lock"), { 0, 1, 2, 3, 4, 5, 6, 7 },
                        { 1e6, 5e6, 3e6, 7e6, 2e6, 8e6, 4e6, 6e6 });
    const auto frames = [](MultiLayer *ml) {
        QStringList l;
        for (Graph *g : ml->layersList()) {
            const QRect f = MultiLayer::layerFrameRect(g);
            l << QStringLiteral("%1x%2@%3,%4").arg(f.width()).arg(f.height()).arg(f.x()).arg(f.y());
        }
        return l.join(QStringLiteral(" "));
    };
    struct Edit {
        const char *what;
        std::function<void(Graph *)> make;
    };
    const QVector<Edit> edits = {
        { "hidden tick labels", [](Graph *g) { g->setTickLabelsOnAxis(QwtPlot::yLeft, false); } },
        { "right axis", [](Graph *g) {
             g->enableAxis(QwtPlot::yRight, true);
             g->setTickLabelsOnAxis(QwtPlot::yRight, true);
             g->setAxisTitle(QwtPlot::yRight, QStringLiteral("R"));
         } },
        { "axis title", [](Graph *g) { g->setAxisTitle(QwtPlot::yLeft, QString()); } },
        { "graph title", [](Graph *g) { g->setTitle(QStringLiteral("a<br>b<br>c")); } },
        { "tick font", [](Graph *g) { g->setAxisFont(QwtPlot::yLeft, QFont(QStringLiteral("Arial"), 28)); } },
        { "curve to the other Y axis", [](Graph *g) {
             GraphMiniToolbar *bar = GraphMiniToolbar::instance();
             const bool enabled = GraphMiniToolbar::isMiniToolbarEnabled();
             GraphMiniToolbar::setMiniToolbarEnabled(true);
             qApp->setProperty("torigraph_noninteractive", QVariant());
             bar->popupForCurve(g, 0, QPoint(400, 300));
             qApp->setProperty("torigraph_noninteractive", true);
             QMetaObject::invokeMethod(bar, "onCurveToggleRightY", Qt::DirectConnection);
             bar->cancelScheduledAndHide();
             GraphMiniToolbar::setMiniToolbarEnabled(enabled);
             check227(g->curve(0)->yAxis() == QwtPlot::yRight, "227aa: the curve did not change its axis");
         } },
    };
    QMap<QString, QString> shown;
    QVector<MultiLayer *> pages;
    for (const Edit &e : edits) {
        for (int kind = 0; kind < 3; ++kind) { // one layer; two in a row; one and one placed by hand
            const QString what = QStringLiteral("227aa: %1, page %2").arg(e.what).arg(kind);
            MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
            ml->setPageSizePhysical(640, 640, MultiLayer::UnitPx, 300);
            Graph *g = ml->activeGraph();
            Graph *hand = nullptr;
            if (kind > 0) {
                Graph *second = ml->addLayer(300, 320, 220, 160);
                if (kind == 1) {
                    ml->setCols(2);
                    ml->setRows(1);
                } else {
                    hand = second;
                }
            }
            ml->setTargetAspectRatio(1.0);
            ml->setKeepAspectRatio(true);
            ml->arrangeLayers(false, false);
            if (hand) {
                hand->setGeometry(300, 320, 220, 160);
                hand->plotWidget()->resize(220, 160);
            }
            ml->setActiveGraph(g);
            qApp->processEvents();
            const QRect before = MultiLayer::layerFrameRect(g);
            check227(std::abs(before.width() - before.height()) <= 1, what + QStringLiteral(": not square at first"));
            const QRect placed = hand ? MultiLayer::layerFrameRect(hand) : QRect();

            e.make(g);
            g->replot();
            qApp->processEvents();
            const QRect after = MultiLayer::layerFrameRect(g);
            check227(std::abs(after.width() - after.height()) <= 1,
                     what + QStringLiteral(": frame %1x%2").arg(after.width()).arg(after.height()));
            check227(!hand || MultiLayer::layerFrameRect(hand) == placed,
                     what + QStringLiteral(": the layer placed by hand has moved"));
            shown[ml->name()] = frames(ml);
            pages << ml;
        }
    }
    reopened227(mw, QStringLiteral("227aa"), [&](ApplicationWindow *back) {
        qApp->processEvents();
        for (auto it = shown.constBegin(); it != shown.constEnd(); ++it) {
            Graph *g = graph227(back, it.key());
            const QString now = g ? frames(g->multiLayerParent()) : QStringLiteral("no graph");
            check227(now == it.value(), QStringLiteral("227aa: %1: %2 reopened as %3").arg(it.key(), it.value(), now));
        }
    });
    for (MultiLayer *ml : pages)
        close227(ml);
    close227(t);
}

// 227ac: a layer placed by hand has its rectangle back when a long tick label is short again, also
// if the page was zoomed, the layer moved or the right axis added while the label was long
void testPlaceAfterLongLabel227(ApplicationWindow *mw)
{
    Table *t = table227(mw, QStringLiteral("S227Place"), { 1, 2, 3, 4 }, { 1, 5, 3, 4 });
    const auto value = [&](double v) {
        t->setCell(1, 1, v);
        mw->updateCurves(t, t->colName(1));
        qApp->processEvents();
    };
    const auto same = [&](const QRect &now, const QRect &expected, const QString &what) {
        check227(now == expected, QStringLiteral("227ac: %1: %2,%3 %4x%5, expected %6,%7 %8x%9").arg(what)
                         .arg(now.x()).arg(now.y()).arg(now.width()).arg(now.height())
                         .arg(expected.x()).arg(expected.y()).arg(expected.width()).arg(expected.height()));
    };
    for (const QString &what : { QStringLiteral("edit"), QStringLiteral("zoom"), QStringLiteral("move"), QStringLiteral("keeper") }) {
        MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        if (!g)
            return;
        qApp->processEvents(); // the window gets its size
        ml->setTargetAspectRatio(1.0);
        ml->setKeepAspectRatio(true);
        g->setAxisFont(QwtPlot::yLeft, QFont(QStringLiteral("Arial"), 20));
        g->setGeometry(20, 60, 380, 372);
        g->plotWidget()->resize(380, 372);
        MultiLayer::setLayerFrameRect(g, QRect(100, 90, 260, 260));
        qApp->processEvents();
        ml->settleFrames();
        const QRect rect = g->geometry(), frame = MultiLayer::layerFrameRect(g);
        ml->setPageZoom(1.5);
        const QRect zoomed = g->geometry();
        ml->setPageZoom(1.0);
        same(g->geometry(), rect, what + QStringLiteral(", zoomed"));

        value(1500000);
        const QRect fitted = MultiLayer::layerFrameRect(g);
        check227(fitted.width() < frame.width() && std::abs(fitted.width() - fitted.height()) <= 1,
                 QStringLiteral("227ac: %1: frame %2x%3 beside a long label").arg(what).arg(fitted.width()).arg(fitted.height()));
        QPoint moved;
        if (what == QLatin1String("zoom")) {
            ml->setPageZoom(1.5);
            value(5);
            same(g->geometry(), zoomed, QStringLiteral("at 150 %"));
            value(1500000);
            ml->setPageZoom(1.0);
        } else if (what == QLatin1String("move")) {
            moved = QPoint(7, 40);
            g->move(g->pos() + moved);
        } else if (what == QLatin1String("keeper")) {
            const LayerFrameKeeper keeper(g);
            g->setAxisFont(QwtPlot::yLeft, QFont(QStringLiteral("Arial"), 26));
            g->plotWidget()->updateLayout();
            keeper.restore();
            g->setAxisFont(QwtPlot::yLeft, QFont(QStringLiteral("Arial"), 20));
        }
        value(5);
        same(g->geometry(), rect.translated(moved), what);
        same(MultiLayer::layerFrameRect(g), frame.translated(moved), what + QStringLiteral(", frame"));
        value(1500000);
        g->setGeometry(30, 50, 300, 300); // a new place of the user
        g->plotWidget()->resize(300, 300);
        qApp->processEvents();
        ml->settleFrames();
        value(5);
        check227(g->geometry().size() != rect.size(), "227ac: the place before the last one is back");
        close227(ml);
    }
    close227(t);
}

// 227ab: the check mark of "Keep Aspect Ratio" shows the lock of the active graph; making another
// graph active must not lock the graph that was active before
void testLockOfOtherGraph227(ApplicationWindow *mw)
{
    Table *t = table227(mw, QStringLiteral("S227Keep"), { 1, 2, 3 }, { 1, 5, 3 });
    MultiLayer *a = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
    a->setKeepAspectRatio(false);
    mw->activateSubWindow(a);
    mw->customMenu(a);
    MultiLayer *b = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
    b->setKeepAspectRatio(true);
    mw->activateSubWindow(a);
    mw->customMenu(b); // the menus of a window are made before it is the active one
    check227(!a->keepAspectRatio(), "227ab: the menu of another graph locked the shape");
    QAction *keep = mw->findChild<QAction *>(QStringLiteral("actionKeepAspectRatio"));
    check227(keep && keep->isChecked(), "227ab: the check mark does not show the lock");
    if (keep) {
        mw->customMenu(a);
        keep->trigger();
        check227(a->keepAspectRatio(), "227ab: the menu entry does not lock the graph");
    }
    close227(a);
    close227(b);
    close227(t);
}
// 227ad: the fills of the layers survive the backdrop of the default window style, which is set
// again for another zoom or page size, an undo and the export of a page in mm
void testFillsAfterBackdrop227(ApplicationWindow *mw)
{
    Table *t = table227(mw, QStringLiteral("S227Fill"), { 1, 2, 3, 4 }, { 3, 5, 4, 6 });
    MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    check227(g != nullptr, "227ad: graph created");
    if (!g)
        return;
    ml->setOriginProStyle(true);
    const QColor back(0xc0, 0xe0, 0xff), canvas(0xff, 0xe0, 0xa0);
    g->setBackgroundColor(back);
    g->setCanvasBackground(canvas);
    ml->addInsetLayer(g);
    const auto verify = [&](const QString &when) {
        qApp->processEvents();
        QStringList now;
        for (Graph *layer : ml->layersList())
            for (QWidget *w : { static_cast<QWidget *>(layer->plotWidget()),
                                static_cast<QWidget *>(layer->plotWidget()->canvas()) })
                now << w->palette().color(QPalette::Window).name(QColor::HexArgb);
        const QString want = QStringLiteral("%1 %2 #ffffffff #ffffffff")
                                     .arg(back.name(QColor::HexArgb), canvas.name(QColor::HexArgb));
        check227(now.join(QLatin1Char(' ')) == want,
                 QStringLiteral("227ad: the fills are %1 %2").arg(now.join(QLatin1Char(' ')), when));
    };
    verify(QStringLiteral("at first"));
    const QString before = ml->captureUndoSnapshot();
    g->setTitle(QStringLiteral("Title"));
    ml->pushUndoSnapshot(QStringLiteral("Title"), before);
    ml->undoStack()->undo();
    verify(QStringLiteral("after an undo"));
    ml->setPageSizePhysical(85.0, 85.0, MultiLayer::UnitMm, 300);
    verify(QStringLiteral("on a page in mm"));
    ml->setPageZoom(1.6);
    verify(QStringLiteral("after zooming the page"));
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("fill.png"));
    check227(ml->exportImageChecked(path), "227ad: export");
    verify(QStringLiteral("after an export"));
    const QImage img(path);
    int coloured = 0;
    for (int y = 0; y < img.height(); y += 4)
        for (int x = 0; x < img.width(); x += 4)
            coloured += img.pixelColor(x, y) == canvas;
    check227(coloured > img.width() * img.height() / 16 / 10,
             QStringLiteral("227ad: %1 pixels of the picture have the canvas colour").arg(coloured));
    const QString sheet = ml->styleSheet();
    ml->setStyleSheet(QStringLiteral("QWidget { background: #f0f0f0; }"));
    verify(QStringLiteral("after a style sheet change"));
    ml->setStyleSheet(sheet);
    close227(ml);
    close227(t);
}

//! Runs \a make as if the user had clicked: new graphs get the preset, dialogs are accepted (or
//! cancelled).
void byHand227(const std::function<void()> &make, bool cancel = false)
{
    const QString prevPreset = MultiLayer::newGraphStylePresetId();
    const QVariant prev = qApp->property("torigraph_noninteractive");
    MultiLayer::setNewGraphStylePresetId(QStringLiteral("isij_85mm"));
    qApp->setProperty("torigraph_noninteractive", QVariant());
    QTimer accept;
    QObject::connect(&accept, &QTimer::timeout, &accept, [cancel] {
        if (auto *dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget()))
            cancel ? dlg->reject() : dlg->accept();
    });
    accept.start(20);
    make();
    qApp->processEvents(); // the preset of a matrix graph is applied after the command
    accept.stop();
    qApp->setProperty("torigraph_noninteractive", prev);
    MultiLayer::setNewGraphStylePresetId(prevPreset);
}

//! A worksheet of \a cols: the first one is X.
Table *columns227(ApplicationWindow *mw, const QString &name, const QVector<QVector<double>> &cols,
                  const QStringList &names)
{
    Table *t = mw->newTable(name, cols.first().size(), cols.size());
    for (int c = 0; c < cols.size(); ++c) {
        t->setColName(c, names.at(c));
        for (int r = 0; r < cols.at(c).size(); ++r)
            t->setCell(r, c, cols.at(c).at(r));
    }
    for (int c = 0; c < cols.size(); ++c)
        t->setColPlotDesignation(c, c == 0 ? SciDAVis::X : SciDAVis::Y);
    return t;
}

//! For each panel, the row of 6 and the column of 4 of the page in which its centre lies.
QString grid227(MultiLayer *ml)
{
    QStringList l;
    for (Graph *g : ml->layersList()) {
        const QRect f = MultiLayer::layerFrameRect(g);
        const QSize page = g->parentWidget()->size();
        l << QStringLiteral("%1/%2").arg(f.center().y() * 6 / page.height()).arg(f.center().x() * 4 / page.width());
    }
    return l.join(QLatin1Char(' '));
}

// 227ae: panels made with one of the layer commands get the page of the preset, and the automatic
// layout keeps their rows and columns
void testPanelsOfPreset227(ApplicationWindow *mw)
{
    Table *t = columns227(mw, QStringLiteral("S227Panels"),
                          { { 0, 1, 2, 3 }, { 1, 5, 3, 4 }, { 2, 3, 5, 4 }, { 6, 3, 1, 2 } },
                          { "x", "a", "b", "c" });
    struct Command {
        const char *what;
        void (ApplicationWindow::*plot)();
        QSizeF mm;
    };
    const QVector<Command> commands = {
        { "stacked", &ApplicationWindow::plotStackedLayers, { 85, 255 } },
        { "four", &ApplicationWindow::plot4Layers, { 170, 170 } },
    };
    for (const Command &c : commands) {
        const QString what = QStringLiteral("227ae: %1: ").arg(QLatin1String(c.what));
        mw->activateSubWindow(t);
        const QList<MyWidget *> had = mw->windowsList();
        byHand227([&] { (mw->*c.plot)(); });
        MultiLayer *ml = nullptr;
        for (MyWidget *w : mw->windowsList())
            if (!had.contains(w))
                ml = qobject_cast<MultiLayer *>(w);
        check227(ml && ml->layersList().size() == 3, what + QStringLiteral("graph with 3 panels"));
        if (!ml)
            continue;
        const QSizeF page(ml->pageWidthPhysical(), ml->pageHeightPhysical());
        check227(ml->pageUnit() == MultiLayer::UnitMm && page == c.mm,
                 what + QStringLiteral("page %1 x %2").arg(page.width()).arg(page.height()));
        const QString before = grid227(ml);
        mw->activateSubWindow(ml);
        mw->autoArrangeLayers();
        qApp->processEvents();
        check227(before == grid227(ml),
                 what + QStringLiteral("%1 became %2").arg(before, grid227(ml)));
        close227(ml);
    }
    // a free place in the grid is still closed up
    MultiLayer *ml = mw->newGraph(QStringLiteral("S227Free"));
    ml->addLayer();
    ml->setCols(3);
    ml->setRows(3);
    mw->activateSubWindow(ml);
    mw->autoArrangeLayers();
    check227(ml->getRows() * ml->getCols() == 2,
             QStringLiteral("227ae: two layers in a grid of %1 x %2").arg(ml->getRows()).arg(ml->getCols()));
    close227(ml);
    close227(t);
}

// 227af: a command that goes on changing the new graph (right axis, stacked curves) leaves the
// legend clear of the data; the dialog of the stack stays one undo step
void testLegendOfFinishedGraph227(ApplicationWindow *mw)
{
    QVector<double> k, cond, exp, tt, xrd[3];
    for (int i = 0; i < 30; ++i) {
        k << 300 + 20 * i;
        cond << 240 - 2 * i;
        exp << 23 + 0.2 * i;
    }
    for (int i = 0; i < 700; ++i) {
        tt << 20 + 0.1 * i;
        for (int c = 0; c < 3; ++c) {
            double y = 20;
            for (const QPointF &peak : { QPointF(38.5, 1000), QPointF(44.7, 470), QPointF(65.1, 220), QPointF(78.2, 240) })
                y += peak.y() / (1 + std::pow((tt.last() - peak.x()) / 0.2, 2));
            xrd[c] << y;
        }
    }
    Table *dy = columns227(mw, QStringLiteral("S227DY"), { k, cond, exp },
                           { "T", "Conductivity_W_mK", "Expansion_per_MK" });
    Table *wf = columns227(mw, QStringLiteral("S227WF"), { tt, xrd[0], xrd[1], xrd[2] },
                           { "angle", "Al", "AlZn", "AlZnMg_alloy" });
    bool cancel = false;
    for (Table *t : { dy, wf, wf }) {
        const QString what = QStringLiteral("227af: %1%2: ").arg(t->name(), QLatin1String(cancel ? ", cancelled" : ""));
        mw->activateSubWindow(t);
        const QList<MyWidget *> had = mw->windowsList();
        byHand227([&] { t == dy ? mw->plotDoubleY() : mw->plotYOffsetStack(); }, cancel);
        MultiLayer *ml = nullptr;
        for (MyWidget *w : mw->windowsList())
            if (!had.contains(w))
                ml = qobject_cast<MultiLayer *>(w);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check227(g && g->legend(), what + QStringLiteral("graph with a legend"));
        if (!g || !g->legend())
            continue;
        check227(ml->pageUnit() == MultiLayer::UnitMm, what + QStringLiteral("no preset"));
        const int hits = g->countRectCurveOverlapSamples(g->legend()->rect());
        check227(hits == 0, what + QStringLiteral("the legend covers %1 points").arg(hits));
        if (t == dy) {
            check227(g->curve(1)->yAxis() == QwtPlot::yRight, what + QStringLiteral("no right axis"));
            check227(ml->undoStack()->count() == 0, what + QStringLiteral("an undo step"));
        } else {
            auto *top = dynamic_cast<PlotCurve *>(g->curve(2));
            check227(top && top->stackOffsetY() > 0.0, what + QStringLiteral("the curves are not stacked"));
            check227(ml->undoStack()->count() <= (cancel ? 0 : 1),
                     what + QStringLiteral("%1 undo steps").arg(ml->undoStack()->count()));
            cancel = true;
        }
        close227(ml);
    }
    close227(dy);
    close227(wf);
}

// 227ag: an inset that grows for its tick labels stays clear of the legend
void testInsetBesideLegend227(ApplicationWindow *mw)
{
    QVector<double> e, y[3];
    for (int i = 0; i < 240; ++i) {
        const double x = 12.0 * i / 239;
        e << x;
        const double sy[3] = { 150, 450, 380 }, kk[3] = { 500, 300, 350 }, n[3] = { .4, .4, .45 };
        for (int c = 0; c < 3; ++c)
            y[c] << std::min(70000 * x / 100, sy[c] + kk[c] * std::pow(std::max(x / 100 - sy[c] / 70000, 0.0), n[c]));
    }
    Table *t = columns227(mw, QStringLiteral("S227Inset"), { e, y[0], y[1], y[2] },
                          { "Strain", "UA", "PA", "OA" });
    for (int c = 0; c < 4; ++c) { // the axes get titles
        t->column(c)->setLongName(t->colLabel(c));
        t->column(c)->setUnits(c == 0 ? QStringLiteral("%") : QStringLiteral("MPa"));
    }
    MultiLayer *ml = nullptr;
    byHand227([&] {
        ml = mw->multilayerPlot(t, QStringList() << t->colName(1) << t->colName(2) << t->colName(3), Graph::Line);
    });
    Graph *g = ml ? ml->activeGraph() : nullptr;
    Graph *inset = g ? ml->addInsetLayer(g) : nullptr;
    check227(inset && g->legend(), "227ag: inset on a graph with a legend");
    if (inset && g->legend()) {
        const QPoint canvasPos = g->plotWidget()->canvas()->mapTo(g, QPoint(0, 0)) + g->pos();
        const QRect legend = g->legend()->rect().translated(canvasPos);
        const QRect common = legend.intersected(MultiLayer::layerFrameRect(inset));
        check227(common.isEmpty(), QStringLiteral("227ag: the inset covers %1 x %2 px of the legend")
                                           .arg(common.width()).arg(common.height()));
    }
    close227(ml);
    close227(t);
}

// 227ah: a graph the user makes from a matrix gets the preset for new graphs too
void testPresetOfMatrixGraph227(ApplicationWindow *mw)
{
    Matrix *m = mw->newMatrix(QStringLiteral("S227Matrix"), 12, 12);
    for (int r = 0; r < 12; ++r)
        for (int c = 0; c < 12; ++c)
            m->setCell(r, c, r * c);
    MultiLayer *byUser = nullptr, *byAnalysis = nullptr;
    byHand227([&] {
        byUser = mw->plotContour(m);
        byAnalysis = mw->plotSpectrogram(m, Graph::ColorMap);
    });
    check227(byUser && byUser->pageUnit() == MultiLayer::UnitMm && byUser->pageWidthPhysical() == 85.0,
             "227ah: the contour graph did not get the preset");
    if (Plot *p = byUser ? byUser->activeGraph()->plotWidget() : nullptr) {
        const QwtValueList left = p->axisScaleDiv(QwtPlot::yLeft)->ticks(QwtScaleDiv::MajorTick);
        const QwtValueList right = p->axisScaleDiv(QwtPlot::yRight)->ticks(QwtScaleDiv::MajorTick);
        check227(left.size() > 2 && left == right,
                 "227ah: the right frame of the contour graph shows the ticks of the Z values");
    }
    check227(byAnalysis && byAnalysis->pageUnit() == MultiLayer::UnitPx,
             "227ah: a graph laid out by an analysis got the preset");
    close227(byUser);
    close227(byAnalysis);
    close227(m);
}

//! The curve page of the inspector for the first curve of \a ml.
GraphInspectorDock *curvePage227(ApplicationWindow *mw, MultiLayer *ml)
{
    GraphInspectorDock *dock = mw->graphInspectorDock();
    dock->show();
    dock->setCollapsedRail(false);
    mw->activateSubWindow(ml);
    ml->activeGraph()->setCurrentSelection({ Graph::GraphSelection::Curve, 0, -1 });
    dock->setTargetMultiLayer(ml, true);
    dock->switchToInspectorPage(GraphInspectorDock::PageTabCurve);
    QApplication::processEvents();
    return dock;
}

//! \a ml rebuilt from its project text by Undo and Redo, as after saving and opening.
Graph *reopened227(MultiLayer *ml)
{
    ml->undoStack()->undo();
    ml->undoStack()->redo();
    QApplication::processEvents();
    return ml->activeGraph();
}

// 227ai: a line style chosen for a scatter curve in the inspector gives a line that is saved
void testLineOfScatterCurve227(ApplicationWindow *mw)
{
    Table *t = table227(mw, QStringLiteral("S227Scatter"), { 1, 2, 3, 4 }, { 1, 3, 2, 4 });
    MultiLayer *ml = mw->multilayerPlot(t, { t->colName(1) }, Graph::Scatter);
    auto *pen = curvePage227(mw, ml)->findChild<QComboBox *>(QStringLiteral("InspectorCurveLineStyle"));
    check227(pen && pen->currentData().toInt() == int(Qt::NoPen),
             "227ai: the inspector shows a line style for a scatter curve");
    for (Qt::PenStyle style : { Qt::DashLine, Qt::NoPen, Qt::SolidLine }) {
        pen->setCurrentIndex(pen->findData(int(style)));
        QApplication::processEvents();
        for (int reopen : { 0, 1 }) {
            Graph *g = reopen ? reopened227(ml) : ml->activeGraph();
            const QwtPlotCurve *c = g->curve(0);
            const bool line = c->style() != QwtPlotCurve::NoCurve && c->pen().style() != Qt::NoPen;
            check227(line == (style != Qt::NoPen) && (!line || c->pen().style() == style)
                             && c->symbol().style() != QwtSymbol::NoSymbol,
                     QStringLiteral("227ai: line style %1%2: curve style %3, pen %4, type %5")
                             .arg(int(style)).arg(reopen ? QLatin1String(" reopened") : QLatin1String())
                             .arg(int(c->style())).arg(int(c->pen().style())).arg(g->curveType(0)));
        }
        curvePage227(mw, ml);
        check227(pen->currentData().toInt() == int(style), "227ai: the inspector shows another line style");
    }
    close227(ml);
    close227(t);
}

// 227aj: the opacity of the inspector keeps the pattern and the transparency of the fill
void testOpacityKeepsPattern227(ApplicationWindow *mw)
{
    Table *t = table227(mw, QStringLiteral("S227Hatch"), { 1, 2, 3, 4 }, { 1, 3, 2, 4 });
    for (int type : { int(Graph::VerticalBars), int(Graph::Histogram), int(Graph::Area) }) {
        MultiLayer *ml = mw->multilayerPlot(t, { t->colName(1) }, Graph::CurveType(type));
        QwtPlotCurve *c = ml->activeGraph()->curve(0);
        c->setPen(QPen(QColor(0, 0, 255, 255)));
        c->setBrush(QBrush(QColor(0, 0, 255, 80), Qt::BDiagPattern));
        auto *opacity = curvePage227(mw, ml)->findChild<QSpinBox *>(QStringLiteral("InspectorCurveOpacity"));
        check227(opacity && opacity->value() == 100, "227aj: opacity field");
        if (opacity)
            opacity->setValue(50);
        c = ml->activeGraph()->curve(0);
        check227(c->pen().color().alpha() == 127, "227aj: the opacity was not applied");
        check227(c->brush().style() == Qt::BDiagPattern && c->brush().color().alpha() == 40,
                 QStringLiteral("227aj: curve type %1: fill style %2, alpha %3").arg(type)
                         .arg(int(c->brush().style())).arg(c->brush().color().alpha()));
        close227(ml);
    }
    close227(t);
}

// 227ak: a pie graph has no axes, frame and symbols to switch on, and stays without outline
void testControlsOfPie227(ApplicationWindow *mw)
{
    Table *t = table227(mw, QStringLiteral("S227Pie"), { 1, 2, 3 }, { 10, 20, 30 });
    MultiLayer *ml = mw->multilayerPlot(t, { t->colName(1) }, Graph::Pie);
    GraphInspectorDock *dock = curvePage227(mw, ml);
    for (const char *name : { "InspectorCurveSymbolShape", "InspectorCurveSymbolSize",
                              "InspectorCurveSymbolHollow", "InspectorAxisVisible" }) {
        if (qstrcmp(name, "InspectorAxisVisible") == 0)
            dock->switchToInspectorPage(GraphInspectorDock::PageTabAxis);
        QApplication::processEvents();
        auto *w = dock->findChild<QWidget *>(QLatin1String(name));
        check227(w && !w->isEnabled(), QStringLiteral("227ak: %1 is on for a pie").arg(QLatin1String(name)));
    }
    auto *pen = curvePage227(mw, ml)->findChild<QComboBox *>(QStringLiteral("InspectorCurveLineStyle"));
    pen->setCurrentIndex(pen->findData(int(Qt::NoPen)));
    check227(reopened227(ml)->curve(0)->pen().style() == Qt::NoPen, "227ak: the outline came back");

    { // the dialogs go before their graph
        AxesDialog axes;
        axes.setGraph(ml->activeGraph());
        int off = 0;
        for (QGroupBox *box : axes.findChildren<QGroupBox *>())
            off += box->isCheckable() && box->title() == AxesDialog::tr("Canvas frame") && !box->isEnabled();
        check227(off == 1, "227ak: the canvas frame can be switched on in the Axes dialog");

        PlotDialog details(mw, ml);
        details.setMultiLayer(ml);
        details.selectCurve(0);
        auto *pie = dynamic_cast<QwtPieCurve *>(ml->activeGraph()->curve(0));
        const int ray = pie->ray();
        for (QSpinBox *box : details.findChildren<QSpinBox *>())
            if (box->maximum() == 10000 && box->singleStep() == 10) // the radius
                box->setValue(ray + 10);
        QMetaObject::invokeMethod(&details, "acceptParams", Qt::DirectConnection);
        check227(pie->ray() == ray + 10, "227ak: the radius was not applied");
        check227(pie->pen().style() == Qt::NoPen, "227ak: OK in Plot Details brought the outline back");
    }
    close227(ml);

    // other graphs keep these controls
    ml = mw->multilayerPlot(t, { t->colName(1) }, Graph::LineSymbols);
    dock = curvePage227(mw, ml);
    check227(dock->findChild<QWidget *>(QStringLiteral("InspectorCurveSymbolShape"))->isEnabled(),
             "227ak: no symbols for a line + symbol curve");
    close227(ml);
    close227(t);
}

// 227al: Plot Details, Spacing: the gap of bars side by side stops where they touch, and says so
void testGapOfGroupedBars227(ApplicationWindow *mw)
{
    Table *t = columns227(mw, QStringLiteral("S227Gap"), { { 1, 2, 3 }, { 3, 4, 5 }, { 5, 4, 3 } },
                          { "x", "a", "b" });
    MultiLayer *ml = mw->multilayerPlot(t, { t->colName(1), t->colName(2) }, Graph::VerticalBars);
    auto *bars = dynamic_cast<QwtBarCurve *>(ml->activeGraph()->curve(0));
    auto details = std::make_unique<PlotDialog>(mw, ml);
    details->setMultiLayer(ml);
    details->selectCurve(0);
    auto *gap = details->findChild<QSpinBox *>(QStringLiteral("PlotDialogBarGap"));
    check227(gap && bars && gap->value() == bars->gap() && bars->gap() > 56, "227al: gap field");
    if (gap && bars) {
        for (int wish : { 60, 43 }) {
            gap->setValue(wish);
            QMetaObject::invokeMethod(details.get(), "acceptParams", Qt::DirectConnection);
            check227(bars->gap() == qMax(56, wish) && gap->value() == bars->gap(),
                     QStringLiteral("227al: gap %1 gives %2, the dialog shows %3")
                             .arg(wish).arg(bars->gap()).arg(gap->value()));
        }
        auto wait = [](int ms) {
            QEventLoop loop;
            QTimer::singleShot(ms, &loop, &QEventLoop::quit);
            loop.exec();
        };
        // Edits are applied while typing: the number typed so far stays until the field is left.
        gap->setValue(80);
        QMetaObject::invokeMethod(details.get(), "acceptParams", Qt::DirectConnection);
        details->show();
        details->activateWindow();
        gap->setFocus();
        wait(50);
        const bool typing = gap->hasFocus();
        gap->setValue(6);
        wait(400);
        check227(bars->gap() == 56 && gap->value() == (typing ? 6 : 56),
                 QStringLiteral("227al: typing 6: gap %1, field %2").arg(bars->gap()).arg(gap->value()));
        gap->clearFocus();
        check227(gap->value() == 56, "227al: the field does not show the applied gap");
    }
    details.reset();
    close227(ml);
    close227(t);
}

// 227am: "Export Active Layer..." states the size of the layer that it writes, at any zoom
void testSizeOfExportedLayer227(ApplicationWindow *mw)
{
    Table *t = table227(mw, QStringLiteral("S227Layer"), { 1, 2, 3 }, { 1, 3, 2 });
    MultiLayer *ml = mw->multilayerPlot(t, { t->colName(1) }, Graph::Line);
    ml->addLayer();
    ml->setPageSizePhysical(170, 85, MultiLayer::UnitMm, 600);
    ml->arrangeLayers(true, false);
    QTemporaryDir dir;
    const QVariant prev = qApp->property("torigraph_noninteractive");
    qApp->setProperty("torigraph_noninteractive", false);
    const bool wasVisible = mw->isVisible(); // a hidden main window has no active window
    mw->show();
    mw->activateSubWindow(ml);
    QApplication::processEvents();
    for (double zoom : { 1.0, 1.5 }) {
        ml->setPageZoom(zoom);
        const QString path = dir.filePath(QStringLiteral("layer%1.png").arg(zoom));
        QString info;
        QTimer accept;
        QObject::connect(&accept, &QTimer::timeout, &accept, [&] {
            auto *dlg = qobject_cast<ImageExportDialog *>(QApplication::activeModalWidget());
            if (!dlg)
                return;
            accept.stop();
            dlg->selectFilter(QStringLiteral("*.png"));
            dlg->setResolution(600);
            info = dlg->infoText();
            dlg->setDirectory(dir.path());
            dlg->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"))->setText(QFileInfo(path).fileName());
            static_cast<QDialog *>(dlg)->accept();
        });
        accept.start(20);
        mw->exportLayer();
        const QSize px = QImage(path).size();
        const QString expected = ImageExportDialog::sizeSummary(px.width() * 25.4 / 600,
                                                                px.height() * 25.4 / 600, 600, true);
        check227(!px.isEmpty() && info.contains(expected),
                 QStringLiteral("227am: zoom %1: the dialog says \"%2\", written: \"%3\"")
                         .arg(zoom).arg(info, expected));
    }
    qApp->setProperty("torigraph_noninteractive", prev);
    close227(ml);
    close227(t);
    mw->setVisible(wasVisible);
}

// 227an: a right axis without curves keeps the scale the user gave it, and is a frame line that
// follows the left axis otherwise
void testOwnScaleOfRightAxis227(ApplicationWindow *mw)
{
    Table *t = table227(mw, QStringLiteral("S227Right"), { 1, 2, 3, 4 }, { 10, 30, 20, 40 });
    MultiLayer *ml = mw->multilayerPlot(t, { t->colName(1) }, Graph::Line);
    Graph *g = ml->activeGraph();
    auto range = [&](int axis) {
        const QwtScaleDiv *d = g->plotWidget()->axisScaleDiv(axis);
        return QStringLiteral("%1..%2").arg(d->lowerBound()).arg(d->upperBound());
    };
    auto scaleTo = [&](int axis, double lo, double hi) {
        g->setScale(axis, lo, hi);
        g->setAxisRangeUserFixed(axis, true);
    };
    auto follows = [&](const char *what) {
        scaleTo(QwtPlot::yLeft, 0, 50);
        check227(range(QwtPlot::yRight) == QLatin1String("0..50"),
                 QStringLiteral("227an: %1: right axis %2").arg(QLatin1String(what), range(QwtPlot::yRight)));
    };
    g->enableAxis(QwtPlot::yRight, true);
    // zooming the frame marks both axes
    scaleTo(QwtPlot::yLeft, 0, 60);
    g->setAxisRangeUserFixed(QwtPlot::yRight, true);
    follows("after a zoom of the frame");

    const std::function<void()> release[] = {
        [&] { g->setAutoScaleAxis(QwtPlot::yRight); },
        [&] { g->applyFramePreset(Graph::FrameBoxInwardTicks); },
    };
    for (const auto &back : release) {
        scaleTo(QwtPlot::yRight, 273, 323);
        scaleTo(QwtPlot::yLeft, 0, 70);
        scaleTo(QwtPlot::xBottom, 0, 5);
        g->updatePlot();
        check227(range(QwtPlot::yRight) == QLatin1String("273..323"),
                 QStringLiteral("227an: right axis %1").arg(range(QwtPlot::yRight)));
        back();
        follows("after giving up its scale");
    }

    // a curve moved to this axis decides about its scale
    scaleTo(QwtPlot::yRight, 273, 323);
    g->setCurveAxes(0, QwtPlot::xBottom, QwtPlot::yRight);
    g->setAutoScaleAxis(QwtPlot::yRight);
    check227(g->plotWidget()->axisScaleDiv(QwtPlot::yRight)->upperBound() < 100,
             "227an: the scale of the right axis hides the curve");
    close227(ml);
    close227(t);
}

//! Texts of the major ticks of an axis, in the order of their values.
QStringList tickTexts227(Graph *g, int axis)
{
    const auto *sd = dynamic_cast<const ScaleDraw *>(g->plotWidget()->axisScaleDraw(axis));
    QwtValueList ticks = sd->scaleDiv().ticks(QwtScaleDiv::MajorTick);
    std::sort(ticks.begin(), ticks.end());
    QStringList texts;
    for (double v : ticks) {
        if (sd->scaleDiv().contains(v))
            texts << sd->label(v).text();
    }
    return texts;
}

// 227ao: a tick number stands at its tick after the break has moved, and on a linked axis after
//        its parent has become logarithmic
void testNumbersAtTheirTicks227(ApplicationWindow *mw)
{
    Table *t = table227(mw, QStringLiteral("S227Break"), { 1, 2, 3, 4, 5, 6 }, { 1, 2, 3, 4, 5, 6 });
    auto check = [](Graph *g, int axis, const QString &what) {
        const Plot *p = g->plotWidget();
        const QwtScaleMap labels = p->axisScaleDraw(axis)->map();
        const QwtScaleMap canvas = p->canvasMap(axis);
        const QwtScaleDiv *div = p->axisScaleDiv(axis);
        auto place = [&](const QwtScaleMap &map, double v) {
            const double from = map.xTransform(div->lowerBound());
            return (map.xTransform(v) - from) / (map.xTransform(div->upperBound()) - from);
        };
        for (double v : div->ticks(QwtScaleDiv::MajorTick)) {
            check227(std::fabs(place(labels, v) - place(canvas, v)) < 1e-6,
                     QStringLiteral("227ao: %1: number %2 at %3, its tick at %4")
                             .arg(what).arg(v).arg(place(labels, v)).arg(place(canvas, v)));
        }
    };
    for (bool names : { false, true }) {
        MultiLayer *ml = mw->multilayerPlot(t, { t->colName(1) }, Graph::Scatter);
        Graph *g = ml->activeGraph();
        g->setScale(QwtPlot::xBottom, 0, 7, names ? 0.0 : 1.0);
        if (names)
            g->setCategoryLabels(QwtPlot::xBottom, { "a", "b", "c", "d", "e", "f" });
        Graph::AxisBreakSpec brk;
        brk.enabled = true;
        brk.breakFrom = 2.3;
        brk.breakTo = 4.7;
        for (double pos : { 0.3, 0.7, 0.72 }) {
            brk.positionPct = pos;
            g->setAxisBreak(QwtPlot::xBottom, brk);
            for (int axis : { int(QwtPlot::xBottom), int(QwtPlot::xTop) })
                check(g, axis, QStringLiteral("names %1, break at %2, axis %3")
                                       .arg(names).arg(pos).arg(axis));
        }
        close227(ml);
    }

    MultiLayer *ml = mw->multilayerPlot(t, { t->colName(1) }, Graph::Scatter);
    Graph *g = ml->activeGraph();
    g->setScale(QwtPlot::xBottom, 109, 901);
    Graph *top = ml->addLinkedLayer(g);
    top->setLinkedParentLayer(g, 2, QStringLiteral("log10(x)"), 0, QString());
    for (int type : { 0, 1, 0 }) {
        g->setScale(QwtPlot::xBottom, 109, 901, 0, 5, 5, type);
        check(top, QwtPlot::xTop, QStringLiteral("linked axis, scale type %1").arg(type));
    }
    close227(ml);
    close227(t);
}

// 227ap: "Automatic", 'f' and 'e' on a log axis tell the ticks apart, also when chosen in the
//        dialog; a linear axis in powers of ten does so too
void testNumbersTellTicksApart227(ApplicationWindow *mw)
{
    Table *t = table227(mw, QStringLiteral("S227Digits"), { 1, 2, 3, 4 }, { 1.2, 2, 2.6, 4.4 });
    MultiLayer *ml = mw->multilayerPlot(t, { t->colName(1) }, Graph::Scatter);
    Graph *g = ml->activeGraph();
    const QStringList plain = { "1.5", "2", "2.5", "3", "3.5", "4", "4.5" };
    g->setScale(QwtPlot::yLeft, 1.045, 4.83, 0, 8, 2, 1);
    for (int prec : { 0, 1, 4, 6 }) {
        g->setLabelsNumericFormat(QwtPlot::yLeft, Plot::Automatic, prec);
        check227(tickTexts227(g, QwtPlot::yLeft) == plain,
                 QStringLiteral("227ap: automatic, %1 digits: %2")
                         .arg(prec).arg(tickTexts227(g, QwtPlot::yLeft).join(' ')));
    }
    g->setScale(QwtPlot::yLeft, 0.0001, 100, 0, 8, 2, 1);
    g->setLabelsNumericFormat(QwtPlot::yLeft, Plot::Automatic, 4);
    check227(tickTexts227(g, QwtPlot::yLeft).join(' ')
                     == QLatin1String("0.0001 0.001 0.01 0.1 1 10 100"),
             QStringLiteral("227ap: decades: %1").arg(tickTexts227(g, QwtPlot::yLeft).join(' ')));

    // the dialog: from the format of a log axis (powers of ten, 0 digits) to another one
    for (int format : { int(Plot::Automatic), int(Plot::Decimal), int(Plot::Scientific),
                        int(Plot::Superscripts) }) {
        g->setScale(QwtPlot::yLeft, 1, 5, 0, 8, 2, 0);
        g->setLabelsNumericFormat(QwtPlot::yLeft, Plot::Automatic, 4);
        g->setScale(QwtPlot::yLeft, 1.045, 4.83, 0, 8, 2, 1);
        const QStringList powers = tickTexts227(g, QwtPlot::yLeft);
        AxesDialog dlg;
        dlg.setGraph(g);
        dlg.setCurrentQwtAxis(QwtPlot::yLeft);
        QComboBox *box = nullptr;
        for (QComboBox *b : dlg.findChildren<QComboBox *>()) {
            if (b->count() == 4 && b->itemText(1) == AxesDialog::tr("Decimal: 100.0"))
                box = b;
        }
        check227(box && box->currentIndex() == Plot::Superscripts, "227ap: format field");
        if (!box)
            continue;
        for (int choice : { int(Plot::Decimal), format }) { // look at another one first
            box->setCurrentIndex(choice);
            emit box->activated(choice);
        }
        QMetaObject::invokeMethod(&dlg, "updatePlot", Qt::DirectConnection);
        const QStringList texts = tickTexts227(g, QwtPlot::yLeft);
        const QStringList expected = format == Plot::Automatic ? plain
                : format == Plot::Decimal
                ? QStringList({ "1.5", "2.0", "2.5", "3.0", "3.5", "4.0", "4.5" })
                : format == Plot::Scientific
                ? QStringList({ "1.5e+00", "2.0e+00", "2.5e+00", "3.0e+00", "3.5e+00", "4.0e+00",
                                "4.5e+00" })
                : powers;
        check227(texts == expected, QStringLiteral("227ap: dialog, format %1: %2")
                                            .arg(format).arg(texts.join(' ')));
    }

    // powers of ten on a narrow linear axis; the digits stay as they are where they are enough
    const QString ten = QString::fromUtf8("\xC3\x97") + QStringLiteral("10<sup>4</sup>");
    g->setScale(QwtPlot::yLeft, 13004.5, 13006.5, 0.5);
    g->setLabelsNumericFormat(QwtPlot::yLeft, Plot::Superscripts, 4);
    check227(tickTexts227(g, QwtPlot::yLeft)
                     == QStringList({ "1.30045" + ten, "1.30050" + ten, "1.30055" + ten,
                                      "1.30060" + ten, "1.30065" + ten }),
             QStringLiteral("227ap: %1").arg(tickTexts227(g, QwtPlot::yLeft).join(' ')));
    g->setLabelsNumericFormat(QwtPlot::yLeft, Plot::Superscripts, 0);
    check227(tickTexts227(g, QwtPlot::yLeft).value(1) == "1.3005" + ten,
             QStringLiteral("227ap: %1").arg(tickTexts227(g, QwtPlot::yLeft).join(' ')));
    g->setScale(QwtPlot::yLeft, 10000, 40000, 10000);
    g->setLabelsNumericFormat(QwtPlot::yLeft, Plot::Superscripts, 1);
    check227(tickTexts227(g, QwtPlot::yLeft).value(1) == "2.0" + ten,
             QStringLiteral("227ap: %1").arg(tickTexts227(g, QwtPlot::yLeft).join(' ')));
    close227(ml);
    close227(t);
}

// 227aq: the number format chosen for an axis stays when only its range changes
void testFormatStaysWithNewRange227(ApplicationWindow *mw)
{
    Table *t = table227(mw, QStringLiteral("S227Format"), { 1, 2, 3, 4 }, { 1, 20, 300, 4000 });
    MultiLayer *ml = mw->multilayerPlot(t, { t->colName(1) }, Graph::Scatter);
    Graph *g = ml->activeGraph();
    auto format = [&](Graph *graph) {
        return QStringLiteral("%1/%2").arg(graph->plotWidget()->axisLabelFormat(QwtPlot::yLeft))
                .arg(graph->plotWidget()->axisLabelPrecision(QwtPlot::yLeft));
    };
    auto expect = [&](Graph *graph, const char *text, const char *what) {
        check227(format(graph) == QLatin1String(text),
                 QStringLiteral("227aq: %1: %2").arg(QLatin1String(what), format(graph)));
    };
    auto scale = [&](Graph *graph, double hi, int type) {
        graph->setScale(QwtPlot::yLeft, 1, hi, 0, 5, 5, type);
    };
    // without a choice the format follows the type of the scale
    scale(g, 5000, 1);
    expect(g, "3/0", "log axis");
    scale(g, 9000, 1);
    expect(g, "3/0", "log axis, new range");
    scale(g, 5000, 0);
    expect(g, "0/4", "linear again");

    g->setLabelsNumericFormat(QwtPlot::yLeft, Plot::Superscripts, 2);
    scale(g, 6000, 0);
    expect(g, "3/2", "linear, powers of ten chosen");
    scale(g, 6000, 1);
    g->setLabelsNumericFormat(QwtPlot::yLeft, Plot::Automatic, 5);
    scale(g, 7000, 1);
    expect(g, "0/5", "log, automatic chosen");

    MultiLayer *copy = mw->multilayerPlot(t, { t->colName(1) }, Graph::Scatter);
    Graph *c = copy->addLayer();
    c->copy(mw, g);
    scale(c, 8000, 1);
    expect(c, "0/5", "log, automatic chosen, copy");
    close227(copy);

    scale(g, 7000, 0);
    scale(g, 7000, 1);
    expect(g, "3/0", "log again");

    // an axis that became logarithmic by following the opposite one gets powers of ten as before
    g->enableAxis(QwtPlot::yRight, true);
    g->setTickLabelsOnAxis(QwtPlot::yRight, true);
    scale(g, 5000, 1);
    g->setScale(QwtPlot::yRight, 1, 100, 0, 5, 5, 1);
    check227(g->plotWidget()->axisLabelFormat(QwtPlot::yRight) == Plot::Superscripts,
             "227aq: right axis is not in powers of ten");
    close227(ml);
    close227(t);
}

// 227ar: a top / right axis with its own scale goes along when the canvas is zoomed or moved
void testOwnScaleFollowsCanvas227(ApplicationWindow *mw)
{
    Table *t =
            table227(mw, QStringLiteral("S227Own"), { 0, 25, 50, 75, 100 }, { 0, 10, 20, 40, 50 });
    auto send = [](QWidget *w, QEvent::Type type, const QPoint &at, Qt::MouseButton button,
                   Qt::MouseButtons buttons, Qt::KeyboardModifiers mods) {
        QMouseEvent me(type, at, w->mapToGlobal(at), button, buttons, mods);
        QCoreApplication::sendEvent(w, &me);
    };
    for (int way = 0; way < 3; ++way) {
        for (bool own : { true, false }) {
            MultiLayer *ml = mw->multilayerPlot(t, { t->colName(1) }, Graph::Line);
            Graph *g = ml->activeGraph();
            Plot *p = g->plotWidget();
            g->setScale(QwtPlot::xBottom, 0, 100);
            g->setScale(QwtPlot::yLeft, 0, 50);
            for (int axis : { int(QwtPlot::xTop), int(QwtPlot::yRight) }) {
                g->enableAxis(axis, true);
                g->setTickLabelsOnAxis(axis, true);
                if (own) {
                    g->setScale(axis, 273.15, axis == QwtPlot::xTop ? 373.15 : 323.15);
                    g->keepSecondaryScale(axis);
                }
            }
            p->replot();
            QwtPlotCanvas *canvas = p->canvas();
            const QPoint at(canvas->width() / 3, canvas->height() / 3);
            const QPoint to = at + QPoint(canvas->width() / 5, canvas->height() / 4);
            if (way == 0) {
                QWheelEvent we(QPointF(at), QPointF(canvas->mapToGlobal(at)), QPoint(),
                               QPoint(0, 120), Qt::NoButton, Qt::NoModifier,
                               Qt::NoScrollPhase, false);
                QCoreApplication::sendEvent(canvas, &we);
            } else if (way == 1) {
                send(canvas, QEvent::MouseButtonPress, at, Qt::MiddleButton, Qt::MiddleButton, {});
                send(canvas, QEvent::MouseMove, to, Qt::NoButton, Qt::MiddleButton, {});
                send(canvas, QEvent::MouseButtonRelease, to, Qt::MiddleButton, Qt::NoButton, {});
            } else { // Z held down: a zoom box
                QKeyEvent press(QEvent::KeyPress, Qt::Key_Z, Qt::NoModifier, QStringLiteral("z"));
                QCoreApplication::sendEvent(p, &press);
                check227(p->isZKeyPressed(), "227ar: key Z");
                send(canvas, QEvent::MouseButtonPress, at, Qt::LeftButton, Qt::LeftButton, {});
                send(canvas, QEvent::MouseMove, to, Qt::NoButton, Qt::LeftButton, {});
                send(canvas, QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton, {});
                QKeyEvent release(QEvent::KeyRelease, Qt::Key_Z, Qt::NoModifier,
                                  QStringLiteral("z"));
                QCoreApplication::sendEvent(p, &release);
            }
            const double shift = own ? 273.15 : 0.0;
            const int pairs[2][2] = { { QwtPlot::xBottom, QwtPlot::xTop },
                                      { QwtPlot::yLeft, QwtPlot::yRight } };
            for (const auto &pair : pairs) {
                const QwtScaleDiv *a = p->axisScaleDiv(pair[0]);
                const QwtScaleDiv *b = p->axisScaleDiv(pair[1]);
                const QString found = QStringLiteral("%1..%2 / %3..%4")
                                              .arg(a->lowerBound()).arg(a->upperBound())
                                              .arg(b->lowerBound()).arg(b->upperBound());
                check227(std::fabs(a->lowerBound()) > 1.0,
                         QStringLiteral("227ar: way %1 changed nothing: %2").arg(way).arg(found));
                check227(std::fabs(a->lowerBound() + shift - b->lowerBound()) < 1e-6
                                 && std::fabs(a->upperBound() + shift - b->upperBound()) < 1e-6,
                         QStringLiteral("227ar: way %1, own %2: %3").arg(way).arg(own).arg(found));
            }
            close227(ml);
        }
    }
    close227(t);
}

// 227as: the gap limit of bars side by side holds for the middle one of an odd group too
void testGapOfMiddleBar227(ApplicationWindow *mw)
{
    Table *t = columns227(mw, QStringLiteral("S227Bars"),
                          { { 1, 2 }, { 3, 4 }, { 5, 4 }, { 2, 2 }, { 1, 3 }, { 4, 4 } },
                          { "x", "a", "b", "c", "d", "e" });
    auto gaps = [](Graph *g) {
        QStringList found;
        for (int i = 0; i < g->curves(); ++i)
            found << QString::number(dynamic_cast<QwtBarCurve *>(g->curve(i))->gap());
        return found.join(' ');
    };
    auto offset = [](Graph *g, int i) { return dynamic_cast<QwtBarCurve *>(g->curve(i))->offset(); };
    for (Graph::CurveType type : { Graph::VerticalBars, Graph::HorizontalBars }) {
        for (int n : { 3, 5 }) {
            QStringList cols;
            for (int i = 1; i <= n; ++i)
                cols << t->colName(i);
            MultiLayer *ml = mw->multilayerPlot(t, cols, type);
            Graph *g = ml->activeGraph();
            for (int wish : { 90, 60, 0 }) {
                for (int i = 0; i < n; ++i)
                    g->setBarsGap(i, wish, offset(g, i));
                const QString limit = QString::number(qMax(wish, n == 3 ? 71 : 82));
                check227(gaps(g).split(' ').count(limit) == n,
                         QStringLiteral("227as: %1 bars, gap %2: %3").arg(n).arg(wish).arg(gaps(g)));
            }
            if (n == 3) {
                // projects keep the look they were saved with
                g->setBarsGap(1, 67, offset(g, 1), true);
                check227(gaps(g) == QLatin1String("71 67 71"), "227as: read " + gaps(g));
                // one over the other: not a group any more
                for (int i = 0; i < n; ++i)
                    g->setBarsGap(i, 10, 0);
                check227(gaps(g) == QLatin1String("10 10 10"), "227as: overlaid " + gaps(g));
                // a wide bar behind a pair
                g->setBarsGap(0, 60, -53);
                g->setBarsGap(2, 60, 53);
                g->setBarsGap(1, 20, 0);
                check227(gaps(g).section(' ', 1, 1) == QLatin1String("20"),
                         "227as: behind a pair " + gaps(g));
            }
            close227(ml);
        }
    }
    close227(t);
}
} // namespace

int runSuite227ReviewGraphRender(ApplicationWindow *mw)
{
    g227Failures = 0;
    if (!mw)
        return 1;

    const QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    qApp->setProperty("torigraph_noninteractive", true);
    testBoxOnLogAxis227(mw);
    testOneLegend227(mw);
    testAnalysisRange227(mw);
    testWholeCurveSelection227(mw);
    testLessThanInTitles227(mw);
    testAxisColorsAfterRepolish227(mw);
    testLabelRotationFields227(mw);
    testPlainCurve227(mw);
    testTextBackground227(mw);
    testBoxOfSmallValues227(mw);
    testStackedAreaWithoutX227(mw);
    testSmallCustomZRange227(mw);
    testGraphOfSmallValues227(mw);
    testTitleLongerThanAxis227(mw);
    testFramePresetKeepsCurveAxes227(mw);
    testValuesOnBinEdges227(mw);
    testTickFormula227(mw);
    testFunctionFormulas227(mw);
    testErrorsFromText227(mw);
    testErrorBarsOfConvertedCurve227(mw);
    testLongWhiskersInRange227(mw);
    testDerivedPartsFollowData227(mw);
    testEllipseAxes227(mw);
    testStackingOrderKept227(mw);
    testHiddenAxisTitleAndContourWidth227(mw);
    testIntersectOfStackedCurves227(mw);
    testCrowdedNumbers227(mw);
    testCrowdedCategories227(mw);
    testDateLabels227(mw);
    testLockedFrameAfterEdits227(mw);
    testPlaceAfterLongLabel227(mw);
    testLockOfOtherGraph227(mw);
    testFillsAfterBackdrop227(mw);
    testPanelsOfPreset227(mw);
    testLegendOfFinishedGraph227(mw);
    testInsetBesideLegend227(mw);
    testPresetOfMatrixGraph227(mw);
    testLineOfScatterCurve227(mw);
    testOpacityKeepsPattern227(mw);
    testControlsOfPie227(mw);
    testGapOfGroupedBars227(mw);
    testSizeOfExportedLayer227(mw);
    testOwnScaleOfRightAxis227(mw);
    testNumbersAtTheirTicks227(mw);
    testNumbersTellTicksApart227(mw);
    testFormatStaysWithNewRange227(mw);
    testOwnScaleFollowsCanvas227(mw);
    testGapOfMiddleBar227(mw);
    qApp->setProperty("torigraph_noninteractive", prevNonInteractive);

    if (g227Failures == 0)
        std::cout << "[PASS] Suite 227 passed.\n";
    return g227Failures == 0 ? 0 : 1;
}
