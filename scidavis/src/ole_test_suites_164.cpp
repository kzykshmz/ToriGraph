#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "FitDialog.h"
#include "Graph.h"
#include "ImportASCIIDialog.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "PolynomFitDialog.h"
#include "PythonAutomationServer.h"
#include "RecalcEngine.h"
#include "Table.h"
#include "Workbook.h"
#include "XlsxImport.h"
#include "core/Project.h"
#include "core/column/Column.h"
#include "core/datatypes/Double2StringFilter.h"
#include "future/core/datatypes/DateTime2StringFilter.h"
#include "future/matrix/future_Matrix.h"
#include "future/table/AsciiTableImportFilter.h"
#include "future/table/TableModel.h"
#include "future/table/TableView.h"
#include "future/table/future_Table.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLocalSocket>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QTableView>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QUndoStack>

#include <cmath>
#include <iostream>

#define CHECK164(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "Suite 164 FAIL: " << msg << " (line " << __LINE__ << ")" << std::endl;   \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

namespace {
struct AppWinGuard164
{
    ApplicationWindow *app = nullptr;
    QVariant prevNonInteractive;
    QVariant prevOriginStyle;
    bool prevQuitOnLast = true;
    explicit AppWinGuard164(ApplicationWindow *w)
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
    ~AppWinGuard164()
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

void pump164(int ms = 25)
{
    QCoreApplication::processEvents(QEventLoop::AllEvents, ms);
}
} // namespace

int runSuite164SpecDataRegressions(ApplicationWindow *)
{
    std::cout << "Running Suite 164: Spec-Data regressions (S-01,S-17,S-18,A-01,A-23,A-31,A-32,A-39,B-56,B-57)..."
              << std::endl;

    // ---- 164a (S-01): Cross-table formula rewriting on insert/remove/move ----
    {
        AppWinGuard164 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;

        Table *src = w->newTable(QStringLiteral("SrcTbl"), 3, 3);
        src->setColName(0, QStringLiteral("Time"));
        src->setColName(1, QStringLiteral("Signal"));
        src->setColName(2, QStringLiteral("Noise"));
        for (int r = 0; r < 3; ++r) {
            src->setCell(r, 0, double(r + 1));       // 1, 2, 3
            src->setCell(r, 1, double((r + 1) * 10)); // 10, 20, 30
            src->setCell(r, 2, double(r + 100));      // 100, 101, 102
        }

        Table *dst = w->newTable(QStringLiteral("DstTbl"), 3, 4);
        dst->setCommand(0, QStringLiteral("col(\"SrcTbl/B\") + 1"));
        dst->setCommand(1, QStringLiteral("col(\"SrcTbl/2\") * 2"));
        dst->setCommand(2, QStringLiteral("tablecol(\"SrcTbl\", \"B\") + tablecol(\"SrcTbl\", 2)"));
        dst->setCommand(3, QStringLiteral("cell(\"SrcTbl/B\", i)"));
        for (int c = 0; c < 4; ++c)
            CHECK164(dst->recalculate(c, false), "164a: initial cross-table formula eval failed");
        CHECK164(std::abs(dst->cell(0, 0) - 11.0) < 1e-9, "164a: initial col(SrcTbl/B)");
        CHECK164(std::abs(dst->cell(0, 1) - 20.0) < 1e-9, "164a: initial col(SrcTbl/2)");
        CHECK164(std::abs(dst->cell(0, 2) - 20.0) < 1e-9, "164a: initial tablecol B + 2");
        CHECK164(std::abs(dst->cell(1, 3) - 20.0) < 1e-9, "164a: initial cell(SrcTbl/B, i)");

        QUndoStack *us = src->d_future_table->undoStack();
        const int undoIdxBeforeEdits = us ? us->index() : 0;

        // Insert a column before 0 in SrcTbl -> Signal shifts from 1 (B/2) to 2 (C/3)
        Column *ins = new Column(QStringLiteral("Inserted"), SciDAVis::ColumnMode::Numeric);
        src->d_future_table->insertColumns(0, QList<Column *>{ ins });
        pump164();

        const QString f0 = dst->column(0)->formula(0);
        const QString f1 = dst->column(1)->formula(0);
        const QString f2 = dst->column(2)->formula(0);
        const QString f3 = dst->column(3)->formula(0);
        // D1-03: a positional reference that moves names its column (a letter or number of the
        // new position could be another column's name); an index-only argument stays a number.
        CHECK164(f0.contains(QStringLiteral("SrcTbl/Signal")),
                 "164a: SrcTbl/B must rewrite to SrcTbl/Signal");
        CHECK164(f1.contains(QStringLiteral("SrcTbl/Signal")),
                 "164a: SrcTbl/2 must rewrite to SrcTbl/Signal");
        CHECK164(f2.contains(QStringLiteral("tablecol(\"SrcTbl\", \"Signal\")"))
                         && f2.contains(QStringLiteral("tablecol(\"SrcTbl\", 3)")),
                 "164a: tablecol cross-table args must rewrite to Signal and 3");
        CHECK164(f3.contains(QStringLiteral("SrcTbl/Signal")),
                 "164a: cell(SrcTbl/B, i) must rewrite");

        for (int c = 0; c < 4; ++c)
            CHECK164(dst->recalculate(c, false), "164a: post-insert recalc failed");
        CHECK164(std::abs(dst->cell(0, 0) - 11.0) < 1e-9
                         && std::abs(dst->cell(0, 1) - 20.0) < 1e-9
                         && std::abs(dst->cell(0, 2) - 20.0) < 1e-9
                         && std::abs(dst->cell(1, 3) - 20.0) < 1e-9,
                 "164a: cross-table evaluated values must stay unchanged after insert");

        // Move Signal from index 2 to index 0 -> the reference by name needs no rewrite
        src->d_future_table->moveColumn(2, 0);
        pump164();
        CHECK164(dst->column(0)->formula(0).contains(QStringLiteral("SrcTbl/Signal")),
                 "164a: moveColumn must keep SrcTbl/Signal");
        CHECK164(dst->recalculate(0, false) && std::abs(dst->cell(0, 0) - 11.0) < 1e-9,
                 "164a: moveColumn recalc mismatch");

        // Undo back to before insertColumns -> restores original formulas
        while (us && us->index() > undoIdxBeforeEdits && us->canUndo())
            us->undo();
        pump164();
        CHECK164(src->numCols() == 3
                         && dst->column(0)->formula(0).contains(QStringLiteral("SrcTbl/B"))
                         && dst->column(2)->formula(0).contains(QStringLiteral("tablecol(\"SrcTbl\", 2)")),
                 "164a: undo must restore original cross-table references");

        // Delete Signal (index 1) -> cross-table formula must mark deleted column
        src->d_future_table->removeColumns(1, 1);
        pump164();
        CHECK164(dst->column(0)->formula(0).contains(QStringLiteral("__deleted_col_")),
                 "164a: removeColumns must mark cross-table ref as deleted");
        CHECK164(!dst->recalculate(0, false) && dst->column(0)->isInvalid(0),
                 "164a: deleted cross-table col must fail cleanly");
    }

    // ---- 164b (S-17): One-time QSettings UserFunctions legacy log( migration ----
    {
        QTemporaryDir tmpDir;
        CHECK164(tmpDir.isValid(), "164b: temp dir failed");
        const QString iniPath = tmpDir.filePath(QStringLiteral("userfuncs.ini"));
        QSettings settings(iniPath, QSettings::IniFormat);
        settings.beginGroup(QStringLiteral("UserFunctions"));
        settings.setValue(QStringLiteral("FitFunctions"),
                          QStringList{ QStringLiteral("myf(x,a)=a*log(x)+log10(x)+mylog(x)"),
                                       QStringLiteral("keepLn(x,b)=b*ln(x)") });
        settings.setValue(QStringLiteral("SurfaceFunctions"),
                          QStringList{ QStringLiteral("log(x)+log(y)") });
        settings.setValue(QStringLiteral("xFunctions"),
                          QStringList{ QStringLiteral("log(t) # keep comment log(u)") });
        settings.endGroup();

        CHECK164(future::Table::migrateLegacyUserFunctionsInSettings(settings),
                 "164b: initial migration should return true");
        settings.beginGroup(QStringLiteral("UserFunctions"));
        const QStringList fitMigrated = settings.value(QStringLiteral("FitFunctions")).toStringList();
        const QStringList surfMigrated = settings.value(QStringLiteral("SurfaceFunctions")).toStringList();
        const QStringList xMigrated = settings.value(QStringLiteral("xFunctions")).toStringList();
        CHECK164(settings.value(QStringLiteral("FormulaLogBase")).toInt() == 10,
                 "164b: FormulaLogBase=10 flag must be written");
        CHECK164(fitMigrated.size() == 2
                         && fitMigrated[0] == QStringLiteral("myf(x,a)=a*ln(x)+log10(x)+mylog(x)")
                         && fitMigrated[1] == QStringLiteral("keepLn(x,b)=b*ln(x)"),
                 "164b: FitFunctions migration mismatch");
        CHECK164(surfMigrated.size() == 1 && surfMigrated[0] == QStringLiteral("ln(x)+ln(y)"),
                 "164b: SurfaceFunctions migration mismatch");
        CHECK164(xMigrated.size() == 1
                         && xMigrated[0] == QStringLiteral("ln(t) # keep comment log(u)"),
                 "164b: comment must not be rewritten in xFunctions");

        // Modern v1.0+ log(x) formula added later must NOT be touched by subsequent check
        settings.setValue(QStringLiteral("FitFunctions"),
                          fitMigrated + QStringList{ QStringLiteral("mod(x,a)=a*log(x)") });
        settings.endGroup();

        CHECK164(!future::Table::migrateLegacyUserFunctionsInSettings(settings),
                 "164b: second call must be a no-op");
        settings.beginGroup(QStringLiteral("UserFunctions"));
        const QStringList fitAfter = settings.value(QStringLiteral("FitFunctions")).toStringList();
        CHECK164(fitAfter.last() == QStringLiteral("mod(x,a)=a*log(x)"),
                 "164b: modern log(x) entry must remain untouched after FormulaLogBase=10");
        settings.endGroup();
    }

    // ---- 164c (S-18 & A-23): Mixed text in numeric columns across modes, sort, row ops, .sciprj ----
    {
        QTemporaryDir tmpDir;
        CHECK164(tmpDir.isValid(), "164c: temp dir failed");
        const QString prjPath = tmpDir.filePath(QStringLiteral("mixed_text.sciprj"));

        {
            AppWinGuard164 guard(new ApplicationWindow());
            ApplicationWindow *w = guard.app;
            w->setUiStyle(ApplicationWindow::UiStyle::ToriGraph, false);

            Table *t = w->newTable(QStringLiteral("MixedTbl"), 3, 2);
            t->setCell(0, 0, 30.0);
            t->setCell(1, 0, 10.0);
            t->setCell(2, 0, 20.0);
            t->setCell(0, 1, 300.0);
            t->setCell(1, 1, 100.0);
            t->setCell(2, 1, 200.0);

            QTableView *tvWidget = t->findChild<QTableView *>();
            TableModel *model = tvWidget ? qobject_cast<TableModel *>(tvWidget->model()) : nullptr;
            CHECK164(model != nullptr, "164c: TableModel missing");
            CHECK164(model->setData(model->index(1, 1), QStringLiteral("BelowDL"), Qt::EditRole),
                     "164c: setData mixed text in ToriGraph mode failed");
            CHECK164(t->column(1)->columnMode() == SciDAVis::ColumnMode::Numeric,
                     "164c: column with existing numbers must stay Numeric");
            CHECK164(future::Table::hasMixedCellText(t->column(1), 1)
                             && future::Table::mixedCellText(t->column(1), 1)
                                     == QStringLiteral("BelowDL"),
                     "164c: _tg_mixed_texts must be stored in ToriGraph mode too");
            CHECK164(model->data(model->index(1, 1), Qt::DisplayRole).toString()
                             == QStringLiteral("BelowDL"),
                     "164c: DisplayRole must return mixed text");

            // Insert row before 0 -> BelowDL moves to row 2
            t->d_future_table->insertRows(0, 1);
            CHECK164(future::Table::mixedCellText(t->column(1), 2) == QStringLiteral("BelowDL"),
                     "164c: insertRows must shift mixed text to row 2");
            t->d_future_table->undoStack()->undo();
            CHECK164(future::Table::mixedCellText(t->column(1), 1) == QStringLiteral("BelowDL"),
                     "164c: undo insertRows must shift mixed text back to row 1");

            // Sort ascending by col 0 ([30, 10, 20] -> [10, 20, 30]), so old row 1 moves to row 0!
            t->d_future_table->sortColumns(t->column(0),
                                           QList<Column *>{ t->column(0), t->column(1) }, true);
            CHECK164(std::abs(t->cell(0, 0) - 10.0) < 1e-9, "164c: sort row 0 val mismatch");
            CHECK164(future::Table::mixedCellText(t->column(1), 0) == QStringLiteral("BelowDL")
                             && !future::Table::hasMixedCellText(t->column(1), 1),
                     "164c: sortColumns must move mixed text with its row");

            // Undo sort -> back to row 1, Redo sort -> back to row 0
            t->d_future_table->undoStack()->undo();
            CHECK164(future::Table::mixedCellText(t->column(1), 1) == QStringLiteral("BelowDL"),
                     "164c: undo sortColumns must restore mixed text row");
            t->d_future_table->undoStack()->redo();
            CHECK164(future::Table::mixedCellText(t->column(1), 0) == QStringLiteral("BelowDL"),
                     "164c: redo sortColumns must restore sorted mixed text row");

            // Table::copy preserves _tg_mixed_texts
            Table *cp = w->newTable(QStringLiteral("CopiedTbl"), 1, 1);
            cp->d_future_table->copy(t->d_future_table);
            CHECK164(future::Table::mixedCellText(cp->column(1), 0) == QStringLiteral("BelowDL"),
                     "164c: Table::copy must preserve mixed text");

            const QByteArray saved = w->saveProjectToByteArray();
            QFile pf(prjPath);
            CHECK164(pf.open(QIODevice::WriteOnly | QIODevice::Truncate), "164c: open save failed");
            pf.write(saved);
            pf.close();
        }

        // Reload .sciprj and verify mixed text persisted
        {
            AppWinGuard164 hostGuard(new ApplicationWindow());
            AppWinGuard164 guard(hostGuard.app->openProject(prjPath));
            ApplicationWindow *w = guard.app;
            CHECK164(w != nullptr, "164c: reload .sciprj failed");
            Table *t = w->table(QStringLiteral("MixedTbl"));
            CHECK164(t != nullptr, "164c: MixedTbl missing after reload");
            CHECK164(t->column(1)->columnMode() == SciDAVis::ColumnMode::Numeric,
                     "164c: reloaded col must stay Numeric");
            CHECK164(future::Table::mixedCellText(t->column(1), 0) == QStringLiteral("BelowDL"),
                     "164c: mixed text must persist across .sciprj save/reload");
        }
    }

    // ---- 164d (A-01): Default A, B, C column short names, CSV/XLSX headers -> Long Name, tab/label sync ----
    {
        AppWinGuard164 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;

        // Even in ToriGraph mode, new tables default to A, B, C
        w->setUiStyle(ApplicationWindow::UiStyle::ToriGraph, false);
        Table *tgTbl = w->newTable(QStringLiteral("ToriDefaultCols"), 3, 3);
        CHECK164(tgTbl->colNames()
                         == QStringList({ QStringLiteral("A"), QStringLiteral("B"),
                                          QStringLiteral("C") }),
                 "164d: ToriGraph mode new table must default to A, B, C");
        tgTbl->addColumns(1);
        CHECK164(tgTbl->column(3)->name() == QStringLiteral("D"), "164d: added col must be D");

        // Explicit legacy numeric-named table continues 1, 2 -> 3
        Table *numTbl = w->newTable(QStringLiteral("LegacyNumCols"), 2, 2);
        numTbl->setColName(0, QStringLiteral("1"));
        numTbl->setColName(1, QStringLiteral("2"));
        numTbl->addColumns(1);
        CHECK164(numTbl->column(2)->name() == QStringLiteral("3"),
                 "164d: legacy digit-named table must append 3");

        // OriginPro / GUI 1.0.0 mode CSV & XLSX import with headers -> A, B + Long Name
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        QTemporaryDir tmpDir;
        CHECK164(tmpDir.isValid(), "164d: temp dir failed");
        const QString csvPath = tmpDir.filePath(QStringLiteral("hdr.csv"));
        {
            QFile cf(csvPath);
            CHECK164(cf.open(QIODevice::WriteOnly | QIODevice::Truncate), "164d: csv open failed");
            cf.write("Time (s),Voltage (mV)\n1,10\n2,20\n");
            cf.close();
        }
        QSet<MyWidget *> beforeImport;
        for (MyWidget *mw : w->windowsList())
            beforeImport.insert(mw);
        w->importASCII(QStringList() << csvPath, ImportASCIIDialog::NewTables,
                       QStringLiteral(","), 0, true, true, false, true, QLocale::c());
        Table *csvTbl = nullptr;
        for (MyWidget *mw : w->windowsList()) {
            if (!beforeImport.contains(mw)) {
                if (auto *tbl = qobject_cast<Table *>(mw)) {
                    csvTbl = tbl;
                    break;
                }
            }
        }
        CHECK164(csvTbl != nullptr && csvTbl->numCols() >= 2, "164d: CSV import failed");
        CHECK164(csvTbl->column(0)->name() == QStringLiteral("A")
                         && csvTbl->column(1)->name() == QStringLiteral("B"),
                 "164d: CSV import in Origin mode must use A, B short names");
        CHECK164(csvTbl->column(0)->longName() == QStringLiteral("Time")
                         && csvTbl->column(1)->longName() == QStringLiteral("Voltage"),
                 "164d: CSV import must place header into Long Name");

        // XLSX sheetToColumns in Origin mode
        XlsxImport::Sheet sh;
        sh.name = QStringLiteral("Data");
        sh.columnCount = 2;
        XlsxImport::Cell h0{ XlsxImport::Cell::Text, 0.0, QStringLiteral("Stress (MPa)") };
        XlsxImport::Cell h1{ XlsxImport::Cell::Text, 0.0, QStringLiteral("Strain") };
        XlsxImport::Cell d00{ XlsxImport::Cell::Number, 100.0, QString() };
        XlsxImport::Cell d01{ XlsxImport::Cell::Number, 0.05, QString() };
        XlsxImport::Cell d10{ XlsxImport::Cell::Number, 200.0, QString() };
        XlsxImport::Cell d11{ XlsxImport::Cell::Number, 0.10, QString() };
        sh.rows = { { h0, h1 }, { d00, d01 }, { d10, d11 } };
        QList<Column *> xCols = XlsxImport::sheetToColumns(sh, false);
        CHECK164(xCols.size() == 2, "164d: XLSX sheetToColumns expected 2 cols");
        CHECK164(xCols[0]->name() == QStringLiteral("A")
                         && xCols[1]->name() == QStringLiteral("B")
                         && !xCols[0]->name().contains(QStringLiteral("_Header")),
                 "164d: XLSX short names must be A, B");
        CHECK164(xCols[0]->longName() == QStringLiteral("Stress")
                         && xCols[1]->longName() == QStringLiteral("Strain"),
                 "164d: XLSX long names must preserve header text");
        qDeleteAll(xCols);

        // Workbook/sheet tab & Object Manager sync
        csvTbl->setProperty("_tg_sheet_label", QStringLiteral("CustomSheet"));
        csvTbl->syncOriginWorksheetTabBar();
        CHECK164(WorkbookManager::effectiveSheetDisplayLabel(w, csvTbl)
                         == QStringLiteral("CustomSheet"),
                 "164d: effectiveSheetDisplayLabel mismatch");
        QPushButton *tabBtn = csvTbl->findChild<QPushButton *>(QStringLiteral("OriginSheetTabBtn"));
        CHECK164(tabBtn && tabBtn->text() == QStringLiteral("CustomSheet"),
                 "164d: OriginSheetTabBtn text did not sync");
    }

    // ---- 164e (A-31): Ctrl+Q on active Matrix opens MatrixValuesDialog with x, y, i, j guide ----
    {
        AppWinGuard164 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);

        Matrix *mat = w->newMatrix(QStringLiteral("MatA31"), 3, 4);
        CHECK164(mat && mat->d_future_matrix, "164e: Matrix creation failed");
        mat->setCoordinates(0.0, 3.0, 10.0, 12.0); // x in {0,1,2,3}, y in {10,11,12}

        QWidget *gridWidget = mat;
        if (QAbstractItemView *iv = mat->findChild<QAbstractItemView *>())
            gridWidget = iv;
        QKeyEvent ctrlQ(QEvent::KeyPress, Qt::Key_Q, Qt::ControlModifier);
        QCoreApplication::sendEvent(gridWidget, &ctrlQ);
        pump164();

        QDialog *dlg = mat->findChild<QDialog *>(QStringLiteral("MatrixValuesDialog"));
        CHECK164(dlg != nullptr && dlg->isVisible(),
                 "164e: Ctrl+Q on active Matrix must open MatrixValuesDialog");
        QLabel *guideLbl = dlg->findChild<QLabel *>(QStringLiteral("matrixValuesVarGuideLabel"));
        CHECK164(guideLbl != nullptr && guideLbl->text().contains(QStringLiteral("x"))
                         && guideLbl->text().contains(QStringLiteral("y"))
                         && guideLbl->text().contains(QStringLiteral("i"))
                         && guideLbl->text().contains(QStringLiteral("j")),
                 "164e: MatrixValuesDialog must display x, y, i, j reference guide");

        QTextEdit *formulaEdit =
                dlg->findChild<QTextEdit *>(QStringLiteral("matrixValuesFormulaEdit"));
        QPushButton *okBtn = dlg->findChild<QPushButton *>(QStringLiteral("matrixValuesOkBtn"));
        CHECK164(formulaEdit && okBtn, "164e: MatrixValuesDialog editor/OK missing");
        formulaEdit->setPlainText(QStringLiteral("x + y + i * 100 + j"));
        okBtn->click();
        pump164();
        // row 1 (0-based, i=2, y=11), col 2 (0-based, j=3, x=2): 2 + 11 + 200 + 3 = 216
        CHECK164(std::abs(mat->cell(1, 2) - 216.0) < 1e-9,
                 "164e: MatrixValuesDialog OK formula application mismatch");
        CHECK164(!dlg->isVisible(), "164e: OK must close MatrixValuesDialog");

        // Also test via future::Matrix::editFormula() (Menu / Toolbar Ctrl+Q QAction route)
        mat->d_future_matrix->editFormula();
        pump164();
        CHECK164(dlg->isVisible(), "164e: future::Matrix::editFormula must reopen dialog");
        dlg->reject();
    }

