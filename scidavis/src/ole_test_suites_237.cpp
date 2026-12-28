/***************************************************************************
    File                 : ole_test_suites_237.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suites 237, 238, 239 and 242: automatic recalculation of
                           analysis results.
                           237a: every analysis that registers a recalculation link: with the
                                 data unchanged the numbers, curves, texts and report sheet stay
                                 as they were; with changed data they equal a fresh analysis with
                                 the same options; the same after saving and reopening.
                           237b: weights in another worksheet, renamed columns, data moved far
                                 from the old start values.
                           237c: Fit dialog: start values with several peaks; themes with the
                                 older function names.
                           237d: a value written into a formula cell stays (Replace, Delete, Cut,
                                 fill, normalize).
                           237e: how often the graph is drawn in a recalculation; Undo steps of a
                                 fit of several peaks.
                           237f: worksheets a recalculation does not update are marked.
                           237g: a filtered signal stays in its worksheet.
                           237h: Undo and Redo of a graph keep the curves of an analysis whose
                                 data were edited in between.
                           237i: they show the analysis of the data as they are now.
 ***************************************************************************/

#include "ole_test_common.h"

#include "AdvancedSignalProc.h"
#include "ApplicationWindow.h"
#include "FitDialog.h"
#include "FunctionCurve.h"
#include "Graph.h"
#include "InterpolationDialog.h"
#include "Legend.h"
#include "MultiLayer.h"
#include "MultiPeakFit.h"
#include "PolynomFitDialog.h"
#include "PythonAutomationServer.h"
#include "RangeSelectorTool.h"
#include "RecalcEngine.h"
#include "SmoothCurveDialog.h"
#include "SmoothFilter.h"
#include "Table.h"
#include "core/column/Column.h"
#include "future/table/future_Table.h"

#include <QCheckBox>
#include <QComboBox>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QUndoStack>

#include <cmath>
#include <functional>

namespace {
int g237Failures = 0;
int g237Suite = 237;

void check237(bool ok, const QString &what)
{
    if (ok)
        return;
    ++g237Failures;
    std::cerr << "Suite " << g237Suite << " FAIL: " << what.toStdString() << std::endl;
}

void pump237(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

//! A hidden application window in the given language, deleted without questions.
struct Win237
{
    ApplicationWindow *w;
    QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    bool prevQuit = QApplication::quitOnLastWindowClosed();
    explicit Win237(const QString &lang) : w(new ApplicationWindow())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        w->setHeadlessMode(true);
        w->setAttribute(Qt::WA_DontShowOnScreen, true);
        w->applyUserSettings();
        w->switchToLanguage(lang);
        w->fit_scale_errors = true;
        w->generateUniformFitPoints = true;
        w->fitPoints = 100;
        w->resize(1100, 760);
        w->show();
        pump237();
    }
    ~Win237()
    {
        w->savedProject();
        w->setOleEmbeddedMode(true);
        delete w;
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuit);
    }
};

double noise237(int r)
{
    static const double n[] = { 0.3, -0.2, 0.4, -0.1, 0.2, -0.3, 0.1, 0.25, -0.35, 0.05, -0.15 };
    return n[(r * 7 + r / 11) % 11];
}

double gauss237(double x, double h, double c, double w)
{
    return h * std::exp(-0.5 * (x - c) * (x - c) / (w * w));
}

enum Data237 { Decay, Parabola, TwoPeaks, ThreePeaks, Line, Step };

//! Worksheet X, Y, S (Y errors, three of them large) with the given kind of data.
Table *data237(ApplicationWindow *w, const QString &name, Data237 kind)
{
    const int n = 61;
    Table *t = w->newTable(name, n, 3);
    t->setColName(0, "X");
    t->setColName(1, "Y");
    t->setColName(2, "S");
    t->setColPlotDesignation(0, SciDAVis::X);
    QVector<qreal> xs, ys, errors;
    for (int r = 0; r < n; ++r) {
        const double x = 0.25 * r;
        double y = 0.0;
        switch (kind) {
        case Decay: y = 1 + 10 * std::exp(-x / 3.0) + 0.5 * noise237(r); break;
        case Parabola: y = 1 + 2 * x + 0.3 * x * x + noise237(r); break;
        case TwoPeaks: y = 1 + gauss237(x, 8, 4, 0.8) + gauss237(x, 5, 10, 0.7) + 0.1 * noise237(r); break;
        case ThreePeaks:
            y = 1 + gauss237(x, 8, 3, 0.6) + gauss237(x, 6, 7, 0.6) + gauss237(x, 3, 12, 0.6)
                    + 0.1 * noise237(r);
            break;
        case Line: y = 3 + 1.5 * x + noise237(r); break;
        case Step: y = 1 + 9 / (1 + std::exp(-(x - 7) / 0.9)) + 0.1 * noise237(r); break;
        }
        const bool bad = r % 9 == 4;
        xs << x;
        ys << (bad ? y + 0.6 : y);
        errors << (bad ? 5.0 : 0.1 + 0.01 * (r % 4));
    }
    // whole columns: every cell would be an undo step of its own (slow)
    t->column(0)->replaceValues(0, xs);
    t->column(1)->replaceValues(0, ys);
    t->column(2)->replaceValues(0, errors);
    return t;
}

Graph *plot237(ApplicationWindow *w, Table *t)
{
    MultiLayer *ml = w->multilayerPlot(t, QStringList{ t->name() + "_Y" }, Graph::Scatter);
    return ml ? ml->activeGraph() : nullptr;
}

//! Options of one fit made in the Nonlinear Curve Fit dialog.
struct FitOpts237
{
    QString model;
    int peaks = 1; // or the order of a polynomial
    int weight = 0;
    QMap<int, double> start;
    QSet<int> fixed;
    QMap<int, QPair<QString, QString>> bounds;
    QString constraint;
    int algorithm = 0;
    QString from, to;
    int points = 0;
    bool scaleErrors = true;
    bool bands = false;
    bool uniform = true;
    QString weightTable;
};

bool selectModel237(FitDialog &dlg, const QString &model)
{
    if (dlg.jumpToModel(model))
        return true;
    const QList<QListWidget *> lists = dlg.findChildren<QListWidget *>();
    if (lists.size() < 2)
        return false;
    lists.at(0)->setCurrentRow(1);
    const auto hits = lists.at(1)->findItems(model, Qt::MatchExactly);
    if (hits.isEmpty())
        return false;
    lists.at(1)->setCurrentItem(hits.first());
    return true;
}

void fitDialog237(ApplicationWindow *w, Graph *g, Table *t, const FitOpts237 &o)
{
    FitDialog dlg(w);
    dlg.setAttribute(Qt::WA_DontShowOnScreen, true);
    dlg.setGraph(g);
    QList<MyWidget *> tables;
    for (MyWidget *m : w->windowsList())
        if (qobject_cast<Table *>(m))
            tables << m;
    dlg.setSrcTables(new QList<MyWidget *>(tables));
    check237(selectModel237(dlg, o.model), "fit dialog: model " + o.model);
    if (o.peaks > 1)
        dlg.findChild<QSpinBox *>("fitPolynomOrderSpin")->setValue(o.peaks);
    dlg.showFitPage();
    if (!o.from.isEmpty()) {
        QLineEdit *from = dlg.findChild<QLineEdit *>("fitFromEdit");
        QLineEdit *to = dlg.findChild<QLineEdit *>("fitToEdit");
        check237(from && to, "fit dialog: range fields");
        if (from && to) {
            from->setText(o.from);
            to->setText(o.to);
        }
    }
    auto *par = dlg.findChild<QTableWidget *>("fitParamsTable");
    for (auto it = o.start.begin(); it != o.start.end(); ++it)
        par->item(it.key(), 1)->setText(QString::number(it.value()));
    for (int i : o.fixed)
        qobject_cast<QCheckBox *>(par->cellWidget(i, 2))->setChecked(true);
    for (auto it = o.bounds.begin(); it != o.bounds.end(); ++it) {
        par->item(it.key(), 3)->setText(it.value().first);
        par->item(it.key(), 4)->setText(it.value().second);
    }
    dlg.findChild<QComboBox *>("fitYErrorSourceBox")->setCurrentIndex(o.weight);
    if (o.weight >= 3 && o.weight != 5) {
        dlg.findChild<QComboBox *>("fitErrorTableBox")
                ->setCurrentText(o.weightTable.isEmpty() ? t->name() : o.weightTable);
        pump237(5);
        dlg.findChild<QComboBox *>("fitErrorColBox")->setCurrentText("S");
    }
    auto *alg = dlg.findChild<QComboBox *>("fitAlgorithmBox");
    auto *con = dlg.findChild<QLineEdit *>("fitLinearConstraintsEdit");
    check237(alg && con, "fit dialog: algorithm and constraint fields");
    if (alg && con) {
        alg->setCurrentIndex(o.algorithm);
        con->setText(o.constraint);
    }
    if (o.points > 0)
        dlg.findChild<QSpinBox *>("fitCurvePointsSpin")->setValue(o.points);
    dlg.findChild<QCheckBox *>("fitScaleErrorsCheck")->setChecked(o.scaleErrors);
    if (!o.uniform)
        dlg.findChild<QAbstractButton *>("fitSameXRadio")->setChecked(true);
    dlg.findChild<QCheckBox *>("fitConfBandCheck")->setChecked(o.bands);
    dlg.findChild<QCheckBox *>("fitPredBandCheck")->setChecked(o.bands);
    dlg.findChild<QPushButton *>("fitConvergeButton")->click();
    dlg.close();
    pump237();
}

