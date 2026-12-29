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
#include "Differentiation.h"
#include "ExtraPlotTypes.h"
#include "FFT.h"
#include "FFTDialog.h"
#include "FFTFilter.h"
#include "FilterDialog.h"
#include "Graph.h"
#include "FunctionCurve.h"
#include "GraphInspectorDock.h"
#include "GraphStatsAndSurfaceFit.h"
#include "Legend.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "OriginGadgets.h"
#include "Plot.h"
#include "PptxExport.h"
#include "PythonAutomationServer.h"
#include "Table.h"
#include "TranslateCurveTool.h"
#include "core/Project.h"
#include "core/column/Column.h"
#include "core/datatypes/DateTime2StringFilter.h"
#include "lib/XmlStreamReader.h"
#include "matrix/future_Matrix.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPointer>
#include <QRadioButton>
#include <QTableWidget>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QTimer>
#include <QToolButton>
#include <QUndoStack>
#include <QXmlStreamWriter>
#include <qwt_plot_canvas.h>

#include <algorithm>
#include <cmath>
#include <functional>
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

int commands224(const QUndoCommand *cmd)
{
    int n = 1;
    for (int i = 0; i < cmd->childCount(); ++i)
        n += commands224(cmd->child(i));
    return n;
}

// Number of undo commands, those inside of macros included, that run() leaves behind.
template<class Run>
int undoCommands224(ApplicationWindow *mw, const Run &run)
{
    QUndoStack *stack = mw->project()->undoStack();
    stack->clear();
    run();
    int n = 0;
    for (int i = 0; i < stack->count(); ++i)
        n += commands224(stack->command(i));
    return n;
}

std::vector<double> cells224(Matrix *m)
{
    std::vector<double> v;
    for (int r = 0; m && r < m->numRows(); ++r)
        for (int c = 0; c < m->numCols(); ++c)
            v.push_back(m->cell(r, c));
    return v;
}

void mouse224(QWidget *w, QEvent::Type type, const QPoint &pos)
{
    const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
    const Qt::MouseButtons down = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
    QMouseEvent ev(type, pos, w->mapToGlobal(pos), button, down, Qt::NoModifier);
    QApplication::sendEvent(w, &ev);
}

QAbstractButton *button224(QWidget *w, const char *context, const char *text)
{
    const QString want = QCoreApplication::translate(context, text).remove(QLatin1Char('&'));
    for (QAbstractButton *b : w->findChildren<QAbstractButton *>())
        if (QString(b->text()).remove(QLatin1Char('&')) == want)
            return b;
    return nullptr;
}

// The Peak Analyzer on two peaks at points 100 and 300 of 401 with X = x0 + i * dx: the anchors
// written to the text box, the rows after a click on each peak and the width of a new peak.
struct PeakDialog224
{
    std::vector<double> anchors;
    int rowsFound = 0, rowsAfterClicks = 0, rowsAfterNew = 0;
    double newWidth = 0.0;
};

PeakDialog224 peakDialog224(ApplicationWindow *mw, const QString &name, double x0, double dx)
{
    PeakDialog224 out;
    std::vector<double> x, y;
    for (int i = 0; i <= 400; ++i) {
        x.push_back(x0 + i * dx);
        y.push_back(1.0 + 0.002 * i + 10.0 * std::exp(-0.5 * std::pow((i - 100) / 8.0, 2))
                    + 8.0 * std::exp(-0.5 * std::pow((i - 300) / 8.0, 2)));
    }
    Graph *g = plot224(mw, table224(mw, name, { "X", "Y" }, 401, { x, y }), "Y");
    g->multiLayerParent()->showNormal();
    g->multiLayerParent()->resize(700, 500);
    mw->activateSubWindow(g->multiLayerParent());
    QApplication::processEvents();
    qApp->setProperty("torigraph_noninteractive", false);
    mw->showPeakAnalyzerDialog(0);
    QApplication::processEvents();
    QTableWidget *peaks = nullptr;
    QDialog *dlg = nullptr;
    for (QDialog *d : mw->findChildren<QDialog *>())
        for (QTableWidget *t : d->findChildren<QTableWidget *>())
            if (t->columnCount() == 6 && d->isVisible()) {
                peaks = t;
                dlg = d;
            }
    if (dlg) {
        for (QComboBox *box : dlg->findChildren<QComboBox *>())
            if (box->findData(100) >= 0) // User Anchors (Linear)
                box->setCurrentIndex(box->findData(100));
        if (QAbstractButton *b = button224(dlg, "ApplicationWindow",
                                           "Auto-Seed Anchors from Local Minima"))
            b->click();
        for (QLineEdit *e : dlg->findChildren<QLineEdit *>())
            if (e->placeholderText().startsWith("x1,y1"))
                for (const QString &p : e->text().split(';'))
                    out.anchors.push_back(p.section(',', 0, 0).trimmed().toDouble());
        out.rowsFound = peaks->rowCount();

        if (QTabWidget *tabs = dlg->findChild<QTabWidget *>())
            tabs->setCurrentIndex(1);
        if (QAbstractButton *b = button224(dlg, "ApplicationWindow",
                                           "Interactive Peak Picking on Graph (Preserves All "
                                           "Settings)"))
            b->click();
        Plot *p = g->plotWidget();
        const auto clickAt = [&](int i) {
            const QPoint pos(p->transform(QwtPlot::xBottom, x[size_t(i)]) + 1,
                             p->transform(QwtPlot::yLeft, y[size_t(i)]));
            mouse224(p->canvas(), QEvent::MouseButtonPress, pos);
            mouse224(p->canvas(), QEvent::MouseButtonRelease, pos);
        };
        clickAt(100);
        clickAt(300);
        out.rowsAfterClicks = peaks->rowCount();
        clickAt(200);
        out.rowsAfterNew = peaks->rowCount();
        if (const QTableWidgetItem *w = peaks->item(peaks->rowCount() - 1, 3))
            out.newWidth = w->text().toDouble();
        dlg->close();
    }
    QApplication::processEvents();
    qApp->setProperty("torigraph_noninteractive", true);
    return out;
}
// The window of type W that run() adds (the newest one), or null.
template<class W, class Run>
W *made224(ApplicationWindow *mw, const Run &run)
{
    const QList<MyWidget *> before = mw->windowsList();
    run();
    W *found = nullptr;
    for (MyWidget *w : mw->windowsList())
        if (W *is = before.contains(w) ? nullptr : qobject_cast<W *>(w))
            found = is;
    return found;
}

QString axisTitle224(MultiLayer *ml, int axis)
{
    return ml && ml->activeGraph() ? ml->activeGraph()->axisTitle(axis) : QString();
}

QString labels224(const QWidget *w)
{
    QStringList all;
    for (const QLabel *l : w->findChildren<QLabel *>())
        all << l->text();
    return all.join(QLatin1Char('|'));
}

// Rows of the summary sheet of a gadget: "name=value", "name=" for an empty cell.
QStringList gadgetSheet224(RoiGadgetTool *roi)
{
    QStringList rows;
    Table *t = roi->createOutputTable();
    for (int r = 0; t && r < t->numRows(); ++r)
        rows << t->text(r, 0) + QLatin1Char('=')
                        + (t->column(1)->isInvalid(r)
                                   ? QString()
                                   : QString::number(t->column(1)->valueAt(r), 'g', 6));
    return rows;
}

void pump224(int ms)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    } while (t.elapsed() < ms);
}