    // ---- 164f (A-32): Unified Table::column lookup order (exact short -> positional -> CI) ----
    {
        AppWinGuard164 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;

        Table *t = w->newTable(QStringLiteral("A32Order"), 2, 2);
        t->setColName(0, QStringLiteral("Time"));
        t->setColName(1, QStringLiteral("Signal"));
        t->column(0)->setLongName(QStringLiteral("2")); // longName collides with positional "2"
        t->column(1)->setLongName(QStringLiteral("1")); // longName collides with positional "1"

        future::Table *ft = t->d_future_table;
        // (1) Exact short name wins
        CHECK164(ft->column(QStringLiteral("Signal"), false) == t->column(1),
                 "164f: exact short name lookup failed");
        // (2) Numeric/positional index wins over Long Name fallback
        CHECK164(ft->column(QStringLiteral("1"), false) == t->column(0),
                 "164f: numeric positional '1' must resolve to col 0 before Long Name '1'");
        CHECK164(ft->column(QStringLiteral("B"), false) == t->column(1),
                 "164f: alpha positional 'B' must resolve to col 1");
        // (3) Case-insensitive fallback
        CHECK164(ft->column(QStringLiteral("time"), false) == t->column(0),
                 "164f: case-insensitive short fallback failed");
        t->column(1)->setLongName(QStringLiteral("Voltage_Out"));
        CHECK164(ft->column(QStringLiteral("voltage_out"), false) == t->column(1),
                 "164f: case-insensitive longName fallback failed");
    }