struct Result237
{
    QStringList curveTitles;
    QVector<QVector<double>> curves;
    QStringList pens;
    QStringList texts;
    QString legend;
    QStringList sheet;
};

QStringList numbers237(const QString &s)
{
    static const QRegularExpression rx("[-+]?\\d+(?:\\.\\d+)?(?:[eE][-+]?\\d+)?");
    QStringList out;
    auto it = rx.globalMatch(s);
    while (it.hasNext())
        out << it.next().captured();
    return out;
}

//! link: the link of a worksheet without a graph (g is null)
Result237 result237(ApplicationWindow *w, Graph *g, const QString &tableName, int link = -1)
{
    Result237 r;
    for (int i = 0; g && i < g->curves(); ++i) {
        QwtPlotCurve *c = g->curve(i);
        // a curve drawn from a hidden worksheet is named after that worksheet
        r.curveTitles << (dynamic_cast<FunctionCurve *>(c)
                                  ? c->title().text().replace(tableName, "@")
                                  : QString("data"));
        QVector<double> v;
        for (int k = 0; k < c->dataSize(); ++k)
            v << c->x(k) << c->y(k);
        r.curves << v;
        r.pens << c->pen().color().name() + QString::number(c->pen().style());
    }
    for (int k : g ? g->textMarkerKeys() : QVector<int>()) {
        Legend *m = g->textMarker(k);
        if (m == g->legend())
            r.legend = m->text().replace(tableName, "@");
        else
            r.texts << m->text().replace(tableName, "@");
    }
    RecalcManager *rm = RecalcManager::instance(w);
    QList<Table *> sheets;
    for (int id : g ? rm->linkIds(g) : QVector<int>{ link })
        sheets << rm->linkResultTable(id);
    // the hidden worksheet of a derivative, which is drawn on a graph of its own
    static const QRegularExpression plotTable("plotTable=\"([^\"]+)\"");
    const auto match = plotTable.match(g ? rm->saveLinksXmlForGraph(g) : QString());
    if (match.hasMatch())
        sheets << w->table(match.captured(1));
    for (Table *s : sheets) {
        for (int row = 0; s && row < s->numRows(); ++row)
            for (int c = 0; c < s->numCols(); ++c) {
                Column *col = s->column(c);
                if (col->isInvalid(row))
                    r.sheet << "-";
                else if (col->columnMode() == SciDAVis::ColumnMode::Text)
                    r.sheet << col->textAt(row).replace(tableName, "@");
                else if (col->columnMode() == SciDAVis::ColumnMode::DateTime)
                    r.sheet << QString::number(col->dateTimeAt(row).toMSecsSinceEpoch());
                else
                    r.sheet << QString::number(col->valueAt(row), 'g', 15);
            }
    }
    return r;
}

bool same237(const QStringList &a, const QStringList &b, double tol)
{
    if (a.size() != b.size())
        return false;
    for (int i = 0; i < a.size(); ++i) {
        bool okA = false, okB = false;
        const double x = a[i].toDouble(&okA), y = b[i].toDouble(&okB);
        if (okA != okB || (!okA && a[i] != b[i]))
            return false;
        if (okA && std::fabs(x - y) > tol * std::max({ std::fabs(x), std::fabs(y), 1e-3 }))
            return false;
    }
    return true;
}

//! a and b agree: titles and texts, and every number within the relative tolerance tol.
QString diff237(const Result237 &a, const Result237 &b, double tol)
{
    if (a.curveTitles != b.curveTitles)
        return "curves [" + a.curveTitles.join(", ") + "] / [" + b.curveTitles.join(", ") + "]";
    if (a.pens != b.pens)
        return "pens [" + a.pens.join(", ") + "] / [" + b.pens.join(", ") + "]";
    for (int i = 0; i < a.curves.size(); ++i) {
        if (a.curves[i].size() != b.curves[i].size())
            return QString("curve %1: %2 / %3 points").arg(a.curveTitles[i])
                    .arg(a.curves[i].size() / 2).arg(b.curves[i].size() / 2);
        double scale = 1e-9;
        for (double v : a.curves[i])
            scale = std::max(scale, std::fabs(v));
        for (int k = 0; k < a.curves[i].size(); ++k)
            if (std::fabs(a.curves[i][k] - b.curves[i][k]) > 10 * tol * scale)
                return QString("curve %1: value %2 is %3 / %4").arg(a.curveTitles[i]).arg(k)
                        .arg(a.curves[i][k]).arg(b.curves[i][k]);
    }
    static const QRegularExpression counter("\\d+$", QRegularExpression::MultilineOption);
    QString la = a.legend, lb = b.legend; // hidden result worksheets are numbered through
    if (tol > 1e-6) {
        la.remove(counter);
        lb.remove(counter);
    }
    if (la != lb)
        return "legend [" + a.legend + "] / [" + b.legend + "]";
    if (!same237(a.sheet, b.sheet, tol))
        return "sheet [" + a.sheet.join("; ") + "] / [" + b.sheet.join("; ") + "]";
    const QStringList ta = a.texts, tb = b.texts;
    if (ta.size() != tb.size())
        return QString("%1 / %2 texts").arg(ta.size()).arg(tb.size());
    for (int i = 0; i < ta.size(); ++i)
        // the formula line is left out when it is too long for the graph
        if (!same237(numbers237(ta[i].mid(ta[i].indexOf("\nR"))),
                     numbers237(tb[i].mid(tb[i].indexOf("\nR"))), std::max(tol, 2e-3)))
            return "text [" + ta[i] + "] / [" + tb[i] + "]";
    return QString();
}

using Run237 = std::function<void(ApplicationWindow *, Graph *, Table *)>;
struct Case237
{
    QString name;
    Data237 data;
    Run237 run;
    double freshTol = 1e-4; // a fresh fit starts elsewhere: equal within the convergence only
    bool worksheet = false; // run without a graph
    std::function<void(Table *)> prepare; // changes the data before the analysis
};

Run237 fit237(const FitOpts237 &o)
{
    return [o](ApplicationWindow *w, Graph *g, Table *t) { fitDialog237(w, g, t, o); };
}

Run237 menu237(const char *command)
{
    return [command](ApplicationWindow *w, Graph *g, Table *t) {
        w->analyzeCurve(g, command, t->name() + "_Y");
    };
}

Run237 withSelector237(const Run237 &run)
{
    return [run](ApplicationWindow *w, Graph *g, Table *t) {
        g->enableRangeSelectors();
        if (auto *rs = g->findChild<RangeSelectorTool *>())
            rs->selectCurvePoint(g->curve(0), 24);
        run(w, g, t);
        delete g->findChild<RangeSelectorTool *>();
    };
}

template<class Dialog>
Run237 dialog237(const QVariantMap &settings)
{
    return [settings](ApplicationWindow *w, Graph *g, Table *) {
        Dialog dlg(w, g, nullptr, w);
        dlg.applySettings(settings);
        dlg.accept();
    };
}

Run237 smooth237(const QVariantMap &settings)
{
    return [settings](ApplicationWindow *w, Graph *g, Table *) {
        SmoothCurveDialog dlg(settings.value("method").toInt(), w);
        dlg.setGraph(g);
        dlg.applySettings(settings);
        dlg.accept();
    };
}

