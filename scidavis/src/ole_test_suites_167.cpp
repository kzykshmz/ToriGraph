/***************************************************************************
    File                 : ole_test_suites_167.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 167: texts left in numeric cells
                           give way to values written later (D1-01), every
                           conversion to Text keeps them with Undo (D1-02),
                           positional formula references survive inserted
                           default-named columns (D1-03), and Set Matrix
                           Values with one clicked cell fills the matrix
                           (D1-04).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Matrix.h"
#include "PythonAutomationServer.h"
#include "Table.h"
#include "core/column/Column.h"
#include "future/table/TableModel.h"
#include "future/table/TableView.h"
#include "future/table/future_Table.h"

#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QMetaObject>
#include <QTableView>
#include <QToolButton>
#include <QUndoStack>
#include <cmath>
#include <iostream>

namespace {

int g167Failures = 0;

#define CHECK167(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 167" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g167Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct AppWinGuard167
{
    ApplicationWindow *app = nullptr;
    QVariant prevNonInteractive;
    QVariant prevOriginStyle;
    bool prevQuitOnLast = true;
    explicit AppWinGuard167(ApplicationWindow *w)
        : app(w),
          prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevOriginStyle(qApp->property("_tg_origin_pro_ui_style")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        if (app) {
            app->setHeadlessMode(true);
            app->applyUserSettings();
            app->confirmCloseTable = false;
            app->confirmCloseMatrix = false;
            app->confirmClosePlot2D = false;
            app->confirmClosePlot3D = false;
            app->confirmCloseFolder = false;
            app->confirmCloseNotes = false;
        }
    }
    ~AppWinGuard167()
    {
        if (app) {
            app->savedProject();
            app->setOleEmbeddedMode(true);
            delete app;
            app = nullptr;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        qApp->setProperty("_tg_origin_pro_ui_style", prevOriginStyle);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

void pump167(int ms = 25)
{
    QCoreApplication::processEvents(QEventLoop::AllEvents, ms);
}

TableModel *modelOf167(Table *t)
{
    QTableView *tv = t ? t->findChild<QTableView *>() : nullptr;
    return tv ? qobject_cast<TableModel *>(tv->model()) : nullptr;
}

QString shown167(TableModel *m, int row, int col)
{
    return m ? m->data(m->index(row, col), Qt::DisplayRole).toString() : QString();
}

QJsonObject callRpc167(PythonAutomationServer &srv, const QString &method,
                       const QJsonObject &params)
{
    QJsonObject req;
    req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    req[QStringLiteral("id")] = 1;
    req[QStringLiteral("method")] = method;
    req[QStringLiteral("params")] = params;
    return srv.handleRpcRequest(req);
}

//! Table of 3 rows: column 1 holds 10, 20, 30 and the text \a text left in row \a row.
Table *makeMixedTable167(ApplicationWindow *w, const QString &name, int row, const QString &text)
{
    Table *t = w->newTable(name, 3, 2);
    for (int r = 0; r < 3; ++r) {
        t->setCell(r, 0, double(r + 1));
        t->setCell(r, 1, double((r + 1) * 10));
    }
    TableModel *m = modelOf167(t);
    if (m)
        m->setData(m->index(row, 1), text, Qt::EditRole);
    return t;
}

QToolButton *labelRoleButton167(Table *t)
{
    const QList<QToolButton *> buttons = t->findChildren<QToolButton *>();
    for (QToolButton *b : buttons) {
        if (b->property("wsRoleBtn").toBool()
            && (b->text() == QStringLiteral("Label")
                || b->text() == QCoreApplication::translate("TableView", "Label")))
            return b;
    }
    return nullptr;
}

} // namespace

int runSuite167MixedTextFormulaRefsMatrixValues(ApplicationWindow *)
{
    std::cout << "Running Suite 167: mixed cell text vs values, Text conversion Undo, "
                 "positional formula references, Set Matrix Values (D1-01..D1-04)..."
              << std::endl;
    g167Failures = 0;

    // ---- 167a (D1-01): a value written over a text left in a numeric cell is shown ----
    {
        AppWinGuard167 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        pump167();

        // (1) "abc" then "=1+1" in the same cell (B3)
        Table *t = makeMixedTable167(w, QStringLiteral("D1aFormula"), 2, QStringLiteral("abc"));
        TableModel *m = modelOf167(t);
        CHECK167(m != nullptr, "a: TableModel missing");
        Column *b = t->column(1);
        QUndoStack *us = t->d_future_table->undoStack();
        CHECK167(b->columnMode() == SciDAVis::ColumnMode::Numeric
                         && future::Table::mixedCellText(b, 2) == QStringLiteral("abc")
                         && shown167(m, 2, 1) == QStringLiteral("abc"),
                 "a: 'abc' must be kept as the text of an empty numeric cell");
        CHECK167(m->setData(m->index(2, 1), QStringLiteral("=1+1"), Qt::EditRole),
                 "a: '=1+1' must be accepted");
        pump167();
        CHECK167(!b->isInvalid(2) && std::abs(b->valueAt(2) - 2.0) < 1e-12,
                 "a: '=1+1' must give the value 2");
        CHECK167(shown167(m, 2, 1) == QStringLiteral("2"),
                 "a: the cell must show 2, not the text 'abc' left before (got '"
                         + shown167(m, 2, 1).toStdString() + "')");
        CHECK167(!future::Table::hasMixedCellText(b, 2),
                 "a: the formula must remove the text left in the cell");
        us->undo();
        pump167();
        CHECK167(b->isInvalid(2) && future::Table::mixedCellText(b, 2) == QStringLiteral("abc")
                         && shown167(m, 2, 1) == QStringLiteral("abc"),
                 "a: Undo of the formula must bring back 'abc'");

        // (2) the column formula (Set Column Values) over a text left in a cell
        t->setCommand(1, QStringLiteral("i*100"));
        t->recalculate(1, false);
        pump167();
        CHECK167(!b->isInvalid(2) && std::abs(b->valueAt(2) - 300.0) < 1e-9
                         && shown167(m, 2, 1) == QStringLiteral("300")
                         && !future::Table::hasMixedCellText(b, 2),
                 "a: Set Column Values must show 300 in B3 and drop 'abc' (got '"
                         + shown167(m, 2, 1).toStdString() + "')");

        // (3) RPC table.set_column_data with numbers
        Table *t3 = makeMixedTable167(w, QStringLiteral("D1aRpc"), 1, QStringLiteral("BelowDL"));
        TableModel *m3 = modelOf167(t3);
        Column *b3 = t3->column(1);
        PythonAutomationServer srv(w);
        const QJsonObject resp = callRpc167(
                srv, QStringLiteral("table.set_column_data"),
                QJsonObject{ { QStringLiteral("table"), t3->name() },
                             { QStringLiteral("col"), 1 },
                             { QStringLiteral("data"), QJsonArray{ 1.5, 2.5, 3.5 } } });
        pump167();
        CHECK167(resp.contains(QStringLiteral("result")), "a: table.set_column_data failed");
        CHECK167(!b3->isInvalid(1) && std::abs(b3->valueAt(1) - 2.5) < 1e-12
                         && shown167(m3, 1, 1) == QStringLiteral("2.5")
                         && !future::Table::hasMixedCellText(b3, 1),
                 "a: table.set_column_data must show 2.5 in B2 and drop 'BelowDL' (got '"
                         + shown167(m3, 1, 1).toStdString() + "')");
        t3->d_future_table->undoStack()->undo();
        pump167();
        CHECK167(future::Table::mixedCellText(b3, 1) == QStringLiteral("BelowDL")
                         && shown167(m3, 1, 1) == QStringLiteral("BelowDL"),
                 "a: Undo of table.set_column_data must bring back 'BelowDL'");

        // (4) fill down: 10 from B1 over 'abc' in B3
        Table *t4 = makeMixedTable167(w, QStringLiteral("D1aFill"), 2, QStringLiteral("abc"));
        TableModel *m4 = modelOf167(t4);
        Column *b4 = t4->column(1);
        t4->setCellsSelected(0, 1, 2, 1);
        t4->fillSelectionDown();
        pump167();
        CHECK167(!b4->isInvalid(2) && std::abs(b4->valueAt(2) - 10.0) < 1e-12
                         && shown167(m4, 2, 1) == QStringLiteral("10")
                         && !future::Table::hasMixedCellText(b4, 2),
                 "a: fill down must show 10 in B3 and drop 'abc' (got '"
                         + shown167(m4, 2, 1).toStdString() + "')");
        t4->d_future_table->undoStack()->undo();
        pump167();
        CHECK167(shown167(m4, 2, 1) == QStringLiteral("abc"),
                 "a: Undo of fill down must bring back 'abc'");

        // (5) a text left in a row that holds a value again (an older file, a path that does
        // not clean up) is not shown, and Column Properties > Text keeps the value
        Table *t5 = w->newTable(QStringLiteral("D1aStale"), 3, 2);
        for (int r = 0; r < 3; ++r)
            t5->setCell(r, 1, double(r + 1));
        TableModel *m5 = modelOf167(t5);
        Column *b5 = t5->column(1);
        future::Table::setMixedCellText(b5, 1, QStringLiteral("stale"));
        b5->setInvalid(2, true); // B3 empty
        future::Table::setMixedCellText(b5, 2, QStringLiteral("n.d."));
        CHECK167(shown167(m5, 1, 1) == QStringLiteral("2"),
                 "a: a row with a value must show the value, not a text left in it (got '"
                         + shown167(m5, 1, 1).toStdString() + "')");
        CHECK167(shown167(m5, 2, 1) == QStringLiteral("n.d."),
                 "a: an empty row must show the text left in it");
        t5->setCellsSelected(0, 1, 2, 1);
        t5->d_future_table->setCurrentColumn(1);
        QComboBox *typeBox = t5->findChild<QComboBox *>(QStringLiteral("type_box"));
        CHECK167(typeBox != nullptr, "a: Column Properties type box missing");
        if (typeBox) {
            typeBox->setCurrentIndex(typeBox->findData(int(SciDAVis::ColumnMode::Text)));
            pump167();
            QMetaObject::invokeMethod(t5, "applyType", Qt::DirectConnection);
            pump167();
            CHECK167(b5->columnMode() == SciDAVis::ColumnMode::Text,
                     "a: Column Properties must make the column Text");
            CHECK167(b5->textAt(1) == QStringLiteral("2"),
                     "a: Text conversion must keep the value 2 of B2, not the text left in it "
                     "(got '" + b5->textAt(1).toStdString() + "')");
            CHECK167(b5->textAt(2) == QStringLiteral("n.d.") && !b5->isInvalid(2),
                     "a: Text conversion must make the text left in empty B3 its text");
        }
    }

    // ---- 167b (D1-02): every conversion to Text keeps the texts with Undo ----
    {
        AppWinGuard167 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        pump167();
        PythonAutomationServer srv(w);

        auto checkConverted = [&](Table *t, const char *what) {
            Column *b = t->column(1);
            CHECK167(b->columnMode() == SciDAVis::ColumnMode::Text,
                     std::string("b: ") + what + " must make the column Text");
            CHECK167(b->textAt(1) == QStringLiteral("BelowDL") && !b->isInvalid(1),
                     std::string("b: ") + what + " must keep 'BelowDL' as the text of B2 (got '"
                             + b->textAt(1).toStdString() + "')");
            CHECK167(b->textAt(0) == QStringLiteral("10") && b->textAt(2) == QStringLiteral("30"),
                     std::string("b: ") + what + " must keep the numbers as text");
        };
        auto checkUndone = [&](Table *t, const char *what) {
            Column *b = t->column(1);
            TableModel *m = modelOf167(t);
            CHECK167(b->columnMode() == SciDAVis::ColumnMode::Numeric,
                     std::string("b: Undo of ") + what + " must bring back the numeric column");
            CHECK167(future::Table::mixedCellText(b, 1) == QStringLiteral("BelowDL")
                             && shown167(m, 1, 1) == QStringLiteral("BelowDL"),
                     std::string("b: Undo of ") + what + " must bring back 'BelowDL' (shown '"
                             + shown167(m, 1, 1).toStdString() + "')");
            CHECK167(std::abs(b->valueAt(0) - 10.0) < 1e-12 && std::abs(b->valueAt(2) - 30.0) < 1e-12,
                     std::string("b: Undo of ") + what + " must keep the numbers");
        };

        // (1) the Label role button of the worksheet bar
        {
            Table *t = makeMixedTable167(w, QStringLiteral("D1bLabel"), 1, QStringLiteral("BelowDL"));
            t->setCellsSelected(0, 1, 2, 1);
            t->d_future_table->setCurrentColumn(1);
            QToolButton *btn = labelRoleButton167(t);
            CHECK167(btn != nullptr, "b: Label role button missing");
            if (btn) {
                btn->click();
                pump167();
                checkConverted(t, "the Label role button");
                t->d_future_table->undoStack()->undo();
                pump167();
                checkUndone(t, "the Label role button");
            }
        }
        // (2) RPC table.set_column_meta mode text
        {
            Table *t = makeMixedTable167(w, QStringLiteral("D1bMetaText"), 1, QStringLiteral("BelowDL"));
            const QJsonObject resp = callRpc167(
                    srv, QStringLiteral("table.set_column_meta"),
                    QJsonObject{ { QStringLiteral("table"), t->name() },
                                 { QStringLiteral("col"), 1 },
                                 { QStringLiteral("mode"), QStringLiteral("text") } });
            pump167();
            CHECK167(resp.contains(QStringLiteral("result")), "b: set_column_meta mode failed");
            checkConverted(t, "set_column_meta mode=text");
            t->d_future_table->undoStack()->undo();
            pump167();
            checkUndone(t, "set_column_meta mode=text");
        }
        // (3) RPC table.set_column_meta plot_designation label
        {
            Table *t = makeMixedTable167(w, QStringLiteral("D1bMetaLabel"), 1, QStringLiteral("BelowDL"));
            const QJsonObject resp = callRpc167(
                    srv, QStringLiteral("table.set_column_meta"),
                    QJsonObject{ { QStringLiteral("table"), t->name() },
                                 { QStringLiteral("col"), 1 },
                                 { QStringLiteral("plot_designation"), QStringLiteral("label") } });
            pump167();
            CHECK167(resp.contains(QStringLiteral("result")), "b: set_column_meta label failed");
            checkConverted(t, "set_column_meta plot_designation=label");
            t->d_future_table->undoStack()->undo();
            pump167();
            checkUndone(t, "set_column_meta plot_designation=label");
        }
    }

    // ---- 167c (D1-03): positional references and an inserted default-named column ----
    {
        AppWinGuard167 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        pump167();

        // [Time, Signal, C]: only C keeps its default name. col(B) and col(A) read positions.
        Table *t = w->newTable(QStringLiteral("D1cInsert"), 3, 3);
        t->setColName(0, QStringLiteral("Time"));
        t->setColName(1, QStringLiteral("Signal"));
        t->setColName(2, QStringLiteral("C"));
        for (int r = 0; r < 3; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, double((r + 1) * 10));
        }
        const QString original = QStringLiteral("col(B)*2 + col(A)");
        t->setCommand(2, original);
        CHECK167(t->recalculate(2, false) && std::abs(t->cell(0, 2) - 21.0) < 1e-9
                         && std::abs(t->cell(2, 2) - 63.0) < 1e-9,
                 "c: initial col(B)*2 + col(A) must read Signal and Time");
        QUndoStack *us = t->d_future_table->undoStack();
        const int undoIdx = us->index();

        // An empty column before Signal: it gets the default name "D", the table becomes
        // [Time, D, Signal, C].
        t->insertCols(1, 1);
        pump167();
        CHECK167(t->numCols() == 4 && t->column(3)->name() == QStringLiteral("C")
                         && t->column(2)->name() == QStringLiteral("Signal")
                         && t->column(1)->name() == QStringLiteral("D"),
                 "c: insert must give [Time, D, Signal, C] (got column 1 '"
                         + t->column(1)->name().toStdString() + "')");
        const QString rewritten = t->column(3)->formula(0);
        CHECK167(rewritten.contains(QStringLiteral("col(\"Signal\")"))
                         && rewritten.contains(QStringLiteral("col(\"Time\")")),
                 "c: positional references must name the columns after the insert (got '"
                         + rewritten.toStdString() + "')");
        CHECK167(!rewritten.contains(QStringLiteral("col(C)"))
                         && !rewritten.contains(QStringLiteral("col(\"C\")")),
                 "c: the rewritten formula must not read column C itself");
        CHECK167(t->recalculate(3, false) && std::abs(t->cell(0, 3) - 21.0) < 1e-9
                         && std::abs(t->cell(1, 3) - 42.0) < 1e-9
                         && std::abs(t->cell(2, 3) - 63.0) < 1e-9,
                 "c: after the insert C must still be Signal*2 + Time");

        while (us->index() > undoIdx && us->canUndo())
            us->undo();
        pump167();
        CHECK167(t->numCols() == 3 && t->column(2)->formula(0) == original,
                 "c: Undo of the insert must restore the formula text (got '"
                         + t->column(2)->formula(0).toStdString() + "')");
        CHECK167(t->recalculate(2, false) && std::abs(t->cell(1, 2) - 42.0) < 1e-9,
                 "c: after Undo the formula must read Signal and Time");

        // Removing a column: [Time, Spare, Signal, C] with col(3) (Signal) and col(A)
        Table *t2 = w->newTable(QStringLiteral("D1cRemove"), 3, 4);
        t2->setColName(0, QStringLiteral("Time"));
        t2->setColName(1, QStringLiteral("Spare"));
        t2->setColName(2, QStringLiteral("Signal"));
        t2->setColName(3, QStringLiteral("C"));
        for (int r = 0; r < 3; ++r) {
            t2->setCell(r, 0, double(r + 1));
            t2->setCell(r, 1, 1000.0);
            t2->setCell(r, 2, double((r + 1) * 10));
        }
        const QString original2 = QStringLiteral("col(3)*2 + col(A)");
        t2->setCommand(3, original2);
        CHECK167(t2->recalculate(3, false) && std::abs(t2->cell(1, 3) - 42.0) < 1e-9,
                 "c: initial col(3)*2 + col(A) must read Signal and Time");
        QUndoStack *us2 = t2->d_future_table->undoStack();
        const int undoIdx2 = us2->index();
        t2->d_future_table->removeColumns(1, 1);
        pump167();
        const QString rewritten2 = t2->column(2)->formula(0);
        CHECK167(t2->numCols() == 3 && rewritten2.contains(QStringLiteral("col(\"Signal\")")),
                 "c: removing Spare must name Signal in the formula (got '"
                         + rewritten2.toStdString() + "')");
        CHECK167(t2->recalculate(2, false) && std::abs(t2->cell(2, 2) - 63.0) < 1e-9,
                 "c: after removing Spare C must still be Signal*2 + Time");
        while (us2->index() > undoIdx2 && us2->canUndo())
            us2->undo();
        pump167();
        CHECK167(t2->numCols() == 4 && t2->column(3)->formula(0) == original2
                         && t2->recalculate(3, false) && std::abs(t2->cell(0, 3) - 21.0) < 1e-9,
                 "c: Undo of the removal must restore the formula and its values");
    }

    // ---- 167d (D1-04): Set Matrix Values with one clicked cell fills the matrix ----
    {
        AppWinGuard167 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;
        Matrix *mx = w->newMatrix(QStringLiteral("D1dMatrix"), 3, 3);
        CHECK167(mx != nullptr, "d: newMatrix failed");
        if (mx) {
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 3; ++c)
                    mx->setCell(r, c, 0.0);
            mx->setCellSelected(1, 1);
            pump167();
            mx->setFormula(QStringLiteral("i*10+j"));
            CHECK167(mx->recalculate(), "d: recalculate failed");
            pump167();
            bool allFilled = true;
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 3; ++c)
                    if (std::abs(mx->cell(r, c) - double((r + 1) * 10 + (c + 1))) > 1e-9)
                        allFilled = false;
            CHECK167(allFilled, "d: one clicked cell must fill the whole matrix (cell(0,0) = "
                                        + std::to_string(mx->cell(0, 0)) + ")");

            // a real selection of two cells still limits the formula to them
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 3; ++c)
                    mx->setCell(r, c, 0.0);
            mx->setCellsSelected(0, 0, 0, 1);
            pump167();
            mx->setFormula(QStringLiteral("100"));
            CHECK167(mx->recalculate(), "d: recalculate of the selection failed");
            pump167();
            CHECK167(std::abs(mx->cell(0, 0) - 100.0) < 1e-9
                             && std::abs(mx->cell(0, 1) - 100.0) < 1e-9
                             && std::abs(mx->cell(0, 2)) < 1e-9
                             && std::abs(mx->cell(2, 2)) < 1e-9,
                     "d: a selection of two cells must get the values only there");
        }
    }

    if (g167Failures > 0) {
        std::cerr << "Suite 167 FAILED (" << g167Failures << " checks)" << std::endl;
        return 1;
    }
    std::cout << "Suite 167 PASS" << std::endl;
    return 0;
}