//! A second application window, deleted without questions.
struct Win224
{
    QPointer<ApplicationWindow> w;
    bool prevQuit = QApplication::quitOnLastWindowClosed();
    Win224() : w(new ApplicationWindow())
    {
        QApplication::setQuitOnLastWindowClosed(false);
        w->setHeadlessMode(true);
        w->setAttribute(Qt::WA_DontShowOnScreen, true);
        w->applyUserSettings();
        w->resize(1300, 800);
        w->show();
        pump224(30);
    }
    ~Win224()
    {
        if (w) {
            w->savedProject();
            w->setOleEmbeddedMode(true);
            delete w.data();
        }
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QApplication::setQuitOnLastWindowClosed(prevQuit);
    }
    QJsonObject rpc(const QString &method, const QJsonObject &params)
    {
        QJsonObject req;
        req["jsonrpc"] = "2.0";
        req["id"] = 1;
        req["method"] = method;
        req["params"] = params;
        return w->pythonAutomationServer()->handleRpcRequest(req);
    }
};

//! Send \a text to the focus widget key by key.
void type224(const QString &text)
{
    for (const QChar c : text) {
        for (QEvent::Type type : { QEvent::KeyPress, QEvent::KeyRelease }) {
            QKeyEvent e(type, c == QLatin1Char('\r') ? int(Qt::Key_Return) : int(c.unicode()),
                        Qt::NoModifier, QString(c));
            if (QWidget *f = QApplication::focusWidget())
                QCoreApplication::sendEvent(f, &e);
        }
    }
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
    // frequency axis must be that of FFT's own grid, and the masked row must not take part. The grid
    // keeps the step of the data (0.1) across the two missing rows.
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
        const double expected = 1.0 / (64.0 * 0.1);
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
            check224(s.second == 64,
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

    // 224f: moving a function curve up adds the distance to the function, not to its last term,
    // and the legend shows the new formula.
    {
        Table *t = table224(mw, "S224Move", { "X", "Y" }, 2, { { 0.0, 4.0 }, { 0.0, 4.0 } });
        Graph *g = plot224(mw, t, "Y");
        QList<double> range;
        range << 0.0 << 4.0;
        g->newLegend();
        const auto shifted = [&](const QString &formula, double delta) {
            g->addFunctionCurve(mw, FunctionCurve::Normal, QStringList() << formula, "x", range, 5);
            auto *f = dynamic_cast<FunctionCurve *>(g->curve(g->curves() - 1));
            std::vector<double> d;
            if (!f)
                return d;
            for (int i = 0; i < 5; ++i)
                d.push_back(f->y(i));
            TranslateCurveTool tool(g, mw, TranslateCurveTool::Vertical);
            if (!tool.translateCurve(f, delta))
                return std::vector<double>();
            for (int i = 0; i < 5; ++i)
                d[size_t(i)] = f->y(i) - d[size_t(i)];
            check224(g->legend() && g->legend()->text().contains(f->legend()),
                     "224f: legend shows the moved function");
            return d;
        };
        check224(near224(shifted("x>2 ? 1 : 0", 5.0), std::vector<double>(5, 5.0), 1e-12),
                 "224f: conditional function moved by 5");
        check224(near224(shifted("A=2\nB=3\n\nA*x>B", -1.5), std::vector<double>(5, -1.5), 1e-12),
                 "224f: fit-curve style function moved by -1.5");
        check224(near224(shifted("2*x+1", 0.25), std::vector<double>(5, 0.25), 1e-12),
                 "224f: sum moved by 0.25");
    }

    // 224g: Escape while a reference line is dragged puts back the line and its label.
    {
        Table *t = table224(mw, "S224Ref", { "X", "Y" }, 2, { { 0.0, 10.0 }, { 0.0, 10.0 } });
        Graph *g = plot224(mw, t, "Y");
        g->multiLayerParent()->showNormal();
        g->multiLayerParent()->resize(700, 500);
        QApplication::processEvents();
        Graph::ReferenceLineSpec spec;
        spec.value = 7.0;
        spec.label = "Y = 7";
        g->addReferenceLine(spec);
        Plot *p = g->plotWidget();
        p->replot();
        const QPoint at(p->transform(QwtPlot::xBottom, 2.0), p->transform(QwtPlot::yLeft, 7.0));
        mouse224(p->canvas(), QEvent::MouseButtonPress, at);
        mouse224(p->canvas(), QEvent::MouseMove, at + QPoint(0, 40));
        const Graph::ReferenceLineSpec moved = g->referenceLines()[0];
        check224(moved.value < 6.9 && moved.label != spec.label, "224g: the line follows the mouse");
        QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QApplication::sendEvent(p->canvas(), &esc);
        const Graph::ReferenceLineSpec back = g->referenceLines()[0];
        check224(back.value == 7.0, "224g: Escape puts the line back");
        check224(back.label == spec.label, "224g: Escape puts the label back");
    }

    // 224h: Peak Analyzer. The anchors keep their X for data in fs and for Julian dates; a click
    // on a peak that is marked already adds none, and a new one starts at 5 % of the X range.
    {
        const struct { const char *name; double x0, dx; } sets[] = {
            { "S224PeakFs", 0.0, 1e-16 }, { "S224PeakJd", 2460000.0, 0.001 }
        };
        for (const auto &s : sets) {
            const PeakDialog224 r = peakDialog224(mw, s.name, s.x0, s.dx);
            const std::string tag = std::string("224h: ") + s.name;
            check224(r.anchors.size() == 6, (tag + ": number of baseline anchors").c_str());
            bool onData = !r.anchors.empty()
                    && r.anchors.back() - r.anchors.front() > 300.0 * s.dx;
            for (double a : r.anchors) {
                const double i = (a - s.x0) / s.dx;
                onData = onData && std::fabs(i - std::round(i)) < 1e-3 && i > -0.5 && i < 400.5;
            }
            check224(onData, (tag + ": anchors at the X of the data").c_str());
            check224(r.rowsFound == 2, (tag + ": two peaks found").c_str());
            check224(r.rowsAfterClicks == 2, (tag + ": clicks on the marked peaks").c_str());
            check224(r.rowsAfterNew == r.rowsAfterClicks + 1, (tag + ": click elsewhere").c_str());
            check224(std::fabs(r.newWidth - 20.0 * s.dx) < 0.01 * s.dx,
                     (tag + ": start width of a clicked peak").c_str());
        }
    }

    // 224i: 'Find Y at X' in the lookup dialog gives the Y of each branch of a loop.
    {
        std::vector<double> x, y;
        for (int i = 0; i <= 10; ++i) {
            x.push_back(i);
            y.push_back(i);
        }
        for (int i = 10; i >= 0; --i) {
            x.push_back(i);
            y.push_back(i + 4.0);
        }
        Table *loop = table224(mw, "S224Loop", { "X", "Y" }, 22, { x, y });
        Table *line = table224(mw, "S224Mono", { "X", "Y" }, 3,
                               { { 0.0, 4.0, 10.0 }, { 0.0, 8.0, 20.0 } });
        const auto lookup = [&](Table *t, double at) {
            Graph *g = plot224(mw, t, "Y");
            QString text;
            QTimer::singleShot(50, mw, [&]() {
                QDialog *dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!dlg)
                    return;
                QAbstractButton *b = button224(dlg, "CurveMathTools", "Find Y at X");
                if (b) {
                    for (QDoubleSpinBox *box : b->parentWidget()->findChildren<QDoubleSpinBox *>())
                        box->setValue(at);
                    b->click();
                }
                if (auto *e = dlg->findChild<QTextEdit *>())
                    text = e->toPlainText();
                else if (auto *pe = dlg->findChild<QPlainTextEdit *>())
                    text = pe->toPlainText();
                dlg->reject();
            });
            qApp->setProperty("torigraph_noninteractive", false);
            CurveMathTools::showIntersectionLookupDialog(mw, g);
            qApp->setProperty("torigraph_noninteractive", true);
            return text;
        };
        const QString two = lookup(loop, 5.0);
        check224(two.contains("#1: Y = 5\n") && two.contains("#2: Y = 9\n"),
                 qPrintable("224i: Y at 5 on both branches, got " + two));
        check224(lookup(line, 5.0).contains("Y(X = 5) = 10"), "224i: Y at 5 on a single branch");
    }

    // 224j: a result matrix is written in one step, not with one undo command and one update of
    // every window per cell (a filter of a 700 x 700 image took 34 s).
    {
        const int rows = 40, cols = 60; // 2400 cells
        const int fewCommands = 200;
        std::vector<double> ramp;
        Matrix *src = mw->newMatrix("S224Ramp", rows, cols);
        src->setCoordinates(1.0, cols, 1.0, rows);
        for (int r = 0; r < rows; ++r) {
            for (int c = 0; c < cols; ++c) {
                ramp.push_back(1000.0 * r + c);
                src->setCell(r, c, ramp.back());
            }
        }
        QUndoStack *stack = mw->project()->undoStack();
        const auto report = [&](const char *what, int n) {
            check224(n > 0 && n < fewCommands,
                     qPrintable(QString("224j: %1 used %2 undo commands").arg(what).arg(n)));
        };

        Matrix *res = nullptr;
        report("median filter", undoCommands224(mw, [&]() {
            res = AdvancedSignalProc::filterMatrix2D(mw, src, AdvancedSignalProc::FilterMedian2D);
        }));
        bool inside = res && res->numRows() == rows && res->numCols() == cols;
        for (int r = 1; inside && r < rows - 1; ++r)
            for (int c = 1; c < cols - 1; ++c)
                inside = inside && res->cell(r, c) == 1000.0 * r + c;
        check224(inside, "224j: the median of a ramp is the ramp");

        // in place: one undo step gives the old cells back, redo the new ones
        src->setCell(5, 7, 1e6);
        const std::vector<double> before = cells224(src);
        report("filter in place", undoCommands224(mw, [&]() {
            AdvancedSignalProc::filterMatrix2D(mw, src, AdvancedSignalProc::FilterMedian2D, 1.5, 1,
                                               true);
        }));
        const std::vector<double> after = cells224(src);
        check224(after[5 * cols + 7] < 1e5 && stack->count() == 1, "224j: filter in place");
        stack->undo();
        check224(cells224(src) == before, "224j: undo of the filter");
        stack->redo();
        check224(cells224(src) == after, "224j: redo of the filter");
        stack->undo();
        src->setCell(5, 7, ramp[5 * cols + 7]);

        Matrix *re = nullptr, *im = nullptr;
        report("2D FFT", undoCommands224(mw, [&]() {
            re = AdvancedSignalProc::fft2D(mw, src, false, false, nullptr, &im,
                                           AdvancedSignalProc::Fft2DComplexReIm);
        }));
        double sum = 0.0, sumRow1 = 0.0;
        for (int r = 0; r < rows; ++r)
            for (int c = 0; c < cols; ++c) {
                sum += ramp[size_t(r * cols + c)];
                sumRow1 += ramp[size_t(r * cols + c)] * std::cos(2.0 * M_PI * r / rows);
            }
        check224(re && im && std::fabs(re->cell(0, 0) - sum) < 1e-6 * sum
                         && std::fabs(re->cell(1, 0) - sumRow1) < 1e-6 * sum,
                 "224j: coefficients of the 2D FFT");
        report("inverse 2D FFT", undoCommands224(mw, [&]() {
            Matrix *back = AdvancedSignalProc::fft2D(mw, re, true, false, im, nullptr,
                                                     AdvancedSignalProc::Fft2DComplexReIm);
            check224(near224(cells224(back), ramp, 1e-6), "224j: the inverse FFT gives the image");
        }));

        GraphStatsAndSurfaceFit::SurfaceFitResult plane;
        report("surface fit", undoCommands224(mw, [&]() {
            plane = GraphStatsAndSurfaceFit::fitSurfaceMatrix(mw, src,
                                                              GraphStatsAndSurfaceFit::Plane2D);
        }));
        check224(near224(cells224(plane.fittedMatrix), ramp, 1e-3), "224j: fitted plane");

        const int n = 400;
        std::vector<double> t(n), y(n);
        for (int i = 0; i < n; ++i) {
            t[size_t(i)] = 0.01 * i;
            y[size_t(i)] = std::sin(2.0 * M_PI * 10.0 * t[size_t(i)]);
        }
        Graph *g = plot224(mw, table224(mw, "S224Tone", { "X", "Y" }, n, { t, y }), "Y");
        Matrix *stft = nullptr, *cwt = nullptr;
        report("STFT", undoCommands224(mw, [&]() {
            stft = AdvancedSignalProc::computeSTFT(mw, g, "S224Tone_Y", 64, 4, false);
        }));
        report("CWT", undoCommands224(mw, [&]() {
            cwt = AdvancedSignalProc::waveletCWT(mw, g, "S224Tone_Y", 16,
                                                 AdvancedSignalProc::Morlet, false);
        }));
        for (Matrix *m : { stft, cwt }) { // a tone: some rows are strong, others next to zero
            double weakest = 1e300, strongest = 0.0;
            for (int r = 0; m && r < m->numRows(); ++r) {
                const double v = std::fabs(m->cell(r, m->numCols() / 2));
                weakest = std::min(weakest, v);
                strongest = std::max(strongest, v);
            }
            check224(m && strongest > 10.0 * weakest, "224j: STFT / CWT of a tone");
        }

        // 'Invert' of a square matrix, and a matrix read from a project while undo is recorded
        const int k = 45;
        Matrix *sq = mw->newMatrix("S224Square", k, k);
        std::vector<double> inverse;
        for (int r = 0; r < k; ++r)
            for (int c = 0; c < k; ++c) {
                sq->setCell(r, c, c == (r + 1) % k ? r + 1.0 : 0.0);
                inverse.push_back(r == (c + 1) % k ? 1.0 / (c + 1.0) : 0.0);
            }
        report("matrix inversion", undoCommands224(mw, [&]() { sq->invert(); }));
        check224(near224(cells224(sq), inverse, 1e-12), "224j: inverse matrix");

        QString xml;
        QXmlStreamWriter writer(&xml);
        src->d_future_matrix->save(&writer);
        Matrix *read = mw->newMatrix("S224Read", 3, 3);
        report("reading a matrix", undoCommands224(mw, [&]() {
            stack->beginMacro("read");
            XmlStreamReader reader(xml);
            while (!reader.atEnd() && !reader.isStartElement())
                reader.readNext();
            check224(read->d_future_matrix->load(&reader), "224j: read a matrix");
            stack->endMacro();
        }));
        check224(cells224(read) == ramp, "224j: cells of the matrix that was read");
        stack->undo();
        check224(read->numRows() == 3 && read->numCols() == 3, "224j: undo of the reading");
        stack->redo();
        check224(cells224(read) == ramp, "224j: redo of the reading");

        Table *tab = nullptr;
        mw->activateSubWindow(src);
        report("matrix to table", undoCommands224(mw, [&]() { tab = mw->convertMatrixToTable(); }));
        check224(tab && tab->numRows() == rows && tab->numCols() == cols
                         && tab->cell(39, 59) == ramp.back() && tab->cell(7, 0) == 7000.0,
                 "224j: matrix to table");
    }

    // 224k: the same for result sheets, which had one undo command per cell.
    {
        const int n = 300;
        std::vector<double> state, score, b, x, group;
        for (int i = 0; i < n; ++i) {
            const double noise = std::fmod(i * 0.6180339887, 1.0);
            state.push_back(i % 2);
            score.push_back(10.0 + i % 2 + 3.0 * noise);
            b.push_back(score.back() + 0.1 * std::fmod(i * 0.414213562, 1.0));
            x.push_back(1.0 + std::fmod(i * 0.7320508, 1.0));
            group.push_back(i % 3);
        }
        Table *t = table224(mw, "S224Bulk", { "State", "Score", "B", "X", "Group", "R" }, n,
                            { state, score, b, x, group, { 1.0 } });
        const auto result = [&](const char *what, const std::function<void()> &run) {
            const QList<MyWidget *> before = mw->windowsList();
            const int cmds = undoCommands224(mw, run);
            // The report tables around the data have some cells of their own.
            check224(cmds > 0 && cmds < 200,
                     qPrintable(QString("224k: %1 used %2 undo commands").arg(what).arg(cmds)));
            QList<Table *> made;
            for (MyWidget *w : mw->windowsList())
                if (auto *res = before.contains(w) ? nullptr : qobject_cast<Table *>(w))
                    made << res;
            return made;
        };
        const auto withRows = [](const QList<Table *> &tables, int rows) -> Table * {
            for (Table *res : tables)
                if (res->numRows() == rows)
                    return res;
            return nullptr;
        };
        using Stats = GraphStatsAndSurfaceFit;

        double auc = 0.0;
        const QList<Table *> roc = result("ROC", [&]() {
            Stats::plotROCCurve(mw, t, "S224Bulk_State", "S224Bulk_Score", &auc);
        });
        check224(auc > 0.6 && roc.size() == 1 && roc[0]->numRows() > n / 2, "224k: ROC table");
        result("Kaplan-Meier", [&]() {
            Stats::plotKaplanMeier(mw, t, "S224Bulk_Score", "S224Bulk_State", "S224Bulk_Group");
        });
        Table *scores = nullptr;
        result("PCA", [&]() {
            Stats::runPCAAndBiplot(mw, t, { "S224Bulk_Score", "S224Bulk_B", "S224Bulk_X" },
                                   &scores);
        });
        check224(scores && scores->numRows() >= n, "224k: PCA scores");

        Table *ba = withRows(result("Bland-Altman", [&]() {
            Stats::plotBlandAltman(mw, t, "S224Bulk_Score", "S224Bulk_B");
        }), n);
        std::vector<double> mean, diff;
        for (int i = 0; i < n; ++i) {
            mean.push_back(0.5 * (score[size_t(i)] + b[size_t(i)]));
            diff.push_back(score[size_t(i)] - b[size_t(i)]);
        }
        check224(ba && near224(values224(ba, 0), mean, 1e-12)
                         && near224(values224(ba, 1), diff, 1e-12),
                 "224k: Bland-Altman table");

        result("Weibull", [&]() { Stats::plotWeibullProbability(mw, t, "S224Bulk_Score"); });
        result("k-means", [&]() {
            Stats::runKMeansClustering(mw, t, { "S224Bulk_Score", "S224Bulk_X" }, 3);
        });
        std::vector<double> sorted = score;
        std::sort(sorted.begin(), sorted.end());
        Table *prob = withRows(result("probability plot", [&]() {
            ExtraPlotTypes::plotProbability(mw, t, "S224Bulk_Score", ExtraPlotTypes::Gumbel,
                                            ExtraPlotTypes::MeanRank);
        }), n);
        check224(prob && near224(values224(prob, 0), sorted, 0.0)
                         && prob->text(2, 4).isEmpty() && !prob->text(1, 4).isEmpty(),
                 "224k: table of the probability plot");

        const int cols = t->numCols();
        result("convolution", [&]() {
            Convolution conv(mw, t, "S224Bulk_Score", "S224Bulk_R"); // R = 1: no change
            conv.run();
        });
        std::vector<double> convolved = values224(t, cols + 1);
        convolved.resize(size_t(n));
        check224(t->numCols() == cols + 2 && t->cell(9, cols) == 10.0
                         && near224(convolved, score, 1e-9),
                 "224k: convolution columns");
        QUndoStack *stack = mw->project()->undoStack();
        stack->undo();
        check224(t->numCols() == cols, "224k: one undo removes the convolution");
    }

    // 224l: cells set one by one in a ScopedColumnFill give the same column as without it, in one
    // undo step.
    {
        const auto write = [](Table *t) {
            t->column(0)->setValueAt(1, 2.5);
            t->column(0)->setInvalid(2, true);
            t->column(0)->setValueAt(3, 7.0);
            t->column(0)->setInvalid(3, true);
            t->column(0)->setValueAt(3, 8.0);
            t->setText(4, 0, "9.5");
            t->setCell(0, 0, -1.0);
            t->column(1)->setTextAt(0, "a");
            t->setText(4, 1, "e");
            t->column(2)->setDateTimeAt(1, QDateTime(QDate(2026, 12, 28), QTime(1, 2, 3)));
            t->column(2)->setInvalid(4, true);
        };
        const auto shown = [](Table *t) {
            QStringList s;
            for (int c = 0; c < 4; ++c)
                for (int r = 0; r < t->numRows(); ++r)
                    s << (t->column(c)->isInvalid(r) ? QString("-") : t->text(r, c));
            return s;
        };
        const auto make = [&](const char *name) {
            Table *t = table224(mw, name, { "N", "T", "D", "U" }, 5,
                                { { 1, 2, 3, 4, 5 }, {}, {}, { 5, 4, 3, 2, 1 } });
            t->column(1)->setColumnMode(SciDAVis::ColumnMode::Text);
            t->column(2)->setColumnMode(SciDAVis::ColumnMode::DateTime);
            return t;
        };
        Table *one = make("S224One"), *bulk = make("S224Fill");
        write(one);
        const QStringList before = shown(bulk);
        int changes = 0;
        for (int c = 0; c < 4; ++c)
            QObject::connect(bulk->column(c), &Column::dataChanged, bulk, [&]() { ++changes; });
        QUndoStack *stack = mw->project()->undoStack();
        stack->clear();
        stack->beginMacro("fill");
        {
            ScopedColumnFill fill(bulk->columns());
            const ScopedColumnFill nested(bulk->columns()); // no effect
            write(bulk);
            check224(shown(bulk) == before && changes == 0, "224l: nothing changes while filling");
            fill.finish();
            check224(changes == 3, "224l: one change per written column");
        }
        stack->endMacro();
        check224(shown(bulk) == shown(one) && shown(bulk) != before, "224l: same cells");
        check224(commands224(stack->command(0)) == 4, "224l: one command per written column");
        stack->undo();
        check224(shown(bulk) == before, "224l: undo");
        stack->redo();
        check224(shown(bulk) == shown(one), "224l: redo");
        bulk->column(0)->setValueAt(1, 3.5);
        check224(bulk->cell(1, 0) == 3.5, "224l: a cell set afterwards is written at once");

        // The mode change owns the container of the new mode: undoing the fill must not give it to
        // another column (wrong cells after redo, then freed twice).
        Column *u = bulk->column(3);
        stack->clear();
        u->setColumnMode(SciDAVis::ColumnMode::Text);
        const QString converted = u->textAt(0);
        {
            ScopedColumnFill fill({ u });
            u->setTextAt(0, "written");
        }
        stack->undo();
        stack->undo();
        check224(u->valueAt(0) == 5.0, "224l: undo of the fill and of the mode");
        stack->redo();
        check224(!converted.isEmpty() && u->textAt(0) == converted, "224l: redo of the mode");
        stack->redo();
        check224(u->textAt(0) == "written", "224l: redo of the fill after the mode");
        stack->undo();
        stack->undo();
        stack->clear();
        check224(u->valueAt(4) == 1.0, "224l: the cells without the undo history");
    }

    // 224m: a frequency is 1 / (unit of X): 'Hz' only for X in seconds or without a unit.
    {
        const int n = 128;
        std::vector<double> x, y;
        for (int i = 0; i < n; ++i) {
            x.push_back(0.5 * i);
            y.push_back(std::sin(2.0 * M_PI * 0.1 * x.back()));
        }
        const struct { const char *unit, *freq; } units[] = {
            { "", "Hz" }, { "s", "Hz" }, { "ms", "kHz" }, { "\xC2\xB5s", "MHz" }, { "min", "1/min" },
            { "nm", "1/nm" }, { "mm/s", "1/(mm/s)" }, { "date", "1/d" }
        };
        using Signal = AdvancedSignalProc;
        Graph *twoUnits = nullptr;
        for (const auto &u : units) {
            const QString unit = QString::fromUtf8(u.unit), freq = QString::fromUtf8(u.freq);
            const bool hz = freq == "Hz";
            const auto check = [&](bool ok, const char *what, const QString &got) {
                check224(ok, qPrintable(QString("224m: %1 with X in '%2': '%3'")
                                                .arg(what, unit, got)));
            };
            Table *t = table224(mw, QString("S224Unit%1").arg(&u - units), { "X", "Y", "Z" }, n,
                                { x, y, y });
            if (unit == "date") {
                t->column(0)->setColumnMode(SciDAVis::ColumnMode::DateTime);
                const QDateTime t0(QDate(2026, 12, 21), QTime(9, 0));
                for (int i = 0; i < n; ++i)
                    t->column(0)->setDateTimeAt(i, t0.addSecs(43200 * i));
            } else {
                t->column(0)->setUnits(unit);
            }
            Graph *g = plot224(mw, t, "Y");
            const QString curve = t->name() + "_Y";
            g->insertCurve(t, t->name() + "_Z", Graph::Line);
            if (unit == "ms")
                twoUnits = g;
            const QString inTitle = "(" + freq + ")";

            Table *spectrum = nullptr;
            MultiLayer *ml = made224<MultiLayer>(mw, [&]() {
                spectrum = made224<Table>(mw, [&]() {
                    FFT fft(mw, g, curve);
                    fft.setSilent(true);
                    fft.run();
                });
            });
            check(axisTitle224(ml, QwtPlot::xBottom).endsWith(inTitle), "FFT axis",
                  axisTitle224(ml, QwtPlot::xBottom));
            check(spectrum && std::fabs(spectrum->cell(65, 0) - 1.0 / 64.0) < 1e-6,
                  "FFT frequency step", QString::number(spectrum ? spectrum->cell(65, 0) : 0.0));
            // back again: the unit of time that belongs to the frequency
            ml = made224<MultiLayer>(mw, [&]() {
                FFT fft(mw, spectrum, spectrum->name() + "_" + spectrum->colLabel(1),
                        spectrum->name() + "_" + spectrum->colLabel(2));
                fft.setSilent(true);
                fft.setInverseFFT(true);
                fft.run();
            });
            const QString back = hz ? QString("(s)") : unit == "date" ? QString("(d)")
                    : freq == "MHz" ? QString::fromUtf8("(\xCE\xBCs)") : "(" + unit + ")";
            check(axisTitle224(ml, QwtPlot::xBottom).endsWith(back), "inverse FFT axis",
                  axisTitle224(ml, QwtPlot::xBottom));

            // from the table, with the interval the dialog proposes
            ml = made224<MultiLayer>(mw, [&]() {
                FFTDialog dlg(FFTDialog::onTable, mw);
                dlg.setTable(t);
                FFT fft(mw, t, t->name() + "_Y");
                fft.setSampling(dlg.boxSampling->text().toDouble());
                spectrum = made224<Table>(mw, [&]() {
                    fft.setSilent(true);
                    fft.run();
                });
            });
            check(axisTitle224(ml, QwtPlot::xBottom).endsWith(inTitle), "FFT axis from the table",
                  axisTitle224(ml, QwtPlot::xBottom));
            check(spectrum && std::fabs(spectrum->cell(65, 0) - 1.0 / 64.0) < 1e-6,
                  "FFT frequency step from the table",
                  QString::number(spectrum ? spectrum->cell(65, 0) : 0.0));

            for (const bool coherence : { false, true }) {
                Table *sheet = nullptr;
                ml = made224<MultiLayer>(mw, [&]() {
                    sheet = coherence ? Signal::crossCoherence(mw, g, curve, t->name() + "_Z", 32)
                                      : Signal::welchPSD(mw, g, curve, 32);
                });
                check(axisTitle224(ml, QwtPlot::xBottom).endsWith(inTitle), "PSD / coherence axis",
                      axisTitle224(ml, QwtPlot::xBottom));
                const Column *c = sheet ? sheet->column(0) : nullptr;
                check(c && c->name() == (hz ? "FrequencyHz" : "Frequency")
                              && c->units() == (hz ? QString() : freq),
                      "PSD / coherence sheet", c ? c->name() + " " + c->units() : QString());
            }
            for (const bool cwt : { false, true }) {
                ml = made224<MultiLayer>(mw, [&]() {
                    if (cwt)
                        Signal::waveletCWT(mw, g, curve, 8, Signal::Morlet, true);
                    else
                        Signal::computeSTFT(mw, g, curve, 32, 8, true);
                });
                check(cwt || axisTitle224(ml, QwtPlot::yLeft).endsWith(inTitle), "STFT axis",
                      axisTitle224(ml, QwtPlot::yLeft));
                Graph *map = ml ? ml->activeGraph() : nullptr;
                const int xb = QwtPlot::xBottom;
                check(map && map->axesType()[xb] == g->axesType()[xb]
                              && map->axisFormatInfo(xb) == g->axisFormatInfo(xb)
                              && (unit != "date"
                                  || map->axesType()[xb] == Graph::AxisType::DateTime),
                      "time axis of the STFT / CWT",
                      map ? map->axisFormatInfo(xb) : QString("no graph"));
            }

            Table *env = nullptr;
            Signal::hilbertEnvelope(mw, g, curve, false, &env);
            const Column *inst = env ? env->column(5) : nullptr;
            check(inst && inst->name() == (hz ? "InstFreqHz" : "InstFreq")
                          && inst->units() == (hz ? QString() : freq),
                  "envelope sheet", inst ? inst->name() + " " + inst->units() : QString());

            const int logged = mw->logInfo.size();
            Signal::iirFilter(mw, g, curve, Signal::Butterworth, Signal::LowPass, 2, 0.2, 0.0);
            const QString added = mw->logInfo.mid(logged);
            check(added.contains("fs=2 " + freq), "IIR log", added);

            RoiGadgetTool *roi = RoiGadgetTool::attachGadget(mw, g, RoiGadgetTool::FFT);
            check224(roi != nullptr, "224m: FFT gadget");
            if (roi) {
                roi->setTargetCurve(curve);
                roi->setRoiRect(QRectF(g->curve(0)->x(0), -2.0,
                                       g->curve(0)->x(n - 1) - g->curve(0)->x(0), 4.0));
                check(roi->summaryText().section('\n', 1, 1).endsWith(" " + freq), "FFT gadget",
                      roi->summaryText());
                Table *sheet = roi->createOutputTable();
                check(sheet && sheet->column(0)->units() == (hz ? QString() : freq),
                      "FFT gadget sheet", sheet ? sheet->column(0)->units() : QString());
                RoiGadgetTool::clearGadget(g);
            }
        }

        // The filter dialogs name the unit of the chosen curve.
        Table *other = table224(mw, "S224UnitS", { "X", "Y" }, n, { x, y });
        other->column(0)->setUnits("min");
        twoUnits->insertCurve(other, "S224UnitS_Y", Graph::Line);
        const auto names = [](const QString &labels, const char *unit) {
            const QString all = QString(labels).remove("1/min").remove("kHz");
            return labels.count(unit) >= 2 && !all.contains("Hz");
        };
        QString first, second;
        QTimer::singleShot(50, mw, [&]() {
            QDialog *dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dlg)
                return;
            first = labels224(dlg);
            for (QComboBox *box : dlg->findChildren<QComboBox *>())
                if (box->findText("S224UnitS_Y") >= 0)
                    box->setCurrentIndex(box->findText("S224UnitS_Y"));
            second = labels224(dlg);
            dlg->reject();
        });
        Signal::showIirFilterDialog(mw, twoUnits);
        check224(first.count("kHz") == 4 && names(first, "kHz"),
                 qPrintable("224m: IIR dialog, X in ms: " + first));
        check224(second.count("1/min") == 4 && names(second, "1/min"),
                 qPrintable("224m: IIR dialog, X in min: " + second));
        FilterDialog dlg(FFTFilter::BandPass, mw);
        dlg.setGraph(twoUnits);
        first = labels224(&dlg);
        dlg.boxName->setCurrentIndex(dlg.boxName->findText("S224UnitS_Y"));
        second = labels224(&dlg);
        check224(names(first, "kHz"), qPrintable("224m: FFT filter dialog, X in ms: " + first));
        check224(names(second, "1/min"),
                 qPrintable("224m: FFT filter dialog, X in min: " + second));

        // An interval in seconds given for data in ms makes the frequencies Hz.
        MultiLayer *ml = made224<MultiLayer>(mw, [&]() {
            FFT fft(mw, twoUnits, twoUnits->curve(0)->title().text());
            fft.setSilent(true);
            fft.setSampling(0.0005);
            fft.run();
        });
        check224(axisTitle224(ml, QwtPlot::xBottom).endsWith("(Hz)"),
                 "224m: own sampling interval in seconds");
    }

    // 224n: the derivative of a curve over dates keeps the dates, and its unit names the day.
    {
        const int n = 60;
        Table *t = table224(mw, "S224Date", { "X", "Y" }, n, { {}, {} });
        t->column(0)->setColumnMode(SciDAVis::ColumnMode::DateTime);
        static_cast<DateTime2StringFilter *>(t->column(0)->outputFilter())
                ->setFormat("yyyy/MM/dd hh:mm");
        t->column(0)->setLongName("Time");
        t->column(1)->setUnits(QString::fromUtf8("\xC2\xB0" "C"));
        const QDateTime t0(QDate(2026, 12, 21), QTime(9, 0));
        for (int i = 0; i < n; ++i) {
            t->column(0)->setDateTimeAt(i, t0.addSecs(60 * i));
            t->column(1)->setValueAt(i, 25.0 + 5.0 * i); // 5 K/min = 7200 K/d
        }
        const auto derivative = [&](Graph *g, Graph **out) {
            Table *res = nullptr;
            MultiLayer *ml = made224<MultiLayer>(mw, [&]() {
                res = made224<Table>(mw, [&]() {
                    Differentiation diff(mw, g, t->name() + "_Y");
                    diff.setSilent(true);
                    diff.run();
                });
            });
            *out = ml ? ml->activeGraph() : nullptr;
            return res;
        };
        Graph *g = plot224(mw, t, "Y"), *dg = nullptr;
        Table *res = derivative(g, &dg);
        check224(res && res->column(0)->columnMode() == SciDAVis::ColumnMode::DateTime
                         && res->column(0)->dateTimeAt(7) == t->column(0)->dateTimeAt(7)
                         && res->text(7, 0) == t->text(7, 0),
                 "224n: dates in the result table");
        check224(res && std::fabs(res->cell(30, 1) - 7200.0) < 1e-2, "224n: slope per day");
        check224(res && res->column(1)->units() == QString::fromUtf8("\xC2\xB0" "C / d"),
                 "224n: unit of the slope");
        check224(dg && dg->axesType()[QwtPlot::xBottom] == Graph::AxisType::DateTime
                         && dg->axisFormatInfo(QwtPlot::xBottom)
                                 == g->axisFormatInfo(QwtPlot::xBottom),
                 "224n: date axis of the derivative");
        t->column(1)->setUnits(QString());
        res = derivative(g, &dg);
        check224(res && res->column(1)->units() == "1/d", "224n: unit without a unit of Y");

        // Horizontal bars: the abscissa of the curve is the value column, not the dates.
        t->setColPlotDesignation(0, SciDAVis::X);
        MultiLayer *bars = mw->multilayerPlot(t, QStringList() << (t->name() + "_Y"),
                                              Graph::HorizontalBars);
        res = bars ? derivative(bars->activeGraph(), &dg) : nullptr;
        check224(res && res->column(0)->columnMode() == SciDAVis::ColumnMode::Numeric
                         && res->cell(7, 0) == 60.0,
                 "224n: derivative of horizontal bars");
    }

    // 224o: A of the Quick Fit ExpDec1 is the amplitude at x = 0, as in the fit dialog's ExpDec1.
    {
        std::vector<double> x, y;
        for (int i = 0; i <= 100; ++i) {
            x.push_back(0.1 * i);
            y.push_back(100.0 * std::exp(-0.5 * x.back()) + 3.0 + 0.01 * std::sin(37.0 * i));
        }
        const auto sheet = [&](const char *name, double x0) {
            std::vector<double> xs = x;
            for (double &v : xs)
                v += x0;
            Graph *g = plot224(mw, table224(mw, name, { "X", "Y" }, 101, { xs, y }), "Y");
            RoiGadgetTool *roi = RoiGadgetTool::attachGadget(mw, g, RoiGadgetTool::QuickFit);
            QStringList rows;
            if (roi) {
                roi->setQuickFitModel(RoiGadgetTool::FitExpDec1);
                roi->setRoiRect(QRectF(x0 + 4.0, -10.0, 5.0, 200.0));
                rows = gadgetSheet224(roi);
                rows << roi->summaryText();
                RoiGadgetTool::clearGadget(g);
            }
            return rows;
        };
        const auto value = [](const QStringList &rows, const char *name) {
            for (const QString &r : rows)
                if (r.startsWith(QString(name) + "="))
                    return r.section('=', 1).isEmpty() ? std::nan("") : r.section('=', 1).toDouble();
            return -1.0;
        };
        const QStringList rows = sheet("S224Decay", 0.0);
        const double a = value(rows, "A"), se = value(rows, "A_SE");
        check224(std::fabs(a - 100.0) < 0.5 && std::fabs(value(rows, "t1") - 2.0) < 1e-2,
                 qPrintable("224o: A at x = 0: " + rows.join(", ")));
        // The normal fit of the same points: y0 + A exp(-x / t), standard error of A.
        std::vector<double> J(9, 0.0);
        double rss = 0.0;
        int count = 0;
        const double t1 = value(rows, "t1"), y0 = value(rows, "y0");
        for (int i = 40; i <= 90; ++i, ++count) {
            const double e = std::exp(-x[size_t(i)] / t1);
            const double d[3] = { 1.0, e, a * e * x[size_t(i)] / (t1 * t1) };
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 3; ++c)
                    J[size_t(3 * r + c)] += d[r] * d[c];
            rss += std::pow(y[size_t(i)] - y0 - a * e, 2);
        }
        const double det = J[0] * (J[4] * J[8] - J[5] * J[7]) - J[1] * (J[3] * J[8] - J[5] * J[6])
                + J[2] * (J[3] * J[7] - J[4] * J[6]);
        const double expected =
                std::sqrt((J[0] * J[8] - J[2] * J[6]) / det * rss / double(count - 3));
        check224(std::fabs(se / expected - 1.0) < 0.02,
                 qPrintable(QString("224o: error of A: %1, expected %2").arg(se).arg(expected)));
        // Julian days: exp(x / t1) has no value there.
        const QStringList away = sheet("S224DecayJd", 2461396.0);
        check224(std::isnan(value(away, "A")) && std::isnan(value(away, "A_SE"))
                         && std::fabs(value(away, "t1") - 2.0) < 1e-2
                         && away.last().contains(QObject::tr("n/a")),
                 qPrintable("224o: A far from 0: " + away.join(", ")));
    }

    // 224p: the plateaus of a falling sigmoid carry the right names.
    {
        for (const bool falling : { false, true }) {
            std::vector<double> x, y;
            for (int i = 0; i <= 60; ++i) {
                x.push_back(0.1 * i);
                const double s = 1.0 / (1.0 + std::exp((x.back() - 3.0) / 0.4));
                y.push_back(5.0 + 95.0 * (falling ? s : 1.0 - s));
            }
            Graph *g = plot224(mw, table224(mw, falling ? "S224Fall" : "S224Rise", { "X", "Y" }, 61,
                                            { x, y }), "Y");
            RoiGadgetTool *roi = RoiGadgetTool::attachGadget(mw, g, RoiGadgetTool::QuickSigmoidal);
            check224(roi != nullptr, "224p: gadget");
            if (!roi)
                continue;
            roi->setRoiRect(QRectF(0.0, 0.0, 6.0, 110.0));
            const QStringList rows = gadgetSheet224(roi);
            const auto has = [&](const char *name, double want) {
                for (const QString &r : rows)
                    if (r.startsWith(QString(name) + "="))
                        return std::fabs(r.section('=', 1).toDouble() - want) < 0.1;
                return false;
            };
            check224(falling ? has("A1_Top", 100.0) && has("A2_Bottom", 5.0)
                             : has("A1_Bottom", 5.0) && has("A2_Top", 100.0),
                     qPrintable("224p: plateaus: " + rows.join(", ")));
            RoiGadgetTool::clearGadget(g);
        }
    }

    // 224q: a rise time (or peak position) that does not exist is not 0.
    {
        std::vector<double> x, down, up, flat, line;
        for (int i = 0; i <= 100; ++i) {
            x.push_back(0.1 * i);
            down.push_back(10.0 - std::min(10.0, std::max(0.0, i - 45.0)));
            up.push_back(10.0 - down.back());
            flat.push_back(5.0);
            line.push_back(2.0 * i);
        }
        Table *t = table224(mw, "S224Step", { "X", "Down", "Up", "Flat", "Line" }, 101,
                            { x, down, up, flat, line });
        const auto gadget = [&](const char *col, RoiGadgetTool::GadgetMode mode, bool hasFirst,
                                bool hasSecond, const QString &row) {
            Graph *g = plot224(mw, t, col);
            RoiGadgetTool *roi = RoiGadgetTool::attachGadget(mw, g, mode);
            if (!roi)
                return check224(false, "224q: gadget");
            roi->setRoiRect(QRectF(0.0, -1.0, 10.0, 300.0));
            const QStringList rows = gadgetSheet224(roi);
            const QString info = QString(" (%1: %2 | %3)").arg(col, roi->summaryText(),
                                                               rows.join(", "));
            check224(std::isfinite(roi->primaryMetric()) == hasFirst
                             && std::isfinite(roi->secondaryMetric()) == hasSecond,
                     qPrintable("224q: values" + info));
            check224(rows.contains(row), qPrintable("224q: sheet row " + row + info));
            check224(roi->summaryText().contains(QObject::tr("n/a")) == !(hasFirst && hasSecond),
                     qPrintable("224q: text" + info));
            RoiGadgetTool::clearGadget(g);
        };
        gadget("Down", RoiGadgetTool::RiseTime, false, true, "Rise_Time_10_90=");
        gadget("Down", RoiGadgetTool::RiseTime, false, true, "Fall_Time_90_10=0.8");
        gadget("Up", RoiGadgetTool::RiseTime, true, false, "Rise_Time_10_90=0.8");
        gadget("Up", RoiGadgetTool::RiseTime, true, false, "Fall_Time_90_10=");
        gadget("Flat", RoiGadgetTool::RiseTime, false, false, "Rise_Time_10_90=");
        gadget("Line", RoiGadgetTool::QuickPeaks, true, false, "Max_Peak_Center=");
    }

    // 224r: a change of a graph that becomes an Undo step is also one to save.
    {
        Win224 win;
        Table *t = table224(win.w, "S224Saved", { "X", "Y" }, 4, { { 1, 2, 3, 4 }, { 1, 4, 2, 5 } });
        Graph *g = plot224(win.w, t, "Y");
        MultiLayer *ml = g ? g->multiLayerParent() : nullptr;
        win.w->activateSubWindow(ml);
        const auto marks = [&](const char *what, bool wanted, const std::function<void()> &change) {
            pump224(40);
            win.w->markProjectSaved();
            const QString before = ml->saveToString(QString());
            change();
            pump224(40);
            check224((ml->saveToString(QString()) != before) == wanted,
                     qPrintable(QString("224r: content: ") + what));
            check224(win.w->isWindowModified() == wanted,
                     qPrintable(QString("224r: unsaved mark: ") + what));
        };
        const auto call = [&](const char *method, QJsonObject params) {
            return [&win, ml, method, params]() mutable {
                params["graph"] = ml->name();
                const QJsonObject r = win.rpc(method, params);
                check224(r.contains("result"), qPrintable(QString("224r: call ") + method));
            };
        };
        marks("text", true, call("graph.add_text", { { "text", "note" }, { "x", 2 }, { "y", 3 } }));
        marks("curve style", true,
              call("graph.set_curve_style", { { "curve", 0 }, { "line_width", 4 } }));
        marks("same curve style", false,
              call("graph.set_curve_style", { { "curve", 0 }, { "line_width", 4 } }));
        marks("info", false, call("graph.get_info", {}));
        for (const char *name : { "actionPlotP", "actionPlotVerticalBars", "actionPlotL" })
            marks(name, true, [&win, name]() { win.rpc("app.trigger_action", { { "name", name } }); });
        marks("selected curve", false, [g]() {
            Graph::GraphSelection sel;
            sel.kind = Graph::GraphSelection::Curve;
            sel.primaryId = 0;
            g->setCurrentSelection(sel);
        });
        ml->setPageZoom(ml->pageZoom() * 1.25);
        pump224(40);
        check224(!win.w->isWindowModified(), "224r: the zoom of the page is only a view");
    }

    // 224s: what the user is typing in the inspector survives a change made by a script.
    {
        Win224 win;
        Table *t = table224(win.w, "S224Typed", { "X", "Y" }, 4, { { 0, 3, 6, 9 }, { 1, 4, 2, 5 } });
        Graph *g = plot224(win.w, t, "Y");
        MultiLayer *ml = g ? g->multiLayerParent() : nullptr;
        GraphInspectorDock *dock = win.w->graphInspectorDock();
        dock->show();
        dock->setCollapsedRail(false);
        win.w->activateSubWindow(ml);
        dock->setTargetMultiLayer(ml, true);
        g->setScale(QwtPlot::xBottom, 0, 9);
        QApplication::setActiveWindow(win.w);
        int cell = 0;
        // Types `first`, lets a script change something, types `rest`; `field` is a line edit, or
        // the box around one.
        const auto type = [&](GraphInspectorDock::InspectorPageIndex page, const char *name,
                              const QString &first, const QString &rest, const QString &shown) {
            dock->switchToInspectorPage(page);
            dock->refreshAll(false);
            pump224(40);
            QWidget *field = dock->findChild<QWidget *>(name);
            QLineEdit *edit = qobject_cast<QLineEdit *>(field);
            if (field && !edit)
                edit = field->findChild<QLineEdit *>();
            if (!edit) {
                check224(false, qPrintable(QString("224s: no field ") + name));
                return;
            }
            field->setFocus();
            edit->selectAll();
            type224(first);
            t->setCell(1, 1, 3.0 + 0.25 * (++cell % 3));
            emit g->modifiedGraph();
            pump224(80);
            check224(edit->text().startsWith(first),
                     qPrintable(QString("224s: %1 became '%2'").arg(name, edit->text())));
            type224(rest);
            check224(edit->text().startsWith(shown),
                     qPrintable(QString("224s: %1 reads '%2'").arg(name, edit->text())));
        };
        const auto limits = [&]() {
            const QwtScaleDiv *d = g->plotWidget()->axisScaleDiv(QwtPlot::xBottom);
            return QString("%1..%2").arg(d->lowerBound()).arg(d->upperBound());
        };
        const auto axis = GraphInspectorDock::PageTabAxis;
        type(axis, "InspectorAxisMinEdit", "-1", "2.5", "-12.5");
        // The limit a script sets meanwhile stays: only the one typed changes.
        g->setScale(QwtPlot::xBottom, 0, 20);
        emit g->modifiedGraph();
        pump224(60);
        type224("\r");
        pump224(60);
        check224(limits() == "-12.5..20", qPrintable("224s: Min: " + limits()));
        QLineEdit *lo = dock->findChild<QLineEdit *>("InspectorAxisMinEdit");
        g->setScale(QwtPlot::xBottom, 1, 9);
        emit g->modifiedGraph();
        pump224(60);
        check224(lo && lo->text() == "1", "224s: after Enter the field follows the graph again");
        type(axis, "InspectorAxisMaxEdit", "1", "5\r", "15");
        check224(limits() == "1..15", qPrintable("224s: Max: " + limits()));

        type(axis, "InspectorAxisTitleSize", "1", "8\r", "18");
        check224(qRound(g->axisTitleFont(QwtPlot::xBottom).pointSizeF()) == 18,
                 "224s: size of the axis title");
        type(axis, "InspectorMinorTicksCombo", "1", "1\r", "11");
        check224(g->plotWidget()->axisMaxMinor(QwtPlot::xBottom) == 11, "224s: minor ticks");
        ml->setPageSizePhysical(200, 150, MultiLayer::UnitMm, 96); // a px page follows its window
        type(GraphInspectorDock::PageTabPageLayer, "InspectorPageWidth", "1", "60", "160");
        dock->findChild<QWidget *>("InspectorPageHeight")->setFocus();
        pump224(60);
        check224(ml->currentPageSize() == QSizeF(160, 150),
                 qPrintable(QString("224s: page width %1").arg(ml->currentPageSize().width())));

        // A click on another axis drops the entry, as before; so does another graph.
        type(axis, "InspectorAxisMinEdit", "-", "4", "-4");
        for (QToolButton *b : dock->findChildren<QToolButton *>("InspectorAxisPillBtn")) {
            if (b->text() == GraphInspectorDock::tr("Left Y"))
                b->click();
        }
        pump224(60);
        check224(lo && lo->text() != "-4", "224s: the entry went to another axis");
    }

    // 224t: edits of a script while graphs are sent to PowerPoint with the preset for slides are
    // refused, not accepted and undone with the preset.
    {
        Win224 win;
        QTemporaryDir dir;
        Table *t = table224(win.w, "S224Send", { "X", "Y" }, 4, { { 1, 2, 3, 4 }, { 1, 4, 2, 5 } });
        MultiLayer *ml = plot224(win.w, t, "Y")->multiLayerParent();
        pump224(40);
        win.w->markProjectSaved();
        QStringList accepted;
        int refused = 0, calls = 0;
        bool sending = false;
        QTimer script;
        QObject::connect(&script, &QTimer::timeout, win.w, [&]() {
            if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                sending = false;
                box->reject(); // never "Open"
            } else if (QDialog *dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
                dlg->findChild<QLineEdit *>("pptxPath")->setText(dir.filePath("deck.pptx"));
                dlg->findChild<QCheckBox *>("pptxApplyPreset")->setChecked(true);
                sending = true;
                dlg->accept();
            } else if (sending && calls < 20) {
                const QString note = QString("note%1").arg(calls++);
                const QJsonObject r = win.rpc("graph.add_text",
                                              { { "graph", ml->name() }, { "text", note },
                                                { "x", 2 }, { "y", 3 } });
                if (r.contains("result"))
                    accepted << note;
                else if (r["error"].toObject()["code"].toInt() == -32003)
                    ++refused;
            }
        });
        script.start(0);
        win.w->setHeadlessMode(false);
        qApp->setProperty("torigraph_noninteractive", false);
        ToriGraphPptx::sendGraphsToPowerPoint(win.w);
        qApp->setProperty("torigraph_noninteractive", true);
        win.w->setHeadlessMode(true);
        script.stop();
        const QString now = ml->saveToString(QString());
        for (const QString &note : accepted)
            check224(now.contains(note), qPrintable("224t: accepted and undone: " + note));
        check224(refused > 0 && refused + accepted.size() == calls,
                 qPrintable(QString("224t: %1 calls, %2 refused").arg(calls).arg(refused)));
        const QJsonObject after = win.rpc("graph.add_text", { { "graph", ml->name() },
                                                              { "text", "later" }, { "x", 2 },
                                                              { "y", 3 } });
        check224(after.contains("result") && win.w->isWindowModified(),
                 "224t: calls are served again after the export");
    }

    // 224u: closing the window while an image is imported ends the import.
    {
        Win224 win;
        QImage img(60, 40, QImage::Format_RGB32);
        img.fill(Qt::gray);
        Matrix *kept = win.w->importImage(img, "kept.png");
        check224(kept && kept->numCols() == 60 && kept->numRows() == 40, "224u: import");
        ApplicationWindow *w = win.w;
        QTimer::singleShot(0, w, [w]() {
            w->savedProject();
            w->setOleEmbeddedMode(true);
            delete w;
        });
        Matrix *m = w->importImage(img, "gone.png");
        check224(!win.w && !m, "224u: import into a window that is gone");
    }

    qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
    if (g224Failures == 0)
        std::cout << "[PASS] Suite 224 passed.\n";
    return g224Failures == 0 ? 0 : 1;
}