QVector<Case237> cases237()
{
    QVector<Case237> c;
    auto fit = [&](const QString &name, Data237 d, const std::function<void(FitOpts237 &)> &set) {
        FitOpts237 o;
        set(o);
        c.append({ name, d, fit237(o) });
    };
    using O = FitOpts237 &;
    fit("WeightCol", Parabola, [](O o) { o.model = "Parabola"; o.weight = 3; });
    fit("ExpWeight", Decay, [](O o) { o.model = "ExpDecay1"; o.weight = 3; o.scaleErrors = false; });
    fit("ExpFixed", Decay, [](O o) { o.model = "ExpDecay1"; o.start = { { 1, 2.5 } }; o.fixed = { 1 }; });
    fit("ExpBound", Decay, [](O o) { o.model = "ExpDec1"; o.bounds = { { 1, { "", "2.5" } } }; });
    fit("ExpBox", Decay, [](O o) { o.model = "ExpDec1"; o.bounds = { { 1, { "3.4", "9" } } }; });
    fit("Direct", Decay, [](O o) { o.model = "ExpDec1"; o.weight = 4; });
    fit("Constraint", Decay, [](O o) { o.model = "ExpDec1"; o.constraint = "y0=0.1*A"; });
    fit("Simplex", Decay, [](O o) { o.model = "ExpDec1"; o.algorithm = 2; });
    fit("Points", Decay, [](O o) { o.model = "ExpDec1"; o.points = 12; });
    fit("SameX", Decay, [](O o) { o.model = "ExpDec1"; o.uniform = false; });
    fit("Range", Decay, [](O o) { o.model = "ExpDec1"; o.from = "2"; o.to = "11"; o.weight = 2; });
    fit("Boltz", Step, [](O o) { o.model = "Boltzmann"; o.weight = 2; });
    fit("GaussAmp", TwoPeaks, [](O o) { o.model = "GaussAmp"; o.from = "1"; o.to = "7"; });
    fit("PolyWeight", Parabola, [](O o) { o.model = "Polynomial"; o.peaks = 2; o.weight = 3; o.bands = true; });
    fit("PolyFixed", Parabola, [](O o) {
        o.model = "Polynomial"; o.peaks = 2; o.start = { { 0, 2.0 } }; o.fixed = { 0 };
    });
    fit("Peaks2", TwoPeaks, [](O o) {
        o.model = "Gauss"; o.peaks = 2; o.weight = 3;
        o.start = { { 0, 10 }, { 1, 4 }, { 2, 1.5 }, { 3, 6 }, { 4, 10 }, { 5, 1.5 }, { 6, 1 } };
    });
    fit("Chosen", ThreePeaks, [](O o) { // the first and the smallest peak, not the two highest
        o.model = "Gauss"; o.peaks = 2;
        o.start = { { 0, 4 }, { 1, 12 }, { 2, 1.2 }, { 3, 12 }, { 4, 3 }, { 5, 1.2 }, { 6, 1 } };
        o.bounds = { { 1, { "11", "13" } } };
    });
    for (const char *cmd : { "fitLinear", "fitApparentLinear" })
        c.append({ cmd, Line, menu237(cmd) });
    c.append({ "fitSigmoidal", Step, menu237("fitSigmoidal") });
    c.append({ "fitGauss", TwoPeaks, menu237("fitGauss") });
    c.append({ "fitLorentz", TwoPeaks, menu237("fitLorentz") });
    c.append({ "SelLinear", Parabola, withSelector237(menu237("fitLinear")) });
    c.append({ "SelGauss", TwoPeaks, withSelector237(menu237("fitGauss")) });
    c.append({ "differentiate", Parabola, menu237("differentiate") });
    c.append({ "SelDiff", Parabola, withSelector237(menu237("differentiate")) });
    c.append({ "AutoPeaks", TwoPeaks, [](ApplicationWindow *w, Graph *g, Table *) {
                  w->d_workspace.setActiveSubWindow(g->multiLayerParent());
                  w->runAutoPeakFit(int(MultiPeakFit::PseudoVoigt));
              } });
    c.append({ "LinearDlg", Line,
               dialog237<LinearFitXDialog>({ { "apparent", false }, { "twoPoints", false } }) });
    c.append({ "IntegDlg", Parabola,
               dialog237<IntegrationXDialog>({ { "method", 1 }, { "showSummary", true } }) });
    c.append({ "IntegPlot", Parabola,
               dialog237<IntegrationXDialog>({ { "showSummary", true }, { "plotResult", true } }) });
    c.append({ "DiffDlg", Parabola, dialog237<DifferentiationXDialog>({}) });
    c.append({ "PolyDlg", Parabola, [](ApplicationWindow *w, Graph *g, Table *) {
                  PolynomFitDialog dlg(w);
                  dlg.setGraph(g);
                  dlg.applySettings({ { "order", 3 }, { "showFormula", true } });
                  dlg.accept();
              } });
    c.append({ "InterpDlg", TwoPeaks, [](ApplicationWindow *w, Graph *g, Table *) {
                  InterpolationDialog dlg(w);
                  dlg.setGraph(g);
                  dlg.applySettings({ { "method", 1 }, { "points", 57 } });
                  dlg.accept();
              } });
    const int sg = int(SmoothFilter::SavitzkyGolay);
    c.append({ "SG34", TwoPeaks,
               smooth237({ { "method", sg }, { "leftPoints", 3 }, { "rightPoints", 4 }, { "polyOrder", 2 } }) });
    c.append({ "SG03", TwoPeaks,
               smooth237({ { "method", sg }, { "leftPoints", 0 }, { "rightPoints", 3 }, { "polyOrder", 1 } }) });
    c.append({ "SGfull", TwoPeaks,
               smooth237({ { "method", sg }, { "leftPoints", 1 }, { "rightPoints", 1 }, { "polyOrder", 2 } }) });
    c.append({ "FFT", TwoPeaks, smooth237({ { "method", int(SmoothFilter::FFT) }, { "leftPoints", 7 } }) });
    c.append({ "Lowess", TwoPeaks,
               smooth237({ { "method", int(SmoothFilter::LOWESS) }, { "lowessSpan", 0.15 } }) });
    c.append({ "Whittaker", TwoPeaks,
               smooth237({ { "method", int(SmoothFilter::Whittaker) }, { "whittakerLambda", 30.0 } }) });
    for (auto op : { RecalcManager::OpLinearFit, RecalcManager::OpNormalize }) {
        c.append({ QString("Repeat%1").arg(int(op)), Line, [op](ApplicationWindow *w, Graph *g, Table *) {
                      RecalcManager::repeatForAllCurves(w, g, op);
                  } });
    }
    using Signal = AdvancedSignalProc;
    auto signal = [&](const QString &name, const std::function<void(ApplicationWindow *, Graph *, const QString &)> &run) {
        c.append({ name, TwoPeaks, [run](ApplicationWindow *w, Graph *g, Table *t) { run(w, g, t->name() + "_Y"); } });
    };
    signal("IirLow", [](ApplicationWindow *w, Graph *g, const QString &curve) {
        Signal::iirFilter(w, g, curve, Signal::Butterworth, Signal::LowPass, 3, 0.8, 0.0, true, 1.0);
    });
    signal("IirBand", [](ApplicationWindow *w, Graph *g, const QString &curve) {
        Signal::iirFilter(w, g, curve, Signal::ChebyshevI, Signal::BandPass, 2, 0.2, 1.1, false, 0.5);
    });
    signal("SavGolDeriv", [](ApplicationWindow *w, Graph *g, const QString &curve) {
        Signal::savitzkyGolayDerivative(w, g, curve, 2, 7, 3);
    });
    signal("Wavelet", [](ApplicationWindow *w, Graph *g, const QString &curve) {
        Signal::waveletDenoiseDWT(w, g, curve, Signal::Haar, 3, false, 0.7);
    });
    return c;
}

//! Settings of a worksheet analysis that are not part of a theme.
struct Input237
{
    QString from, to; // X range
    int firstRow = 0, lastRow = 0;
};

void setInput237(QDialog &dlg, const Input237 &in)
{
    auto rows = dlg.findChildren<QSpinBox *>(QRegularExpression("^xfRow(From|To)Spin_"));
    auto range = dlg.findChildren<QLineEdit *>(QRegularExpression("^xf(From|To)Edit_"));
    check237(rows.size() == 2 && range.size() == 2, "worksheet dialog: input fields");
    if (rows.size() != 2 || range.size() != 2)
        return;
    if (in.lastRow > 0) {
        rows[0]->setValue(in.firstRow);
        rows[1]->setValue(in.lastRow);
    }
    if (!in.from.isEmpty()) {
        range[0]->setText(in.from);
        range[1]->setText(in.to);
    }
}

