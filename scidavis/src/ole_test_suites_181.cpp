/***************************************************************************
    File                 : ole_test_suites_181.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 181: matrix.set_formula cell(i,j),
                           _tg_mixed_texts in Text/get_cell/CSV/ASCII export &
                           90% numeric paste/import (+ Undo), leading BOM strip
                           in paste_tsv/pasteText, and comment XML backslash
                           roundtrip + legacy compatibility.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Matrix.h"
#include "PythonAutomationServer.h"
#include "Table.h"
#include "core/Project.h"
#include "core/column/Column.h"
#include "lib/XmlStreamReader.h"
#include "table/future_Table.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTextStream>
#include <QUndoStack>

#include <cmath>
#include <iostream>

namespace {

int g181Failures = 0;

#define CHECK181(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] " << msg << " (line " << __LINE__ << ")" << std::endl;            \
            ++g181Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct AppWinGuard181
{
    ApplicationWindow *win = nullptr;
    explicit AppWinGuard181(ApplicationWindow *w) : win(w)
    {
        win->setHeadlessMode(true);
        win->applyUserSettings();
        win->confirmCloseTable = false;
        win->confirmCloseMatrix = false;
        win->confirmClosePlot2D = false;
        win->confirmClosePlot3D = false;
        win->confirmCloseFolder = false;
        win->confirmCloseNotes = false;
    }
    ~AppWinGuard181()
    {
        if (win) {
            win->savedProject();
            win->setOleEmbeddedMode(true);
            delete win;
            QCoreApplication::processEvents();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        }
    }
    ApplicationWindow *operator->() const { return win; }
};

QJsonObject callRpc181(PythonAutomationServer &srv, const QString &method, const QJsonObject &params)
{
    QJsonObject req;
    req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    req[QStringLiteral("id")] = 1;
    req[QStringLiteral("method")] = method;
    req[QStringLiteral("params")] = params;
    return srv.handleRpcRequest(req);
}

QString readTextFile181(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    return QString::fromUtf8(f.readAll());
}

} // namespace

int runSuite181MatrixCellMixedExportPasteBomAndComments(ApplicationWindow *)
{
    std::cout << "Running Suite 181: matrix cell(i,j), mixed-text export/get_cell/90%-paste, "
                 "UTF-8 BOM paste, and comment XML backslash roundtrip..."
              << std::endl;
    g181Failures = 0;

    QTemporaryDir tmpDir;
    CHECK181(tmpDir.isValid(), "181: failed to create temp dir");

    // ---- 181a: matrix.set_formula accepts cell(i, j) and rejects invalid formulas --------------
    {
        AppWinGuard181 w(new ApplicationWindow());
        PythonAutomationServer srv(w.win);

        const QJsonObject cr = callRpc181(
                srv, QStringLiteral("matrix.create"),
                QJsonObject{ { QStringLiteral("rows"), 3 },
                             { QStringLiteral("cols"), 4 },
                             { QStringLiteral("name"), QStringLiteral("MVal") } });
        CHECK181(cr.contains(QStringLiteral("result")), "181a: matrix.create failed");

        Matrix *m = w->matrix(QStringLiteral("MVal"));
        CHECK181(m != nullptr, "181a: MVal matrix missing");
        if (m) {
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 4; ++c)
                    m->setCell(r, c, double(r * 4 + c + 1));

            const QJsonObject sf = callRpc181(
                    srv, QStringLiteral("matrix.set_formula"),
                    QJsonObject{
                            { QStringLiteral("matrix"), QStringLiteral("MVal") },
                            { QStringLiteral("formula"),
                              QStringLiteral("cell(i, j)*10 + log(100) + x - y") } });
            CHECK181(sf.contains(QStringLiteral("result"))
                             && sf.value(QStringLiteral("result"))
                                        .toObject()
                                        .value(QStringLiteral("ok"))
                                        .toBool(),
                     "181a: matrix.set_formula rejected valid cell(i, j) formula");
            // Default x/y range on Matrix is 1..10
            const double dx = (m->xEnd() - m->xStart()) / 3.0;
            const double dy = (m->yEnd() - m->yStart()) / 2.0;
            const double expected00 = 1.0 * 10.0 + 2.0 + m->xStart() - m->yStart();
            const double expected23 = 12.0 * 10.0 + 2.0 + (m->xStart() + 3.0 * dx)
                    - (m->yStart() + 2.0 * dy);
            CHECK181(std::abs(m->cell(0, 0) - expected00) < 1e-9
                             && std::abs(m->cell(2, 3) - expected23) < 1e-9,
                     "181a: matrix cell(i, j) evaluated wrong values");

            // Check math function + constant e also accepted
            const QJsonObject sfPow = callRpc181(
                    srv, QStringLiteral("matrix.set_formula"),
                    QJsonObject{ { QStringLiteral("matrix"), QStringLiteral("MVal") },
                                 { QStringLiteral("formula"), QStringLiteral("pow(x, 2) + e") } });
            CHECK181(sfPow.contains(QStringLiteral("result"))
                             && sfPow.value(QStringLiteral("result"))
                                        .toObject()
                                        .value(QStringLiteral("ok"))
                                        .toBool(),
                     "181a: matrix.set_formula rejected pow(x, 2) + e");

            // Invalid formulas must still fail with error
            const QJsonObject badVar = callRpc181(
                    srv, QStringLiteral("matrix.set_formula"),
                    QJsonObject{ { QStringLiteral("matrix"), QStringLiteral("MVal") },
                                 { QStringLiteral("formula"),
                                   QStringLiteral("unknown_var + 1") } });
            CHECK181(badVar.contains(QStringLiteral("error")),
                     "181a: matrix.set_formula should reject unknown variable");

            const QJsonObject badCell = callRpc181(
                    srv, QStringLiteral("matrix.set_formula"),
                    QJsonObject{ { QStringLiteral("matrix"), QStringLiteral("MVal") },
                                 { QStringLiteral("formula"), QStringLiteral("cell(i)") } });
            CHECK181(badCell.contains(QStringLiteral("error")),
                     "181a: matrix.set_formula should reject 1-arg cell(i)");
        }
    }

    // ---- 181b: _tg_mixed_texts in ::Table::text, exportASCII, get_cell, export_csv ------------
    {
        AppWinGuard181 w(new ApplicationWindow());
        PythonAutomationServer srv(w.win);
        Table *t = w->newTable(QStringLiteral("MixedKeepProbe"), 15, 2);
        for (int r = 0; r < 15; ++r) {
            t->setCell(r, 0, double(r));
            t->setCell(r, 1, double(r * 10));
        }

        QStringList pasteLines;
        for (int r = 0; r < 12; ++r) {
            if (r == 5)
                pasteLines << QStringLiteral("%1\tOVER").arg(r);
            else if (r == 6)
                pasteLines << QStringLiteral("%1\tND").arg(r);
            else if (r == 7)
                pasteLines << QStringLiteral("%1\ta, b").arg(r);
            else
                pasteLines << QStringLiteral("%1\t%2").arg(r).arg(100 + r);
        }
        // Note: 10 numbers + 2 stray ("OVER", "a, b") + 1 missing ("ND") + 3 other valid (12..14)
        // -> totalValid = 13, strayNonNum = 2 -> staysNumeric? 13*10=130 < 15*9=135!
        // Let's keep 1 stray in 12 rows (11 numbers + 1 OVER -> total 14 valid, 1 stray -> 140 >= 135).
        pasteLines[7] = QStringLiteral("7\t107");
        const QJsonObject pResp = callRpc181(
                srv, QStringLiteral("table.paste_tsv"),
                QJsonObject{ { QStringLiteral("table"), QStringLiteral("MixedKeepProbe") },
                             { QStringLiteral("text"), pasteLines.join(QLatin1Char('\n')) },
                             { QStringLiteral("header"), false },
                             { QStringLiteral("start_row"), 0 },
                             { QStringLiteral("start_col"), 0 } });
        CHECK181(pResp.contains(QStringLiteral("result")), "181b: table.paste_tsv failed");
        Column *col1 = t->column(1);
        CHECK181(col1 && col1->columnMode() == SciDAVis::ColumnMode::Numeric
                         && col1->isInvalid(5)
                         && future::Table::mixedCellText(col1, 5) == QStringLiteral("OVER"),
                 "181b: col 1 must stay Numeric and keep 'OVER' in _tg_mixed_texts");

        // Also test a comma-containing mixed text directly via setMixedCellTextWithUndo
        t->d_future_table->setMixedCellTextWithUndo(col1, 14, QStringLiteral("x, y"));
        col1->setInvalid(14, true);

        CHECK181(t->text(5, 1) == QStringLiteral("OVER"),
                 "181b: Table::text(5, 1) must return 'OVER'");
        CHECK181(t->text(6, 1).isEmpty(),
                 "181b: Table::text(6, 1) for missing 'ND' must be empty");

        const QJsonObject cell5 = callRpc181(
                srv, QStringLiteral("table.get_cell"),
                QJsonObject{ { QStringLiteral("table"), QStringLiteral("MixedKeepProbe") },
                             { QStringLiteral("row"), 5 },
                             { QStringLiteral("col"), 1 } });
        const QJsonObject res5 = cell5.value(QStringLiteral("result")).toObject();
        CHECK181(res5.value(QStringLiteral("invalid")).toBool()
                         && res5.value(QStringLiteral("text")).toString() == QStringLiteral("OVER")
                         && res5.value(QStringLiteral("value")).toString() == QStringLiteral("OVER"),
                 "181b: table.get_cell(5, 1) must return text='OVER' and value='OVER'");

        const QJsonObject cell6 = callRpc181(
                srv, QStringLiteral("table.get_cell"),
                QJsonObject{ { QStringLiteral("table"), QStringLiteral("MixedKeepProbe") },
                             { QStringLiteral("row"), 6 },
                             { QStringLiteral("col"), 1 } });
        const QJsonObject res6 = cell6.value(QStringLiteral("result")).toObject();
        CHECK181(res6.value(QStringLiteral("invalid")).toBool()
                         && res6.value(QStringLiteral("text")).toString().isEmpty()
                         && res6.value(QStringLiteral("value")).isNull(),
                 "181b: table.get_cell(6, 1) for 'ND' must return empty text and null value");

        const QString csvRpcPath = tmpDir.filePath(QStringLiteral("mixed_rpc.csv"));
        const QJsonObject expResp = callRpc181(
                srv, QStringLiteral("table.export_csv"),
                QJsonObject{ { QStringLiteral("table"), QStringLiteral("MixedKeepProbe") },
                             { QStringLiteral("path"), csvRpcPath } });
        CHECK181(expResp.contains(QStringLiteral("result")), "181b: table.export_csv failed");
        const QString csvRpcBody = readTextFile181(csvRpcPath);
        CHECK181(csvRpcBody.contains(QStringLiteral("5,OVER\n"))
                         && csvRpcBody.contains(QStringLiteral("6,\n"))
                         && csvRpcBody.contains(QStringLiteral("14,\"x, y\"")),
                 "181b: table.export_csv dropped or misquoted mixed text: "
                         << csvRpcBody.toStdString());

        const QString csvGuiPath = tmpDir.filePath(QStringLiteral("mixed_gui.csv"));
        CHECK181(t->exportASCII(csvGuiPath, QStringLiteral(","), false, false),
                 "181b: Table::exportASCII failed");
        const QString csvGuiBody = readTextFile181(csvGuiPath);
        CHECK181(csvGuiBody.contains(QStringLiteral("5,OVER\n"))
                         && csvGuiBody.contains(QStringLiteral("6,\n"))
                         && csvGuiBody.contains(QStringLiteral("14,\"x, y\"")),
                 "181b: Table::exportASCII dropped or misquoted mixed text: "
                         << csvGuiBody.toStdString());
    }

    // ---- 181c: new/empty paste_tsv & app.import_csv 90% numeric rule + Undo/Redo -------------
    {
        AppWinGuard181 w(new ApplicationWindow());
        PythonAutomationServer srv(w.win);

        CHECK181(callRpc181(srv, QStringLiteral("table.create"),
                            QJsonObject{ { QStringLiteral("rows"), 15 },
                                         { QStringLiteral("cols"), 2 },
                                         { QStringLiteral("name"), QStringLiteral("Empty90") } })
                         .contains(QStringLiteral("result")),
                 "181c: table.create failed");
        Table *t = w->table(QStringLiteral("Empty90"));
        CHECK181(t != nullptr, "181c: Empty90 missing");

        QStringList tsvLines;
        for (int r = 0; r < 12; ++r)
            tsvLines << QStringLiteral("%1\t%2").arg(r).arg(r == 5 ? QStringLiteral("OVER")
                                                                   : QString::number(10 + r));
        const QJsonObject pResp = callRpc181(
                srv, QStringLiteral("table.paste_tsv"),
                QJsonObject{ { QStringLiteral("table"), QStringLiteral("Empty90") },
                             { QStringLiteral("text"), tsvLines.join(QLatin1Char('\n')) },
                             { QStringLiteral("header"), false } });
        CHECK181(pResp.contains(QStringLiteral("result")), "181c: paste_tsv into empty failed");
        Column *col1 = t ? t->column(1) : nullptr;
        CHECK181(col1 && col1->columnMode() == SciDAVis::ColumnMode::Numeric
                         && col1->isInvalid(5)
                         && future::Table::mixedCellText(col1, 5) == QStringLiteral("OVER")
                         && t->text(5, 1) == QStringLiteral("OVER"),
                 "181c: paste_tsv empty-col 90% path dropped 'OVER'");

        // Undo / Redo check
        if (t && t->d_future_table && t->d_future_table->undoStack()) {
            QUndoStack *us = t->d_future_table->undoStack();
            us->undo();
            CHECK181(future::Table::mixedCellText(col1, 5).isEmpty() && col1->isInvalid(0),
                     "181c: Undo must clear 'OVER' and pasted values");
            us->redo();
            CHECK181(col1->columnMode() == SciDAVis::ColumnMode::Numeric
                             && col1->isInvalid(5)
                             && future::Table::mixedCellText(col1, 5) == QStringLiteral("OVER")
                             && std::abs(col1->valueAt(0) - 10.0) < 1e-12,
                     "181c: Redo must restore 'OVER' and pasted values");
        }

        // app.import_csv 90% numeric rule
        const QString csvInPath = tmpDir.filePath(QStringLiteral("import_90.csv"));
        {
            QFile f(csvInPath);
            CHECK181(f.open(QIODevice::WriteOnly | QIODevice::Text), "181c: write csv failed");
            QTextStream ts(&f);
            ts << "Idx,Val\n";
            for (int r = 0; r < 12; ++r)
                ts << r << "," << (r == 5 ? QStringLiteral("OVER") : QString::number(20 + r))
                   << "\n";
        }
        const QJsonObject impResp = callRpc181(
                srv, QStringLiteral("app.import_csv"),
                QJsonObject{ { QStringLiteral("path"), csvInPath },
                             { QStringLiteral("name"), QStringLiteral("Imported90") } });
        CHECK181(impResp.contains(QStringLiteral("result")), "181c: app.import_csv failed");
        Table *impT = w->table(QStringLiteral("Imported90"));
        CHECK181(impT != nullptr, "181c: Imported90 missing");
        if (impT) {
            Column *ic1 = impT->column(1);
            CHECK181(ic1 && ic1->columnMode() == SciDAVis::ColumnMode::Numeric
                             && ic1->isInvalid(5)
                             && future::Table::mixedCellText(ic1, 5) == QStringLiteral("OVER")
                             && impT->text(5, 1) == QStringLiteral("OVER"),
                     "181c: app.import_csv 90% path dropped 'OVER'");
        }
    }

    // ---- 181d: UTF-8 BOM (U+FEFF) stripped in table.paste_tsv and Table::pasteText -------------
    {
        AppWinGuard181 w(new ApplicationWindow());
        PythonAutomationServer srv(w.win);

        const QString bomHeaderTsv = QStringLiteral("\ufeffStrain\tStress\n0.1\t100\n0.2\t200\n");
        const QJsonObject r1 = callRpc181(
                srv, QStringLiteral("table.paste_tsv"),
                QJsonObject{ { QStringLiteral("name"), QStringLiteral("BomHeaderRpc") },
                             { QStringLiteral("text"), bomHeaderTsv } });
        CHECK181(r1.contains(QStringLiteral("result")), "181d: BOM header paste_tsv failed");
        Table *t1 = w->table(QStringLiteral("BomHeaderRpc"));
        CHECK181(t1 && t1->colLabel(0) == QStringLiteral("Strain")
                         && t1->colLabel(1) == QStringLiteral("Stress")
                         && t1->column(0)->columnMode() == SciDAVis::ColumnMode::Numeric
                         && std::abs(t1->cell(0, 0) - 0.1) < 1e-12,
                 "181d: paste_tsv left BOM in col0 header: '"
                         << (t1 ? t1->colLabel(0).toStdString() : std::string("null")) << "'");

        const QString bomNoHdrTsv = QStringLiteral("\ufeff1.0\t2.0\n3.0\t4.0\n");
        const QJsonObject r2 = callRpc181(
                srv, QStringLiteral("table.paste_tsv"),
                QJsonObject{ { QStringLiteral("name"), QStringLiteral("BomNumRpc") },
                             { QStringLiteral("text"), bomNoHdrTsv },
                             { QStringLiteral("header"), false } });
        CHECK181(r2.contains(QStringLiteral("result")), "181d: BOM numeric paste_tsv failed");
        Table *t2 = w->table(QStringLiteral("BomNumRpc"));
        CHECK181(t2 && t2->column(0)->columnMode() == SciDAVis::ColumnMode::Numeric
                         && std::abs(t2->cell(0, 0) - 1.0) < 1e-12,
                 "181d: paste_tsv with BOM forced col0 to Text or corrupted 1.0");

        const QJsonObject rBomOnly = callRpc181(
                srv, QStringLiteral("table.paste_tsv"),
                QJsonObject{ { QStringLiteral("name"), QStringLiteral("BomOnly") },
                             { QStringLiteral("text"), QStringLiteral("\ufeff") } });
        CHECK181(rBomOnly.contains(QStringLiteral("error")),
                 "181d: BOM-only paste_tsv should be rejected as empty");

        // GUI Table::pasteText (BomGui1 has OriginPro column name "A", so pasteText puts the
        // pasted header in longName while keeping short name "A")
        Table *tg1 = w->newTable(QStringLiteral("BomGui1"), 4, 2);
        tg1->setCellsSelected(0, 0, 0, 0);
        CHECK181(tg1->pasteText(bomHeaderTsv, false), "181d: Table::pasteText BOM header failed");
        CHECK181(tg1->column(0)->longName() == QStringLiteral("Strain")
                         && std::abs(tg1->cell(0, 0) - 0.1) < 1e-12,
                 "181d: Table::pasteText left BOM in col0 header: label='"
                         << tg1->colLabel(0).toStdString()
                         << "' long='" << tg1->column(0)->longName().toStdString()
                         << "' cell00=" << tg1->cell(0, 0));

        Table *tg2 = w->newTable(QStringLiteral("BomGui2"), 4, 2);
        tg2->setCellsSelected(0, 0, 0, 0);
        CHECK181(tg2->pasteText(bomNoHdrTsv, false), "181d: Table::pasteText BOM numeric failed");
        CHECK181(tg2->column(0)->columnMode() == SciDAVis::ColumnMode::Numeric
                         && std::abs(tg2->cell(0, 0) - 1.0) < 1e-12,
                 "181d: Table::pasteText with BOM forced col0 to Text");
    }

    // ---- 181e: AbstractAspect comment escaping roundtrip & legacy compatibility ---------------
    {
        const QString pathComment = QStringLiteral("C:\\data\\notes.csv");
        const QString mixedComment = QStringLiteral("C:\\data\\notes\nline2\\n\\end");
        const QString plainMultiline = QStringLiteral("first line\nsecond line");

        const QString prjPath = tmpDir.filePath(QStringLiteral("comment_roundtrip.sciprj"));
        {
            AppWinGuard181 w(new ApplicationWindow());
            PythonAutomationServer srv(w.win);
            Table *t = w->newTable(QStringLiteral("CommentTbl"), 2, 2);
            t->d_future_table->setComment(pathComment);
            t->column(0)->setComment(mixedComment);
            t->column(1)->setComment(plainMultiline);
            const QJsonObject sv = callRpc181(
                    srv, QStringLiteral("app.save_project"),
                    QJsonObject{ { QStringLiteral("path"), prjPath } });
            CHECK181(sv.contains(QStringLiteral("result")), "181e: app.save_project failed");
        }

        {
            AppWinGuard181 w(new ApplicationWindow());
            PythonAutomationServer srv(w.win);
            const QJsonObject op = callRpc181(
                    srv, QStringLiteral("app.open_project"),
                    QJsonObject{ { QStringLiteral("path"), prjPath } });
            CHECK181(op.contains(QStringLiteral("result")), "181e: app.open_project failed");
            Table *t = w->table(QStringLiteral("CommentTbl"));
            CHECK181(t != nullptr, "181e: CommentTbl missing after reload");
            if (t) {
                CHECK181(t->d_future_table->comment() == pathComment,
                         "181e: table comment backslash roundtrip failed: '"
                                 << t->d_future_table->comment().toStdString() << "'");
                CHECK181(t->column(0)->comment() == mixedComment,
                         "181e: col0 mixed backslash/newline comment roundtrip failed: '"
                                 << t->column(0)->comment().toStdString() << "'");
                CHECK181(t->column(1)->comment() == plainMultiline,
                         "181e: col1 plain multiline comment roundtrip failed");
            }
        }

        // Legacy XML <comment> without escape="backslash" must still decode identically
        const QString legacyPrjPath = tmpDir.filePath(QStringLiteral("comment_legacy.sciprj"));
        QString prjXml = readTextFile181(prjPath);
        CHECK181(!prjXml.isEmpty(), "181e: saved .sciprj is empty");
        const QString old1 = QStringLiteral(
                "<comment escape=\"backslash\"><![CDATA[C:\\\\data\\\\notes.csv]]></comment>");
        const QString new1 =
                QStringLiteral("<comment><![CDATA[\\\\server\\share\\file]]></comment>");
        const QString old2 = QStringLiteral(
                "<comment escape=\"backslash\"><![CDATA[C:\\\\data\\\\notes\\nline2\\\\n\\\\end]]></comment>");
        const QString new2 = QStringLiteral("<comment><![CDATA[line1\\nline2]]></comment>");
        CHECK181(prjXml.contains(old1) && prjXml.contains(old2),
                 "181e: expected escaped comment elements in saved .sciprj");
        const int tblTagPos = prjXml.indexOf(QStringLiteral("<table>\n"));
        CHECK181(tblTagPos >= 0, "181e: <table> block missing in .sciprj");
        if (tblTagPos >= 0) {
            const int lenStart = tblTagPos + 8;
            const int lenEnd = prjXml.indexOf(QLatin1Char('\n'), lenStart);
            const int oldLen = prjXml.mid(lenStart, lenEnd - lenStart).toInt();
            const int delta = (new1.size() - old1.size()) + (new2.size() - old2.size());
            prjXml.replace(lenStart, lenEnd - lenStart, QString::number(oldLen + delta));
        }
        prjXml.replace(old1, new1);
        prjXml.replace(old2, new2);
        {
            QFile lf(legacyPrjPath);
            CHECK181(lf.open(QIODevice::WriteOnly),
                     "181e: write legacy.sciprj failed");
            lf.write(prjXml.toUtf8());
        }
        {
            AppWinGuard181 w(new ApplicationWindow());
            PythonAutomationServer srv(w.win);
            const QJsonObject op = callRpc181(
                    srv, QStringLiteral("app.open_project"),
                    QJsonObject{ { QStringLiteral("path"), legacyPrjPath } });
            CHECK181(op.contains(QStringLiteral("result")),
                     "181e: legacy app.open_project failed: "
                             << QString::fromUtf8(
                                        QJsonDocument(op).toJson(QJsonDocument::Compact))
                                        .toStdString());
            Table *t = w->table(QStringLiteral("CommentTbl"));
            CHECK181(t != nullptr, "181e: Legacy CommentTbl missing");
            if (t) {
                CHECK181(t->d_future_table->comment() == QStringLiteral("\\\\server\\share\\file"),
                         "181e: legacy UNC backslash comment was corrupted: '"
                                 << t->d_future_table->comment().toStdString() << "'");
                CHECK181(t->column(0)->comment() == QStringLiteral("line1\nline2"),
                         "181e: legacy multiline comment decode failed: '"
                                 << t->column(0)->comment().toStdString() << "'");
            }
        }
    }

    if (g181Failures == 0)
        std::cout << "Suite 181 PASSED." << std::endl;
    else
        std::cerr << "Suite 181 FAILED with " << g181Failures << " error(s)." << std::endl;
    return g181Failures;
}
