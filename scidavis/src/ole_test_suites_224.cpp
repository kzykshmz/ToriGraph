/***************************************************************************
    File                 : ole_test_suites_224.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 224: signal processing, curve math and statistics.
                           One lettered block per fixed defect (224a, 224b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "AdvancedSignalProc.h"
#include "ApplicationWindow.h"
#include "Convolution.h"
#include "Correlation.h"
#include "CurveMathTools.h"
#include "FFT.h"
#include "FFTDialog.h"
#include "Graph.h"
#include "GraphStatsAndSurfaceFit.h"
#include "MultiLayer.h"
#include "Table.h"
#include "core/column/Column.h"

#include <QApplication>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

namespace {
int g224Failures = 0;

void check224(bool ok, const char *what)
{
    if (ok)
        return;
    ++g224Failures;
    std::cerr << "Suite 224 FAIL: " << what << std::endl;
}

Table *table224(ApplicationWindow *mw, const QString &name, const QStringList &header, int rows,
                const std::vector<std::vector<double>> &cols)
{
    Table *t = mw->newTable(name, rows, int(header.size()));
    t->setHeader(header);
    for (int c = 0; c < int(cols.size()); ++c) {
        Column *col = t->column(c);
        col->setColumnMode(SciDAVis::ColumnMode::Numeric);
        for (int r = 0; r < rows; ++r) {
            if (r < int(cols[size_t(c)].size()))
                col->setValueAt(r, cols[size_t(c)][size_t(r)]);
            else
                col->setInvalid(r, true);
        }
    }
    return t;
}

Graph *plot224(ApplicationWindow *mw, Table *t, const char *yCol)
{
    t->setColPlotDesignation(0, SciDAVis::X);
    MultiLayer *ml =
            mw->multilayerPlot(t, QStringList() << (t->name() + "_" + yCol), Graph::Line);
    return ml ? ml->activeGraph() : nullptr;
}

std::vector<double> values224(Table *t, int col)
{
    std::vector<double> v;
    if (Column *c = (t && col >= 0 && col < t->numCols()) ? t->column(col) : nullptr)
        for (int r = 0; r < c->rowCount(); ++r)
            v.push_back(c->isInvalid(r) ? 0.0 : c->valueAt(r));
    return v;
}

bool near224(const std::vector<double> &a, const std::vector<double> &b, double tol)
{
    if (a.empty() || a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (!(std::fabs(a[i] - b[i]) <= tol))
            return false;
    return true;
}

// Frequency step and number of rows of the spectrum of fft; the output is the newest table.
std::pair<double, int> spectrum224(ApplicationWindow *mw, FFT &fft)
{
    const QList<MyWidget *> before = mw->windowsList();
    fft.setSilent(true);
    if (!fft.run())
        return { 0.0, 0 };
    for (MyWidget *w : mw->windowsList()) {
        Table *t = qobject_cast<Table *>(w);
        if (t && !before.contains(w))
            return { t->column(0)->valueAt(2) - t->column(0)->valueAt(1), t->numRows() };
    }
    return { 0.0, 0 };
}
} // namespace

int runSuite224ReviewSignalMath(ApplicationWindow *mw)
{
    g224Failures = 0;
    if (!mw)
        return 1;
    const QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    qApp->setProperty("torigraph_noninteractive", true);

    // 224a: correlation and convolution read blank cells as 0 and masked cells as data. On a
    // straight ramp the bridged value is the lost one, so the result must equal that of the ramp.
    {
        std::vector<double> ramp, other;
        for (int i = 0; i < 16; ++i) {
            ramp.push_back(1.0 + 0.5 * i);
            other.push_back(std::cos(0.7 * i));
        }
        std::vector<double> gaps = ramp;
        gaps[5] = 1000.0;
        gaps[9] = -500.0;
        Table *t = table224(mw, "S224Corr", { "A", "B", "C" }, 16, { ramp, gaps, other });
        t->column(1)->setMasked(5);
        t->column(1)->setInvalid(9, true);
        const auto correlate = [&](const char *c1, const char *c2) {
            const int cols = t->numCols();
            Correlation corr(mw, t, t->name() + "_" + c1, t->name() + "_" + c2);
            corr.setSilent(true);
            return corr.run() ? values224(t, cols + 1) : std::vector<double>();
        };
        check224(near224(correlate("B", "C"), correlate("A", "C"), 1e-9),
                 "224a: correlation with a masked and a blank cell in the first signal");
        check224(near224(correlate("C", "B"), correlate("C", "A"), 1e-9),
                 "224a: correlation with a masked and a blank cell in the second signal");

        // The result may lengthen the source table: each run gets its own.
        int run = 0;
        const auto convolve = [&](const char *sig, const char *resp) {
            Table *u = table224(mw, QString("S224Conv%1").arg(++run), { "A", "B", "R", "S" }, 16,
                                { ramp, gaps, { 1.0, 2.0, 1.0 }, { 1.0, 2.0, 77.0, 1.0 } });
            u->column(1)->setMasked(5);
            u->column(1)->setInvalid(9, true);
            u->column(3)->setMasked(2);
            Convolution conv(mw, u, u->name() + "_" + sig, u->name() + "_" + resp);
            conv.setSilent(true);
            return conv.run() ? values224(u, 5) : std::vector<double>();
        };
        const std::vector<double> expected = convolve("A", "R");
        check224(expected.size() >= 16 && std::fabs(expected[4]) > 1.0, "224a: convolution runs");
        check224(near224(convolve("B", "R"), expected, 1e-9),
                 "224a: convolution of a signal with a masked and a blank cell");
        check224(near224(convolve("A", "S"), expected, 1e-9),
                 "224a: convolution with a masked cell in the response");
    }

    // 224b: the FFT dialog's default interval counts all rows, FFT only those with a sample: the
    // frequency axis must be that of FFT's own grid, and the masked row must not take part.
    {
        std::vector<double> x, y;
        for (int i = 0; i < 64; ++i) {
            x.push_back(0.1 * i);
            y.push_back(std::sin(2.0 * M_PI * i / 8.0));
        }
        Table *t = table224(mw, "S224Fft", { "X", "Y" }, 64, { x, y });
        Graph *g = plot224(mw, t, "Y");
        t->column(1)->setMasked(20);
        t->column(1)->setInvalid(30, true);
        const double expected = 1.0 / (62.0 * (6.3 / 61.0));
        for (const bool onGraph : { false, true }) {
            FFTDialog dlg(onGraph ? FFTDialog::onGraph : FFTDialog::onTable, mw);
            if (onGraph)
                dlg.setGraph(g);
            else
                dlg.setTable(t);
            std::unique_ptr<FFT> fft(onGraph ? new FFT(mw, g, t->name() + "_Y")
                                             : new FFT(mw, t, t->name() + "_Y"));
            fft->setSampling(dlg.boxSampling->text().toDouble());
            const std::pair<double, int> s = spectrum224(mw, *fft);
            check224(s.second == 62,
                     onGraph ? "224b: rows of the FFT of a curve with a gap"
                             : "224b: rows of the FFT of a table with a gap");
            check224(std::fabs(s.first - expected) < 1e-9 * expected,
                     onGraph ? "224b: frequency step for a curve with a gap"
                             : "224b: frequency step for a table with a gap");
        }
    }

    // 224c: the two-sample t-test reports 'Diff - H0' like the other two modes.
    {
        Table *t = table224(mw, "S224TTest", { "A", "B" }, 5,
                            { { 4.0, 4.5, 5.0, 5.5, 6.0 }, { 0.5, 0.75, 1.0, 1.25, 1.5 } });
        const auto r = GraphStatsAndSurfaceFit::runTTest(
                mw, t, t->colLabel(0), t->colLabel(1), GraphStatsAndSurfaceFit::TTestTwoSample, 2.0,
                GraphStatsAndSurfaceFit::TailTwoSided, 0.05, true);
        check224(r.valid && std::fabs(r.meanDiff - 2.0) < 1e-12, "224c: mean difference minus H0");
        check224(std::fabs(0.5 * (r.ciLow + r.ciHigh) - 2.0) < 1e-12,
                 "224c: confidence interval around the reported difference");
        const double se = std::sqrt((0.625 + 0.15625) / 5.0);
        check224(std::fabs(r.tStudent - 2.0 / se) < 1e-9, "224c: t value");
    }

    // 224d: the IIR dialog offers the cutoffs that can be applied, also at one point per day.
    {
        std::vector<double> x, y;
        for (int i = 0; i < 64; ++i) {
            x.push_back(86400.0 * i);
            y.push_back(std::sin(0.3 * i));
        }
        Table *t = table224(mw, "S224Iir", { "X", "Y" }, 64, { x, y });
        Graph *g = plot224(mw, t, "Y");
        const double fs = 1.0 / 86400.0;
        double low = 0.0, lowMax = 0.0;
        QTimer::singleShot(50, mw, [&]() {
            QDialog *dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dlg)
                return;
            const QList<QDoubleSpinBox *> boxes = dlg->findChildren<QDoubleSpinBox *>();
            if (!boxes.isEmpty()) {
                low = boxes.first()->value();
                lowMax = boxes.first()->maximum();
            }
            dlg->reject();
        });
        AdvancedSignalProc::showIirFilterDialog(mw, g);
        check224(std::fabs(low - 0.1 * fs) < 1e-3 * fs, "224d: default cutoff is fs / 10");
        check224(lowMax > 0.49 * fs && lowMax < 0.5 * fs, "224d: cutoff ends below Nyquist");

        const auto filter = [&](AdvancedSignalProc::PassType pass, double f1, double f2) {
            return AdvancedSignalProc::iirFilter(mw, g, t->name() + "_Y",
                                                 AdvancedSignalProc::Butterworth, pass, 2, f1, f2,
                                                 true, 1.0);
        };
        check224(filter(AdvancedSignalProc::LowPass, 0.1 * fs, 0.0) != nullptr,
                 "224d: low-pass filter");
        check224(filter(AdvancedSignalProc::LowPass, 0.6 * fs, 0.0) == nullptr,
                 "224d: cutoff above Nyquist must be refused");
        check224(filter(AdvancedSignalProc::BandPass, 0.1 * fs, 0.1 * fs) == nullptr,
                 "224d: empty band must be refused");
    }

    // 224e: a line through two points 1 fs apart is not a horizontal line.
    {
        std::vector<double> x, y;
        for (int i = 0; i < 20; ++i) {
            x.push_back(1e-16 * i);
            y.push_back(3.0 + 2.0 * i);
        }
        Table *t = table224(mw, "S224Line", { "X", "Y" }, 20, { x, y });
        Graph *g = plot224(mw, t, "Y");
        QwtPlotCurve *c = CurveMathTools::subtractStraightLine(
                mw, g, t->name() + "_Y", QPointF(x[2], y[2]), QPointF(x[7], y[7]));
        bool zero = c != nullptr && c->dataSize() == 20;
        for (int i = 0; zero && i < 20; ++i)
            zero = std::fabs(c->y(i)) < 1e-9;
        check224(zero, "224e: straight line through points 0.5 fs apart");
    }

    qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
    if (g224Failures == 0)
        std::cout << "[PASS] Suite 224 passed.\n";
    return g224Failures == 0 ? 0 : 1;
}