template<class Dialog>
Run237 sheet237(const QVariantMap &settings, const Input237 &in = Input237())
{
    return [settings, in](ApplicationWindow *w, Graph *, Table *t) {
        Dialog dlg(w, nullptr, t, w);
        dlg.applySettings(settings);
        setInput237(dlg, in);
        dlg.accept();
    };
}

template<class Dialog, class... Method>
Run237 sheetLegacy237(const QVariantMap &settings, const Input237 &in = Input237(), Method... method)
{
    return [=](ApplicationWindow *w, Graph *, Table *t) {
        Dialog dlg(method..., w);
        dlg.setSourceTable(t);
        dlg.applySettings(settings);
        setInput237(dlg, in);
        dlg.accept();
    };
}

//! Analyses of worksheet columns without a graph.
QVector<Case237> worksheetCases237()
{
    QVector<Case237> c;
    auto add = [&](const QString &name, Data237 data, const Run237 &run,
                   const std::function<void(Table *)> &prepare = {}) {
        c.append({ name, data, run, 1e-9, true, prepare });
    };
    auto gaps = [](Table *t) {
        t->column(1)->setInvalid(8, true);
        t->column(1)->setMasked(33, true);
        t->column(0)->setInvalid(40, true);
        t->setNumRows(70);
    };
    auto backwards = [](Table *t) {
        for (int r = 0; r < t->numRows(); ++r)
            t->setCell(r, 0, 15.0 - 0.25 * ((r * 7) % t->numRows()));
    };
    auto dates = [](Table *t) {
        t->setColumnType(0, SciDAVis::ColumnMode::DateTime);
        for (int r = 0; r < t->numRows(); ++r)
            t->column(0)->setDateTimeAt(r, QDateTime(QDate(2026, 3, 1), QTime(0, 0)).addSecs(3600 * r));
    };
    const Input237 range{ "2.1", "9.9", 0, 0 };
    const Input237 rows{ "", "", 6, 48 };
    add("wLinear", Line, sheet237<LinearFitXDialog>({ { "apparent", false } }));
    add("wLinearRange", Line, sheet237<LinearFitXDialog>({ { "apparent", false } }, range), gaps);
    add("wLinearDates", Line, sheet237<LinearFitXDialog>({ { "apparent", false } }), dates);
    add("wApparent", Decay, sheet237<LinearFitXDialog>({ { "apparent", true } }, rows));
    add("wPoly", Parabola, sheetLegacy237<PolynomFitDialog>({ { "order", 3 } }));
    add("wPolyRows", Parabola, sheetLegacy237<PolynomFitDialog>({ { "order", 2 } }, rows), gaps);
    for (int method : { 0, 1, 2 }) {
        add(QString("wInteg%1").arg(method), Parabola,
            sheet237<IntegrationXDialog>({ { "method", method } }, method == 1 ? range : Input237()),
            method == 2 ? std::function<void(Table *)>(gaps) : backwards);
        add(QString("wInterp%1").arg(method), TwoPeaks,
            sheetLegacy237<InterpolationDialog>({ { "method", method }, { "points", 40 + method } },
                                                method == 1 ? range : Input237()),
            method == 2 ? std::function<void(Table *)>(gaps) : backwards);
    }
    add("wInterpDates", TwoPeaks, sheetLegacy237<InterpolationDialog>({ { "method", 0 }, { "points", 33 } }), dates);
    add("wDiff", Parabola, sheet237<DifferentiationXDialog>({}));
    add("wDiffRows", Parabola, sheet237<DifferentiationXDialog>({}, rows), gaps);
    add("wDiffDates", Parabola, sheet237<DifferentiationXDialog>({}), dates);
    const QVariantMap smooth{ { "leftPoints", 3 }, { "rightPoints", 4 }, { "polyOrder", 2 },
                              { "lowessSpan", 0.15 }, { "whittakerLambda", 30.0 } };
    for (int method = SmoothFilter::SavitzkyGolay; method <= SmoothFilter::Whittaker; ++method) {
        QVariantMap s = smooth;
        s["method"] = method;
        add(QString("wSmooth%1").arg(method), TwoPeaks,
            sheetLegacy237<SmoothCurveDialog>(s, method == SmoothFilter::FFT ? range : Input237(), method),
            method == SmoothFilter::Average ? std::function<void(Table *)>(gaps) : nullptr);
    }
    return c;
}

//! The edit made to the source data of every case.
void edit237(Table *t)
{
    t->setCell(20, 1, t->cell(20, 1) + 0.9);
}

void run237a(const QString &lang, const QVector<Case237> &cases)
{
    QTemporaryDir dir;
    const QString path = dir.filePath("recalc237.sciprj");
    QMap<QString, Result237> first, edited;
    {
        Win237 win(lang);
        ApplicationWindow *w = win.w;
        int k = 0;
        for (const Case237 &c : cases) {
            const bool paste = (++k % 2) == 1; // results on the graph for every second analysis
            w->pasteFitResultsToPlot = paste;
            RecalcManager *rm = RecalcManager::instance(w);
            const QVector<int> before = rm->linkIds(nullptr);
            Table *t = data237(w, QString("T%1x").arg(k), c.data);
            if (c.prepare)
                c.prepare(t);
            Graph *g = c.worksheet ? nullptr : plot237(w, t);
            if (!g && !c.worksheet)
                return check237(false, c.name + ": no graph");
            const int curvesBefore = g ? g->curves() : 0;
            c.run(w, g, t);
            pump237(5);
            QVector<int> ids;
            for (int id : rm->linkIds(g))
                if (!before.contains(id))
                    ids << id;
            if (ids.size() != 1) {
                check237(false, QString("%1: %2 links").arg(c.name).arg(ids.size()));
                continue;
            }
            const Result237 orig = result237(w, g, t->name(), ids[0]);
            check237((g && g->curves() > curvesBefore) || !orig.sheet.isEmpty(), c.name + ": no result");

            rm->recalculateAll(g);
            QString d = diff237(orig, result237(w, g, t->name(), ids[0]), 1e-9);
            check237(d.isEmpty(), c.name + " (unchanged data) " + d);
            check237(rm->lastErrorForLink(ids[0]).isEmpty(), c.name + ": " + rm->lastErrorForLink(ids[0]));

            edit237(t);
            pump237(5);
            const Result237 re = result237(w, g, t->name(), ids[0]);
            Table *t2 = data237(w, QString("F%1x").arg(k), c.data);
            if (c.prepare)
                c.prepare(t2);
            edit237(t2);
            Graph *g2 = c.worksheet ? nullptr : plot237(w, t2);
            c.run(w, g2, t2);
            pump237(5);
            d = diff237(re, result237(w, g2, t2->name(), rm->linkIds(g2).last()), c.freshTol);
            check237(d.isEmpty(), c.name + " (changed data / fresh analysis) " + d);
            w->pasteFitResultsToPlot = false;

            t->setCell(20, 1, t->cell(20, 1) - 0.9);
            pump237(5);
            first[c.name] = result237(w, g, t->name(), ids[0]);
            d = diff237(orig, first[c.name], 1e-9);
            check237(d.isEmpty(), c.name + " (edit taken back) " + d);
            edited[c.name] = re;
            if (g2) {
                g2->multiLayerParent()->askOnCloseEvent(false);
                g2->multiLayerParent()->close();
            }
            t2->askOnCloseEvent(false);
            t2->close();
        }
        check237(w->writeProjectFile(w->projectFolder(), path), "save");
    }
    {
        Win237 win(lang);
        ApplicationWindow *w = win.w;
        check237(w->loadProject(path), "reopen");
        QVector<int> sheetLinks = RecalcManager::instance(w)->linkIds(nullptr);
        for (int k = 1; k <= cases.size(); ++k) {
            const QString name = cases[k - 1].name;
            Table *t = w->table(QString("T%1x").arg(k));
            Graph *g = nullptr;
            RecalcManager *rm = RecalcManager::instance(w);
            for (MyWidget *m : w->windowsList()) {
                auto *ml = qobject_cast<MultiLayer *>(m);
                Graph *lg = ml ? ml->activeGraph() : nullptr;
                if (lg && t && lg->curve(0) && lg->curve(0)->title().text() == t->name() + "_Y")
                    g = lg;
            }
            const bool worksheet = cases[k - 1].worksheet && !sheetLinks.isEmpty();
            const int link = worksheet && edited.contains(name) ? sheetLinks.takeFirst() : -1;
            if (!t || !(g || worksheet) || !edited.contains(name)) {
                check237(!edited.contains(name), name + ": not in the reopened project");
                continue;
            }
            rm->recalculateAll(g);
            QString d = diff237(first[name], result237(w, g, t->name(), link), 1e-7);
            check237(d.isEmpty(), name + " (reopened, unchanged data) " + d);
            edit237(t);
            pump237(5);
            d = diff237(edited[name], result237(w, g, t->name(), link), 1e-7);
            check237(d.isEmpty(), name + " (reopened, changed data) " + d);
        }
    }
}

