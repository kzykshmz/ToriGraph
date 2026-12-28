/***************************************************************************
    File                 : ole_test_suites_223.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 223: curve fitting and regression.
                           One lettered block per fixed defect (223a, 223b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "CurveMathTools.h"
#include "FFT.h"
#include "FunctionCurve.h"
#include "Graph.h"
#include "InterpolationDialog.h"
#include "Legend.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "FitDialog.h"
#include "MultiPeakFit.h"
#include "NonLinearFit.h"
#include "OriginGadgets.h"
#include "PiecewiseAndRobustFit.h"
#include "PolynomFitDialog.h"
#include "PolynomialFit.h"
#include "RecalcEngine.h"
#include "SmoothCurveDialog.h"
#include "SmoothFilter.h"
#include "Table.h"
#include "TeXTableSettings.h"
#include "core/Project.h"
#include "core/column/Column.h"

#include <QApplication>
#include <QCompleter>
#include <QCoreApplication>
#include <QDialog>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QLabel>
#include <QLibrary>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QStatusBar>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QTimer>
#include <QUndoStack>

#include <cmath>
#include <functional>
#include <limits>
#include <random>
#include <vector>

namespace {
int g223Failures = 0;

void check223(bool ok, const char *what)
{
    if (ok)
        return;
    ++g223Failures;
    std::cerr << "Suite 223 FAIL: " << what << std::endl;
}

void pump223()
{
    for (int i = 0; i < 5; ++i)
        QApplication::processEvents(QEventLoop::AllEvents, 20);
}

//! Table with x = 1..10 and y = slope * x, drawn as a scatter plot.
MultiLayer *linePlot223(ApplicationWindow *app, const QString &name, Table **table)
{
    Table *t = app->newTable(name, 10, 2);
    *table = t;
    if (!t)
        return nullptr;
    for (int i = 0; i < 10; ++i) {
        t->setCell(i, 0, i + 1.0);
        t->setCell(i, 1, 2.0 * (i + 1) + ((i % 2) ? 0.1 : -0.1));
    }
    return app->multilayerPlot(t, QStringList() << t->colName(1), Graph::Scatter);
}

void scaleY223(Table *t, double slope)
{
    for (int i = 0; i < 10; ++i)
        t->setCell(i, 1, slope * (i + 1));
    pump223();
}

//! Largest y value of a curve; NaN when there is none.
double topOf223(Graph *g, int i)
{
    QwtPlotCurve *c = g ? g->curve(i) : nullptr;
    double top = std::numeric_limits<double>::quiet_NaN();
    for (int k = 0; c && k < c->dataSize(); ++k) {
        if (!(c->y(k) <= top))
            top = c->y(k);
    }
    return top;
}

double upperY223(Graph *g)
{
    return g->plotWidget()->axisScaleDiv(QwtPlot::yLeft)->upperBound();
}

//! Closes every message box that opens and keeps its text.
struct BoxReader223
{
    QStringList texts;
    QTimer timer;
    BoxReader223()
    {
        QObject::connect(&timer, &QTimer::timeout, &timer, [this]() {
            if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                texts << box->text();
                box->reject();
            }
        });
        timer.start(20);
    }
};

//! The Nonlinear Curve Fit dialog with a function of the user, driven through its widgets.
struct UserFit223
{
    FitDialog dlg;
    QListWidget *categories = dlg.findChild<QListWidget *>(QStringLiteral("fitCategoryList"));
    QListWidget *functions = dlg.findChild<QListWidget *>(QStringLiteral("fitFunctionList"));
    QLineEdit *name = dlg.findChild<QLineEdit *>(QStringLiteral("fitUserNameEdit"));
    QLineEdit *parameters = dlg.findChild<QLineEdit *>(QStringLiteral("fitUserParametersEdit"));
    QTextEdit *formula = dlg.findChild<QTextEdit *>(QStringLiteral("fitUserFormulaEdit"));
    QTextEdit *shown = dlg.findChild<QTextEdit *>(QStringLiteral("fitFormulaView"));
    QTableWidget *table = dlg.findChild<QTableWidget *>(QStringLiteral("fitParamsTable"));

    UserFit223(ApplicationWindow *mw, Graph *g, const QStringList &saved = QStringList())
        : dlg(mw)
    {
        dlg.setAttribute(Qt::WA_DontShowOnScreen, true);
        dlg.addUserFunctions(saved);
        dlg.setGraph(g);
        categories->setCurrentRow(1);
        categories->setCurrentRow(0);
    }
    void type(const QString &n, const QString &p, const QString &f)
    {
        name->setText(n);
        parameters->setText(p);
        formula->setPlainText(f);
    }
    void start(int row, double value)
    {
        table->item(row, 1)->setText(QLocale().toString(value, 'g', 15));
    }
    double value(int row) const
    {
        bool ok = false;
        const double v = QLocale().toDouble(table->item(row, 1)->text(), &ok);
        return ok ? v : std::numeric_limits<double>::quiet_NaN();
    }
    void click(const char *button)
    {
        dlg.findChild<QPushButton *>(QString::fromLatin1(button))->click();
        pump223();
    }
    QString status() const
    {
        return dlg.findChild<QLabel *>(QStringLiteral("fitStatusLabel"))->text();
    }
};

//! Peak temperature (deg C) of a desorption with Ea = 100 kJ/mol at \a rate K/min.
double kissingerPeak223(double rate)
{
    const double ea = 1e5 / 8.314462618;
    const double a = (200.0 / 3600.0) * ea / (400.0 * 400.0) * std::exp(ea / 400.0);
    double lo = 250.0, hi = 700.0;
    for (int i = 0; i < 100; ++i) {
        const double m = 0.5 * (lo + hi);
        (rate / 60.0 * ea / (m * m) > a * std::exp(-ea / m) ? lo : hi) = m;
    }
    return lo - 273.15;
}

//! TDS curves at 1, 5, 20 and 30 K/min, one column each, on a grid of \a step K.
Table *tdsTable223(ApplicationWindow *app, const QString &name, double step, double noise)
{
    const int n = int(250.0 / step) + 1;
    Table *t = app->newTable(name, n, 5);
    t->setHeader(QStringList{ "T", "F_1Kmin", "F_5Kmin", "F_20Kmin", "F_30Kmin" });
    std::mt19937 rng(4);
    const double rates[4] = { 1.0, 5.0, 20.0, 30.0 };
    for (int c = 0; c < 4; ++c) {
        const double peak = kissingerPeak223(rates[c]);
        for (int i = 0; i < n; ++i) {
            const double x = 30.0 + step * i;
            const double u = (x - peak) / 25.0;
            double gauss = -6.0;
            for (int k = 0; k < 12; ++k)
                gauss += rng() / 4294967296.0;
            t->setCell(i, 0, x);
            t->setCell(i, c + 1, std::exp(-0.5 * u * u) + noise * gauss);
        }
    }
    app->activateSubWindow(t);
    pump223();
    return t;
}

//! Runs the Kissinger dialog on the active table; \a change gets the list of the TDS columns and
//! the field of the heating rates. Returns the (rate, peak in deg C) pairs of the result.
std::vector<std::pair<double, double>>
runKissinger223(ApplicationWindow *app, const std::function<void(QListWidget *, QLineEdit *)> &change,
                QStringList *messages, QString *ratesShown = nullptr)
{
    const QList<MyWidget *> before = app->windowsList();
    QPointer<QDialog> seen;
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, &timer, [&]() {
        auto *dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (auto *box = qobject_cast<QMessageBox *>(dlg)) {
            *messages << box->text();
            box->reject();
            return;
        }
        if (!dlg || dlg == seen)
            return;
        seen = dlg;
        QListWidget *columns = dlg->findChildren<QListWidget *>().value(0);
        QLineEdit *rates = nullptr;
        for (QLineEdit *e : dlg->findChildren<QLineEdit *>()) {
            if (e->text() == QLatin1String("1, 5, 20, 30"))
                rates = e;
        }
        check223(columns && columns->count() == 4 && rates, "223aa: the dialog fills in the rates");
        if (columns && rates) {
            change(columns, rates);
            if (ratesShown)
                *ratesShown = rates->text();
            dlg->accept();
        } else {
            dlg->reject();
        }
    });
    timer.start(20);
    CurveMathTools::showKissingerDialog(app);
    timer.stop();
    std::vector<std::pair<double, double>> pairs;
    for (MyWidget *w : app->windowsList()) {
        Table *t = before.contains(w) ? nullptr : qobject_cast<Table *>(w);
        const int rate = t ? t->colIndex(QStringLiteral("HeatingRateKmin")) : -1;
        const int peak = t ? t->colIndex(QStringLiteral("PeakTempC")) : -1;
        for (int i = 0; rate >= 0 && peak >= 0 && i < t->numRows(); ++i)
            pairs.emplace_back(t->cell(i, rate), t->cell(i, peak));
    }
    return pairs;
}
} // namespace

int runSuite223ReviewFitting(ApplicationWindow *mw)
{
    g223Failures = 0;
    if (!mw)
        return 1;

    // 223a: a two-sided bound must not trap the global and implicit fits: the solution inside the
    //       box is the free one, also when the first step overshoots to the other bound and when
    //       the box is so wide that the solution is close to a bound on its scale.
    {
        const int n = 41;
        Table *t = mw->newTable(QStringLiteral("T223a"), n, 5);
        check223(t != nullptr, "223a: table created");
        if (!t)
            return 1;
        for (int i = 0; i < n; ++i) {
            const double x = 0.2 * i;
            const double wiggle = 0.05 * std::sin(7.3 * i);
            const double phi = 0.15 * i;
            t->setCell(i, 0, x);
            t->setCell(i, 1, 1.0 + 5.0 * std::exp(-x / 2.0) + wiggle);
            t->setCell(i, 2, 2.0 + 3.0 * std::exp(-x / 2.0) - wiggle);
            t->setCell(i, 3, 4.0 + (2.0 + 0.2 * wiggle) * std::cos(phi));
            t->setCell(i, 4, 3.0 + (2.0 + 0.2 * wiggle) * std::sin(phi));
        }
        t->column(3)->setPlotDesignation(SciDAVis::X);
        MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1) << t->colName(2),
                                            Graph::Scatter);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check223(g && g->curves() == 2, "223a: two-curve graph created");
        if (!g || g->curves() != 2)
            return 1;
        const QStringList titles{ g->curve(0)->title().text(), g->curve(1)->title().text() };
        const double inf = std::numeric_limits<double>::infinity();
        auto near223 = [](const std::vector<double> &a, const std::vector<double> &b, double tol) {
            bool same = !a.empty() && a.size() == b.size();
            for (size_t i = 0; same && i < a.size(); ++i)
                same = std::abs(a[i] - b[i]) <= tol;
            return same;
        };

        auto globalFit = [&](double lo, double hi, double t0, std::vector<double> &res) {
            NonLinearFit nlf(mw, g);
            nlf.setSilent(true);
            nlf.setParametersList(QStringList{ "y0", "A", "t" });
            nlf.setFormula(QStringLiteral("y0+A*exp(-x/t)"));
            nlf.setInitialGuess(0, 0.5);
            nlf.setInitialGuess(1, 4.0);
            nlf.setInitialGuess(2, t0);
            if (std::isfinite(lo))
                nlf.setParameterBounds(2, lo, hi);
            const bool ok = nlf.fitGlobal(titles, QVector<bool>{ false, false, true });
            res = nlf.results();
            return ok && nlf.converged() && nlf.fitNotes().isEmpty();
        };
        std::vector<double> ref, res;
        check223(globalFit(-inf, inf, 1.5, ref), "223a: free global fit converged");
        const double boxes[][3] = { { 1.0, 2.57, 1.0 }, { 1.5, 2.57, 1.5 }, { 1.8, 2.2, 1.8 },
                                    { 1.0, 2.2, 1.0 },  { 1.0, 5.0, 5.0 },  { 0.0, 1e7, 2.5 } };
        for (const auto &b : boxes) {
            const bool ok = globalFit(b[0], b[1], b[2], res);
            std::cout << "[INFO] 223a global t in [" << b[0] << ", " << b[1] << "]: ok " << ok
                      << ", t " << (res.size() == 3 ? res[2] : -1.0) << " (free "
                      << (ref.size() == 3 ? ref[2] : -1.0) << ")\n";
            check223(ok && near223(res, ref, 1e-3),
                     "223a: bounded global fit must find the solution inside the box");
        }

        MultiLayer *mlc = mw->multilayerPlot(t, QStringList() << t->colName(4), Graph::Scatter);
        Graph *gc = mlc ? mlc->activeGraph() : nullptr;
        check223(gc && gc->curves() == 1, "223a: circle graph created");
        if (!gc || gc->curves() != 1)
            return 1;
        auto circleFit = [&](double lo, double hi, double r0, std::vector<double> &out) {
            NonLinearFit nlf(mw, gc);
            nlf.setSilent(true);
            nlf.suppressCurveOutput(true);
            if (!nlf.setDataFromCurve(gc->curve(0)->title().text(), gc))
                return false;
            const QStringList names{ "xc", "yc", "R" };
            nlf.setParametersList(names);
            if (std::isfinite(lo))
                nlf.setParameterBounds(2, lo, hi);
            const bool ok = nlf.fitImplicitODR(QStringLiteral("(x-xc)^2+(y-yc)^2-R^2"), names,
                                               QVector<double>{ 3.0, 2.0, r0 });
            out = nlf.results();
            return ok && nlf.converged() && nlf.fitNotes().isEmpty();
        };
        check223(circleFit(-inf, inf, 1.5, ref), "223a: free circle fit converged");
        const double radii[][3] = { { 1.0, 2.57, 1.0 }, { 1.9, 2.3, 1.9 }, { 1.0, 5.0, 5.0 },
                                    { 1.0, 5.0, 1.0 },  { 0.0, 1e7, 1.5 } };
        for (const auto &b : radii) {
            const bool ok = circleFit(b[0], b[1], b[2], res);
            std::cout << "[INFO] 223a circle R in [" << b[0] << ", " << b[1] << "]: ok " << ok
                      << ", R " << (res.size() == 3 ? res[2] : -1.0) << " (free "
                      << (ref.size() == 3 ? ref[2] : -1.0) << ")\n";
            check223(ok && near223(res, ref, 1e-3),
                     "223a: bounded implicit fit must find the solution inside the box");
        }
    }

    // 223b: the global fit in very wide or very narrow boxes and on very small parameters: in
    //       0..1e15 no value below 13 could be reached, 0..1e-14 counted as a fixed parameter, and
    //       the difference step 1e-12 was longer than a decay time of 2.5 fs.
    {
        const int n = 41;
        Table *t = mw->newTable(QStringLiteral("T223b"), n, 3);
        const double inf = std::numeric_limits<double>::infinity();
        const double cases[][3] = { { 1.0, 0.0, 1e15 },    { 1.0, -1e16, 1e16 },
                                    { 1e-15, -inf, inf },  { 1e-15, 0.0, 1e-14 } };
        for (const auto &c : cases) {
            const double unit = c[0];
            for (int i = 0; i < n; ++i) {
                const double x = 0.2 * i;
                t->setCell(i, 0, x * unit);
                t->setCell(i, 1, 1.0 + 5.0 * std::exp(-x / 2.5));
                t->setCell(i, 2, 2.0 + 3.0 * std::exp(-x / 2.5));
            }
            MultiLayer *ml = mw->multilayerPlot(
                    t, QStringList() << t->colName(1) << t->colName(2), Graph::Scatter);
            Graph *g = ml ? ml->activeGraph() : nullptr;
            check223(g && g->curves() == 2, "223b: two-curve graph created");
            if (!g || g->curves() != 2)
                return 1;
            NonLinearFit nlf(mw, g);
            nlf.setSilent(true);
            nlf.setParametersList(QStringList{ "y0", "A", "t" });
            nlf.setFormula(QStringLiteral("y0+A*exp(-x/t)"));
            nlf.setInitialGuess(0, 0.5);
            nlf.setInitialGuess(1, 4.0);
            nlf.setInitialGuess(2, 1.5 * unit);
            if (std::isfinite(c[1]))
                nlf.setParameterBounds(2, c[1], c[2]);
            const bool ok = nlf.fitGlobal(
                    QStringList{ g->curve(0)->title().text(), g->curve(1)->title().text() },
                    QVector<bool>{ false, false, true });
            const std::vector<double> res = nlf.results();
            const double got = res.size() == 3 ? res[2] / unit : -1.0;
            std::cout << "[INFO] 223b global t (unit " << unit << ") in [" << c[1] << ", " << c[2]
                      << "]: ok " << ok << ", t " << got << "\n";
            check223(ok && nlf.converged() && std::abs(got - 2.5) < 1e-4,
                     "223b: the global fit must find t = 2.5 units");
        }
    }

    // 223c: the result box of the tensile analysis keeps significant digits for stress in GPa
    //       (0.3 GPa for 0.323 GPa), and the figures in MPa stay as they were.
    {
        const int n = 200;
        Table *t = mw->newTable(QStringLiteral("T223c"), n, 2);
        for (const double perMPa : { 1.0, 1e-3 }) {
            t->column(0)->setUnits(QStringLiteral("%"));
            t->column(1)->setUnits(perMPa == 1.0 ? QStringLiteral("MPa") : QStringLiteral("GPa"));
            for (int i = 0; i < n; ++i) {
                const double e = 12.0 * i * i / double((n - 1) * (n - 1)); // %
                const double s = 456.0 * std::tanh(700.0 * e / 456.0);     // E = 70 GPa
                t->setCell(i, 0, e);
                t->setCell(i, 1, s * perMPa);
            }
            MultiLayer *ml =
                    mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
            Graph *g = ml ? ml->activeGraph() : nullptr;
            if (!g)
                return 1;
            const auto res = CurveMathTools::analyzeTensile(mw, g, QString());
            check223(res.valid, "223c: tensile analysis succeeded");
            QString text;
            for (int id : g->textMarkerKeys()) {
                if (Legend *l = g->textMarker(id))
                    text += l->text();
            }
            const QString want = perMPa == 1.0 ? QStringLiteral("UTS = 456.0 MPa")
                                               : QStringLiteral("UTS = 0.456 GPa");
            check223(text.contains(want), "223c: UTS digits in the result box");
        }
    }

    // 223d: the interval the FFT dialog proposes for a curve is the spacing of the table rows,
    //       also when some Y cells are blank (it is what FFT::setSampling() expects).
    {
        const int n = 60;
        Table *t = mw->newTable(QStringLiteral("T223d"), n, 2);
        for (int i = 0; i < n; ++i) {
            t->setCell(i, 0, 0.01 * i);
            if (i != 5 && i != 17 && i != 40)
                t->setCell(i, 1, std::sin(0.6 * i));
        }
        for (int row : { 5, 17, 40 })
            t->column(1)->setInvalid(row, true);
        MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check223(g && g->curve(0) && g->curve(0)->dataSize() == n - 3,
                 "223d: the curve leaves out the blank rows");
        check223(g && std::abs(FFT::sourceInterval(g->curve(0)) - 0.01) < 1e-9,
                 "223d: the source interval is the row spacing");
    }

    // 223e: the Quick Fit gadget finds the same model whatever the units of X and Y are (its lower
    //       limits for widths, decay times and heights were absolute: 1e-9, 1e-12).
    {
        struct ModelCase {
            RoiGadgetTool::QuickFitModel model;
            const char *name;
            double x0; // position or decay time in units of the X scale
            double (*y)(double);
        };
        const ModelCase cases[] = {
            { RoiGadgetTool::FitGauss, "Gauss", 8.0,
              [](double x) { return 2.0 + 10.0 * std::exp(-(x - 8.0) * (x - 8.0) / 2.42); } },
            { RoiGadgetTool::FitLorentz, "Lorentz", 8.0,
              [](double x) { return 2.0 + 10.0 / (1.0 + (x - 8.0) * (x - 8.0) / 1.3); } },
            { RoiGadgetTool::FitExpDec1, "ExpDec1", 3.0,
              [](double x) { return 1.0 + 20.0 * std::exp(-x / 3.0); } },
            { RoiGadgetTool::FitBoltzmann, "Boltzmann", 9.0,
              [](double x) { return 10.0 - 9.0 / (1.0 + std::exp((x - 9.0) / 1.1)); } },
        };
        const double scales[][2] = { { 1.0, 1.0 },     { 1e-15, 1.0 }, { 1e-9, 1.0 },
                                     { 1e9, 1.0 },     { 1.0, 1e-15 }, { 1.0, 1e-9 },
                                     { 1.0, 1e12 },    { 1e-9, 1e-12 } };
        const int n = 121;
        int serial = 0;
        for (const auto &s : scales) {
            for (const ModelCase &mc : cases) {
                Table *t = mw->newTable(QStringLiteral("T223e%1").arg(++serial), n, 2);
                double yMax = 0.0;
                for (int i = 0; i < n; ++i) {
                    const double x = 0.125 * i;
                    // a small ripple instead of noise: an exact fit would hide a wrong error
                    const double y = mc.y(x) + 0.02 * std::sin(37.0 * x);
                    yMax = std::max(yMax, y);
                    t->setCell(i, 0, x * s[0]);
                    t->setCell(i, 1, y * s[1]);
                }
                MultiLayer *ml =
                        mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Scatter);
                Graph *g = ml ? ml->activeGraph() : nullptr;
                RoiGadgetTool *roi =
                        g ? RoiGadgetTool::attachGadget(mw, g, RoiGadgetTool::QuickFit) : nullptr;
                check223(roi != nullptr, "223e: quick fit gadget attached");
                if (!roi)
                    continue;
                roi->setTargetCurve(t->colName(1));
                roi->setQuickFitModel(mc.model);
                roi->setRoiRect(QRectF(0.0, 0.0, 15.0 * s[0], 1.1 * yMax * s[1]));
                const double r2 = roi->primaryMetric();
                const double x0 = roi->secondaryMetric() / s[0];
                if (!(r2 > 0.999) || !(std::abs(x0 - mc.x0) < 0.02)) {
                    std::cout << "[INFO] 223e " << mc.name << " x*" << s[0] << " y*" << s[1]
                              << ": R2 " << r2 << ", x0 or t " << x0 << "\n";
                    check223(false, "223e: the quick fit must not depend on the units");
                }
                RoiGadgetTool::clearGadget(g);
            }
        }
        // constant data: a height of 0 leaves the other parameters free
        for (const ModelCase &mc : cases) {
            Table *t = mw->newTable(QStringLiteral("T223e%1").arg(++serial), n, 2);
            for (int i = 0; i < n; ++i) {
                t->setCell(i, 0, 0.125 * i);
                t->setCell(i, 1, 5.0);
            }
            MultiLayer *ml =
                    mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Scatter);
            Graph *g = ml ? ml->activeGraph() : nullptr;
            RoiGadgetTool *roi =
                    g ? RoiGadgetTool::attachGadget(mw, g, RoiGadgetTool::QuickFit) : nullptr;
            check223(roi != nullptr, "223e: quick fit gadget attached to constant data");
            if (!roi)
                continue;
            roi->setTargetCurve(t->colName(1));
            roi->setQuickFitModel(mc.model);
            roi->setRoiRect(QRectF(0.0, 0.0, 15.0, 6.0));
            check223(std::isfinite(roi->primaryMetric()) && std::isfinite(roi->secondaryMetric()),
                     "223e: finite results for constant data");
            check223(roi->summaryText().contains(QStringLiteral("Not converged"))
                             || roi->summaryText().contains(QString::fromUtf8("未収束")),
                     "223e: constant data do not determine the position or the width");
            RoiGadgetTool::clearGadget(g);
        }
    }

    // 223f: the Exp/Lin plugin accepts values above 1e15 (1/y is then below 1e-15); only a zero
    //       denominator has no value.
    {
        // built with this program (scidavis/CMakeLists.txt)
        QLibrary lib(QCoreApplication::applicationDirPath()
                     + QStringLiteral("/../fitPlugins/explin/explin"));
        if (lib.load()) {
            using EvalFn = double (*)(double, double *);
            auto eval = reinterpret_cast<EvalFn>(lib.resolve("function_eval"));
            check223(eval != nullptr, "223f: function_eval found");
            double params[3] = { 0.5, 2e-18, 1e-18 };
            const double want = std::exp(-0.5) / 3e-18;
            check223(eval && std::abs(eval(1.0, params) / want - 1.0) < 1e-12,
                     "223f: the plugin has a value for a small denominator");
            double zero[3] = { 0.5, 0.0, 1.0 };
            check223(eval && std::isnan(eval(0.0, zero)), "223f: no value at the pole");
        } else {
            check223(false, "223f: the explin plugin is missing");
        }
    }

    const QVariant nonInteractive = qApp->property("torigraph_noninteractive");
    qApp->setProperty("torigraph_noninteractive", false);
    // 223g: the peak dialog takes the tail of the EMG profile in X units of any size (its box ended
    //       at 0.05 and 10, and 1.2 was the default for every X axis), and finds one by itself.
    for (double unit : { 1e-7, 1.0, 1e4 }) {
        const int n = 201;
        const double sigma = 0.4 * unit, tau = 0.6 * unit, xc = 3.0 * unit;
        Table *t = mw->newTable(QStringLiteral("T223g%1").arg(unit), n, 2);
        for (int i = 0; i < n; ++i) {
            const double x = 0.05 * unit * i;
            const double z = (sigma / tau - (x - xc) / sigma) / std::sqrt(2.0);
            t->setCell(i, 0, x);
            t->setCell(i, 1, 100.0
                                     * std::exp(0.5 * sigma * sigma / (tau * tau) - (x - xc) / tau)
                                     * std::erfc(z));
        }
        MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Line);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check223(g && g->curves() == 1, "223g: graph created");
        if (!g || g->curves() != 1)
            return 1;
        for (bool automatic : { false, true }) {
            mw->activateSubWindow(ml); // the first fit leaves its report active
            const int curvesBefore = g->curves();
            mw->showPeakAnalyzerDialog(int(MultiPeakFit::EMG));
            QApplication::processEvents();
            QDoubleSpinBox *box = nullptr;
            QDialog *dlg = nullptr;
            for (QDialog *d : mw->findChildren<QDialog *>()) {
                if (d->isVisible() && (box = d->findChild<QDoubleSpinBox *>("peakTailTauSpin"))) {
                    dlg = d;
                    break;
                }
            }
            check223(box != nullptr, "223g: box of the tail in the peak dialog");
            if (!box)
                break;
            check223(box->text() == QApplication::translate("ApplicationWindow", "Auto"),
                     "223g: the tail is automatic at first");
            if (!automatic) {
                box->setValue(tau);
                check223(box->value() == tau, "223g: the box keeps the tail");
            }
            dlg->accept();
            QApplication::processEvents();
            // the sum curve against the data (peak height about 100)
            double error = 1e300;
            for (int c = curvesBefore; c < g->curves(); ++c) {
                const QwtPlotCurve *fit = g->curve(c);
                double worst = 0.0;
                for (int k = 0; fit && k < fit->dataSize(); ++k) {
                    const double pos = fit->x(k) / (0.05 * unit);
                    const int i = std::max(0, std::min(n - 2, int(pos)));
                    const double y = t->cell(i, 1) + (pos - i) * (t->cell(i + 1, 1) - t->cell(i, 1));
                    worst = std::max(worst, std::abs(fit->y(k) - y));
                }
                if (fit && fit->dataSize() > 10)
                    error = std::min(error, worst);
            }
            std::cout << "[INFO] 223g X unit " << unit << (automatic ? ", automatic" : ", given")
                      << " tail: largest difference " << error << "\n";
            check223(error < (automatic ? 10.0 : 2.0), "223g: the EMG follows the peak");
        }
    }
    qApp->setProperty("torigraph_noninteractive", nonInteractive);

    // 223h: implicit fits without a solution of their own: the angle of an exact circle, a circle
    //       through exact points, a start on the other side of a data point, too few points.
    {
        auto points = [&](const char *name, int n, double noise) -> Graph * {
            Table *t = mw->newTable(QString::fromLatin1(name), n, 2);
            for (int i = 0; i < n; ++i) {
                const double v = 2.0 * 3.14159265358979323846 * i / n;
                const double r = 1.0 + noise * std::sin(37.0 * i);
                t->setCell(i, 0, 2.0 + r * std::cos(v));
                t->setCell(i, 1, 1.0 + r * std::sin(v));
            }
            MultiLayer *ml =
                    mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Scatter);
            return ml ? ml->activeGraph() : nullptr;
        };
        const QString circle = QStringLiteral("(x-a)^2+(y-b)^2-r^2");
        const QStringList abr = { QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("r") };
        const QString ellipse = QStringLiteral(
                "(((x-xc)*cos(theta)+(y-yc)*sin(theta))/a)^2"
                "+((-(x-xc)*sin(theta)+(y-yc)*cos(theta))/b)^2-1");
        const QStringList five = { QStringLiteral("xc"), QStringLiteral("yc"), QStringLiteral("a"),
                                   QStringLiteral("b"), QStringLiteral("theta") };
        auto fit = [&](NonLinearFit &nlf, Graph *g, const QString &expr, const QStringList &names,
                       const QVector<double> &start) {
            nlf.suppressCurveOutput(true);
            return g && nlf.setDataFromCurve(g->curve(0)->title().text(), g)
                    && nlf.fitImplicitODR(expr, names, start);
        };
        Graph *four = points("T223h4", 4, 0.0);
        Graph *eight = points("T223h8", 8, 0.0);
        Graph *noisy = points("T223hn", 12, 0.02);
        {
            NonLinearFit nlf(mw, eight);
            check223(fit(nlf, eight, ellipse, five, { 2.1, 1.1, 1.1, 0.9, 0.1 }),
                     "223h: ellipse on an exact circle");
            check223(!nlf.converged() && std::abs(nlf.results()[4]) < 10.0
                             && std::isnan(nlf.parameterStdError(4))
                             && std::abs(nlf.results()[2] - 1.0) < 1e-6
                             && std::isfinite(nlf.parameterStdError(2)),
                     "223h: a circle has axes but no angle");
        }
        {
            NonLinearFit nlf(mw, four);
            check223(fit(nlf, four, circle, abr, { 1.0, 0.5, 1.0 }) && nlf.converged()
                             && std::abs(nlf.results()[0] - 2.0) < 1e-9,
                     "223h: four exact points determine a circle");
        }
        {
            NonLinearFit nlf(mw, noisy);
            check223(fit(nlf, noisy, circle, abr, { 1.0, 0.5, 1.2 }) && nlf.converged()
                             && std::abs(nlf.results()[0] - 2.0) < 0.03
                             && std::abs(nlf.results()[1] - 1.0) < 0.03,
                     "223h: the centre gets past a data point");
        }
        {
            NonLinearFit nlf(mw, four);
            check223(!fit(nlf, four, ellipse, five, { 2.0, 1.0, 1.0, 1.0, 0.0 })
                             && !nlf.converged()
                             && nlf.convergenceMessage().contains(QStringLiteral("5")),
                     "223h: too few points are named");
        }
    }

    // 223i: a value is shown down to the second digit of its standard error: a peak at 1580.37 with
    //       an error of 0.004 was written as "1580" (4 digits). The covariance matrix is stored
    //       exactly.
    {
        const int n = 121;
        Table *t = mw->newTable(QStringLiteral("T223i"), n, 2);
        for (int i = 0; i < n; ++i) {
            const double x = 1560.0 + 0.5 * i;
            const double u = (x - 1580.37) / 4.2;
            t->setCell(i, 0, x);
            t->setCell(i, 1, 20.0 + 1234.5 * std::exp(-4.0 * std::log(2.0) * u * u)
                               + 3.0 * std::sin(37.0 * i));
        }
        MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Scatter);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check223(g != nullptr, "223i: graph created");
        if (!g)
            return 1;
        // Value and error after "name = ", "name peak centre = " and the like
        auto shown = [](const QString &text, const QString &pattern, double &value, double &error) {
            const QRegularExpressionMatch m =
                    QRegularExpression(pattern
                                       + QString::fromUtf8("([-0-9.e]+) *(?:±|\\+/-) *([-0-9.e]+)"))
                            .match(text);
            value = m.captured(1).toDouble();
            error = m.captured(2).toDouble();
            return m.hasMatch();
        };
        auto checkShown = [&](const QString &text, const QString &pattern, double value, double se,
                              const char *what) {
            double v = 0.0, e = 0.0;
            const bool found = shown(text, pattern, v, e);
            if (!found || !(std::abs(v - value) <= 0.1 * se) || !(std::abs(e - se) <= 0.05 * se)) {
                std::cout << "[INFO] 223i want " << value << " +/- " << se << " in\n"
                          << text.toStdString() << "\n";
                check223(false, what);
            }
        };

        const QString logBefore = mw->logInfo;
        const bool writeLog = mw->writeFitResultsToLog;
        mw->writeFitResultsToLog = true;
        GaussFit fit(mw, g);
        check223(fit.setDataFromCurve(g->curve(0)->title().text(), g), "223i: data set");
        fit.fit();
        mw->writeFitResultsToLog = writeLog;
        const double xc = fit.results()[1], se = fit.parameterStdError(1);
        check223(fit.converged() && std::abs(xc - 1580.37) < 0.05 && se > 1e-4 && se < 0.1,
                 "223i: the fit itself");
        const QString log = mw->logInfo.mid(logBefore.size());
        checkShown(log, QStringLiteral("xc \\([^\n]*\\) = "), xc, se, "223i: results log");
        const QRegularExpressionMatch ci =
                QRegularExpression(QStringLiteral("xc \\([^\n]*\\[([0-9.]+), ([0-9.]+)\\]")).match(log);
        double lo = 0.0, hi = 0.0;
        check223(fit.parameterConfidenceInterval(1, 0.95, &lo, &hi) && ci.hasMatch()
                         && std::abs(ci.captured(1).toDouble() - lo) < 0.1 * se
                         && std::abs(ci.captured(2).toDouble() - hi) < 0.1 * se,
                 "223i: confidence limits in the results log");
        checkShown(log, QStringLiteral("\n1\t"), xc, se, "223i: peak list in the results log");
        checkShown(fit.formatFitSummaryBoxText(), QStringLiteral("xc = "), xc, se,
                   "223i: summary box");
        checkShown(fit.legendInfo(), QStringLiteral("xc = "), xc, se, "223i: legend text");
        {
            GaussFit fixed(mw, g);
            fixed.suppressCurveOutput(true);
            check223(fixed.setDataFromCurve(g->curve(0)->title().text(), g), "223i: data set 2");
            fixed.setParameterFixed(1, true);
            fixed.setInitialGuess(1, 1580.3712);
            fixed.fit();
            check223(fixed.formatFitSummaryBoxText().contains(QStringLiteral("xc = 1580.3712 ")),
                     "223i: a fixed value is shown as it was given");
        }
        Matrix *cov = fit.covarianceMatrix(QStringLiteral("Cov223i"));
        check223(cov && std::abs(cov->cell(1, 1) / (se * se) - 1.0) < 1e-12,
                 "223i: covariance matrix without rounding");

        RoiGadgetTool *roi = RoiGadgetTool::attachGadget(mw, g, RoiGadgetTool::QuickFit);
        check223(roi != nullptr, "223i: quick fit gadget attached");
        if (roi) {
            roi->setTargetCurve(t->colName(1));
            roi->setQuickFitModel(RoiGadgetTool::FitGauss);
            roi->setRoiRect(QRectF(1560.0, 0.0, 60.0, 1400.0));
            checkShown(roi->summaryText(), QStringLiteral("xc = "), xc, se, "223i: quick fit gadget");
            RoiGadgetTool::clearGadget(g);
        }
    }

    // 223j: numbers in text columns. With a decimal comma locale "0.125" was read as 125 (the point
    //       as a separator of thousands).
    {
        struct TableReader : Filter
        {
            using Filter::tableSample;
        };
        const QLocale before;
        for (const char *name : { "de_DE", "ja_JP" }) {
            QLocale loc { QString::fromLatin1(name) };
            loc.setNumberOptions(loc.numberOptions() | QLocale::OmitGroupSeparator);
            QLocale::setDefault(loc);
            const bool comma = loc.decimalPoint() == QLatin1Char(',');
            Table *t = mw->newTable(QStringLiteral("T223j%1").arg(QLatin1String(name)), 40, 2);
            t->column(0)->setColumnMode(SciDAVis::ColumnMode::Text);
            for (int i = 0; i < 40; ++i) {
                QString text = QString::number(1.0 + 0.125 * i, 'f', 3);
                if (comma && i % 2)
                    text.replace(QLatin1Char('.'), QLatin1Char(','));
                t->column(0)->setTextAt(i, text);
                t->setCell(i, 1, (i + (i % 7)) > 22 ? 1.0 : 0.0);
            }
            bool same = true;
            for (int i = 0; i < 40; ++i)
                same = same && std::abs(TableReader::tableSample(t, i, 0) - (1.0 + 0.125 * i)) < 1e-12;
            check223(same, "223j: text cells read by an analysis");
            const auto fit = PiecewiseAndRobustFit::runLogisticRegression(
                    mw, t, t->colName(1), QStringList() << t->colName(0), true);
            Table *numbers = mw->newTable(QStringLiteral("N223j%1").arg(QLatin1String(name)), 40, 2);
            for (int i = 0; i < 40; ++i) {
                numbers->setCell(i, 0, 1.0 + 0.125 * i);
                numbers->setCell(i, 1, t->cell(i, 1));
            }
            const auto want = PiecewiseAndRobustFit::runLogisticRegression(
                    mw, numbers, numbers->colName(1), QStringList() << numbers->colName(0), true);
            check223(want.betas.size() == 2 && fit.betas.size() == 2
                             && std::abs(fit.betas[1] - want.betas[1]) < 1e-9,
                     "223j: logistic regression on a text column");
            Table *pie = mw->newTable(QStringLiteral("P223j%1").arg(QLatin1String(name)), 2, 2);
            pie->column(1)->setColumnMode(SciDAVis::ColumnMode::Text);
            pie->column(1)->setTextAt(0, QStringLiteral("0.125"));
            pie->column(1)->setTextAt(1, QStringLiteral("0.375"));
            MultiLayer *ml = mw->newGraph(QStringLiteral("GP223j%1").arg(QLatin1String(name)));
            Graph *g = ml ? ml->activeGraph() : nullptr;
            if (g)
                g->plotPie(pie, pie->colName(1), 0, 1);
            const QwtPlotCurve *slices = (g && g->curves() == 1) ? g->curve(0) : nullptr;
            check223(slices && slices->dataSize() == 2 && std::abs(slices->x(0) - 0.125) < 1e-12
                             && std::abs(slices->x(1) - 0.375) < 1e-12,
                     "223j: pie slices from a text column");
        }
        QLocale::setDefault(before);
    }

    // 223k: the report of a robust fit leaves cells without a value empty (they were 0, and the
    //       quantile 0.5 for a fit that has none).
    {
        Table *t = mw->newTable(QStringLiteral("T223k"), 12, 2);
        for (int i = 0; i < 12; ++i) {
            t->setCell(i, 0, i);
            t->setCell(i, 1, 2.0 * i + std::sin(37.0 * i));
        }
        MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Scatter);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        for (bool quantile : { false, true }) {
            const auto fit = PiecewiseAndRobustFit::fitRobustOrQuantileLinear(
                    mw, g, t->colName(1),
                    quantile ? PiecewiseAndRobustFit::QuantileReg
                             : PiecewiseAndRobustFit::TukeyBisquare,
                    0.25);
            Table *r = fit.reportTable;
            check223(r && r->numRows() == 6, "223k: report table");
            if (!r)
                continue;
            bool empty = true;
            for (int row = 2; row < 6; ++row)
                empty = empty && r->column(2)->isInvalid(row);
            check223(empty && !r->column(2)->isInvalid(0) && !r->column(2)->isInvalid(1),
                     "223k: standard errors only where there are any");
            check223(quantile ? r->cell(4, 1) == 0.25 : r->column(1)->isInvalid(4),
                     "223k: the quantile only for a quantile regression");
        }
    }

    // 223l: undo and reopening calculate a fit curve again from its formula: it must give back the
    //       curve that was drawn, also at positions that are large against the width of the peak
    //       (the parameters were written with 4 digits), and each logistic curve its own formula.
    {
        const int n = 121;
        Table *t = mw->newTable(QStringLiteral("T223l"), n, 4);
        for (int i = 0; i < n; ++i) {
            const double x = 1560.0 + 0.5 * i;
            const double u = (x - 1580.37) / 4.2;
            const double y = 20.0 + 1234.5 * std::exp(-4.0 * std::log(2.0) * u * u);
            t->setCell(i, 0, x);
            t->setCell(i, 1, y + 3.0 * std::sin(37.0 * i));
            t->setCell(i, 2, 0.5 * y + 3.0 * std::cos(41.0 * i));
            t->setCell(i, 3, (i + 11 * (i % 7)) > 90 ? 1.0 : 0.0);
        }
        auto givenBack = [](Graph *g, int first, int want, const char *what) {
            check223(g && g->curves() == first + want, what);
            for (int k = first; g && k < g->curves(); ++k) {
                auto *fc = dynamic_cast<FunctionCurve *>(g->curve(k));
                check223(fc != nullptr, what);
                if (!fc)
                    continue;
                const int points = fc->dataSize();
                std::vector<double> x, y;
                double size = 0.0;
                for (int i = 0; i < points; ++i) {
                    x.push_back(fc->x(i));
                    y.push_back(fc->y(i));
                    size = std::max(size, std::abs(fc->y(i)));
                }
                check223(fc->loadData(points) && fc->dataSize() == points, what);
                double off = 0.0;
                for (int i = 0; i < points && i < fc->dataSize(); ++i)
                    off = std::max(off, std::abs(fc->y(i) - y[size_t(i)]));
                if (!(off <= 1e-9 * size)) {
                    std::cout << "[INFO] 223l " << fc->title().text().toStdString() << ": off by "
                              << off << " of " << size << "\n";
                    check223(false, what);
                }
            }
        };
        MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1) << t->colName(2),
                                            Graph::Scatter);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check223(g && g->curves() == 2, "223l: graph created");
        if (!g)
            return 1;
        {
            NonLinearFit nlf(mw, g);
            check223(nlf.setBuiltInModel(QStringLiteral("Gauss"))
                             && nlf.setDataFromCurve(g->curve(0)->title().text(), g),
                     "223l: model set");
            nlf.guessInitialValues();
            check223(nlf.fitGlobal(g->curvesList(), QVector<bool>{ false, false, false, false }),
                     "223l: global fit");
            givenBack(g, 2, 2, "223l: curves of the global fit");
        }
        const auto logit = PiecewiseAndRobustFit::runLogisticRegression(
                mw, t, t->colName(3), QStringList() << t->colName(0), true);
        givenBack(logit.probGraph ? logit.probGraph->activeGraph() : nullptr, 1, 4,
                  "223l: curves of the logistic regression");
    }

    // 223m: a drawn fit curve reaches the height of a peak that is narrow against the range (its
    //       100 even points fell beside the peak): all peaks of a sum, single fits with bands, the
    //       global fit, a log10 X axis, the quick fit gadget. Wide peaks keep the points asked for.
    {
        const int n = 3001;
        const double peaks[4][3] = { { 38.47, 5000.0, 0.15 },
                                     { 44.72, 2300.0, 0.15 },
                                     { 65.10, 60.0, 0.17 },
                                     { 78.23, 1500.0, 0.18 } };
        const auto gauss = [](double x, const double *p) {
            const double u = (x - p[0]) / p[2];
            return p[1] * std::exp(-4.0 * std::log(2.0) * u * u);
        };
        Table *t = mw->newTable(QStringLiteral("T223m"), n, 4);
        for (int i = 0; i < n; ++i) {
            const double x = 30.0 + 0.02 * i;
            double sum = 200.0;
            for (const auto &p : peaks)
                sum += gauss(x, p);
            const double wide[3] = { 60.0, 1000.0, 12.0 };
            t->setCell(i, 0, x);
            t->setCell(i, 1, sum);
            t->setCell(i, 2, 200.0 + gauss(x, peaks[1]));
            t->setCell(i, 3, 200.0 + gauss(x, wide));
        }
        // Largest Y of a curve within 1 of x0
        const auto top = [](const QwtPlotCurve *c, double x0) {
            double y = -std::numeric_limits<double>::infinity();
            for (int i = 0; c && i < c->dataSize(); ++i) {
                if (std::abs(c->x(i) - x0) < 1.0)
                    y = std::max(y, c->y(i));
            }
            return y;
        };
        const auto reaches = [&](const QwtPlotCurve *c, double x0, double height, const char *what) {
            const double y = top(c, x0) - 200.0;
            if (!(std::abs(y - height) <= 0.015 * height)) {
                std::cout << "[INFO] " << what << ": " << y << " of " << height << " with "
                          << (c ? c->dataSize() : 0) << " points\n";
                check223(false, what);
            }
        };
        const auto plot = [&](int col, bool logX = false) -> Graph * {
            MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(col), Graph::Line);
            Graph *g = ml ? ml->activeGraph() : nullptr;
            check223(g && g->curves() == 1, "223m: graph created");
            if (g && logX)
                g->setScale(QwtPlot::xBottom, 30.0, 90.0, 0.0, 5, 5, 1); // 1 = Log10
            return g;
        };
        if (Graph *g = plot(1)) {
            MultiPeakFit fit(mw, g, MultiPeakFit::Gauss, 4);
            check223(fit.setDataFromCurve(g->curve(0)->title().text(), g), "223m: data of the sum");
            double start[13];
            for (int k = 0; k < 4; ++k) {
                start[3 * k] = 1.05 * peaks[k][1] * peaks[k][2]; // area, centre, width
                start[3 * k + 1] = peaks[k][0];
                start[3 * k + 2] = 0.85 * peaks[k][2];
            }
            start[12] = 200.0;
            fit.setInitialGuesses(start);
            fit.generateFunction(true, 100);
            fit.fit();
            check223(fit.converged() && g->curves() == 6, "223m: fit of four peaks");
            for (int k = 0; k < 4 && g->curves() == 6; ++k) {
                reaches(g->curve(1), peaks[k][0], peaks[k][1], "223m: total curve of the peak fit");
                reaches(g->curve(2 + k), peaks[k][0], peaks[k][1], "223m: curve of one peak");
            }
            check223(fit.settings(false).value(QStringLiteral("points")).toInt() == 100,
                     "223m: the number of points in the settings stays");
            // calculated again from the formula (undo, reopening)
            if (auto *fc = dynamic_cast<FunctionCurve *>(g->curve(1))) {
                fc->loadData(fc->dataSize());
                reaches(fc, peaks[0][0], peaks[0][1], "223m: total curve calculated again");
            }
        }
        for (bool logX : { false, true }) {
            Graph *g = plot(2, logX);
            if (!g)
                continue;
            GaussFit fit(mw, g);
            check223(fit.setDataFromCurve(g->curve(0)->title().text(), g), "223m: data of one peak");
            fit.generateFunction(true, 100);
            fit.enableConfidenceBand(true, 0.95);
            fit.fit();
            check223(g->curves() == 4, "223m: Gauss fit with a band");
            for (int k = 1; k < g->curves(); ++k)
                reaches(g->curve(k), peaks[1][0], peaks[1][1], "223m: Gauss fit and its band");
        }
        if (Graph *g = plot(2)) {
            NonLinearFit nlf(mw, g);
            check223(nlf.setBuiltInModel(QStringLiteral("Gauss"))
                             && nlf.setDataFromCurve(g->curve(0)->title().text(), g),
                     "223m: model set");
            nlf.guessInitialValues();
            check223(nlf.fitGlobal(g->curvesList(), QVector<bool>{ false, false, false, false })
                             && g->curves() == 2,
                     "223m: global fit");
            reaches(g->curve(g->curves() - 1), peaks[1][0], peaks[1][1], "223m: global fit curve");
            std::vector<double> x, y;
            check223(nlf.evaluatePreviewCurve(x, y, 200) && !y.empty()
                             && *std::max_element(y.begin(), y.end()) > 2000.0,
                     "223m: preview of the start values");
        }
        if (Graph *g = plot(2)) {
            RoiGadgetTool *roi = RoiGadgetTool::attachGadget(mw, g, RoiGadgetTool::QuickFit);
            check223(roi != nullptr, "223m: quick fit gadget attached");
            if (roi) {
                roi->setTargetCurve(t->colName(2));
                roi->setQuickFitModel(RoiGadgetTool::FitGauss);
                roi->setRoiRect(QRectF(30.0, 0.0, 60.0, 3000.0));
                roi->keepFittedCurveOnGraph();
                check223(roi->primaryMetric() > 0.999 && g->curves() == 2,
                         "223m: curve of the quick fit kept");
                reaches(g->curve(g->curves() - 1), peaks[1][0], peaks[1][1],
                        "223m: curve of the quick fit");
                RoiGadgetTool::clearGadget(g);
            }
        }
        if (Graph *g = plot(3)) {
            GaussFit fit(mw, g);
            check223(fit.setDataFromCurve(g->curve(0)->title().text(), g), "223m: wide peak");
            fit.generateFunction(true, 100);
            fit.fit();
            check223(g->curves() == 2 && g->curve(1)->dataSize() == 100,
                     "223m: a wide peak keeps the 100 points");
        }
    }

    // 223n: a deleted result curve is not drawn again by the next change of the data. The result
    //       sheet of the link goes on, and undoing the deletion brings the curve back to life.
    {
        Table *t = nullptr;
        MultiLayer *ml = linePlot223(mw, QStringLiteral("T223n"), &t);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check223(g != nullptr, "223n: graph");
        if (g) {
            RecalcManager *mgr = RecalcManager::instance(mw);
            const QString src = g->curve(0)->title().text();
            mw->analyzeCurve(g, QStringLiteral("fitLinear"), src);
            pump223();
            check223(g->curves() == 2 && mgr->linkIds(g).size() == 1, "223n: fit with a link");
            Table *sheet = mgr->linkIds(g).isEmpty() ? nullptr
                                                     : mgr->linkResultTable(mgr->linkIds(g).first());
            g->removeCurve(1);
            ml->undoStack()->clear();
            scaleY223(t, 5.0);
            check223(g->curves() == 1, "223n: deleted fit curve stays deleted");
            check223(!sheet || std::abs(sheet->cell(1, 1) - 5.0) < 1e-6,
                     "223n: result sheet still follows the data");
            RecalcManager::repeatForAllCurves(mw, g, RecalcManager::OpNormalize);
            pump223();
            check223(g->curves() == 2, "223n: normalised curve");
            const QString norm = g->curves() == 2 ? g->curve(1)->title().text() : QString();
            const QString before = ml->captureUndoSnapshot();
            g->removeCurve(1);
            ml->pushUndoSnapshot(QStringLiteral("Delete"), before);
            scaleY223(t, 3.0);
            check223(g->curves() == 1, "223n: deleted normalised curve stays deleted");
            ml->undoStack()->undo();
            pump223();
            g = ml->activeGraph();
            check223(g && g->curves() == 2, "223n: undo brings the curve back");
            t->setCell(9, 1, 60.0);
            pump223();
            check223(g && g->curves() == 2 && std::abs(g->curve(1)->y(4) - (15.0 - 3.0) / (60.0 - 3.0)) < 1e-6,
                     "223n: the curve that came back follows the data");
        }
    }

    // 223n (2): the same for a fit with a confidence band, of which only a part is deleted.
    {
        Table *t = nullptr;
        MultiLayer *ml = linePlot223(mw, QStringLiteral("T223nb"), &t);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check223(g != nullptr, "223n: graph of the fit with a band");
        if (g) {
            RecalcManager *mgr = RecalcManager::instance(mw);
            const QString src = g->curve(0)->title().text();
            LinearFit fit(mw, g);
            check223(fit.setDataFromCurve(src, g), "223n: data of the fit with a band");
            fit.enableConfidenceBand(true, 0.95);
            const QVariantMap params{ { QStringLiteral("fit"), fit.settings(false) },
                                      { QStringLiteral("confBand"), true } };
            fit.fit();
            check223(g->curves() == 4, "223n: fit line and two band limits");
            const QStringList titles = g->curvesList();
            const int id = mgr->registerLink(mw, g, t, src, titles.value(1),
                                             RecalcManager::OpLinearFit, params);
            mgr->setLinkExtraCurveTitles(id, titles.mid(2));
            scaleY223(t, 5.0);
            check223(g->curves() == 4 && std::abs(topOf223(g, 1) - 50.0) < 1e-6,
                     "223n: fit with a band calculated again");
            const QStringList now = g->curvesList();
            for (int k = 1; k < now.size(); ++k) {
                if (!now.at(k).endsWith(QLatin1String("Upper"))
                    && !now.at(k).endsWith(QLatin1String("Lower")))
                    g->removeCurve(g->curveIndex(now.at(k)));
            }
            check223(g->curves() == 3, "223n: fit line deleted, band kept");
            scaleY223(t, 7.0);
            check223(g->curves() == 3 && std::abs(topOf223(g, 1) - 70.0) < 1e-6
                             && std::abs(topOf223(g, 2) - 70.0) < 1e-6,
                     "223n: only the band follows the data");
            g->removeCurve(2);
            scaleY223(t, 9.0);
            check223(g->curves() == 2 && std::abs(topOf223(g, 1) - 90.0) < 1e-6,
                     "223n: only one limit of the band is left");
            g->removeCurve(1);
            scaleY223(t, 3.0);
            check223(g->curves() == 1, "223n: nothing is drawn again");
        }
    }

    // 223o: a duplicated graph keeps the links of its fits and curves, without writing to the
    //       result sheets of the original.
    {
        Table *t = nullptr;
        MultiLayer *ml = linePlot223(mw, QStringLiteral("T223o"), &t);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check223(g != nullptr, "223o: graph");
        if (g) {
            RecalcManager *mgr = RecalcManager::instance(mw);
            mw->analyzeCurve(g, QStringLiteral("fitLinear"), g->curve(0)->title().text());
            RecalcManager::repeatForAllCurves(mw, g, RecalcManager::OpNormalize);
            pump223();
            const int links = mgr->linkIds(g).size();
            const int curves = g->curves();
            auto *copy = qobject_cast<MultiLayer *>(mw->clone(ml));
            Graph *g2 = copy ? copy->activeGraph() : nullptr;
            check223(links >= 2 && g2 && mgr->linkIds(g2).size() == links,
                     "223o: the copy has the links");
            if (g2) {
                for (int id : mgr->linkIds(g2))
                    check223(!mgr->linkResultTable(id), "223o: the copy shares no result sheet");
                scaleY223(t, 5.0);
                check223(g->curves() == curves && g2->curves() == curves, "223o: number of curves");
                for (int i = 0; i < curves && i < g2->curves(); ++i)
                    check223(std::abs(topOf223(g2, i) - topOf223(g, i)) < 1e-6,
                             "223o: curves of the copy follow the data");
                check223(std::abs(topOf223(g2, 1) - 50.0) < 1e-6, "223o: fit line of the copy");
                check223(g2->textMarkerKeys().size() == g->textMarkerKeys().size(),
                         "223o: text boxes of the copy");
                bool newValue = false;
                for (int key : g2->textMarkerKeys()) {
                    if (Legend *l = g2->textMarker(key))
                        newValue = newValue || l->text().contains(QStringLiteral("A = 5"));
                }
                check223(newValue, "223o: result box of the copy");
            }
        }
    }

    // 223p: a normalised curve of an appended project with equal names is still replaced by its
    //       own new result (its hidden helper table gets a new name on the way).
    {
        QTemporaryDir tmp;
        const QString path = tmp.path() + QStringLiteral("/p223.sciprj");
        auto fill = [](ApplicationWindow *app) {
            Table *t = nullptr;
            MultiLayer *ml = linePlot223(app, QStringLiteral("T223p"), &t);
            if (ml)
                RecalcManager::repeatForAllCurves(app, ml->activeGraph(), RecalcManager::OpNormalize);
            pump223();
            return ml;
        };
        auto *b = new ApplicationWindow();
        fill(b);
        QFile f(path);
        check223(f.open(QIODevice::WriteOnly) && f.write(b->saveProjectToByteArray()) > 0,
                 "223p: project saved");
        f.close();
        delete b;
        auto *a = new ApplicationWindow();
        MultiLayer *own = fill(a);
        a->appendProject(path);
        pump223();
        MultiLayer *added = nullptr;
        for (MyWidget *w : a->windowsList()) {
            auto *ml = qobject_cast<MultiLayer *>(w);
            if (ml && ml != own)
                added = ml;
        }
        Graph *g = added ? added->activeGraph() : nullptr;
        Table *src = g ? RecalcManager::sourceTableForCurve(g, g->curve(0)->title().text()) : nullptr;
        check223(own && g && g->curves() == 2 && src, "223p: graph appended");
        if (g && src) {
            src->setCell(9, 1, 100.0);
            pump223();
            check223(g->curves() == 2, "223p: no second normalised curve");
            check223(std::abs(g->curve(1)->y(4) - (9.9 - 1.9) / (100.0 - 1.9)) < 1e-6,
                     "223p: normalised curve follows the data");
            check223(own->activeGraph()->curves() == 2, "223p: own graph untouched");
        }
        delete a;
    }

    // 223q: undo and redo of a fit take and bring back the curve, the band, the result box and the
    //       Y range together, and the first undo acts on the graph.
    {
        const ApplicationWindow::UiStyle style = mw->uiStyle();
        mw->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false); // with a hidden sheet for the results
        for (const QString &fit : { QStringLiteral("fitLinear"), QStringLiteral("fitGauss") }) {
            Table *t = nullptr;
            MultiLayer *ml = linePlot223(mw, QStringLiteral("T223q_") + fit, &t);
            Graph *g = ml ? ml->activeGraph() : nullptr;
            check223(g != nullptr, "223q: graph");
            if (!g)
                continue;
            if (fit == QLatin1String("fitGauss")) {
                for (int i = 0; i < 10; ++i)
                    t->setCell(i, 1, 1.0 + 100.0 * std::exp(-0.5 * (i - 4.5) * (i - 4.5)));
                pump223();
            }
            const double upper0 = upperY223(g);
            const int texts0 = g->textMarkerKeys().size();
            ml->undoStack()->clear();
            mw->project()->undoStack()->clear(); // a full stack drops an old step for a new one
            const int step0 = mw->project()->undoStack()->index();
            mw->analyzeCurve(g, fit, g->curve(0)->title().text());
            pump223();
            const double upper1 = upperY223(g);
            const int texts1 = g->textMarkerKeys().size();
            check223(g->curves() == 2 && texts1 == texts0 + 1, "223q: fit with a result box");
            check223(ml->undoStack()->count() == 1, "223q: one step on the graph");
            const int step1 = mw->project()->undoStack()->index();
            check223(step1 > step0, "223q: step of the result sheet");
            mw->d_workspace.setActiveSubWindow(ml);
            pump223();
            mw->undo();
            pump223();
            g = ml->activeGraph();
            check223(g->curves() == 1 && g->textMarkerKeys().size() == texts0
                             && std::abs(upperY223(g) - upper0) < 1e-9,
                     "223q: the first undo removes the fit from the graph");
            check223(mw->project()->undoStack()->index() == step1,
                     "223q: the first undo leaves the result sheet");
            for (int k = 0; k < 5 && mw->project()->undoStack()->index() > step0; ++k)
                mw->undo();
            check223(mw->project()->undoStack()->index() == step0, "223q: result sheet undone");
            for (int k = 0; k < 5 && ml->undoStack()->canRedo(); ++k) {
                mw->d_workspace.setActiveSubWindow(ml);
                mw->redo();
            }
            pump223();
            g = ml->activeGraph();
            check223(g->curves() == 2 && g->textMarkerKeys().size() == texts1
                             && std::abs(upperY223(g) - upper1) < 1e-9,
                     "223q: redo brings the box and the Y range back");
        }
        mw->setUiStyle(style, false);
    }

    // 223r: the room for the result box must not squeeze the data into a fifth of the frame.
    {
        Table *t = mw->newTable(QStringLiteral("T223r"), 400, 3);
        for (int i = 0; t && i < 400; ++i) {
            if (i < 41) {
                const double x = 0.25 * i;
                t->setCell(i, 0, x);
                t->setCell(i, 1, 20.0 + 1000.0 * std::exp(-0.5 * (x - 5.0) * (x - 5.0)));
            }
            // logistic quantiles: a bell-shaped histogram around 12
            const double p = (i + 0.5) / 400.0;
            t->setCell(i, 2, 12.0 + 1.4 * std::log(p / (1.0 - p)));
        }
        for (Graph::CurveType type : { Graph::Scatter, Graph::Histogram }) {
            const int col = type == Graph::Histogram ? 2 : 1;
            MultiLayer *ml = t ? mw->multilayerPlot(t, QStringList() << t->colName(col), type)
                               : nullptr;
            Graph *g = ml ? ml->activeGraph() : nullptr;
            check223(g != nullptr, "223r: graph");
            if (!g)
                continue;
            ml->applyStylePresetById(QStringLiteral("isij_85mm")); // page of one column
            pump223();
            const double before = upperY223(g);
            mw->analyzeCurve(g, QStringLiteral("fitGauss"), g->curve(0)->title().text());
            pump223();
            const double after = upperY223(g);
            check223(g->curves() == 2 && after <= 3.25 * before, "223r: Y range after the fit");
            Legend *box = g->textMarkerKeys().isEmpty() ? nullptr
                                                        : g->textMarker(g->textMarkerKeys().last());
            check223(box && g->countRectCurveOverlapSamples(box->rect(), 2) == 0,
                     "223r: the box covers no data");
            for (int k = 1; k <= 4; ++k) {
                t->setCell(20, col, t->cell(20, col) * (1.0 + 0.001 * k));
                pump223();
            }
            check223(upperY223(g) <= 3.5 * before, "223r: Y range after calculating again");
        }
    }

    // 223s: the analysis dialogs notice that their worksheet has been deleted for good.
    {
        for (int kind = 0; kind < 6; ++kind) {
            QPointer<Table> t = mw->newTable(QStringLiteral("T223s"), 10, 2);
            check223(t != nullptr, "223s: table");
            if (!t)
                continue;
            for (int i = 0; i < 10; ++i) {
                t->setCell(i, 0, double(i));
                t->setCell(i, 1, 2.0 * i);
            }
            QPointer<QDialog> dlg;
            if (kind == 0)
                dlg = new LinearFitXDialog(mw, nullptr, t);
            else if (kind == 1)
                dlg = new IntegrationXDialog(mw, nullptr, t);
            else if (kind == 2)
                dlg = new DifferentiationXDialog(mw, nullptr, t);
            else if (kind == 3)
                dlg = new PolynomFitDialog(mw);
            else if (kind == 4)
                dlg = new InterpolationDialog(mw);
            else
                dlg = new SmoothCurveDialog(SmoothFilter::Average, mw);
            if (kind > 2)
                QMetaObject::invokeMethod(dlg.data(), "setSourceTable", Q_ARG(Table *, t.data()));
            t->askOnCloseEvent(false);
            t->close();
            QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            mw->project()->undoStack()->clear();
            QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            check223(t.isNull(), "223s: table freed");
            int messages = 0;
            QTimer timer;
            QObject::connect(&timer, &QTimer::timeout, &timer, [&]() {
                if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                    ++messages;
                    box->reject();
                }
            });
            timer.start(20);
            const int windows = mw->windowsList().size();
            dlg->show();
            QMetaObject::invokeMethod(dlg.data(), "accept", Qt::DirectConnection);
            timer.stop();
            check223(messages == 1 && dlg && dlg->isVisible(), "223s: message, the dialog stays open");
            check223(mw->windowsList().size() == windows, "223s: no result made");
            delete dlg.data();
        }
    }

    // 223t: the fit dialog takes a formula as it was typed: "x<a ? ..." is no HTML tag <a ...>.
    {
        Table *t = mw->newTable(QStringLiteral("T223t"), 50, 2);
        for (int i = 0; t && i < 50; ++i) {
            const double x = 0.2 * (i + 1);
            t->setCell(i, 0, x);
            t->setCell(i, 1, x < 4.1 ? 2.0 * x : 8.2 + 0.5 * (x - 4.1));
        }
        MultiLayer *ml = t ? mw->multilayerPlot(t, QStringList() << t->colName(1), Graph::Scatter)
                           : nullptr;
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check223(g != nullptr, "223t: graph");
        if (g) {
            const QString typed =
                    QStringLiteral("(x<a ? b*x : 0)+(x>a ? a*b+c*(x-a) : 0)");
            BoxReader223 boxes;
            UserFit223 fit(mw, g);
            QStringList saved;
            QObject::connect(&fit.dlg, &FitDialog::saveFunctionsList, &fit.dlg,
                             [&saved](const QStringList &l) { saved = l; });
            fit.type(QStringLiteral("piece"), QStringLiteral("a, b, c"), typed);
            fit.dlg.saveUserFunction();
            check223(saved.size() == 1 && saved.last().endsWith(typed), "223t: saved as typed");
            check223(fit.dlg.findChild<QTextEdit *>(QStringLiteral("fitExpressionView"))
                                     ->toPlainText()
                             == typed,
                     "223t: shown as typed in the list");
            // "Fit using" the saved function puts it into the editor.
            fit.dlg.setFunction(true);
            check223(fit.formula->toPlainText() == typed, "223t: taken from the list as saved");
            fit.dlg.showFitPage();
            check223(fit.shown->toPlainText() == typed, "223t: shown as typed on the fit page");
            fit.start(0, 4.0);
            fit.start(1, 1.5);
            fit.start(2, 1.0);
            fit.click("fitConvergeButton");
            check223(std::abs(fit.value(1) - 2.0) < 0.05 && std::abs(fit.value(2) - 0.5) < 0.05,
                     "223t: fitted with the formula as typed");
        }
        // The formula tab of a worksheet column: <i ...> is a tag as well.
        if (t) {
            const QString typed = QStringLiteral("5<i ? 1 : (i>2 ? 2 : 3)");
            t->setCommand(1, typed);
            t->goToCell(0, 0);
            t->goToCell(0, 1);
            auto *box = t->findChild<QTextEdit *>(QStringLiteral("formula_box"));
            check223(box && box->toPlainText() == typed, "223t: formula of a worksheet column");
        }
    }

    // 223u: a fit that failed is not "converged": the message tells the reason, and the start
    //       values stay in the table.
    {
        Table *t = nullptr;
        MultiLayer *ml = linePlot223(mw, QStringLiteral("T223u"), &t);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check223(g != nullptr, "223u: graph");
        const QString converged = QCoreApplication::translate("FitDialog", "Fit converged");
        for (int kind = 0; g && kind < 4; ++kind) {
            if (kind == 1) // now the first point has no logarithm
                t->setCell(0, 0, 0.0);
            pump223();
            BoxReader223 boxes;
            UserFit223 fit(mw, g);
            fit.type(QStringLiteral("u"), QStringLiteral("a, b"),
                     kind == 0          ? QStringLiteral("a*x+B")
                             : kind < 3 ? QStringLiteral("a+b*ln(x)")
                                        : QStringLiteral("a*x+b)"));
            fit.dlg.showFitPage();
            fit.start(0, 1.25);
            fit.start(1, 2.5);
            const int windows = mw->windowsList().size();
            fit.click(kind == 2 ? "fitOneIterButton" : "fitConvergeButton");
            check223(fit.value(0) == 1.25 && fit.value(1) == 2.5, "223u: start values kept");
            check223(fit.status() != converged && !fit.status().isEmpty(), "223u: status");
            check223(mw->windowsList().size() == windows, "223u: no empty result sheet");
            const QString said = boxes.texts.join(QLatin1Char('\n'));
            check223(kind == 0 ? said.contains(QRegularExpression(QStringLiteral("\\bB\\b")))
                             : kind < 3 ? said.contains(QStringLiteral("x = 0"))
                                        : boxes.texts.size() == 1,
                     "223u: the message names the reason");
        }
        if (g) {
            NonLinearFit fit(mw, g);
            fit.setSilent(true);
            fit.setParametersList({ QStringLiteral("a"), QStringLiteral("b") });
            fit.setFormula(QStringLiteral("a+b*ln(x)"));
            check223(fit.setDataFromCurve(g->curve(0)->title().text()), "223u: data");
            fit.setInitialGuess(0, 1.0);
            fit.setInitialGuess(1, 1.0);
            fit.fit();
            check223(!fit.converged() && !fit.convergenceMessage().isEmpty(),
                     "223u: Fit::converged() after a failure");
        }
    }

    // 223v: a parameter may be named like the constants e and E (Young's modulus).
    {
        Table *t = nullptr;
        MultiLayer *ml = linePlot223(mw, QStringLiteral("T223v"), &t);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check223(g != nullptr, "223v: graph");
        if (g) {
            BoxReader223 boxes;
            UserFit223 fit(mw, g);
            fit.type(QStringLiteral("young"), QStringLiteral("E, e"), QStringLiteral("E*x+e"));
            fit.dlg.showFitPage();
            fit.click("fitConvergeButton");
            check223(boxes.texts.isEmpty(), "223v: no message");
            // The drawn curve is calculated again from its formula "E=...", "e=...", "E*x+e".
            auto *curve = g->curves() == 2 ? dynamic_cast<FunctionCurve *>(g->plotItem(1)) : nullptr;
            const double top = topOf223(g, 1);
            check223(curve && curve->loadData() && std::abs(topOf223(g, 1) - top) < 1e-9,
                     "223v: the curve is drawn again from its formula");
            check223(std::abs(fit.value(0) - 2.0) < 0.05 && std::abs(fit.value(1)) < 0.2,
                     "223v: values of E and e");
            // where they are no parameters, they are still the constant
            fit.dlg.showEditPage();
            fit.type(QStringLiteral("k"), QStringLiteral("a, b"), QStringLiteral("a*x*e+b*E"));
            fit.dlg.showFitPage();
            fit.click("fitConvergeButton");
            check223(std::abs(fit.value(0) - 2.0 / 2.718281828) < 0.02, "223v: the constant e");
        }
    }

    // 223w: a function name may contain parentheses and "=", and a parameter of the formula wins
    //       over a saved function of the same name.
    {
        Table *t = nullptr;
        MultiLayer *ml = linePlot223(mw, QStringLiteral("T223w"), &t);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check223(g != nullptr, "223w: graph");
        if (g) {
            BoxReader223 boxes;
            QStringList saved;
            {
                UserFit223 fit(mw, g);
                QObject::connect(&fit.dlg, &FitDialog::saveFunctionsList, &fit.dlg,
                                 [&saved](const QStringList &l) { saved = l; });
                fit.type(QStringLiteral("Voce (mod)"), QStringLiteral("s1, s0, e0"),
                         QStringLiteral("s1-(s1-s0)*exp(-x/e0)"));
                fit.dlg.saveUserFunction();
                fit.type(QStringLiteral("n=2 (x, y)"), QStringLiteral("p"),
                         QStringLiteral("p*x^2*(x>=1)"));
                fit.dlg.saveUserFunction();
                fit.type(QStringLiteral("b"), QStringLiteral("p"), QStringLiteral("p*x"));
                fit.dlg.saveUserFunction();
            }
            check223(saved.size() == 3, "223w: saved");
            UserFit223 fit(mw, g, saved);
            check223(fit.functions->count() == 3, "223w: all functions are listed again");
            const QStringList wanted{ QStringLiteral("Voce (mod)|s1, s0, e0|s1-(s1-s0)*exp(-x/e0)"),
                                      QStringLiteral("n=2 (x, y)|p|p*x^2*(x>=1)"),
                                      QStringLiteral("b|p|p*x") };
            for (int i = 0; i < fit.functions->count() && i < wanted.size(); ++i) {
                fit.functions->setCurrentRow(i);
                fit.dlg.setFunction(true);
                check223((QStringList{ fit.name->text(), fit.parameters->text(),
                                       fit.formula->toPlainText() })
                                         .join(QLatin1Char('|'))
                                 == wanted.at(i),
                         "223w: name, parameters and formula");
            }
            fit.dlg.setFunction(false);
            fit.type(QStringLiteral("line"), QStringLiteral("a, b"), QStringLiteral("a*x+b"));
            fit.dlg.showFitPage();
            fit.click("fitConvergeButton");
            check223(std::abs(fit.value(0) - 2.0) < 0.05 && std::abs(fit.value(1)) < 0.2,
                     "223w: b is the parameter, not the saved function");
        }
    }

    // 223x: the fit plugins are found next to the program unless the user chose another folder.
    {
        QTemporaryDir dir;
        const QString app = dir.path() + QStringLiteral("/app");
        const QString own = app + QStringLiteral("/fitPlugins");
        const QString other = dir.path() + QStringLiteral("/other");
        const QString missing = dir.path() + QStringLiteral("/missing");
        check223(QDir().mkpath(own) && QDir().mkpath(other), "223x: folders");
        check223(FitDialog::pluginFolder(QStringLiteral(PLUGIN_PATH), app) == own
                         && FitDialog::pluginFolder(missing, app) == own
                         && FitDialog::pluginFolder(QString(), app) == own,
                 "223x: folder next to the program");
        check223(FitDialog::pluginFolder(other, app) == other, "223x: chosen folder");
        check223(FitDialog::pluginFolder(missing, other) == missing, "223x: nothing to fall back to");
    }

    // 223y: Enter in the model search takes the model of that name, not the first one whose
    //       description or category contains the text.
    {
        Table *t = nullptr;
        MultiLayer *ml = linePlot223(mw, QStringLiteral("T223y"), &t);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check223(g != nullptr, "223y: graph");
        if (g) {
            UserFit223 fit(mw, g);
            auto *search = fit.dlg.findChild<QLineEdit *>(QStringLiteral("fitModelSearchBox"));
            auto enter = [search](const QString &text) {
                search->setText(text);
                search->completer()->setCompletionPrefix(text); // as typing does
                QMetaObject::invokeMethod(search, "returnPressed");
                pump223();
            };
            for (const char *model : { "Logarithm", "Hill", "Richards", "Gauss" }) {
                enter(QString::fromLatin1(model).toLower());
                QListWidgetItem *item = fit.functions->currentItem();
                check223(item && item->text() == QLatin1String(model), model);
            }
            enter(QStringLiteral("logarith")); // no model has this name
            check223(fit.functions->currentItem() && search->text().isEmpty(),
                     "223y: part of a name");
        }
    }

    // 223z: the polynomial fit dialog follows the preferences "Points", "Same X as Fitting Data"
    //       and "Scale Errors with sqrt(Chi^2/doF)".
    {
        const bool uniform = mw->generateUniformFitPoints;
        const bool scale = mw->fit_scale_errors;
        const int points = mw->fitPoints;
        double errors[2] = { 0.0, 0.0 };
        for (int kind = 0; kind < 2; ++kind) {
            Table *t = nullptr;
            MultiLayer *ml =
                    linePlot223(mw, QStringLiteral("T223z%1").arg(QLatin1Char(kind ? 'b' : 'a')), &t);
            Graph *g = ml ? ml->activeGraph() : nullptr;
            check223(g != nullptr, "223z: graph");
            if (!g)
                break;
            t->setNumCols(3);
            t->setColPlotDesignation(2, SciDAVis::yErr);
            for (int i = 0; i < 10; ++i)
                t->setCell(i, 2, 1.0); // ten times the scatter
            g->addErrorBars(t->colName(0), t->colName(1), t, t->colName(2));
            pump223();
            const int curves = g->curves();
            const auto before = mw->windowsList();
            mw->generateUniformFitPoints = kind == 0;
            mw->fitPoints = 77;
            mw->fit_scale_errors = kind == 0;
            QPointer<PolynomFitDialog> dlg = new PolynomFitDialog(mw);
            dlg->setAttribute(Qt::WA_DontShowOnScreen, true);
            dlg->setGraph(g);
            dlg->fit();
            pump223();
            const int size = g->curves() == curves + 1 ? g->curve(curves)->dataSize() : 0;
            check223(size == (kind == 0 ? 77 : 10), "223z: points of the fit curve");
            for (auto *w : mw->windowsList()) {
                Table *sheet = before.contains(w) ? nullptr : qobject_cast<Table *>(w);
                if (sheet && sheet->numCols() > 2)
                    errors[kind] = sheet->cell(1, 2); // the error of a1
            }
            // calculating again keeps the number of points
            scaleY223(t, 3.0);
            check223(g->curves() == curves + 1 && g->curve(curves)->dataSize() == size,
                     "223z: points after calculating again");
            delete dlg.data();
        }
        check223(errors[0] > 0.0 && errors[0] < 0.3 * errors[1], "223z: scaled errors");
        mw->generateUniformFitPoints = uniform;
        mw->fit_scale_errors = scale;
        mw->fitPoints = points;
    }

    // 223aa: the Kissinger dialog gives every TDS column its own heating rate, whatever the order
    //        in which the columns were clicked, and refuses a different number of rates.
    {
        tdsTable223(mw, QStringLiteral("T223aa"), 1.0, 0.0);
        auto matches = [](const std::vector<std::pair<double, double>> &pairs, size_t count) {
            bool ok = pairs.size() == count;
            for (const auto &p : pairs)
                ok = ok && std::abs(p.second - kissingerPeak223(p.first)) < 0.1;
            return ok;
        };
        QStringList messages;
        QString shown;
        auto pairs = runKissinger223(mw, [](QListWidget *, QLineEdit *) {}, &messages);
        check223(matches(pairs, 4), "223aa: dialog as opened");
        pairs = runKissinger223(
                mw,
                [](QListWidget *columns, QLineEdit *) {
                    columns->item(0)->setSelected(false);
                    columns->item(0)->setSelected(true);
                },
                &messages, &shown);
        check223(matches(pairs, 4) && shown == QLatin1String("1, 5, 20, 30"),
                 "223aa: a column off and on again");
        pairs = runKissinger223(
                mw, [](QListWidget *columns, QLineEdit *) { columns->item(0)->setSelected(false); },
                &messages, &shown);
        check223(matches(pairs, 3) && shown == QLatin1String("5, 20, 30"),
                 "223aa: the rates follow the selected columns");
        check223(messages.isEmpty(), "223aa: no message");
        pairs = runKissinger223(
                mw,
                [](QListWidget *columns, QLineEdit *rates) {
                    rates->selectAll();
                    rates->insert(QStringLiteral("1, 5, 20")); // typed by the user
                    columns->item(1)->setSelected(false);
                    columns->item(1)->setSelected(true);
                },
                &messages, &shown);
        check223(pairs.empty() && messages.size() == 1 && shown == QLatin1String("1, 5, 20"),
                 "223aa: 3 rates for 4 columns are refused");
    }

    // 223ab: the Kissinger dialog finds the peak of a noisy curve from the samples around it, not
    //        from the largest sample alone.
    {
        tdsTable223(mw, QStringLiteral("T223ab"), 1.0, 0.02);
        QStringList messages;
        const auto pairs = runKissinger223(mw, [](QListWidget *, QLineEdit *) {}, &messages);
        check223(pairs.size() == 4 && messages.isEmpty(), "223ab: result");
        for (const auto &p : pairs) {
            std::cout << "[INFO] 223ab " << p.first << " K/min: " << p.second << " (true "
                      << kissingerPeak223(p.first) << ")\n";
            check223(std::abs(p.second - kissingerPeak223(p.first)) < 1.5, "223ab: noisy peak");
        }
    }

    // 223ac: an analysis of selected rows does not take the rows between two selected blocks
    //        without a word; a plot says that it shows them, and an export leaves them out.
    {
        Table *t = mw->newTable(QStringLiteral("T223ac"), 16, 2);
        for (int i = 0; i < 16; ++i) {
            t->setCell(i, 0, i + 1.0);
            t->setCell(i, 1, i < 4 || i > 9 ? 2.0 * (i + 1) : -50.0 + i * i);
        }
        auto select = [&](bool gap) {
            mw->activateSubWindow(t);
            pump223();
            t->deselectAll();
            t->setCellsSelected(0, 0, 3, 1);
            if (gap) {
                auto *view = t->findChild<QTableView *>();
                const QAbstractItemModel *m = view->model();
                view->selectionModel()->select(
                        QItemSelection(m->index(10, 0), m->index(13, 1)),
                        QItemSelectionModel::Select);
            }
            mw->statusBar()->clearMessage();
        };
        auto hint = [&]() { return mw->statusBar()->currentMessage(); };
        const QString rows = QStringLiteral("5-10");

        select(true);
        check223(t->selectedRowCount(false) == 8, "223ac: two blocks selected");
        int windows = mw->windowsList().size();
        mw->quickLinearFitSelection();
        check223(mw->windowsList().size() == windows && hint().contains(rows),
                 "223ac: Quick Linear Fit refuses two blocks");
        select(true);
        mw->showExpDecayDialog();
        check223(mw->windowsList().size() == windows && hint().contains(rows),
                 "223ac: a fit dialog refuses two blocks");
        for (QWidget *w : QApplication::topLevelWidgets()) {
            if (w->isVisible() && w->inherits("ExpDecayDialog"))
                w->close();
        }
        select(true);
        mw->showPeakAnalyzerDialog();
        check223(mw->windowsList().size() == windows && hint().contains(rows),
                 "223ac: the Peak Analyzer refuses two blocks");
        for (bool gap : { false, true }) {
            select(gap);
            LinearFitXDialog dlg(mw, nullptr, t);
            dlg.setAttribute(Qt::WA_DontShowOnScreen, true);
            dlg.show();
            auto *note = dlg.findChild<QLabel *>(QStringLiteral("xfRowsNote_LinearFit"));
            check223(note && note->isVisible() == gap && note->text().contains(rows) == gap,
                     "223ac: the dialog says which rows it adds");
            auto *to = dlg.findChild<QSpinBox *>(QStringLiteral("xfRowToSpin_LinearFit"));
            check223(to && to->value() == (gap ? 14 : 4), "223ac: rows of the dialog");
            if (note && to)
                to->setValue(3);
            check223(note && !note->isVisible(), "223ac: no note for rows the user has chosen");
        }
        // the last analysis again, without its dialog
        RecalcManager::recordLastAnalysisTool(QStringLiteral("LinearFit"), QVariantMap());
        select(true);
        windows = mw->windowsList().size();
        mw->runLastAnalysisDialog();
        check223(mw->windowsList().size() == windows && hint().contains(rows),
                 "223ac: Repeat Last Analysis refuses two blocks");

        select(false);
        mw->quickLinearFitSelection();
        MultiLayer *ml = qobject_cast<MultiLayer *>(mw->activeWindow());
        Graph *g = ml ? ml->activeGraph() : nullptr;
        check223(g && g->curves() >= 2 && g->curve(0)->dataSize() == 4
                         && !hint().contains(rows),
                 "223ac: one block is fitted");

        select(true);
        ml = mw->plotColumnsFromTable(t, Graph::Scatter);
        check223(ml && ml->activeGraph() && ml->activeGraph()->curve(0)->dataSize() == 14
                         && hint().contains(rows),
                 "223ac: a plot says that it shows the rows between");

        QTemporaryDir dir;
        auto lines = [](const QString &path) {
            QFile f(path);
            return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
        };
        select(true);
        TeXTableSettings tex;
        const QString texPath = dir.filePath(QStringLiteral("rows.tex"));
        check223(t->d_future_table->export_to_TeX(texPath, tex)
                         && lines(texPath).contains(QLatin1String("11 & 22"))
                         && !lines(texPath).contains(QLatin1String("5 & -34")),
                 "223ac: TeX export");
        const QString csvPath = dir.filePath(QStringLiteral("rows.csv"));
        check223(t->exportASCII(csvPath, QStringLiteral(","), false, true)
                         && lines(csvPath).split(QLatin1Char('\n'), Qt::SkipEmptyParts).size() == 8
                         && !lines(csvPath).contains(QLatin1String("5,-34")),
                 "223ac: ASCII export");
        check223(t->exportASCII(csvPath, QStringLiteral(","), false, false)
                         && lines(csvPath).split(QLatin1Char('\n'), Qt::SkipEmptyParts).size() == 16,
                 "223ac: ASCII export of the whole table");
    }

    if (g223Failures == 0)
        std::cout << "[PASS] Suite 223 passed.\n";
    return g223Failures == 0 ? 0 : 1;
}
