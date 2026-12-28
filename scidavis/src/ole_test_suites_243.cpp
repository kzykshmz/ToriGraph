/***************************************************************************
    File                 : ole_test_suites_243.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 243: copies of a graph for other tables (batch_clone, Batch
                           Plotting, templates, paste format).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "future/core/column/Column.h"
#include "Graph.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "QwtHistogram.h"
#include "Table.h"

#include <QDialog>
#include <QElapsedTimer>
#include <QFile>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>

#include <functional>

namespace {
int g243Failures = 0;

void check243(bool ok, const QString &what)
{
    if (ok)
        return;
    ++g243Failures;
    std::cerr << "Suite 243 FAIL: " << what.toStdString() << std::endl;
}

void pump243(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

//! A hidden application window in the given language, deleted without questions.
struct Win243
{
    ApplicationWindow *w;
    QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    bool prevQuit = QApplication::quitOnLastWindowClosed();
    explicit Win243(const QString &lang) : w(new ApplicationWindow())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        w->setHeadlessMode(true);
        w->setAttribute(Qt::WA_DontShowOnScreen, true);
        w->applyUserSettings();
        w->switchToLanguage(lang);
        w->resize(1100, 760);
        w->show();
        pump243();
    }
    ~Win243()
    {
        w->savedProject();
        w->setOleEmbeddedMode(true);
        delete w;
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuit);
    }
};

//! \a rows rows with x = 1, 2, ... in the first column and slope * x in the others.
Table *table243(ApplicationWindow *w, const QString &name, const QStringList &columns, double slope,
                int rows = 10, const QString &unit = QString())
{
    Table *t = w->newTable(name, rows, columns.size());
    for (int c = 0; c < columns.size(); ++c) {
        t->setColName(c, columns[c]);
        for (int r = 0; r < rows; ++r)
            t->column(c)->setValueAt(r, (c == 0 ? 1.0 : slope) * (r + 1));
        if (c > 0)
            t->column(c)->setUnits(unit);
    }
    return t;
}

Graph *plot243(ApplicationWindow *w, Table *t, const QStringList &columns, Graph::CurveType type)
{
    QStringList names;
    for (const QString &c : columns)
        names << t->colName(t->colIndex(c));
    MultiLayer *ml = w->multilayerPlot(t, names, type);
    ml->askOnCloseEvent(false);
    return ml->activeGraph();
}

Graph *clone243(ApplicationWindow *w, Graph *g, Table *t,
                ApplicationWindow::BatchCloneColumns *columns = nullptr)
{
    MultiLayer *ml = w->batchCloneGraphToTable(g->multiLayerParent(), t, columns);
    if (ml)
        ml->askOnCloseEvent(false);
    return ml ? ml->activeGraph() : nullptr;
}

const QStringList kXYZ243 { QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("z") };

//! 243a: the box of a longer table took only as many rows as the first table has.
void boxRows243a(ApplicationWindow *w)
{
    Table *a = table243(w, QStringLiteral("BoxA"), kXYZ243, 1, 20);
    Table *b = table243(w, QStringLiteral("BoxB"), kXYZ243, 1, 50);
    Table *c = table243(w, QStringLiteral("BoxC"), kXYZ243, 1, 8);
    Graph *g = plot243(w, a, { QStringLiteral("y"), QStringLiteral("z") }, Graph::Box);
    for (Table *t : { b, c }) {
        Graph *copy = clone243(w, g, t);
        check243(copy && copy->curves() == 2 && int(copy->curve(0)->dataSize()) == t->numRows()
                         && int(copy->curve(1)->dataSize()) == t->numRows(),
                 "a: rows of the box of " + QString(t->name()));
    }
}

//! 243b: a histogram with fixed bins kept the ones of the first data, so that most of the new values
//! were outside; bins the user has set stay where the new values fit in.
void histogramBins243b(ApplicationWindow *w)
{
    Table *a = table243(w, QStringLiteral("HisA"), kXYZ243, 1, 100); // 1 .. 100
    Table *b = table243(w, QStringLiteral("HisB"), kXYZ243, 3, 100); // 3 .. 300
    auto copyOf = [&](double size, double begin, double end) {
        Graph *g = plot243(w, a, { QStringLiteral("y") }, Graph::Histogram);
        auto *h = dynamic_cast<QwtHistogram *>(g->curve(0));
        h->setBinning(false, size, begin, end);
        h->loadData();
        Graph *copy = clone243(w, g, b);
        return copy ? dynamic_cast<QwtHistogram *>(copy->curve(0)) : nullptr;
    };
    QwtHistogram *h = copyOf(9.9, 1, 100); // ten bins over the values
    check243(h && !h->autoBinning() && qAbs(h->begin() - 3) < 1e-9 && qAbs(h->end() - 300) < 1e-9
                     && h->dataSize() == 10,
             "b: ten bins over the new values");
    h = copyOf(50, 0, 100); // a grid of the user: extended
    check243(h && h->begin() == 0 && h->binSize() == 50 && h->end() > 300 - 1e-9, "b: grid extended");
    h = copyOf(200, 0, 400); // the new values fit in
    check243(h && h->begin() == 0 && h->binSize() == 200 && h->end() == 400, "b: grid kept");
    h = copyOf(10, 20, 60); // a part of the values
    check243(h && h->begin() == 20 && h->binSize() == 10 && h->end() == 60, "b: part kept");
}

//! 243c: a title for two columns kept the unit of the first graph; one of the user stays.
void axisUnits243c(ApplicationWindow *w)
{
    Table *a = table243(w, QStringLiteral("UniA"), kXYZ243, 1, 10, QStringLiteral("N"));
    Table *b = table243(w, QStringLiteral("UniB"), kXYZ243, 2, 10, QStringLiteral("K"));
    Table *none = table243(w, QStringLiteral("UniC"), kXYZ243, 2, 10);
    const QStringList cols { QStringLiteral("y"), QStringLiteral("z") };
    Graph *g = plot243(w, a, cols, Graph::LineSymbols);
    check243(g->axisTitle(QwtPlot::yLeft).contains(QLatin1Char('N')), "c: unit of the original");
    for (Table *t : { b, none }) {
        Graph *copy = clone243(w, g, t);
        const QString title = copy ? copy->axisTitle(QwtPlot::yLeft) : QString();
        check243(copy && title == plot243(w, t, cols, Graph::LineSymbols)->axisTitle(QwtPlot::yLeft),
                 "c: title '" + title + "' for " + t->name());
    }
    g->setAxisTitle(QwtPlot::yLeft, QStringLiteral("Load / N"));
    Graph *copy = clone243(w, g, b);
    check243(copy && copy->axisTitle(QwtPlot::yLeft) == QLatin1String("Load / N"), "c: own title");
}

//! 243d: the legend of a pie kept the names and percentages of the first table.
void pieLegend243d(ApplicationWindow *w)
{
    Table *a = table243(w, QStringLiteral("PieA"), { QStringLiteral("x"), QStringLiteral("y") }, 1, 3);
    Table *b = table243(w, QStringLiteral("PieB"), { QStringLiteral("x"), QStringLiteral("y") }, 1, 4);
    Graph *copy = clone243(w, plot243(w, a, { QStringLiteral("y") }, Graph::Pie), b);
    const QString text = copy && copy->legend() ? copy->legend()->text() : QString();
    check243(text.contains(QLatin1String("10.0")) && text.contains(QLatin1String("40.0"))
                     && !text.contains(QLatin1String("16.7"))
                     && text.count(QLatin1String("\\p{")) == 4,
             "d: legend '" + text + "'");
}

//! 243e: the raw columns of the new table were drawn on the axes of a Q-Q plot or of stacked bars.
void calculatedSheets243e(ApplicationWindow *w)
{
    const QStringList names { QStringLiteral("y"), QStringLiteral("z") };
    Table *raw = table243(w, QStringLiteral("Raw"), kXYZ243, 1);
    Table *qq = table243(w, QStringLiteral("RawQQ"),
                         { QStringLiteral("Theoretical_Quantile"), QStringLiteral("Sample") }, 1);
    Table *qq2 = table243(w, QStringLiteral("OtherQQ"),
                          { QStringLiteral("Theoretical_Quantile"), QStringLiteral("Sample") }, 2);
    Table *bars = table243(w, QStringLiteral("Bars"), kXYZ243, 1);
    bars->setWindowLabel(QStringLiteral("StackedBars"));
    Table *hidden = w->newHiddenTable(10, 2, QStringLiteral("Fft"));
    for (int r = 0; r < 10; ++r) {
        hidden->column(0)->setValueAt(r, r);
        hidden->column(1)->setValueAt(r, r);
    }
    hidden->d_future_table->setProperty("_tg_result_sheet", true);
    Graph *ofQQ = plot243(w, qq, { QStringLiteral("Sample") }, Graph::Scatter);
    const int windows = w->windowsList().size();
    for (Graph *g : { ofQQ, plot243(w, bars, names, Graph::VerticalBars),
                      plot243(w, hidden, { hidden->colLabel(1) }, Graph::Line) }) {
        ApplicationWindow::BatchCloneColumns columns;
        check243(!clone243(w, g, raw, &columns) && columns.analysis.size() == g->curves(),
                 "e: graph " + QString(g->multiLayerParent()->name()));
    }
    check243(w->windowsList().size() == windows + 2, "e: no window is left");
    check243(clone243(w, ofQQ, qq2) != nullptr, "e: another sheet of the same kind");
}

//! Runs \a action; \a answer handles each dialog, and the texts of the messages are returned.
QStringList drive243(const std::function<void()> &action, const std::function<void(QDialog *)> &answer)
{
    QStringList messages;
    QList<QPointer<QWidget>> seen;
    QTimer timer;
    timer.setInterval(20);
    QObject::connect(&timer, &QTimer::timeout, [&]() {
        auto *dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dlg || seen.contains(dlg))
            return;
        seen << dlg;
        if (auto *box = qobject_cast<QMessageBox *>(dlg)) {
            messages << box->text().split(QLatin1Char('\n'));
            box->reject();
            return;
        }
        answer(dlg);
    });
    timer.start();
    action();
    return messages;
}

//! 243f: the dialog says why there is no graph, and what still shows the original data; a graph drawn
//! from a template has the unit of its own columns.
void batchDialog243f(const QString &lang)
{
    QTemporaryDir dir;
    const QByteArray prevIni = qgetenv("TORIGRAPH_SETTINGS_INI");
    const QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    const bool prevNoNative = QCoreApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
    qputenv("TORIGRAPH_SETTINGS_INI", dir.filePath("user.ini").toLocal8Bit());
    qApp->setProperty("torigraph_noninteractive", QVariant());
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true);
    auto *w = new ApplicationWindow();
    w->applyUserSettings();
    w->switchToLanguage(lang);
    if (!ApplicationWindow::isNonInteractiveContext(w)) {
        table243(w, QStringLiteral("New"), kXYZ243, 2, 10, QStringLiteral("K"));
        auto graphs = [w]() {
            QList<MultiLayer *> list;
            for (MyWidget *win : w->windowsList()) {
                if (auto *ml = qobject_cast<MultiLayer *>(win)) {
                    ml->askOnCloseEvent(false);
                    list << ml;
                }
            }
            return list;
        };
        auto checkNew = [](QDialog *dlg) {
            auto *list = dlg->findChild<QTabWidget *>()->widget(0)->findChild<QListWidget *>();
            for (int i = 0; i < list->count(); ++i)
                list->item(i)->setCheckState(list->item(i)->text().startsWith(QLatin1String("New"))
                                                     ? Qt::Checked
                                                     : Qt::Unchecked);
        };
        auto duplicate = [&](Graph *g) {
            w->activateSubWindow(g->multiLayerParent());
            return drive243([w]() { w->showBatchPlotDialog(); }, [&](QDialog *dlg) {
                checkNew(dlg);
                dlg->accept();
            });
        };

        Table *qq = table243(w, QStringLiteral("QQ"),
                             { QStringLiteral("Theoretical_Quantile"), QStringLiteral("Sample") }, 1);
        Graph *g = plot243(w, qq, { QStringLiteral("Sample") }, Graph::Scatter);
        int before = graphs().size();
        QStringList messages = duplicate(g);
        const QString refused = QStringLiteral("New: ")
                + ApplicationWindow::tr("No graph was made: the original graph shows values that were "
                                        "calculated from its data (%1). Make this kind of graph from "
                                        "the worksheet itself.")
                          .arg(QStringLiteral("QQ_Sample"));
        check243(messages == QStringList(refused) && graphs().size() == before,
                 "f: message for a Q-Q plot (" + lang + "): " + messages.join(QLatin1Char('|')));

        Table *old = table243(w, QStringLiteral("Old"), kXYZ243, 1, 10, QStringLiteral("N"));
        Matrix *m = w->newMatrix(QStringLiteral("Mat"), 4, 4);
        g = plot243(w, old, { QStringLiteral("y"), QStringLiteral("z") }, Graph::LineSymbols);
        const QString qpt = dir.filePath("t243.qpt");
        QFile f(qpt);
        check243(f.open(QIODevice::WriteOnly)
                         && f.write((SciDAVis::schemaVersion()
                                     + " template file formula_log_base=\"10\"\n"
                                     + g->multiLayerParent()->saveAsTemplate(
                                             w->windowGeometryInfo(g->multiLayerParent())))
                                            .toUtf8())
                                 > 0,
                 "f: write the template");
        f.close();
        g->plotSpectrogram(m, Graph::ColorMap);
        before = graphs().size();
        messages = duplicate(g);
        const QString unchanged = QStringLiteral("New: ")
                + ApplicationWindow::tr("Still shown as in the original graph, because it does not "
                                        "come from a worksheet column: %1")
                          .arg(QStringLiteral("Mat"));
        check243(messages == QStringList(unchanged) && graphs().size() == before + 1,
                 "f: message for a matrix (" + lang + "): " + messages.join(QLatin1Char('|')));
        if (lang == QLatin1String("ja"))
            check243(!refused.contains(QLatin1String("No graph"))
                             && !unchanged.contains(QLatin1String("Still")),
                     "f: translations");

        const QList<MultiLayer *> known = graphs();
        messages = drive243([w]() { w->showBatchPlotDialog(); }, [&](QDialog *dlg) {
            if (auto *edit = dlg->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"))) {
                edit->setText(QDir::toNativeSeparators(qpt));
                dlg->accept();
                return;
            }
            checkNew(dlg);
            for (QPushButton *b : dlg->findChildren<QPushButton *>()) {
                if (b->text() == ApplicationWindow::tr("Browse .qpt...")) {
                    QTimer::singleShot(0, dlg, [b, dlg]() {
                        b->click(); // returns when the file dialog is closed
                        dlg->accept();
                    });
                }
            }
        });
        int made = 0;
        for (MultiLayer *ml : graphs()) {
            if (known.contains(ml))
                continue;
            ++made;
            const QString title = ml->activeGraph()->axisTitle(QwtPlot::yLeft);
            check243(title.contains(QLatin1Char('K')) && !title.contains(QLatin1Char('N')),
                     "f: title '" + title + "' from a template (" + lang + ")");
        }
        check243(made == 1 && messages.isEmpty(), "f: one graph from the template");
    } else {
        std::cout << "[INFO] Suite 243f: window is non-interactive, check skipped\n";
    }
    w->savedProject();
    w->setOleEmbeddedMode(true);
    delete w;
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, prevNoNative);
    qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
    if (prevIni.isNull())
        qunsetenv("TORIGRAPH_SETTINGS_INI");
    else
        qputenv("TORIGRAPH_SETTINGS_INI", prevIni);
}
} // namespace

int runSuite243ReviewGraphCopies(ApplicationWindow *mw)
{
    g243Failures = 0;
    if (!mw)
        return 1;
    for (const QString &lang : { QStringLiteral("en"), QStringLiteral("ja") }) {
        Win243 win(lang);
        boxRows243a(win.w);
        histogramBins243b(win.w);
        axisUnits243c(win.w);
        pieLegend243d(win.w);
        calculatedSheets243e(win.w);
    }
    for (const QString &lang : { QStringLiteral("en"), QStringLiteral("ja") }) {
        batchDialog243f(lang);
    }
    if (g243Failures == 0)
        std::cout << "[PASS] Suite 243 passed.\n";
    return g243Failures == 0 ? 0 : 1;
}