double sheetValue237(ApplicationWindow *w, Graph *g, int row, int col = 1)
{
    RecalcManager *rm = RecalcManager::instance(w);
    const QVector<int> ids = rm->linkIds(g);
    Table *s = ids.isEmpty() ? nullptr : rm->linkResultTable(ids.last());
    return s ? s->cell(row, col) : std::nan("");
}

void run237b(const QString &lang)
{
    Win237 win(lang);
    ApplicationWindow *w = win.w;
    RecalcManager *rm = RecalcManager::instance(w);
    FitOpts237 o;
    o.model = "ExpDec1";
    o.weight = 3;

    // the weights are in another worksheet: changing them repeats the fit, renaming keeps them
    Table *t = data237(w, "Src", Decay);
    data237(w, "Wgt", Decay);
    Table *wt = w->table("Wgt");
    Graph *g = plot237(w, t);
    o.weightTable = "Wgt";
    fitDialog237(w, g, t, o);
    const double tau = sheetValue237(w, g, 1);
    {
        RecalcManager::ScopedDeferAutoRecalc defer(rm);
        for (int r = 0; r < 20; ++r)
            wt->setCell(r, 2, 8.0);
    }
    pump237();
    const double tau2 = sheetValue237(w, g, 1);
    check237(std::fabs(tau2 - tau) > 1e-3, "b: changed weights of another worksheet not used");
    w->renameWindow(wt, "Weights2");
    wt->setColName(2, "Sigma");
    pump237();
    rm->recalculateAll(g);
    check237(std::fabs(sheetValue237(w, g, 1) - tau2) < 1e-9 && rm->lastError(g).isEmpty(),
             "b: renamed weights " + rm->lastError(g));

    QTemporaryDir dir;
    const QString path = dir.filePath("weights237.sciprj");
    check237(w->writeProjectFile(w->projectFolder(), path), "b: save");
    {
        Win237 again(lang);
        check237(again.w->loadProject(path), "b: reopen");
        Table *wt2 = again.w->table("Weights2");
        Graph *g2 = nullptr;
        for (MyWidget *m : again.w->windowsList())
            if (auto *ml = qobject_cast<MultiLayer *>(m))
                g2 = ml->activeGraph();
        if (wt2 && g2) {
            {
                RecalcManager::ScopedDeferAutoRecalc defer(RecalcManager::instance(again.w));
                for (int r = 0; r < 20; ++r)
                    wt2->setCell(r, 2, 0.1 + 0.01 * (r % 4));
            }
            pump237();
            const double back = sheetValue237(again.w, g2, 1);
            check237(std::fabs(back - tau2) > 1e-3, "b: reopened: changed weights not used");
        } else {
            check237(false, "b: reopened windows");
        }
    }

    // the weight column is gone: the old result stays and the link reports it
    wt->removeCol(QStringList{ wt->colName(2) });
    t->setCell(3, 1, 30.0);
    pump237();
    check237(!rm->lastError(g).isEmpty() && std::fabs(sheetValue237(w, g, 1) - tau2) < 1e-9,
             "b: missing weights must not turn into an unweighted fit");

    // other data in the same columns, far from the old start values: still a good fit
    Table *p = data237(w, "Peak", TwoPeaks);
    Graph *gp = plot237(w, p);
    FitOpts237 one;
    one.model = "Gauss";
    one.from = "1";
    one.to = "7";
    fitDialog237(w, gp, p, one);
    Table *q = data237(w, "Moved", TwoPeaks);
    Graph *gq = plot237(w, q);
    one.from.clear();
    one.to.clear();
    for (int r = 0; r < q->numRows(); ++r)
        q->setCell(r, 1, 1 + gauss237(q->cell(r, 0), 8, 4, 0.5));
    pump237();
    fitDialog237(w, gq, q, one);
    check237(std::fabs(sheetValue237(w, gq, 1) - 4) < 1e-3, "b: single peak");
    {
        RecalcManager::ScopedDeferAutoRecalc defer(rm);
        for (int r = 0; r < q->numRows(); ++r) {
            const double x = 1000 + 4 * r;
            q->setCell(r, 0, x);
            q->setCell(r, 1, 50 + gauss237(x, 9, 1130, 12));
        }
    }
    pump237();
    check237(std::fabs(sheetValue237(w, gq, 1) - 1130) < 1e-2,
             QString("b: data moved far away: xc = %1").arg(sheetValue237(w, gq, 1)));

    // the number of automatically found peaks follows the data
    Table *a = data237(w, "Auto", TwoPeaks);
    Graph *ga = plot237(w, a);
    w->d_workspace.setActiveSubWindow(ga->multiLayerParent());
    w->pasteFitResultsToPlot = true;
    const QVector<int> textsBefore = ga->textMarkerKeys();
    w->runAutoPeakFit(int(MultiPeakFit::Gauss));
    w->pasteFitResultsToPlot = false;
    const int curves2 = ga->curves();
    Legend *box = nullptr;
    for (int key : ga->textMarkerKeys())
        if (!textsBefore.contains(key))
            box = ga->textMarker(key);
    const QPointF place = box ? QPointF(box->xValue(), box->yValue()) : QPointF();
    const QString text2 = box ? box->text() : QString();
    {
        RecalcManager::ScopedDeferAutoRecalc defer(rm);
        for (int r = 0; r < a->numRows(); ++r)
            a->setCell(r, 1, a->cell(r, 1) + gauss237(a->cell(r, 0), 6, 13, 0.4));
    }
    pump237();
    QStringList titles;
    for (int i = 0; i < ga->curves(); ++i)
        titles << ga->curve(i)->title().text();
    Table *sum = rm->linkResultTable(rm->linkIds(ga).value(0));
    check237(curves2 == 4 && ga->curves() == 5 && titles.toSet().size() == 5 && sum && sum->numRows() == 3,
             "b: third peak: curves " + titles.join(", "));
    check237(box && box->text() != text2 && QPointF(box->xValue(), box->yValue()) == place,
             "b: the text with the results is updated where it is");
    check237(titles.filter(QRegularExpression("[123]$")).size() == 3, "b: peak names " + titles.join(", "));
}

//! Counts how often a widget is drawn.
struct Paints237 : QObject
{
    int n = 0;
    bool eventFilter(QObject *, QEvent *e) override
    {
        n += e->type() == QEvent::Paint;
        return false;
    }
    int take() { return std::exchange(n, 0); }
};

//! Steps of a recalculation that used to take many seconds, counted instead of timed.
void run237e(const QString &lang)
{
    Win237 win(lang);
    ApplicationWindow *w = win.w;
    RecalcManager *rm = RecalcManager::instance(w);
    w->pasteFitResultsToPlot = true;
    for (const Case237 &c : cases237()) {
        if (c.name != "Chosen") // its text with the results has no place beside the data
            continue;
        Table *t = data237(w, "Slow", c.data);
        Graph *g = plot237(w, t);
        c.run(w, g, t);
        Paints237 paints;
        g->plotWidget()->canvas()->installEventFilter(&paints);
        rm->recalculateAll(g);
        const int one = paints.take();
        check237(one <= 20, QString("e: the graph is drawn %1 times in one recalculation").arg(one));
        {
            RecalcManager::ScopedDeferAutoRecalc defer(rm);
            for (int r = 0; r < 20; ++r)
                t->setCell(r, 1, t->cell(r, 1) * 1.02);
        }
        const int many = paints.take();
        check237(many <= 200, QString("e: the graph is drawn %1 times for an edit of 20 cells").arg(many));
    }

    // the fitted curves of several peaks are one step for Undo, not one for every value
    Table *t = data237(w, "Steps", TwoPeaks);
    Graph *g = plot237(w, t);
    w->generateUniformFitPoints = false;
    w->d_workspace.setActiveSubWindow(g->multiLayerParent());
    QUndoStack *us = t->d_future_table->undoStack();
    us->clear();
    w->runAutoPeakFit(int(MultiPeakFit::Gauss), 2, false, true, false);
    check237(g->curves() == 4 && us->count() < 20, QString("e: %1 Undo steps for %2 curves")
                                                           .arg(us->count()).arg(g->curves()));
}