    // ---- 164g (A-39): Per-link RecalcMode, worksheet-only links, [Stale] dedup & clear ----
    {
        AppWinGuard164 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;

        Table *src1 = w->newTable(QStringLiteral("WsSrc1"), 4, 2);
        for (int r = 0; r < 4; ++r) {
            src1->setCell(r, 0, double(r + 1));
            src1->setCell(r, 1, 2.0 * (r + 1) + 1.0); // slope=2, intercept=1
        }

        // Worksheet-only LinearFitXDialog in Auto mode (no Graph!)
        LinearFitXDialog dlgAuto(w, nullptr, src1);
        QVariantMap autoSettings = dlgAuto.currentSettings();
        autoSettings[QStringLiteral("recalcMode")] = int(RecalcManager::Auto);
        autoSettings[QStringLiteral("plotResult")] = false;
        dlgAuto.applySettings(autoSettings);
        dlgAuto.accept();
        pump164();

        RecalcManager *mgr = RecalcManager::instance(w);
        CHECK164(mgr->activeLinkCount(nullptr) == 1,
                 "164g: worksheet-only LinearFit must register 1 active RecalcLink");
        Table *fitSheet = nullptr;
        for (MyWidget *mw : w->windowsList()) {
            if (auto *tbl = qobject_cast<Table *>(mw)) {
                if (tbl != src1 && tbl->name().startsWith(QStringLiteral("FitLinear"))) {
                    fitSheet = tbl;
                    break;
                }
            }
        }
        CHECK164(fitSheet != nullptr && std::abs(fitSheet->cell(1, 1) - 2.0) < 1e-6,
                 "164g: initial worksheet-only fit slope must be 2.0");

        // Second table + Manual Integration link: MUST NOT overwrite Link 1's Auto mode!
        Table *src2 = w->newTable(QStringLiteral("WsSrc2"), 4, 2);
        for (int r = 0; r < 4; ++r) {
            src2->setCell(r, 0, double(r));
            src2->setCell(r, 1, 2.0); // area from 0..3 = 6.0
        }
        IntegrationXDialog dlgManual(w, nullptr, src2);
        QVariantMap manSettings = dlgManual.currentSettings();
        manSettings[QStringLiteral("recalcMode")] = int(RecalcManager::Manual);
        manSettings[QStringLiteral("plotResult")] = false;
        dlgManual.applySettings(manSettings);
        dlgManual.accept();
        pump164();

        CHECK164(mgr->activeLinkCount(nullptr) == 2,
                 "164g: expected 2 worksheet-only RecalcLinks");
        Table *integSheet = nullptr;
        for (MyWidget *mw : w->windowsList()) {
            if (auto *tbl = qobject_cast<Table *>(mw)) {
                if (tbl != src1 && tbl != src2 && tbl != fitSheet
                    && tbl->name().startsWith(QStringLiteral("Integrate"))) {
                    integSheet = tbl;
                    break;
                }
            }
        }
        CHECK164(integSheet != nullptr && std::abs(integSheet->cell(0, 1) - 6.0) < 1e-6,
                 "164g: initial worksheet-only integrate area must be 6.0");

        // Modify src1 -> fitSheet must auto-update slope to 4.0 while integSheet stays clean
        for (int r = 0; r < 4; ++r)
            src1->setCell(r, 1, 4.0 * (r + 1) + 1.0);
        pump164();
        CHECK164(std::abs(fitSheet->cell(1, 1) - 4.0) < 1e-6,
                 "164g: Link 1 (Auto) must auto-recalc even after Manual dialog ran");

        // Modify src2 -> Link 2 (Manual) must mark dirty WITHOUT changing area until recalculateAll
        for (int r = 0; r < 4; ++r)
            src2->setCell(r, 1, 5.0); // new area would be 15.0
        pump164();
        CHECK164(mgr->hasDirtyLinks(nullptr), "164g: Manual link must be dirty after source edit");
        CHECK164(std::abs(integSheet->cell(0, 1) - 6.0) < 1e-6,
                 "164g: Manual link must NOT auto-update before recalculateAll");
        mgr->recalculateAll();
        pump164();
        CHECK164(std::abs(integSheet->cell(0, 1) - 15.0) < 1e-6,
                 "164g: recalculateAll must update worksheet-only Manual link to 15.0");

        // Static / Disabled [Stale - op] must never duplicate on multiple edits and clears on recalc
        Table *staticSheet = w->newTable(QStringLiteral("StaticOut"), 2, 2);
        staticSheet->setWindowLabel(QStringLiteral("Static Result"));
        mgr->markStaticResultTable(src1, staticSheet, QStringLiteral("Linear Fit"));
        src1->setCell(0, 1, 9.0);
        src1->setCell(1, 1, 13.0);
        pump164();
        CHECK164(staticSheet->windowLabel() == QStringLiteral("Static Result [Stale - Linear Fit]"),
                 "164g: multiple source edits must produce exactly one [Stale - Linear Fit] marker");
    }

