#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "ErrDialog.h"
#include "Folder.h"
#include "FunctionCurve.h"
#include "Graph.h"
#include "Graph3D.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "MyParser.h"
#include "RecalcEngine.h"
#include "Table.h"
#include "Workbook.h"
#include "core/column/Column.h"
#include "future/core/datatypes/DateTime2StringFilter.h"
#include "future/table/AsciiTableImportFilter.h"
#include "future/table/future_Table.h"

#include <QApplication>
#include <QComboBox>
#include <QDate>
#include <QDateTime>
#include <QFile>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTime>

#include <cmath>
#include <iostream>

#define CHECK152(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "Suite 152 FAIL: " << msg << " (line " << __LINE__ << ")" << std::endl;   \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

namespace {
struct AppWinGuard152
{
    ApplicationWindow *app = nullptr;
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    explicit AppWinGuard152(ApplicationWindow *w)
        : app(w),
          prevNonInteractive(qApp->property("torigraph_noninteractive")),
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
    ~AppWinGuard152()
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
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

void pump152(int ms = 25)
{
    QCoreApplication::processEvents(QEventLoop::AllEvents, ms);
}
} // namespace

int runSuite152OriginFormulaWorkbookFixes(ApplicationWindow *)
{
    std::cout << "Running Suite 152: Origin formula/workbook/error/import fixes..." << std::endl;

    // ---- 152a (S-01): Column insert / remove / insertEmptyColumns formula rewriting ----
    {
        AppWinGuard152 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;
        w->setUiStyle(ApplicationWindow::UiStyle::ToriGraph, false);

        Table *t = w->newTable(QStringLiteral("S01Tbl"), 3, 3);
        CHECK152(t && t->d_future_table, "152a: table creation failed");
        t->setColName(0, QStringLiteral("Time"));
        t->setColName(1, QStringLiteral("Volt"));
        t->setColName(2, QStringLiteral("Out"));
        for (int r = 0; r < 3; ++r) {
            t->setCell(r, 0, double(r + 1));       // 1, 2, 3
            t->setCell(r, 1, double((r + 1) * 10)); // 10, 20, 30
        }
        // Mix positional letter, quoted positional letter, 1-based positional int, cell(row, col), Cell(row, col)
        t->setCommand(2, QStringLiteral("A * 2 + col(\"B\") + col(1) + cell(i, 2) + Cell(i, A)"));
        CHECK152(t->recalculate(2, false), "152a: initial formula evaluation failed");
        // row 0: 1*2 + 10 + 1 + 10 + 1 = 24
        CHECK152(std::abs(t->cell(0, 2) - 24.0) < 1e-9, "152a: unexpected initial Out[0]");
        CHECK152(std::abs(t->cell(2, 2) - 72.0) < 1e-9, "152a: unexpected initial Out[2]");

        // Insert column before index 0 -> ["Inserted", "Time", "Volt", "Out"]
        Column *insCol = new Column(QStringLiteral("Inserted"), SciDAVis::ColumnMode::Numeric);
        insCol->setPlotDesignation(SciDAVis::Y);
        t->d_future_table->insertColumns(0, QList<Column *>{ insCol });
        CHECK152(t->numCols() == 4 && t->colIndex(QStringLiteral("Out")) == 3,
                 "152a: insertColumns shifted Out to index 3");
        CHECK152(t->recalculate(3, false), "152a: formula after insertColumns must succeed");
        CHECK152(std::abs(t->cell(0, 3) - 24.0) < 1e-9 && std::abs(t->cell(2, 3) - 72.0) < 1e-9,
                 "152a: Out values must stay identical after insertColumns before referenced cols");

        // Undo back past recalculate to undo insertColumns -> restores 3 columns, original formula, and values
        QUndoStack *us = t->d_future_table->undoStack();
        while (t->numCols() > 3 && us && us->canUndo())
            us->undo();
        CHECK152(t->numCols() == 3 && t->recalculate(2, false),
                 "152a: undo insertColumns failed");
        CHECK152(std::abs(t->cell(0, 2) - 24.0) < 1e-9, "152a: Out[0] changed after undo insert");

        // Origin-mode insertEmptyColumns on alpha-named columns ["A", "B", "C"]
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        Table *to = w->newTable(QStringLiteral("S01Orig"), 3, 3);
        for (int r = 0; r < 3; ++r) {
            to->setCell(r, 0, double(r + 2));
            to->setCell(r, 1, double((r + 1) * 5));
        }
        to->setCommand(2, QStringLiteral("A * 2 + cell(i, 1)"));
        CHECK152(to->recalculate(2, false), "152a: Origin initial eval failed");
        CHECK152(std::abs(to->cell(0, 2) - 6.0) < 1e-9, "152a: Origin initial Out[0]");
        to->setCellsSelected(0, 0, to->numRows() - 1, 0);
        to->d_future_table->insertEmptyColumns();
        CHECK152(to->numCols() == 4, "152a: insertEmptyColumns added column");
        const int cIdx = to->colIndex(QStringLiteral("C"));
        CHECK152(cIdx == 3, "152a: C moved to index 3");
        CHECK152(to->recalculate(cIdx, false) && std::abs(to->cell(0, cIdx) - 6.0) < 1e-9,
                 "152a: C values preserved after insertEmptyColumns at index 0");

        // Deleting a referenced column must produce explicit non-circular error and clear stale values
        w->setUiStyle(ApplicationWindow::UiStyle::ToriGraph, false);
        Table *td = w->newTable(QStringLiteral("S01Del"), 3, 2);
        td->setColName(0, QStringLiteral("Time"));
        td->setColName(1, QStringLiteral("Calc"));
        for (int r = 0; r < 3; ++r)
            td->setCell(r, 0, double(r + 5));
        td->setCommand(1, QStringLiteral("A * 3"));
        CHECK152(td->recalculate(1, false) && std::abs(td->cell(0, 1) - 15.0) < 1e-9,
                 "152a: S01Del initial calc failed");
        td->d_future_table->removeColumns(0, 1);
        pump152();
        CHECK152(td->numCols() == 1, "152a: removeColumns left 1 col");
        CHECK152(!td->recalculate(0, false), "152a: formula referencing deleted col must fail");
        const QString delErr = td->column(0)->formulaError();
        CHECK152(!delErr.isEmpty() && !delErr.contains(QStringLiteral("Circular"), Qt::CaseInsensitive)
                         && !delErr.contains(QStringLiteral("循環")),
                 "152a: deleted col ref must not report false circular reference");
        CHECK152(td->column(0)->isInvalid(0),
                 "152a: deleted col formula error must invalidate stale cached cell value");

        // Undo removeColumns restores Time, formula, and values
        QUndoStack *usDel = td->d_future_table->undoStack();
        while (td->numCols() < 2 && usDel && usDel->canUndo())
            usDel->undo();
        CHECK152(td->numCols() == 2 && td->recalculate(1, false),
                 "152a: undo removeColumns failed");
        CHECK152(std::abs(td->cell(0, 1) - 15.0) < 1e-9, "152a: undo removeColumns value mismatch");
    }

    // ---- 152b (S-17 & C-87): Legacy log->ln across all contexts; modern formula_log_base="10" preserved ----
    {
        QTemporaryDir tmpDir;
        CHECK152(tmpDir.isValid(), "152b: QTemporaryDir failed");

        // Build legacy .sciprj file WITHOUT formula_log_base="10" containing Matrix, Table, FunctionCurve, AxisFormula, 3D SurfacePlot, and ToriRecalcLinks
        const QString legacyPrjPath = tmpDir.filePath(QStringLiteral("legacy.sciprj"));
        {
            QFile f(legacyPrjPath);
            CHECK152(f.open(QIODevice::WriteOnly | QIODevice::Truncate),
                     "152b: open legacy.sciprj for write failed");
            QTextStream ts(&f);
            ts.setCodec("UTF-8");
            ts << "SciDAVis 0.1.5 project file\n"
               << "<scripting-lang>\tmuParser\n"
               << "<windows>\t4\n"
               << "<matrix>\n"
               << "LegMat\t2\t2\t09.12.2026 10:00:00\n"
               << "geometry\t0\t0\t300\t200\tactive\n"
               << "Formula\tlog(100)\n"
               << "Coordinates\t1\t2\t1\t2\n"
               << "</matrix>\n"
               << "<table>\n"
               << "LegTbl\t3\t2\t09.12.2026 10:00:00\n"
               << "geometry\t0\t0\t300\t200\tactive\n"
               << "header\tA[X]\tB[Y]\n"
               << "ColWidth\t100\t100\n"
               << "<com>\n"
               << "<col nr=\"1\">\n"
               << "log(col(\"A\")) + cell(1, i)\n"
               << "</col>\n"
               << "</com>\n"
               << "ColType\t0;0/6\t0;0/6\n"
               << "Comments\t\t\n"
               << "<data>\n"
               << "0\t100\t0\n"
               << "1\t100\t0\n"
               << "2\t100\t0\n"
               << "</data>\n"
               << "</table>\n"
               << "<multiLayer>\n"
               << "LegGraph\t1\t1\t09.12.2026 10:00:00\n"
               << "geometry\t0\t0\t400\t300\tactive\n"
               << "WindowLabel\t\t0\n"
               << "Margins\t5\t5\t5\t5\n"
               << "Spacing\t5\t5\n"
               << "LayerCanvasSize\t300\t200\n"
               << "Alignement\t0\t0\n"
               << "<graph>\n"
               << "ggeometry\t0\t0\t300\t200\n"
               << "PlotType\t0\n"
               << "Background\t#ffffff\t0\n"
               << "CanvasBackground\t#ffffff\t0\n"
               << "FunctionCurve\t0,log(x),x,1,100\t100\t\t\t0\t1\t#000000\t0\t1\t5\t0\t#000000\t-1\t0\t#000000\t0\t1\n"
               << "<formula>\n"
               << "log(x)\n"
               << "</formula>\n"
               << "<AxisFormula pos=\"0\">\n"
               << "log(x)\n"
               << "</AxisFormula>\n"
               << "</graph>\n"
               << "<ToriRecalcLinks layer=\"0\" xml=\"&lt;RecalcLinks&gt;&lt;Link op=&quot;2&quot; srcTable=&quot;LegTbl&quot;&gt;&lt;Params&gt;{&quot;formula&quot;:&quot;a*log(x)+b&quot;}&lt;/Params&gt;&lt;/Link&gt;&lt;/RecalcLinks&gt;\"/>\n"
               << "</multiLayer>\n"
               << "<SurfacePlot>\n"
               << "Leg3D\t09.12.2026 10:00:00\n"
               << "geometry\t0\t0\t400\t300\tactive\n"
               << "SurfaceFunction\tlog(x*y)\t1\t10\t1\t10\t0\t10\n"
               << "</SurfacePlot>\n"
               << "<log>\n</log>";
            f.close();
        }

        {
            AppWinGuard152 hostGuard(new ApplicationWindow());
            AppWinGuard152 guard(hostGuard.app->openProject(legacyPrjPath));
            ApplicationWindow *w = guard.app;
            CHECK152(w != nullptr, "152b: legacy.sciprj load failed");
            pump152();

            Matrix *lm = w->matrix(QStringLiteral("LegMat"));
            CHECK152(lm, "152b: LegMat missing");
            CHECK152(lm->formula() == QStringLiteral("ln(100)"),
                     "152b: legacy Matrix formula log(100) must migrate to ln(100)");
            CHECK152(lm->recalculate(), "152b: LegMat calculate failed");
            CHECK152(std::abs(lm->cell(0, 0) - std::log(100.0)) < 1e-6,
                     "152b: legacy Matrix value must match ln(100)");

            Table *lt = w->table(QStringLiteral("LegTbl"));
            CHECK152(lt, "152b: LegTbl missing");
            const QString migratedColF = lt->column(1)->formula(0);
            CHECK152(migratedColF.contains(QStringLiteral("ln("))
                             && !migratedColF.contains(QStringLiteral("log(")),
                     "152b: legacy Table <com> log->ln failed");
            CHECK152(migratedColF.contains(QStringLiteral("cell(i, 1)")),
                     "152b: legacy Table <com> cell(1, i) -> cell(i, 1) failed");

            MultiLayer *lg = nullptr;
            for (MyWidget *mw : w->windowsList()) {
                if ((lg = qobject_cast<MultiLayer *>(mw)) && lg->name() == QStringLiteral("LegGraph"))
                    break;
                lg = nullptr;
            }
            CHECK152(lg && lg->activeGraph(), "152b: LegGraph missing");
            FunctionCurve *fc = nullptr;
            for (int ci = 0; ci < lg->activeGraph()->curves(); ++ci) {
                if ((fc = dynamic_cast<FunctionCurve *>(lg->activeGraph()->curve(ci))))
                    break;
            }
            CHECK152(fc && !fc->formulas().isEmpty(), "152b: FunctionCurve missing");
            CHECK152(fc->formulas().first() == QStringLiteral("ln(x)"),
                     "152b: legacy FunctionCurve log(x) must migrate to ln(x)");
            CHECK152(lg->activeGraph()->getAxesFormulas().value(0) == QStringLiteral("ln(x)"),
                     "152b: legacy AxisFormula log(x) must migrate to ln(x)");

            Graph3D *g3 = nullptr;
            for (MyWidget *mw : w->windowsList()) {
                if ((g3 = qobject_cast<Graph3D *>(mw)))
                    break;
            }
            CHECK152(g3 && g3->formula() == QStringLiteral("ln(x*y)"),
                     "152b: legacy SurfacePlot log(x*y) must migrate to ln(x*y)");

            // Check RecalcLink migrated formula via re-serialized project bytes
            const QByteArray resaved = w->saveProjectToByteArray();
            CHECK152(resaved.contains("a*ln(x)+b"),
                     "152b: legacy ToriRecalcLinks fit formula must migrate log->ln");
        }

        // Now save & reload a MODERN project containing log(100) and verify NO log->ln conversion happens!
        const QString modernPrjPath = tmpDir.filePath(QStringLiteral("modern.sciprj"));
        {
            AppWinGuard152 guard(new ApplicationWindow());
            ApplicationWindow *w = guard.app;
            Matrix *mm = w->newMatrix(QStringLiteral("ModMat"), 2, 2);
            mm->setFormula(QStringLiteral("log(100)"));
            CHECK152(mm->recalculate(), "152b: ModMat eval failed");
            Table *mt = w->newTable(QStringLiteral("ModTbl"), 2, 2);
            mt->setCell(0, 0, 100.0);
            mt->setCommand(1, QStringLiteral("log(col(1))"));
            CHECK152(mt->recalculate(1, false), "152b: ModTbl eval failed");
            QStringList fnFormulas{ QStringLiteral("log(x)") };
            QList<double> fnRanges{ 1.0, 100.0 };
            CHECK152(w->newFunctionPlot(int(FunctionCurve::Normal), fnFormulas,
                                        QStringLiteral("x"), fnRanges, 50),
                     "152b: ModGraph creation failed");
            MultiLayer *mg = qobject_cast<MultiLayer *>(w->activeWindow());
            CHECK152(mg && mg->activeGraph(), "152b: ModGraph active graph missing");
            mg->activeGraph()->setAxisFormula(0, QStringLiteral("log(x)"));

            const QByteArray saved = w->saveProjectToByteArray();
            CHECK152(saved.contains("formula_log_base=\"10\""),
                     "152b: saved project header must carry formula_log_base=\"10\"");
            QFile mf(modernPrjPath);
            CHECK152(mf.open(QIODevice::WriteOnly | QIODevice::Truncate),
                     "152b: write modern.sciprj failed");
            mf.write(saved);
            mf.close();
        }
        {
            AppWinGuard152 hostGuard(new ApplicationWindow());
            AppWinGuard152 guard(hostGuard.app->openProject(modernPrjPath));
            ApplicationWindow *w = guard.app;
            CHECK152(w != nullptr, "152b: modern.sciprj reload failed");
            pump152();
            Matrix *mm = w->matrix(QStringLiteral("ModMat"));
            CHECK152(mm && mm->formula() == QStringLiteral("log(100)"),
                     "152b: modern Matrix log(100) must NOT be converted to ln(100)");
            CHECK152(mm->recalculate() && std::abs(mm->cell(0, 0) - 2.0) < 1e-9,
                     "152b: modern Matrix log(100) must evaluate to 2.0");
            Table *mt = w->table(QStringLiteral("ModTbl"));
            CHECK152(mt && mt->column(1)->formula(0) == QStringLiteral("log(col(1))"),
                     "152b: modern Table log() must NOT be converted to ln()");
            CHECK152(mt->recalculate(1, false) && std::abs(mt->cell(0, 1) - 2.0) < 1e-9,
                     "152b: modern Table log(100) must evaluate to 2.0");
            FunctionCurve *mfc = nullptr;
            for (MyWidget *mw : w->windowsList()) {
                if (auto *ml = qobject_cast<MultiLayer *>(mw)) {
                    if (ml->activeGraph()) {
                        CHECK152(ml->activeGraph()->getAxesFormulas().value(0)
                                         == QStringLiteral("log(x)"),
                                 "152b: modern AxisFormula must stay log(x)");
                        for (int ci = 0; ci < ml->activeGraph()->curves(); ++ci) {
                            if ((mfc = dynamic_cast<FunctionCurve *>(ml->activeGraph()->curve(ci))))
                                break;
                        }
                    }
                }
            }
            CHECK152(mfc && !mfc->formulas().isEmpty()
                             && mfc->formulas().first() == QStringLiteral("log(x)"),
                     "152b: modern FunctionCurve must stay log(x)");
        }

        // Template C-87: legacy template migrates log->ln, modern template preserves log
        {
            Table *t = nullptr;
            AppWinGuard152 guard(new ApplicationWindow());
            ApplicationWindow *w = guard.app;
            t = w->newTable(QStringLiteral("TplTbl"), 2, 2);
            QStringList legacyTpl;
            legacyTpl << "header\tA[X]\tB[Y]"
                      << "ColWidth\t100\t100"
                      << "com\t\tlog(col(1)) + cell(1, i)"
                      << "ColType\t0;0/6\t0;0/6"
                      << "Comments\t\t"
                      << "</table>";
            t->restore(legacyTpl);
            CHECK152(t->column(1)->formula(0).contains(QStringLiteral("ln("))
                             && t->column(1)->formula(0).contains(QStringLiteral("cell(i, 1)")),
                     "152b: legacy Table template must migrate log->ln and cell(col,row)->cell(row,col)");

            t->setCommand(1, QStringLiteral("log(col(1))"));
            const QString modernTpl = t->saveAsTemplate(QStringLiteral("geometry\t0\t0\t200\t200\tactive\n"));
            CHECK152(modernTpl.contains(QStringLiteral("FormulaLogBase\t10")),
                     "152b: saveAsTemplate must include FormulaLogBase\\t10");
            t->setCommand(1, QStringLiteral(""));
            QStringList modernLines = modernTpl.split(QLatin1Char('\n'));
            if (modernLines.size() >= 2) {
                modernLines.removeFirst(); // <table>\trows\tcols (consumed by openTemplate)
                modernLines.removeFirst(); // geometry... (consumed by openTemplate)
            }
            t->restore(modernLines);
            CHECK152(t->column(1)->formula(0) == QStringLiteral("log(col(1))"),
                     "152b: modern Table template must NOT migrate log->ln");
        }
    }

    // ---- 152c (A-43): cell(row, col) identical in Origin and ToriGraph modes ----
    {
        AppWinGuard152 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);

        Table *t = w->newTable(QStringLiteral("A43Tbl"), 3, 4);
        t->setColName(0, QStringLiteral("A"));
        t->setColName(1, QStringLiteral("B"));
        t->setColName(2, QStringLiteral("C"));
        t->setColName(3, QStringLiteral("D"));
        for (int r = 0; r < 3; ++r) {
            t->setCell(r, 0, double(r + 1));       // 1, 2, 3
            t->setCell(r, 1, double((r + 1) * 10)); // 10, 20, 30
        }
        t->setCommand(2, QStringLiteral("cell(1, 2) + 0"));
        t->setCommand(3, QStringLiteral("cell(\"A\", 2) + Cell(2, 1)"));

        CHECK152(t->recalculate(2, false) && std::abs(t->cell(0, 2) - 10.0) < 1e-9,
                 "152c: Origin mode cell(1, 2) must evaluate to row 1 col 2 = 10");
        CHECK152(t->recalculate(3, false) && std::abs(t->cell(0, 3) - 4.0) < 1e-9,
                 "152c: Origin mode cell(\"A\", 2) + Cell(2, 1) must evaluate to 4");

        // Switch to ToriGraph mode and recalculate: result MUST NOT flip!
        w->setUiStyle(ApplicationWindow::UiStyle::ToriGraph, false);
        CHECK152(t->recalculate(2, false) && std::abs(t->cell(0, 2) - 10.0) < 1e-9,
                 "152c: ToriGraph mode cell(1, 2) must stay 10 (mode-independent!)");
        CHECK152(t->recalculate(3, false) && std::abs(t->cell(0, 3) - 4.0) < 1e-9,
                 "152c: ToriGraph mode cell(\"A\", 2) + Cell(2, 1) must stay 4");
    }