//! The worksheets beside the fitted curve do not contradict it after a recalculation.
void run237f(const QString &lang)
{
    Win237 win(lang);
    ApplicationWindow *w = win.w;
    auto newTables = [&](const QList<MyWidget *> &before) {
        QList<Table *> out;
        for (MyWidget *m : w->windowsList())
            if (!before.contains(m) && qobject_cast<Table *>(m))
                out << static_cast<Table *>(m);
        return out;
    };
    auto stale = [](Table *s) { return s->windowLabel().contains("[Stale"); };

    // the residuals and the integrated peaks of an automatic peak fit
    Table *t = data237(w, "Rest", TwoPeaks);
    Graph *g = plot237(w, t);
    w->d_workspace.setActiveSubWindow(g->multiLayerParent());
    QList<MyWidget *> before = w->windowsList();
    w->runAutoPeakFit(int(MultiPeakFit::Gauss), 2, false, true, true, true, QString(), 0.08, 0.5, 2.0,
                      int(MultiPeakFit::BaselineConstant), 0.0, 0.0, false, true);
    Table *summary = RecalcManager::instance(w)->linkResultTable(RecalcManager::instance(w)->linkIds(g).value(0));
    QList<Table *> made = newTables(before);
    check237(made.size() == 3 && made.contains(summary), QString("f: %1 result worksheets").arg(made.size()));
    RecalcManager::instance(w)->recalculateAll(g);
    for (Table *s : made)
        check237(!stale(s), "f: up to date worksheet marked: " + s->windowLabel());
    edit237(t);
    pump237();
    for (Table *s : made)
        check237(stale(s) == (s != summary), "f: " + s->name() + " after the edit: " + s->windowLabel());

    // the residual plot and the parameters worksheet of the Fit dialog
    Table *d = data237(w, "Dlg", Decay);
    Graph *gd = plot237(w, d);
    FitDialog dlg(w);
    dlg.setAttribute(Qt::WA_DontShowOnScreen, true);
    dlg.setGraph(gd);
    check237(selectModel237(dlg, "ExpDec1"), "f: model");
    dlg.showFitPage();
    dlg.findChild<QPushButton *>("fitConvergeButton")->click();
    before = w->windowsList();
    QMetaObject::invokeMethod(&dlg, "showResidualPlot");
    QMetaObject::invokeMethod(&dlg, "showParametersTable");
    made = newTables(before);
    check237(made.size() == 2, QString("f: %1 worksheets of the fit dialog").arg(made.size()));
    edit237(d);
    pump237();
    for (Table *s : made)
        check237(stale(s), "f: " + s->name() + " does not say that it is out of date");
    dlg.close();
}

//! A filtered signal stays in its worksheet when it is recalculated.
void run237g(const QString &lang)
{
    using Signal = AdvancedSignalProc;
    Win237 win(lang);
    ApplicationWindow *w = win.w;
    int k = 0;
    for (const auto &filter : QVector<std::function<QwtPlotCurve *(Graph *, const QString &)>>{
                 [w](Graph *g, const QString &curve) {
                     return Signal::iirFilter(w, g, curve, Signal::Butterworth, Signal::LowPass, 3, 0.8, 0.0);
                 },
                 [w](Graph *g, const QString &curve) { return Signal::savitzkyGolayDerivative(w, g, curve); },
                 [w](Graph *g, const QString &curve) { return Signal::waveletDenoiseDWT(w, g, curve); } }) {
        const QString what = QString("g%1: ").arg(++k);
        Table *t = data237(w, QString("Sig%1x").arg(k), TwoPeaks);
        Graph *g = plot237(w, t);
        auto *curve = dynamic_cast<DataCurve *>(filter(g, t->name() + "_Y"));
        QPointer<Table> out = curve ? curve->table() : nullptr;
        if (!out) {
            check237(false, what + "no result");
            continue;
        }
        const QString name = out->name();
        MultiLayer *second = w->multilayerPlot(out, QStringList{ out->colName(1) }, Graph::Line);
        out->addCol();
        out->setCell(3, 2, 42.0);
        w->activateSubWindow(t);
        const double old = curve->y(21);
        edit237(t);
        pump237();
        check237(out && w->table(name) == out && out->cell(3, 2) == 42.0,
                 what + "the worksheet with the result was replaced");
        check237(w->activeWindow() == t, what + "the edit made another window active");
        DataCurve *now = g->curves() == 2 ? dynamic_cast<DataCurve *>(g->curve(1)) : nullptr;
        check237(now && now->table() == out && std::fabs(now->y(21) - old) > 1e-3, what + "not recalculated");
        if (now)
            check237(second->activeGraph()->curve(0)->y(20) == now->y(20), what + "the second graph is out of date");
        // more data
        t->setNumRows(70);
        for (int r = 61; r < 70; ++r) {
            t->setCell(r, 0, 0.25 * r);
            t->setCell(r, 1, 1.0);
        }
        pump237();
        check237(out && out->numRows() == 70 && g->curve(1)->dataSize() == 70
                         && second->activeGraph()->curve(0)->dataSize() == 70,
                 what + "rows added");
    }
}

//! A change of the title: one step in the history of the graph.
void titleStep237(Graph *g, const QString &title)
{
    MultiLayer *ml = g->multiLayerParent();
    const QString before = ml->captureUndoSnapshot();
    g->setTitle(title);
    ml->pushUndoSnapshot("Title", before);
}

void undo237(ApplicationWindow *w, MultiLayer *ml, bool redo = false)
{
    w->activateSubWindow(ml);
    if (redo)
        w->redo();
    else
        w->undo();
    pump237();
}

//! The number of curves after the first \a from that show column \a col normalised to 0..1.
int normalised237(Graph *g, int from, Table *t, int col)
{
    double lo = t->cell(0, col), hi = lo;
    for (int r = 0; r < t->numRows(); ++r) {
        lo = std::min(lo, t->cell(r, col));
        hi = std::max(hi, t->cell(r, col));
    }
    int n = 0;
    for (int i = from; i < g->curves(); ++i) {
        QwtPlotCurve *c = g->curve(i);
        bool same = c->dataSize() == t->numRows();
        for (int r = 0; same && r < t->numRows(); ++r)
            same = std::fabs(c->y(r) - (t->cell(r, col) - lo) / (hi - lo)) < 1e-9;
        n += same;
    }
    return n;
}