    // ---- 164h (B-56): Default, Decimal Places, Significant Digits, Engineering, Thousands separator ----
    {
        AppWinGuard164 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;
        Table *t = w->newTable(QStringLiteral("B56Tbl"), 2, 1);
        t->setCell(0, 0, 12345.6789);
        t->setCell(1, 0, 0.00456);

        TableView *tv = qobject_cast<TableView *>(t);
        CHECK164(tv != nullptr, "164h: TableView cast failed");
        QComboBox *fmtBox = tv->findChild<QComboBox *>(QStringLiteral("format_box"));
        QSpinBox *digBox = tv->findChild<QSpinBox *>(QStringLiteral("digits_box"));
        QCheckBox *thCheck = tv->findChild<QCheckBox *>(QStringLiteral("thousands_check"));
        QPushButton *setTypeBtn = tv->findChild<QPushButton *>(QStringLiteral("button_set_type"));
        CHECK164(fmtBox && digBox && thCheck && setTypeBtn,
                 "164h: format_box/digits_box/thousands_check missing");

        CHECK164(fmtBox->findData(QStringLiteral("default")) >= 0
                         && fmtBox->findData(QStringLiteral("decimal")) >= 0
                         && fmtBox->findData(QStringLiteral("sig")) >= 0
                         && fmtBox->findData(QStringLiteral("eng")) >= 0,
                 "164h: format_box missing distinct Default/Decimal/Sig/Engineering options");

        // Decimal Places (2) + Thousands separator
        fmtBox->setCurrentIndex(fmtBox->findData(QStringLiteral("decimal")));
        digBox->setValue(2);
        thCheck->setChecked(true);
        setTypeBtn->click();
        pump164();
        auto *d2s = static_cast<Double2StringFilter *>(t->column(0)->outputFilter());
        CHECK164(d2s->numericFormat() == 'f' && d2s->numDigits() == 2 && d2s->thousandsSeparator(),
                 "164h: Decimal + Thousands separator failed to apply");
        CHECK164(d2s->textAt(0) == QStringLiteral("12,345.68"),
                 "164h: formatted text expected '12,345.68'");

        // Engineering notation (decimals = 2, no thousands)
        thCheck->setChecked(false);
        fmtBox->setCurrentIndex(fmtBox->findData(QStringLiteral("eng")));
        digBox->setValue(2);
        setTypeBtn->click();
        pump164();
        CHECK164(d2s->isEngineeringNotation(), "164h: engineering flag not applied");
        CHECK164(d2s->textAt(0) == QStringLiteral("12.35e+03")
                         && d2s->textAt(1) == QStringLiteral("4.56e-03"),
                 "164h: engineering notation output mismatch");
    }