    // ---- 152d (A-32 & B-107): round(x, n), prec(x, p), case-insensitive, error clears stale values ----
    {
        AppWinGuard152 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);

        Table *t = w->newTable(QStringLiteral("A32Tbl"), 3, 4);
        t->setColName(0, QStringLiteral("Voltage"));
        t->setColName(1, QStringLiteral("Current"));
        t->setColName(2, QStringLiteral("Power"));
        t->setColName(3, QStringLiteral("Out"));
        t->setCell(0, 0, 3.14159);
        t->setCell(1, 0, 1234.56);
        t->setCell(2, 0, 0.012345);
        t->setCell(0, 1, 2.0);
        t->setCell(1, 1, 3.0);
        t->setCell(2, 1, 4.0);

        // Unambiguous case-insensitive column lookup
        t->setCommand(2, QStringLiteral("voltage * CURRENT"));
        CHECK152(t->recalculate(2, false), "152d: case-insensitive column lookup failed");
        CHECK152(std::abs(t->cell(0, 2) - 6.28318) < 1e-5,
                 "152d: voltage * CURRENT calculation mismatch");

        // round(x), round(x, n), prec(x, p)
        t->setCommand(3, QStringLiteral("round(3.14159, 2)"));
        CHECK152(t->recalculate(3, false) && std::abs(t->cell(0, 3) - 3.14) < 1e-9,
                 "152d: round(3.14159, 2) failed");
        t->setCommand(3, QStringLiteral("round(1234.5, -2)"));
        CHECK152(t->recalculate(3, false) && std::abs(t->cell(0, 3) - 1200.0) < 1e-9,
                 "152d: round(1234.5, -2) failed");
        t->setCommand(3, QStringLiteral("prec(1234.56, 3)"));
        CHECK152(t->recalculate(3, false) && std::abs(t->cell(0, 3) - 1230.0) < 1e-9,
                 "152d: prec(1234.56, 3) failed");
        t->setCommand(3, QStringLiteral("prec(0.012345, 2)"));
        CHECK152(t->recalculate(3, false) && std::abs(t->cell(0, 3) - 0.012) < 1e-12,
                 "152d: prec(0.012345, 2) failed");