//! Undo and Redo of a graph keep the curves of its analyses.
void run237h(const QString &lang)
{
    Win237 win(lang);
    ApplicationWindow *w = win.w;
    for (int edits = 1; edits <= 4; ++edits) {
        const QString what = QString("h: %1 edits: ").arg(edits);
        Table *t = data237(w, QString("N%1x").arg(edits), TwoPeaks);
        MultiLayer *ml = w->multilayerPlot(t, { t->name() + "_Y", t->name() + "_S" }, Graph::Scatter);
        RecalcManager::repeatForAllCurves(w, ml->activeGraph(), RecalcManager::OpNormalize);
        const QString blue = QColor(10, 20, 230).name();
        ml->activeGraph()->curve(2)->setPen(QPen(QColor(10, 20, 230), 3));
        auto check = [&](const QString &when) {
            Graph *g = ml->activeGraph();
            QStringList titles;
            for (int i = 0; i < g->curves(); ++i)
                titles << g->curve(i)->title().text();
            check237(g->curves() == 4, what + when + ": curves " + titles.join(", "));
            check237(normalised237(g, 2, t, 1) == 1 && normalised237(g, 2, t, 2) == 1,
                     what + when + ": normalised data");
            check237(g->curves() == 4 && g->curve(2)->pen().color().name() == blue,
                     what + when + ": colour of the normalised curve");
        };
        check("made");
        titleStep237(ml->activeGraph(), "Title");
        for (int k = 0; k < edits; ++k) {
            t->setCell(k, 1, 20.0 + k);
            t->setCell(k, 2, 7.0 + k);
        }
        pump237();
        check("edited");
        undo237(w, ml);
        check237(ml->activeGraph()->plotWidget()->title().text() != "Title", what + "title not undone");
        check("undo");
        undo237(w, ml, true);
        check237(ml->activeGraph()->plotWidget()->title().text() == "Title", what + "title not redone");
        check("redo");
        t->setCell(9, 1, -3.0);
        pump237();
        check("edited again");
    }

    // the same with a copy of the graph, which is not touched
    Table *t = data237(w, "Dup", TwoPeaks);
    Graph *g = plot237(w, t);
    MultiLayer *ml = g->multiLayerParent();
    RecalcManager::repeatForAllCurves(w, g, RecalcManager::OpNormalize);
    titleStep237(g, "Title");
    auto *copy = qobject_cast<MultiLayer *>(w->clone(ml));
    t->setCell(0, 1, 20.0);
    t->setCell(1, 1, 25.0);
    pump237();
    undo237(w, ml);
    for (MultiLayer *m : { ml, copy })
        check237(m && m->activeGraph()->curves() == 2 && normalised237(m->activeGraph(), 1, t, 1) == 1,
                 QString("h: graph and copy: ") + (m == ml ? "graph" : "copy"));
    // a copy that is not recalculated keeps its curve
    RecalcManager::instance(w)->setGraphRecalcMode(copy->activeGraph(), RecalcManager::Disabled);
    const double kept = copy->activeGraph()->curve(1)->y(5);
    t->setCell(2, 1, 40.0);
    pump237();
    check237(normalised237(ml->activeGraph(), 1, t, 1) == 1 && copy->activeGraph()->curve(1)->y(5) == kept,
             "h: copy with the recalculation switched off");

    // peaks drawn at the X of the data, and one peak more than in the snapshot
    w->generateUniformFitPoints = false;
    Table *p = data237(w, "Peaks", TwoPeaks);
    ml = plot237(w, p)->multiLayerParent();
    w->d_workspace.setActiveSubWindow(ml);
    w->runAutoPeakFit(int(MultiPeakFit::Gauss));
    check237(ml->activeGraph()->curves() == 4, "h: two peaks");
    titleStep237(ml->activeGraph(), "Title");
    {
        RecalcManager::ScopedDeferAutoRecalc defer(RecalcManager::instance(w));
        for (int r = 0; r < p->numRows(); ++r)
            p->setCell(r, 1, p->cell(r, 1) + gauss237(p->cell(r, 0), 6, 13, 0.4));
    }
    pump237();
    check237(ml->activeGraph()->curves() == 5, "h: three peaks");
    for (const bool redo : { false, true }) {
        undo237(w, ml, redo);
        Graph *now = ml->activeGraph();
        QStringList titles;
        double sum = 0.0;
        for (int i = 0; i < now->curves(); ++i)
            titles << now->curve(i)->title().text();
        if (now->curves() > 1)
            sum = now->curve(1)->y(52); // x = 13
        check237(now->curves() == 5 && std::fabs(sum - 7) < 0.5,
                 QString("h: three peaks, %1: ").arg(redo ? "redo" : "undo") + titles.join(", "));
    }
}

//! Undo and Redo of a graph show the fit of the data as they are now.
void run237i(const QString &lang)
{
    Win237 win(lang);
    ApplicationWindow *w = win.w;
    RecalcManager *rm = RecalcManager::instance(w);
    w->pasteFitResultsToPlot = true;
    auto scale = [&](Table *t, double factor) {
        RecalcManager::ScopedDeferAutoRecalc defer(rm);
        for (int r = 0; r < t->numRows(); ++r)
            t->setCell(r, 1, factor * t->cell(r, 0) + 3);
    };
    // slope of the line on the graph and in the text beside it
    auto slope = [](Graph *g) {
        QwtPlotCurve *c = g->curves() == 2 ? g->curve(1) : nullptr;
        return c ? (c->y(c->dataSize() - 1) - c->y(0)) / (c->x(c->dataSize() - 1) - c->x(0)) : qQNaN();
    };
    auto text = [](Graph *g) {
        QString all;
        for (int key : g->textMarkerKeys())
            all += g->textMarker(key)->text() + "\n";
        return all;
    };
    Table *t = data237(w, "Fit", Line);
    MultiLayer *ml = plot237(w, t)->multiLayerParent();
    w->analyzeCurve(ml->activeGraph(), "fitLinear", "Fit_Y");
    ml->undoStack()->clear();
    titleStep237(ml->activeGraph(), "Title");
    scale(t, 5.0);
    pump237();
    check237(std::fabs(slope(ml->activeGraph()) - 5) < 1e-9, "i: fit after the edit");
    auto check = [&](const QString &when, double expected) {
        Graph *g = ml->activeGraph();
        const QString box = text(g);
        const QString number = QString("= %1").arg(expected);
        check237(std::fabs(slope(g) - expected) < 1e-9, QString("i: %1: slope %2").arg(when).arg(slope(g)));
        check237(box.contains(number), "i: " + when + ": text " + box);
        check237(!rm->hasDirtyLinks(g), "i: " + when + ": marked as out of date");
    };
    undo237(w, ml);
    check("undo", 5);
    check237(ml->undoStack()->count() == 1 && ml->undoStack()->canRedo(), "i: steps after undo");
    undo237(w, ml, true);
    check("redo", 5);
    scale(t, 7.0);
    pump237();
    ml->undoStack()->undo(); // without the menu command
    pump237();
    check("undo of the step itself", 7);

    // nothing is calculated when the data are the ones of the snapshot
    Table *sheet = rm->linkResultTable(rm->linkIds(ml->activeGraph()).value(0));
    if (sheet) {
        sheet->setCell(0, 1, 123.0);
        titleStep237(ml->activeGraph(), "Other");
        undo237(w, ml);
        check237(sheet->cell(0, 1) == 123.0, "i: calculated again without a change of the data");
        rm->recalculateAll(ml->activeGraph());
    }

    // Undo and Redo of a script
    PythonAutomationServer server(w);
    auto rpc = [&](const QString &method, const QJsonObject &params) {
        server.handleRpcRequest({ { "jsonrpc", "2.0" }, { "id", 1 }, { "method", method },
                                  { "params", params } });
    };
    ml->undoStack()->clear();
    titleStep237(ml->activeGraph(), "Title 2");
    double factor = 8.0;
    for (const QJsonObject &target : { QJsonObject{ { "graph", ml->name() } },
                                       QJsonObject{ { "window", ml->name() } }, QJsonObject() }) {
        for (const char *method : { "app.undo", "app.redo" }) {
            scale(t, ++factor);
            pump237();
            if (target.isEmpty())
                w->activateSubWindow(ml);
            rpc(method, target);
            check(method + target.keys().join(' '), factor);
        }
    }

    // a link set to Manual is marked, and Undo does not calculate it
    Table *m = data237(w, "Man", Line);
    ml = plot237(w, m)->multiLayerParent();
    w->analyzeCurve(ml->activeGraph(), "fitLinear", "Man_Y");
    const double first = slope(ml->activeGraph());
    rm->setGraphRecalcMode(ml->activeGraph(), RecalcManager::Manual);
    titleStep237(ml->activeGraph(), "Title");
    scale(m, 5.0);
    pump237();
    for (const bool redo : { false, true }) {
        undo237(w, ml, redo);
        check237(std::fabs(slope(ml->activeGraph()) - first) < 1e-9 && rm->hasDirtyLinks(ml->activeGraph()),
                 QString("i: Manual, %1").arg(redo ? "redo" : "undo"));
    }
    rm->recalculateAll(ml->activeGraph());
    titleStep237(ml->activeGraph(), "Title 2");
    scale(m, 6.0);
    rm->recalculateAll(ml->activeGraph());
    undo237(w, ml);
    check237(rm->hasDirtyLinks(ml->activeGraph()), "i: Manual: the old fit is not marked");
}

