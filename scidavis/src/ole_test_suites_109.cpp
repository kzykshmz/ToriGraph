#include "ole_test_common.h"
#include "PythonAutomationServer.h"
#include "future/table/future_Table.h"
#include "core/datatypes/Double2StringFilter.h"
#include "lib/XmlStreamReader.h"

#include <QBuffer>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QUndoStack>
#include <QXmlStreamWriter>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

// =============================================================================
// Suite 109: worksheet formulas and masks, data-driven review findings (JSON-RPC path).
//   109a the column a formula reads by name is removed: col("1") (default numeric names) and
//        col("A") (letter names) become a formula error instead of silently reading the column
//        that now sits at that position, also when an edit elsewhere triggers the automatic
//        recalculation; the values are not overwritten
//   109b the Origin-style positional reading still works where it does not clash with the
//        table's own names: col("A") in a table named "1", "2", ...; col("2") in a table named
//        "A", "B", ...; a Long Name
//   109c masking rows of a column that a formula column reads: 8000 of 20000 rows and a list
//        of 2000 scattered rows take seconds at most (each masked row used to recalculate the
//        whole formula column), the formula values stay, Undo / Redo restore the masks, and a
//        data change still recalculates the formula column; masking a GUI selection (runs of
//        rows) is one Undo step; mask_rows / unmask_rows of 12500 scattered rows, a GUI
//        selection of 3000 single rows and mask_rows of all columns are one command per
//        column (one per run grew with the square of the runs: 20 s for 12500 runs, over 4
//        minutes and 6.5 GB for 25000) and Undo / Redo restore the exact masks
//   109d sorting a table of 100000 rows x 20 columns whose column 1 has 50000 masked rows
//        (scattered over the rows by the sort) and 1 % empty cells, with a formula column:
//        sort, Undo and Redo take seconds at most (one mask command per masked run of rows
//        made them grow with the square of the rows: 96 s to sort, Undo over 120 s); masks
//        and empty cells move with their rows, the formula column stays consistent, and
//        Undo / Redo restore the exact masks and values
//   109e app.undo / app.redo without a window take the stack the last RPC changed: after
//        graph.set_axis / add_layer / remove_layer they undo that graph operation, not the data
//        entered into the active worksheet (the data went NaN and the curve was lost); after a
//        table edit they undo the table even when the graph is the active window and a graph
//        RPC that changes nothing (copy_format) came in between
//   109e2 two graphs edited in turn (3 steps each): app.undo without a window goes back through
//        the steps in the order they were made, from G2 to G1 and back, and leaves the table (it
//        used to stay on G2 and then undo the table's data entry, although G1 still had steps);
//        app.redo goes forward the same way; a new change ends the redo of the other graph
//   109f reading columns with about 1 % empty cells scattered over the rows (numeric, text and
//        date/time, 100000 rows each) takes about as long as without them (each row used to scan
//        all empty cells read so far: 6.6 s for one numeric column); rows out of order, gaps
//        and repeated rows read as before; a project with a 20000 x 20 table with empty cells,
//        masks, a formula column, text / date columns and a number format opens fast and
//        unchanged; a column with 12500 masked runs reads in one step (5 s before, one
//        command per <mask> element), and <mask> elements out of order, overlapping or
//        touching read as their union
//   109g workbook.rename refuses the name of another window (table, graph, matrix) like
//        app.rename_window, and leaves the workbook as it was (it used to take the name, so
//        a workbook and a table answered to the same name); a free name is taken, and a
//        workbook made from a worksheet may take that sheet's name back
//   109h workbook.create with a name follows the same rule: the name of another window is an
//        error and makes no workbook (it used to be taken); the name of a worksheet the workbook
//        is made from and the default names (no name given) are kept
//   109i app.rename_window (and ApplicationWindow::renameWindow of the dialog) refuses the name
//        of a workbook for a table, graph or matrix (it used to be taken); a worksheet may take
//        the name of its own workbook
//   109j new windows do not take the name of a workbook: table.create / matrix.create / plot.xy
//        with that name get "name-2" with the name as their label (as for the name of another
//        window; they took it), and the default names of new windows skip it
// =============================================================================