    // ---- 164i (B-57): PythonAutomationServer disconnect mid-handler safety ----
    {
        AppWinGuard164 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;
        PythonAutomationServer srv(w);
        CHECK164(srv.startTcp(0, QHostAddress::LocalHost), "164i: startTcp failed");
        const quint16 port = srv.tcpPort();

        // Connect and abort immediately after writing bad/unauth RPC frame
        {
            QTcpSocket client;
            client.connectToHost(QHostAddress::LocalHost, port);
            CHECK164(client.waitForConnected(2000), "164i: TCP connect failed");
            client.write("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"app.info\"}\n");
            client.flush();
            client.abort(); // force immediate abrupt disconnect
            pump164(50);
        }

        // Local pipe abrupt disconnect test
        const QString pipeName =
                QStringLiteral("tg_specdata_b57_%1").arg(QCoreApplication::applicationPid());
        CHECK164(srv.startLocalPipe(pipeName), "164i: startLocalPipe failed");
        {
            QLocalSocket lClient;
            lClient.connectToServer(pipeName);
            CHECK164(lClient.waitForConnected(2000), "164i: LocalSocket connect failed");
            lClient.write("{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"app.ping\"}\n");
            lClient.flush();
            lClient.abort();
            pump164(50);
        }
        srv.stop();
        pump164(25);
    }

