/***************************************************************************
    File                 : ole_test_suites_232.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 232: analysis plots, panels and command line.
                           One lettered block per fixed defect (232a, 232b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Convolution.h"
#include "CurveMathTools.h"
#include "ExtraPlotTypes.h"
#include "Folder.h"
#include "Graph.h"
#include "Graph3D.h"
#include "GraphStatsAndSurfaceFit.h"
#include "Integration.h"
#include "LayerDialog.h"
#include "Legend.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "MultiPeakFit.h"
#include "OriginGadgets.h"
#include "Plot.h"
#include "Plot3DDialog.h"
#include "PlotCurve.h"
#include "ScaleDraw.h"
#include "QwtBarCurve.h"
#include "QwtHistogram.h"
#include "Spectrogram.h"
#include "Table.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QDropEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QWheelEvent>
#include <qwt_plot_canvas.h>
#include <qwt_plot_layout.h>
#include <qwt_scale_div.h>

#include <cmath>
#include <functional>

namespace {
int g232Failures = 0;

void check232(bool ok, const char *what)
{
    if (ok)
        return;
    ++g232Failures;
    std::cerr << "Suite 232 FAIL: " << what << std::endl;
}

double axisLow(Graph *g, int axis)
{
    const QwtScaleDiv *d = g->plotWidget()->axisScaleDiv(axis);
    return qMin(d->lowerBound(), d->upperBound());
}

double axisHigh(Graph *g, int axis)
{
    const QwtScaleDiv *d = g->plotWidget()->axisScaleDiv(axis);
    return qMax(d->lowerBound(), d->upperBound());
}

bool legendCoversBars(Graph *g)
{
    const QRectF box = g->legend()->rect() & g->plotWidget()->canvas()->rect();
    for (int i = 0; i < g->curves(); ++i) {
        const auto *bars = dynamic_cast<const QwtBarCurve *>(g->curve(i));
        if (!bars)
            continue;
        for (const QRectF &r : bars->barRects(g->plotWidget()->canvasMap(bars->xAxis()),
                                              g->plotWidget()->canvasMap(bars->yAxis()))) {
            if (r.normalized().intersects(box))
                return true;
        }
    }
    return false;
}

//! Presses OK in the dialog that  show opens, then Cancel. Returns the text of the message that
//! came in between (empty: none) and whether the dialog was open again after it.
QString messageAfterOk(const std::function<void()> &show, bool *openAgain,
                       const std::function<void(QDialog *)> &fill = nullptr)
{
    QString text;
    int step = 0;
    *openAgain = false;
    const QVariant before = qApp->property("torigraph_noninteractive");
    qApp->setProperty("torigraph_noninteractive", false);
    QTimer timer;
    timer.setInterval(30);
    QObject::connect(&timer, &QTimer::timeout, [&]() {
        QWidget *modal = QApplication::activeModalWidget();
        if (auto *box = qobject_cast<QMessageBox *>(modal)) {
            text = box->text();
            box->reject();
        } else if (auto *dlg = qobject_cast<QDialog *>(modal)) {
            auto *buttons = dlg->findChild<QDialogButtonBox *>();
            if (step++ == 0 && buttons && buttons->button(QDialogButtonBox::Ok)) {
                if (fill)
                    fill(dlg);
                buttons->button(QDialogButtonBox::Ok)->click();
            } else {
                *openAgain = true;
                dlg->reject();
            }
        }
    });
    timer.start();
    show();
    timer.stop();
    qApp->setProperty("torigraph_noninteractive", before);
    return text;
}

//! Every number of a correlation matrix is inside its cell and centred there.
bool correlationLabelsInCells(MultiLayer *ml, int p)
{
    Graph *g = ml ? ml->activeGraph() : nullptr;
    if (!g)
        return false;
    Plot *pl = g->plotWidget();
    pl->updateLayout();
    const double cellW = std::fabs(pl->transform(QwtPlot::xBottom, 2.0) - pl->transform(QwtPlot::xBottom, 1.0));
    const double cellH = std::fabs(pl->transform(QwtPlot::yLeft, 2.0) - pl->transform(QwtPlot::yLeft, 1.0));
    int n = 0;
    for (int key : g->textMarkerKeys()) {
        Legend *tm = g->textMarker(key);
        if (!tm || tm == g->legend())
            continue;
        const QRect r = tm->rect();
        const double cx = pl->invTransform(QwtPlot::xBottom, r.center().x());
        const double cy = pl->invTransform(QwtPlot::yLeft, r.center().y());
        if (std::fabs(cx - qRound(cx)) * cellW > 2.0 || std::fabs(cy - qRound(cy)) * cellH > 2.0
            || r.width() > cellW + 1.0 || r.height() > cellH + 1.0)
            return false;
        ++n;
    }
    return n == p * p;
}

Legend *poleSummary(Graph *g)
{
    for (int key : g->textMarkerKeys()) {
        Legend *tm = g->textMarker(key);
        if (tm && tm != g->legend() && tm->text().contains(QLatin1String("MRD")))
            return tm;
    }
    return nullptr;
}

//! Round circle, room for the angle and RD / TD labels on each side, summary box below it.
bool poleFigureLaidOut(MultiLayer *ml)
{
    Graph *g = ml ? ml->activeGraph() : nullptr;
    Legend *box = g ? poleSummary(g) : nullptr;
    if (!box)
        return false;
    Plot *pl = g->plotWidget();
    pl->updateLayout();
    const QRect canvas = pl->plotLayout()->canvasRect();
    const int left = pl->transform(QwtPlot::xBottom, -1.0), right = pl->transform(QwtPlot::xBottom, 1.0);
    const int top = pl->transform(QwtPlot::yLeft, 1.0), bottom = pl->transform(QwtPlot::yLeft, -1.0);
    const QFontMetricsF fm(pl->displayFont(pl->axisFont(QwtPlot::xBottom)));
    // Labels may be drawn smaller, but not below 30 % of their size.
    const double w = 0.3 * fm.boundingRect(QStringLiteral("270\u00B0")).width(), h = 0.3 * fm.height();
    const QRect r = box->rect();
    return std::abs((right - left) - (bottom - top)) <= 3 && left >= 10 + w
            && canvas.width() - right >= 16 + 2.0 * w && top >= 13 + 2.0 * h
            && r.top() >= bottom + 10 + h && r.left() >= 0 && r.right() <= canvas.width()
            && r.bottom() <= canvas.height();
}

Matrix *matrix3D232(ApplicationWindow *mw)
{
    Matrix *m = mw->newMatrix(mw->generateUniqueName(QStringLiteral("M3D232")), 5, 5);
    m->setCoordinates(0.0, 4.0, 0.0, 4.0);
    for (int r = 0; r < 5; ++r)
        for (int c = 0; c < 5; ++c)
            m->setCell(r, c, r + c);
    return m;
}

Graph3D *surface232(ApplicationWindow *mw, Matrix *m)
{
    auto *g = new Graph3D(QString(), &mw->d_workspace, nullptr);
    g->setAttribute(Qt::WA_DeleteOnClose);
    g->addMatrixData(m);
    g->setFilledMesh();
    mw->customPlot3D(g);
    g->setName(mw->generateUniqueName(QStringLiteral("G3D232")));
    mw->initPlot3D(g);
    return g;
}

Graph3D *graph3D232(ApplicationWindow *mw, const QString &name)
{
    for (MyWidget *w : mw->windowsList())
        if (w->name() == name)
            return qobject_cast<Graph3D *>(w);
    return nullptr;
}
//! Opens the 3D dialog of  g and lets  act work in it; closes it when it is still open after that.
void in3DDialog232(ApplicationWindow *mw, Graph3D *g, const std::function<void(Plot3DDialog *)> &act)
{
    mw->activateSubWindow(g);
    const QVariant before = qApp->property("torigraph_noninteractive");
    qApp->setProperty("torigraph_noninteractive", false);
    bool done = false;
    QTimer timer;
    timer.setInterval(30);
    QObject::connect(&timer, &QTimer::timeout, [&]() {
        QPointer<Plot3DDialog> dlg = qobject_cast<Plot3DDialog *>(QApplication::activeModalWidget());
        if (!dlg || done)
            return;
        done = true;
        act(dlg);
        if (dlg && dlg->isVisible()) {
            check232(false, "the 3D dialog does not close");
            dlg->reject();
        }
    });
    timer.start();
    mw->showPlot3dDialog();
    timer.stop();
    qApp->setProperty("torigraph_noninteractive", before);
    check232(done, "the 3D dialog does not open");
}

//! Chooses  colour in the colour dialog that  show opens.
bool pickColor232(const std::function<void()> &show, const QColor &colour)
{
    bool seen = false;
    QTimer timer;
    timer.setInterval(30);
    QObject::connect(&timer, &QTimer::timeout, [&]() {
        if (auto *dlg = qobject_cast<QColorDialog *>(QApplication::activeModalWidget())) {
            seen = true;
            dlg->setCurrentColor(colour);
            dlg->accept();
        }
    });
    timer.start();
    show();
    return seen;
}
} // namespace

int runSuite232ReviewAnalysisPlots(ApplicationWindow *mw)
{
    g232Failures = 0;
    if (!mw)
        return 1;

    // 232a: the r values of a correlation matrix stay in the middle of their cells (R2-render-4)
    {
        const int P = 5;
        Table *t = mw->newTable(QStringLiteral("Corr232"), 30, P);
        QStringList cols;
        for (int c = 0; c < P; ++c) {
            for (int r = 0; r < 30; ++r)
                t->setCell(r, c, std::sin(1.7 * r * (c + 1)) + (c % 2) * 0.1 * r);
            cols << t->colName(c);
        }
        Matrix *m = nullptr;
        MultiLayer *ml = GraphStatsAndSurfaceFit::plotCorrelationMatrixHeatmap(mw, t, cols, false, &m);
        check232(correlationLabelsInCells(ml, P), "a: r values not centred in their cells");
        if (ml && m) {
            for (const char *preset : { "isij_85mm", "slide_28pt", "journal_2col_175mm" }) {
                ml->applyStylePresetById(QLatin1String(preset));
                check232(correlationLabelsInCells(ml, P), "a: r values off their cells after a preset");
            }
            // still so in a duplicate and in a reopened project
            MultiLayer *copy = mw->newGraph(QStringLiteral("CorrCopy232"));
            copy->copy(mw, ml);
            check232(correlationLabelsInCells(copy, P), "a: r values off their cells in a copy");
            QTemporaryDir dir;
            const QString file = dir.filePath(QStringLiteral("corr232.sciprj"));
            const QString name = ml->name();
            check232(mw->writeProjectFile(mw->projectFolder(), file), "a: project not saved");
            ApplicationWindow *re = mw->open(file);
            check232(re && re != mw, "a: project not opened");
            if (re && re != mw) {
                MultiLayer *back = nullptr;
                for (MyWidget *w : re->windowsList()) {
                    if (w->name() == name)
                        back = qobject_cast<MultiLayer *>(w);
                }
                check232(correlationLabelsInCells(back, P), "a: r values off their cells after reopening");
                re->savedProject();
                re->close();
                QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            }

            // The coloured blocks end half way between the ticks.
            Spectrogram *sp = nullptr;
            for (QwtPlotItem *it : ml->activeGraph()->plotWidget()->itemList()) {
                if (!sp)
                    sp = dynamic_cast<Spectrogram *>(it);
            }
            const int S = 500;
            QImage img(S, S, QImage::Format_RGB32);
            img.fill(Qt::white);
            if (sp) {
                QwtScaleMap xm, ym;
                xm.setPaintInterval(0, S);
                xm.setScaleInterval(0.5, P + 0.5);
                ym.setPaintInterval(S, 0);
                ym.setScaleInterval(0.5, P + 0.5);
                QPainter p(&img);
                static_cast<QwtPlotItem *>(sp)->draw(&p, xm, ym, QRect(0, 0, S, S));
            }
            // r = 1 on the diagonal: go up and right from the middle of cell 3 to half of the
            // colour change; the neighbours have |r| < 1.
            auto edge = [&](int dx, int dy) {
                const int c = S / 2;
                const QColor a = img.pixelColor(c, c), b = img.pixelColor(c + 100 * dx, c + 100 * dy);
                for (int k = 0; k < 100; ++k) {
                    const QColor q = img.pixelColor(c + k * dx, c + k * dy);
                    if (std::abs(q.green() - a.green()) * 2 >= std::abs(b.green() - a.green()))
                        return k;
                }
                return 100;
            };
            check232(std::abs(edge(1, 0) - 50) <= 6 && std::abs(edge(0, 1) - 50) <= 6
                             && std::abs(edge(-1, 0) - 50) <= 6 && std::abs(edge(0, -1) - 50) <= 6,
                     "a: colour blocks shifted against the axes");
        }
    }

    // 232b: pole figure labels and summary box fit around the circle (R2-render-5, R2-matsci-6),
    // the circle stays round on any page (R2-render-6)
    {
        Table *t = mw->newTable(QStringLiteral("Pole232"), 19 * 72, 3);
        for (int i = 0, r = 0; i < 19; ++i) {
            for (int j = 0; j < 72; ++j, ++r) {
                const double al = 5.0 * i, be = 5.0 * j;
                t->setCell(r, 0, al);
                t->setCell(r, 1, be);
                t->setCell(r, 2, 1.0 + 5.0 * std::exp(-(std::pow(al - 80.0, 2) + std::pow(be - 90.0, 2)) / 200.0));
            }
        }
        const ExtraPlotTypes::PoleFigureResult pf =
                ExtraPlotTypes::plotPoleFigure(mw, t, t->colName(0), t->colName(1), t->colName(2));
        check232(pf.plot != nullptr, "b: no pole figure");
        check232(poleFigureLaidOut(pf.plot), "b: pole figure labels cut or covered");
        if (pf.plot) {
            for (const char *preset : { "isij_85mm", "slide_28pt", "lab_slide_83mm", "journal_2col_175mm" }) {
                pf.plot->applyStylePresetById(QLatin1String(preset));
                check232(poleFigureLaidOut(pf.plot), "b: pole figure labels cut or covered after a preset");
            }
            pf.plot->setPageSizePhysical(120.0, 60.0, MultiLayer::UnitMm, 300);
            check232(poleFigureLaidOut(pf.plot), "b: pole figure labels cut or covered on a wide page");
            // A box that the user moved stays where it is.
            Legend *box = poleSummary(pf.plot->activeGraph());
            if (box) {
                box->setOriginCoord(-1.1, 1.1);
                box->setAutoCallout(false);
                pf.plot->applyStylePresetById(QStringLiteral("isij_85mm"));
                check232(box->yValue() > 0.0, "b: summary box placed by the user was moved away");
            }
        }
    }

    // 232c: hiding the inner axes of a grid gives the panels one common range (R2-render-8)
    {
        Table *t = mw->newTable(QStringLiteral("Share232"), 6, 3);
        for (int r = 0; r < 6; ++r) {
            t->setCell(r, 0, r);
            t->setCell(r, 1, r);
            t->setCell(r, 2, 2 * r);
        }
        MultiLayer *ml = mw->multilayerPlot(t, QStringList(t->colName(1)), Graph::Line);
        Graph *a = ml->activeGraph();
        Graph *b = ml->addLayer();
        b->insertCurve(t, t->colName(0), t->colName(2), Graph::Line);
        b->setAutoScale();
        ml->setCols(2);
        ml->setRows(1);
        check232(axisHigh(b, QwtPlot::yLeft) > axisHigh(a, QwtPlot::yLeft) + 1.0, "c: test set-up");
        LayerDialog ld(mw);
        ld.setMultiLayer(ml);
        if (auto *fit = ld.findChild<QCheckBox *>(QStringLiteral("layerHideInnerAxesCheck")))
            fit->setChecked(true);
        QMetaObject::invokeMethod(&ld, "update");
        check232(b->enabledTickLabels().value(QwtPlot::yLeft) == QLatin1String("0"), "c: inner labels not hidden");
        check232(std::fabs(axisLow(a, QwtPlot::yLeft) - axisLow(b, QwtPlot::yLeft)) < 1e-9
                         && std::fabs(axisHigh(a, QwtPlot::yLeft) - axisHigh(b, QwtPlot::yLeft)) < 1e-9
                         && axisHigh(a, QwtPlot::yLeft) >= 10.0,
                 "c: panels without tick labels have another range than the outer one");
    }

    // --- 232d: S(t) of a Kaplan-Meier graph is a step curve that drops at the event times ---
    {
        Table *t = mw->newTable(QStringLiteral("Km232"), 5, 2);
        const double times[] = { 0.2, 0.3, 0.3, 0.5, 0.8 };
        const double events[] = { 1, 1, 0, 1, 1 };
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 0, times[r]);
            t->setCell(r, 1, events[r]);
        }
        MultiLayer *ml = GraphStatsAndSurfaceFit::plotKaplanMeier(mw, t, t->colName(0), t->colName(1));
        Graph *g = ml ? ml->activeGraph() : nullptr;
        QwtPlotCurve *c = g ? g->curve(0) : nullptr;
        check232(c != nullptr, "d: no Kaplan-Meier graph");
        if (c) {
            check232(c->style() == QwtPlotCurve::Steps && c->testCurveAttribute(QwtPlotCurve::Inverted),
                     "d: survival drawn with slanted lines or with the value of the next event");
            check232(g->curveType(0) == Graph::VerticalSteps, "d: curve type is not vertical steps");
            check232(std::fabs(axisHigh(g, QwtPlot::xBottom) - 0.84) < 1e-9,
                     "d: time axis does not follow times below 1");
        }
    }

    // --- 232e: the stack offset is a display setting: the gadgets read the values of the data ---
    {
        Table *t = mw->newTable(QStringLiteral("Stack232"), 11, 3);
        for (int r = 0; r < 11; ++r) {
            t->setCell(r, 0, r);
            t->setCell(r, 1, 2 * r + 1);
            t->setCell(r, 2, 3 * r + 2);
        }
        MultiLayer *ml = mw->multilayerPlot(
                t, QStringList() << t->colName(1) << t->colName(2), Graph::Line);
        Graph *g = ml->activeGraph();
        g->setStackOffsets(1, 15.0, 5.0);
        const auto *pc = dynamic_cast<const PlotCurve *>(g->curve(1));
        const double dx = pc ? pc->x(0) : 0.0;
        const double dy = pc ? pc->y(0) - 2.0 : 0.0;
        check232(dx > 0.1 && dy > 1.0, "e: test set-up");
        auto near232 = [](double a, double b) { return std::fabs(a - b) < 1e-6; };

        DeltaCursorTool *delta = DeltaCursorTool::attach(mw, g);
        delta->setTargetCurve(t->colName(2));
        delta->setCursorPositions(2.0 + dx, 8.0 + dx);
        const DeltaCursorTool::Readout r = delta->currentReadout();
        check232(near232(r.x1, 2) && near232(r.y1, 8) && near232(r.x2, 8) && near232(r.y2, 26)
                         && near232(r.area, 102) && near232(r.minY, 8) && near232(r.maxY, 26),
                 "e: delta cursors read shifted values");

        VerticalCursorTool *cursor = VerticalCursorTool::attachCursor(mw, g, false);
        cursor->setCursorX(5.0 + dx);
        const auto values = cursor->interpolatedValues();
        check232(values.size() == 2 && near232(values.at(1).second, 17),
                 "e: vertical cursor reads shifted values");

        RoiGadgetTool *roi = RoiGadgetTool::attachGadget(mw, g, RoiGadgetTool::Integrate);
        roi->setTargetCurve(t->colName(2));
        roi->setRoiRect(QRectF(2.0 + dx, dy, 6.0, 40.0));
        roi->setIntegrateBaseline(RoiGadgetTool::BaseYZero);
        check232(near232(roi->primaryMetric(), 102), "e: ROI integral uses shifted values");
        roi->setGadgetMode(RoiGadgetTool::RegionStats);
        check232(near232(roi->primaryMetric(), 17), "e: ROI mean uses shifted values");
        roi->setGadgetMode(RoiGadgetTool::QuickFit);
        roi->keepFittedCurveOnGraph();
        const QwtPlotCurve *kept = g->curve(g->curves() - 1);
        const QPointF first(kept->x(0), kept->y(0));
        check232(g->curves() == 3 && near232(first.y() - dy, 3 * (first.x() - dx) + 2),
                 "e: kept fit is not drawn on the shifted curve");
        check232(near232(PlotCurve::dataPoint(kept, 0).y(), 3 * (first.x() - dx) + 2),
                 "e: table of the kept fit has shifted values");
        RoiGadgetTool::clearGadget(g);
    }

    // --- 232f: a result box dragged by the user stays where it is ---
    {
        Table *t = mw->newTable(QStringLiteral("Arr232"), 5, 2);
        for (int r = 0; r < 5; ++r) {
            const double temp = 300.0 + 50.0 * r;
            t->setCell(r, 0, temp);
            t->setCell(r, 1, 1e13 * std::exp(-80000.0 / (8.314 * temp)));
        }
        const auto res = CurveMathTools::createArrheniusPlot(mw, t, t->colName(0), t->colName(1));
        Graph *g = res.plot ? res.plot->activeGraph() : nullptr;
        check232(g != nullptr, "f: no Arrhenius graph");
        if (g) {
            Legend *box = nullptr;
            for (int id : g->textMarkerKeys()) {
                if (Legend *m = g->textMarker(id))
                    if (m != g->legend() && m->text().contains(QLatin1String("mol")))
                        box = m;
            }
            check232(box != nullptr, "f: no result box");
            if (box) {
                box->setOriginCoord(1.6, 2.0);
                box->setAutoCallout(false); // what a drag or an arrow key does
                emit g->modifiedGraph();
                check232(std::fabs(box->xValue() - 1.6) < 1e-9 && std::fabs(box->yValue() - 2.0) < 1e-9,
                         "f: result box jumped back");
            }

            // 232g: and the default graph is readable
            check232(axisHigh(g, QwtPlot::yLeft) - axisLow(g, QwtPlot::yLeft) < 1.7 * 16.0,
                     "g: Y axis much longer than the data");
            Plot *p = g->plotWidget();
            const QwtValueList major = p->axisScaleDiv(QwtPlot::xBottom)->ticks(QwtScaleDiv::MajorTick);
            const int labelWidth = p->axisScaleDraw(QwtPlot::xBottom)
                                           ->label(2.5)
                                           .textSize(p->axisWidget(QwtPlot::xBottom)->font())
                                           .width();
            check232(major.size() >= 2
                             && p->transform(QwtPlot::xBottom, major[1]) - p->transform(QwtPlot::xBottom, major[0])
                                     > labelWidth,
                     "g: X tick labels run into each other");
            check232(g->legend() && g->legend()->rect().width() < p->canvas()->width(),
                     "g: legend wider than the frame");
            for (Graph *layer : res.plot->layersList()) {
                if (layer->linkedParentLayer() != g)
                    continue;
                const auto frame = [&res](Graph *l) {
                    const QwtPlotCanvas *c = l->plotWidget()->canvas();
                    return QRect(c->mapTo(res.plot, QPoint(0, 0)), c->size());
                };
                const QRect a = frame(g), b = frame(layer);
                check232(std::abs(a.left() - b.left()) <= 1 && std::abs(a.right() - b.right()) <= 1,
                         "g: the frame of the temperature axis is beside that of the graph");
            }
        }
    }

    // --- 232h: hkl labels and the legend of an XRD pattern stay where the user puts them ---
    {
        Table *t = mw->newTable(QStringLiteral("Xrd232"), 401, 2);
        for (int r = 0; r < 401; ++r) {
            const double x = 30.0 + 0.1 * r;
            double y = 10.0;
            for (double c : { 38.47, 44.72, 65.10 })
                y += 500.0 * std::exp(-0.5 * std::pow((x - c) / 0.2, 2));
            t->setCell(r, 0, x);
            t->setCell(r, 1, y);
        }
        MultiLayer *ml = mw->multilayerPlot(t, QStringList(t->colName(1)), Graph::Line);
        Graph *g = ml->activeGraph();
        const QVector<int> before = g->textMarkerKeys();
        const auto res = CurveMathTools::analyzeXRD(mw, g, t->colName(1), 1.540598, 0.05, 0.9,
                                                    QStringLiteral("fcc"), true, false, false);
        Legend *hkl = nullptr;
        for (int id : g->textMarkerKeys())
            if (!before.contains(id) && g->textMarker(id) != g->legend())
                hkl = g->textMarker(id);
        check232(res.valid && hkl != nullptr, "h: no hkl label");
        // Each label stands at its peak, also after the axis range changed.
        const auto atPeaks = [&]() {
            for (double c : { 38.47, 44.72, 65.10 }) {
                bool found = false;
                for (int id : g->textMarkerKeys()) {
                    const Legend *l = g->textMarker(id);
                    const double px = g->plotWidget()->transform(QwtPlot::xBottom, c);
                    found = found || (!before.contains(id) && l != g->legend()
                                      && std::fabs(l->rect().center().x() - px) < 12.0);
                }
                if (!found)
                    return false;
            }
            return true;
        };
        check232(atPeaks(), "h: hkl labels are not at their peaks");
        g->setScale(QwtPlot::xBottom, 20.0, 90.0);
        g->replot();
        emit g->modifiedGraph();
        g->replot();
        check232(atPeaks(), "h: hkl labels do not follow the axis");
        if (hkl) {
            hkl->setOriginCoord(50.0, 300.0);
            hkl->setAutoCallout(false);
            emit g->modifiedGraph();
            check232(std::fabs(hkl->xValue() - 50.0) < 1e-9 && std::fabs(hkl->yValue() - 300.0) < 1e-9,
                     "h: hkl label jumped back");
        }
        if (g->legend()) {
            g->placeLegendAnchor(Graph::LegendBottomLeft, nullptr, 12);
            const QPoint pos = g->legend()->rect().topLeft();
            emit g->modifiedGraph();
            check232(g->legend()->rect().topLeft() == pos, "h: legend jumped back");
        }
    }

    // --- 232o: the label of a significance bracket follows the axes until the user drags it ---
    {
        Table *t = mw->newTable(QStringLiteral("Bracket232"), 6, 2);
        for (int r = 0; r < 6; ++r) {
            t->setCell(r, 0, 10.0 + 0.1 * r);
            t->setCell(r, 1, 20.0 + 0.1 * r);
        }
        MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(0) << t->colName(1), Graph::Box);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        const QVector<int> before = g ? g->textMarkerKeys() : QVector<int>();
        GraphStatsAndSurfaceFit::runGroupComparisonAndAnnotate(
                mw, t, QStringList() << t->colName(0) << t->colName(1), g);
        Legend *stars = nullptr;
        for (int id : g ? g->textMarkerKeys() : QVector<int>())
            if (!before.contains(id) && g->textMarker(id) != g->legend())
                stars = g->textMarker(id);
        check232(stars != nullptr, "o: no bracket label");
        if (stars) {
            const auto centred = [&]() { // groups at 1 and 2
                return std::fabs(stars->rect().center().x() - g->plotWidget()->transform(QwtPlot::xBottom, 1.5)) < 12.0;
            };
            check232(centred(), "o: bracket label is not over the middle of its bracket");
            g->setScale(QwtPlot::xBottom, 0.0, 8.0);
            g->replot();
            emit g->modifiedGraph();
            g->replot();
            check232(centred(), "o: bracket label does not follow the axis");
            stars->setOriginCoord(3.0, 12.0);
            stars->setAutoCallout(false);
            emit g->modifiedGraph();
            check232(std::fabs(stars->xValue() - 3.0) < 1e-9, "o: bracket label jumped back");
        }
    }

    // --- 232i: convolution returns one value per row, without the FFT padding ---
    {
        Table *t = mw->newTable(QStringLiteral("Conv232"), 100, 2);
        for (int r = 0; r < 100; ++r)
            t->setCell(r, 0, 1.0);
        t->setCell(0, 1, 1.0);
        t->setCell(1, 1, 2.0);
        t->setCell(2, 1, 1.0);
        Convolution conv(mw, t, t->colName(0), t->colName(1));
        check232(conv.run() && t->numCols() == 4, "i: convolution failed");
        check232(t->numRows() == 100, "i: source table lengthened");
        bool same = t->numCols() == 4;
        for (int r = 0; same && r < 100; ++r) {
            const double want = (r == 0 || r == 99) ? 3.0 : 4.0;
            same = std::fabs(t->cell(r, 3) - want) < 1e-9 && t->cell(r, 2) == r + 1;
        }
        check232(same, "i: values differ from the direct sum");
    }

    // --- 232j: integration limits between two data points ---
    {
        Table *t = mw->newTable(QStringLiteral("Int232"), 11, 2);
        for (int r = 0; r < 11; ++r) {
            t->setCell(r, 0, r);
            t->setCell(r, 1, r * r);
        }
        MultiLayer *ml = mw->multilayerPlot(t, QStringList(t->colName(1)), Graph::Line);
        const auto area = [&](bool fromTable, double from, double to, Integration::InterpolationMethod m) {
            Integration in(mw, ml->activeGraph());
            in.setSilent(true);
            in.setPlotResult(false);
            if (fromTable)
                in.setDataFromTable(t, t->colName(0), t->colName(1), 0, -1, from, to);
            else
                in.setDataFromCurve(t->colName(1), from, to);
            in.setMethod(m);
            return in.run() ? in.result() : -1.0;
        };
        for (bool fromTable : { false, true }) {
            check232(std::fabs(area(fromTable, 2, 6, Integration::Linear) - 70.0) < 1e-9
                             && std::fabs(area(fromTable, -3, 20, Integration::Linear) - 335.0) < 1e-9,
                     "j: area between data points changed");
            // trapezoids 1.5..2, 2..6, 6..6.5
            check232(std::fabs(area(fromTable, 1.5, 6.5, Integration::Linear) - (1.625 + 70.0 + 19.625)) < 1e-9,
                     "j: linear area does not reach the limits");
            check232(std::fabs(area(fromTable, 1.5, 6.5, Integration::Akima) - (274.625 - 3.375) / 3.0) < 1e-9,
                     "j: Akima area does not reach the limits");
        }
    }

    // --- 232k: two curves without a common X range: a message, and the dialog stays open ---
    {
        Table *t = mw->newTable(QStringLiteral("Apart232"), 5, 4);
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 0, r);
            t->setCell(r, 1, 1.0);
            t->setCell(r, 2, r + 20);
            t->setCell(r, 3, 2.0);
        }
        t->setColPlotDesignation(2, SciDAVis::X);
        MultiLayer *ml = mw->multilayerPlot(t, QStringList(t->colName(1)), Graph::Line);
        Graph *g = ml->activeGraph();
        g->insertCurve(t, t->colName(2), t->colName(3), Graph::Line);
        bool again = false;
        const QString math = messageAfterOk([&]() { CurveMathTools::showCurveMathDialog(mw, g); }, &again);
        check232(math.contains(QLatin1String("20")) && math.contains(QLatin1String("24")) && again,
                 "k: Simple Curve Math closed without a message");
        const QString fill = messageAfterOk([&]() { CurveMathTools::showFillBetweenDialog(mw, g); }, &again);
        check232(fill.contains(QLatin1String("20")) && fill.contains(QLatin1String("24")) && again,
                 "k: Fill Area Between Curves closed without a message");
        check232(g->curves() == 2, "k: something was drawn");
    }

    // --- 232l: a curve is drawn as its type says also before the project was saved and opened ---
    {
        Table *t = mw->newTable(QStringLiteral("Style232"), 5, 2);
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 0, r);
            t->setCell(r, 1, r % 2);
        }
        MultiLayer *ml = mw->multilayerPlot(t, QStringList(t->colName(1)), Graph::Line);
        Graph *g = ml->activeGraph();
        for (int type : { int(Graph::Scatter), int(Graph::Line), int(Graph::Spline),
                          int(Graph::HorizontalSteps), int(Graph::VerticalSteps) }) {
            g->insertCurve(t, t->colName(0), t->colName(1), type);
            const QwtPlotCurve *c = g->curve(g->curves() - 1);
            const int style = c->style();
            const bool fitted = c->testCurveAttribute(QwtPlotCurve::Fitted);
            const bool inverted = c->testCurveAttribute(QwtPlotCurve::Inverted);
            CurveLayout cl = g->initCurveLayout(type, 1);
            g->updateCurveLayout(g->curves() - 1, &cl);
            check232(c->style() == style && c->testCurveAttribute(QwtPlotCurve::Fitted) == fitted
                             && c->testCurveAttribute(QwtPlotCurve::Inverted) == inverted,
                     "l: insertCurve() draws the curve in another style than its type");
        }
    }

    // --- 232m: the average of curves of different length: no SD where there is one curve only ---
    {
        Table *t = mw->newTable(QStringLiteral("Avg232"), 5, 4);
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 0, r);
            t->setCell(r, 1, 1.0);
            t->setCell(r, 2, r + 10);
            t->setCell(r, 3, 3.0);
        }
        t->setColPlotDesignation(2, SciDAVis::X);
        MultiLayer *ml = mw->multilayerPlot(t, QStringList(t->colName(1)), Graph::Line);
        Graph *g = ml->activeGraph();
        g->insertCurve(t, t->colName(2), t->colName(3), Graph::Line);
        Table *avg = nullptr;
        CurveMathTools::averageMultipleCurves(mw, g, QStringList(), 15, true, &avg);
        check232(avg && avg->numRows() == 10, "m: average of two curves that do not overlap");
        if (avg)
            check232(avg->text(0, 1).toDouble() == 1.0 && avg->text(9, 1).toDouble() == 3.0
                             && avg->text(0, 2).isEmpty() && avg->text(9, 3).isEmpty(),
                     "m: a standard deviation of one curve is given");
        check232(g->curves() == 3, "m: a band without a standard deviation is drawn");
    }

    // --- 232n: Kissinger dialog with fewer heating rates than temperatures ---
    {
        bool again = false;
        const int windows = mw->windowsList().size();
        const QString msg = messageAfterOk(
                [&]() { CurveMathTools::showKissingerDialog(mw); }, &again, [](QDialog *dlg) {
                    for (QComboBox *cb : dlg->findChildren<QComboBox *>())
                        if (cb->findData(2) >= 0 && cb->isVisible()
                            && cb->itemText(cb->findData(2)).contains(QStringLiteral("Tp"))) {
                            cb->setCurrentIndex(cb->findData(2));
                            break;
                        }
                    for (QLineEdit *le : dlg->findChildren<QLineEdit *>())
                        if (le->isVisible() && le->text() == QLatin1String("100, 200, 400"))
                            le->setText(QStringLiteral("100, 200, 300, 400"));
                });
        check232(msg.contains(QLatin1Char('4')) && msg.contains(QLatin1Char('3'))
                         && mw->windowsList().size() == windows,
                 "n: rates and temperatures of different number were paired");
    }

    // --- 232p: the legend of stacked and grouped bars neither hides them nor squeezes them ---
    {
        Table *t = mw->newTable(QStringLiteral("Bars232"), 4, 7);
        for (int r = 0; r < 4; ++r) {
            t->setCell(r, 0, r + 1);
            for (int c = 1; c < 7; ++c)
                t->setCell(r, c, 2 + (r + c) % 5);
        }
        for (int c = 1; c < 7; ++c)
            t->setColName(c, QStringLiteral("Series number %1").arg(c));
        for (int kind = 0; kind < 6; ++kind) {
            const bool flat = kind % 2, percent = kind >= 2 && kind < 4, grouped = kind >= 4;
            const QByteArray what = QByteArray("p: bar graph of kind ") + QByteArray::number(kind);
            mw->activateSubWindow(t);
            QStringList cols;
            for (int c = 1; c < 7; ++c)
                cols << t->colName(c);
            MultiLayer *ml = nullptr;
            if (grouped) {
                ml = mw->multilayerPlot(t, cols, flat ? Graph::HorizontalBars : Graph::VerticalBars);
            } else {
                t->clearSelection();
                if (percent)
                    flat ? mw->plotStackedHorizontalBars100() : mw->plotStackedBars100();
                else
                    flat ? mw->plotStackedHorizontalBars() : mw->plotStackedBars();
                ml = qobject_cast<MultiLayer *>(mw->d_workspace.activeSubWindow());
            }
            QApplication::processEvents();
            Graph *g = ml ? ml->activeGraph() : nullptr;
            check232(g && g->curves() == 6 && g->legend(), what + ": no graph");
            if (!g || !g->legend())
                continue;
            const int value = flat ? QwtPlot::xBottom : QwtPlot::yLeft;
            const int category = flat ? QwtPlot::yLeft : QwtPlot::xBottom;
            const double data = percent ? 100.0 : (grouped ? 6.0 : 26.0);
            for (int round = 0; round < 3; ++round) {
                if (round == 1)
                    ml->applyStylePreset(MultiLayer::StyleISIJJournal85mm);
                if (round == 2)
                    ml->applyStylePresetById(QStringLiteral("lab_slide_83mm"));
                g->replot();
                QApplication::processEvents();
                const QByteArray at = what + ", round " + QByteArray::number(round);
                check232(axisLow(g, value) == 0.0, at + ": the value axis does not begin at 0");
                check232(percent ? axisHigh(g, value) == 100.0 : axisHigh(g, value) <= 1.75 * data,
                         at + ": the value axis is much longer than the bars");
                check232(axisHigh(g, category) - axisLow(g, category) <= 7.0,
                         at + ": the axis of the 4 categories is much longer than the bars");
                check232(!legendCoversBars(g),
                         at + ": the legend covers the bars");
                const QSize frame = g->plotWidget()->canvas()->size();
                check232(frame.width() > 0.7 * frame.height(), at + ": the frame is squashed");
            }
        }
    }

    // (q) The Peak Analyzer keeps the shape of a Pearson VII peak, and of a pseudo-Voigt peak
    // unless its box is ticked: the results log says so.
    {
        Table *t = mw->newTable(QStringLiteral("Peak232"), 201, 2);
        for (int r = 0; r < 201; ++r) {
            const double x = 0.1 * r;
            t->setCell(r, 0, x);
            t->setCell(r, 1, 1.0 + 50.0 / (1.0 + (x - 10.0) * (x - 10.0)));
        }
        MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
        const auto text = [](const char *s) {
            return QApplication::translate("ApplicationWindow", s).section(QLatin1Char('\n'), 0, 0);
        };
        struct Case
        {
            MultiPeakFit::PeakProfile profile;
            bool tick;
            QString line;
        };
        const QString fixedMu = text("Lorentz fraction (\xCE\xBC) = %1 (kept fixed, not fitted)\n");
        const QString fixedM =
                text("Pearson VII Shape Parameter (m) = %1 (kept fixed, not fitted)\n");
        for (const Case &c : { Case{ MultiPeakFit::PseudoVoigt, false, fixedMu.arg(0.5) },
                               Case{ MultiPeakFit::PseudoVoigt, true, QString() },
                               Case{ MultiPeakFit::PearsonVII, false, fixedM.arg(2) },
                               Case{ MultiPeakFit::Gauss, false, QString() } }) {
            mw->activateSubWindow(ml);
            const int before = mw->logInfo.size();
            mw->showPeakAnalyzerDialog(int(c.profile));
            QApplication::processEvents();
            QDialog *dlg = nullptr;
            for (QDialog *d : mw->findChildren<QDialog *>())
                if (d->isVisible() && d->findChild<QDoubleSpinBox *>("peakTailTauSpin"))
                    dlg = d;
            check232(dlg != nullptr, "q: no Peak Analyzer");
            if (!dlg)
                break;
            for (QCheckBox *box : dlg->findChildren<QCheckBox *>())
                if (box->text() == text("Optimize Lorentz fraction \xCE\xBC freely during fit"))
                    box->setChecked(c.tick);
            dlg->accept();
            QApplication::processEvents();
            const QString log = mw->logInfo.mid(before);
            const QByteArray at = QByteArray("q: profile ") + QByteArray::number(int(c.profile))
                    + (c.tick ? ", fitted" : "");
            check232(!log.isEmpty(), at + ": nothing in the results log");
            const QString fixedMark = fixedMu.section(QStringLiteral("%1"), 1);
            check232(c.line.isEmpty() ? !log.contains(fixedMark) : log.contains(c.line),
                     at + ": wrong note about the fixed shape");
        }
    }

    // --- 232r: a new axis range keeps the shape, the zoom and the tick lengths of a 3D box ---
    // --- 232s: Shift+wheel and the wheel change the scale and the zoom by a factor ---
    for (const char *formula : { "x+y", "1e6*(x+y)" }) {
        const double top = QByteArray(formula).startsWith("1e6") ? 8e6 : 8.0;
        Graph3D *g = mw->newPlot3D(QString::fromLatin1(formula), 0.0, 4.0, 0.0, 4.0, 0.0, top);
        check232(g && g->sp, "r: no 3D graph");
        if (!g || !g->sp)
            continue;
        g->findBestLayout();
        g->updateZoom(0.7);
        const auto look = [g]() { // sides of the box and tick lengths as they appear, and the zoom
            const Qwt3D::Triple span = g->sp->hull().maxVertex - g->sp->hull().minVertex;
            const QStringList ticks = g->axisTickLengths();
            return QVector<double>{ span.x * g->xScale(), span.y * g->yScale(),
                                    ticks.value(0).toDouble() * g->yScale(),
                                    ticks.value(2).toDouble() * g->xScale(),
                                    ticks.value(4).toDouble() * g->xScale(),
                                    (g->zStop() - g->zStart()) * g->zScale(), g->zoom() };
        };
        const QVector<double> before = look();
        g->updateScales(0.0, 4e-3, 0.0, 400.0, 0.0, 1000.0);
        const QVector<double> after = look();
        for (int i = 0; i < before.size(); ++i)
            check232(std::fabs(after[i] - before[i]) < 1e-3 * std::fabs(before[i]),
                     "r: the 3D box looks different with other axis ranges");

        const auto wheel = [g](Qt::KeyboardModifiers mods) {
            const QPointF c = g->sp->rect().center();
            QWheelEvent e(c, g->sp->mapToGlobal(c.toPoint()), QPoint(), QPoint(0, 120), Qt::NoButton,
                          mods, Qt::NoScrollPhase, false);
            QApplication::sendEvent(g->sp, &e);
        };
        const double scale = g->zScale(), zoom = g->zoom();
        wheel(Qt::ShiftModifier);
        check232(g->zScale() > 1.01 * scale && g->zScale() < 1.2 * scale, "s: Shift+wheel on a 3D graph");
        wheel(Qt::NoModifier);
        check232(g->zoom() > 1.01 * zoom && g->zoom() < 1.2 * zoom, "s: wheel on a 3D graph");
        g->askOnCloseEvent(false);
        g->close();
    }

    // --- 232t: a 3D axis range set by the user stays when the data change (R5c-1) ---
    {
        const auto ranges = [](Graph3D *g) {
            return QVector<double>{ g->xStart(), g->xStop(), g->yStart(), g->yStop(), g->zStart(), g->zStop() };
        };
        const auto setRange = [](Graph3D *g, int axis, const QString &from, const QString &to) {
            QStringList row = g->scaleLimits().mid(5 * axis, 5);
            row[0] = from;
            row[1] = to;
            g->updateScale(axis, row);
        };
        for (const bool fromMatrix : { true, false }) {
            const QByteArray at = fromMatrix ? "t: matrix: " : "t: table: ";
            Matrix *m = nullptr;
            Table *t = nullptr;
            Graph3D *g = nullptr;
            if (fromMatrix) {
                m = matrix3D232(mw);
                g = surface232(mw, m);
            } else {
                t = mw->newTable(mw->generateUniqueName(QStringLiteral("Range232")), 5, 3);
                for (int r = 0; r < 5; ++r)
                    for (int c = 0; c < 3; ++c)
                        t->setText(r, c, QLocale().toString(r + c));
                g = mw->dataPlotXYZ(t, 0, 1, 2, Graph3D::Scatter);
            }
            check232(g != nullptr, at + "no 3D graph");
            if (!g)
                continue;
            const auto edit = [&](double v) { // the largest value of Z
                if (m) {
                    m->setCell(4, 4, v);
                    m->notifyChanges();
                } else {
                    t->setText(4, 2, QLocale().toString(v));
                    t->notifyChanges();
                }
                QApplication::processEvents();
            };
            edit(11.0);
            check232(g->zStop() == 11.0, at + "an automatic range does not follow the data");
            setRange(g, 2, QStringLiteral("-5"), QStringLiteral("20"));
            setRange(g, 0, QStringLiteral("1"), QStringLiteral("3"));
            QVector<double> want = ranges(g);
            check232(want[0] == 1.0 && want[1] == 3.0 && want[4] == -5.0 && want[5] == 20.0,
                     at + "the ranges were not set");
            edit(12.0);
            check232(ranges(g) == want, at + "a cell edit resets the ranges set by the user");

            g->setPointsMesh();
            edit(13.0);
            check232(ranges(g) == want, at + "a cell edit after a new style resets the ranges");
            const QString association = g->formula();
            g->clearData(); // the source is deleted, and that is undone
            check232(g->restoreData(t, m, association) && ranges(g) == want,
                     at + "deleting the source and undoing that resets the ranges");

            auto *copy = qobject_cast<Graph3D *>(mw->clone(g));
            edit(14.0);
            check232(copy && ranges(copy) == want, at + "the ranges of a duplicate are lost");
            QTemporaryDir dir;
            const QString path = dir.filePath(QStringLiteral("ranges.sciprj"));
            mw->writeProjectFile(mw->projectFolder(), path);
            ApplicationWindow *back = mw->openProject(path);
            check232(back != nullptr, at + "the project does not open");
            if (back) {
                Graph3D *g2 = graph3D232(back, g->name());
                if (m && back->matrix(m->name())) {
                    back->matrix(m->name())->setCell(4, 4, 15.0);
                    back->matrix(m->name())->notifyChanges();
                } else if (t && back->table(t->name())) {
                    back->table(t->name())->setText(4, 2, QStringLiteral("15"));
                    back->table(t->name())->notifyChanges();
                }
                QApplication::processEvents();
                check232(g2 && ranges(g2) == want, at + "the ranges are lost after reopening the project");
                back->savedProject();
                back->setOleEmbeddedMode(true);
                delete back;
            }

            // Empty limits give the axis its automatic range back; the other one stays.
            Plot3DDialog dlg(nullptr);
            dlg.setPlot(g);
            dlg.setScales(g->scaleLimits());
            QObject::connect(&dlg, SIGNAL(updateScale(int, const QStringList &)), g,
                             SLOT(updateScale(int, const QStringList &)));
            for (QListWidget *axes : dlg.findChildren<QListWidget *>())
                axes->setCurrentRow(2);
            int empty = 0;
            for (QLineEdit *e : dlg.findChildren<QLineEdit *>()) {
                if (!e->placeholderText().isEmpty()) {
                    e->clear();
                    ++empty;
                }
            }
            check232(empty == 2, at + "the limits of the 3D dialog were not found");
            QMetaObject::invokeMethod(&dlg, "updatePlot");
            check232(g->zStop() == 14.0 && g->xStart() == 1.0 && g->xStop() == 3.0,
                     at + "empty limits do not give the automatic range");
            edit(16.0);
            check232(g->zStop() == 16.0 && g->xStop() == 3.0, at + "the automatic range does not follow the data");
            for (Graph3D *w : { g, copy }) {
                if (w) {
                    w->askOnCloseEvent(false);
                    w->close();
                }
            }
        }
    }

    // --- 232y: a label that names a line stays beside it until the user drags it (R5-figures-1) ---
    {
        const int N = 40;
        Table *t = mw->newTable(QStringLiteral("BA232"), N, 2);
        for (int r = 0; r < N; ++r) {
            const double a = 100.0 + 15.0 * std::sin(1.3 * r);
            t->setCell(r, 0, a);
            t->setCell(r, 1, a + 2.0 + 4.0 * std::sin(2.9 * r + 1.0));
        }
        double y[3] = { 0.0, 0.0, 0.0 }; // mean, lower and upper limit
        MultiLayer *ml = GraphStatsAndSurfaceFit::plotBlandAltman(mw, t, t->colName(0), t->colName(1),
                                                                  &y[0], &y[1], &y[2]);
        const auto labelOf = [&](MultiLayer *of, double value) -> Legend * {
            Graph *g = of ? of->activeGraph() : nullptr;
            Legend *found = nullptr;
            for (int id : g ? g->textMarkerKeys() : QVector<int>()) {
                Legend *l = g->textMarker(id);
                if (l != g->legend() && l->text().endsWith(QString(" = %1").arg(value, 0, 'g', 5)))
                    found = l;
            }
            return found;
        };
        // the ink is clear of the line, and no more than its own height away
        const auto beside = [&](MultiLayer *of, double value) {
            Legend *l = labelOf(of, value);
            if (!l)
                return false;
            Plot *p = of->activeGraph()->plotWidget();
            p->updateLayout();
            const double line = p->canvasMap(QwtPlot::yLeft).xTransform(value);
            const QRect ink = l->filledRect();
            const double gap = std::max(ink.top() - line, line - ink.bottom());
            const bool ok = gap >= 0.0 && gap <= ink.height() && ink.left() >= 0
                    && ink.right() <= p->canvas()->width();
            if (!ok)
                std::cerr << "  line " << line << ", text " << ink.left() << ".." << ink.right()
                          << " x " << ink.top() << ".." << ink.bottom() << " of "
                          << p->canvas()->width() << " x " << p->canvas()->height() << std::endl;
            return ok;
        };
        const auto check = [&](MultiLayer *of, const QByteArray &when) {
            for (double value : y)
                check232(beside(of, value), "y: label not beside its line, " + when);
        };
        check(ml, "new");
        if (ml) {
            for (const char *preset : { "isij_85mm", "lab_slide_83mm", "journal_2col_175mm" }) {
                ml->applyStylePresetById(QLatin1String(preset));
                check(ml, preset);
            }
            MultiLayer *copy = mw->newGraph(QStringLiteral("BACopy232"));
            copy->copy(mw, ml);
            check(copy, "in a copy");
            copy->applyStylePresetById(QStringLiteral("isij_85mm"));
            check(copy, "in a copy after a preset");

            // dragged (as SelectionMoveResizer does): it stays at the place in the axes
            Legend *mean = labelOf(ml, y[0]);
            if (mean) {
                const QPoint to(20, mean->rect().top() + 25);
                mean->setOrigin(to);
                mean->setAutoCallout(false);
                check232(mean->rect().topLeft() == to, "y: dragged label jumped");
                const double x0 = mean->xValue(), y0 = mean->yValue();
                ml->applyStylePresetById(QStringLiteral("isij_85mm"));
                mean = labelOf(ml, y[0]);
                check232(mean && std::fabs(mean->xValue() - x0) < 1e-6
                                 && std::fabs(mean->yValue() - y0) < 1e-6,
                         "y: a preset moved a label placed by the user");
            }
            Legend *upper = labelOf(ml, y[2]);
            if (upper) { // moved by the keyboard or the align commands with no new place
                const QPoint at = upper->rect().topLeft();
                upper->setAutoCallout(false);
                const QPoint moved = upper->rect().topLeft() - at;
                check232(std::abs(moved.x()) <= 1 && std::abs(moved.y()) <= 1,
                         "y: label jumped when it was released from its line");
            }
        }
    }

    // --- 232u: the type of a 3D axis stays with a new range and new data (R5c lead-1) ---
    // --- 232v: number of ticks and tick lengths stay with new data (R5c lead-2) ---
    {
        Matrix *m = matrix3D232(mw);
        Graph3D *g = surface232(mw, m);
        const auto edit = [&](double v) {
            m->setCell(4, 4, v);
            m->notifyChanges();
            QApplication::processEvents();
            Qwt3D::Axis &z = g->sp->coordinates()->axes[Qwt3D::Z1];
            z.recalculateTics();
            return z.majors();
        };
        const int majors = edit(11.0);
        for (double v : { 13.0, 17.0, 21.0, 29.0, 37.0, 61.0, 99.0 })
            edit(v);
        check232(edit(11.0) == majors, "v: the ticks of a 3D axis multiply when the data change");

        g->updateTickLength(2, 0.3 * (g->xStop() - g->xStart()), 0.0);
        edit(12.0);
        check232(std::fabs(g->axisTickLengths().value(4).toDouble() - 0.3 * (g->xStop() - g->xStart())) < 1e-9
                         && std::fabs(g->axisTickLengths().value(5).toDouble()) < 1e-9,
                 "v: a cell edit resets the tick lengths");
        check232(std::fabs(g->axisTickLengths().value(0).toDouble() - 0.1 * (g->yStop() - g->yStart())) < 1e-9,
                 "v: the other tick lengths changed");

        const auto isLog = [&]() { // minor ticks at the logarithms of 2 .. 9
            Qwt3D::Axis &z = g->sp->coordinates()->axes[Qwt3D::Z1];
            z.recalculateTics();
            const Qwt3D::TripleField &p = z.minorPositions();
            double least = 1e300, most = 0.0;
            for (size_t i = 1; i < p.size(); ++i) {
                const double d = std::fabs(p[i].z - p[i - 1].z);
                least = std::min(least, d);
                most = std::max(most, d);
            }
            return p.size() > 3 && most > 2.5 * least;
        };
        const auto picture = [g]() {
            QTemporaryDir dir;
            const QString png = dir.filePath(QStringLiteral("type.png"));
            g->exportImageChecked(png, 100, false, nullptr, 96);
            return QImage(png);
        };
        const QImage linear = picture();
        check232(!isLog(), "u: linear axis");
        g->setScaleTypes({ QStringLiteral("0"), QStringLiteral("0"), QStringLiteral("1") });
        check232(isLog(), "u: the type is not set");
        const QImage powers = picture();
        check232(!linear.isNull() && linear.size() == powers.size() && linear != powers,
                 "u: the exported numbers are not those of the type");
        g->updateScales(0.0, 4.0, 0.0, 4.0, 0.0, 3.0);
        check232(isLog(), "u: a new range resets the type of the axis");
        edit(3.0);
        check232(isLog() && g->scaleLimits().value(14) == QLatin1String("1"),
                 "u: a cell edit resets the type of the axis");
        g->askOnCloseEvent(false);
        g->close();
    }

    // --- 232w: projection and smooth lines survive a duplicate and the project (R5c lead-2) ---
    // --- 232x: the preference "Autoscaling" applies to new 3D graphs (R5c lead-2) ---
    {
        Graph3D *ortho = surface232(mw, matrix3D232(mw));
        Graph3D *perspective = surface232(mw, matrix3D232(mw));
        ortho->setOrtho(true);
        perspective->setOrtho(false);
        ortho->setSmoothMesh(false);
        auto *copy = qobject_cast<Graph3D *>(mw->clone(ortho));
        check232(copy && copy->isOrthogonal() && !copy->sp->smoothDataMesh(), "w: duplicate");
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("look.sciprj"));
        mw->writeProjectFile(mw->projectFolder(), path);
        ApplicationWindow *back = mw->openProject(path);
        check232(back != nullptr, "w: the project does not open");
        if (back) {
            QApplication::processEvents();
            for (const char *order : { "opened", "activated" }) {
                Graph3D *o = graph3D232(back, ortho->name()), *p = graph3D232(back, perspective->name());
                check232(o && p && o->isOrthogonal() && !p->isOrthogonal(),
                         QByteArray("w: the projections change when the windows are ") + order);
                check232(o && p && !o->sp->smoothDataMesh() && p->sp->smoothDataMesh(), "w: smooth lines");
                for (Graph3D *w : { p, o, p }) {
                    if (w)
                        back->activateSubWindow(w);
                    QApplication::processEvents();
                }
            }
            Graph3D *o = graph3D232(back, ortho->name()), *p = graph3D232(back, perspective->name());
            if (o && p) { // the first updates the buttons, not the active graph
                back->activateSubWindow(p);
                back->customToolBars(p);
                o->updatePoints(9.0, true);
                check232(o->isOrthogonal() && !p->isOrthogonal(),
                         "w: editing one 3D graph changes the projection of the active one");
            }
            back->savedProject();
            back->setOleEmbeddedMode(true);
            delete back;
        }

        const bool before = mw->autoscale3DPlots;
        mw->autoscale3DPlots = false;
        Matrix *m = matrix3D232(mw);
        Graph3D *fixed = surface232(mw, m);
        const double zoom = fixed->zoom();
        fixed->updateZoom(0.5 * zoom);
        m->setCell(4, 4, 12.0);
        m->notifyChanges();
        QApplication::processEvents();
        check232(std::fabs(fixed->zoom() - 0.5 * zoom) < 1e-6 && fixed->zStop() == 12.0,
                 "x: a graph made with autoscaling off is scaled by a cell edit");
        mw->autoscale3DPlots = before;
        for (Graph3D *w : { ortho, perspective, copy, fixed }) {
            if (w) {
                w->askOnCloseEvent(false);
                w->close();
            }
        }
    }

    // --- 232z: the text of a significance bracket stands above it, centred (R5-figures-3) ---
    {
        const int N = 12;
        Table *t = mw->newTable(QStringLiteral("Paired232"), N, 2);
        for (int r = 0; r < N; ++r) {
            const double a = 100.0 + 15.0 * std::sin(1.3 * r);
            t->setCell(r, 0, a);
            t->setCell(r, 1, a + 12.0 + 6.0 * std::sin(2.9 * r));
        }
        MultiLayer *ml = GraphStatsAndSurfaceFit::plotPairedComparison(mw, t, t->colName(0),
                                                                       t->colName(1));
        check232(ml && ml->activeGraph(), "z: no paired plot");
        for (const char *preset : { "", "isij_85mm", "lab_slide_83mm" }) {
            if (!ml || !ml->activeGraph())
                break;
            if (*preset)
                ml->applyStylePresetById(QLatin1String(preset));
            Graph *g = ml->activeGraph();
            Plot *p = g->plotWidget();
            double bar = -1e300;
            for (int id : g->lineMarkerKeys())
                bar = std::max(bar, g->arrow(id)->startPointCoord().y());
            const double barPx = p->canvasMap(QwtPlot::yLeft).xTransform(bar);
            const double midPx = p->canvasMap(QwtPlot::xBottom).xTransform(1.5);
            QRect ink;
            for (int id : g->textMarkerKeys()) {
                if (g->textMarker(id) != g->legend())
                    ink = g->textMarker(id)->filledRect();
            }
            const QByteArray when = QByteArray(*preset ? preset : "new");
            check232(!ink.isEmpty() && ink.top() >= 0 && ink.left() >= 0
                             && ink.right() <= p->canvas()->width(),
                     "z: text outside the frame, " + when);
            check232(ink.bottom() <= barPx && ink.bottom() > barPx - ink.height()
                             && std::fabs(ink.center().x() - midPx) < 0.1 * ink.width(),
                     "z: text not above its bracket, " + when);
            const QRect legend = g->legend()->filledRect();
            check232(!legend.intersects(ink) && !(legend.top() < barPx && legend.bottom() > barPx),
                     "z: legend on the bracket or its text, " + when);
        }
    }

    // --- 232aa: t tests without variation have no invented t = 1e6 (R6-numbers-9) ---
    {
        Table *t = mw->newTable(QStringLiteral("Const232"), 6, 4);
        for (int r = 0; r < 6; ++r) {
            t->setCell(r, 0, 5.1); // the mean of six 5.1 is not 5.1: an SD of 1e-15 was left
            t->setCell(r, 1, 5.3);
            t->setCell(r, 2, 0.1 * r + 0.3); // paired with column 3: 0.1 apart up to rounding
            t->setCell(r, 3, 0.1 * r + 0.2);
        }
        using GS = GraphStatsAndSurfaceFit;
        const struct
        {
            GS::TTestMode mode;
            int col1, col2;
            const char *name;
        } cases[] = { { GS::TTestOneSample, 0, -1, "one sample" },
                      { GS::TTestTwoSample, 0, 1, "two samples" },
                      { GS::TTestPaired, 2, 3, "paired" } };
        for (const auto &c : cases) {
            const QByteArray what = c.name;
            const QString name2 = c.col2 < 0 ? QString() : t->colName(c.col2);
            const auto res = GS::runTTest(mw, t, t->colName(c.col1), name2, c.mode, 5.0);
            check232(std::isinf(res.tStudent) && res.pStudent == 0.0,
                     "aa: t not infinite or p not 0, " + what);
            bool invented = false, note = false;
            if (Table *rep = res.resultTable) {
                for (int r = 0; r < rep->numRows(); ++r) {
                    for (int col = 1; col < rep->numCols(); ++col) {
                        Column *cc = rep->column(col);
                        if (cc->columnMode() == SciDAVis::ColumnMode::Numeric && !cc->isInvalid(r)
                            && std::fabs(cc->valueAt(r)) > 1e5)
                            invented = true;
                    }
                    note = note
                            || rep->column(0)->textAt(r)
                                    == QObject::tr("Note: an empty statistic is infinite (no "
                                                   "variation within the groups).");
                }
            }
            check232(res.resultTable && !invented && note, "aa: made-up t or no note, " + what);
            const auto up = GS::runTTest(mw, t, t->colName(c.col1), name2, c.mode, 5.0,
                                         GS::TailUpper, 0.05, false);
            const auto low = GS::runTTest(mw, t, t->colName(c.col1), name2, c.mode, 5.0,
                                          GS::TailLower, 0.05, false);
            check232(up.pStudent == (up.meanDiff > 0 ? 0.0 : 1.0)
                             && low.pStudent == 1.0 - up.pStudent,
                     "aa: one-sided p, " + what);
        }
    }

    // --- 232ab: the pairs of a paired plot are separate lines of one curve (R6-bigdata-10) ---
    {
        Table *t = mw->newTable(QStringLiteral("Pairs232"), 3, 2);
        for (int r = 0; r < 3; ++r) {
            t->setCell(r, 0, 100.0 * r);
            t->setCell(r, 1, 100.0 * r + 10.0);
        }
        MultiLayer *ml = GraphStatsAndSurfaceFit::plotPairedComparison(mw, t, t->colName(0),
                                                                       t->colName(1));
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check232(g && g->lineMarkerKeys().size() == 3, "ab: a line object per pair");
        const auto isDrawn = [](Graph *graph, double x, double y) {
            graph->replot();
            Plot *p = graph->plotWidget();
            const QImage img = p->canvas()->grab().toImage();
            const double dpr = img.devicePixelRatio();
            const int px = qRound(dpr * p->canvasMap(QwtPlot::xBottom).xTransform(x));
            const int py = qRound(dpr * p->canvasMap(QwtPlot::yLeft).xTransform(y));
            for (int d = -2; d <= 2; ++d) {
                if (img.valid(px, py + d) && qAlpha(img.pixel(px, py + d)) > 0
                    && qGray(img.pixel(px, py + d)) < 235)
                    return true;
            }
            return false;
        };
        if (g) {
            for (int r = 0; r < 3; ++r)
                check232(isDrawn(g, 1.5, 100.0 * r + 5.0), "ab: the line of a pair is missing");
            // a line from the end of one pair to the start of the next one crosses here
            check232(!isDrawn(g, 1.5, 55.0) && !isDrawn(g, 1.5, 155.0),
                     "ab: the pairs are joined to one line");
        }
    }

    // --- 232ac: a text cell that is no number is no 0, and a histogram, a box and a pie read the
    // numbers of a text column (R7-regrcalc-1, siblings) ---
    {
        const QStringList cells = { "3,125", "2,000.5", "n/a", "2,500", "", "2,750" };
        Table *t = mw->newTable(QStringLiteral("Text232"), cells.size(), 2);
        for (int c = 0; c < 2; ++c)
            t->column(c)->setColumnMode(SciDAVis::ColumnMode::Text);
        for (int r = 0; r < cells.size(); ++r) {
            t->column(0)->setTextAt(r, cells[r]);
            t->column(1)->setTextAt(r, QStringLiteral("word"));
        }
        check232(t->cell(0, 0) == 3125.0 && t->cell(1, 0) == 2000.5 && std::isnan(t->cell(2, 0)),
                 "ac: value of a text cell");
        const QStringList both = { t->colName(0), t->colName(1) };
        for (int type : { int(Graph::Histogram), int(Graph::Box), int(Graph::Pie) }) {
            const QByteArray what = "ac: plot type " + QByteArray::number(type);
            MultiLayer *ml = mw->multilayerPlot(t, both, type, 0, t->numRows() - 1);
            Graph *g = ml ? ml->activeGraph() : nullptr;
            check232(g && g->curves() >= 1, what + " not drawn");
            if (!g || g->curves() < 1)
                continue;
            if (type == Graph::Histogram)
                check232(g->curves() == 1, what + ": a curve for a column of words");
            const auto *c = dynamic_cast<QwtPlotCurve *>(g->plotItem(0));
            double sum = 0.0;
            for (int i = 0; c && i < c->dataSize(); ++i)
                sum += type == Graph::Histogram ? c->y(i) : 1.0;
            check232(sum == 4.0, what + ": not the four numbers");
        }
    }

    // --- 232ad: a dropped VASP file gives what the import gives: both spins, energies relative to
    // E_F, no cut at an exponent without E (R8-clipdrop-5) ---
    {
        QTemporaryDir dir;
        const QByteArray head = "  1  1  1  2\n 0.1 0.2E-9 0.2E-9 0.2E-9 0.5E-15\n 1.0E-4\n CAR\n Fe\n";
        const auto drop = [&](const QString &name, const QByteArray &body) {
            QFile f(dir.filePath(name));
            f.open(QIODevice::WriteOnly);
            f.write(head + body);
            f.close();
            const QList<MyWidget *> before = mw->windowsList();
            QMimeData mime;
            mime.setUrls({ QUrl::fromLocalFile(f.fileName()) });
            QDragEnterEvent enter(QPoint(50, 50), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(mw, &enter);
            QDropEvent e(QPointF(50, 50), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(mw, &e);
            QList<MyWidget *> added;
            for (MyWidget *w : mw->windowsList()) {
                if (!before.contains(w))
                    added << w;
            }
            return added;
        };
        const auto plotted = [](const QList<MyWidget *> &windows, Table **source, Table **data) {
            Graph *g = nullptr;
            *source = *data = nullptr;
            for (MyWidget *w : windows) {
                if (auto *ml = qobject_cast<MultiLayer *>(w))
                    g = ml->activeGraph();
                else if (auto *t = qobject_cast<Table *>(w))
                    (t->name().startsWith(QLatin1String("Vasp")) ? *data : *source) = t;
            }
            return g;
        };
        Table *source = nullptr, *data = nullptr;
        Graph *g = plotted(drop(QStringLiteral("DOSCAR.exp"),
                                "  3.0  -1.0  5  0.5  1.0\n -1.0 1.0 5.0 0.1 0.1\n 0.0 2.0 4.0 0.1 0.1\n"
                                " 1.0 0.1234-102 3.0 0.1 0.1\n 2.0 4.0 2.0 0.1 0.1\n 3.0 5.0 1.0 0.1 0.1\n"),
                           &source, &data);
        check232(source && source->numRows() == 5 && source->colIndex("DOS_down") == 2
                         && source->cell(2, 1) == 0.1234e-102,
                 "ad: the dropped DOSCAR is cut or has no spin down");
        check232(g && g->curves() == 2, "ad: not both spins of a dropped DOSCAR are drawn");
        check232(data && data->cell(0, 0) == -1.5 && data->cell(4, 2) == -1.0, "ad: E - E_F of a dropped DOSCAR");

        // the highest occupied level is -0.5 eV
        g = plotted(drop(QStringLiteral("run1_EIGENVAL"),
                         "  2  2  2\n\n 0.0 0.0 0.0 0.5\n 1 -1.0 -0.5 1.0 1.0\n 2 1.0 1.5 0.0 0.0\n\n"
                         " 0.5 0.0 0.0 0.5\n 1 -1.1 -0.6 1.0 1.0\n 2 1.2 1.7 0.0 0.0\n"),
                    &source, &data);
        check232(g && g->curves() == 4, "ad: not both spins of a dropped EIGENVAL are drawn");
        check232(data && std::fabs(data->cell(0, 1) + 0.5) < 1e-9 && std::fabs(data->cell(1, 4) - 2.2) < 1e-9,
                 "ad: E - E_F of a dropped EIGENVAL");

        // a file that only has the name is read as text
        check232(plotted(drop(QStringLiteral("DOSCAR.notes"), "a b\n1 2\n"), &source, &data) == nullptr && !data,
                 "ad: a text file was drawn as a DOS");
    }


    // --- 232ae: the 3D dialog shows and changes the opacity of the graph (R9-threed-1) ---
    // --- 232af: OK on its Colors page keeps the colour map (R9-threed-2) ---
    // --- 232ag: Cancel takes back what the dialog changed at once (R9-threed-7) ---
    {
        Graph3D *g = surface232(mw, matrix3D232(mw));
        const QString map = QStringLiteral("preset:viridis:rev");
        g->setDataColorMap(map);
        g->changeTransparency(0.29);
        const auto page = [](Plot3DDialog *d, const QString &tab) -> QWidget * {
            auto *tabs = d->findChild<QTabWidget *>();
            for (int i = 0; tabs && i < tabs->count(); ++i) {
                if (tabs->tabText(i) == Plot3DDialog::tr(tab.toUtf8())) {
                    tabs->setCurrentIndex(i);
                    return tabs->widget(i);
                }
            }
            return nullptr;
        };
        const auto opacity = [&](Plot3DDialog *d) {
            QWidget *w = page(d, QStringLiteral("&Colors"));
            return w ? w->findChild<QSpinBox *>() : nullptr;
        };
        const auto press = [](Plot3DDialog *d, const char *text) {
            for (QPushButton *b : d->findChildren<QPushButton *>()) {
                if (b->text() == Plot3DDialog::tr(text)) {
                    b->click();
                    return;
                }
            }
            check232(false, "ae: no such button in the 3D dialog");
        };

        in3DDialog232(mw, g, [&](Plot3DDialog *d) {
            QSpinBox *box = opacity(d);
            check232(box && box->value() == 29, "ae: the box does not show the opacity of the graph");
            for (QSpinBox *b : d->findChildren<QSpinBox *>())
                check232(mw->appLanguage != QLatin1String("ja")
                                 || !b->specialValueText().contains(QLatin1String("data")),
                         "ae: English text in the Resolution box");
            press(d, "&Apply");
            check232(g->transparency() == 0.29 && g->colorMap() == map,
                     "af: Apply without a change changes the opacity or the colour map");
            if (box)
                box->setValue(80);
            check232(g->transparency() == 0.8, "ae: the box does not change the opacity");
            press(d, "&OK");
        });
        check232(g->transparency() == 0.8 && g->colorMap() == map, "ae: opacity or colour map after OK");

        in3DDialog232(mw, g, [&](Plot3DDialog *d) {
            page(d, QStringLiteral("&Colors"));
            check232(pickColor232([d]() { d->pickFromColor(); }, Qt::green), "af: no colour dialog");
            check232(g->colorMap() == map, "af: a colour is applied before OK");
            page(d, QStringLiteral("&General")); // the page left with a change is applied as well
            press(d, "&OK");
        });
        check232(g->colorMap().isEmpty() && g->minDataColor() == QColor(Qt::green),
                 "af: a new Max colour does not replace the colour map");

        const auto state = [g]() {
            return QStringList{ g->colorMap(), g->minDataColor().name(), g->maxDataColor().name(),
                                QString::number(g->transparency()), QString::number(g->isLegendOn()),
                                QString::number(g->isOrthogonal()), QString::number(g->meshLineWidth()),
                                QString::number(g->resolution()), QString::number(g->labelsDistance()),
                                QString::number(g->zoom(), 'g', 15), QString::number(g->xScale(), 'g', 15),
                                QString::number(g->yScale(), 'g', 15), QString::number(g->zScale(), 'g', 15) };
        };
        const auto edit = [&](Plot3DDialog *d, double zoom) {
            opacity(d)->setValue(50);
            QWidget *w = page(d, QStringLiteral("&General"));
            for (QCheckBox *b : w->findChildren<QCheckBox *>())
                b->toggle();
            const QList<QSpinBox *> ints = w->findChildren<QSpinBox *>();
            check232(ints.size() == 3, "ag: boxes of the General page");
            for (QSpinBox *b : ints)
                b->setValue(b->value() + 2);
            for (QDoubleSpinBox *b : w->findChildren<QDoubleSpinBox *>())
                b->setValue(zoom);
        };
        g->updateZoom(1.234567891);
        for (const QString &colours : { QString(), map }) {
            if (!colours.isEmpty())
                g->setDataColorMap(colours);
            const QStringList before = state();
            QStringList applied;
            in3DDialog232(mw, g, [&](Plot3DDialog *d) {
                edit(d, 150.0);
                g->setDataColorMap(QStringLiteral("preset:plasma")); // as the button "Color Map" does
                check232(state() != before, "ag: the dialog changes nothing");
                press(d, "&Cancel");
            });
            check232(state() == before, "ag: Cancel keeps the changes");
            in3DDialog232(mw, g, [&](Plot3DDialog *d) {
                edit(d, 150.0);
                press(d, "&Apply");
                applied = state();
                edit(d, 80.0);
                check232(state() != applied, "ag: the dialog changes nothing after Apply");
                d->reject(); // Escape
            });
            check232(applied != before && state() == applied, "ag: Escape after Apply");
        }
        g->askOnCloseEvent(false);
        g->close();
    }

    // --- 232ah: the place of a 3D box moved with the mouse is saved and copied (R9-threed-6) ---
    // --- 232ai: orthogonal 3D graphs of older projects keep the size set by hand (R9-threed-4) ---
    // --- 232aj: the axes of a matrix with descending coordinates go up (R9-threed-3) ---
    {
        Matrix *m = matrix3D232(mw);
        m->setCoordinates(4.0, 0.0, 9.0, 5.0);
        Graph3D *moved = surface232(mw, m), *plain = surface232(mw, matrix3D232(mw));
        check232(moved->xStart() == 0.0 && moved->xStop() == 4.0 && moved->yStart() == 5.0
                         && moved->yStop() == 9.0,
                 "aj: the axes go from the larger to the smaller value");
        const auto mouse = [&](QEvent::Type type, const QPoint &at) {
            QMouseEvent e(type, at, type == QEvent::MouseMove ? Qt::NoButton : Qt::RightButton,
                          type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::RightButton, Qt::NoModifier);
            QApplication::sendEvent(moved->sp, &e);
        };
        mouse(QEvent::MouseButtonPress, QPoint(100, 100));
        mouse(QEvent::MouseMove, QPoint(140, 70));
        mouse(QEvent::MouseButtonRelease, QPoint(140, 70));
        const double dx = moved->sp->xViewportShift(), dy = moved->sp->yViewportShift();
        check232(dx > 0.0 && dy > 0.0, "ah: the right mouse button does not move the box");
        const auto same = [&](Graph3D *g) {
            return g && std::fabs(g->sp->xViewportShift() - dx) < 1e-5
                    && std::fabs(g->sp->yViewportShift() - dy) < 1e-5;
        };
        auto *copy = qobject_cast<Graph3D *>(mw->clone(moved));
        check232(same(copy), "ah: the duplicate is at another place");
        moved->setOrtho(true);
        moved->setRelativeZoom(0.7);
        plain->setOrtho(true);

        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("moved.sciprj"));
        const auto open = [&](const char *what, double zoom) {
            ApplicationWindow *back = mw->openProject(path);
            check232(back != nullptr, QByteArray("ah: the project does not open, ") + what);
            if (!back)
                return;
            Graph3D *g = graph3D232(back, moved->name()), *p = graph3D232(back, plain->name());
            check232(same(g), QByteArray("ah: the box is at another place, ") + what);
            check232(g && std::fabs(g->zoom() - zoom) < 1e-5 && p && std::fabs(p->zoom() - 1.0) < 1e-5,
                     QByteArray("ai: zoom of the orthogonal graph, ") + what);
            back->savedProject();
            back->setOleEmbeddedMode(true);
            delete back;
        };
        mw->writeProjectFile(mw->projectFolder(), path);
        open("new project", 0.7);
        QFile file(path);
        check232(file.open(QIODevice::ReadOnly), "ai: project file");
        QByteArray text = file.readAll();
        file.close();
        check232(text.contains("Orthogonal\t1\t"), "ai: the project does not say how the zoom is meant");
        text.replace("Orthogonal\t1\t1", "Orthogonal\t1"); // as ToriGraph 1.1 wrote it
        check232(file.open(QIODevice::WriteOnly) && file.write(text) == text.size(), "ai: project file");
        file.close();
        open("project of 1.1", 0.98); // 1.4 times larger for the same picture
        for (Graph3D *w : { moved, plain, copy }) {
            if (w) {
                w->askOnCloseEvent(false);
                w->close();
            }
        }
    }

    // --- 232ak: the unit in the name of a temperature column (R11-regr10-1) ---
    {
        Column c(QStringLiteral("T"), SciDAVis::ColumnMode::Numeric);
        const auto unitOf = [&c](const char *name, const char *unit = "") {
            c.setName(QString::fromUtf8(name));
            c.setUnits(QString::fromUtf8(unit));
            return CurveMathTools::temperatureUnitOf(&c);
        };
        for (const char *name : { "Tp (K)", "Tp / K", "T/K", "T [K]", "T (Kelvin)", "T（K）", "T ／ K" })
            check232(unitOf(name) == 0, (QByteArray("ak: kelvin in ") + name).constData());
        for (const char *name : { "Tp (C)", "T / C", "T [C]", "T (°C)", "T (℃)", "T_degC" })
            check232(unitOf(name) == 1, (QByteArray("ak: Celsius in ") + name).constData());
        for (const char *name : { "C", "K", "T_C", "T_K", "T C", "1/K", "1000 / K", "Rate (K/min)", "(1/K)", "T (k)" })
            check232(unitOf(name) == -1, (QByteArray("ak: no unit in ") + name).constData());
        check232(unitOf("Tp (C)", "K") == 0 && unitOf("Tp (K)", "°C") == 1, "ak: the unit goes first");
    }

    // --- 232al: a curve that reads the numbers of text columns (R11-mistakes-2, R11-masks-4) ---
    {
        Table *t = mw->newHiddenTable(5, 3, QStringLiteral("text232"));
        const char *cells[3][5] = { { "10", "20", "30", "40", "50" },
                                    { "1.5", "2.5", "n.d.", "4.5", "" },
                                    { "7", "8", "9", "10", "11" } };
        for (int c = 0; c < 3; ++c) {
            if (c < 2)
                t->column(c)->setColumnMode(SciDAVis::ColumnMode::Text);
            for (int r = 0; r < 5; ++r) {
                if (c < 2)
                    t->column(c)->setTextAt(r, QString::fromLatin1(cells[c][r]));
                else
                    t->column(c)->setValueAt(r, QByteArray(cells[c][r]).toDouble());
            }
        }
        const auto isCategoryAxis = [](Graph *g, int axis) {
            return dynamic_cast<QwtTextScaleDraw *>(g->plotWidget()->axisScaleDraw(axis)) != nullptr;
        };
        const auto isRight = [&](Graph *g, int i, bool horizontal = false) {
            auto *c = g ? dynamic_cast<DataCurve *>(g->curve(i)) : nullptr;
            if (!c || !c->numbersInText() || c->dataSize() != 3)
                return false;
            const double x[] = { 10, 20, 40 }, y[] = { 1.5, 2.5, 4.5 };
            for (int k = 0; k < 3; ++k) {
                if ((horizontal ? c->y(k) : c->x(k)) != x[k] || (horizontal ? c->x(k) : c->y(k)) != y[k])
                    return false;
            }
            return !isCategoryAxis(g, horizontal ? QwtPlot::yLeft : QwtPlot::xBottom);
        };
        MultiLayer *ml = mw->multilayerPlot(t, QStringList(t->colName(1)), Graph::LineSymbols, 0, 4,
                                            t->colName(0), true);
        Graph *g = ml->activeGraph();
        check232(isRight(g, 0), "al: points of the new curve");
        MultiLayer *names = mw->multilayerPlot(t, QStringList(t->colName(2)), Graph::LineSymbols, 0, 4,
                                               t->colName(0));
        const auto *cat = dynamic_cast<DataCurve *>(names->activeGraph()->curve(0));
        check232(cat && !cat->numbersInText() && cat->x(4) == 5.0
                         && isCategoryAxis(names->activeGraph(), QwtPlot::xBottom),
                 "al: text X of a plot stays a category axis");

        g->setCurveType(0, Graph::VerticalBars);
        check232(isRight(g, 0), "al: as bars");
        g->setCurveType(0, Graph::HorizontalBars);
        check232(isRight(g, 0, true), "al: as horizontal bars");
        g->setCurveType(0, Graph::Scatter);
        check232(isRight(g, 0), "al: as points again");
        auto *copy = qobject_cast<MultiLayer *>(mw->clone(ml));
        check232(copy && isRight(copy->activeGraph(), 0), "al: the duplicate");
        t->column(1)->setTextAt(2, QStringLiteral("3.5"));
        t->notifyChanges();
        check232(g->curve(0)->dataSize() == 4 && g->curve(0)->y(2) == 3.5, "al: after an edit");
        t->column(1)->setTextAt(2, QStringLiteral("n.d."));
        t->notifyChanges();
        check232(isRight(g, 0), "al: after a second edit");

        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("text.sciprj"));
        mw->writeProjectFile(mw->projectFolder(), path);
        ApplicationWindow *back = mw->openProject(path);
        check232(back != nullptr, "al: the project does not open");
        if (back) {
            for (MyWidget *w : back->windowsList()) {
                auto *m = qobject_cast<MultiLayer *>(w);
                if (m && m->name() == ml->name())
                    check232(isRight(m->activeGraph(), 0), "al: after opening the project");
                if (m && m->name() == names->name())
                    check232(!dynamic_cast<DataCurve *>(m->activeGraph()->curve(0))->numbersInText(),
                             "al: categories after opening the project");
            }
            back->savedProject();
            back->setOleEmbeddedMode(true);
            delete back;
        }

        MultiLayer *hist = mw->multilayerPlot(t, QStringList(t->colName(0)), Graph::Histogram, 0, 4);
        const auto *h = dynamic_cast<QwtHistogram *>(hist->activeGraph()->curve(0));
        QVector<double> px, py;
        check232(h && ExtraPlotTypes::histogramPdf(h, false, px, py) && !px.isEmpty(),
                 "al: normal curve of a histogram of text");
        for (MyWidget *w : { static_cast<MyWidget *>(ml), static_cast<MyWidget *>(names),
                             static_cast<MyWidget *>(copy), static_cast<MyWidget *>(hist),
                             static_cast<MyWidget *>(t) }) {
            if (w) {
                w->askOnCloseEvent(false);
                w->close();
            }
        }
    }

    if (g232Failures == 0)
        std::cout << "[PASS] Suite 232 passed.\n";
    return g232Failures == 0 ? 0 : 1;
}
