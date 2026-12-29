/***************************************************************************
    File                 : ole_test_suites_246.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 246: analyses and their results (review round 11).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "FFTDialog.h"
#include "FunctionCurve.h"
#include "Graph.h"
#include "InterpolationDialog.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "MyParser.h"
#include "PlotCurve.h"
#include "PlotWizard.h"
#include "PolynomFitDialog.h"
#include "RecalcEngine.h"
#include "ScriptingEnv.h"
#include "SigmoidalFit.h"
#include "SmoothCurveDialog.h"
#include "Table.h"
#include "TableStatistics.h"
#include "future/core/Project.h"
#include "future/core/column/Column.h"
#include "future/table/future_Table.h"

#include <QCheckBox>
#include <QComboBox>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QListWidget>
#include <QSpinBox>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QUndoStack>
#include <cmath>

namespace {
int g246Failures = 0;

void check246(bool ok, const QString &what)
{
    if (ok)
        return;
    ++g246Failures;
    std::cerr << "Suite 246 FAIL: " << what.toStdString() << std::endl;
}

void pump246(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

//! A hidden application window in the given language, deleted without questions.
struct Win246
{
    ApplicationWindow *w;
    QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    bool prevQuit = QApplication::quitOnLastWindowClosed();
    explicit Win246(const QString &lang) : w(new ApplicationWindow())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        w->setHeadlessMode(true);
        w->setAttribute(Qt::WA_DontShowOnScreen, true);
        w->applyUserSettings();
        w->switchToLanguage(lang);
        w->resize(1100, 760);
        w->show();
        pump246();
    }
    ~Win246()
    {
        w->savedProject();
        w->setOleEmbeddedMode(true);
        delete w;
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuit);
    }
};
//! A worksheet X = 1..rows, Y = 0.1 X^2, E = X / 100 (Y error).
Table *table246(ApplicationWindow *w, int rows)
{
    Table *t = w->newTable(w->generateUniqueName(QStringLiteral("R246")), rows, 3);
    for (int r = 0; r < rows; ++r) {
        const double x = r + 1;
        t->setCell(r, 0, x);
        t->setCell(r, 1, 0.1 * x * x);
        t->setCell(r, 2, x / 100);
    }
    t->column(2)->setPlotDesignation(SciDAVis::yErr);
    return t;
}

QString xs246(const QwtPlotCurve *c)
{
    QStringList out;
    for (int i = 0; c && i < c->dataSize(); ++i)
        out << QString::number(c->x(i), 'g', 6);
    return out.join(QLatin1Char(' '));
}

QString run246(int from, int to)
{
    QStringList out;
    for (int x = from; x <= to; ++x)
        out << QString::number(x);
    return out.join(QLatin1Char(' '));
}

struct Edit246
{
    QString name;
    std::function<void(future::Table *)> run;
    QString x; //!< X of the curve made from X = 5..12
    int steps = 1; //!< Undo steps
};

// 246a: a curve made from part of the rows, its error bars and its fit go with their data when
// rows are inserted or removed; Undo and Redo too.
void rowRange246(ApplicationWindow *w)
{
    const QString all = run246(5, 12);
    const QVector<Edit246> edits = {
        { "insert at the top", [](future::Table *t) { t->insertRows(0, 2); }, all },
        { "insert before the first row", [](future::Table *t) { t->insertRows(4, 3); }, all },
        { "insert inside", [](future::Table *t) { t->insertRows(6, 1); }, all },
        { "insert after the last row", [](future::Table *t) { t->insertRows(12, 2); }, all },
        { "append", [](future::Table *t) { t->appendRows(5); }, all },
        { "remove at the top", [](future::Table *t) { t->removeRows(0, 2); }, all },
        { "remove across the start", [](future::Table *t) { t->removeRows(2, 4); }, run246(7, 12) },
        { "remove inside", [](future::Table *t) { t->removeRows(6, 2); }, "5 6 9 10 11 12" },
        { "remove across the end", [](future::Table *t) { t->removeRows(10, 6); }, run246(5, 10) },
        { "remove all of them", [](future::Table *t) { t->removeRows(3, 10); }, QString() },
        { "insert, then remove",
          [](future::Table *t) { t->insertRows(0, 2); t->removeRows(12, 3); }, run246(5, 10), 2 },
        { "shorter and longer again",
          [](future::Table *t) { t->setRowCount(8); t->setRowCount(20); }, run246(5, 8), 2 },
    };
    for (const Edit246 &e : edits) {
        const QString what = QStringLiteral("246a: %1: ").arg(e.name);
        Table *t = table246(w, 20);
        future::Table *ft = t->d_future_table;
        QUndoStack *undo = ft->undoStack();
        MultiLayer *ml = w->multilayerPlot(t, { t->colName(1), t->colName(2) }, Graph::Scatter, 4, 11);
        Graph *g = ml->activeGraph();
        const auto shown = [&](int i) { return xs246(g->curve(i)); };
        check246(shown(0) == all && shown(1) == all, what + "before: " + shown(0) + " / " + shown(1));
        e.run(ft);
        pump246(20);
        check246(shown(0) == e.x, what + shown(0));
        check246(shown(1) == e.x, what + "error bars: " + shown(1));
        for (int i = 0; i < e.steps; ++i)
            undo->undo();
        pump246(20);
        check246(shown(0) == all && shown(1) == all, what + "Undo: " + shown(0) + " / " + shown(1));
        auto *dc = dynamic_cast<DataCurve *>(g->curve(0));
        check246(dc && dc->startRow() == 4 && dc->endRow() == 11, what + "row range after Undo");
        for (int i = 0; i < e.steps; ++i)
            undo->redo();
        pump246(20);
        check246(shown(0) == e.x, what + "Redo: " + shown(0));
    }

    // sorting keeps the positions, the curve of the whole column takes in all rows
    Table *t = table246(w, 20);
    future::Table *ft = t->d_future_table;
    Graph *part = w->multilayerPlot(t, { t->colName(1) }, Graph::Scatter, 4, 11)->activeGraph();
    Graph *full = w->multilayerPlot(t, { t->colName(1) }, Graph::Scatter)->activeGraph();
    ft->sortColumns(t->column(0), { t->column(0), t->column(1), t->column(2) }, false);
    pump246(20);
    check246(part->curve(0)->dataSize() == 8 && qAbs(part->curve(0)->x(0) - 16) < 1e-9,
             "246a: sorted: " + xs246(part->curve(0)));
    ft->insertRows(0, 1);
    t->setCell(0, 0, 40.0);
    t->setCell(0, 1, 1.0);
    pump246(20);
    check246(full->curve(0)->dataSize() == 21 && part->curve(0)->dataSize() == 8,
             "246a: whole column: " + xs246(full->curve(0)));
}

//! The project saved and opened again, for \a look.
void reopened246(ApplicationWindow *w, const QString &what, const std::function<void(ApplicationWindow *)> &look)
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("p.sciprj"));
    check246(w->writeProjectFile(w->projectFolder(), path), what + "save");
    ApplicationWindow *back = w->openProject(path);
    check246(back != nullptr, what + "not reopened");
    if (!back)
        return;
    look(back);
    back->savedProject();
    back->setOleEmbeddedMode(true);
    delete back;
}

// 246b: histograms, box plots and pies made from part of the rows
void rowRangeOther246(ApplicationWindow *w)
{
    QStringList emptied; // graphs all of whose rows were removed
    for (int style : { int(Graph::Histogram), int(Graph::Box), int(Graph::Pie) }) {
        const QString what = QStringLiteral("246b: style %1: ").arg(style);
        Table *t = table246(w, 20);
        const auto points = [](Graph *g) {
            QStringList out;
            const QwtPlotCurve *c = g->curve(0);
            for (int i = 0; c && i < c->dataSize(); ++i)
                out << QString::number(c->y(i), 'g', 6);
            return out.join(QLatin1Char(' '));
        };
        Graph *g = w->multilayerPlot(t, { t->colName(1) }, style, 4, 11)->activeGraph();
        const QString before = points(g);
        t->d_future_table->insertRows(0, 2);
        pump246(20);
        check246(!before.isEmpty() && points(g) == before, what + before + " -> " + points(g));
        t->d_future_table->removeRows(5, 10);
        pump246(20);
        check246(points(g) != before, what + "still drawn after all its rows were removed");
        t->d_future_table->undoStack()->undo();
        pump246(20);
        check246(points(g) == before, what + "Undo: " + points(g));
        t->d_future_table->removeRows(5, 10);
        emptied << g->multiLayerParent()->name();
    }
    Table *t = table246(w, 20);
    emptied << w->multilayerPlot(t, { t->colName(1), t->colName(2) }, Graph::Scatter, 4, 11)->name();
    t->d_future_table->removeRows(3, 10);
    reopened246(w, "246b: emptied: ", [&](ApplicationWindow *back) {
        for (int i = 0; i < emptied.size(); ++i) {
            MultiLayer *ml = nullptr;
            for (MyWidget *win : back->windowsList()) {
                if (win->name() == emptied.at(i))
                    ml = qobject_cast<MultiLayer *>(win);
            }
            Graph *g = ml ? ml->activeGraph() : nullptr;
            check246(g && g->curves() == (i == 3 ? 2 : 1), QStringLiteral("246b: emptied graph %1 reopened with %2 curves").arg(i).arg(g ? g->curves() : -1));
        }
    });
}

// 246c: Undo of a graph step made before the rows were inserted or removed
void rowRangeGraphUndo246(ApplicationWindow *w)
{
    for (bool whole : { false, true }) {
        for (int edit = 0; edit < 3; ++edit) {
            const QString what = QStringLiteral("246c: %1, edit %2: ").arg(whole ? "whole column" : "rows 5-12").arg(edit);
            Table *t = table246(w, 20);
            MultiLayer *ml = whole ? w->multilayerPlot(t, { t->colName(1) }, Graph::Scatter)
                                   : w->multilayerPlot(t, { t->colName(1) }, Graph::Scatter, 4, 11);
            pump246(20);
            const QString before = ml->captureUndoSnapshot();
            ml->activeGraph()->setXAxisTitle(QStringLiteral("changed"));
            ml->pushUndoSnapshot(QStringLiteral("title"), before);
            future::Table *ft = t->d_future_table;
            if (edit == 0) {
                ft->insertRows(0, 2);
                t->setCell(0, 0, 90.0);
                t->setCell(0, 1, 9.0);
                t->setCell(1, 0, 91.0);
                t->setCell(1, 1, 9.0);
            } else if (edit == 1) {
                ft->removeRows(10, 10);
            } else {
                ft->removeRows(10, 10);
                ft->undoStack()->undo();
            }
            pump246(20);
            const QString now = xs246(ml->activeGraph()->curve(0));
            ml->undoStack()->undo();
            pump246(20);
            Graph *g = ml->activeGraph();
            check246(g && xs246(g->curve(0)) == now, what + now + " -> " + xs246(g ? g->curve(0) : nullptr));
            ml->undoStack()->redo();
            pump246(20);
            g = ml->activeGraph();
            check246(g && xs246(g->curve(0)) == now, what + "Redo: " + xs246(g ? g->curve(0) : nullptr));
            // the curve goes on following the table
            ft->insertRows(0, 1);
            pump246(20);
            check246(g && xs246(g->curve(0)) == now, what + "one more row: " + xs246(g ? g->curve(0) : nullptr));
        }
    }
}

double cell246(Table *t, int row, int col)
{
    return t && col < t->numCols() && row < t->numRows() && !t->column(col)->isInvalid(row)
            ? t->column(col)->valueAt(row)
            : qQNaN();
}

//! The worksheet made last whose name contains \a part.
Table *sheet246(ApplicationWindow *w, const QString &part)
{
    Table *found = nullptr;
    for (MyWidget *win : w->windowsList()) {
        auto *t = qobject_cast<Table *>(win);
        if (t && t->name().contains(part) && (!found || t->name() > found->name()))
            found = t;
    }
    return found;
}

QString values246(Table *t)
{
    QStringList out;
    for (int r = 0; t && r < t->numRows(); ++r) {
        for (int c = 0; c < t->numCols(); ++c) {
            if (t->column(c)->columnMode() == SciDAVis::ColumnMode::Numeric && !t->column(c)->isInvalid(r))
                out << QString::number(t->column(c)->valueAt(r), 'g', 6);
        }
    }
    return out.join(QLatin1Char(' '));
}

// 246d: the result sheet of a fit of rows 5-12 of a worksheet
void worksheetLink246(ApplicationWindow *w)
{
    Table *t = table246(w, 20);
    future::Table *ft = t->d_future_table;
    auto *dlg = new LinearFitXDialog(w, nullptr, t, w);
    dlg->findChild<QSpinBox *>(QStringLiteral("xfRowFromSpin_LinearFit"))->setValue(5);
    dlg->findChild<QSpinBox *>(QStringLiteral("xfRowToSpin_LinearFit"))->setValue(12);
    dlg->accept();
    delete dlg;
    pump246();
    RecalcManager *rm = RecalcManager::instance(w);
    const QVector<int> links = rm->linkIds();
    check246(!links.isEmpty(), "246d: no link");
    if (links.isEmpty())
        return;
    const int link = links.last();
    Table *sheet = rm->linkResultTable(link);
    const auto settle = [&]() {
        pump246(20);
        rm->recalculateAll();
        pump246(20);
    };
    const QString fitted = values246(sheet);
    check246(fitted.contains(QLatin1String("1.7")), "246d: " + fitted);
    ft->insertRows(0, 2);
    settle();
    check246(values246(sheet) == fitted, "246d: 2 rows inserted: " + values246(sheet));
    check246(rm->linkParams(link).value("startRow").toInt() == 6 && rm->linkParams(link).value("endRow").toInt() == 13,
             "246d: rows of the link after the insertion");
    // saved and opened again
    reopened246(w, "246d: ", [&](ApplicationWindow *back) {
        back->table(t->name())->d_future_table->insertRows(0, 1);
        pump246(20);
        RecalcManager::instance(back)->recalculateAll();
        pump246(20);
        check246(values246(back->table(sheet->name())) == fitted,
                 "246d: reopened: " + values246(back->table(sheet->name())));
    });
    ft->removeRows(3, 10); // all but the last one
    settle();
    check246(!rm->lastErrorForLink(link).isEmpty(), "246d: a fit of one row without an error");
    ft->undoStack()->undo();
    settle();
    check246(values246(sheet) == fitted && rm->lastErrorForLink(link).isEmpty(), "246d: Undo: " + values246(sheet));
    ft->removeRows(5, 10); // all of them
    settle();
    check246(!rm->lastErrorForLink(link).isEmpty(), "246d: a fit without rows without an error");
    ft->undoStack()->undo();
    settle();
    ft->undoStack()->undo();
    settle();
    check246(values246(sheet) == fitted && rm->linkParams(link).value("startRow").toInt() == 4,
             "246d: both undone: " + values246(sheet));
}

// 246e: Row Statistics stays with its rows
void rowStatistics246(ApplicationWindow *w)
{
    Table *t = table246(w, 20);
    t->column(2)->setPlotDesignation(SciDAVis::Y);
    TableStatistics *s = w->newTableStatistics(t, TableStatistics::StatRow, { 4, 5, 9 });
    const auto sums = [s]() {
        QStringList out;
        for (int r = 0; r < s->numRows(); ++r)
            out << QStringLiteral("%1:%2").arg(cell246(s, r, 0)).arg(cell246(s, r, 6), 0, 'g', 6);
        return out.join(QLatin1Char(' '));
    };
    check246(sums() == "5:5 6:6 10:10", "246e: " + sums());
    t->d_future_table->insertRows(0, 2);
    pump246(20);
    check246(sums() == "7:5 8:6 12:10", "246e: inserted: " + sums());
    t->d_future_table->removeRows(7, 1);
    pump246(20);
    check246(sums() == "7:5 11:10", "246e: removed: " + sums());
    t->d_future_table->undoStack()->undo();
    pump246(20);
    check246(sums() == "7:5 8:6 12:10", "246e: Undo: " + sums());
    t->d_future_table->undoStack()->undo();
    pump246(20);
    check246(sums() == "5:5 6:6 10:10", "246e: both undone: " + sums());
}

// 246f: the Linear Fit dialog uses the X column that was chosen, with and without a graph
void fitColumns246(ApplicationWindow *w)
{
    Table *t = w->newTable(w->generateUniqueName(QStringLiteral("F246")), 12, 3);
    for (int r = 0; r < 12; ++r) {
        t->setCell(r, 0, 2.0 * (r + 1));
        t->setCell(r, 1, 10 * (r + 1) + r % 2);
        t->setCell(r, 2, 3 * (r + 1));
    }
    t->setColName(0, "X");
    t->setColName(1, "X2");
    t->setColName(2, "Y");
    RecalcManager *rm = RecalcManager::instance(w);
    const auto fit = [&](const QString &x, bool plot) {
        const QList<MyWidget *> before = w->windowsList();
        auto *dlg = new LinearFitXDialog(w, nullptr, t, w);
        auto *xCol = dlg->findChild<QComboBox *>(QStringLiteral("xfXColCombo_LinearFit"));
        auto *yCol = dlg->findChild<QComboBox *>(QStringLiteral("xfYColCombo_LinearFit"));
        auto *box = dlg->findChild<QCheckBox *>(QStringLiteral("xfPlotResultCheck_LinearFit"));
        yCol->setCurrentIndex(yCol->findText(QStringLiteral("Y")));
        xCol->setCurrentIndex(x.isEmpty() ? 0 : xCol->findText(x));
        check246(box->isEnabled() == !x.isEmpty(), "246f: 'Plot Result Curve on Graph' for X = '" + x + "'");
        if (plot)
            box->click();
        dlg->accept();
        delete dlg;
        pump246(20);
        QString sheets, graphs;
        for (MyWidget *win : w->windowsList()) {
            if (before.contains(win))
                continue;
            if (auto *sheet = qobject_cast<Table *>(win))
                sheets += values246(sheet);
            if (auto *ml = qobject_cast<MultiLayer *>(win))
                graphs += " graph " + xs246(ml->activeGraph()->curve(0));
        }
        return sheets + graphs;
    };
    const QString x2 = fit("X2", false);
    check246(x2.contains(QLatin1String("0.29931")), "246f: X2: " + x2);
    check246(!x2.contains("graph"), "246f: a graph without the tick");
    const QString x2Graph = fit("X2", true);
    check246(x2Graph == x2 + " graph 10 21 30 41 50 61 70 81 90 101 110 121", "246f: X2 with a graph: " + x2Graph);
    const QString row = fit(QString(), false);
    check246(fit("X", false).contains(QLatin1String("1.5")) && row.contains(QLatin1String("3 "))
                     && !row.contains(QLatin1String("1.5")),
             "246f: row index: " + row);
    // the row index is kept by the recalculation
    Table *sheet = rm->linkResultTable(rm->linkIds().at(rm->linkIds().size() - 2));
    t->setCell(0, 0, 2.5);
    pump246(20);
    rm->recalculateAll();
    pump246(20);
    check246(values246(sheet) == row, "246f: row index, recalculated: " + values246(sheet));
}

// 246g: 'Plot Result Curve on Graph' is not offered where a worksheet result has no graph
void plotBox246(ApplicationWindow *w)
{
    Table *t = table246(w, 20);
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Scatter);
    for (bool graph : { false, true }) {
        Graph *g = graph ? ml->activeGraph() : nullptr;
        Table *src = graph ? nullptr : t;
        PolynomFitDialog poly(w);
        SmoothCurveDialog smooth(SmoothFilter::Average, w);
        InterpolationDialog interp(w);
        if (graph) {
            poly.setGraph(g);
            smooth.setGraph(g);
            interp.setGraph(g);
        } else {
            poly.setSourceTable(t);
            smooth.setSourceTable(t);
            interp.setSourceTable(t);
        }
        IntegrationXDialog integ(w, g, src, w);
        DifferentiationXDialog diff(w, g, src, w);
        LinearFitXDialog line(w, g, src, w);
        for (QDialog *d : std::initializer_list<QDialog *>{ &poly, &smooth, &interp, &integ, &diff, &line }) {
            QCheckBox *box = nullptr;
            for (QCheckBox *c : d->findChildren<QCheckBox *>()) {
                if (c->objectName().startsWith(QLatin1String("xfPlotResultCheck_")))
                    box = c;
            }
            check246(box && box->isEnabled() == (graph || d == &line),
                     QStringLiteral("246g: %1, %2").arg(d->windowTitle(), graph ? "graph" : "worksheet"));
        }
    }
}

// 246h: the column buttons of the plot wizard with a worksheet that has no columns
void plotWizard246(ApplicationWindow *w)
{
    PlotWizard wizard(w);
    wizard.insertTablesList({ QStringLiteral("Empty"), QStringLiteral("T") });
    wizard.setColumnsList({ QStringLiteral("T_1"), QStringLiteral("T_2") });
    wizard.changeColumnsList(QStringLiteral("Empty"));
    wizard.addCurve();
    wizard.addXCol(); // crashed
    wizard.changeColumnsList(QStringLiteral("T"));
    wizard.addXCol();
    wizard.changeColumnsList(QStringLiteral("Empty"));
    wizard.addYCol();
    wizard.addZCol();
    wizard.changeColumnsList(QStringLiteral("T"));
    wizard.addYCol();
    wizard.changeColumnsList(QStringLiteral("Empty"));
    wizard.addXErrCol();
    wizard.addYErrCol();
    const QList<QListWidget *> lists = wizard.findChildren<QListWidget *>();
    QStringList curves;
    for (QListWidget *l : lists) {
        if (l->count() == 1)
            curves << l->item(0)->text();
    }
    check246(curves == QStringList(QStringLiteral("Empty: 1(X), 1(Y)")), "246h: " + curves.join('|'));
}

// 246i: Fit Sigmoidal: A1 is the initial and A2 the final value also of a falling curve.
void fallingSigmoid246(ApplicationWindow *w)
{
    const double cases[][4] = { { 9, 1, 5, 0.7 }, { 1, 9, 2, 0.3 }, { 9, 1, 2, 0.3 }, { 300, 20, 8, 0.5 } };
    for (const auto &p : cases) {
        Table *t = table246(w, 51);
        for (int r = 0; r < 51; ++r) {
            const double x = 0.2 * r;
            t->setCell(r, 0, x);
            t->setCell(r, 1, p[1] + (p[0] - p[1]) / (1 + std::exp((x - p[2]) / p[3])));
        }
        Graph *g = w->multilayerPlot(t, { t->colName(1) }, Graph::Scatter)->activeGraph();
        SigmoidalFit fit(w, g, g->curve(0)->title().text());
        fit.fit();
        QStringList found;
        bool ok = fit.results().size() == 4;
        for (int i = 0; ok && i < 4; ++i) {
            found << QString::number(fit.results()[i], 'g', 6);
            ok = std::fabs(fit.results()[i] - p[i]) < 1e-3 * p[i];
        }
        check246(ok, QStringLiteral("246i: from %1 to %2: ").arg(p[0]).arg(p[1]) + found.join(' '));
    }
}
//! A link made by a worksheet tool, its result sheet and what the sheet shows.
struct Tool246
{
    QString name;
    int link;
    QString sheet;
    QString values;
};

//! Every worksheet tool of the Analysis menu on the rows \a from to the last one of \a t.
QVector<Tool246> toolsToEnd246(ApplicationWindow *w, Table *t, int from)
{
    QVector<Tool246> out;
    RecalcManager *rm = RecalcManager::instance(w);
    for (int i = 0; i < 6; ++i) {
        QScopedPointer<QDialog> d;
        if (i == 0) {
            d.reset(new LinearFitXDialog(w, nullptr, t, w));
        } else if (i == 1) {
            auto *poly = new PolynomFitDialog(w);
            poly->setSourceTable(t);
            d.reset(poly);
        } else if (i == 2) {
            auto *smooth = new SmoothCurveDialog(SmoothFilter::Average, w);
            smooth->setSourceTable(t);
            d.reset(smooth);
        } else if (i == 3) {
            auto *interp = new InterpolationDialog(w);
            interp->setSourceTable(t);
            d.reset(interp);
        } else if (i == 4) {
            d.reset(new IntegrationXDialog(w, nullptr, t, w));
        } else {
            d.reset(new DifferentiationXDialog(w, nullptr, t, w));
        }
        for (QSpinBox *s : d->findChildren<QSpinBox *>()) {
            if (s->objectName().startsWith(QLatin1String("xfRowFromSpin_")))
                s->setValue(from);
        }
        const QString name = d->windowTitle();
        const QVector<int> before = rm->linkIds();
        d->accept();
        d.reset();
        pump246(20);
        const QVector<int> after = rm->linkIds();
        check246(after.size() == before.size() + 1, "246j: no link: " + name);
        if (after.size() != before.size() + 1)
            continue;
        Table *sheet = rm->linkResultTable(after.last());
        check246(sheet && rm->linkParams(after.last()).value("endRow").toInt() == -1, "246j: rows of the link: " + name);
        if (sheet)
            out << Tool246{ name, after.last(), sheet->name(), values246(sheet) };
    }
    return out;
}

// 246j: a link on 'row n to the last one' stays with its data when all rows above it are removed;
// one on the whole worksheet goes on meaning the whole worksheet
void linkToEnd246(ApplicationWindow *w)
{
    RecalcManager *rm = RecalcManager::instance(w);
    Table *t = table246(w, 20);
    future::Table *ft = t->d_future_table;
    const QVector<Tool246> tools = toolsToEnd246(w, t, 5);
    const auto same = [&](const QString &what, int startRow, int touched) {
        if (touched >= 0) // an edit (an Undo step) that starts a recalculation
            t->setCell(touched, 1, t->cell(touched, 1));
        pump246(20);
        rm->recalculateAll();
        pump246(20);
        for (const Tool246 &tool : tools) {
            const QString now = values246(w->table(tool.sheet));
            check246(!now.isEmpty() && now == tool.values, "246j: " + what + tool.name + ": " + tool.values + " -> " + now);
            const QVariantMap p = rm->linkParams(tool.link);
            check246(p.value("startRow").toInt() == startRow && p.value("endRow").toInt() == -1,
                     QStringLiteral("246j: %1%2: rows %3 to %4").arg(what, tool.name).arg(p.value("startRow").toInt()).arg(p.value("endRow").toInt()));
        }
    };
    same("before: ", 4, 6);
    ft->removeRows(0, 4);
    same("rows above removed: ", 0, 2);
    reopened246(w, "246j: ", [&](ApplicationWindow *back) {
        Table *src = back->table(t->name());
        src->setCell(2, 1, src->cell(2, 1));
        pump246(20);
        RecalcManager::instance(back)->recalculateAll();
        pump246(20);
        for (const Tool246 &tool : tools)
            check246(values246(back->table(tool.sheet)) == tool.values,
                     "246j: reopened: " + tool.name + ": " + values246(back->table(tool.sheet)));
    });
    ft->undoStack()->undo(); // the edit
    ft->undoStack()->undo();
    same("Undo: ", 4, -1);
    ft->undoStack()->redo();
    same("Redo: ", 0, -1);
    same("Redo, edited: ", 0, 2);
    ft->insertRows(0, 2);
    t->setCell(0, 0, 90.0);
    t->setCell(0, 1, 9.0);
    same("rows inserted above: ", 2, 4);

    Table *all = table246(w, 20);
    const QVector<Tool246> whole = toolsToEnd246(w, all, 1);
    all->d_future_table->insertRows(0, 1);
    all->setCell(0, 0, 0.5);
    all->setCell(0, 1, 9.0);
    pump246(20);
    rm->recalculateAll();
    pump246(20);
    for (const Tool246 &tool : whole) {
        const QVariantMap p = rm->linkParams(tool.link);
        check246(values246(w->table(tool.sheet)) != tool.values && p.value("startRow").toInt() == 0
                         && p.value("endRow").toInt() == -1,
                 "246j: whole worksheet: " + tool.name);
    }
}

// 246k: Normalize Columns and Normalize Selection do not take the scale from a masked cell
void normalizeMasked246(ApplicationWindow *w)
{
    for (bool selection : { false, true }) {
        for (bool all : { false, true }) { // only masked cells: they give the scale
            Table *t = w->newTable(w->generateUniqueName(QStringLiteral("N246")), 5, 2);
            const double y[] = { 1, 2, 4, 1000, 3 };
            for (int r = 0; r < 5; ++r)
                t->setCell(r, 1, y[r]);
            t->column(1)->setMasked(all ? Interval<int>(0, 4) : Interval<int>(3, 3));
            t->deselectAll();
            for (int r = 0; r < 5; ++r)
                t->setCellSelected(r, 1, true);
            if (selection)
                t->d_future_table->normalizeSelection();
            else
                t->d_future_table->normalizeColumns({ t->column(1) });
            const double max = all ? 1000 : 4;
            QStringList got;
            bool ok = true;
            for (int r = 0; r < 5; ++r) {
                got << QString::number(cell246(t, r, 1));
                ok = ok && qAbs(cell246(t, r, 1) - y[r] / max) < 1e-12;
            }
            check246(ok, QStringLiteral("246k: %1, %2: ").arg(selection ? "selection" : "columns", all ? "all masked" : "one masked") + got.join(' '));
        }
    }
}

// 246l: "1,5*x" is a list for the formula parser, which returned its last item, 5*x
void decimalComma246(ApplicationWindow *w)
{
    const double none = qQNaN();
    const QVector<QPair<QString, double>> formulas = {
        { "1.5*x", 3 },
        { "1,5*x", none },
        { "x*1,5", none },
        { "x+0,25", none },
        { "x, 5", none },
        { "(1,5)*x", none },
        { "sqrt(x)+0,5", none },
        { "y=1,5*x", none },
        { "k=1,5\nk*x", none },
        { "k=1,5; k*x", none },
        { "k=0,5*2\nk*x", none },
        { "k=3 # 1,5\nk*x # 2,5", 6 },
        { "E=70, E*x", 140 },
        { "E=70,2*E*x", 280 },
        { "E=70,\nE*x", 140 },
        { "E=70, n=2, E*x+\nn", 142 },
        { "max(1,5)*x", 10 },
        { "max(x,\n 7)", 7 },
        { "if(x>1,5,1)", 5 },
        { "min(x, max(1,5), 3)", 2 },
    };
    ScriptingEnv *env = ScriptingLangManager::newEnv("muParser", w);
    env->incref();
    for (const auto &f : formulas) {
        QScopedPointer<Script> script(env->newScript(f.first, nullptr, "246l"));
        QString error;
        QObject::connect(script.data(), &Script::error, script.data(),
                         [&error](const QString &message, const QString &, int) { error = message; });
        script->setDouble(2.0, "x");
        const QVariant v = script->eval();
        const bool refused = !v.isValid() && !error.isEmpty();
        check246(std::isnan(f.second) ? refused : (v.isValid() && qAbs(v.toDouble() - f.second) < 1e-12),
                 "246l: " + f.first + " = " + v.toString() + " " + error);
        if (f.first == QLatin1String("1,5*x"))
            check246(error.contains(QLatin1String("1.5")), "246l: message: " + error);
    }
    env->decref();
    for (const QString &f : { QStringLiteral("1,5*x"), QStringLiteral("x+0,25"), QStringLiteral("max(1,5)*x") }) {
        double x = 2.0, v = none;
        try {
            MyParser parser;
            parser.DefineVar(_T("x"), &x);
            parser.SetExpr(f);
            v = parser.Eval();
        } catch (const mu::ParserError &) {
        }
        check246(f.startsWith("max") ? v == 10 : std::isnan(v), "246l: MyParser: " + f + " = " + QString::number(v));
    }

    // a column shows the error in place of values, a matrix keeps them
    Table *t = table246(w, 4);
    t->setCommand(2, QStringLiteral("col(\"%1\")*1,5").arg(t->colLabel(0)));
    check246(!t->recalculate(2, false) && std::isnan(cell246(t, 1, 2)), "246l: column: " + values246(t));
    Matrix *m = w->newMatrix(w->generateUniqueName(QStringLiteral("M246")), 2, 2);
    m->setCell(1, 1, 7);
    m->setFormula(QStringLiteral("0,5*i"));
    check246(!m->recalculate() && m->cell(1, 1) == 7, QStringLiteral("246l: matrix: %1").arg(m->cell(1, 1)));
    // a function curve
    Graph *g = w->multilayerPlot(t, { t->colName(1) }, Graph::Scatter)->activeGraph();
    QList<double> range = { 0, 10 };
    check246(!g->addFunctionCurve(w, FunctionCurve::Normal, { "0,5*x" }, "x", range, 11) && g->curves() == 1,
             "246l: function curve");
    check246(g->addFunctionCurve(w, FunctionCurve::Normal, { "E=70, E*x" }, "x", range, 11) && g->curves() == 2,
             "246l: function curve with a parameter");
}

// 246m: the FFT dialog proposes the interval of the X that the transform takes: the row index for
// a column of names with a few numbers
void fftNames246(ApplicationWindow *w)
{
    for (bool names : { true, false }) {
        Table *t = table246(w, 6);
        t->column(0)->setColumnMode(SciDAVis::ColumnMode::Text);
        for (int r = 0; r < 6; ++r)
            t->setText(r, 0, names && r > 1 ? QStringLiteral("s%1").arg(r) : QString::number(10 * r));
        FFTDialog dlg(FFTDialog::onTable, w);
        dlg.setTable(t);
        dlg.activateRealColumn(1);
        const QList<QLineEdit *> edits = dlg.findChildren<QLineEdit *>();
        QStringList shown;
        for (QLineEdit *e : edits) {
            if (!qobject_cast<QComboBox *>(e->parentWidget()))
                shown << e->text();
        }
        check246(shown == QStringList(names ? "1" : "10"), "246m: interval " + shown.join('|'));
    }
}

// 246n: Cut keeps the cells and the titles, and says why, while another program holds the clipboard
// (simulated: the real clipboard is not touched)
void cutWhileBusy246(ApplicationWindow *w)
{
    qApp->setProperty("torigraph_test_clipboard_busy", true);
    const QString busy = QObject::tr(
            "The clipboard is in use by another program. Wait a moment and try again.");
    const auto told = [&](const char *what) {
        check246(w->statusBar()->currentMessage().contains(busy),
                 QStringLiteral("246n: %1: %2").arg(what, w->statusBar()->currentMessage()));
        w->statusBar()->clearMessage();
    };
    Table *t = table246(w, 4);
    t->setCellsSelected(0, 1, 3, 1);
    const QString before = values246(t);
    t->copySelection();
    told("copy");
    t->copySelectionWithHeaders();
    told("copy with headers");
    const int steps = t->d_future_table->undoStack()->count();
    t->cutSelection();
    told("cut");
    check246(values246(t) == before && t->d_future_table->undoStack()->count() == steps,
             "246n: cells after Cut: " + values246(t));

    Matrix *m = w->newMatrix(w->generateUniqueName(QStringLiteral("M246")), 2, 2);
    m->setCell(0, 0, 7);
    m->setCellsSelected(0, 0, 1, 1);
    m->copySelection();
    told("matrix: copy");
    m->cutSelection();
    told("matrix: cut");
    check246(m->cell(0, 0) == 7, QStringLiteral("246n: matrix: %1").arg(m->cell(0, 0)));
    m->d_future_matrix->cutSelection();
    told("matrix: cut from its menu");
    check246(m->cell(0, 0) == 7, QStringLiteral("246n: matrix: %1").arg(m->cell(0, 0)));

    Graph *g = w->multilayerPlot(t, { t->colName(1) }, Graph::Scatter)->activeGraph();
    g->setTitle(QStringLiteral("Title 246"));
    QMetaObject::invokeMethod(g, "cutTitle");
    told("title");
    check246(g->plotWidget()->title().text() == QLatin1String("Title 246"), "246n: title was removed");
    qApp->setProperty("torigraph_test_clipboard_busy", QVariant());
}

// 246o: X with a gap: the FFT dialog proposes the step of the data, the peak stays at its frequency
// and the user is told; evenly spaced data and irregular X as before
void fftGap246(ApplicationWindow *w)
{
    const auto peak = [&](const std::vector<double> &x, double f, QString *interval, int *rows) {
        Table *t = w->newTable(w->generateUniqueName(QStringLiteral("G246")), int(x.size()), 2);
        for (size_t i = 0; i < x.size(); ++i) {
            t->setCell(int(i), 0, x[i]);
            t->setCell(int(i), 1, std::sin(2 * M_PI * f * x[i]));
        }
        Graph *g = w->multilayerPlot(t, { t->colName(1) }, Graph::Line)->activeGraph();
        FFTDialog dlg(FFTDialog::onGraph, w);
        dlg.setGraph(g);
        *interval = dlg.boxSampling->text();
        const int before = w->windowsList().size();
        dlg.accept();
        double best = -1, at = 0;
        for (int i = before; i < w->windowsList().size(); ++i) {
            Table *r = qobject_cast<Table *>(w->windowsList().at(i));
            if (!r || r->numCols() != 5)
                continue;
            *rows = r->numRows();
            for (int k = 0; k < r->numRows(); ++k) {
                if (r->cell(k, 0) > 0.05 && r->cell(k, 3) > best) {
                    best = r->cell(k, 3);
                    at = r->cell(k, 0);
                }
            }
        }
        return at;
    };
    std::vector<double> even, paused, log;
    for (int i = 0; i < 200; ++i) {
        even.push_back(0.5 * i);
        paused.push_back(i < 80 ? 0.5 * i : 0.5 * (i + 150));
        log.push_back(std::pow(10.0, i / 100.0));
    }
    QString interval;
    int rows = 0;
    w->statusBar()->clearMessage();
    double f = peak(even, 0.8, &interval, &rows);
    check246(interval == "0.5" && rows == 200 && qAbs(f - 0.8) < 1e-9
                     && w->statusBar()->currentMessage().isEmpty(),
             QStringLiteral("246o: even: %1, %2 rows, %3").arg(interval).arg(rows).arg(f));
    f = peak(paused, 0.8, &interval, &rows);
    check246(interval == "0.5" && rows == 350 && qAbs(f - 0.8) < 0.01,
             QStringLiteral("246o: pause: %1, %2 rows, %3").arg(interval).arg(rows).arg(f));
    const QString said = w->statusBar()->currentMessage();
    const QString wanted = QObject::tr("\"%1\": %2 gap(s) in X were filled by linear interpolation at "
                                       "the usual step %3.").section(QStringLiteral("%2"), 1)
                                   .replace(QStringLiteral("%3"), QStringLiteral("0.5"));
    check246(said.contains(wanted), "246o: message: " + said);
    peak(log, 0.1, &interval, &rows);
    check246(rows == 200 && qAbs(interval.toDouble() - (log.back() - log.front()) / 199) < 1e-9,
             QStringLiteral("246o: logarithmic X: %1, %2 rows").arg(interval).arg(rows));
}
} // namespace

int runSuite246ReviewAnalyses(ApplicationWindow *mw)
{
    g246Failures = 0;
    if (!mw)
        return 1;
    for (const QString &lang : { QStringLiteral("en"), QStringLiteral("ja") }) {
        Win246 win(lang);
        if (lang == QLatin1String("en")) { // no text of the user interface
            rowRange246(win.w);
            rowRangeOther246(win.w);
            rowRangeGraphUndo246(win.w);
            rowStatistics246(win.w);
            fallingSigmoid246(win.w);
            normalizeMasked246(win.w);
            fftNames246(win.w);
            linkToEnd246(win.w);
        }
        cutWhileBusy246(win.w);
        fftGap246(win.w);
        decimalComma246(win.w);
        worksheetLink246(win.w);
        fitColumns246(win.w);
        plotBox246(win.w);
        plotWizard246(win.w);
    }
    if (g246Failures == 0)
        std::cout << "[PASS] Suite 246 passed.\n";
    return g246Failures == 0 ? 0 : 1;
}