    // ---- 164j: Wave 1 Round 1 regressions (FitDialog per-link RecalcMode, S-18 beyondData + undo, S-01 lookup order) ----
    {
        AppWinGuard164 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;

        // (a) FitDialog per-link RecalcMode must not clobber global/existing links
        Table *fitTbl = w->newTable(QStringLiteral("FitRecalcSrc"), 7, 2);
        for (int r = 0; r < 7; ++r) {
            const double xv = double(r);
            fitTbl->setCell(r, 0, xv);
            fitTbl->setCell(r, 1, 5.0 * std::exp(-0.5 * (xv - 3.0) * (xv - 3.0)));
        }
        MultiLayer *fitMl = w->multilayerPlot(fitTbl, QStringList() << fitTbl->colName(1),
                                             Graph::Scatter);
        Graph *fitG = fitMl ? fitMl->activeGraph() : nullptr;
        CHECK164(fitG != nullptr && fitG->curves() >= 1, "164j: failed to plot FitRecalcSrc");
        RecalcManager *mgr = RecalcManager::instance(w);
        const int existingLinkId = mgr->registerLink(
                w, fitG, fitTbl, fitG->curvesList().first(), QString(), RecalcManager::OpLinearFit,
                QVariantMap(), nullptr, RecalcManager::Auto);
        CHECK164(existingLinkId > 0 && mgr->linkRecalcMode(existingLinkId) == RecalcManager::Auto,
                 "164j: initial Auto link failed");

        FitDialog fd(w);
        fd.setGraph(fitG);
        CHECK164(fd.jumpToModel(QStringLiteral("Gauss")), "164j: jumpToModel(Gauss) failed");
        fd.showFitPage();
        fd.autoGuessInitialValues();
        if (auto *rcCombo = fd.findChild<QComboBox *>(QStringLiteral("xfRecalcCombo_NLFit"))) {
            const int manIdx = rcCombo->findData(int(RecalcManager::Manual));
            CHECK164(manIdx >= 0, "164j: Manual option missing in FitDialog");
            rcCombo->setCurrentIndex(manIdx);
        }
        if (auto *fitBtn = fd.findChild<QPushButton *>(QStringLiteral("fitConvergeButton")))
            fitBtn->click();
        pump164();
        CHECK164(mgr->recalcMode() == RecalcManager::Auto,
                 "164j: FitDialog must not change RecalcManager global mode");
        CHECK164(mgr->linkRecalcMode(existingLinkId) == RecalcManager::Auto,
                 "164j: FitDialog must not overwrite existing link mode");
        bool sawNewManualLink = false;
        for (const int id : { existingLinkId + 1, existingLinkId + 2 }) {
            if (mgr->linkRecalcMode(id) == RecalcManager::Manual)
                sawNewManualLink = true;
        }
        CHECK164(sawNewManualLink, "164j: FitDialog new fit link should keep Manual mode");

        // (b) S-18: mixed text entered into row >= col->rowCount(), clearSelection, and Undo/Redo
        Table *mixTbl = w->newTable(QStringLiteral("MixBeyondTbl"), 5, 1);
        mixTbl->setCell(0, 0, 10.0);
        mixTbl->setCell(1, 0, 20.0);
        Column *mixCol = mixTbl->column(0);
        CHECK164(mixCol && mixCol->rowCount() == 2, "164j: expected col rowCount == 2 initially");
        QTableView *mixTv = mixTbl->findChild<QTableView *>();
        TableModel *mixModel = mixTv ? qobject_cast<TableModel *>(mixTv->model()) : nullptr;
        CHECK164(mixModel != nullptr, "164j: missing TableModel");
        const QModelIndex idxRow3 = mixModel->index(3, 0);
        CHECK164(mixModel->setData(idxRow3, QStringLiteral("sample"), Qt::EditRole),
                 "164j: setData mixed text at beyond-data row failed");
        CHECK164(mixModel->data(idxRow3, Qt::DisplayRole).toString() == QStringLiteral("sample"),
                 "164j: mixed text at beyond-data row rendered blank");
        CHECK164(mixCol->rowCount() >= 4, "164j: mixed text beyond data should extend col rowCount");

        mixTv->selectRow(3);
        mixTbl->clearSelection();
        CHECK164(future::Table::mixedCellText(mixCol, 3).isEmpty(),
                 "164j: clearSelection must clear _tg_mixed_texts");
        mixTbl->d_future_table->undoStack()->undo();
        CHECK164(future::Table::mixedCellText(mixCol, 3) == QStringLiteral("sample")
                         && mixModel->data(idxRow3, Qt::DisplayRole).toString()
                                    == QStringLiteral("sample"),
                 "164j: Undo after clearSelection must restore mixed cell text");

        // (c) S-01 / A-32: exact short -> positional -> long/CI in resolveColTokenChange
        Table *fTbl = w->newTable(QStringLiteral("PosOrderTbl"), 3, 3);
        fTbl->setColName(0, QStringLiteral("x"));
        fTbl->setColName(1, QStringLiteral("a"));
        fTbl->setColName(2, QStringLiteral("y"));
        fTbl->setCell(0, 0, 5.0);
        fTbl->setCell(0, 1, 99.0);
        fTbl->setCommand(2, QStringLiteral("col(\"A\")"));
        CHECK164(std::abs(fTbl->cell(0, 2) - 5.0) < 1e-9,
                 "164j: col(\"A\") must evaluate positionally to col 0 ('x')");
        Column *insCol = new Column(QStringLiteral("ins"), SciDAVis::ColumnMode::Numeric);
        fTbl->d_future_table->insertColumns(0, QList<Column *>{ insCol });
        // D1-03: the moved positional reference names its column ('x'), not the letter B
        CHECK164(fTbl->column(3)->formula(0).contains(QStringLiteral("col(\"x\")")),
                 "164j: insertColumns must rewrite positional col(\"A\") to col(\"x\"), got: "
                         << fTbl->column(3)->formula(0).toStdString());
    }

