/***************************************************************************
    File                 : ole_test_suites_235.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 235: plots and statistics started from menus and ribbon.
                           One lettered block per fixed defect (235a, 235b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Folder.h"
#include "ModernRibbonAndHud.h"
#include "TableStatistics.h"

namespace {
int g235Failures = 0;

void check235(bool ok, const QString &what)
{
    if (ok)
        return;
    ++g235Failures;
    std::cerr << "Suite 235 FAIL: " << what.toStdString() << std::endl;
}

//! A window of its own for a block; `interactive` lets its dialogs open.
struct App235
{
    ApplicationWindow *w = new ApplicationWindow();
    QVariant prev = qApp->property("torigraph_noninteractive");
    explicit App235(bool interactive = false)
    {
        w->applyUserSettings();
        w->setUiStyle(ApplicationWindow::UiStyle::ToriGraph, false);
        w->setHeadlessMode(!interactive);
        qApp->setProperty("torigraph_noninteractive", !interactive);
        w->setAttribute(Qt::WA_DontShowOnScreen, true);
        w->show(); // sub-windows of a hidden main window cannot become active
    }
    ~App235()
    {
        w->setHeadlessMode(true);
        qApp->setProperty("torigraph_noninteractive", prev);
        w->savedProject();
        w->setOleEmbeddedMode(true);
        delete w;
    }
    ApplicationWindow *operator->() const { return w; }
};

//! Columns are "name" or "name:X|Y|Z|xErr|yErr" (default: first X, others Y).
Table *table235(ApplicationWindow *w, const QString &name, const QStringList &cols,
                const QVector<QVector<double>> &data)
{
    Table *t = w->newTable(name, data[0].size(), cols.size());
    for (int c = 0; c < cols.size(); ++c) {
        const QString role = cols[c].section(QLatin1Char(':'), 1);
        t->setColName(c, cols[c].section(QLatin1Char(':'), 0, 0));
        t->setColPlotDesignation(c, role == QLatin1String("X") ? SciDAVis::X
                                         : role == QLatin1String("Z")    ? SciDAVis::Z
                                         : role == QLatin1String("yErr") ? SciDAVis::yErr
                                         : role == QLatin1String("xErr") ? SciDAVis::xErr
                                         : role.isEmpty() && c == 0      ? SciDAVis::X
                                                                         : SciDAVis::Y);
        for (int r = 0; r < data[c].size(); ++r)
            if (std::isfinite(data[c][r]))
                t->setCell(r, c, data[c][r]);
    }
    w->activateSubWindow(t);
    return t;
}

void textColumn235(Table *t, int col, const QStringList &texts)
{
    t->column(col)->setColumnMode(SciDAVis::ColumnMode::Text);
    for (int r = 0; r < texts.size(); ++r)
        t->setText(r, col, texts[r]);
}

void maskRow235(Table *t, int row)
{
    for (int c = 0; c < t->numCols(); ++c)
        t->column(c)->setMasked(row);
}

void select235(Table *t, int r0, int c0, int r1, int c1)
{
    t->deselectAll();
    t->setCellsSelected(r0, c0, r1, c1, true);
}

template <class T> T *last235(ApplicationWindow *w)
{
    T *found = nullptr;
    for (MyWidget *m : w->windowsList())
        if (T *c = qobject_cast<T *>(m))
            found = c;
    return found;
}

Graph *lastGraph235(ApplicationWindow *w)
{
    MultiLayer *ml = last235<MultiLayer>(w);
    return ml ? ml->activeGraph() : nullptr;
}

QString column235(Table *t, int col)
{
    QStringList out;
    for (int r = 0; t && col < t->numCols() && r < t->numRows(); ++r)
        out << (t->column(col)->isInvalid(r) ? QStringLiteral("-")
                        : t->column(col)->columnMode() == SciDAVis::ColumnMode::Text
                        ? t->column(col)->textAt(r)
                        : QString::number(t->column(col)->valueAt(r), 'g', 12));
    return out.join(QLatin1Char(' '));
}

QString points235(const QwtPlotCurve *c)
{
    QStringList out;
    for (int i = 0; c && i < c->dataSize(); ++i)
        out << QString::number(c->y(i), 'g', 10);
    return out.join(QLatin1Char(' '));
}

void same235(const QString &got, const QString &want, const QString &what)
{
    check235(got == want, what + ": got '" + got + "', expected '" + want + "'");
}

//! Keeps dialogs off the desktop.
class HiddenDialogs235 : public QObject
{
public:
    HiddenDialogs235() { qApp->installEventFilter(this); }
    ~HiddenDialogs235() override { qApp->removeEventFilter(this); }

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() == QEvent::Polish)
            if (auto *dlg = qobject_cast<QDialog *>(o))
                dlg->setAttribute(Qt::WA_DontShowOnScreen, true);
        return false;
    }
};

//! Runs `answer`, which closes it, on the dialog that `open` shows.
void withDialog235(const std::function<void()> &open, const std::function<void(QDialog *)> &answer,
                   const QString &what)
{
    HiddenDialogs235 hidden;
    bool seen = false;
    QTimer timer;
    timer.setInterval(20);
    QObject::connect(&timer, &QTimer::timeout, [&]() {
        auto *dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dlg)
            return;
        timer.stop();
        seen = true;
        answer(dlg);
    });
    timer.start();
    open();
    check235(seen, what + ": the dialog did not open");
}

// 235a: the maps from XYZ columns do not depend on the units of X and Y, and leave out masked
// and unselected rows; the menu and the ribbon give the same kind of map.
void xyzMaps235()
{
    QVector<double> x, y, z;
    for (int i = 0; i < 5; ++i)
        for (int j = 0; j < 5; ++j) {
            x << 0.25 * i;
            y << 250.0 * j;
            z << 25.0 * i;
        }
    x << 0.6;
    y << 600.0;
    z << 1.0e6; // masked below
    App235 app;
    app->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false); // has the menu
    for (const char *how : { "OriginActPlotXyzHeatmap", "OriginActPlotXyzContour",
                             "OriginActPlotXyzSurface", "ribbon" }) {
        for (int part = 0; part < 3; ++part) { // 0: all, 1: x <= 0.5 selected, 2: three Y columns
            const QString what = QStringLiteral("235a: %1, case %2").arg(how).arg(part);
            const QStringList cols = part == 2 ? QStringList{ "x", "y", "v" }
                                               : QStringList{ "x", "y", "z:Z" };
            const int before = app->windowsList().size();
            Table *t = table235(app.w, app->generateUniqueName("Xyz235"), cols, { x, y, z });
            maskRow235(t, 25);
            if (part == 1)
                select235(t, 0, 0, 14, 2);
            if (QLatin1String(how) == QLatin1String("ribbon")) {
                auto *ribbon = app->findChild<ModernRibbonBar *>();
                if (ribbon)
                    ribbon->triggerMatrixOrXyzPlot(0);
            } else if (QAction *a = app->findChild<QAction *>(QString::fromLatin1(how))) {
                a->trigger();
            }
            Matrix *m = app->windowsList().size() >= before + 3 ? last235<Matrix>(app.w) : nullptr;
            check235(m != nullptr, what + ": no matrix");
            if (!m)
                continue;
            const double top = part == 1 ? 50.0 : 100.0;
            check235(m->xEnd() == top / 100.0 && m->yEnd() == 1000.0,
                     what + QStringLiteral(": x to %1, y to %2").arg(m->xEnd()).arg(m->yEnd()));
            const int n = m->numCols();
            int bad = 0;
            for (int r = 0; r < m->numRows(); ++r) {
                if (!(m->cell(r, 0) < 0.25 * top && m->cell(r, n - 1) > 0.75 * top
                      && m->cell(r, n - 1) <= top))
                    ++bad;
            }
            check235(bad == 0, what + QStringLiteral(": %1 rows of %2 lack the gradient (row 4: "
                                                     "%3 .. %4)")
                                             .arg(bad).arg(m->numRows())
                                             .arg(m->cell(4, 0)).arg(m->cell(4, n - 1)));
        }
    }
}

// 235b: plots that copy the cells into a table of their own use the exact values of the rows that
// are selected and not masked
void copiedCells235()
{
    struct Case
    {
        const char *what;
        void (ApplicationWindow::*run)();
        int resultCol;
        const char *all; // everything but the masked row
        const char *part; // rows 1, 2 and 5 selected
    };
    const Case cases[] = {
        { "Q-Q", &ApplicationWindow::plotQQ, 1, "101325.1 101325.2 101325.3 101325.4 101325.5",
          "101325.1 101325.2 101325.4" },
        { "Pareto", &ApplicationWindow::plotPareto, 1,
          "101325.5 101325.4 101325.3 101325.2 101325.1", "101325.4 101325.2 101325.1" },
    };
    for (const Case &c : cases) {
        for (bool part : { false, true }) {
            App235 app;
            Table *t = table235(app.w, "Copy235", { "x", "p" },
                                { { 1, 2, 3, 4, 5, 6 },
                                  { 101325.1, 101325.2, 1.0e6, 101325.3, 101325.4, 101325.5 } });
            maskRow235(t, 2);
            if (part) {
                select235(t, 0, 1, 1, 1);
                t->setCellSelected(4, 1);
            }
            (app.w->*c.run)();
            Table *res = last235<Table>(app.w);
            same235(res != t ? column235(res, c.resultCol) : QString(), part ? c.part : c.all,
                    QStringLiteral("235b: %1%2").arg(c.what, part ? " of selected rows" : ""));
        }
    }
    // Ternary: a masked row, and a cell that is not a number
    App235 app;
    Table *t = table235(app.w, "Tern235", { "A", "B", "C" },
                        { { 1, 5, 1, 0 }, { 0, 5, 0, 1 }, { 0, 90, 0, 0 } });
    maskRow235(t, 1);
    app->plotTernary();
    same235(column235(last235<Table>(app.w), 0), "0 0 1", "235b: ternary");
}

// 235c: a polar plot leaves out masked rows and cells without a number
void polar235()
{
    App235 app;
    Table *t = table235(app.w, "Polar235", { "angle", "r" },
                        { { 0, 90, 180, 270, 300 }, { 1, 1, 100, 1, 1 } });
    maskRow235(t, 2);
    app->plotPolarData();
    Graph *g = lastGraph235(app.w);
    check235(g && g->curves() == 1 && g->curve(0)->dataSize() == 4, "235c: masked row is drawn");
    if (g && g->curves() == 1) {
        const QwtDoubleRect b = g->curve(0)->boundingRect();
        check235(b.right() < 1.5 && b.left() > -1.5,
                 QStringLiteral("235c: the data reach from %1 to %2").arg(b.left()).arg(b.right()));
    }
    textColumn235(t, 1, { "1", "1", "1", "n/a", "1" });
    app->activateSubWindow(t);
    app->plotPolarData();
    g = lastGraph235(app.w);
    check235(g && g->curves() == 1 && g->curve(0)->dataSize() == 3,
             "235c: the text n/a is drawn as radius 0");
}

// 235d: the scatter matrix shows points, not lines, and tells about columns it leaves out
void scatterMatrix235()
{
    App235 app;
    QStringList names;
    QVector<QVector<double>> data;
    for (int c = 0; c < 8; ++c) {
        names << QStringLiteral("v%1").arg(c + 1);
        data << QVector<double>{ 1.0 + c, 3.0, 2.0 + c, 5.0, 4.0 };
    }
    Table *t = table235(app.w, "Smat235", names, data);
    select235(t, 0, 0, 4, 2);
    app->plotScatterMatrix();
    MultiLayer *ml = last235<MultiLayer>(app.w);
    check235(ml && ml->layers() == 9, "235d: 3 x 3 panels");
    int bad = 0;
    for (Graph *g : ml ? ml->layersList() : QList<Graph *>()) {
        if (g->curveType(0) != Graph::Scatter)
            continue;
        const QwtPlotCurve *c = g->curve(0);
        if (c->style() != QwtPlotCurve::NoCurve || c->symbol().style() == QwtSymbol::NoSymbol
            || c->symbol().size().width() < 2)
            ++bad;
    }
    check235(bad == 0, QStringLiteral("235d: %1 panels show lines instead of points").arg(bad));
    check235(!app->statusBar()->currentMessage().contains("v7"), "235d: message without a reason");
    t->deselectAll();
    app->activateSubWindow(t);
    app->plotScatterMatrix();
    const QString msg = app->statusBar()->currentMessage();
    check235(msg.contains("v7") && msg.contains("v8") && !msg.contains("v6"),
             "235d: no message about the columns left out: '" + msg + "'");
}

// 235e: the bars of a Pareto chart keep the names of their categories
void paretoNames235()
{
    struct Case
    {
        const char *what;
        QStringList x; // empty: numbers
        const char *want;
    };
    const Case cases[] = {
        { "text X", { "Porosity", "Crack", "Inclusion", "Scratch" }, "Crack Inclusion Porosity Scratch" },
        { "number X", {}, "2026002 2026003 2026001 2026004" },
    };
    for (const Case &c : cases) {
        App235 app;
        Table *t = table235(app.w, "Pareto235", { "cause", "n" },
                            { { 2026001, 2026002, 2026003, 2026004 }, { 12, 40, 25, 8 } });
        if (!c.x.isEmpty())
            textColumn235(t, 0, c.x);
        app->plotPareto();
        Graph *g = lastGraph235(app.w);
        same235(g ? g->categoryLabels(QwtPlot::xBottom).join(' ') : QString(), c.want,
                QStringLiteral("235e: bars, %1").arg(c.what));
        same235(column235(last235<Table>(app.w), 3), c.want,
                QStringLiteral("235e: table, %1").arg(c.what));
        same235(g ? g->axisTitle(QwtPlot::xBottom) : QString(), "cause", "235e: X title");
    }
}

// 235f: Cancel in the stack dialog, and OK without rescaling, keep the ticks
void stackDialog235()
{
    for (int kind = 0; kind < 3; ++kind) { // 0: Cancel, 1: Cancel of automatic axes, 2: OK
        App235 app(true);
        Table *t = table235(app.w, "Stack235", { "x", "a", "b" },
                            { { 0, 7, 13, 20 }, { 10, 200, 480, 90 }, { 30, 100, 300, 400 } });
        MultiLayer *ml = app->multilayerPlot(t, { t->colName(1), t->colName(2) }, Graph::Line);
        Graph *g = ml->activeGraph();
        if (kind != 1) {
            g->setScale(QwtPlot::yLeft, 0, 500, 125);
            g->setScale(QwtPlot::xBottom, 0, 20, 4);
        }
        g->updatePlot();
        auto ticks = [&]() {
            QString s;
            for (int a : { int(QwtPlot::yLeft), int(QwtPlot::xBottom) }) {
                const QwtScaleDiv *d = g->plotWidget()->axisScaleDiv(a);
                for (int type = 0; type < QwtScaleDiv::NTickTypes; ++type)
                    for (double v : d->ticks(type))
                        s += QString::number(v) + QLatin1Char(' ');
                s += QStringLiteral("| ");
            }
            return s;
        };
        const QString before = ticks();
        app->activateSubWindow(ml);
        withDialog235([&]() { app->showWaterfallStackOffsetDialog(); },
                      [&](QDialog *dlg) {
                          const QList<QCheckBox *> boxes = dlg->findChildren<QCheckBox *>();
                          if (kind == 2 && boxes.size() == 4)
                              boxes[1]->setChecked(false); // rescale the axes
                          for (QDoubleSpinBox *s : dlg->findChildren<QDoubleSpinBox *>())
                              s->setValue(20.0);
                          kind == 2 ? dlg->accept() : dlg->reject();
                      },
                      "235f");
        same235(ticks(), before, QStringLiteral("235f: ticks, case %1").arg(kind));
    }
}

// 235g: the Y axis of a stacked area starts at 0
void stackedArea235()
{
    struct Case
    {
        const char *what;
        QVector<QVector<double>> data;
        bool up;
    };
    const Case cases[] = {
        { "two series", { { 1, 2, 3, 4, 5 }, { 2, 3, 1, 4, 2 }, { 1, 1, 2, 2, 3 } }, true },
        { "negative", { { 1, 2, 3 }, { -5, -6, -5 }, { -1, -1, -2 } }, false },
    };
    for (const Case &c : cases) {
        App235 app;
        table235(app.w, "Area235", { "x", "a", "b" }, c.data);
        app->plotStackedArea();
        Graph *g = lastGraph235(app.w);
        const QwtScaleDiv *d = g ? g->plotWidget()->axisScaleDiv(QwtPlot::yLeft) : nullptr;
        check235(d && (c.up ? d->lowerBound() == 0.0 && d->upperBound() >= 6.0
                            : d->upperBound() == 0.0 && d->lowerBound() <= -7.0),
                 QStringLiteral("235g: %1: axis %2 .. %3").arg(c.what)
                         .arg(d ? d->lowerBound() : 0).arg(d ? d->upperBound() : 0));
    }
}

// 235h: Statistics on Rows uses the selected columns, and without a choice no X or error column
void rowStatistics235()
{
    const QStringList cols{ "Time:X", "r1", "r2", "r3", "err:yErr" };
    const QVector<QVector<double>> data{ { 10, 20, 30, 40 },
                                         { 1, 2, 3, 4 },
                                         { 1.2, 2.2, 3.2, 4.2 },
                                         { 0.8, 1.8, 2.8, 3.8 },
                                         { 9, 9, 9, 9 } };
    struct Case
    {
        const char *what;
        int r0, c0, r1, c1;
        const char *mean;
        const char *n;
    };
    const Case cases[] = {
        { "r1..r3", 0, 1, 3, 3, "1 2 3 4", "3 3 3 3" },
        { "whole rows", 1, 0, 2, 4, "2 3", "3 3" },
        { "one cell", 2, 0, 2, 0, "3", "3" },
        { "Time and r1", 0, 0, 1, 1, "5.5 11", "2 2" },
    };
    App235 app;
    for (const Case &c : cases) {
        Table *t = table235(app.w, app->generateUniqueName("Rows235"), cols, data);
        select235(t, c.r0, c.c0, c.r1, c.c1);
        app->showRowStatistics();
        TableStatistics *res = last235<TableStatistics>(app.w);
        same235(column235(res, 2), c.mean, QStringLiteral("235h: mean, %1").arg(c.what));
        same235(column235(res, 8), c.n, QStringLiteral("235h: N, %1").arg(c.what));
        same235(column235(res, 1), c.n, QStringLiteral("235h: Cols, %1").arg(c.what));
    }
}

// 235i: the choice of columns is kept in the project file, also after columns moved
void rowStatisticsFile235()
{
    QTemporaryDir dir;
    const QString path = dir.filePath("rows235.sciprj");
    {
        App235 app;
        Table *t = table235(app.w, "Rows235", { "x", "a", "b", "c" },
                            { { 100, 200 }, { 1, 2 }, { 3, 4 }, { 50, 60 } });
        select235(t, 0, 1, 1, 2);
        app->showRowStatistics();
        t->d_future_table->moveColumn(3, 0);
        same235(column235(last235<TableStatistics>(app.w), 2), "2 3", "235i: after a column moved");
        // a table without the choice, as in older files
        app->newTableStatistics(t, TableStatistics::StatRow, { 0, 1 }, "AllCols235");
        check235(app->saveFolder(app->projectFolder(), path), "235i: save");
    }
    App235 host;
    host->projectname = QStringLiteral("host235.sciprj"); // keeps this window open
    ApplicationWindow *opened = host->openProject(path);
    check235(opened, "235i: open");
    if (!opened)
        return;
    QStringList means;
    for (MyWidget *w : opened->windowsList())
        if (auto *s = qobject_cast<TableStatistics *>(w))
            means << column235(s, 2);
    means.sort();
    same235(means.join(" | "), "2 3 | 38.5 66.5", "235i: means after reopening");
    if (opened != host.w) {
        opened->savedProject();
        opened->setOleEmbeddedMode(true);
        delete opened;
    }
}

// 235j: panels and bubbles show only the selected rows
void selectedRows235()
{
    App235 app;
    Table *t = table235(app.w, "Panel235", { "x", "a", "b", "c" },
                        { { 1, 2, 3, 4, 5 }, { 1, 2, 3, 4, 5 }, { 2, 3, 4, 5, 6 }, { 1, 1, 2, 2, 3 } });
    select235(t, 1, 1, 3, 2);
    MultiLayer *ml = app->multilayerPlot(1, 2, Graph::LineSymbols);
    check235(ml && ml->layers() == 2, "235j: two panels");
    for (int i = 0; ml && i < ml->layers(); ++i)
        same235(points235(ml->layer(i + 1)->curve(0)), i ? "3 4 5" : "2 3 4", "235j: panel");
    app->activateSubWindow(t);
    app->plotBubble();
    Graph *g = lastGraph235(app.w);
    same235(g ? points235(g->curve(0)) : QString(), "2 3 4", "235j: bubble");
}

// 235k: the boxes of a grouped box plot are not merged because their names look alike
void groupedBox235()
{
    App235 app;
    Table *t = table235(app.w, "Group235", { "batch", "v" },
                        { { 2026001, 2026001, 2026002, 2026002, 2026003, 2026003 },
                          { 1, 2, 3, 4, 5, 6 } });
    t->column(0)->setMasked(Interval<int>(4, 5));
    app->plotGroupedBox();
    Graph *g = lastGraph235(app.w);
    check235(g && g->curves() == 2, QStringLiteral("235k: %1 boxes").arg(g ? g->curves() : 0));
}

// 235l: the regression dialogs start with the active worksheet
void regressionDialogs235()
{
    App235 app(true);
    table235(app.w, "First235", { "x", "y" }, { { 1, 2, 3 }, { 1, 2, 3 } });
    table235(app.w, "Active235", { "p", "q", "r" }, { { 1, 2, 3 }, { 1, 2, 4 }, { 1, 0, 1 } });
    table235(app.w, "Third235", { "x", "y" }, { { 1, 2, 3 }, { 1, 2, 3 } });
    app->activateSubWindow(app->table("Active235"));
    auto start = [](QDialog *dlg) {
        const QList<QComboBox *> boxes = dlg->findChildren<QComboBox *>();
        same235(boxes.size() == 2 ? boxes[0]->currentText() + '/' + boxes[1]->currentText()
                                  : QString(),
                "Active235/r", "235l: " + dlg->windowTitle());
        dlg->reject();
    };
    withDialog235([&]() { app->showMultipleLinearRegressionDialog(); }, start, "235l: linear");
    withDialog235([&]() { app->showLogisticRegressionDialog(); }, start, "235l: logistic");
}

// 235m: the VASP dialog draws no k points and uses no Fermi energy that are not of the worksheet
void vaspDialog235()
{
    App235 app(true);
    Table *a = table235(app.w, "VaspA235", { "k", "band_1" }, { { 0, 1, 2 }, { 1, 2, 1 } });
    a->column(0)->setComment(QStringLiteral("VASP_EFERMI=5.25"));
    table235(app.w, "VaspB235", { "k", "band_1" }, { { 0, 1, 2 }, { 1, 2, 1 } });
    app->activateSubWindow(a);
    withDialog235([&]() { app->showVaspPlotterDialog(); },
                  [](QDialog *dlg) {
                      auto fermi = [dlg]() { // the spin boxes with 4 decimals
                          QStringList v;
                          for (QDoubleSpinBox *s : dlg->findChildren<QDoubleSpinBox *>())
                              if (s->decimals() == 4)
                                  v << QString::number(s->value());
                          return v.join(' ');
                      };
                      same235(fermi(), "5.25 5.25", "235m: Fermi energy of the first sheet");
                      for (QComboBox *c : dlg->findChildren<QComboBox *>())
                          if (c->findText("VaspB235") >= 0)
                              c->setCurrentText("VaspB235");
                      same235(fermi(), "0 0", "235m: Fermi energy of a sheet without one");
                      dlg->accept();
                  },
                  "235m");
    Graph *g = lastGraph235(app.w);
    check235(g && g->categoryLabels(QwtPlot::xBottom).isEmpty()
                     && !g->plotWidget()->axisScaleDraw(QwtPlot::xBottom)->label(1.0).text().contains('X'),
             "235m: the example k points are drawn");
}
//! Answers every dialog that `open` shows; the text of a message box goes to the result.
QStringList dialogs235(const std::function<void()> &open, const std::function<void(QDialog *)> &answer)
{
    HiddenDialogs235 hidden;
    const bool noNative = QCoreApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true);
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
            messages << box->text();
            box->reject();
            return;
        }
        answer(dlg);
    });
    timer.start();
    open();
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, noNative);
    return messages;
}

//! "title title ..." of the curves, error bars in brackets
QString curves235(Graph *g)
{
    QStringList out;
    for (int i = 0; g && i < g->curves(); ++i) {
        const QString title = g->curve(i)->title().text().section(QLatin1Char('_'), 1);
        out << (g->curveType(i) == Graph::ErrorBars ? QStringLiteral("(%1)").arg(title) : title);
    }
    return out.join(QLatin1Char(' '));
}

QwtDoubleInterval range235(Graph *g, int axis)
{
    return g->plotWidget()->axisScaleDiv(axis)->interval();
}

// 235n: a Y column without values is left out and named; the columns after it are drawn
void emptyColumn235()
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    App235 app;
    Table *t = table235(app.w, "Empty235", { "x", "a", "none", "e:yErr", "b", "f:yErr", "c" },
                        { { 1, 2, 3 }, { 1, 2, 3 }, { nan, nan, nan }, { 1, 1, 1 }, { 2, 4, 6 },
                          { 1, 1, 1 }, { 3, 6, 9 } });
    const QStringList cols = { t->colName(1), t->colName(2), t->colName(3), t->colName(4),
                               t->colName(5), t->colName(6) };
    for (int style : { int(Graph::Scatter), int(Graph::VerticalBars),
                       int(Graph::HorizontalBars) }) {
        const QString what = QStringLiteral("235n: style %1").arg(style);
        MultiLayer *ml = app->multilayerPlot(t, cols, style);
        same235(curves235(ml->activeGraph()), "a b c (f)", what);
        check235(app->statusBar()->currentMessage().contains("none")
                         && !app->statusBar()->currentMessage().contains("a, "),
                 what + ": message '" + app->statusBar()->currentMessage() + "'");
        app->statusBar()->clearMessage();
        ml = app->multilayerPlot(t, { t->colName(2), t->colName(4) }, style);
        same235(curves235(ml->activeGraph()), "b", what + ", first column empty");
        app->statusBar()->clearMessage();
        app->multilayerPlot(t, { t->colName(1), t->colName(4) }, style);
        same235(app->statusBar()->currentMessage(), "", what + ": message without an empty column");
    }
}

// 235o: the format of a bar, histogram or box graph leaves a curve its line and symbols, that of
// a scatter graph leaves bars their fill; colour and sizes are taken over
void pasteOtherType235()
{
    App235 app;
    Table *t = table235(app.w, "Paste235", { "x", "a", "b" },
                        { { 1, 2, 3, 4 }, { 1, 2, 3, 2 }, { 2, 4, 6, 3 } });
    const QStringList one = { t->colName(1) }, two = { t->colName(1), t->colName(2) };
    const QColor colour(12, 130, 200);
    auto state = [](Graph *g, int i) {
        const QwtPlotCurve *c = g->curve(i);
        return QStringLiteral("type %1 style %2 line %3 symbol %4 fill %5")
                .arg(g->curveType(i))
                .arg(int(c->style()))
                .arg(int(c->pen().style()))
                .arg(int(c->symbol().style()))
                .arg(int(c->brush().style()));
    };
    for (int from : { int(Graph::VerticalBars), int(Graph::Histogram), int(Graph::Box) }) {
        for (int to : { int(Graph::Scatter), int(Graph::LineSymbols), int(Graph::VerticalSteps) }) {
            const QString what = QStringLiteral("235o: %1 to %2").arg(from).arg(to);
            Graph *src = app->multilayerPlot(t, one, from)->activeGraph();
            src->curve(0)->setBrush(QBrush(colour));
            src->curve(0)->setPen(Qt::NoPen);
            Graph *dst = app->multilayerPlot(t, two, to)->activeGraph();
            const QStringList before = { state(dst, 0), state(dst, 1) };
            app->copyGraphFormatFrom(src->multiLayerParent(), nullptr);
            app->pasteGraphFormatTo(dst->multiLayerParent(), ApplicationWindow::FormatDefaultSafe);
            same235(state(dst, 0), before[0], what);
            same235(state(dst, 1), before[1], what + ", second curve");
            check235(dst->curve(0)->pen().color() == colour, what + ": colour of the line");
            check235(to == Graph::VerticalSteps
                             || (dst->curve(0)->symbol().pen().color() == colour
                                 && dst->curve(0)->symbol().brush().color() == colour),
                     what + ": colour of the symbols");
            Graph *back = app->multilayerPlot(t, two, from)->activeGraph();
            const QStringList bars = { state(back, 0), state(back, 1) };
            app->copyGraphFormatFrom(dst->multiLayerParent(), nullptr);
            app->pasteGraphFormatTo(back->multiLayerParent(), ApplicationWindow::FormatDefaultSafe);
            same235(state(back, 0), bars[0], what + ", and back");
            check235(back->curve(0)->brush().style() == Qt::NoBrush
                             || back->curve(0)->brush().color().rgb() == colour.rgb(),
                     what + ", and back: colour of the bars");
        }
    }
    // Between graphs of the same kind everything is copied, as before.
    Graph *src = app->multilayerPlot(t, one, Graph::Scatter)->activeGraph();
    Graph *dst = app->multilayerPlot(t, one, Graph::Line)->activeGraph();
    app->copyGraphFormatFrom(src->multiLayerParent(), nullptr);
    app->pasteGraphFormatTo(dst->multiLayerParent(), ApplicationWindow::FormatDefaultSafe);
    check235(dst->curve(0)->style() == QwtPlotCurve::NoCurve
                     && dst->curve(0)->symbol().style() == src->curve(0)->symbol().style(),
             "235o: scatter to line");
}

QwtErrorPlotCurve *errorBars235(Graph *g)
{
    for (int i = 0; g && i < g->curves(); ++i)
        if (auto *er = dynamic_cast<QwtErrorPlotCurve *>(g->curve(i)))
            return er;
    return nullptr;
}

// 235p: "Batch Across Y Columns" keeps the scales, the title of X and the error bars of the graph
void batchColumns235()
{
    App235 app(true);
    Table *t = table235(app.w, "Batch235", { "x", "a", "ea:yErr", "b", "eb:yErr", "c" },
                        { { 1, 2, 3 }, { 2, 20, 50 }, { 1, 2, 5 }, { 3, 300, 3000 }, { 1, 30, 300 },
                          { 5, 6, 7 } });
    Graph *g = app->multilayerPlot(t, { t->colName(1), t->colName(2) }, Graph::Scatter)->activeGraph();
    errorBars235(g)->setColor(Qt::red);
    errorBars235(g)->setCapLength(15);
    errorBars235(g)->drawMinusSide(false);
    g->setXAxisTitle("Strain (%)");
    g->setAxisTitleAuto(QwtPlot::xBottom, false);
    g->setScale(QwtPlot::yLeft, 1, 100, 0, 5, 9, 1, false);
    g->setScale(QwtPlot::xBottom, 0, 10);
    Graph *dy = app->multilayerPlot(t, { t->colName(1), t->colName(3) }, Graph::Line)->activeGraph();
    dy->setCurveAxes(1, QwtPlot::xBottom, QwtPlot::yRight);
    dy->setAxisColorAuto(QwtPlot::yRight, true);
    dy->setAutoScale();
    for (bool automatic : { true, false }) {
        for (Graph *source : { g, dy }) {
            const QString what = QStringLiteral("235p: %1, auto-scale %2")
                                         .arg(source == g ? "log" : "double Y")
                                         .arg(automatic);
            const QList<MyWidget *> before = app->windowsList();
            app->activateSubWindow(source->multiLayerParent());
            const QStringList messages = dialogs235(
                    [&]() { app->showBatchPlotDialog(); },
                    [&](QDialog *dlg) {
                        dlg->findChild<QTabWidget *>()->setCurrentIndex(1);
                        for (QCheckBox *box : dlg->findChildren<QCheckBox *>())
                            box->setChecked(automatic);
                        dlg->accept();
                    });
            same235(messages.join('|'), "", what + ": messages");
            QStringList made;
            for (MyWidget *m : app->windowsList()) {
                auto *ml = before.contains(m) ? nullptr : qobject_cast<MultiLayer *>(m);
                if (!ml)
                    continue;
                Graph *n = ml->activeGraph();
                made << curves235(n);
                const bool log =
                        Plot::isLog10ScaleEngine(n->plotWidget()->axisScaleEngine(QwtPlot::yLeft));
                const QwtDoubleInterval y = range235(n, QwtPlot::yLeft);
                check235(log == (source == g), what + ": kind of the Y scale, " + made.last());
                same235(n->axisTitle(QwtPlot::yLeft), made.last().section(' ', 0, 0),
                        what + ": title of Y");
                if (source == g) {
                    same235(n->axisTitle(QwtPlot::xBottom), "Strain (%)", what + ": title of X");
                    same235(n->enabledTickLabels().join(' '), g->enabledTickLabels().join(' '),
                            what + ": axes with numbers");
                    check235((y.minValue() == 1 && y.maxValue() == 100) != automatic
                                     || made.last().startsWith("a"),
                             what + ": range of Y, " + made.last());
                    check235((range235(n, QwtPlot::xBottom).maxValue() == 10) != automatic,
                             what + ": range of X, " + made.last());
                    QwtErrorPlotCurve *er = errorBars235(n);
                    check235(!er || (er->color() == QColor(Qt::red) && er->capLength() == 15
                                     && er->plusSide() && !er->minusSide()),
                             what + ": style of the error bars");
                } else {
                    check235(n->enabledTickLabels().value(QwtPlot::yRight) == "0",
                             what + ": numbers on a right axis without a curve, " + made.last());
                    check235(automatic || y.maxValue() == range235(dy, QwtPlot::yLeft).maxValue(),
                             what + ": range of the left axis");
                }
            }
            same235(made.join('|'), source == g ? "a (ea)|b (eb)|c" : "a|b|c", what + ": curves");
        }
    }
}

//! Saves \a g as a template and draws \a t with it.
MultiLayer *onTemplate235(App235 &app, MultiLayer *g, Table *t, const QString &what)
{
    QTemporaryDir dir;
    const QString path = dir.filePath("t235.qpt");
    QFile f(path);
    check235(f.open(QIODevice::WriteOnly), what + ": write the template");
    f.write((SciDAVis::schemaVersion() + " template file formula_log_base=\"10\"\n"
             + g->saveAsTemplate(app->windowGeometryInfo(g)))
                    .toUtf8());
    f.close();
    const QList<MyWidget *> before = app->windowsList();
    app->statusBar()->clearMessage();
    app->activateSubWindow(t);
    const QStringList messages = dialogs235([&]() { app->applyTemplateToActiveTable(); },
                                            [&](QDialog *dlg) {
                                                if (auto *edit = dlg->findChild<QLineEdit *>(
                                                            "fileNameEdit"))
                                                    edit->setText(QDir::toNativeSeparators(path));
                                                dlg->accept();
                                                if (dlg->isVisible())
                                                    dlg->reject();
                                            });
    same235(messages.join('|'), "", what + ": messages");
    for (MyWidget *m : app->windowsList())
        if (auto *ml = before.contains(m) ? nullptr : qobject_cast<MultiLayer *>(m))
            return ml;
    check235(false, what + ": no graph");
    return nullptr;
}

QString panels235(MultiLayer *ml)
{
    QStringList out;
    for (Graph *g : ml ? ml->layersList() : QList<Graph *>())
        out << curves235(g);
    return out.join('|');
}

// 235q: a template of several panels gives every panel its columns; more curves than the template
// has styles for can be told apart
void templatePanels235()
{
    App235 app(true);
    const QVector<double> x = { 1, 2, 3 }, y = { 10, 20, 50 }, z = { 100, 400, 900 };
    Table *a = table235(app.w, "PanelA235", { "x", "y", "z" }, { x, y, z });
    MultiLayer *two = app->multilayerPlot(a, { a->colName(1) }, Graph::LineSymbols);
    Graph *second = two->addLayer();
    second->insertCurve(a, a->colName(2), Graph::Line);
    second->newLegend();
    two->setCols(2);
    two->setRows(1);
    two->arrangeLayers(false, false);
    for (Graph *g : two->layersList())
        g->setAutoScale();

    Table *b = table235(app.w, "PanelB235", { "x", "y", "z" },
                        { { 100, 200, 300 }, { 1000, 2000, 5000 }, { 1, 4, 9 } });
    MultiLayer *ml = onTemplate235(app, two, b, "235q: two panels");
    same235(panels235(ml), "y|z", "235q: two panels");
    if (ml && ml->layersList().size() == 2) {
        Graph *g0 = ml->layersList()[0], *g1 = ml->layersList()[1];
        check235(range235(g0, QwtPlot::yLeft).maxValue() >= 5000
                         && range235(g1, QwtPlot::yLeft).maxValue() < 100
                         && range235(g0, QwtPlot::xBottom).maxValue() >= 300
                         && range235(g1, QwtPlot::xBottom).maxValue() >= 300,
                 "235q: ranges of the panels");
        check235(g0->curveType(0) == Graph::LineSymbols && g1->curveType(0) == Graph::Line,
                 "235q: styles of the panels");
        check235(g0->legend() && g0->legend()->text().contains("y") && g1->legend()
                         && g1->legend()->text().contains("z"),
                 "235q: legends of the panels");
    }
    same235(app->statusBar()->currentMessage(), "", "235q: message for two panels");

    Table *many = table235(app.w, "PanelC235", { "x", "p", "q", "r", "s" },
                           { x, y, z, { 5, 6, 7 }, { 8, 8, 9 } });
    ml = onTemplate235(app, two, many, "235q: more columns");
    same235(panels235(ml), "p|q r s", "235q: more columns");
    if (ml && ml->layersList().size() == 2) {
        QSet<QRgb> colours;
        for (int i = 0; i < ml->layersList()[1]->curves(); ++i)
            colours << ml->layersList()[1]->curve(i)->pen().color().rgb();
        check235(colours.size() == 3, "235q: curves of the same colour");
    }

    Table *few = table235(app.w, "PanelD235", { "x", "p" }, { x, y });
    ml = onTemplate235(app, two, few, "235q: one column");
    same235(panels235(ml), "p|", "235q: one column");
    if (ml && ml->layersList().size() == 2) {
        Legend *leg = ml->layersList()[1]->legend();
        check235(!leg || !leg->text().contains("\\c{"), "235q: legend of the empty panel");
    }
    check235(app->statusBar()->currentMessage().contains("2"), "235q: message for the empty panel");

    // An inset shows the columns of its panel.
    MultiLayer *zoom = app->multilayerPlot(a, { a->colName(1) }, Graph::Line);
    zoom->addInsetLayer(zoom->activeGraph(), QRectF(1, 10, 1, 10), false);
    ml = onTemplate235(app, zoom, b, "235q: inset");
    same235(panels235(ml), "y z|y z", "235q: inset");

    // One style, two columns: the colour, the symbol and the place of bars are not repeated.
    for (int style : { int(Graph::Scatter), int(Graph::VerticalBars) }) {
        const QString what = QStringLiteral("235q: style %1 for two curves").arg(style);
        MultiLayer *one = app->multilayerPlot(a, { a->colName(1) }, style);
        const QColor green(0, 158, 115);
        QwtSymbol symbol = one->activeGraph()->curve(0)->symbol();
        symbol.setPen(QPen(green));
        symbol.setBrush(QBrush(green));
        one->activeGraph()->curve(0)->setSymbol(symbol);
        one->activeGraph()->curve(0)->setBrush(
                style == Graph::Scatter ? QBrush() : QBrush(green));
        ml = onTemplate235(app, one, b, what);
        same235(panels235(ml), "y z", what);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        if (!g || g->curves() != 2)
            continue;
        const QwtPlotCurve *c0 = g->curve(0), *c1 = g->curve(1);
        if (style == Graph::Scatter) {
            check235(c0->symbol().brush().color() == green
                             && c1->symbol().brush().color() != green
                             && c0->symbol().style() != c1->symbol().style()
                             && c0->symbol().size() == c1->symbol().size(),
                     what + ": symbols");
        } else {
            auto *b0 = dynamic_cast<const QwtBarCurve *>(c0);
            auto *b1 = dynamic_cast<const QwtBarCurve *>(c1);
            check235(b0 && b1 && b0->offset() != b1->offset() && c0->brush().color() == green
                             && c1->brush().color() != green
                             && c1->brush().style() == Qt::SolidPattern,
                     what + ": bars");
        }
    }
}

// 235r: a template of a graph with error bars draws those of the new worksheet
void templateErrorBars235()
{
    App235 app(true);
    const QVector<QVector<double>> data = { { 1, 2, 3 }, { 10, 20, 50 }, { 1, 2, 5 }, { 4, 5, 6 },
                                            { 1, 1, 1 } };
    const QStringList cols = { "x", "y", "e:yErr", "z", "d:xErr" };
    Table *a = table235(app.w, "ErrA235", cols, data);
    Table *b = table235(app.w, "ErrB235", cols, data);
    MultiLayer *src = app->multilayerPlot(a, { a->colName(1), a->colName(2) }, Graph::Scatter);
    QwtErrorPlotCurve *er = errorBars235(src->activeGraph());
    er->setColor(Qt::blue);
    er->setCapLength(17);
    er->setWidth(3);
    er->drawMinusSide(false);
    MultiLayer *ml = onTemplate235(app, src, b, "235r: with error bars");
    same235(panels235(ml), "y z (e)", "235r: with error bars");
    er = ml ? errorBars235(ml->activeGraph()) : nullptr;
    check235(er && er->color() == QColor(Qt::blue) && er->capLength() == 17 && er->width() == 3
                     && er->plusSide() && !er->minusSide() && !er->xErrors(),
             "235r: style of the error bars");
    // An error column with the name of that of the template belongs to the same curve.
    const QStringList apart = { "x", "y", "z", "e:yErr" };
    Table *c = table235(app.w, "ErrC235", apart, { data[0], data[1], data[3], data[2] });
    Table *d = table235(app.w, "ErrD235", apart, { data[0], data[1], data[3], data[2] });
    src = app->multilayerPlot(c, { c->colName(1) }, Graph::Scatter);
    src->activeGraph()->addErrorBars(c->colName(1), c, c->colName(3));
    ml = onTemplate235(app, src, d, "235r: error column further on");
    same235(panels235(ml), "y z (e)", "235r: error column further on");
    er = ml ? errorBars235(ml->activeGraph()) : nullptr;
    check235(er && er->masterCurve() && er->masterCurve()->title().text() == d->colName(1),
             "235r: curve of the error column further on");

    src = app->multilayerPlot(a, { a->colName(1) }, Graph::Scatter);
    same235(panels235(onTemplate235(app, src, b, "235r: without")), "y z",
            "235r: a template without error bars");
}
} // namespace

int runSuite235ReviewMenuPlots(ApplicationWindow *mw)
{
    g235Failures = 0;
    if (!mw)
        return 1;

    xyzMaps235();
    copiedCells235();
    polar235();
    scatterMatrix235();
    paretoNames235();
    stackDialog235();
    stackedArea235();
    rowStatistics235();
    rowStatisticsFile235();
    selectedRows235();
    groupedBox235();
    regressionDialogs235();
    vaspDialog235();
    emptyColumn235();
    pasteOtherType235();
    batchColumns235();
    templatePanels235();
    templateErrorBars235();

    if (g235Failures == 0)
        std::cout << "[PASS] Suite 235 passed.\n";
    return g235Failures == 0 ? 0 : 1;
}