        // MyParser parity for round(x, n) and prec(x, p)
        MyParser mp;
        mp.SetExpr(QStringLiteral("round(3.14159, 2) + prec(1234.56, 3)"));
        CHECK152(std::abs(mp.Eval() - 1233.14) < 1e-9, "152d: MyParser round/prec eval failed");

        // B-107: Formula error must NOT keep previous values!
        t->setCommand(3, QStringLiteral("A * 2"));
        CHECK152(t->recalculate(3, false) && !t->column(3)->isInvalid(0)
                         && std::abs(t->cell(0, 3) - 6.28318) < 1e-5,
                 "152d/B-107: valid baseline failed");
        t->setCommand(3, QStringLiteral("unknown_fn_xyz(1)"));
        CHECK152(!t->recalculate(3, false) && !t->column(3)->formulaError().isEmpty(),
                 "152d/B-107: unknown_fn_xyz must fail with formulaError");
        CHECK152(t->column(3)->isInvalid(0) && t->column(3)->isInvalid(1)
                         && t->column(3)->isInvalid(2),
                 "152d/B-107: stale cell values must be invalidated/cleared on formula error");

        // Ambiguous case-insensitive names ["Temp", "temp", "Val"] must NOT guess
        Table *tAmb = w->newTable(QStringLiteral("AmbTbl"), 2, 3);
        tAmb->setColName(0, QStringLiteral("Temp"));
        tAmb->setColName(1, QStringLiteral("temp"));
        tAmb->setColName(2, QStringLiteral("Val"));
        tAmb->setCell(0, 0, 10.0);
        tAmb->setCell(0, 1, 20.0);
        tAmb->setCommand(2, QStringLiteral("col(\"TEMP\")"));
        CHECK152(!tAmb->recalculate(2, false) && tAmb->column(2)->isInvalid(0),
                 "152d: ambiguous case-insensitive name TEMP must fail");
    }

    // ---- 152e (S-11): ErrDialog must exclude Y/Z and plotted columns, leave blank (-1) when none ----
    {
        AppWinGuard152 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;

        // Case 1: [X1, Y1, Y2] where both Y1 and Y2 are plotted -> ErrDialog must leave blank (-1)
        Table *tNoErr = w->newTable(QStringLiteral("S11NoErr"), 4, 3);
        tNoErr->setColPlotDesignation(0, SciDAVis::X);
        tNoErr->setColPlotDesignation(1, SciDAVis::Y);
        tNoErr->setColPlotDesignation(2, SciDAVis::Y);
        for (int r = 0; r < 4; ++r) {
            tNoErr->setCell(r, 0, double(r + 1));
            tNoErr->setCell(r, 1, double(r + 10));
            tNoErr->setCell(r, 2, double(r + 20));
        }
        QList<MyWidget *> tbls{ tNoErr };
        ErrDialog ed(w);
        ed.setCurveNames(QStringList{ QStringLiteral("S11NoErr_2"), QStringLiteral("S11NoErr_3") });
        ed.setSrcTables(&tbls);
        ed.selectSrcTable(0);
        const QList<QComboBox *> combos = ed.findChildren<QComboBox *>();
        CHECK152(combos.size() >= 3 && combos.at(2)->currentIndex() == -1,
                 "152e: ErrDialog must leave error column blank (-1) when only X/Y columns exist");

        // Case 2: [X1, Y1, Aux] where Aux has [None] designation -> ErrDialog must leave blank (-1) (S-11)
        Table *tWithAux = w->newTable(QStringLiteral("S11Aux"), 4, 3);
        tWithAux->setColPlotDesignation(0, SciDAVis::X);
        tWithAux->setColPlotDesignation(1, SciDAVis::Y);
        tWithAux->setColPlotDesignation(2, SciDAVis::noDesignation);
        QList<MyWidget *> tbls2{ tWithAux };
        ErrDialog ed2(w);
        ed2.setCurveNames(QStringList{ QStringLiteral("S11Aux_2") });
        ed2.setSrcTables(&tbls2);
        ed2.selectSrcTable(0);
        const QList<QComboBox *> combos2 = ed2.findChildren<QComboBox *>();
        CHECK152(combos2.size() >= 3 && combos2.at(2)->currentIndex() == -1,
                 "152e: ErrDialog must not auto-select [None] numeric column");

        // Case 3: [X1, Y1, Err1] where Err1 has [yErr] designation -> ErrDialog auto-selects Err1 (idx=2)
        Table *tWithYErr = w->newTable(QStringLiteral("S11YErr"), 4, 3);
        tWithYErr->setColPlotDesignation(0, SciDAVis::X);
        tWithYErr->setColPlotDesignation(1, SciDAVis::Y);
        tWithYErr->setColPlotDesignation(2, SciDAVis::yErr);
        QList<MyWidget *> tbls3{ tWithYErr };
        ErrDialog ed3(w);
        ed3.setCurveNames(QStringList{ QStringLiteral("S11YErr_2") });
        ed3.setSrcTables(&tbls3);
        ed3.selectSrcTable(0);
        const QList<QComboBox *> combos3 = ed3.findChildren<QComboBox *>();
        CHECK152(combos3.size() >= 3 && combos3.at(2)->currentIndex() == 2,
                 "152e: ErrDialog should auto-select explicit [yErr] column");
    }

    // ---- 152f (A-44 & C-84): Workbook naming Book1/Book2, first tab Sheet1, window title & XML sheet_label ----
    {
        QTemporaryDir tmpDir;
        CHECK152(tmpDir.isValid(), "152f: QTemporaryDir failed");
        const QString prjPath = tmpDir.filePath(QStringLiteral("wb_label.sciprj"));

        {
            AppWinGuard152 guard(new ApplicationWindow());
            ApplicationWindow *w = guard.app;
            w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
            pump152();

            WorkbookManager *wm = WorkbookManager::instance(w);
            // createBook() must yield Book1 (or Book2 if Book1 exists), never bare "Book"
            const QString b1 = wm->createBook();
            CHECK152(b1 == QStringLiteral("Book1") || b1 == QStringLiteral("Book2"),
                     "152f/A-44: first createBook() must name Book1/Book2, never Book");
            const QString b2 = wm->createBook();
            CHECK152(b2 == (b1 == QStringLiteral("Book1") ? QStringLiteral("Book2")
                                                          : QStringLiteral("Book3")),
                     "152f/A-44: second createBook() must increment BookN");

            // Add sheet to b2 -> first tab must be "Sheet1" and windowTitle must match b2
            Table *s2 = wm->addSheet(b2);
            pump152();
            CHECK152(s2 != nullptr, "152f/A-44: addSheet failed");
            CHECK152(s2->windowTitle() == b2,
                     "152f/A-44: windowTitle after addSheet must equal workbook name");
            QTabBar *tabs = s2->findChild<QTabBar *>(QStringLiteral("torigraph_workbook_tabs"));
            CHECK152(tabs && tabs->count() == 2, "152f/A-44: expected 2 sheet tabs");
            CHECK152(tabs->tabText(0) == QStringLiteral("Sheet1"),
                     "152f/A-44: first sheet tab must show Sheet1 instead of workbook name");

            // C-84: custom _tg_sheet_label on sheet 0 survives .sciprj XML save & reload
            QList<Table *> b2Sheets = wm->sheets(b2);
            CHECK152(!b2Sheets.isEmpty() && b2Sheets.first(), "152f/C-84: book sheet 0 missing");
            b2Sheets.first()->setProperty("_tg_sheet_label", QStringLiteral("SensorData"));
            b2Sheets.first()->syncOriginWorksheetTabBar();
            wm->setCurrentSheet(b2Sheets.first(), true);
            pump152();
            tabs = b2Sheets.first()->findChild<QTabBar *>(
                    QStringLiteral("torigraph_workbook_tabs"));
            CHECK152(tabs && tabs->tabText(0) == QStringLiteral("SensorData"),
                     "152f/C-84: custom _tg_sheet_label must show on first tab before save");

            const QByteArray bytes = w->saveProjectToByteArray();
            QFile pf(prjPath);
            CHECK152(pf.open(QIODevice::WriteOnly | QIODevice::Truncate),
                     "152f/C-84: open save file failed");
            pf.write(bytes);
            pf.close();
        }
        {
            AppWinGuard152 hostGuard(new ApplicationWindow());
            AppWinGuard152 guard(hostGuard.app->openProject(prjPath));
            ApplicationWindow *w = guard.app;
            CHECK152(w != nullptr, "152f/C-84: reload project failed");
            w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
            pump152();
            WorkbookManager *wm = WorkbookManager::existing(w);
            const QString targetBook =
                    (wm && wm->hasBook(QStringLiteral("Book2"))) ? QStringLiteral("Book2")
                                                                 : QStringLiteral("Book3");
            CHECK152(wm && wm->hasBook(targetBook), "152f/C-84: workbook missing after load");
            QList<Table *> sheets = wm->sheets(targetBook);
            CHECK152(!sheets.isEmpty() && sheets.first(), "152f/C-84: Book2 sheet 0 missing after load");
            CHECK152(sheets.first()->property("_tg_sheet_label").toString()
                             == QStringLiteral("SensorData"),
                     "152f/C-84: _tg_sheet_label must survive XML project save/load");
            CHECK152(wm->sheetDisplayLabel(sheets.first()) == QStringLiteral("SensorData"),
                     "152f/C-84: sheetDisplayLabel must return restored SensorData");
        }
    }

    // ---- 152g (B-110): ISO DateTime/Date auto-detection as DateTime (X) in AsciiTableImportFilter ----
    {
        const QString csv = QStringLiteral(
                "Timestamp,Value,RatioText\n"
                "2026-12-01 09:00:00,10.5,1/2\n"
                "2026-12-01 09:05:30,20.5,3/4\n"
                "2026-12-01 09:10:00,30.5,5/6\n");
        AsciiTableImportFilter::ImportReport rep;
        std::unique_ptr<future::Table> ft(
                AsciiTableImportFilter::importDroppedTextData(csv.toUtf8(), QStringLiteral("IsoCsv"),
                                                              QString(), &rep));
        CHECK152(ft && ft->columnCount() == 3 && ft->rowCount() == 3,
                 "152g: CSV import dimensions mismatch");
        Column *c0 = ft->column(0);
        Column *c1 = ft->column(1);
        Column *c2 = ft->column(2);
        CHECK152(c0 && c0->columnMode() == SciDAVis::ColumnMode::DateTime,
                 "152g: ISO datetime column must be ColumnMode::DateTime");
        CHECK152(c0->plotDesignation() == SciDAVis::X,
                 "152g: ISO datetime column must default to SciDAVis::X");
        CHECK152(c0->dateTimeAt(0).date() == QDate(2026, 12, 1)
                         && c0->dateTimeAt(0).time() == QTime(9, 0, 0),
                 "152g: parsed DateTime value mismatch");
        CHECK152(c1 && c1->columnMode() == SciDAVis::ColumnMode::Numeric
                         && c1->plotDesignation() == SciDAVis::Y,
                 "152g: numeric value column must be Numeric Y");
        CHECK152(c2 && c2->columnMode() == SciDAVis::ColumnMode::Text,
                 "152g: ambiguous fraction text 1/2 must stay Text");

        // Also test ISO T-separated datetime with fractional seconds, while date-only / time-only stay Text (105d4)
        const QString csvCombined = QStringLiteral(
                "Stamp,DateOnly,TimeOnly,Temp\n"
                "2026-12-01T09:00:00.250,2026-01-01,12:00:00,25.0\n"
                "2026-12-02T09:30:00.500,2026-01-02,12:30:00,26.5\n");
        std::unique_ptr<future::Table> ftd(
                AsciiTableImportFilter::importDroppedTextData(csvCombined.toUtf8(),
                                                              QStringLiteral("IsoCombined"),
                                                              QString(), nullptr));
        CHECK152(ftd && ftd->column(0)->columnMode() == SciDAVis::ColumnMode::DateTime
                         && ftd->column(0)->plotDesignation() == SciDAVis::X
                         && ftd->column(0)->dateTimeAt(1).date() == QDate(2026, 12, 2)
                         && ftd->column(0)->dateTimeAt(1).time().msec() == 500,
                 "152g: ISO combined T-datetime column must import as DateTime X");
        CHECK152(ftd->column(1)->columnMode() == SciDAVis::ColumnMode::Text
                         && ftd->column(2)->columnMode() == SciDAVis::ColumnMode::Text
                         && ftd->column(3)->columnMode() == SciDAVis::ColumnMode::Numeric,
                 "152g: date-only and time-only columns must stay Text (Suite 105 parity)");
    }

    std::cout << "Suite 152 PASSED" << std::endl;
    return 0;
}