    // ---- 164k (S-18 & A-39 Round 2): Auto paste conversions + graphless RecalcLink persistence ----
    {
        QTemporaryDir wsTmpDir;
        CHECK164(wsTmpDir.isValid(), "164k: temp dir failed");
        const QString prjPath = wsTmpDir.path() + QStringLiteral("/ws_recalc_round2.sciprj");

        // (1) Table::pasteText Numeric <-> Text auto-conversions + table.paste_tsv mixed preservation
        {
            AppWinGuard164 guard(new ApplicationWindow());
            ApplicationWindow *w = guard.app;

            // Numeric col with mixed text in row 3 -> pasteText "alpha" at row 0 -> Text + Undo
            Table *t = w->newTable(QStringLiteral("PasteMixTbl"), 5, 2);
            Column *col0 = t->column(0);
            t->d_future_table->setMixedCellTextWithUndo(col0, 3, QStringLiteral("sample"));
            col0->setInvalid(3, true);
            t->setCellsSelected(0, 0, 0, 0);
            t->pasteText(QStringLiteral("alpha\n"));
            CHECK164(col0->columnMode() == SciDAVis::ColumnMode::Text,
                     "164k: pasting non-numeric into empty numeric col must convert to Text");
            CHECK164(col0->textAt(0) == QStringLiteral("alpha"),
                     "164k: pasted text must populate row 0");
            CHECK164(col0->textAt(3) == QStringLiteral("sample"),
                     "164k: existing mixed text at row 3 must migrate into Text column");
            t->d_future_table->undoStack()->undo();
            CHECK164(col0->columnMode() == SciDAVis::ColumnMode::Numeric,
                     "164k: Undo must revert auto-converted column back to Numeric");
            CHECK164(future::Table::mixedCellText(col0, 3) == QStringLiteral("sample"),
                     "164k: Undo must restore _tg_mixed_texts on row 3");

            // Text col pasted with >= 90% numbers + 1 stray non-missing token ("OVER")
            Column *col1 = t->column(1);
            col1->setColumnMode(SciDAVis::ColumnMode::Text);
            t->setNumRows(10);
            t->setCellsSelected(0, 1, 0, 1);
            t->pasteText(QStringLiteral("1\n2\n3\n4\n5\nOVER\n7\n8\n9\n10\n"));
            CHECK164(col1->columnMode() == SciDAVis::ColumnMode::Numeric,
                     "164k: >=90% numeric paste into empty Text col must recover Numeric mode");
            CHECK164(col1->isInvalid(5)
                             && future::Table::mixedCellText(col1, 5) == QStringLiteral("OVER"),
                     "164k: stray non-missing token in Text->Numeric recovery must keep mixed text");

            // table.paste_tsv staysNumeric + !staysNumeric preserves mixed text
            Table *rpcT = w->newTable(QStringLiteral("PasteTsvMix"), 12, 1);
            for (int r = 0; r < 12; ++r)
                rpcT->setCell(r, 0, double(r + 1));
            PythonAutomationServer srv(w);
            QStringList lines;
            for (int r = 0; r < 10; ++r)
                lines << (r == 4 ? QStringLiteral("OVER") : QString::number(100 + r));
            QJsonObject req;
            req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
            req[QStringLiteral("id")] = 1;
            req[QStringLiteral("method")] = QStringLiteral("table.paste_tsv");
            req[QStringLiteral("params")] = QJsonObject {
                { QStringLiteral("table"), QStringLiteral("PasteTsvMix") },
                { QStringLiteral("text"), lines.join(QLatin1Char('\n')) },
                { QStringLiteral("header"), false },
                { QStringLiteral("start_row"), 2 },
                { QStringLiteral("start_col"), 0 }
            };
            const QJsonObject resp = srv.handleRpcRequest(req);
            CHECK164(resp.contains(QStringLiteral("result")), "164k: paste_tsv staysNumeric RPC failed");
            Column *rc = rpcT->column(0);
            CHECK164(rc && rc->columnMode() == SciDAVis::ColumnMode::Numeric && rc->isInvalid(6)
                             && future::Table::mixedCellText(rc, 6) == QStringLiteral("OVER"),
                     "164k: paste_tsv staysNumeric must store mixed text on invalid cell");
            // Now convert via paste_tsv !staysNumeric at rows 0..1; row 6 ("OVER") must migrate!
            req[QStringLiteral("id")] = 2;
            req[QStringLiteral("params")] = QJsonObject {
                { QStringLiteral("table"), QStringLiteral("PasteTsvMix") },
                { QStringLiteral("text"), QStringLiteral("tagA\ntagB") },
                { QStringLiteral("header"), false },
                { QStringLiteral("start_row"), 0 },
                { QStringLiteral("start_col"), 0 }
            };
            const QJsonObject resp2 = srv.handleRpcRequest(req);
            CHECK164(resp2.contains(QStringLiteral("result")), "164k: paste_tsv !staysNumeric RPC failed");
            CHECK164(rc->columnMode() == SciDAVis::ColumnMode::Text
                             && rc->textAt(6) == QStringLiteral("OVER"),
                     "164k: paste_tsv Numeric->Text must migrate prior mixed cell 'OVER'");
        }

        // (2) Graphless worksheet RecalcLink survives .sciprj save & reload
        {
            AppWinGuard164 guard(new ApplicationWindow());
            ApplicationWindow *w = guard.app;
            Table *src = w->newTable(QStringLiteral("WsPersistSrc"), 4, 2);
            for (int r = 0; r < 4; ++r) {
                src->setCell(r, 0, double(r + 1));
                src->setCell(r, 1, 3.0 * (r + 1) + 2.0); // slope=3, intercept=2
            }
            LinearFitXDialog dlg(w, nullptr, src);
            QVariantMap st = dlg.currentSettings();
            st[QStringLiteral("recalcMode")] = int(RecalcManager::Auto);
            st[QStringLiteral("plotResult")] = false;
            dlg.applySettings(st);
            dlg.accept();
            pump164();

            RecalcManager *mgr = RecalcManager::existing(w);
            CHECK164(mgr && mgr->activeLinkCount(nullptr) == 1,
                     "164k: expected 1 graphless RecalcLink before save");
            const QByteArray saved = w->saveProjectToByteArray();
            QFile pf(prjPath);
            CHECK164(pf.open(QIODevice::WriteOnly | QIODevice::Truncate), "164k: open save failed");
            pf.write(saved);
            pf.close();
        }
        {
            AppWinGuard164 hostGuard(new ApplicationWindow());
            AppWinGuard164 guard(hostGuard.app->openProject(prjPath));
            ApplicationWindow *w2 = guard.app;
            CHECK164(w2 != nullptr, "164k: openProject failed for worksheet RecalcLink");
            RecalcManager *mgr2 = RecalcManager::existing(w2);
            CHECK164(mgr2 && mgr2->activeLinkCount(nullptr) == 1,
                     "164k: reloaded project must restore 1 graphless RecalcLink");
            Table *src2 = w2->table(QStringLiteral("WsPersistSrc"));
            Table *fitSheet2 = nullptr;
            for (MyWidget *mw : w2->windowsList()) {
                if (auto *tbl = qobject_cast<Table *>(mw)) {
                    if (tbl != src2 && tbl->name().startsWith(QStringLiteral("FitLinear"))) {
                        fitSheet2 = tbl;
                        break;
                    }
                }
            }
            CHECK164(src2 && fitSheet2, "164k: reloaded source/fit tables missing");
            if (src2 && fitSheet2 && mgr2) {
                mgr2->setRecalcMode(RecalcManager::Auto);
                for (int r = 0; r < 4; ++r)
                    src2->setCell(r, 1, 7.0 * (r + 1) + 5.0); // slope=7
                pump164();
                mgr2->recalculateAll();
                CHECK164(std::abs(fitSheet2->cell(1, 1) - 7.0) < 1e-6,
                         "164k: reloaded graphless RecalcLink must recalculate slope to 7.0, got "
                                 << fitSheet2->cell(1, 1));
            }
        }
    }