int runSuite109WorksheetFormulaRefsAndMasks(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    std::cout << "[INFO] Running Suite 109: worksheet formula references and masks...\n";

    struct NonInteractiveQuitGuard109
    {
        QVariant prevNonInteractive;
        bool prevQuitOnLast = true;
        NonInteractiveQuitGuard109()
            : prevNonInteractive(qApp->property("torigraph_noninteractive")),
              prevQuitOnLast(QApplication::quitOnLastWindowClosed())
        {
            qApp->setProperty("torigraph_noninteractive", true);
            QApplication::setQuitOnLastWindowClosed(false);
        }
        ~NonInteractiveQuitGuard109()
        {
            qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
            QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
        }
    } envGuard109;

    struct AppWinGuard109
    {
        ApplicationWindow *win = nullptr;
        explicit AppWinGuard109(ApplicationWindow *w = nullptr) : win(w) { }
        ~AppWinGuard109()
        {
            if (win) {
                win->savedProject();
                win->setOleEmbeddedMode(true);
                delete win;
            }
            QApplication::processEvents();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        }
        AppWinGuard109(const AppWinGuard109 &) = delete;
        AppWinGuard109 &operator=(const AppWinGuard109 &) = delete;
        ApplicationWindow *operator->() const { return win; }
        operator ApplicationWindow *() const { return win; }
    };

    AppWinGuard109 w109(new ApplicationWindow());
    w109->applyUserSettings();
    w109->confirmCloseTable = false;
    w109->confirmCloseMatrix = false;
    w109->confirmClosePlot2D = false;
    w109->confirmClosePlot3D = false;
    w109->confirmCloseFolder = false;
    w109->resize(1280, 800);
    w109->show();
    QCoreApplication::processEvents();

    PythonAutomationServer *srv = w109->pythonAutomationServer();
    CHECK_COND(srv != nullptr, "109: pythonAutomationServer null");

    int rpcId = 10900;
    auto rpc = [&](const QString &method, const QJsonObject &params) -> QJsonObject {
        QJsonObject req;
        req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
        req[QStringLiteral("id")] = ++rpcId;
        req[QStringLiteral("method")] = method;
        req[QStringLiteral("params")] = params;
        const QJsonObject resp = srv->handleRpcRequest(req);
        QCoreApplication::processEvents();
        return resp;
    };
    auto isErr = [](const QJsonObject &resp) { return resp.contains(QStringLiteral("error")); };
    auto res = [](const QJsonObject &resp) { return resp.value(QStringLiteral("result")).toObject(); };
    auto errText = [](const QJsonObject &resp) {
        return resp.value(QStringLiteral("error"))
                .toObject()
                .value(QStringLiteral("message"))
                .toString()
                .toStdString();
    };
    auto numbers = [](std::initializer_list<double> v) {
        QJsonArray a;
        for (double d : v)
            a.append(d);
        return a;
    };
    auto columnValues = [&](const QString &table, const QString &col) {
        QVector<double> out;
        const QJsonObject r = rpc(QString::fromLatin1("table.get_column_data"),
                                  QJsonObject{ { "table", table }, { "col", col } });
        for (const QJsonValue &v : res(r).value(QString::fromLatin1("data")).toArray())
            out.append(v.isDouble() ? v.toDouble() : std::nan(""));
        return out;
    };
    auto sameValues = [](const QVector<double> &got, std::initializer_list<double> want) {
        if (got.size() != int(want.size()))
            return false;
        int k = 0;
        for (double w : want)
            if (std::fabs(got.at(k++) - w) > 1e-9)
                return false;
        return true;
    };
    auto formulaError = [&](const QString &table, const QString &col) {
        return res(rpc(QString::fromLatin1("table.get_column_meta"),
                       QJsonObject{ { "table", table }, { "col", col } }))
                .value(QString::fromLatin1("formula_error"))
                .toString();
    };
    auto q = [](const QVector<double> &v) {
        std::string s;
        for (double d : v)
            s += std::to_string(d) + " ";
        return s;
    };

    // ---- 109a: the referenced column is removed ----
    {
        // explicit numeric names "1", "2", "3"; column "3" = col("1")*10
        Table *t = w109->newTable(QStringLiteral("R109"), 3, 3);
        CHECK_COND(t != nullptr, "109a: table R109");
        for (int c = 0; c < 3; ++c)
            t->setColName(c, QString::number(c + 1));
        CHECK_COND(t->column(0)->name() == QLatin1String("1"), "109a: table R109");
        QJsonObject r = rpc(QStringLiteral("table.set_column_data"),
                            QJsonObject{ { "table", "R109" }, { "col", "1" }, { "data", numbers({ 1, 2, 3 }) } });
        CHECK_COND(!isErr(r), "109a: set column 1: " << errText(r));
        r = rpc(QStringLiteral("table.set_column_data"),
                QJsonObject{ { "table", "R109" }, { "col", "2" }, { "data", numbers({ 100, 200, 300 }) } });
        CHECK_COND(!isErr(r), "109a: set column 2: " << errText(r));
        r = rpc(QStringLiteral("table.set_formula"),
                QJsonObject{ { "table", "R109" }, { "col", "3" }, { "formula", "col(\"1\")*10" } });
        CHECK_COND(!isErr(r) && res(r).value(QStringLiteral("ok")).toBool(),
                   "109a: set_formula col(\"1\")*10: " << errText(r));
        CHECK_COND(sameValues(columnValues("R109", "3"), { 10, 20, 30 }),
                   "109a: col(\"1\")*10 before removal: " << q(columnValues("R109", "3")));

        r = rpc(QStringLiteral("table.remove_column"), QJsonObject{ { "table", "R109" }, { "col", "1" } });
        CHECK_COND(!isErr(r), "109a: remove column 1: " << errText(r));
        r = rpc(QStringLiteral("table.recalculate"), QJsonObject{ { "table", "R109" } });
        CHECK_COND(!isErr(r), "109a: recalculate: " << errText(r));
        const QVector<double> afterRecalc = columnValues("R109", "3");
        std::cout << "[INFO] 109a: column 3 after removing column 1 and recalculating: "
                  << q(afterRecalc) << " error: " << formulaError("R109", "3").toStdString() << "\n";
        CHECK_COND(!res(r).value(QStringLiteral("ok")).toBool()
                           && !res(r).value(QStringLiteral("formula_errors")).toArray().isEmpty(),
                   "109a: recalculate after removing column 1 reports no formula error");
        CHECK_COND(!formulaError("R109", "3").isEmpty(),
                   "109a: column 3 has no formula error after its column 1 was removed");
        CHECK_COND(sameValues(afterRecalc, { 10, 20, 30 }),
                   "109a: column 3 was overwritten (read another column): " << q(afterRecalc));

        // an edit elsewhere triggers the automatic recalculation: values stay, error stays
        r = rpc(QStringLiteral("table.set_cell"),
                QJsonObject{ { "table", "R109" }, { "row", 0 }, { "col", "2" }, { "value", 111.0 } });
        CHECK_COND(!isErr(r), "109a: set_cell: " << errText(r));
        const QVector<double> afterEdit = columnValues("R109", "3");
        CHECK_COND(sameValues(afterEdit, { 10, 20, 30 }) && !formulaError("R109", "3").isEmpty(),
                   "109a: auto-recalculation after an edit read another column: " << q(afterEdit));

        // Undo of the removal brings column 1 back; the formula evaluates again
        CHECK_COND(!isErr(rpc(QStringLiteral("app.undo"), QJsonObject{ { "table", "R109" } })),
                   "109a: undo set_cell");
        CHECK_COND(!isErr(rpc(QStringLiteral("app.undo"), QJsonObject{ { "table", "R109" } })),
                   "109a: undo remove_column");
        CHECK_COND(t->numCols() == 3 && t->column(0)->name() == QLatin1String("1"),
                   "109a: undo did not restore column 1");
        r = rpc(QStringLiteral("table.recalculate"), QJsonObject{ { "table", "R109" } });
        CHECK_COND(res(r).value(QStringLiteral("ok")).toBool()
                           && sameValues(columnValues("R109", "3"), { 10, 20, 30 }),
                   "109a: formula after undoing the removal: " << q(columnValues("R109", "3")));

        // letter names A, B, C; C = col("A")+1
        Table *u = w109->newTable(QStringLiteral("L109"), 2, 3);
        CHECK_COND(u != nullptr, "109a: table L109");
        u->setColName(0, QStringLiteral("A"));
        u->setColName(1, QStringLiteral("B"));
        u->setColName(2, QStringLiteral("C"));
        rpc(QStringLiteral("table.set_column_data"),
            QJsonObject{ { "table", "L109" }, { "col", "A" }, { "data", numbers({ 1, 2 }) } });
        rpc(QStringLiteral("table.set_column_data"),
            QJsonObject{ { "table", "L109" }, { "col", "B" }, { "data", numbers({ 5, 6 }) } });
        r = rpc(QStringLiteral("table.set_formula"),
                QJsonObject{ { "table", "L109" }, { "col", "C" }, { "formula", "col(\"A\")+1" } });
        CHECK_COND(sameValues(columnValues("L109", "C"), { 2, 3 }),
                   "109a: col(\"A\")+1 before removal: " << q(columnValues("L109", "C")));
        rpc(QStringLiteral("table.remove_column"), QJsonObject{ { "table", "L109" }, { "col", "A" } });
        r = rpc(QStringLiteral("table.recalculate"), QJsonObject{ { "table", "L109" } });
        const QVector<double> letterAfter = columnValues("L109", "C");
        CHECK_COND(!formulaError("L109", "C").isEmpty() && sameValues(letterAfter, { 2, 3 }),
                   "109a: col(\"A\") read column B after A was removed: " << q(letterAfter));
        std::cout << "[PASS] 109a: a removed column referenced by name is a formula error\n";
    }

    // ---- 109b: positional reading where it does not clash with the table's names ----
    {
        Table *t = w109->newTable(QStringLiteral("P109"), 3, 3); // names "1", "2", "3"
        CHECK_COND(t != nullptr, "109b: table P109");
        for (int c = 0; c < 3; ++c)
            t->setColName(c, QString::number(c + 1));
        rpc(QStringLiteral("table.set_column_data"),
            QJsonObject{ { "table", "P109" }, { "col", "1" }, { "data", numbers({ 1, 2, 3 }) } });
        rpc(QStringLiteral("table.set_column_data"),
            QJsonObject{ { "table", "P109" }, { "col", "2" }, { "data", numbers({ 4, 5, 6 }) } });
        QJsonObject r = rpc(QStringLiteral("table.set_formula"),
                            QJsonObject{ { "table", "P109" }, { "col", "3" }, { "formula", "col(\"B\")*2" } });
        CHECK_COND(res(r).value(QStringLiteral("ok")).toBool()
                           && sameValues(columnValues("P109", "3"), { 8, 10, 12 }),
                   "109b: col(\"B\") in a table named 1,2,3: " << q(columnValues("P109", "3")));

        Table *u = w109->newTable(QStringLiteral("Q109"), 3, 3);
        CHECK_COND(u != nullptr, "109b: table Q109");
        u->setColName(0, QStringLiteral("A"));
        u->setColName(1, QStringLiteral("B"));
        u->setColName(2, QStringLiteral("C"));
        u->column(1)->setLongName(QStringLiteral("Stress"));
        rpc(QStringLiteral("table.set_column_data"),
            QJsonObject{ { "table", "Q109" }, { "col", "A" }, { "data", numbers({ 1, 2, 3 }) } });
        rpc(QStringLiteral("table.set_column_data"),
            QJsonObject{ { "table", "Q109" }, { "col", "B" }, { "data", numbers({ 7, 8, 9 }) } });
        r = rpc(QStringLiteral("table.set_formula"),
                QJsonObject{ { "table", "Q109" }, { "col", "C" }, { "formula", "col(\"2\")+col(\"Stress\")" } });
        CHECK_COND(res(r).value(QStringLiteral("ok")).toBool()
                           && sameValues(columnValues("Q109", "C"), { 14, 16, 18 }),
                   "109b: col(\"2\") / Long Name in a table named A,B,C: " << q(columnValues("Q109", "C")));

        // names such as X, Y or 2024 cannot be positions in a 3-column table: letters and numbers
        // still read by position there
        Table *v = w109->newTable(QStringLiteral("XY109"), 3, 3);
        CHECK_COND(v != nullptr, "109b: table XY109");
        v->setColName(0, QStringLiteral("X"));
        v->setColName(1, QStringLiteral("Y"));
        v->setColName(2, QStringLiteral("2024"));
        rpc(QStringLiteral("table.set_column_data"),
            QJsonObject{ { "table", "XY109" }, { "col", "X" }, { "data", numbers({ 1, 2, 3 }) } });
        rpc(QStringLiteral("table.set_column_data"),
            QJsonObject{ { "table", "XY109" }, { "col", "Y" }, { "data", numbers({ 5, 6, 7 }) } });
        r = rpc(QStringLiteral("table.set_formula"),
                QJsonObject{ { "table", "XY109" }, { "col", "2024" }, { "formula", "col(\"A\")+col(\"2\")" } });
        CHECK_COND(res(r).value(QStringLiteral("ok")).toBool()
                           && sameValues(columnValues("XY109", "2024"), { 6, 8, 10 }),
                   "109b: col(\"A\")+col(\"2\") in a table named X,Y,2024: "
                           << q(columnValues("XY109", "2024")));

        // a lone one-letter quantity name (C) does not make the table letter-named
        Table *s = w109->newTable(QStringLiteral("TSC109"), 3, 3);
        CHECK_COND(s != nullptr, "109b: table TSC109");
        s->setColName(0, QStringLiteral("Time"));
        s->setColName(1, QStringLiteral("Strain"));
        s->setColName(2, QStringLiteral("C"));
        rpc(QStringLiteral("table.set_column_data"),
            QJsonObject{ { "table", "TSC109" }, { "col", "Time" }, { "data", numbers({ 1, 2, 3 }) } });
        r = rpc(QStringLiteral("table.set_formula"),
                QJsonObject{ { "table", "TSC109" }, { "col", "C" }, { "formula", "col(\"A\")*2" } });
        CHECK_COND(res(r).value(QStringLiteral("ok")).toBool()
                           && sameValues(columnValues("TSC109", "C"), { 2, 4, 6 }),
                   "109b: col(\"A\")*2 in a table named Time,Strain,C: " << q(columnValues("TSC109", "C")));

        // two numeric-named columns: removing "1" leaves "2" alone, col("1") must not read it
        Table *d = w109->newTable(QStringLiteral("D2109"), 3, 2); // names "1", "2"
        CHECK_COND(d != nullptr, "109b: table D2109");
        d->setColName(0, QStringLiteral("1"));
        d->setColName(1, QStringLiteral("2"));
        rpc(QStringLiteral("table.set_column_data"),
            QJsonObject{ { "table", "D2109" }, { "col", "2" }, { "data", numbers({ 7, 8, 9 }) } });
        d->d_future_table->removeColumns(0, 1);
        CHECK_COND(d->d_future_table->columnCount() == 1
                           && d->d_future_table->column(QStringLiteral("1")) == nullptr,
                   "109b: col(\"1\") after removing column 1 of a 1,2 table resolves to another column");
        std::cout << "[PASS] 109b: column letters, numbers and Long Names still resolve\n";
    }

    // ---- 109c: masking rows read by a formula column ----
    {
        if (QUndoStack *projStack = w109->project() ? w109->project()->undoStack() : nullptr)
            projStack->clear();
        const int N = 20000;
        Table *t = w109->newTable(QStringLiteral("M109"), N, 3);
        CHECK_COND(t != nullptr && t->numRows() == N, "109c: table M109");
        for (int c = 0; c < 3; ++c)
            t->setColName(c, QString::number(c + 1));
        QJsonArray xs;
        for (int i = 0; i < N; ++i)
            xs.append(double(i));
        QJsonObject r = rpc(QStringLiteral("table.set_column_data"),
                            QJsonObject{ { "table", "M109" }, { "col", "1" }, { "data", xs } });
        CHECK_COND(!isErr(r), "109c: set column 1: " << errText(r));
        r = rpc(QStringLiteral("table.set_formula"),
                QJsonObject{ { "table", "M109" }, { "col", "3" }, { "formula", "col(\"1\")*2" } });
        CHECK_COND(res(r).value(QStringLiteral("ok")).toBool(), "109c: set_formula: " << errText(r));
        Column *src = t->column(0);
        Column *fx = t->column(2);
        CHECK_COND(std::fabs(fx->valueAt(12345) - 24690.0) < 1e-9, "109c: formula values");

        QElapsedTimer timer;
        timer.start();
        r = rpc(QStringLiteral("table.mask_rows"),
                QJsonObject{ { "table", "M109" }, { "col", 0 }, { "start_row", 10 }, { "end_row", 8009 } });
        const qint64 msRange = timer.elapsed();
        std::cout << "[INFO] 109c: mask 8000 of 20000 rows with a dependent formula column: "
                  << msRange << " ms\n";
        CHECK_COND(!isErr(r) && res(r).value(QStringLiteral("changed_cells")).toInt() == 8000,
                   "109c: mask_rows range: " << errText(r));
        CHECK_COND(msRange < 5000 * kTestTimingScale, "109c: masking 8000 rows took " << msRange << " ms");
        CHECK_COND(src->isMasked(10) && src->isMasked(8009) && !src->isMasked(9) && !src->isMasked(8010),
                   "109c: masked range");
        CHECK_COND(std::fabs(fx->valueAt(100) - 200.0) < 1e-9 && fx->formulaError().isEmpty(),
                   "109c: formula values changed by masking");

        // Undo / Redo of the mask
        CHECK_COND(!isErr(rpc(QStringLiteral("app.undo"), QJsonObject{ { "table", "M109" } })),
                   "109c: undo mask");
        CHECK_COND(!src->isMasked(10) && !src->isMasked(8009) && src->maskedIntervals().isEmpty(),
                   "109c: undo did not remove the masks");
        CHECK_COND(!isErr(rpc(QStringLiteral("app.redo"), QJsonObject{ { "table", "M109" } })),
                   "109c: redo mask");
        CHECK_COND(src->isMasked(10) && src->isMasked(8009) && !src->isMasked(8010),
                   "109c: redo did not restore the masks");
        CHECK_COND(!isErr(rpc(QStringLiteral("app.undo"), QJsonObject{ { "table", "M109" } })),
                   "109c: undo mask again");

        // a list of 2000 scattered rows (every second row): mask one by one, unmask all
        QJsonArray rows;
        for (int i = 0; i < 4000; i += 2)
            rows.append(i);
        timer.restart();
        r = rpc(QStringLiteral("table.mask_rows"),
                QJsonObject{ { "table", "M109" }, { "col", 0 }, { "rows", rows } });
        const qint64 msList = timer.elapsed();
        CHECK_COND(!isErr(r) && res(r).value(QStringLiteral("changed_cells")).toInt() == 2000,
                   "109c: mask_rows list: " << errText(r));
        CHECK_COND(src->isMasked(0) && !src->isMasked(1) && src->isMasked(3998) && !src->isMasked(3999),
                   "109c: masked list rows");
        timer.restart();
        r = rpc(QStringLiteral("table.unmask_rows"), QJsonObject{ { "table", "M109" }, { "col", 0 } });
        const qint64 msUnmask = timer.elapsed();
        std::cout << "[INFO] 109c: mask 2000 scattered rows " << msList << " ms, unmask all "
                  << msUnmask << " ms\n";
        CHECK_COND(!isErr(r) && res(r).value(QStringLiteral("changed_cells")).toInt() == 2000
                           && src->maskedIntervals().isEmpty(),
                   "109c: unmask_rows: " << errText(r));
        CHECK_COND(msList < 5000 * kTestTimingScale && msUnmask < 5000 * kTestTimingScale,
                   "109c: scattered mask " << msList << " ms / unmask " << msUnmask << " ms");
        CHECK_COND(!isErr(rpc(QStringLiteral("app.undo"), QJsonObject{ { "table", "M109" } })),
                   "109c: undo unmask");
        CHECK_COND(src->isMasked(0) && src->isMasked(3998) && !src->isMasked(1),
                   "109c: undo of unmask did not restore the scattered masks");

        // a list given out of order with a repeated row counts each row once
        r = rpc(QStringLiteral("table.mask_rows"),
                QJsonObject{ { "table", "M109" }, { "col", 0 }, { "rows", QJsonArray{ 7, 5, 5, 6, 3 } } });
        // (rows 0, 2, 4, ... are masked again after the Undo; 3, 5 and 7 change)
        CHECK_COND(!isErr(r) && res(r).value(QStringLiteral("changed_cells")).toInt() == 3
                           && src->isMasked(3) && src->isMasked(5) && src->isMasked(7)
                           && !src->isMasked(9),
                   "109c: unsorted list with a repeated row: "
                           << res(r).value(QStringLiteral("changed_cells")).toInt());

        // data changes still recalculate the formula column
        r = rpc(QStringLiteral("table.set_cell"),
                QJsonObject{ { "table", "M109" }, { "row", 1 }, { "col", "1" }, { "value", 500.0 } });
        CHECK_COND(!isErr(r) && std::fabs(fx->valueAt(1) - 1000.0) < 1e-9,
                   "109c: formula column not recalculated after a data change: " << fx->valueAt(1));

        // GUI: mask a selection of two runs of rows in column 2 (one Undo step)
        Column *c2 = t->column(1);
        t->deselectAll();
        t->setCellsSelected(100, 1, 349, 1, true);
        t->setCellsSelected(200, 1, 299, 1, false);
        QUndoStack *us = t->d_future_table->undoStack();
        const int idxBefore = us ? us->index() : 0;
        t->d_future_table->maskSelection();
        CHECK_COND(c2->isMasked(100) && c2->isMasked(199) && c2->isMasked(300) && c2->isMasked(349)
                           && !c2->isMasked(200) && !c2->isMasked(299) && !c2->isMasked(350),
                   "109c: GUI mask of a two-run selection");
        CHECK_COND(us && us->index() == idxBefore + 1, "109c: GUI mask is not one Undo step");
        us->undo();
        CHECK_COND(c2->maskedIntervals().isEmpty(), "109c: Undo of the GUI mask");
        t->deselectAll();

        // many scattered runs: every other row of 25000 (12500 masked runs). mask_rows put one
        // command per run on the Undo stack, each holding a copy of all the masks set so far
        // (time and memory grew with the square of the runs: 20 s for 12500 runs, over 4
        // minutes and 6.5 GB for 25000). Now one command per column, Undo in one step.
        {
            const int NB = 25000;
            Table *tb = w109->newTable(QStringLiteral("MB109"), NB, 2);
            CHECK_COND(tb != nullptr && tb->numRows() == NB, "109c: table MB109");
            Column *mc = tb->column(0);
            QUndoStack *ub = tb->d_future_table->undoStack();
            CHECK_COND(ub != nullptr, "109c: MB109 has no undo stack");
            auto lastStepCommands = [ub]() {
                const QUndoCommand *cmd = ub->index() > 0 ? ub->command(ub->index() - 1) : nullptr;
                return cmd ? cmd->childCount() : -1;
            };
            QJsonArray every2;
            for (int i = 0; i < NB; i += 2)
                every2.append(i);
            const int idx0 = ub->index();
            timer.restart();
            r = rpc(QStringLiteral("table.mask_rows"),
                    QJsonObject { { "table", "MB109" }, { "col", 0 }, { "rows", every2 } });
            const qint64 msMany = timer.elapsed();
            CHECK_COND(!isErr(r) && res(r).value(QStringLiteral("changed_cells")).toInt() == NB / 2,
                       "109c: mask_rows of 12500 scattered rows: " << errText(r));
            CHECK_COND(mc->maskedIntervals().size() == NB / 2 && mc->isMasked(0) && !mc->isMasked(1)
                               && mc->isMasked(NB - 2) && !mc->isMasked(NB - 1),
                       "109c: 12500 scattered masks: " << mc->maskedIntervals().size() << " runs");
            CHECK_COND(ub->index() == idx0 + 1 && lastStepCommands() == 1,
                       "109c: mask_rows of 12500 runs is " << ub->index() - idx0 << " step(s) of "
                                                           << lastStepCommands() << " command(s)");
            // unmask every fourth row: 12500 runs become 6250, again one command
            QJsonArray every4;
            for (int i = 0; i < NB; i += 4)
                every4.append(i);
            timer.restart();
            r = rpc(QStringLiteral("table.unmask_rows"),
                    QJsonObject { { "table", "MB109" }, { "col", 0 }, { "rows", every4 } });
            const qint64 msUnmaskMany = timer.elapsed();
            CHECK_COND(!isErr(r) && res(r).value(QStringLiteral("changed_cells")).toInt() == NB / 4,
                       "109c: unmask_rows of 6250 scattered rows: " << errText(r));
            CHECK_COND(mc->maskedIntervals().size() == NB / 4 && !mc->isMasked(0) && mc->isMasked(2)
                               && !mc->isMasked(4) && mc->isMasked(NB - 2),
                       "109c: masks after unmasking every fourth row: "
                               << mc->maskedIntervals().size() << " runs");
            CHECK_COND(ub->index() == idx0 + 2 && lastStepCommands() == 1,
                       "109c: unmask_rows of 6250 runs is " << ub->index() - idx0 - 1
                                                            << " step(s) of " << lastStepCommands()
                                                            << " command(s)");
            // GUI: a selection of 3000 single rows in column 2 is masked with one command
            Column *mc2 = tb->column(1);
            tb->deselectAll();
            tb->setCellsSelected(0, 1, 5999, 1, true);
            for (int i = 1; i < 6000; i += 2)
                tb->setCellsSelected(i, 1, i, 1, false);
            timer.restart();
            tb->d_future_table->maskSelection();
            const qint64 msGui = timer.elapsed();
            CHECK_COND(mc2->maskedIntervals().size() == 3000 && mc2->isMasked(5998)
                               && !mc2->isMasked(5999) && !mc2->isMasked(1),
                       "109c: GUI mask of 3000 single rows: " << mc2->maskedIntervals().size());
            CHECK_COND(ub->index() == idx0 + 3 && lastStepCommands() == 1,
                       "109c: GUI mask of 3000 runs is " << lastStepCommands() << " command(s)");
            tb->deselectAll();
            std::cout << "[INFO] 109c: 12500 scattered rows: mask " << msMany << " ms, unmask "
                      << msUnmaskMany << " ms; GUI mask of 3000 rows " << msGui << " ms\n";
            // (the GUI time is mostly the selection model answering isSelected() for each row of
            // a selection of 3000 ranges; only the number of commands is checked there)
            CHECK_COND(msMany < 2000 * kTestTimingScale && msUnmaskMany < 2000 * kTestTimingScale,
                       "109c: many scattered masks: mask " << msMany << " ms, unmask "
                                                           << msUnmaskMany << " ms");
            // Undo / Redo step by step restore the exact masks
            ub->undo();
            CHECK_COND(mc2->maskedIntervals().isEmpty(), "109c: Undo of the GUI mask (MB109)");
            ub->undo();
            CHECK_COND(mc->maskedIntervals().size() == NB / 2 && mc->isMasked(0) && mc->isMasked(4),
                       "109c: Undo of unmask_rows: " << mc->maskedIntervals().size() << " runs");
            ub->undo();
            CHECK_COND(mc->maskedIntervals().isEmpty(), "109c: Undo of mask_rows left masks");
            ub->redo();
            ub->redo();
            CHECK_COND(mc->maskedIntervals().size() == NB / 4 && !mc->isMasked(0)
                               && mc->isMasked(2),
                       "109c: Redo of mask_rows / unmask_rows: " << mc->maskedIntervals().size());
            // rows already in the state asked for change nothing and add no Undo step
            const int idxNoop = ub->index();
            r = rpc(QStringLiteral("table.mask_rows"),
                    QJsonObject {
                            { "table", "MB109" }, { "col", 0 }, { "rows", QJsonArray { 2, 6 } } });
            CHECK_COND(!isErr(r) && res(r).value(QStringLiteral("changed_cells")).toInt() == 0
                               && ub->index() == idxNoop,
                       "109c: masking masked rows changed "
                               << res(r).value(QStringLiteral("changed_cells")).toInt()
                               << " cell(s), " << ub->index() - idxNoop << " step(s)");
            // all columns at once: one step, one command per column that changes
            r = rpc(QStringLiteral("table.mask_rows"),
                    QJsonObject { { "table", "MB109" }, { "rows", QJsonArray { 0, 1, 3 } } });
            CHECK_COND(!isErr(r) && res(r).value(QStringLiteral("changed_cells")).toInt() == 6
                               && ub->index() == idxNoop + 1 && lastStepCommands() == 2
                               && mc->isMasked(Interval<int>(0, 3)) && mc2->isMasked(0)
                               && mc2->isMasked(1) && !mc2->isMasked(2) && mc2->isMasked(3),
                       "109c: mask_rows of all columns: "
                               << res(r).value(QStringLiteral("changed_cells")).toInt()
                               << " cells, " << lastStepCommands() << " command(s)");
        }
        std::cout << "[PASS] 109c: masking rows read by a formula column is fast and undoable\n";
    }

    // ---- 109d: sorting a large table with scattered masks, Undo and Redo ----
    {
        const int N = 100000;
        const int C = 20;
        Table *t = w109->newTable(QStringLiteral("S109"), N, C);
        CHECK_COND(t != nullptr && t->numRows() == N && t->numCols() == C, "109d: table S109");
        quint32 seed = 12345u;
        auto nextRand = [&seed]() {
            seed = seed * 1664525u + 1013904223u;
            return seed;
        };
        // random values with about 1 % empty cells; the key (column 2) values are distinct and
        // in random order, so the sort scatters the masked rows 1001..51000 of column 1
        QVector<int> keyOrder(N);
        for (int k = 0; k < N; ++k)
            keyOrder[k] = k;
        for (int k = N - 1; k > 0; --k)
            std::swap(keyOrder[k], keyOrder[int((nextRand() >> 8) % quint32(k + 1))]);
        for (int c = 0; c < C - 1; ++c) {
            QJsonArray arr;
            for (int k = 0; k < N; ++k) {
                if ((nextRand() >> 8) % 100 == 0) {
                    arr.append(QJsonValue(QJsonValue::Null));
                } else {
                    const double v = (c == 1) ? double(keyOrder.at(k)) * 0.5
                                              : double((nextRand() >> 8) % 1000000) * 1e-3;
                    arr.append(v);
                }
            }
            const QJsonObject r = rpc(QStringLiteral("table.set_column_data"),
                                      QJsonObject{ { "table", "S109" }, { "col", c }, { "data", arr } });
            CHECK_COND(!isErr(r), "109d: set column " << c << ": " << errText(r));
        }
        QJsonObject r = rpc(QStringLiteral("table.set_formula"),
                            QJsonObject{ { "table", "S109" },
                                         { "col", C - 1 },
                                         { "formula", "col(\"1\")*2+col(\"2\")" } });
        CHECK_COND(res(r).value(QStringLiteral("ok")).toBool(), "109d: set_formula: " << errText(r));
        r = rpc(QStringLiteral("table.mask_rows"),
                QJsonObject{ { "table", "S109" }, { "col", 0 }, { "start_row", 1000 }, { "end_row", 50999 } });
        CHECK_COND(!isErr(r) && res(r).value(QStringLiteral("changed_cells")).toInt() == 50000,
                   "109d: mask_rows: " << errText(r));

        // per-row flags from the interval lists (isMasked(row) scans every interval)
        auto expand = [](const QList<Interval<int>> &ivs, int n) {
            QVector<bool> f(n, false);
            for (const Interval<int> &iv : ivs)
                for (int k = qMax(0, iv.start()); k <= qMin(n - 1, iv.end()); ++k)
                    f[k] = true;
            return f;
        };
        struct Snap
        {
            QVector<QVector<double>> values; // NaN = empty
            QList<Interval<int>> masks0;
        };
        auto snapshot = [&]() {
            Snap s;
            for (int c = 0; c < C; ++c) {
                Column *col = t->column(c);
                const QVector<bool> inv = expand(col->invalidIntervals(), N);
                QVector<double> v(N);
                for (int k = 0; k < N; ++k)
                    v[k] = inv.at(k) ? std::nan("") : col->valueAt(k);
                s.values.append(v);
            }
            s.masks0 = t->column(0)->maskedIntervals();
            return s;
        };
        auto sameDouble = [](double a, double b) {
            return (std::isnan(a) && std::isnan(b)) || (!std::isnan(a) && !std::isnan(b) && a == b);
        };
        auto sameSnap = [&](const Snap &a, const Snap &b, std::string *why) {
            for (int c = 0; c < C; ++c)
                for (int k = 0; k < N; ++k)
                    if (!sameDouble(a.values.at(c).at(k), b.values.at(c).at(k))) {
                        *why = "column " + std::to_string(c + 1) + " row " + std::to_string(k);
                        return false;
                    }
            if (expand(a.masks0, N) != expand(b.masks0, N)) {
                *why = "masks of column 1";
                return false;
            }
            return true;
        };
        const Snap before = snapshot();
        QHash<double, int> rowOfKey; // row of each key value before the sort
        for (int k = 0; k < N; ++k)
            if (!std::isnan(before.values.at(1).at(k)))
                rowOfKey.insert(before.values.at(1).at(k), k);
        const QVector<bool> maskedBefore = expand(before.masks0, N);

        QElapsedTimer timer;
        timer.start();
        r = rpc(QStringLiteral("table.sort"),
                QJsonObject{ { "table", "S109" }, { "by", 1 }, { "ascending", false } });
        const qint64 msSort = timer.elapsed();
        CHECK_COND(!isErr(r), "109d: sort: " << errText(r));
        // (one Undo step: the single app.undo below restores the whole table)
        const Snap sorted = snapshot();
        std::cout << "[INFO] 109d: sort 100000 x 20 with 50000 masked rows: " << msSort << " ms, "
                  << sorted.masks0.size() << " masked runs after the sort\n";

        // key column descending with the empty cells at the end; values and masks moved with
        // their rows; the formula column matches its sources row by row
        const QVector<bool> maskedSorted = expand(sorted.masks0, N);
        int maskedCount = 0;
        for (bool m : maskedSorted)
            maskedCount += m ? 1 : 0;
        CHECK_COND(maskedCount == 50000, "109d: masked rows after the sort: " << maskedCount);
        int validKeys = 0;
        for (int k = 0; k < N; ++k) {
            const double key = sorted.values.at(1).at(k);
            if (std::isnan(key)) {
                for (int j = k; j < N; ++j)
                    CHECK_COND(std::isnan(sorted.values.at(1).at(j)),
                               "109d: an empty key cell is not at the end (row " << j << ")");
                break;
            }
            ++validKeys;
            if (k > 0)
                CHECK_COND(key <= sorted.values.at(1).at(k - 1), "109d: not descending at row " << k);
            const int src = rowOfKey.value(key, -1);
            CHECK_COND(src >= 0, "109d: unknown key at row " << k);
            CHECK_COND(sameDouble(sorted.values.at(0).at(k), before.values.at(0).at(src))
                               && sameDouble(sorted.values.at(5).at(k), before.values.at(5).at(src)),
                       "109d: row " << k << " does not carry the values of row " << src);
            CHECK_COND(maskedSorted.at(k) == maskedBefore.at(src),
                       "109d: the mask of row " << src << " did not move with it to row " << k);
            const double a = sorted.values.at(0).at(k);
            const double f = sorted.values.at(C - 1).at(k);
            if (!std::isnan(a))
                CHECK_COND(std::fabs(a * 2 + key - f) <= 1e-9 * std::fabs(f) + 1e-9,
                           "109d: formula column inconsistent at row " << k);
        }
        CHECK_COND(validKeys == rowOfKey.size(), "109d: key cells lost: " << validKeys);
        CHECK_COND(msSort < 5000 * kTestTimingScale, "109d: sort took " << msSort << " ms");

        timer.restart();
        CHECK_COND(!isErr(rpc(QStringLiteral("app.undo"), QJsonObject{ { "table", "S109" } })),
                   "109d: undo sort");
        const qint64 msUndo = timer.elapsed();
        std::string why;
        CHECK_COND(sameSnap(snapshot(), before, &why), "109d: Undo did not restore the table: " << why);
        CHECK_COND(t->column(0)->maskedIntervals().size() == 1, "109d: Undo: the masks are not one run");
        timer.restart();
        CHECK_COND(!isErr(rpc(QStringLiteral("app.redo"), QJsonObject{ { "table", "S109" } })),
                   "109d: redo sort");
        const qint64 msRedo = timer.elapsed();
        CHECK_COND(sameSnap(snapshot(), sorted, &why), "109d: Redo did not restore the sort: " << why);
        std::cout << "[INFO] 109d: Undo " << msUndo << " ms, Redo " << msRedo << " ms\n";
        CHECK_COND(msUndo < 5000 * kTestTimingScale && msRedo < 5000 * kTestTimingScale,
                   "109d: Undo " << msUndo << " ms / Redo " << msRedo << " ms");
        CHECK_COND(!isErr(rpc(QStringLiteral("app.undo"), QJsonObject{ { "table", "S109" } })),
                   "109d: undo the sort again");
        std::cout << "[PASS] 109d: sorting a large table with scattered masks is fast and undoable\n";
    }

    // ---- 109e: app.undo / app.redo without a window undo what the last RPC changed ----
    {
        Table *t = w109->newTable(QStringLiteral("U109"), 5, 2);
        CHECK_COND(t != nullptr, "109e: table U109");
        QJsonObject r = rpc(QStringLiteral("table.set_column_data"),
                            QJsonObject{ { "table", "U109" }, { "col", "1" }, { "data", numbers({ 1, 2, 3, 4, 5 }) } });
        CHECK_COND(!isErr(r), "109e: set column 1: " << errText(r));
        r = rpc(QStringLiteral("table.set_column_data"),
                QJsonObject{ { "table", "U109" }, { "col", "2" }, { "data", numbers({ 10, 20, 30, 40, 50 }) } });
        CHECK_COND(!isErr(r), "109e: set column 2: " << errText(r));
        r = rpc(QStringLiteral("plot.xy"),
                QJsonObject{ { "table", "U109" }, { "x_col", "1" }, { "y_cols", QJsonArray{ "2" } },
                             { "graph_name", "GU109" } });
        CHECK_COND(!isErr(r), "109e: plot GU109: " << errText(r));
        MultiLayer *gml = nullptr;
        for (MyWidget *mw : w109->windowsList())
            if (mw && mw->name() == QLatin1String("GU109"))
                gml = qobject_cast<MultiLayer *>(mw);
        CHECK_COND(gml != nullptr, "109e: graph GU109 not found");
        // the user works in the worksheet: the table is the active window, not the graph
        w109->activateSubWindow(t);
        QCoreApplication::processEvents();
        QWidget *act = w109->d_workspace.activeSubWindow();
        std::cout << "[INFO] 109e: active window before the graph RPCs: "
                  << (act == t ? "U109" : (act ? "other" : "(none)")) << "\n";

        auto graphInfo = [&]() {
            return res(rpc(QStringLiteral("graph.get_info"), QJsonObject{ { "graph", "GU109" } }));
        };
        auto xMax = [&]() {
            return graphInfo()
                    .value(QStringLiteral("layers"))
                    .toArray()
                    .at(0)
                    .toObject()
                    .value(QStringLiteral("axes"))
                    .toObject()
                    .value(QStringLiteral("x"))
                    .toObject()
                    .value(QStringLiteral("max"))
                    .toDouble();
        };
        auto layerCount = [&]() { return int(graphInfo().value(QStringLiteral("layers")).toArray().size()); };
        auto curveCount = [&]() {
            int n = 0;
            const QJsonObject info = graphInfo();
            const QJsonArray layers = info.value(QStringLiteral("layers")).toArray();
            for (int i = 0; i < layers.size(); ++i)
                n += int(layers.at(i).toObject().value(QStringLiteral("curves")).toArray().size());
            return n;
        };
        auto dataIntact = [&]() {
            const QVector<double> y = columnValues("U109", "2");
            // (sameValues lets NaN through: NaN - w > 1e-9 is false)
            return y.size() == 5 && std::none_of(y.begin(), y.end(), [](double v) { return std::isnan(v); })
                    && sameValues(y, { 10, 20, 30, 40, 50 });
        };
        const double xMax0 = xMax();
        CHECK_COND(curveCount() == 1 && std::fabs(xMax0 - 20.0) > 1e-9, "109e: setup of GU109");

        // set_axis -> app.undo (no window) undoes the axis, not the table's data entry
        r = rpc(QStringLiteral("graph.set_axis"),
                QJsonObject{ { "graph", "GU109" }, { "axis", "x" }, { "min", 0 }, { "max", 20 } });
        CHECK_COND(!isErr(r), "109e: set_axis: " << errText(r));
        CHECK_COND(std::fabs(xMax() - 20.0) < 1e-9, "109e: set_axis did not set x max 20");
        r = rpc(QStringLiteral("app.undo"), QJsonObject{});
        CHECK_COND(!isErr(r), "109e: app.undo after set_axis: " << errText(r));
        std::cout << "[INFO] 109e: after app.undo: x max " << xMax() << ", y "
                  << q(columnValues("U109", "2")) << ", curves " << curveCount() << "\n";
        CHECK_COND(dataIntact(), "109e: app.undo after set_axis undid the table data: "
                                         << q(columnValues("U109", "2")));
        CHECK_COND(curveCount() == 1, "109e: app.undo after set_axis lost the curve");
        CHECK_COND(std::fabs(xMax() - xMax0) < 1e-9,
                   "109e: app.undo after set_axis did not restore x max: " << xMax());
        r = rpc(QStringLiteral("app.redo"), QJsonObject{});
        CHECK_COND(!isErr(r), "109e: app.redo: " << errText(r));
        CHECK_COND(std::fabs(xMax() - 20.0) < 1e-9 && curveCount() == 1,
                   "109e: app.redo did not redo set_axis: x max " << xMax());
        CHECK_COND(dataIntact(), "109e: app.redo changed the table data");

        // add_layer / remove_layer -> app.undo
        r = rpc(QStringLiteral("graph.add_layer"), QJsonObject{ { "graph", "GU109" } });
        CHECK_COND(!isErr(r) && layerCount() == 2, "109e: add_layer: " << errText(r));
        r = rpc(QStringLiteral("app.undo"), QJsonObject{});
        CHECK_COND(!isErr(r) && layerCount() == 1 && curveCount() == 1,
                   "109e: app.undo after add_layer: layers " << layerCount() << ", curves " << curveCount());
        CHECK_COND(dataIntact(), "109e: app.undo after add_layer changed the table data");
        r = rpc(QStringLiteral("graph.add_layer"), QJsonObject{ { "graph", "GU109" } });
        CHECK_COND(!isErr(r) && layerCount() == 2, "109e: add_layer again: " << errText(r));
        r = rpc(QStringLiteral("graph.remove_layer"), QJsonObject{ { "graph", "GU109" }, { "layer", 1 } });
        CHECK_COND(!isErr(r) && layerCount() == 1, "109e: remove_layer: " << errText(r));
        r = rpc(QStringLiteral("app.undo"), QJsonObject{});
        CHECK_COND(!isErr(r) && layerCount() == 2 && curveCount() == 1,
                   "109e: app.undo after remove_layer: layers " << layerCount() << ", curves " << curveCount());
        CHECK_COND(dataIntact(), "109e: app.undo after remove_layer changed the table data");

        // a table edit, then the graph becomes the active window and a graph RPC that changes
        // nothing (copy_format): app.undo still undoes the table edit
        r = rpc(QStringLiteral("table.set_column_data"),
                QJsonObject{ { "table", "U109" }, { "col", "2" }, { "data", numbers({ 7, 7, 7, 7, 7 }) } });
        CHECK_COND(!isErr(r), "109e: set column 2 again: " << errText(r));
        w109->activateSubWindow(gml);
        QCoreApplication::processEvents();
        const int layersBefore = layerCount();
        r = rpc(QStringLiteral("graph.copy_format"), QJsonObject{ { "graph", "GU109" } });
        CHECK_COND(!isErr(r), "109e: copy_format: " << errText(r));
        r = rpc(QStringLiteral("app.undo"), QJsonObject{});
        CHECK_COND(!isErr(r), "109e: app.undo after the table edit: " << errText(r));
        CHECK_COND(dataIntact(), "109e: app.undo after the table edit did not restore the data: "
                                         << q(columnValues("U109", "2")));
        CHECK_COND(layerCount() == layersBefore, "109e: app.undo after the table edit changed the graph");
        std::cout << "[PASS] 109e: app.undo / app.redo without a window follow the last RPC's target\n";
    }

    // ---- 109e2: two graphs edited in turn: app.undo walks back through both before the table ----
    {
        Table *t = w109->newTable(QStringLiteral("D109"), 5, 3);
        CHECK_COND(t != nullptr, "109e2: table D109");
        QJsonObject r = rpc(QStringLiteral("table.set_column_data"),
                            QJsonObject{ { "table", "D109" }, { "col", "1" }, { "data", numbers({ 1, 2, 3, 4, 5 }) } });
        CHECK_COND(!isErr(r), "109e2: set column 1: " << errText(r));
        r = rpc(QStringLiteral("table.set_column_data"),
                QJsonObject{ { "table", "D109" }, { "col", "2" }, { "data", numbers({ 2, 4, 6, 8, 10 }) } });
        CHECK_COND(!isErr(r), "109e2: set column 2: " << errText(r));
        r = rpc(QStringLiteral("table.set_column_data"),
                QJsonObject{ { "table", "D109" }, { "col", "3" }, { "data", numbers({ 5, 3, 4, 1, 2 }) } });
        CHECK_COND(!isErr(r), "109e2: set column 3: " << errText(r));
        r = rpc(QStringLiteral("plot.xy"),
                QJsonObject{ { "table", "D109" }, { "x_col", "1" }, { "y_cols", QJsonArray{ "2" } },
                             { "graph_name", "GA109" } });
        CHECK_COND(!isErr(r), "109e2: plot GA109: " << errText(r));
        r = rpc(QStringLiteral("plot.xy"),
                QJsonObject{ { "table", "D109" }, { "x_col", "1" }, { "y_cols", QJsonArray{ "3" } },
                             { "graph_name", "GB109" } });
        CHECK_COND(!isErr(r), "109e2: plot GB109: " << errText(r));
        MultiLayer *g1 = nullptr;
        MultiLayer *g2 = nullptr;
        for (MyWidget *mw : w109->windowsList()) {
            if (mw && mw->name() == QLatin1String("GA109"))
                g1 = qobject_cast<MultiLayer *>(mw);
            if (mw && mw->name() == QLatin1String("GB109"))
                g2 = qobject_cast<MultiLayer *>(mw);
        }
        CHECK_COND(g1 && g2 && g1->undoStack() && g2->undoStack() && t->d_future_table
                           && t->d_future_table->undoStack(),
                   "109e2: graphs and stacks");
        QUndoStack *s1 = g1->undoStack();
        QUndoStack *s2 = g2->undoStack();
        QUndoStack *sp = t->d_future_table->undoStack();
        // layers, and the X / Y range of layer 0 (what the six operations below change)
        auto info = [&](const char *g) {
            const QJsonArray layers = res(rpc(QStringLiteral("graph.get_info"), QJsonObject{ { "graph", g } }))
                                              .value(QStringLiteral("layers"))
                                              .toArray();
            const QJsonObject axes = layers.at(0).toObject().value(QStringLiteral("axes")).toObject();
            std::string sig = std::to_string(layers.size());
            for (const char *a : { "x", "y" }) {
                const QJsonObject ax = axes.value(QLatin1String(a)).toObject();
                sig += std::string(" ") + a + " " + std::to_string(ax.value(QStringLiteral("min")).toDouble())
                        + ".." + std::to_string(ax.value(QStringLiteral("max")).toDouble());
            }
            return sig;
        };
        auto dataOk = [&]() {
            const QVector<double> y = columnValues("D109", "2");
            const QVector<double> s = columnValues("D109", "3");
            return y.size() == 5 && s.size() == 5
                    && std::none_of(y.begin(), y.end(), [](double v) { return std::isnan(v); })
                    && std::none_of(s.begin(), s.end(), [](double v) { return std::isnan(v); })
                    && sameValues(y, { 2, 4, 6, 8, 10 }) && sameValues(s, { 5, 3, 4, 1, 2 });
        };

        // six graph operations, G1 and G2 in turn; each is one step on its graph's stack
        struct Op
        {
            const char *graph;
            QString method;
            QJsonObject params;
        };
        const QVector<Op> ops = {
            { "GA109", QStringLiteral("graph.set_axis"),
              QJsonObject{ { "graph", "GA109" }, { "axis", "x" }, { "min", 0 }, { "max", 15 } } },
            { "GB109", QStringLiteral("graph.set_axis"),
              QJsonObject{ { "graph", "GB109" }, { "axis", "x" }, { "min", 0 }, { "max", 25 } } },
            { "GA109", QStringLiteral("graph.add_layer"), QJsonObject{ { "graph", "GA109" } } },
            { "GB109", QStringLiteral("graph.add_layer"), QJsonObject{ { "graph", "GB109" } } },
            { "GA109", QStringLiteral("graph.set_axis"),
              QJsonObject{ { "graph", "GA109" }, { "axis", "y" }, { "min", -5 }, { "max", 50 }, { "layer", 0 } } },
            { "GB109", QStringLiteral("graph.set_axis"),
              QJsonObject{ { "graph", "GB109" }, { "axis", "y" }, { "min", -5 }, { "max", 60 }, { "layer", 0 } } },
        };
        std::vector<std::string> snap1{ info("GA109") }, snap2{ info("GB109") };
        const int i1 = s1->index(), i2 = s2->index(), ip = sp->index();
        for (const Op &op : ops) {
            QUndoStack *us = (QLatin1String(op.graph) == QLatin1String("GA109")) ? s1 : s2;
            const int before = us->index();
            r = rpc(op.method, op.params);
            CHECK_COND(!isErr(r) && us->index() == before + 1,
                       "109e2: " << op.method.toStdString() << " on " << op.graph << ": " << errText(r)
                                 << " (stack " << before << " -> " << us->index() << ")");
            snap1.push_back(info("GA109"));
            snap2.push_back(info("GB109"));
        }
        CHECK_COND(s1->index() == i1 + 3 && s2->index() == i2 + 3 && sp->index() == ip,
                   "109e2: setup stacks " << s1->index() << "/" << s2->index() << "/" << sp->index());

        // steps of each graph among the first n operations
        auto stepsOf = [&](const char *g, int n) {
            int c = 0;
            for (int j = 0; j < n; ++j)
                c += (QLatin1String(ops.at(j).graph) == QLatin1String(g)) ? 1 : 0;
            return c;
        };
        // app.undo (no window) x6: the operations backwards, G2, G1, G2, ...; the table stays
        for (int k = 1; k <= 6; ++k) {
            r = rpc(QStringLiteral("app.undo"), QJsonObject{});
            CHECK_COND(!isErr(r), "109e2: app.undo " << k << ": " << errText(r));
            const int want1 = i1 + stepsOf("GA109", 6 - k);
            const int want2 = i2 + stepsOf("GB109", 6 - k);
            std::cout << "[INFO] 109e2: app.undo " << k << ": G1 " << s1->index() << " G2 " << s2->index()
                      << " table " << sp->index() << " (graph "
                      << res(r).value(QStringLiteral("graph")).toString().toStdString() << ")\n";
            CHECK_COND(s1->index() == want1 && s2->index() == want2 && sp->index() == ip && dataOk(),
                       "109e2: app.undo " << k << " stepped the wrong stack: G1 " << s1->index() << " (want "
                                          << want1 << ") G2 " << s2->index() << " (want " << want2
                                          << ") table " << sp->index() << " (want " << ip << ")");
            CHECK_COND(res(r).value(QStringLiteral("can_undo")).toBool(),
                       "109e2: app.undo " << k << ": can_undo false (G1 or the table can still undo)");
        }
        CHECK_COND(info("GA109") == snap1.front() && info("GB109") == snap2.front(),
                   "109e2: undoing all six steps did not restore both graphs: " << info("GA109") << " / "
                           << info("GB109") << ", expected " << snap1.front() << " / " << snap2.front());

        // app.redo x6: the operations forward again; the table stays
        for (int k = 1; k <= 6; ++k) {
            r = rpc(QStringLiteral("app.redo"), QJsonObject{});
            CHECK_COND(!isErr(r), "109e2: app.redo " << k << ": " << errText(r));
            const int want1 = i1 + stepsOf("GA109", k);
            const int want2 = i2 + stepsOf("GB109", k);
            CHECK_COND(s1->index() == want1 && s2->index() == want2 && sp->index() == ip && dataOk(),
                       "109e2: app.redo " << k << " stepped the wrong stack: G1 " << s1->index() << " (want "
                                          << want1 << ") G2 " << s2->index() << " (want " << want2
                                          << ") table " << sp->index());
            CHECK_COND(res(r).value(QStringLiteral("can_redo")).toBool() == (k < 6),
                       "109e2: app.redo " << k << ": can_redo "
                                          << res(r).value(QStringLiteral("can_redo")).toBool());
        }
        CHECK_COND(info("GA109") == snap1.back() && info("GB109") == snap2.back(),
                   "109e2: redoing all six steps did not give back both graphs: " << info("GA109") << " / "
                           << info("GB109") << ", expected " << snap1.back() << " / " << snap2.back());

        // a new change after some undos ends the redo of the other graph (as in one stack)
        r = rpc(QStringLiteral("app.undo"), QJsonObject{}); // G2's last step
        CHECK_COND(!isErr(r) && s2->index() == i2 + 2, "109e2: undo G2 once more: " << s2->index());
        // (the next app.undo would take G1's last step: the steps are undone across the graphs)
        r = rpc(QStringLiteral("graph.set_axis"),
                QJsonObject{ { "graph", "GA109" }, { "axis", "x" }, { "min", 0 }, { "max", 17 } });
        CHECK_COND(!isErr(r) && s1->index() == i1 + 4, "109e2: new change on G1: " << errText(r));
        // (G1 is the active window, so the active-window fallback has nothing to redo either)
        w109->activateSubWindow(g1);
        QCoreApplication::processEvents();
        r = rpc(QStringLiteral("app.redo"), QJsonObject{});
        CHECK_COND(!isErr(r) && s2->index() == i2 + 2 && s1->index() == i1 + 4 && sp->index() == ip,
                   "109e2: app.redo after a new change redid an older step: G1 " << s1->index() << " G2 "
                                                                               << s2->index());
        std::cout << "[PASS] 109e2: app.undo / app.redo go through both graphs' steps in order, not the table\n";
    }

    // ---- 109f: reading columns with scattered empty cells ----
    {
        auto saveCol = [](const Column *col) {
            QByteArray bytes;
            QBuffer buf(&bytes);
            buf.open(QIODevice::WriteOnly);
            QXmlStreamWriter writer(&buf);
            writer.writeStartDocument();
            col->save(&writer);
            writer.writeEndDocument();
            buf.close();
            return bytes;
        };
        auto loadCol = [](const QByteArray &xml, SciDAVis::ColumnMode mode, bool *ok) {
            std::unique_ptr<Column> col(new Column(QStringLiteral("loaded109"), mode));
            XmlStreamReader reader(xml);
            while (!reader.atEnd() && !(reader.isStartElement() && reader.name() == "column"))
                reader.readNext();
            *ok = reader.isStartElement() && col->load(&reader) && !reader.hasError();
            return col;
        };
        auto invalidFlags = [](const Column *col) {
            QVector<bool> f(col->rowCount(), false);
            for (const Interval<int> &iv : col->invalidIntervals())
                for (int k = qMax(0, iv.start()); k <= qMin(col->rowCount() - 1, iv.end()); ++k)
                    f[k] = true;
            return f;
        };
        quint32 seed = 4242u;
        auto nextRand = [&seed]() {
            seed = seed * 1664525u + 1013904223u;
            return seed >> 8;
        };

        // (1) one column of each kind with about 1 % empty cells scattered over the rows: reading
        //     it back used to scan every empty cell found so far for each row (12 s for a numeric
        //     column of 100000 rows); values and empty cells are unchanged
        const int N = 100000;
        QElapsedTimer timer;
        const SciDAVis::ColumnMode modes[3] = { SciDAVis::ColumnMode::Numeric,
                                                SciDAVis::ColumnMode::Text,
                                                SciDAVis::ColumnMode::DateTime };
        qint64 msRead[3][2] = {}; // [mode][0: with empty cells, 1: without]
        for (int variant = 0; variant < 6; ++variant) {
            const int m = variant / 2;
            const SciDAVis::ColumnMode mode = modes[m];
            const bool withHoles = variant % 2 == 0;
            Column src(QStringLiteral("src109"), mode);
            const QDateTime t0(QDate(2024, 3, 1), QTime(8, 0, 0));
            QList<Interval<int>> holes;
            QVector<qreal> values(N);
            QStringList texts;
            QList<QDateTime> stamps;
            for (int k = 0; k < N; ++k) {
                const bool hole = nextRand() % 100 == 0 && withHoles;
                if (hole)
                    holes << Interval<int>(k, k);
                values[k] = k * 0.25 + 1.0;
                texts << (hole ? QString() : QStringLiteral("t%1").arg(k));
                stamps << (hole ? QDateTime() : t0.addSecs(k));
            }
            if (mode == SciDAVis::ColumnMode::Numeric)
                src.replaceValues(0, values);
            else if (mode == SciDAVis::ColumnMode::Text)
                src.replaceTexts(0, texts);
            else
                src.replaceDateTimes(0, stamps);
            src.replaceInvalidIntervals(holes);
            const QVector<bool> srcInvalid = invalidFlags(&src);
            CHECK_COND(src.rowCount() == N && srcInvalid.count(true) == holes.size(),
                       "109f: source column " << int(mode) << " has " << srcInvalid.count(true)
                                              << " empty cells, expected " << holes.size());
            const QByteArray xml = saveCol(&src);
            timer.start();
            bool ok = false;
            std::unique_ptr<Column> dst = loadCol(xml, mode, &ok);
            const qint64 ms = timer.elapsed();
            msRead[m][withHoles ? 0 : 1] = ms;
            std::cout << "[INFO] 109f: reading a column (mode " << int(mode) << ") of " << N
                      << " rows with " << holes.size() << " scattered empty cells: " << ms << " ms\n";
            CHECK_COND(ok, "109f: loading column mode " << int(mode) << " failed");
            CHECK_COND(dst->rowCount() == N, "109f: " << dst->rowCount() << " rows after loading");
            CHECK_COND(invalidFlags(dst.get()) == srcInvalid,
                       "109f: empty cells differ after loading (mode " << int(mode) << ")");
            for (int k = 0; k < N; ++k) {
                if (srcInvalid.at(k))
                    continue;
                if (mode == SciDAVis::ColumnMode::Numeric)
                    CHECK_COND(dst->valueAt(k) == src.valueAt(k), "109f: value of row " << k);
                else if (mode == SciDAVis::ColumnMode::Text)
                    CHECK_COND(dst->textAt(k) == src.textAt(k), "109f: text of row " << k);
                else
                    CHECK_COND(dst->dateTimeAt(k) == src.dateTimeAt(k), "109f: date of row " << k);
            }
        }
        // the empty cells add little to the time of reading the column (date/time cells take
        // longer to parse in any case)
        for (int m = 0; m < 3; ++m)
            CHECK_COND(msRead[m][0] < 2 * msRead[m][1] + 500 * kTestTimingScale,
                       "109f: reading a column (mode " << int(modes[m]) << ") with empty cells took "
                                                       << msRead[m][0] << " ms, without "
                                                       << msRead[m][1] << " ms");
        CHECK_COND(msRead[0][0] + msRead[1][0] < 2000 * kTestTimingScale,
                   "109f: reading the numeric and text columns with empty cells took "
                           << msRead[0][0] + msRead[1][0] << " ms");

        // (2) rows out of order, a gap and a repeated row read as before: the gap is empty, the
        //     last occurrence of a row wins (also over an earlier invalid="yes")
        {
            Column empty(QStringLiteral("rows109"), SciDAVis::ColumnMode::Numeric);
            QByteArray xml = saveCol(&empty);
            const QByteArray rows =
                    "<row type=\"TypeDouble\" index=\"0\" invalid=\"no\">1</row>"
                    "<row type=\"TypeDouble\" index=\"2\" invalid=\"yes\">2</row>"
                    "<row type=\"TypeDouble\" index=\"5\" invalid=\"no\">5</row>"
                    "<row type=\"TypeDouble\" index=\"3\" invalid=\"no\">3</row>"
                    "<row type=\"TypeDouble\" index=\"4\" invalid=\"yes\">4</row>"
                    "<row type=\"TypeDouble\" index=\"4\" invalid=\"no\">44</row>";
            const int end = xml.lastIndexOf("</column>");
            CHECK_COND(end > 0, "109f: no </column> in the saved XML");
            xml.insert(end, rows);
            bool ok = false;
            std::unique_ptr<Column> dst = loadCol(xml, SciDAVis::ColumnMode::Numeric, &ok);
            CHECK_COND(ok && dst->rowCount() == 6, "109f: hand-written rows: " << dst->rowCount());
            const QVector<bool> inv = invalidFlags(dst.get());
            CHECK_COND(inv == QVector<bool>({ false, true, true, false, false, false }),
                       "109f: empty cells of the hand-written rows");
            CHECK_COND(dst->valueAt(0) == 1.0 && dst->valueAt(3) == 3.0 && dst->valueAt(4) == 44.0
                               && dst->valueAt(5) == 5.0,
                       "109f: values of the hand-written rows");
        }

        // (3) a project with a table of 20000 rows x 20 columns and 1 % empty cells, masks, a
        //     formula column, text and date/time columns and a number format: opening took 14 s
        //     (3.7 s without the empty cells); everything reads back unchanged
        {
            const int R = 20000;
            const int C = 20;
            // an empty project first: the saved project holds only this table
            QJsonObject r = rpc(QStringLiteral("app.new_project"), QJsonObject{ { "force", true } });
            CHECK_COND(!isErr(r), "109f: new_project: " << errText(r));
            Table *t = w109->newTable(QStringLiteral("O109"), R, C);
            CHECK_COND(t != nullptr && t->numRows() == R && t->numCols() == C, "109f: table O109");
            for (int c = 0; c < C; ++c) {
                Column *col = t->column(c);
                if (c == 17)
                    col->setColumnMode(SciDAVis::ColumnMode::Text);
                else if (c == 18)
                    col->setColumnMode(SciDAVis::ColumnMode::DateTime);
                QList<Interval<int>> holes;
                QVector<qreal> values(R);
                QStringList texts;
                QList<QDateTime> stamps;
                for (int k = 0; k < R; ++k) {
                    const bool hole = nextRand() % 100 == 0;
                    if (hole)
                        holes << Interval<int>(k, k);
                    values[k] = double(nextRand() % 1000000) * 1e-3;
                    texts << QStringLiteral("r%1").arg(k);
                    stamps << QDateTime(QDate(2025, 1, 1), QTime(0, 0)).addSecs(60 * k);
                }
                if (c == 17)
                    col->replaceTexts(0, texts);
                else if (c == 18)
                    col->replaceDateTimes(0, stamps);
                else
                    col->replaceValues(0, values);
                col->replaceInvalidIntervals(holes);
            }
            t->column(0)->setMasked(Interval<int>(100, 199));
            t->column(0)->setMasked(Interval<int>(5000, 5000));
            t->column(3)->setMasked(Interval<int>(10000, 12000));
            static_cast<Double2StringFilter *>(t->column(5)->outputFilter())->setNumericFormat('e');
            static_cast<Double2StringFilter *>(t->column(5)->outputFilter())->setNumDigits(3);
            r = rpc(QStringLiteral("table.set_formula"),
                    QJsonObject{ { "table", "O109" },
                                 { "col", C - 1 },
                                 { "formula", "col(\"1\")*2+col(\"2\")" } });
            CHECK_COND(res(r).value(QStringLiteral("ok")).toBool(), "109f: set_formula: " << errText(r));

            struct ColSnap
            {
                SciDAVis::ColumnMode mode;
                QVector<bool> invalid;
                QStringList cells; // display text of every cell ("" for empty ones)
                QVector<double> values;
                QList<Interval<int>> masks;
                QString formula;
            };
            auto snapshot = [&](Table *tab) {
                QVector<ColSnap> s;
                for (int c = 0; c < tab->numCols(); ++c) {
                    Column *col = tab->column(c);
                    ColSnap cs;
                    cs.mode = col->columnMode();
                    cs.invalid = invalidFlags(col);
                    for (int k = 0; k < col->rowCount(); ++k) {
                        cs.cells << (cs.invalid.at(k) ? QString() : col->asStringColumn()->textAt(k));
                        cs.values << (cs.invalid.at(k) || cs.mode != SciDAVis::ColumnMode::Numeric
                                              ? 0.0
                                              : col->valueAt(k));
                    }
                    cs.masks = col->maskedIntervals();
                    cs.formula = col->formula(0);
                    s.append(cs);
                }
                return s;
            };
            const QVector<ColSnap> before = snapshot(t);
            CHECK_COND(before.at(5).cells.at(0).contains(QLatin1Char('e')),
                       "109f: number format of column 6 not applied: "
                               << before.at(5).cells.at(0).toStdString());

            QTemporaryDir tmp;
            CHECK_COND(tmp.isValid(), "109f: no temporary directory");
            const QString path = tmp.filePath(QStringLiteral("open109.sciprj"));
            r = rpc(QStringLiteral("app.save_project"), QJsonObject{ { "path", path } });
            CHECK_COND(!isErr(r) && res(r).value(QStringLiteral("ok")).toBool(),
                       "109f: save_project: " << errText(r));
            timer.start();
            r = rpc(QStringLiteral("app.open_project"), QJsonObject{ { "path", path }, { "force", true } });
            const qint64 msOpen = timer.elapsed();
            CHECK_COND(!isErr(r) && res(r).value(QStringLiteral("ok")).toBool(),
                       "109f: open_project: " << errText(r));
            std::cout << "[INFO] 109f: opening a project with a table of " << R << " x " << C
                      << " with 1 % empty cells took " << msOpen << " ms\n";
            Table *lt = w109->table(QStringLiteral("O109"));
            CHECK_COND(lt != nullptr && lt->numRows() == R && lt->numCols() == C,
                       "109f: table O109 after opening");
            const QVector<ColSnap> after = snapshot(lt);
            for (int c = 0; c < C; ++c) {
                const ColSnap &a = before.at(c);
                const ColSnap &b = after.at(c);
                CHECK_COND(a.mode == b.mode, "109f: column " << c + 1 << " mode changed");
                CHECK_COND(a.invalid == b.invalid, "109f: column " << c + 1 << " empty cells changed");
                CHECK_COND(a.cells == b.cells, "109f: column " << c + 1 << " cell texts changed");
                CHECK_COND(a.values == b.values, "109f: column " << c + 1 << " values changed");
                CHECK_COND(a.masks.size() == b.masks.size(),
                           "109f: column " << c + 1 << " masks changed");
                for (const Interval<int> &iv : a.masks)
                    CHECK_COND(b.masks.contains(iv), "109f: column " << c + 1 << " lost the mask "
                                                                     << iv.toString().toStdString());
                CHECK_COND(a.formula == b.formula, "109f: column " << c + 1 << " formula changed");
            }
            CHECK_COND(msOpen < 8000 * kTestTimingScale, "109f: opening took " << msOpen << " ms");
        }

        // (4) masks scattered over the rows: each <mask> element was one setMasked command that
        //     copied all the masks read so far (12500 masked runs: 20 s to open a project; 25000:
        //     over 4 minutes and 6.5 GB). The masks of a column are now set in one step.
        {
            const int NM = 25000;
            Column src(QStringLiteral("mask109"), SciDAVis::ColumnMode::Numeric);
            QVector<qreal> values(NM);
            for (int k = 0; k < NM; ++k)
                values[k] = k;
            src.replaceValues(0, values);
            QList<Interval<int>> runs;
            for (int k = 0; k < NM; k += 2)
                runs << Interval<int>(k, k);
            src.replaceMaskedIntervals(runs);
            const QByteArray xml = saveCol(&src);
            timer.start();
            bool ok = false;
            std::unique_ptr<Column> dst = loadCol(xml, SciDAVis::ColumnMode::Numeric, &ok);
            const qint64 msMasks = timer.elapsed();
            std::cout << "[INFO] 109f: reading a column of " << NM << " rows with " << runs.size()
                      << " masked runs: " << msMasks << " ms\n";
            CHECK_COND(ok && dst->rowCount() == NM, "109f: loading the masked column failed");
            QList<Interval<int>> got = dst->maskedIntervals();
            std::sort(got.begin(), got.end(), [](const Interval<int> &a, const Interval<int> &b) {
                return a.start() < b.start();
            });
            CHECK_COND(got == runs,
                       "109f: masks after loading: " << got.size() << " runs, expected "
                                                     << runs.size());
            CHECK_COND(dst->valueAt(NM - 1) == NM - 1 && dst->invalidIntervals().isEmpty(),
                       "109f: values of the masked column");
            CHECK_COND(msMasks < 1500 * kTestTimingScale,
                       "109f: reading 12500 masked runs took " << msMasks << " ms");

            // <mask> elements out of order, overlapping, touching and repeated (hand-written,
            // also after the rows) read as their union, as before
            Column plain(QStringLiteral("maskx109"), SciDAVis::ColumnMode::Numeric);
            plain.replaceValues(0, QVector<qreal>(30, 1.0));
            QByteArray hx = saveCol(&plain);
            const int end = hx.lastIndexOf("</column>");
            CHECK_COND(end > 0, "109f: no </column> in the saved XML");
            hx.insert(end,
                      "<mask start_row=\"20\" end_row=\"22\"/>"
                      "<mask start_row=\"8\" end_row=\"12\"/>"
                      "<mask start_row=\"10\" end_row=\"14\"/>"
                      "<mask start_row=\"15\" end_row=\"15\"/>"
                      "<mask start_row=\"2\" end_row=\"3\"/>"
                      "<mask start_row=\"21\" end_row=\"21\"/>"
                      "<mask start_row=\"40\" end_row=\"41\"/>");
            std::unique_ptr<Column> hd = loadCol(hx, SciDAVis::ColumnMode::Numeric, &ok);
            CHECK_COND(ok && hd->rowCount() == 30, "109f: hand-written masks: loading failed");
            QVector<bool> mflags(45, false);
            for (int k = 0; k < 45; ++k)
                mflags[k] = hd->isMasked(k);
            QVector<bool> want(45, false);
            for (int k : { 2, 3, 8, 9, 10, 11, 12, 13, 14, 15, 20, 21, 22, 40, 41 })
                want[k] = true;
            CHECK_COND(mflags == want, "109f: hand-written masks read differently");
        }
        std::cout << "[PASS] 109f: columns with scattered empty cells are read quickly and "
                     "unchanged\n";
    }

    // ---- 109g: workbook.rename refuses the name of another window ----
    {
        auto bookNames = [&]() {
            QStringList out;
            const QJsonArray books = res(rpc(QString::fromLatin1("workbook.list"), QJsonObject{}))
                                             .value(QString::fromLatin1("workbooks"))
                                             .toArray();
            for (const QJsonValue &v : books)
                out << v.toObject().value(QString::fromLatin1("name")).toString();
            return out;
        };
        CHECK_COND(!isErr(rpc(QStringLiteral("table.create"),
                              QJsonObject{ { "name", "T109G" }, { "rows", 3 }, { "cols", 2 } })),
                   "109g: table T109G");
        CHECK_COND(!isErr(rpc(QStringLiteral("table.set_data_dict"),
                              QJsonObject{ { "table", "T109G" },
                                           { "data", QJsonObject{ { "1", numbers({ 1, 2, 3 }) },
                                                                  { "2", numbers({ 4, 5, 7 }) } } } })),
                   "109g: data of T109G");
        CHECK_COND(!isErr(rpc(QStringLiteral("plot.xy"),
                              QJsonObject{ { "table", "T109G" },
                                           { "x_col", "1" },
                                           { "y_cols", QJsonArray{ "2" } },
                                           { "graph_name", "G109G" } })),
                   "109g: graph G109G");
        CHECK_COND(!isErr(rpc(QStringLiteral("table.to_matrix"),
                              QJsonObject{ { "table", "T109G" }, { "name", "M109G" } })),
                   "109g: matrix M109G");
        CHECK_COND(!isErr(rpc(QStringLiteral("workbook.create"),
                              QJsonObject{ { "name", "WB109G" }, { "sheets", 2 } })),
                   "109g: workbook WB109G");
        for (const char *taken : { "T109G", "G109G", "M109G" }) {
            const QJsonObject r = rpc(QStringLiteral("workbook.rename"),
                                      QJsonObject{ { "book", "WB109G" }, { "new_name", taken } });
            std::cout << "[INFO] 109g: workbook.rename to " << taken << " -> "
                      << (isErr(r) ? errText(r) : std::string("accepted")) << "\n";
            CHECK_COND(isErr(r) && QString::fromStdString(errText(r)).contains(QLatin1String(taken)),
                       "109g: workbook.rename accepted the name of the window " << taken);
            CHECK_COND(bookNames().contains(QStringLiteral("WB109G"))
                               && !bookNames().contains(QLatin1String(taken)),
                       "109g: the refused rename to " << taken << " changed the workbooks: "
                                                      << bookNames().join(QStringLiteral(", ")).toStdString());
        }
        // a free name is taken; a workbook made from a worksheet may take that sheet's name again
        CHECK_COND(!isErr(rpc(QStringLiteral("workbook.rename"),
                              QJsonObject{ { "book", "WB109G" }, { "new_name", "WB109G2" } })),
                   "109g: workbook.rename to a free name failed");
        CHECK_COND(!isErr(rpc(QStringLiteral("table.create"),
                              QJsonObject{ { "name", "S109G" }, { "rows", 3 }, { "cols", 2 } })),
                   "109g: table S109G");
        CHECK_COND(!isErr(rpc(QStringLiteral("workbook.create"),
                              QJsonObject{ { "tables", QJsonArray{ "S109G" } } })),
                   "109g: workbook of S109G");
        CHECK_COND(bookNames().contains(QStringLiteral("S109G")),
                   "109g: the workbook of S109G is not named after it: "
                           << bookNames().join(QStringLiteral(", ")).toStdString());
        CHECK_COND(!isErr(rpc(QStringLiteral("workbook.rename"),
                              QJsonObject{ { "book", "S109G" }, { "new_name", "B109G" } })),
                   "109g: renaming the workbook of S109G");
        const QJsonObject back = rpc(QStringLiteral("workbook.rename"),
                                     QJsonObject{ { "book", "B109G" }, { "new_name", "S109G" } });
        CHECK_COND(!isErr(back), "109g: the workbook could not take back the name of its own sheet: "
                                         << errText(back));
        std::cout << "[PASS] 109g: workbook.rename refuses the names of other windows\n";

        // ---- 109h: workbook.create with a name follows the same rule ----
        const int booksBefore = bookNames().size();
        for (const char *taken : { "T109G", "G109G", "M109G" }) {
            const QJsonObject r = rpc(QStringLiteral("workbook.create"),
                                      QJsonObject{ { "name", taken }, { "sheets", 1 } });
            std::cout << "[INFO] 109h: workbook.create named " << taken << " -> "
                      << (isErr(r) ? errText(r) : std::string("created")) << "\n";
            CHECK_COND(isErr(r) && QString::fromStdString(errText(r)).contains(QLatin1String(taken)),
                       "109h: workbook.create accepted the name of the window " << taken);
            CHECK_COND(bookNames().size() == booksBefore,
                       "109h: the refused workbook.create named " << taken << " made a workbook: "
                               << bookNames().join(QStringLiteral(", ")).toStdString());
        }
        CHECK_COND(!isErr(rpc(QStringLiteral("table.create"),
                              QJsonObject{ { "name", "U109G" }, { "rows", 3 }, { "cols", 2 } })),
                   "109h: table U109G");
        CHECK_COND(isErr(rpc(QStringLiteral("workbook.create"),
                             QJsonObject{ { "name", "T109G" }, { "tables", QJsonArray{ "U109G" } } })),
                   "109h: workbook.create of U109G took the name of the table T109G");
        // the name of a worksheet it is made from, and the default names, are kept
        CHECK_COND(!isErr(rpc(QStringLiteral("workbook.create"),
                              QJsonObject{ { "name", "U109G" }, { "tables", QJsonArray{ "U109G" } } })),
                   "109h: workbook.create named after its own worksheet failed");
        CHECK_COND(!isErr(rpc(QStringLiteral("workbook.create"), QJsonObject{ { "sheets", 1 } })),
                   "109h: workbook.create without a name failed");
        CHECK_COND(bookNames().contains(QStringLiteral("U109G"))
                           && bookNames().size() == booksBefore + 2,
                   "109h: workbooks after the allowed creations: "
                           << bookNames().join(QStringLiteral(", ")).toStdString());
        std::cout << "[PASS] 109h: workbook.create refuses the names of other windows\n";

        // ---- 109i: app.rename_window refuses the name of a workbook ----
        // (the other way round of 109g / 109h: a table, graph or matrix took the name of a
        // workbook, which then answered to the same name as that window)
        for (const char *win : { "T109G", "G109G", "M109G" }) {
            const QJsonObject r = rpc(QStringLiteral("app.rename_window"),
                                      QJsonObject{ { "old_name", win }, { "new_name", "WB109G2" } });
            std::cout << "[INFO] 109i: app.rename_window " << win << " -> WB109G2: "
                      << (isErr(r) ? errText(r) : std::string("accepted")) << "\n";
            CHECK_COND(isErr(r), "109i: app.rename_window gave " << win
                                                                 << " the name of the workbook WB109G2");
            CHECK_COND(w109->window(QString::fromLatin1(win)) != nullptr,
                       "109i: the refused rename of " << win << " changed its name");
        }
        // the dialog and the project explorer go through ApplicationWindow::renameWindow
        MyWidget *t109g = w109->window(QStringLiteral("T109G"));
        CHECK_COND(t109g && !w109->renameWindow(t109g, QStringLiteral("WB109G2"))
                           && t109g->name() == QStringLiteral("T109G"),
                   "109i: renameWindow gave T109G the name of the workbook WB109G2");
        // a worksheet may take the name of its own workbook (as the workbook may take the name of
        // its own worksheet, 109g)
        QString sheetOfWb;
        {
            const QJsonArray books = res(rpc(QString::fromLatin1("workbook.list"), QJsonObject{}))
                                             .value(QString::fromLatin1("workbooks"))
                                             .toArray();
            for (const QJsonValue &v : books) {
                const QJsonObject b = v.toObject();
                if (b.value(QStringLiteral("name")).toString() == QStringLiteral("WB109G2")) {
                    const QJsonArray sheets = b.value(QStringLiteral("sheets")).toArray();
                    if (!sheets.isEmpty())
                        sheetOfWb = sheets.at(0).toObject().value(QStringLiteral("table")).toString();
                }
            }
        }
        CHECK_COND(!sheetOfWb.isEmpty(), "109i: no worksheet in WB109G2");
        const QJsonObject own = rpc(QStringLiteral("app.rename_window"),
                                    QJsonObject{ { "old_name", sheetOfWb }, { "new_name", "WB109G2" } });
        CHECK_COND(!isErr(own), "109i: a worksheet of WB109G2 could not take the name of its workbook: "
                                        << errText(own));
        std::cout << "[PASS] 109i: app.rename_window refuses the names of workbooks\n";

        // ---- 109j: new windows do not take the name of a workbook ----
        // table.create / matrix.create / plot.* with a name that a workbook has get "name-2" and
        // keep the name as their label, as with the name of another window (they took the name);
        // the default names of new windows skip the names of workbooks too
        CHECK_COND(!isErr(rpc(QStringLiteral("workbook.create"),
                              QJsonObject{ { "name", "WB109J" }, { "sheets", 1 } }))
                           && bookNames().contains(QStringLiteral("WB109J"))
                           && w109->window(QStringLiteral("WB109J")) == nullptr,
                   "109j: workbook WB109J");
        auto createdName = [&](const QJsonObject &r) {
            const QJsonObject o = res(r);
            return o.value(QStringLiteral("name")).toString();
        };
        const QJsonObject tr109j = rpc(QStringLiteral("table.create"),
                                       QJsonObject{ { "name", "WB109J" }, { "rows", 3 }, { "cols", 2 } });
        CHECK_COND(!isErr(tr109j), "109j: table.create: " << errText(tr109j));
        const QString tName = createdName(tr109j);
        std::cout << "[INFO] 109j: table.create named WB109J -> " << tName.toStdString() << "\n";
        CHECK_COND(tName != QStringLiteral("WB109J") && w109->window(QStringLiteral("WB109J")) == nullptr,
                   "109j: table.create took the name of the workbook WB109J");
        CHECK_COND(w109->window(tName) && w109->window(tName)->windowLabel() == QStringLiteral("WB109J"),
                   "109j: the table " << tName.toStdString() << " does not keep WB109J as its label");
        const QJsonObject mr109j = rpc(QStringLiteral("matrix.create"),
                                       QJsonObject{ { "name", "WB109J" }, { "rows", 3 }, { "cols", 3 } });
        CHECK_COND(!isErr(mr109j), "109j: matrix.create: " << errText(mr109j));
        const QString mName = createdName(mr109j);
        std::cout << "[INFO] 109j: matrix.create named WB109J -> " << mName.toStdString() << "\n";
        CHECK_COND(mName != QStringLiteral("WB109J") && w109->window(QStringLiteral("WB109J")) == nullptr,
                   "109j: matrix.create took the name of the workbook WB109J");
        CHECK_COND(w109->window(mName) && w109->window(mName)->windowLabel() == QStringLiteral("WB109J"),
                   "109j: the matrix " << mName.toStdString() << " does not keep WB109J as its label");
        const QJsonObject pr109j = rpc(QStringLiteral("plot.xy"),
                                       QJsonObject{ { "table", "T109G" },
                                                    { "x_col", "1" },
                                                    { "y_cols", QJsonArray{ "2" } },
                                                    { "graph_name", "WB109J" } });
        CHECK_COND(!isErr(pr109j), "109j: plot.xy: " << errText(pr109j));
        std::cout << "[INFO] 109j: plot.xy graph_name WB109J -> "
                  << res(pr109j).value(QStringLiteral("graph")).toString().toStdString() << "\n";
        CHECK_COND(w109->window(QStringLiteral("WB109J")) == nullptr,
                   "109j: plot.xy took the name of the workbook WB109J");
        // default names: a workbook with the name the next new worksheet would get
        const QString nextTable = w109->generateUniqueName(QStringLiteral("Table"));
        CHECK_COND(!isErr(rpc(QStringLiteral("workbook.rename"),
                              QJsonObject{ { "book", "WB109J" }, { "new_name", nextTable } }))
                           && bookNames().contains(nextTable),
                   "109j: renaming WB109J to " << nextTable.toStdString());
        const QString nextNow = w109->generateUniqueName(QStringLiteral("Table"));
        std::cout << "[INFO] 109j: default name next to the workbook " << nextTable.toStdString()
                  << ": " << nextNow.toStdString() << "\n";
        CHECK_COND(nextNow != nextTable, "109j: the default name of a new window is the name of the workbook "
                                                 << nextTable.toStdString());
        Table *dt = w109->newTable();
        CHECK_COND(dt && dt->name() != nextTable,
                   "109j: a new worksheet took the name of the workbook " << nextTable.toStdString());
        std::cout << "[PASS] 109j: new windows do not take the names of workbooks\n";
    }

    std::cout << "[PASS] Suite 109: worksheet formula references and masks\n";
    return 0;
}