void run237c(const QString &lang)
{
    Win237 win(lang);
    ApplicationWindow *w = win.w;
    Table *t = data237(w, "Two", TwoPeaks);
    Graph *g = plot237(w, t);
    for (const QString &model : { QString("Gauss"), QString("Lorentz"), QString("PseudoVoigt"), QString("GaussAmp") }) {
        FitDialog dlg(w);
        dlg.setAttribute(Qt::WA_DontShowOnScreen, true);
        dlg.setGraph(g);
        check237(selectModel237(dlg, model), "c: model " + model);
        dlg.findChild<QSpinBox *>("fitPolynomOrderSpin")->setValue(2);
        dlg.showFitPage();
        auto *par = dlg.findChild<QTableWidget *>("fitParamsTable");
        auto value = [&](int row) { return QLocale().toDouble(par->item(row, 1)->text()); };
        QVector<double> xc{ value(1), value(4) };
        std::sort(xc.begin(), xc.end());
        check237(std::fabs(xc[0] - 4) < 0.6 && std::fabs(xc[1] - 10) < 0.6,
                 QString("c: %1 x 2 starts at %2 and %3").arg(model).arg(xc[0]).arg(xc[1]));
        // Auto Guess leaves a fixed value alone
        par->item(1, 1)->setText("3.5");
        qobject_cast<QCheckBox *>(par->cellWidget(1, 2))->setChecked(true);
        dlg.findChild<QPushButton *>("fitAutoGuessButton")->click();
        check237(value(1) == 3.5, "c: Auto Guess changed a fixed centre");
        qobject_cast<QCheckBox *>(par->cellWidget(1, 2))->setChecked(false);
        dlg.findChild<QPushButton *>("fitAutoGuessButton")->click();
        dlg.findChild<QPushButton *>("fitConvergeButton")->click();
        xc = { value(1), value(4) };
        std::sort(xc.begin(), xc.end());
        check237(std::fabs(xc[0] - 4) < 0.05 && std::fabs(xc[1] - 10) < 0.05,
                 QString("c: %1 x 2 ends at %2 and %3").arg(model).arg(xc[0]).arg(xc[1]));
    }

    // a theme names the function in the list it was saved from
    for (const QString &fn : { QString("ExpDecay1"), QString("Boltzmann"), QString("ExpGrowth") }) {
        DialogThemeManager::saveTheme("NLFit", "Theme237", { { "categoryRow", 1 }, { "functionName", fn } });
        FitDialog dlg(w);
        dlg.setAttribute(Qt::WA_DontShowOnScreen, true);
        dlg.setGraph(g);
        auto *box = dlg.findChild<QComboBox *>("xfThemeCombo_NLFit");
        const int i = box ? box->findText("Theme237") : -1;
        check237(i >= 0, "c: theme in the list");
        if (i >= 0) {
            box->setCurrentIndex(i);
            emit box->activated(i);
        }
        QListWidget *fnList = dlg.findChildren<QListWidget *>().at(1);
        check237(fnList->currentItem() && fnList->currentItem()->text() == fn,
                 "c: theme with " + fn + " selects "
                         + (fnList->currentItem() ? fnList->currentItem()->text() : QString()));
        DialogThemeManager::deleteTheme("NLFit", "Theme237");
    }
}

void run237d(const QString &lang)
{
    Win237 win(lang);
    ApplicationWindow *w = win.w;
    // B = A*10; `act` writes the cells `rows` of B; editing A must not bring them back
    auto formulaCase = [&](const QString &name, const QVector<int> &rows, const std::function<void(Table *)> &act) {
        Table *t = w->newTable(w->generateUniqueName("Fx"), 6, 2);
        t->setColName(0, "A");
        t->setColName(1, "B");
        for (int r = 0; r < 6; ++r)
            t->setCell(r, 0, r + 1);
        t->setCommand(1, "col(\"A\")*10");
        pump237(5);
        check237(t->cell(2, 1) == 30.0, "d: " + name + ": formula setup");
        t->deselectAll();
        QUndoStack *us = t->d_future_table->undoStack();
        us->clear(); // the number of steps kept is limited
        act(t);
        pump237(5);
        auto shown = [&](int r) { return t->column(1)->isInvalid(r) ? QString("-") : t->text(r, 1); };
        QStringList written;
        for (int r : rows)
            written << shown(r);
        for (int r = 0; r < 6; ++r)
            t->setCell(r, 0, 100 * (r + 1));
        pump237(5);
        QStringList after;
        for (int r : rows)
            after << shown(r);
        check237(written == after, "d: " + name + ": " + written.join(",") + " became " + after.join(","));
        for (int r = 0; r < 6 && rows.size() < 6; ++r)
            if (!rows.contains(r))
                check237(t->cell(r, 1) == 1000.0 * (r + 1), "d: " + name + QString(": row %1 lost its formula").arg(r + 1));
        while (us->canUndo())
            us->undo();
        pump237(5);
        for (int r = 0; r < 6; ++r)
            check237(t->cell(r, 1) == 10.0 * (r + 1) && t->column(1)->formula(r).contains("A"),
                     "d: " + name + ": Undo of the edit");
    };
    auto select = [](Table *t, int from, int to) {
        for (int r = from; r <= to; ++r)
            t->setCellSelected(r, 1, true);
    };
    formulaCase("Replace All", { 2 }, [](Table *t) { t->replaceAllCells("30", "99", false, true, false); });
    formulaCase("Replace All with nothing", { 2 }, [](Table *t) { t->replaceAllCells("30", "", false, true, false); });
    formulaCase("Delete", { 2, 3 }, [&](Table *t) { select(t, 2, 3); t->clearSelection(); });
    formulaCase("Cut", { 1, 2 }, [&](Table *t) { select(t, 1, 2); t->d_future_table->clearSelectedCells(); });
    formulaCase("Fill row numbers", { 2, 3 }, [&](Table *t) {
        select(t, 2, 3);
        t->d_future_table->fillSelectedCellsWithRowNumbers();
    });
    formulaCase("Clear column", { 0, 1, 2, 3, 4, 5 }, [&](Table *t) {
        select(t, 0, 5);
        t->d_future_table->clearSelectedColumns();
    });
    formulaCase("Normalize", { 0, 1, 2, 3, 4, 5 }, [](Table *t) {
        t->d_future_table->normalizeColumns(QList<Column *>{ t->column(1) });
    });
    formulaCase("Replace button", { 2 }, [](Table *t) {
        t->showFindReplaceDialog(true);
        QDialog *dlg = nullptr;
        for (QDialog *x : t->findChildren<QDialog *>())
            if (x->findChildren<QLineEdit *>().size() == 2)
                dlg = x;
        check237(dlg, "d: replace dialog");
        if (!dlg)
            return;
        dlg->findChildren<QLineEdit *>().at(0)->setText("30");
        dlg->findChildren<QLineEdit *>().at(1)->setText("99");
        t->goToCell(2, 1);
        dlg->findChildren<QPushButton *>().at(1)->click();
        dlg->close();
    });
}

//! Runs the blocks of one suite.
int run237(int suite, ApplicationWindow *mw, const std::function<void()> &blocks)
{
    g237Failures = 0;
    g237Suite = suite;
    if (!mw)
        return 1;
    blocks();
    if (g237Failures == 0)
        std::cout << "[PASS] Suite " << suite << " passed.\n";
    return g237Failures == 0 ? 0 : 1;
}
} // namespace

// The cases are shared out among several suites, which can run at the same time. A few analyses at
// a time: every open window makes the next one slower.
int runSuite237ReviewRecalcLinks(ApplicationWindow *mw)
{
    return run237(237, mw, [] {
        const QVector<Case237> cases = cases237();
        run237a("en", cases.mid(0, 8));
        run237a("en", cases.mid(8, 7));
        run237c("en");
        run237d("en");
        run237h("en");
        run237i("en");
    });
}

int runSuite238ReviewRecalcCurves(ApplicationWindow *mw)
{
    return run237(238, mw, [] {
        const QVector<Case237> cases = cases237();
        run237a("en", cases.mid(15, 8));
        run237a("en", cases.mid(23, 7));
        run237b("ja");
    });
}

int runSuite239ReviewRecalcFilters(ApplicationWindow *mw)
{
    return run237(239, mw, [] {
        const QVector<Case237> cases = cases237();
        run237a("en", cases.mid(30, 8));
        run237a("en", cases.mid(38));
        run237c("ja");
    });
}

int runSuite242ReviewRecalcSheets(ApplicationWindow *mw)
{
    return run237(242, mw, [] {
        run237a("en", worksheetCases237());
        run237e("en");
        run237f("en");
        run237f("ja");
        run237g("en");
        run237h("ja");
        run237i("ja");
    });
}