    // ---- 164l (S-18 Clean Streak R1): 2-row paste_tsv with OVER+ND keeps 8-row numeric col ----
    {
        AppWinGuard164 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;
        Table *t = w->newTable(QStringLiteral("Paste8Rows"), 10, 3);
        for (int r = 0; r < 8; ++r) {
            t->setCell(r, 0, double(r));
            t->setCell(r, 1, 0.1 * (r + 1));
            t->setCell(r, 2, 0.2 * (r + 1));
        }
        PythonAutomationServer srv(w);
        QJsonObject req;
        req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
        req[QStringLiteral("id")] = 1;
        req[QStringLiteral("method")] = QStringLiteral("table.paste_tsv");
        req[QStringLiteral("params")] = QJsonObject {
            { QStringLiteral("table"), QStringLiteral("Paste8Rows") },
            { QStringLiteral("text"), QStringLiteral("8\tOVER\t0.1\n9\tND\t0.2") },
            { QStringLiteral("header"), false },
            { QStringLiteral("start_row"), 8 },
            { QStringLiteral("start_col"), 0 }
        };
        const QJsonObject resp = srv.handleRpcRequest(req);
        CHECK164(resp.contains(QStringLiteral("result")), "164l: paste_tsv RPC failed");
        Column *colB = t->column(1);
        CHECK164(colB && colB->columnMode() == SciDAVis::ColumnMode::Numeric,
                 "164l: 8-row numeric col must stay Numeric after pasting OVER+ND");
        CHECK164(colB && colB->isInvalid(8)
                         && future::Table::mixedCellText(colB, 8) == QStringLiteral("OVER"),
                 "164l: row 8 must store 'OVER' as mixed cell text");
        CHECK164(colB && colB->isInvalid(9)
                         && future::Table::mixedCellText(colB, 9).isEmpty(),
                 "164l: row 9 missing token 'ND' must remain missing sentinel");

        req[QStringLiteral("id")] = 2;
        req[QStringLiteral("method")] = QStringLiteral("plot.xy");
        req[QStringLiteral("params")] = QJsonObject {
            { QStringLiteral("table"), QStringLiteral("Paste8Rows") },
            { QStringLiteral("x_col"), t->colLabel(0) },
            { QStringLiteral("y_cols"), QJsonArray { t->colLabel(1) } }
        };
        const QJsonObject plotResp = srv.handleRpcRequest(req);
        CHECK164(plotResp.contains(QStringLiteral("result")),
                 "164l: plot.xy on numeric col with mixed OVER+ND must succeed");
    }

    std::cout << "Suite 164 PASS" << std::endl;
    return 0;
}
