/***************************************************************************
    File                 : ole_test_suites_225.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 225: tables, workbooks, formulas and recalculation.
                           One lettered block per fixed defect (225a, 225b, ...).
 ***************************************************************************/

#include "ole_test_common.h"
#include "ScaleDraw.h"

#include "ApplicationWindow.h"
#include "future/table/AsciiTableImportFilter.h"
#include "XlsxImport.h"
#include "DataSetDialog.h"
#include "IntDialog.h"
#include "GraphInspectorDock.h"
#include "TableStatistics.h"
#include "TeXTableExportDialog.h"
#include "TeXTableSettings.h"
#include "matrix/MatrixView.h"
#include "Spectrogram.h"
#include "Matrix.h"
#include "MyParser.h"
#include "PythonAutomationServer.h"
#include "QwtErrorPlotCurve.h"
#include "CurveMathTools.h"
#include "DataPickerTool.h"
#include "TranslateCurveTool.h"
#include "future/table/TableModel.h"
#include "future/core/datatypes/DateTime2StringFilter.h"
#include "future/core/datatypes/NumericDateTimeBaseFilter.h"
#include "future/core/datatypes/String2DateTimeFilter.h"

#include <QComboBox>
#include <QDialog>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QTextEdit>
#include <QThread>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>

#include <functional>
#include <memory>

namespace {
int g225Failures = 0;

[[maybe_unused]] void check225(bool ok, const char *what)
{
    if (ok)
        return;
    ++g225Failures;
    std::cerr << "Suite 225 FAIL: " << what << std::endl;
}

Table *table225(ApplicationWindow &app, const char *name, const QStringList &cols,
                const QVector<double> &firstCol)
{
    Table *t = app.newTable(QString::fromLatin1(name), firstCol.size(), cols.size());
    for (int c = 0; c < cols.size(); ++c)
        t->setColName(c, cols.at(c));
    for (int r = 0; r < firstCol.size(); ++r)
        t->setCell(r, 0, firstCol.at(r));
    return t;
}

void setFormula225(Table *t, int col, const QString &f)
{
    t->column(col)->setFormula(Interval<int>(0, t->numRows() - 1), f);
    t->recalculate(col, false);
}

bool equals225(Table *t, int col, const QVector<double> &want, const QString &what)
{
    QStringList got;
    bool ok = t->numRows() == want.size();
    for (int r = 0; r < t->numRows(); ++r) {
        const bool invalid = t->column(col)->isInvalid(r);
        got << (invalid ? QStringLiteral("-") : QString::number(t->cell(r, col)));
        ok = ok && !invalid && std::abs(t->cell(r, col) - want.value(r)) < 1e-9;
    }
    if (!ok)
        std::cerr << "  [225] " << what.toStdString() << ": got " << got.join(' ').toStdString()
                  << " formula " << t->column(col)->formula(0).toStdString() << " error "
                  << t->column(col)->formulaError().toStdString() << std::endl;
    return ok;
}

bool isCircular225(Table *t, int col)
{
    const QString e = t->column(col)->formulaError();
    return e.contains(QLatin1String("Circular"), Qt::CaseInsensitive)
            || e.contains(QStringLiteral("循環"));
}

//! "name[unit]{comment}: v v -; ..." of imported columns ('-' = empty cell).
QString dumpCols225(const QList<Column *> &cols)
{
    QStringList out;
    for (const Column *c : cols) {
        QString s = c->name();
        if (!c->units().isEmpty())
            s += QLatin1Char('[') + c->units() + QLatin1Char(']');
        if (!c->comment().isEmpty())
            s += QLatin1Char('{') + c->comment() + QLatin1Char('}');
        s += QLatin1Char(':');
        for (int r = 0; r < c->rowCount(); ++r) {
            QString v;
            if (!c->isInvalid(r)) {
                if (c->columnMode() == SciDAVis::ColumnMode::Numeric)
                    v = QString::number(c->valueAt(r));
                else if (c->columnMode() == SciDAVis::ColumnMode::DateTime)
                    v = c->dateTimeAt(r).toString(QStringLiteral("yyyy-MM-dd'T'hh:mm:ss"));
                else
                    v = c->textAt(r);
            }
            const bool empty = v.trimmed().isEmpty()
                    || AsciiTableImportFilter::isMissingDataToken(v);
            s += QLatin1Char(' ') + (empty ? QStringLiteral("-") : v);
        }
        out << s;
    }
    return out.join(QStringLiteral("; "));
}

//! The cells of one column, "v v -; formula rows: 1 3" ('-' = empty cell).
QString cells225(Table *t, int col)
{
    QString s = dumpCols225({ t->column(col) }).section(QLatin1String(": "), 1);
    QStringList rows;
    for (int r = 0; r < t->numRows(); ++r) {
        if (!t->column(col)->formula(r).isEmpty())
            rows << QString::number(r + 1);
    }
    return s + QStringLiteral("; f ") + rows.join(QLatin1Char(' '));
}

void is225(Table *t, int col, const char *want, const char *what)
{
    const QString got = cells225(t, col);
    if (got != QLatin1String(want))
        std::cerr << "  [225] got \"" << got.toStdString() << "\" want \"" << want << '"'
                  << std::endl;
    check225(got == QLatin1String(want), what);
}

//! Types a text into a cell, as the cell editor does.
void type225(Table *t, int row, int col, const QString &text)
{
    TableModel m(t->d_future_table);
    m.setData(m.index(row, col), text, Qt::EditRole);
}

//! Keeps the dialog of a test off the desktop and answers it with OK.
class HiddenDialogAccepter225 : public QObject
{
public:
    explicit HiddenDialogAccepter225(const char *objectName)
        : d_name(QString::fromLatin1(objectName))
    {
        qApp->installEventFilter(this);
    }
    ~HiddenDialogAccepter225() override { qApp->removeEventFilter(this); }
    bool seen = false;

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        auto *dlg = qobject_cast<QDialog *>(o);
        if (dlg && dlg->objectName() == d_name) {
            if (e->type() == QEvent::Polish) {
                dlg->setAttribute(Qt::WA_DontShowOnScreen, true);
            } else if (e->type() == QEvent::Show && !seen) {
                seen = true;
                QTimer::singleShot(0, dlg, [dlg]() { dlg->accept(); });
            }
        }
        return false;
    }

private:
    QString d_name;
};
} // namespace

int runSuite225ReviewTableFormula(ApplicationWindow *mw)
{
    g225Failures = 0;
    if (!mw)
        return 1;

    // 225a: renaming a column to a name with '/' or '\\' keeps the formulas that read it
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        int k = 0;
        for (const QString &newName : { QStringLiteral("X/Y"), QStringLiteral("P\\Q") }) {
            for (const char *f : { "col(\"%1/A\")*2", "col(\"%1/A\",i)*2", "column(\"%1/A\")*2",
                                   "cell(i,\"%1/A\")*2", "tablecol(\"%1\",\"A\")*2" }) {
                ++k;
                const QByteArray src = "RnS" + QByteArray::number(k);
                const QByteArray dst = "RnD" + QByteArray::number(k);
                Table *t = table225(app, src.constData(), { "A" }, { 1, 2, 3 });
                Table *u = table225(app, dst.constData(), { "R" }, { 0, 0, 0 });
                setFormula225(u, 0, QString::fromLatin1(f).arg(t->name()));
                check225(equals225(u, 0, { 2, 4, 6 }, f), "225a: formula before the rename");
                t->setColName(0, newName);
                u->recalculate(0, false);
                check225(equals225(u, 0, { 2, 4, 6 }, newName),
                         "225a: cross-table formula must follow the renamed column");
            }
            // a reference in the same table written with the escapes of the path form
            for (const char *f : { "col(\"%2\")*2", "tablecol(\"%1\",\"%2\")*2" }) {
                ++k;
                const QByteArray name = "RnE" + QByteArray::number(k);
                Table *t = table225(app, name.constData(), { newName, "R" }, { 1, 2, 3 });
                QString esc = newName;
                esc.replace("\\", "\\\\").replace("/", "\\/");
                setFormula225(t, 1, QString::fromLatin1(f).replace("%1", t->name()).replace("%2", esc));
                check225(equals225(t, 1, { 2, 4, 6 }, f), "225a: escaped reference");
                t->setColName(0, QStringLiteral("Zed"));
                t->recalculate(1, false);
                check225(equals225(t, 1, { 2, 4, 6 }, f),
                         "225a: escaped reference must follow the renamed column");
            }
        }
        check225(Table::rewriteColumnRefsInFormula(QStringLiteral("col(\"/Sub/T/A\")"),
                                                   QStringLiteral("U"), QStringLiteral("T"),
                                                   QStringLiteral("A"), QStringLiteral("B2"))
                         == QStringLiteral("col(\"/Sub/T/B2\")"),
                 "225a: folder-qualified col() must follow the renamed column");
    }

    // 225b: a reference is a dependency whatever its row argument looks like
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        struct Case
        {
            const char *formula;
            QVector<double> want; // for A = 10 20 30 40, C = A*2, K = 4 3 2 1
        };
        const QVector<double> all{ 20, 40, 60, 80 };
        const QVector<Case> cases{
            { "cell(max(i-1,1),\"C\")", { 20, 20, 40, 60 } },
            { "cell(int((i+1)/2),\"C\")", { 20, 20, 40, 40 } },
            { "cell(int((i+1)/2),C)", { 20, 20, 40, 40 } },
            { "Cell(max(i,1),\"C\")", all },
            { "cell((i+1)-1,3)", all },
            { "cell(\"C\",int((i+1)/2))", { 20, 20, 40, 40 } },
            { "cell(int(K),\"C\")", { 80, 60, 40, 20 } },
            { "col(\"C\",int(K))", { 80, 60, 40, 20 } },
            { "col(int(3))", all },
            { "tablecol(\"%1\",\"C\")", all },
        };
        int k = 0;
        for (const Case &c : cases) {
            ++k;
            const QByteArray name = "Dep" + QByteArray::number(k);
            Table *t = table225(app, name.constData(), { "A", "B", "C", "K", "Q" }, { 1, 2, 3, 4 });
            setFormula225(t, 2, QStringLiteral("A*2"));
            setFormula225(t, 3, QStringLiteral("Q+1"));
            setFormula225(t, 1, QString::fromLatin1(c.formula).replace("%1", t->name()));
            for (int r = 0; r < 4; ++r)
                t->setCell(r, 4, 3 - r);
            for (int r = 0; r < 4; ++r)
                t->setCell(r, 0, 10 * (r + 1));
            check225(equals225(t, 1, c.want, c.formula),
                     "225b: dependent column must be recalculated");
        }
        // the same from another table
        Table *src = table225(app, "DepSrc", { "A", "C" }, { 1, 2, 3, 4 });
        setFormula225(src, 1, QStringLiteral("A*2"));
        Table *dst = table225(app, "DepDst", { "R" }, { 0, 0, 0, 0 });
        setFormula225(dst, 0, QStringLiteral("cell(max(i-1,1),\"DepSrc/C\")"));
        for (int r = 0; r < 4; ++r)
            src->setCell(r, 0, 10 * (r + 1));
        check225(equals225(dst, 0, { 20, 20, 40, 60 }, "cross-table cell()"),
                 "225b: dependent column of another table must be recalculated");

        Table *cyc = table225(app, "DepCyc", { "A", "B", "C" }, { 1, 2, 3, 4 });
        cyc->column(1)->setFormula(Interval<int>(0, 3), QStringLiteral("cell(max(i-1,1),\"C\")"));
        cyc->column(2)->setFormula(Interval<int>(0, 3), QStringLiteral("B+1"));
        cyc->setCell(0, 0, 5);
        check225(isCircular225(cyc, 1) && isCircular225(cyc, 2),
                 "225b: a cycle through cell(max(i-1,1),\"C\") must be reported");

        Table *num = table225(app, "DepNum", { "x", "r", "y", "3" }, { 1, 2 });
        setFormula225(num, 3, QStringLiteral("x*2"));
        setFormula225(num, 1, QStringLiteral("col(3)")); // the column named "3"
        num->setCell(0, 0, 5);
        num->setCell(1, 0, 6);
        check225(equals225(num, 1, { 10, 12 }, "col(3)"),
                 "225b: col(3) depends on the column named 3");

        // a column read by the row argument can be renamed
        Table *ren = table225(app, "DepRen", { "K", "B", "C" }, { 2, 1 });
        ren->setCell(0, 2, 7);
        ren->setCell(1, 2, 8);
        setFormula225(ren, 1, QStringLiteral("cell(K,\"C\")+cell(\"C\",K)"));
        ren->setColName(0, QStringLiteral("Row"));
        ren->recalculate(1, false);
        check225(equals225(ren, 1, { 16, 14 }, "renamed row argument"),
                 "225b: the row argument must follow the renamed column");
    }

    // 225c: a reference in a comment is no dependency, a comment on its own line no expression
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        for (const char *f : { "A*2 # replaces col(R)", "A*2 # was: col(\"R\")+1", "A*2\n# col(2)\n# R",
                               "A*2 # tablecol(\"%1\",\"R\")" }) {
            Table *t = table225(app, "Cmt", { "A", "R" }, { 1, 2, 3 });
            t->column(1)->setFormula(Interval<int>(0, 2),
                                     QString::fromLatin1(f).replace("%1", t->name()));
            t->setCell(0, 0, 4);
            check225(equals225(t, 1, { 8, 4, 6 }, f) && t->column(1)->formulaError().isEmpty(),
                     "225c: a comment must not make the formula circular");
        }
    }

    // 225d: OK in Worksheet Properties keeps the rows of a table longer than the old spin box limit
    {
        ApplicationWindow app;
        app.applyUserSettings();
        const QVariant prev = qApp->property("torigraph_noninteractive");
        qApp->setProperty("torigraph_noninteractive", false);
        app.setHeadlessMode(false);
        Table *t = app.newTable(QStringLiteral("LongTbl"), 1000500, 1);
        t->setCell(1000499, 0, 42.0);
        {
            HiddenDialogAccepter225 accept("WorksheetPropertiesDialog");
            QMenu menu;
            WorkbookManager::instance(&app)->buildSheetMenu(&menu, t, true);
            const QString text =
                    QCoreApplication::translate("WorkbookManager", "&Properties...");
            for (QAction *act : menu.actions()) {
                if (act->text() == text)
                    act->trigger();
            }
            check225(accept.seen, "225d: the dialog must open");
        }
        check225(t->numRows() == 1000500 && t->cell(1000499, 0) == 42.0,
                 "225d: OK without a change must not cut the table");
        app.setHeadlessMode(true);
        qApp->setProperty("torigraph_noninteractive", prev);
        app.savedProject();
    }

    // 225e: rows without a value between the header and the numbers are data rows
    {
        struct Case
        {
            const char *text;
            const char *names; // short names, '|' separated
            const char *firstCol; // '-' = empty
            const char *units; // of the first column
        };
        const Case cases[] = {
            { "disp,load\nnan,nan\n1.0,2.0\n", "disp|load", "- 1", "" },
            { "a,b,c\nNaN,NaN,NaN\nNaN,NaN,1\n1,2,3\n4,5,6\n", "a|b|c", "- - 1 4", "" },
            { "a,b\n,\n2,3\n4,5\n", "a|b", "- 2 4", "" },
            { "a,b\nN/A,N/A\n2,3\n4,5\n", "a|b", "- 2 4", "" },
            { "Time,Load\ns,N\nNaN,NaN\n1,2\n2,3\n", "Time|Load", "- 1 2", "s" },
            { "Operator: X\nDate: Y\n\nTime,Load\nNaN,NaN\n1,2\n2,3\n", "Time|Load", "- 1 2", "" },
            { "Ratio,Eff\n-,-\n1,2\n2,3\n", "Ratio|Eff", "1 2", "-" },
        };
        for (const Case &c : cases) {
            std::unique_ptr<future::Table> t(AsciiTableImportFilter::importLabTextData(
                    QByteArray(c.text), QStringLiteral("Miss"), QStringLiteral("miss.csv"),
                    QString(), QString(), -1, 0));
            QStringList names, vals;
            for (int i = 0; t && i < t->columnCount(); ++i)
                names << t->column(i)->name();
            for (int r = 0; t && t->columnCount() && r < t->rowCount(); ++r)
                vals << (t->column(0)->isInvalid(r) ? QStringLiteral("-")
                                                    : QString::number(t->column(0)->valueAt(r)));
            const bool ok = names.join('|') == QLatin1String(c.names)
                    && vals.join(' ') == QLatin1String(c.firstCol)
                    && t->column(0)->units() == QLatin1String(c.units);
            if (!ok)
                std::cerr << "  [225e] " << c.text << " -> " << names.join('|').toStdString()
                          << " : " << vals.join(' ').toStdString() << " units "
                          << (t && t->columnCount() ? t->column(0)->units().toStdString() : "")
                          << std::endl;
            check225(ok, "225e: header and rows without a value must be kept");
        }
        check225(!AsciiTableImportFilter::hasDataPreamble("disp,load\nnan,nan\n1.0,2.0\n",
                                                          QStringLiteral("a.csv")),
                 "225e: a header above an all-missing row is no preamble");
        check225(AsciiTableImportFilter::hasDataPreamble(
                         "Operator,Tanaka\nSite,Tottori\n,\nTime,Load\n0,1\n1,2\n",
                         QStringLiteral("a.csv")),
                 "225e: metadata above the header stay a preamble");
    }

    // 225f: header, unit row and first data rows of a text file (GUI import)
    {
        struct Case
        {
            const char *text;
            const char *file;
            const char *want;
        };
        const Case cases[] = {
            // a blank inside a cell does not make the blank the separator
            { "日時\t温度\t湿度\n2024/01/05 12:00:00\t1.5\t2.5\n2024/01/05 12:00:10\t1.6\t2.6\n"
              "2024/01/05 12:00:20\t1.7\t2.7\n",
              "a.txt",
              "日時: 2024-01-05T12:00:00 2024-01-05T12:00:10 2024-01-05T12:00:20; 温度: 1.5 1.6 1.7; "
              "湿度: 2.5 2.6 2.7" },
            { "Alloy\tTemper\tYS\nAl 7075\tT6\t505\nAl 2024\tT3\t345\nAl 6061\tT6\t276\n", "a.tsv",
              "Alloy: Al 7075 Al 2024 Al 6061; Temper: T6 T3 T6; YS: 505 345 276" },
            { "装置\tA\nSpecimen\tYS\tUTS\nAl 1\t1.5\t2.5\nAl 2\t1.6\t2.6\nAl 3\t1.7\t2.7\n", "a.txt",
              "Specimen: Al 1 Al 2 Al 3; YS: 1.5 1.6 1.7; UTS: 2.5 2.6 2.7" },
            { "Run A\nx y\tz\n0.1 0.2\t0.3\n1.1 1.2\t1.3\n2.1 2.2\t2.3\n", "a.dat",
              "x: 0.1 1.1 2.1; y: 0.2 1.2 2.2; z: 0.3 1.3 2.3" },
            // "key,value" lines above the names of a two-column table
            { "試料名,Al-Zn-Mg\n試験日,2024/01/05\nひずみ [%],応力 [MPa]\n0,0\n0.1,10.5\n0.2,20.5\n",
              "a.csv", "ひずみ[%]: 0 0.1 0.2; 応力[MPa]: 0 10.5 20.5" },
            { "Sample,A1\nTime (s),Load (N)\n0,1\n1,2\n2,3\n", "a.csv",
              "Time[s]: 0 1 2; Load[N]: 1 2 3" },
            { "Operator,Tanaka\nDate,2024-01-01\n\nTime,Load\n0,1\n1,2\n2,3\n", "a.csv",
              "Time: 0 1 2; Load: 1 2 3" },
            { "試料名,Al-Zn-Mg\n試験日,2024/01/05\nひずみ,応力\n0,0\n0.1,10.5\n0.2,20.5\n", "a.csv",
              "ひずみ: 0 0.1 0.2; 応力: 0 10.5 20.5" },
            { "Operator,Tanaka,\nDate,2024-01-01,\nTime,Load,Disp\n0,1,2\n1,2,3\n2,3,4\n", "a.csv",
              "Time: 0 1 2; Load: 1 2 3; Disp: 2 3 4" },
            { "Operator,Tanaka\nSample,Al7075\n\nTime,Load\ns,N\n0,1\n1,2\n", "a.csv",
              "Time[s]: 0 1; Load[N]: 1 2" },
            { "時間,温度\n秒,度\n0,20\n1,21\n2,22\n", "a.csv", "時間[秒]: 0 1 2; 温度[度]: 20 21 22" },
            // ';' with decimal commas under a long metadata block
            { "K1;a\nK2;b\nK3;c\nK4;d\nK5;e\nK6;f\nK7;g\nK8;h\nZeit;Kraft;Weg\ns;N;mm\n"
              "0,5;0,25;0,125\n1,5;1,25;1,125\n2,5;2,25;2,125\n",
              "a.csv", "Zeit[s]: 0.5 1.5 2.5; Kraft[N]: 0.25 1.25 2.25; Weg[mm]: 0.125 1.125 2.125" },
            { "K1;a\nK2;b\nK3;c\nZeit;Kraft;Weg\n0,5;0,25;0,125\n1,5;1,25;1,125\n2,5;2,25;2,125\n",
              "a.csv", "Zeit: 0.5 1.5 2.5; Kraft: 0.25 1.25 2.25; Weg: 0.125 1.125 2.125" },
            // text column and missing values
            { "t,F,note\n2.88,13000,start\n,,pause\n3,14000,x\n4,15000,y\n", "a.csv",
              "t: 2.88 - 3 4; F: 13000 - 14000 15000; note: start pause x y" },
            { "No,Temp,Hv,date\nA,126,243,2024/12/17\nB,,,2024/08/06\nC,161,46.68,2024/11/03\n"
              "D,295,,2024/01/27\nE,49,58,2024/01/28\nF,50,59,2024/01/29\nG,51,60,2024/01/30\n",
              "a.csv",
              "No: A B C D E F G; Temp: 126 - 161 295 49 50 51; Hv: 243 - 46.68 - 58 59 60; date: "
              "2024/12/17 2024/08/06 2024/11/03 2024/01/27 2024/01/28 2024/01/29 2024/01/30" },
            // first record with its label only
            { "試料,YS,UTS\nA1,,\nA2,300,350\nA3,310,355\n", "a.csv",
              "試料: A1 A2 A3; YS: - 300 310; UTS: - 350 355" },
            { "sample,hardness,strength\nA1,N/A,N/A\nA2,-,-\nB0,120,300\nB1,121,301\n", "a.csv",
              "sample: A1 A2 B0 B1; hardness: - - 120 121; strength: - - 300 301" },
            { "試料,YS,UTS\n,MPa,MPa\nA1,,\nA2,300,350\nA3,310,355\n", "a.csv",
              "試料: A1 A2 A3; YS[MPa]: - 300 310; UTS[MPa]: - 350 355" },
            { "試料,YS,UTS\nA1,破断,破断\nA2,OVER,OVER\nA3,300,350\nA4,310,355\n", "a.csv",
              "試料: A1 A2 A3 A4; YS: 破断 OVER 300 310; UTS: 破断 OVER 350 355" },
            // one column of numbers: names under a line of another width or a blank line
            { "Test report\n日時,温度\n2024/01/05 12:00:00,20.5\n2024/01/05 12:00:10,\n"
              "2024/01/05 12:00:20,20.7\n",
              "a.csv",
              "日時: 2024-01-05T12:00:00 2024-01-05T12:00:10 2024-01-05T12:00:20; 温度: 20.5 - 20.7" },
            { "Operator,Tanaka\n\nAlloy,YS\nA,300\nB,310\nC,320\n", "a.csv",
              "Alloy: A B C; YS: 300 310 320" },
            // a table of parameters looks the same as metadata: every row stays
            { "Parameter,Value\nmaterial,steel\ntemper,T6\nE,210\nnu,0.3\nrho,7.8\n", "a.csv",
              "Parameter: material temper E nu rho; Value: steel T6 210 0.3 7.8" },
            { "時間,CH01\n秒,℃\n0,20\n1,21\n2,22\n", "a.csv", "時間[秒]: 0 1 2; CH01[℃]: 20 21 22" },
            { "Operator,Tanaka\n\n試料,YS,UTS\nA1,,\nA2,300,350\nA3,310,355\n", "a.csv",
              "試料: A1 A2 A3; YS: - 300 310; UTS: - 350 355" },
        };
        for (const Case &c : cases) {
            std::unique_ptr<future::Table> t(AsciiTableImportFilter::importLabTextData(
                    QByteArray(c.text), QStringLiteral("Hdr"), QString::fromLatin1(c.file),
                    QString(), QString(), -1, 0));
            QList<Column *> cols;
            for (int i = 0; t && i < t->columnCount(); ++i)
                cols << t->column(i);
            const QString got = dumpCols225(cols);
            if (got != QString::fromUtf8(c.want))
                std::cerr << "  [225f] " << c.text << "    want " << c.want << "\n    got  "
                          << got.toStdString() << std::endl;
            check225(got == QString::fromUtf8(c.want), "225f: names, units and rows of a text file");
        }
        check225(!AsciiTableImportFilter::hasDataPreamble(
                         QByteArray("t,F,note\n2.88,13000,start\n,,pause\n3,14000,x\n4,15000,y\n"),
                         QStringLiteral("a.csv")),
                 "225f: a table with a label-only row has no preamble");
    }

    // 225g: the same for the first records of a worksheet (.xlsx)
    {
        struct Case
        {
            const char *text; // rows, '\t' between the cells
            const char *want;
        };
        const Case cases[] = {
            { "試料\tYS\tUTS\nA1\t\t\nA2\t300\t350\nA3\t310\t355",
              "試料: A1 A2 A3; YS: - 300 310; UTS: - 350 355" },
            { "合金\t硬さ\nA\t\nB\t\nC\t5.5", "合金: A B C; 硬さ: - - 5.5" },
            { "date\tdiff\n2024-01-01\tN/A\n2024-01-02\t0\n2024-01-03\t1",
              "date: 2024-01-01 2024-01-02 2024-01-03; diff: - 0 1" },
            { "Alloy\tVf\n\t-\nA\t0.5\nB\t0.6", "Alloy: A B; Vf[-]: 0.5 0.6" },
            { "試料\t強度\n\tMPa\nA1\t\nA2\t300\nA3\t310", "試料: A1 A2 A3; 強度[MPa]: - 300 310" },
            { "Test report\t\nAlloy\tYS\nA\t300\nB\t310", "Alloy: A B; YS: 300 310" },
        };
        for (const Case &c : cases) {
            XlsxImport::Sheet sheet;
            for (const QString &line : QString::fromUtf8(c.text).split(QLatin1Char('\n'))) {
                QVector<XlsxImport::Cell> row;
                for (const QString &f : line.split(QLatin1Char('\t'))) {
                    XlsxImport::Cell cell;
                    bool num = false;
                    cell.number = f.toDouble(&num);
                    cell.type = num ? XlsxImport::Cell::Number
                                    : (f.isEmpty() ? XlsxImport::Cell::Empty
                                                   : XlsxImport::Cell::Text);
                    if (!num)
                        cell.text = f;
                    row << cell;
                }
                sheet.columnCount = std::max(sheet.columnCount, int(row.size()));
                sheet.rows << row;
            }
            const QList<Column *> cols = XlsxImport::sheetToColumns(sheet, false, nullptr, 0);
            const QString got = dumpCols225(cols);
            qDeleteAll(cols);
            if (got != QString::fromUtf8(c.want))
                std::cerr << "  [225g] " << c.text << "\n    want " << c.want << "\n    got  "
                          << got.toStdString() << std::endl;
            check225(got == QString::fromUtf8(c.want), "225g: names, units and rows of a worksheet");
        }
    }

    // 225h: the same for a paste into an empty worksheet
    {
        struct Case
        {
            const char *text;
            const char *want; // rows and units, then the first cells of the first column
        };
        const Case cases[] = {
            { "試料\tYS\tUTS\nA1\t\t\nA2\t300\t350\nA3\t310\t355", "[][][] A1 A2 A3" },
            { "date\tdiff\n2024-01-01\tN/A\n2024-01-02\t0.5\n2024-01-03\t1", "[][] 2024-01-01 2024-01-02 2024-01-03" },
            { "試料\tYS\tUTS\nA1\t\t\nA2\t\t\nA3\t310\t355\nA4\t320\t365", "[][][] A1 A2 A3 A4" },
            { "試料\tYS\tUTS\n\tMPa\tMPa\nA1\t\t\nA2\t300\t350\nA3\t310\t355", "[][MPa][MPa] A1 A2 A3" },
            { "試料\tYS\nA1\t破断\nA2\t300\nA3\t310", "[][] A1 A2 A3" },
            { "試料\tYS\n\tMPa\nA1\t破断\nA2\t300\nA3\t310", "[][MPa] A1 A2 A3" },
            { "Time\tLoad\ns\tN\n0\t1\n1\t2", "[s][N] 0 1" },
            { "Time\tLoad\n秒\t重さ\n0\t1\n1\t2", "[秒][重さ] 0 1" },
        };
        ApplicationWindow app;
        app.setAttribute(Qt::WA_DeleteOnClose, false);
        for (const Case &c : cases) {
            Table *t = app.newTable(QStringLiteral("Paste225"), 2, 3);
            t->setCellsSelected(0, 0, 0, 0, true);
            t->pasteText(QString::fromUtf8(c.text));
            QCoreApplication::processEvents();
            const int cols = QString::fromUtf8(c.text).section(QLatin1Char('\n'), 0, 0)
                                     .count(QLatin1Char('\t')) + 1;
            QString got;
            for (int i = 0; i < cols; ++i)
                got += QLatin1Char('[') + t->column(i)->units() + QLatin1Char(']');
            for (int r = 0; r < t->numRows(); ++r) {
                if (!t->text(r, 0).isEmpty())
                    got += QLatin1Char(' ') + t->text(r, 0);
            }
            if (got != QString::fromUtf8(c.want))
                std::cerr << "  [225h] " << c.text << "\n    want " << c.want << "\n    got  "
                          << got.toStdString() << std::endl;
            check225(got == QString::fromUtf8(c.want), "225h: units and rows of a paste");
            t->askOnCloseEvent(false);
            app.closeWindow(t);
        }
        app.saved = true;
    }

    // 225i: two curves of the same Y column with different X columns stay apart in the analysis
    // dialogs, in recalculation and in "Add Error Bars"
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *t = table225(app, "Dup225", { "X1", "Y", "X2", "Err" }, { 0, 1, 2, 3, 4 });
        t->column(2)->setPlotDesignation(SciDAVis::X);
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 1, 2.0 * r);
            t->setCell(r, 2, 10.0 * r);
            t->setCell(r, 3, 0.5);
        }
        MultiLayer *ml = app.multilayerPlot(t, QStringList() << QStringLiteral("Dup225_Y"),
                                            Graph::Scatter, 0, -1, QStringLiteral("Dup225_X1"));
        Graph *g = ml->activeGraph();
        g->insertCurve(t, QStringLiteral("Dup225_X2"), QStringLiteral("Dup225_Y"), Graph::Scatter);
        app.activateSubWindow(ml);
        check225(g->curves() == 2, "225i: two curves on the graph");
        auto comboWithTwo = [](QWidget *dlg) -> QComboBox * {
            for (QComboBox *b : dlg->findChildren<QComboBox *>()) {
                if (b->count() == 2 && b->itemText(0) == QLatin1String("Dup225_Y"))
                    return b;
            }
            return nullptr;
        };
        auto lastSlope = [g]() {
            const QwtPlotCurve *f = g->curve(g->curves() - 1);
            const int n = f ? int(f->dataSize()) : 0;
            return n < 2 ? 0.0 : (f->y(n - 1) - f->y(0)) / (f->x(n - 1) - f->x(0));
        };
        auto isClose = [](double a, double b) { return std::abs(a - b) < 1e-6; };

        { // the integration limits follow the chosen curve
            IntDialog dlg(&app);
            dlg.setGraph(g);
            QComboBox *box = comboWithTwo(&dlg);
            check225(box && box->itemText(0) != box->itemText(1),
                     "225i: the two curves have different names in the dialog");
            if (box) {
                box->setCurrentIndex(1);
                emit box->activated(box->currentText());
                const QList<QLineEdit *> edits = dlg.findChildren<QLineEdit *>();
                bool found = false;
                for (QLineEdit *e : edits)
                    found = found || isClose(QLocale().toDouble(e->text()), 40.0);
                check225(found, "225i: the upper limit is that of the second curve");
            }
        }
        { // the fit runs on the chosen curve and its link recalculates the same curve
            DataSetDialog dlg(QStringLiteral("Curve"), &app);
            dlg.setGraph(g);
            dlg.setOperationType(QStringLiteral("fitLinear"));
            QComboBox *box = comboWithTwo(&dlg);
            if (box)
                box->setCurrentIndex(1);
            dlg.accept();
            check225(g->curves() == 3 && isClose(lastSlope(), 0.2),
                     "225i: the linear fit must use the second curve");
            RecalcManager *mgr = RecalcManager::instance(&app);
            t->setColName(2, QStringLiteral("X9"));
            for (int r = 0; r < 5; ++r)
                t->setCell(r, 1, 4.0 * r);
            g->updateCurvesData(t, QStringLiteral("Dup225_Y"));
            mgr->recalculateAll(g);
            check225(isClose(lastSlope(), 0.4),
                     "225i: the recalculation must stay on the second curve");
            const QString xml = mgr->saveLinksXmlForGraph(g);
            check225(xml.contains(QLatin1String("Dup225_X9")),
                     "225i: the link names the second curve after a rename");
        }
        { // Filter::setInterval() keeps the curve
            LinearFit fit(&app, g, g->analysableCurvesList().value(1));
            fit.setInterval(0.0, 20.0);
            fit.fit();
            check225(fit.results().size() == 2 && isClose(fit.results()[1], 0.4),
                     "225i: a new interval must not switch the curve");
        }
        { // the error bars go to the chosen curve
            const int before = g->curves();
            app.defineErrorBars(g->analysableCurvesList().value(1), QStringLiteral("Dup225_Err"),
                                QwtErrorPlotCurve::Vertical);
            auto *er = dynamic_cast<QwtErrorPlotCurve *>(g->curve(g->curves() - 1));
            check225(g->curves() == before + 1 && er && er->masterCurve() == g->curve(1),
                     "225i: error bars must belong to the second curve");
        }
        { // one curve per Y column: the name is the column, as before
            check225(g->analysableCurvesList().value(0) == QLatin1String("Dup225_Y"),
                     "225i: the first curve keeps its plain name");
            g->removeCurve(0);
            check225(g->analysableCurvesList().value(0) == QLatin1String("Dup225_Y"),
                     "225i: a single curve has its plain name");
        }
        app.saved = true;
    }

    // 225j: a first record with a word instead of a number ("A1 | broken") is data, not a name /
    // comment row; metadata and group headers above the names stay above them
    {
        const char *const cases[][2] = {
            { "Name\tYS\nA1\tbroken\nA2\t310\nA3\t305", "Name: A1 A2 A3; YS: broken 310 305" },
            { "Name\tYS\tUTS\nA1\tbroken\t\nA2\t310\t350\nA3\t305\t345",
              "Name: A1 A2 A3; YS: broken 310 305; UTS: - 350 345" },
            { "Name\tYS\tUTS\nA1\tbroken\tbroken\nA2\tbroken\tOVER\nA3\t305\t345\nA4\t306\t346",
              "Name: A1 A2 A3 A4; YS: broken broken 305 306; UTS: broken OVER 345 346" },
            { "Name\tTemper\tYS\nA1\tT6\tbroken\nA2\tT6\t310\nA3\tT7\t305",
              "Name: A1 A2 A3; Temper: T6 T6 T7; YS: broken 310 305" },
            { "試料\t強度\n\tMPa\nA1\t破断\nA2\t300\nA3\t310",
              "試料: A1 A2 A3; 強度[MPa]: 破断 300 310" },
            { "Column1\tColumn2\nA1\t300\nA2\t310\nA3\t320",
              "Column1: A1 A2 A3; Column2: 300 310 320" },
            { "Operator\tTanaka\nAlloy\tYS\nA\t300\nB\t310\nC\t320",
              "Alloy: A B C; YS: 300 310 320" },
            { "Operator\tTanaka\nSample\tAl7075\nAlloy\tYS\nA\t300\nB\t310\nC\t320",
              "Alloy: A B C; YS: 300 310 320" },
            { "Tensile\tTensile\tTensile\nAlloy\tYS\tUTS\nA\t300\t2\nB\t310\t3",
              "Alloy: A B; YS: 300 310; UTS: 2 3" },
        };
        for (const auto &c : cases) {
            XlsxImport::Sheet sheet;
            for (const QString &line : QString::fromUtf8(c[0]).split(QLatin1Char('\n'))) {
                QVector<XlsxImport::Cell> row;
                for (const QString &f : line.split(QLatin1Char('\t'))) {
                    XlsxImport::Cell cell;
                    bool num = false;
                    cell.number = f.toDouble(&num);
                    cell.type = num ? XlsxImport::Cell::Number
                                    : (f.isEmpty() ? XlsxImport::Cell::Empty
                                                   : XlsxImport::Cell::Text);
                    if (!num)
                        cell.text = f;
                    row << cell;
                }
                sheet.columnCount = std::max(sheet.columnCount, int(row.size()));
                sheet.rows << row;
            }
            QList<Column *> cols = XlsxImport::sheetToColumns(sheet, false, nullptr, 0);
            const QString xlsx = dumpCols225(cols);
            qDeleteAll(cols);
            cols.clear();
            std::unique_ptr<future::Table> t(AsciiTableImportFilter::importLabTextData(
                    QByteArray(c[0]) + '\n', QStringLiteral("Rec"), QStringLiteral("a.tsv"),
                    QString(), QString(), -1, 0));
            for (int i = 0; t && i < t->columnCount(); ++i)
                cols << t->column(i);
            const QString text = dumpCols225(cols);
            const QString want = QString::fromUtf8(c[1]);
            if (xlsx != want || (text != want && !want.startsWith(QLatin1String("Alloy"))))
                std::cerr << "  [225j] " << c[0] << "\n    want " << c[1] << "\n    xlsx "
                          << xlsx.toStdString() << "\n    text " << text.toStdString() << std::endl;
            check225(xlsx == want, "225j: records of a worksheet");
            // (the text filter reads these metadata / group rows as the names)
            const bool metadata = want.startsWith(QLatin1String("Alloy"));
            check225(metadata || text == want, "225j: records of a text file");
        }
    }

    // 225k: automatic ticks of a date axis stand on local midnight when its labels hide the time
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        const int n = 12;
        Table *t = app.newTable(QStringLiteral("Dates225"), n, 2);
        const QDate first(2026, 12, 20);
        auto *days = new Column(QStringLiteral("day"), SciDAVis::ColumnMode::DateTime);
        for (int r = 0; r < n; ++r)
            days->setDateTimeAt(r, QDateTime(first.addDays(r), QTime(0, 0)));
        days->setPlotDesignation(SciDAVis::X);
        t->d_future_table->removeColumns(0, 1);
        t->d_future_table->insertColumns(0, QList<Column *>() << days);
        t->setColName(1, QStringLiteral("y"));
        for (int r = 0; r < n; ++r)
            t->setCell(r, 1, r);
        MultiLayer *ml = app.multilayerPlot(t, QStringList() << QStringLiteral("Dates225_y"),
                                            Graph::Line);
        Graph *g = ml->activeGraph();
        const int ax = QwtPlot::xBottom;
        auto setFormat = [&](const char *format) {
            g->setLabelsDateTimeFormat(ax, Graph::AxisType::DateTime,
                                       QStringLiteral("2026-12-20T00:00:00;")
                                               + QLatin1String(format));
            g->replot();
        };
        auto ticks = [&]() { return g->plotWidget()->axisScaleDiv(ax)->ticks(QwtScaleDiv::MajorTick); };
        auto localTime = [](double jd) {
            return QDateTime::fromMSecsSinceEpoch(std::llround((jd - 2440587.5) * 86400000.0));
        };
        auto allAtMidnight = [&]() {
            const QwtValueList v = ticks();
            bool ok = v.size() >= 2;
            for (double x : v)
                ok = ok && localTime(x).time() == QTime(0, 0);
            if (!ok) {
                std::cerr << "  [225k]";
                for (double x : v)
                    std::cerr << ' ' << localTime(x).toString(Qt::ISODate).toStdString();
                std::cerr << std::endl;
            }
            return ok;
        };
        const double lo = 2440587.5
                + QDateTime(first.addDays(1), QTime(6, 0)).toMSecsSinceEpoch() / 86400000.0;

        setFormat("yyyy-MM-dd");
        check225(allAtMidnight(), "225k: ticks of an autoscaled axis");
        // label() is empty where there is no room for the date
        const auto *dates = dynamic_cast<const ScaleDraw *>(g->plotWidget()->axisScaleDraw(ax));
        check225(dates
                         && dates->tickText(g->curve(0)->x(5)).text()
                                 == QLatin1String("2026-12-25"),
                 "225k: labels");
        const QwtValueList top = g->plotWidget()->axisScaleDiv(QwtPlot::xTop)->ticks(
                QwtScaleDiv::MajorTick);
        check225(top == ticks(), "225k: the opposite axis has the same ticks");
        g->setScale(ax, lo, lo + 7.0, 0.0, 8, 1);
        const QwtScaleDiv fixedDiv = *g->plotWidget()->axisScaleDiv(ax);
        check225(allAtMidnight() && ticks().size() == 7, "225k: automatic ticks in a fixed range");
        check225(fixedDiv.lowerBound() == lo && fixedDiv.upperBound() == lo + 7.0,
                 "225k: the range stays as set");
        check225(g->effectiveMajorStep(ax) == 0.0, "225k: automatic ticks are not saved as a step");
        MultiLayer *copy = qobject_cast<MultiLayer *>(app.clone(ml));
        check225(copy && copy->activeGraph()
                         && copy->activeGraph()->plotWidget()->axisScaleDiv(ax)->ticks(
                                    QwtScaleDiv::MajorTick) == ticks(),
                 "225k: a copy of the graph has the same ticks");
        g->setScale(ax, lo + 7.0, lo, 0.0, 8, 1, 0, true);
        check225(allAtMidnight(), "225k: reversed axis");
        // the coarser ticks of auto_layout, and the project read back
        g->setScale(ax, lo, lo + 60.0, 0.0, 30, 1);
        const int fine = ticks().size();
        auto rpc = [&app](const char *method, const QJsonObject &params) {
            QJsonObject request;
            request[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
            request[QStringLiteral("id")] = 1;
            request[QStringLiteral("method")] = QLatin1String(method);
            request[QStringLiteral("params")] = params;
            const QJsonObject reply = app.pythonAutomationServer()->handleRpcRequest(request);
            QCoreApplication::processEvents();
            check225(!reply.contains(QStringLiteral("error")), method);
        };
        rpc("graph.auto_layout",
            QJsonObject{ { QStringLiteral("graph"), ml->name() },
                         { QStringLiteral("allow_page_resize"), false } });
        check225(ticks().size() < fine && allAtMidnight(), "225k: ticks after auto_layout");
        g->setScale(ax, lo, lo + 0.5, 0.0, 8, 1);
        const QwtValueList hours = ticks();
        check225(hours.size() >= 3 && std::abs(hours[1] - hours[0]) < 0.2,
                 "225k: ticks shorter than a day are unchanged");
        // a step the user has set and labels with the time stay as they are
        g->setScale(ax, lo, lo + 7.0, 1.0, 8, 1);
        g->replot();
        check225(ticks().value(0) == std::ceil(lo), "225k: ticks with a step of the user");
        setFormat("yyyy-MM-dd hh:mm");
        g->setScale(ax, lo, lo + 7.0, 0.0, 8, 1);
        g->replot();
        check225(ticks().value(0) == std::ceil(lo), "225k: ticks with the time in the labels");
        setFormat("yyyy-MM-dd");
        check225(allAtMidnight(), "225k: ticks after the time is taken out of the labels");
        const QwtValueList saved = ticks();
        QTemporaryDir dir;
        QJsonObject path{ { QStringLiteral("path"),
                            dir.filePath(QStringLiteral("dates.sciprj")) } };
        rpc("app.save_project", path);
        path[QStringLiteral("force")] = true;
        rpc("app.open_project", path); // deletes ml and g
        ml = nullptr;
        for (MyWidget *w : app.windowsList()) {
            if (auto *plot = qobject_cast<MultiLayer *>(w); plot && plot->activeGraph()
                && plot->activeGraph()->curves() > 0)
                ml = plot;
        }
        g = ml ? ml->activeGraph() : nullptr;
        if (g)
            g->replot();
        check225(g && ticks() == saved, "225k: the same ticks after reopening");
        app.saved = true;
    }

    // 225l: plots, error bars, formula columns, live statistics and fits follow every command that
    // changes the data of a worksheet, its Undo and its Redo; a selection with gaps is respected
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        using Cmd = std::function<void(Table *, int)>; // table, column B
        auto selectRows = [](Table *t, int col, const QVector<int> &rows) {
            t->deselectAll();
            for (int r : rows)
                t->setCellSelected(r, col, true);
        };
        const QVector<int> gaps{ 0, 1, 3 };
        struct Case
        {
            const char *name;
            Cmd run;
            bool keepsUnselected; // only the cells of `gaps` may change
        };
        const QVector<Case> cases{
            { "Clear Columns",
              [](Table *t, int b) {
                  t->deselectAll();
                  t->setCellsSelected(0, b, 5, b);
                  t->d_future_table->clearSelectedColumns();
              },
              false },
            { "Clear Table", [](Table *t, int) { t->d_future_table->clear(); }, false },
            { "column clear",
              [](Table *t, int b) {
                  t->d_future_table->beginMacro(QStringLiteral("clear"));
                  t->column(b)->clear();
                  t->d_future_table->endMacro();
              },
              false },
            { "Clear cells",
              [&](Table *t, int b) {
                  selectRows(t, b, gaps);
                  t->d_future_table->clearSelectedCells();
              },
              true },
            { "Clear all cells",
              [](Table *t, int b) {
                  t->deselectAll();
                  t->setCellsSelected(0, b, 5, b);
                  t->d_future_table->clearSelectedCells();
              },
              false },
            { "Delete key",
              [&](Table *t, int b) {
                  selectRows(t, b, gaps);
                  t->clearSelection();
              },
              true },
            { "Fill Down",
              [&](Table *t, int b) {
                  selectRows(t, b, gaps);
                  t->fillSelectionDown();
              },
              true },
            { "Row numbers",
              [&](Table *t, int b) {
                  selectRows(t, b, gaps);
                  t->d_future_table->fillSelectedCellsWithRowNumbers();
              },
              true },
            { "Random",
              [&](Table *t, int b) {
                  selectRows(t, b, gaps);
                  t->d_future_table->fillSelectedCellsWithRandomNumbers();
              },
              true },
            { "Normalize selection",
              [&](Table *t, int b) {
                  selectRows(t, b, gaps);
                  t->d_future_table->normalizeSelection();
              },
              true },
            { "Normalize column",
              [&](Table *t, int b) {
                  selectRows(t, b, gaps);
                  t->d_future_table->normalizeSelectedColumns();
              },
              false },
            { "Mask",
              [&](Table *t, int b) {
                  selectRows(t, b, gaps);
                  t->d_future_table->maskSelection();
              },
              true },
            { "Sort",
              [](Table *t, int) {
                  t->d_future_table->sortColumns(
                          t->column(0),
                          QList<Column *>() << t->column(0) << t->column(1) << t->column(2)
                                            << t->column(3),
                          false);
              },
              false },
            { "Insert rows", [](Table *t, int) { t->d_future_table->insertRows(2, 2); }, false },
            { "Remove rows", [](Table *t, int) { t->d_future_table->removeRows(1, 2); }, false },
            { "Remove the last rows", [](Table *t, int) { t->d_future_table->removeRows(4, 2); },
              false },
            { "Fewer rows", [](Table *t, int) { t->d_future_table->setRowCount(3); }, false },
            { "More rows", [](Table *t, int) { t->d_future_table->setRowCount(9); }, false },
            { "Insert a column", [](Table *t, int) { t->insertCols(0, 1); }, false },
            { "Move a column", [](Table *t, int b) { t->d_future_table->moveColumn(b, 4); }, false },
            { "Paste",
              [](Table *t, int b) {
                  t->deselectAll();
                  t->goToCell(1, b);
                  t->setCellSelected(1, b, true);
                  t->pasteText(QStringLiteral("5\n\n-7.5\n"));
              },
              false },
            { "Replace All",
              [](Table *t, int) {
                  t->replaceAllCells(QStringLiteral("8"), QStringLiteral("81"), false, true, false);
              },
              false },
            { "Clear a cell", [](Table *t, int b) { t->clearCell(5, b); }, false },
            { "Type a value", [](Table *t, int b) { t->setText(3, b, QStringLiteral("-3")); },
              false },
        };

        int k = 0;
        for (const Case &c : cases) {
            ++k;
            const QByteArray name = "Sw" + QByteArray::number(k);
            Table *t = table225(app, name.constData(), { "A", "B", "C", "E", "N" },
                                { 1, 2, 3, 4, 5, 6 });
            const double start[] = { 2, 5, 6, 8, 11, 12 };
            for (int r = 0; r < 6; ++r) {
                t->setCell(r, 1, start[r]);
                t->setCell(r, 3, 0.1 * (r + 1));
            }
            setFormula225(t, 2, QStringLiteral("B*10"));
            Table *u = table225(app, ("Sx" + QByteArray::number(k)).constData(), { "R" },
                                { 0, 0, 0, 0, 0, 0 });
            setFormula225(u, 0, QStringLiteral("tablecol(\"%1\",\"B\")+1").arg(t->name()));
            const QPointer<Column> cA = t->column(0), cB = t->column(1), cC = t->column(2),
                                   cE = t->column(3);
            MultiLayer *ml = app.multilayerPlot(
                    t, QStringList() << t->colName(1) << t->colName(2), Graph::Scatter, 0, -1,
                    t->colName(0));
            Graph *g = ml->activeGraph();
            app.activateSubWindow(ml);
            app.defineErrorBars(t->colName(1), t->colName(3), QwtErrorPlotCurve::Vertical);
            {
                DataSetDialog dlg(QStringLiteral("Curve"), &app);
                dlg.setGraph(g);
                dlg.setOperationType(QStringLiteral("fitLinear"));
                for (QComboBox *box : dlg.findChildren<QComboBox *>()) {
                    if (box->findText(t->colName(2)) >= 0) // (B has error bars: weights)
                        box->setCurrentText(t->colName(2));
                }
                dlg.accept();
            }
            TableStatistics *st = app.newTableStatistics(t, TableStatistics::StatColumn,
                                                         QList<int>() << 1 << 2);
            check225(g->curves() == 4 && st && st->numRows() == 2, "225l: setup");
            app.activateSubWindow(t);

            auto has = [](Column *col, int r) {
                return r < col->rowCount() && !col->isInvalid(r) && std::isfinite(col->valueAt(r));
            };
            auto near9 = [](double a, double b) {
                return std::abs(a - b) <= 1e-9 * std::max(1.0, std::abs(b));
            };
            auto followErrors = [&](bool withFit) {
                QStringList bad;
                QVector<double> xs, ys, es;
                for (Column *y : { cB.data(), cC.data() }) {
                    xs.clear();
                    ys.clear();
                    QVector<double> err;
                    for (int r = 0; r < t->numRows(); ++r) {
                        if (has(cA, r) && has(y, r)) {
                            xs << cA->valueAt(r);
                            ys << y->valueAt(r);
                            err << (has(cE, r) ? cE->valueAt(r) : 0.0);
                        }
                    }
                    if (y == cB)
                        es = err;
                    bool found = false;
                    for (int i = 0; i < g->curves(); ++i) {
                        auto *dc = dynamic_cast<DataCurve *>(g->curve(i));
                        if (!dc || dc->table() != t || dc->yColumnName() != t->name() + "_" + y->name()
                            || dynamic_cast<QwtErrorPlotCurve *>(dc))
                            continue;
                        found = true;
                        bool same = int(dc->dataSize()) == xs.size();
                        for (int p = 0; same && p < xs.size(); ++p)
                            same = near9(dc->x(p), xs[p]) && near9(dc->y(p), ys[p]);
                        if (!same)
                            bad << QStringLiteral("curve ") + y->name();
                    }
                    if (!found)
                        bad << QStringLiteral("lost curve ") + y->name();
                    double sum = 0;
                    int n = 0;
                    for (int r = 0; r < y->rowCount(); ++r) {
                        if (has(y, r) && !y->isMasked(r)) {
                            sum += y->valueAt(r);
                            ++n;
                        }
                    }
                    const int row = (y == cB) ? 0 : 1;
                    if (st->text(row, 0) != y->name() || !near9(st->cell(row, 10), n)
                        || (n > 0) == st->column(2)->isInvalid(row)
                        || (n > 0 && !near9(st->cell(row, 2), sum / n)))
                        bad << QStringLiteral("statistics ") + y->name();
                    if (y == cC && withFit && xs.size() >= 3) {
                        double mx = 0, my = 0, sxy = 0, sxx = 0;
                        for (int p = 0; p < xs.size(); ++p) {
                            mx += xs[p] / xs.size();
                            my += ys[p] / xs.size();
                        }
                        for (int p = 0; p < xs.size(); ++p) {
                            sxy += (xs[p] - mx) * (ys[p] - my);
                            sxx += (xs[p] - mx) * (xs[p] - mx);
                        }
                        const QwtPlotCurve *fit = g->curve(g->curves() - 1);
                        const int n = int(fit->dataSize());
                        const double slope = n < 2 ? 0.0
                                                   : (fit->y(n - 1) - fit->y(0))
                                        / (fit->x(n - 1) - fit->x(0));
                        if (std::abs(slope - sxy / sxx) > 1e-6)
                            bad << QStringLiteral("fit %1 instead of %2").arg(slope).arg(sxy / sxx);
                    }
                }
                for (int i = 0; i < g->curves(); ++i) {
                    if (auto *ec = dynamic_cast<QwtErrorPlotCurve *>(g->curve(i))) {
                        bool same = int(ec->errors().size()) == es.size();
                        for (int p = 0; same && p < es.size(); ++p)
                            same = near9(ec->errors()[p], es[p]);
                        if (!same)
                            bad << QStringLiteral("error bars");
                    }
                }
                if (!cC->formulaIntervals().isEmpty()) {
                    for (int r = 0; r < t->numRows(); ++r) {
                        if (has(cC, r) != has(cB, r)
                            || (has(cB, r) && !near9(cC->valueAt(r), cB->valueAt(r) * 10))) {
                            bad << QStringLiteral("formula C row %1").arg(r + 1);
                            break;
                        }
                    }
                }
                for (int r = 0; r < qMin(t->numRows(), u->numRows()); ++r) {
                    if (has(u->column(0), r) != has(cB, r)
                        || (has(cB, r) && !near9(u->cell(r, 0), cB->valueAt(r) + 1))) {
                        bad << QStringLiteral("formula of the other table, row %1").arg(r + 1);
                        break;
                    }
                }
                return bad.join(QStringLiteral(", "));
            };
            auto state = [&]() {
                QStringList s;
                for (int i = 0; i < t->numCols(); ++i) {
                    s << t->colLabel(i);
                    for (int r = 0; r < t->numRows(); ++r)
                        s << (has(t->column(i), r) ? QString::number(t->cell(r, i), 'g', 17)
                                                   : QStringLiteral("-"))
                                        + (t->column(i)->isMasked(r) ? "*" : "")
                                        + t->column(i)->formula(r);
                }
                return s.join(QLatin1Char('|'));
            };
            auto report = [&](const QString &bad, const char *when) {
                if (!bad.isEmpty())
                    std::cerr << "  [225l] " << c.name << ", " << when << ": " << bad.toStdString()
                              << std::endl;
                check225(bad.isEmpty(), "225l: graphs, formulas and statistics follow the data");
            };
            report(followErrors(true), "before");
            QUndoStack *us = t->d_future_table->undoStack();
            us->clear();
            const QString before = state();
            c.run(t, 1);
            QCoreApplication::processEvents();
            const QString after = state();
            check225(after != before, c.name);
            report(followErrors(true), "after the command");
            if (c.keepsUnselected) {
                bool kept = true;
                for (int r = 0; r < 6; ++r)
                    kept = kept && (gaps.contains(r) || t->cell(r, 1) == start[r]);
                if (!kept)
                    std::cerr << "  [225l] " << c.name << ": " << after.toStdString() << std::endl;
                check225(kept, "225l: cells that are not selected must keep their values");
            }
            const int steps = us->index();
            if (steps != 1)
                std::cerr << "  [225l] " << c.name << ": " << steps << " steps" << std::endl;
            check225(steps == 1, "225l: one Undo step");
            app.activateSubWindow(t);
            for (int i = 0; i < steps; ++i)
                app.undo();
            QCoreApplication::processEvents();
            check225(state() == before, "225l: Undo restores the worksheet");
            report(followErrors(false), "after Undo");
            app.activateSubWindow(t);
            for (int i = 0; i < steps; ++i)
                app.redo();
            QCoreApplication::processEvents();
            check225(state() == after, "225l: Redo restores the worksheet");
            report(followErrors(false), "after Redo");
        }

        // the first data of an empty column, undone
        Table *t = table225(app, "SwFirst", { "A", "B", "C" }, { 1, 2, 3 });
        setFormula225(t, 2, QStringLiteral("B*10"));
        t->deselectAll();
        t->goToCell(0, 1);
        t->setCellSelected(0, 1, true);
        t->pasteText(QStringLiteral("2\n4\n6\n"));
        MultiLayer *ml = app.multilayerPlot(t, QStringList() << t->colName(1) << t->colName(2),
                                            Graph::Scatter, 0, -1, t->colName(0));
        Graph *g = ml->activeGraph();
        auto points = [&]() {
            return QVector<int>{ int(g->curve(0)->dataSize()), int(g->curve(1)->dataSize()) };
        };
        check225(points() == QVector<int>({ 3, 3 }), "225l: curves of the pasted data");
        app.activateSubWindow(t);
        app.undo();
        check225(points() == QVector<int>({ 0, 0 }) && t->column(2)->isInvalid(0),
                 "225l: the curves are empty after the Undo of the first data");
        app.redo();
        check225(points() == QVector<int>({ 3, 3 }), "225l: the curves are back after Redo");
        app.saved = true;
    }

    // 225m: Fill Down writes the selected cells only
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        auto make = [&]() {
            Table *t = table225(app, "Fill", { "A", "B", "C" }, { 10, 11, 12, 13 });
            for (int r = 0; r < 4; ++r) {
                t->setCell(r, 1, 20 + r);
                t->setCell(r, 2, 30 + r);
            }
            t->deselectAll();
            return t;
        };
        auto select = [](Table *t, int col, const QVector<int> &rows) {
            for (int r : rows)
                t->setCellSelected(r, col, true);
        };
        Table *t = make();
        select(t, 0, { 0, 1, 2, 3 });
        select(t, 2, { 0, 1, 2, 3 });
        t->fillSelectionDown();
        check225(equals225(t, 0, { 10, 10, 10, 10 }, "fill A") && equals225(t, 1, { 20, 21, 22, 23 }, "fill B")
                         && equals225(t, 2, { 30, 30, 30, 30 }, "fill C"),
                 "225m: a column between the selected ones keeps its values");
        t = make();
        select(t, 0, { 0, 1, 3 });
        select(t, 1, { 1, 2 });
        t->fillSelectionDown();
        check225(equals225(t, 0, { 10, 10, 12, 10 }, "gap A") && equals225(t, 1, { 20, 21, 21, 23 }, "gap B"),
                 "225m: rows that are not selected keep their values");
        t = make();
        setFormula225(t, 2, QStringLiteral("A*2"));
        t->column(1)->setFormula(Interval<int>(0, 0), QStringLiteral("A+1"));
        t->column(1)->setInvalid(1, true);
        future::Table::setMixedCellText(t->column(1), 1, QStringLiteral("x"));
        t->deselectAll();
        select(t, 1, { 0, 2, 3 });
        t->fillSelectionDown();
        check225(t->column(1)->formula(1).isEmpty() && t->text(1, 1) == QLatin1String("x")
                         && t->column(1)->formula(2) == QLatin1String("A+1") && t->cell(2, 1) == 13
                         && t->cell(3, 1) == 14,
                 "225m: a formula goes to the selected rows only");
        // one row: the row above, one selected cell, no selection
        t = make();
        select(t, 0, { 2 });
        select(t, 2, { 2 });
        t->fillSelectionDown();
        check225(equals225(t, 0, { 10, 11, 11, 13 }, "row A") && equals225(t, 1, { 20, 21, 22, 23 }, "row B")
                         && equals225(t, 2, { 30, 31, 31, 33 }, "row C"),
                 "225m: a single row takes the row above");
        t = make();
        t->goToCell(3, 1);
        t->deselectAll();
        t->fillSelectionDown();
        check225(equals225(t, 1, { 20, 21, 22, 22 }, "current cell"),
                 "225m: without a selection the current cell is filled");
        // the formula box: Apply on columns A and C
        for (const QString &formula : { QStringLiteral("i*2"), QString() }) {
            t = make();
            setFormula225(t, 1, QStringLiteral("i+100"));
            t->deselectAll();
            select(t, 0, { 0, 1, 2, 3 });
            select(t, 2, { 0, 1, 2, 3 });
            auto *box = t->findChild<QTextEdit *>(QStringLiteral("formula_box"));
            check225(box != nullptr, "225m: formula box");
            if (!box)
                continue;
            box->setPlainText(formula);
            QMetaObject::invokeMethod(t, "applyFormula");
            check225(t->column(0)->formula(1) == formula && t->column(2)->formula(1) == formula
                             && t->column(1)->formula(1) == QLatin1String("i+100")
                             && equals225(t, 1, { 101, 102, 103, 104 }, "formula B"),
                     "225m: Apply leaves the column between the selected ones alone");
        }
        app.saved = true;
    }

    // 225n: worksheet <-> matrix and the ternary plot use the values, not the displayed text
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        app.show(); // (QMdiArea activates windows only once the main window was shown)
        const double nan = std::numeric_limits<double>::quiet_NaN();
        const double v[3][3] = { { 0.123456789, 1234567.891, 3 },
                                 { 4, nan, 6.02214076e23 },
                                 { 7, 8, 1.23456789e-9 } };
        Table *t = app.newTable(QStringLiteral("Mat225"), 3, 5);
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 3; ++c) {
                if (!std::isnan(v[r][c]))
                    t->setCell(r, c, v[r][c]);
            }
        }
        t->setColumnType(3, SciDAVis::ColumnMode::Text);
        t->column(3)->setTextAt(0, QLocale().toString(0.5));
        t->column(3)->setTextAt(1, QStringLiteral("abc"));
        t->setColumnType(4, SciDAVis::ColumnMode::DateTime);
        t->column(4)->setDateTimeAt(0, QDateTime(QDate(2026, 1, 2), QTime(0, 0)));
        app.activateSubWindow(t);
        QCoreApplication::processEvents();
        Matrix *m = app.convertTableToMatrix();
        bool same = m && m->numRows() == 3 && m->numCols() == 5;
        for (int r = 0; same && r < 3; ++r) {
            for (int c = 0; c < 3; ++c)
                same = same && (std::isnan(v[r][c]) ? std::isnan(m->cell(r, c)) : m->cell(r, c) == v[r][c]);
        }
        for (int r = 0; m && !same && r < m->numRows(); ++r) {
            for (int c = 0; c < m->numCols(); ++c)
                std::cerr << "  [225n] " << r << ',' << c << ' ' << m->cell(r, c) << std::endl;
        }
        check225(same, "225n: the matrix has the values of the worksheet");
        check225(m && m->cell(0, 3) == 0.5 && std::isnan(m->cell(1, 3)) && std::isnan(m->cell(2, 3))
                         && std::isnan(m->cell(0, 4)),
                 "225n: text and dates are no numbers");
        app.activateSubWindow(m);
        Table *back = app.convertMatrixToTable();
        check225(back && back->column(1)->isInvalid(1) && !back->column(1)->isInvalid(0)
                         && back->text(1, 1).isEmpty() && back->cell(0, 0) == v[0][0],
                 "225n: a missing matrix cell is an empty worksheet cell");

        Table *tern = table225(app, "Tern225", { "A", "B", "C" }, { 0.123456789, 0.2 });
        tern->setCell(0, 1, 0.987654321);
        tern->setCell(1, 1, 0.3);
        tern->setCell(0, 2, 0.555555555);
        tern->setCell(1, 2, 0.5);
        app.activateSubWindow(tern);
        app.plotTernary();
        const QPointF want = Graph::ternaryToCartesian(0.123456789, 0.987654321, 0.555555555);
        bool found = false;
        for (MyWidget *w : app.windowsList()) {
            auto *res = qobject_cast<Table *>(w);
            if (res && res->colLabel(0) == QLatin1String("Ternary_X"))
                found = std::abs(res->cell(0, 0) - want.x()) < 1e-14
                        && std::abs(res->cell(0, 1) - want.y()) < 1e-14;
        }
        check225(found, "225n: the ternary plot uses the full precision");
        app.saved = true;
    }

    // 225o: live column statistics stay with their columns
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *t = table225(app, "Stat225", { "A", "B", "C" }, { 0, 1, 2, 3 });
        for (int r = 0; r < 4; ++r) {
            t->setCell(r, 1, 10 * r);
            t->setCell(r, 2, 100 * r);
        }
        TableStatistics *st =
                app.newTableStatistics(t, TableStatistics::StatColumn, QList<int>() << 1 << 2);
        const QPointer<Column> b = t->column(1), c = t->column(2);
        auto set = [&](Column *col, double v) { t->setCell(0, t->d_future_table->columnIndex(col), v); };
        auto check = [&](double meanB, double meanC, const char *what) {
            const bool ok = st->numRows() == 2 && st->text(0, 0) == b->name()
                    && st->text(1, 0) == c->name() && std::abs(st->cell(0, 2) - meanB) < 1e-9
                    && std::abs(st->cell(1, 2) - meanC) < 1e-9;
            if (!ok) {
                std::cerr << "  [225o]";
                for (int r = 0; r < st->numRows(); ++r)
                    std::cerr << ' ' << st->text(r, 0).toStdString() << '=' << st->cell(r, 2);
                std::cerr << std::endl;
            }
            check225(ok, what);
        };
        auto targets = [&]() {
            return st->saveToString(QString()).section(QStringLiteral("Targets"), 1, 1)
                    .section(QLatin1Char('\n'), 0, 0);
        };
        check(15, 150, "225o: before");
        t->insertCols(0, 1);
        set(b, 40);
        check(25, 150, "225o: after a column is inserted");
        check225(targets() == QLatin1String("\t2\t3"), "225o: the saved columns after the insertion");
        t->d_future_table->moveColumn(3, 0);
        set(c, 400);
        check(25, 250, "225o: after a column is moved");
        check225(targets() == QLatin1String("\t3\t0"), "225o: the saved columns after the move");
        t->d_future_table->insertRows(1, 1);
        check(25, 250, "225o: after a row is inserted");
        t->setColName(3, QStringLiteral("Load"));
        set(b, 0);
        check(15, 250, "225o: after a column is renamed");
        app.activateSubWindow(t);
        for (int i = 0; i < 2; ++i)
            app.undo(); // the value and the name
        check(25, 250, "225o: after Undo");
        t->d_future_table->removeColumns(t->d_future_table->columnIndex(b), 1);
        set(c, 0);
        check225(st->numRows() == 1 && st->text(0, 0) == c->name()
                         && std::abs(st->cell(0, 2) - 150) < 1e-9
                         && targets() == QLatin1String("\t0"),
                 "225o: a removed column leaves the statistics of the others");
        app.saved = true;
    }

    // 225p: Undo and Redo restore the Label role
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        enum { Quick, Ribbon, OriginBar };
        for (int where : { Quick, Ribbon, OriginBar }) {
            app.setUiStyle(where == OriginBar ? ApplicationWindow::UiStyle::OriginPro
                                              : ApplicationWindow::UiStyle::ToriGraph,
                           false);
            QCoreApplication::processEvents();
            Table *t = table225(app, ("Role" + QByteArray::number(where)).constData(),
                                { "A", "Y1", "H" }, { 1, 2, 3 });
            for (int r = 0; r < 3; ++r) {
                t->setCell(r, 1, r + 1);
                t->setCell(r, 2, r + 5);
            }
            t->setColPlotDesignation(2, SciDAVis::Z);
            t->d_future_table->undoStack()->clear();
            app.activateSubWindow(t);
            QCoreApplication::processEvents();
            QToolButton *btn = nullptr;
            if (where == Quick)
                btn = t->findChild<QToolButton *>(QStringLiteral("WorksheetRoleLabelBtn"));
            else
                btn = app.findChild<QToolButton *>(where == Ribbon
                                                           ? QStringLiteral("RibbonWorksheetSetLabelBtn")
                                                           : QStringLiteral("OriginTbCol_SetLabelBtn"));
            check225(btn != nullptr, "225p: the Label button");
            if (!btn)
                continue;
            auto role = [&](int col) {
                const Column *c = t->column(col);
                return QStringLiteral("%1/%2/%3")
                        .arg(int(c->plotDesignation()))
                        .arg(int(c->columnMode()))
                        .arg(c->property("_tg_label_role").toBool());
            };
            auto roles = [&]() { return role(1) + QLatin1Char(' ') + role(2); };
            QStringList history{ roles() };
            for (int col : { 2, 1 }) {
                t->deselectAll();
                t->setCellsSelected(0, col, 2, col);
                t->d_future_table->setCurrentColumn(col);
                QCoreApplication::processEvents();
                btn->click();
                QCoreApplication::processEvents();
                check225(t->column(col)->property("_tg_label_role").toBool()
                                 && t->colPlotDesignation(col) == SciDAVis::noDesignation,
                         "225p: the column is a label column");
                history << roles();
                t->d_future_table->setSelectedColumnsAsY();
                check225(!t->column(col)->property("_tg_label_role").toBool(),
                         "225p: Set as Y ends the label role");
                history << roles();
            }
            app.activateSubWindow(t);
            bool ok = t->d_future_table->undoStack()->index() == history.size() - 1;
            for (int i = history.size() - 2; ok && i >= 0; --i) {
                app.undo();
                ok = roles() == history.at(i);
                if (!ok)
                    std::cerr << "  [225p] " << where << " undo " << i << ": " << roles().toStdString()
                              << " want " << history.at(i).toStdString() << std::endl;
            }
            check225(ok, "225p: Undo restores the role");
            for (int i = 1; ok && i < history.size(); ++i) {
                app.redo();
                ok = roles() == history.at(i);
            }
            check225(ok, "225p: Redo restores the role");
            // "Disregard" of the menu on a label column
            t->deselectAll();
            t->setCellsSelected(0, 2, 2, 2);
            btn->click();
            t->d_future_table->setSelectedColumnsAsNone();
            check225(!t->column(2)->property("_tg_label_role").toBool(),
                     "225p: Disregard ends the label role");
        }
        app.saved = true;
    }

    // 225q: the heat map of a matrix follows every command, its Undo and its Redo
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        struct Case
        {
            const char *name;
            std::function<void(Matrix *)> run;
            bool gaps; // only the cells (0,0), (0,2) and (3,1) may change
        };
        auto selectGaps = [](Matrix *m) {
            auto *view = static_cast<MatrixView *>(m->d_future_matrix->view());
            view->setCellSelected(0, 0);
            view->setCellSelected(0, 2);
            view->setCellSelected(3, 1);
        };
        const QVector<Case> cases{
            { "clear", [](Matrix *m) { m->d_future_matrix->clear(); }, false },
            { "clear cells",
              [&](Matrix *m) {
                  selectGaps(m);
                  m->d_future_matrix->clearSelectedCells();
              },
              true },
            { "clear columns",
              [&](Matrix *m) {
                  selectGaps(m);
                  m->d_future_matrix->clearSelectedColumns();
              },
              false },
            { "clear rows",
              [&](Matrix *m) {
                  selectGaps(m);
                  m->d_future_matrix->clearSelectedRows();
              },
              false },
            { "transpose", [](Matrix *m) { m->transpose(); }, false },
            { "mirror vertically", [](Matrix *m) { m->d_future_matrix->mirrorVertically(); }, false },
            { "mirror horizontally", [](Matrix *m) { m->d_future_matrix->mirrorHorizontally(); },
              false },
            { "invert", [](Matrix *m) { m->invert(); }, false },
            { "set a cell", [](Matrix *m) { m->setCell(1, 1, -40); }, false },
            { "fewer rows", [](Matrix *m) { m->setNumRows(2); }, false },
            { "more columns", [](Matrix *m) { m->setNumCols(6); }, false },
            { "insert rows", [](Matrix *m) { m->d_future_matrix->insertRows(1, 1); }, false },
            { "remove columns", [](Matrix *m) { m->d_future_matrix->removeColumns(0, 1); }, false },
            { "coordinates", [](Matrix *m) { m->d_future_matrix->setXEnd(55); }, false },
            { "formula",
              [](Matrix *m) {
                  m->setFormula(QStringLiteral("i*100+j"));
                  m->d_future_matrix->selectAll();
                  m->recalculate();
              },
              false },
        };
        for (const Case &c : cases) {
            Matrix *m = app.newMatrix(QStringLiteral("Mq"), 4, 4);
            const double v[4][4] = {
                { 5, 1, 2, 0.5 }, { 1, 7, 0.25, 3 }, { 2, 1, 9, 1 }, { 0.5, 2, 1, 11 }
            };
            for (int r = 0; r < 4; ++r) {
                for (int col = 0; col < 4; ++col)
                    m->setCell(r, col, v[r][col]);
            }
            MultiLayer *ml = app.plotGrayScale(m);
            auto *sp = ml ? dynamic_cast<Spectrogram *>(ml->activeGraph()->plotItem(0)) : nullptr;
            check225(sp != nullptr, "225q: heat map");
            if (!sp)
                continue;
            auto state = [&]() {
                QStringList s{ QString::number(m->d_future_matrix->xEnd()) };
                for (int r = 0; r < m->numRows(); ++r) {
                    for (int col = 0; col < m->numCols(); ++col)
                        s << QString::number(m->cell(r, col), 'g', 17);
                    s << QStringLiteral("|");
                }
                return s.join(QLatin1Char(' '));
            };
            auto follows = [&](const char *when) {
                const MatrixData now(m);
                const QwtRasterData &drawn = sp->data();
                const QwtDoubleRect box = now.boundingRect();
                bool same = drawn.boundingRect() == box;
                for (int a = 0; same && a < 30; ++a) {
                    for (int b = 0; same && b < 30; ++b) {
                        const double x = box.left() + box.width() * (a + 0.5) / 30;
                        const double y = box.top() + box.height() * (b + 0.5) / 30;
                        const double p = drawn.value(x, y), q = now.value(x, y);
                        same = p == q || (std::isnan(p) && std::isnan(q));
                    }
                }
                if (!same)
                    std::cerr << "  [225q] " << c.name << ' ' << when << std::endl;
                check225(same, "225q: the heat map follows the matrix");
            };
            QUndoStack *us = m->d_future_matrix->undoStack();
            us->clear();
            const QString before = state();
            c.run(m);
            QCoreApplication::processEvents();
            const QString after = state();
            if (after == before || us->index() < 1)
                std::cerr << "  [225q] " << c.name << " steps " << us->index() << std::endl;
            check225(after != before && us->index() >= 1, "225q: the command changes the matrix");
            follows("after the command");
            for (int r = 0; c.gaps && r < 4; ++r) {
                for (int col = 0; col < 4; ++col) {
                    const bool selected = (r == 0 && (col == 0 || col == 2)) || (r == 3 && col == 1);
                    check225((m->cell(r, col) == v[r][col]) != selected,
                             "225q: the selected cells only");
                }
            }
            const int steps = us->index();
            for (int i = 0; i < steps; ++i)
                us->undo();
            QCoreApplication::processEvents();
            if (state() != before)
                std::cerr << "  [225q] " << c.name << " undo: " << state().toStdString() << std::endl;
            check225(state() == before, "225q: Undo restores the matrix");
            follows("after Undo");
            for (int i = 0; i < steps; ++i)
                us->redo();
            QCoreApplication::processEvents();
            check225(state() == after, "225q: Redo restores the matrix");
            follows("after Redo");
        }
        app.saved = true;
    }

    // 225r: Undo of removed columns brings their rows back into the live column statistics
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *t = table225(app, "Stat225r", { "A", "B", "C", "D" }, { 0, 1, 2, 3 });
        for (int r = 0; r < 4; ++r) {
            t->setCell(r, 1, 10 * r);
            t->setCell(r, 2, 100 * r);
            t->setCell(r, 3, 1000 * r);
        }
        TableStatistics *st = app.newTableStatistics(t, TableStatistics::StatColumn,
                                                     QList<int>() << 1 << 2 << 3);
        auto state = [&]() {
            QStringList s;
            for (int r = 0; r < st->numRows(); ++r)
                s << st->text(r, 0) + QLatin1Char('=') + QString::number(st->cell(r, 2));
            return s.join(QLatin1Char(' '))
                    + st->saveToString(QString()).section(QStringLiteral("Targets"), 1, 1)
                              .section(QLatin1Char('\n'), 0, 0);
        };
        auto expect = [&](const char *want, const char *what) {
            if (state() != QLatin1String(want))
                std::cerr << "  [225r] " << state().toStdString() << std::endl;
            check225(state() == QLatin1String(want), what);
        };
        const char *all = "B=15 C=150 D=1500\t1\t2\t3";
        expect(all, "225r: before");
        app.activateSubWindow(t);
        t->d_future_table->removeColumns(1, 2);
        expect("D=1500\t1", "225r: two columns removed");
        app.undo();
        expect(all, "225r: Undo of removing two columns");
        app.redo();
        expect("D=1500\t1", "225r: Redo");
        app.undo();
        expect(all, "225r: Undo again");
        t->d_future_table->removeColumns(1, 1);
        t->d_future_table->removeColumns(2, 1);
        expect("C=150\t1", "225r: two columns removed one after the other");
        app.undo();
        expect("C=150 D=1500\t1\t2", "225r: Undo of the second removal");
        app.undo();
        expect(all, "225r: Undo of the first removal");
        t->setCell(0, 1, 40);
        expect("B=25 C=150 D=1500\t1\t2\t3", "225r: a restored row follows its column");
        app.saved = true;
    }

    // 225s: "Set As" in the object tree of the inspector ends the Label role of a column
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *t = table225(app, "Dock225", { "A", "B", "N" }, { 0, 1 });
        auto isLabel = [&]() { return t->column(2)->property("_tg_label_role").toBool(); };
        app.setHeadlessMode(false);
        GraphInspectorDock dock(&app);
        dock.setFloating(true);
        dock.setOriginProObjectManagerMode(true); // worksheets are in the tree only in this mode
        dock.show();
        dock.setCollapsedRail(false);
        for (const SciDAVis::PlotDesignation pd : { SciDAVis::noDesignation, SciDAVis::Y }) {
            t->column(2)->setLabelRole(true);
            t->column(2)->setPlotDesignation(SciDAVis::noDesignation);
            dock.setTargetTable(t);
            QCoreApplication::processEvents(); // lets the dock finish its layout and refreshes
            dock.refreshObjectTree();
            QTreeWidget *tree = dock.objectTree();
            tree->expandAll();
            QTreeWidgetItem *item = nullptr; // no events from here on: a refresh deletes the items
            for (QTreeWidgetItemIterator it(tree); *it && !item; ++it) {
                if ((*it)->data(0, Qt::UserRole + 7).toInt() == 2 // a column
                    && (*it)->data(0, Qt::UserRole + 2).toInt() == 2
                    && (*it)->data(0, Qt::UserRole + 8).value<QObject *>() == t)
                    item = *it;
            }
            check225(item != nullptr, "225s: the column is in the object tree");
            if (!item)
                break;
            tree->scrollToItem(item);
            const QPoint pos = tree->visualItemRect(item).center();
            check225(tree->itemAt(pos) == item, "225s: the column can be clicked");
            int ticks = 0;
            QTimer timer;
            timer.setInterval(20);
            QObject::connect(&timer, &QTimer::timeout, &timer, [&]() {
                auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
                if (!menu)
                    return;
                if (++ticks > 100) {
                    menu->close();
                    return;
                }
                QAction *next = nullptr;
                for (QAction *a : menu->actions()) {
                    if (a->menu() && a->menu()->actions().size() == 6)
                        next = a; // "Set As"
                }
                if (next) {
                    if (menu->activeAction() != next)
                        menu->setActiveAction(next);
                    return;
                }
                if (menu->actions().size() != 6)
                    return;
                menu->setActiveAction(menu->actions().at(pd == SciDAVis::Y ? 1 : 5));
                QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
                QApplication::sendEvent(menu, &enter);
            });
            timer.start();
            QMetaObject::invokeMethod(tree, "customContextMenuRequested", Qt::DirectConnection,
                                      Q_ARG(QPoint, pos));
            timer.stop();
            check225(!isLabel() && t->colPlotDesignation(2) == pd,
                     "225s: Set As in the object tree ends the label role");
            t->d_future_table->undoStack()->undo();
            check225(isLabel() && t->colPlotDesignation(2) == SciDAVis::noDesignation,
                     "225s: one Undo brings the label role back");
        }
        app.setHeadlessMode(true);
        app.saved = true;
    }

    // 225t: a 3D plot whose data are too small to draw says so instead of showing an empty box
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        auto messageOf = [&](const std::function<void()> &plot) {
            QString text;
            QTimer timer;
            timer.setInterval(20);
            QObject::connect(&timer, &QTimer::timeout, &timer, [&]() {
                if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                    text = box->text();
                    box->reject();
                }
            });
            app.setHeadlessMode(false);
            timer.start();
            plot();
            timer.stop();
            app.setHeadlessMode(true);
            return text;
        };
        auto matrixMessage = [&](int rows, int cols) {
            Matrix *m = app.newMatrix(rows, cols);
            for (int r = 0; r < rows; ++r) {
                for (int c = 0; c < cols; ++c)
                    m->setCell(r, c, r + c);
            }
            return messageOf([&]() {
                app.activateSubWindow(m);
                app.plot3DMatrix(Qwt3D::FILLEDMESH);
            });
        };
        const QString matrixText = ApplicationWindow::tr(
                "The plot is empty: a 3D plot needs a matrix with at least 2 rows and 2 columns.");
        check225(matrixMessage(1, 3) == matrixText, "225t: a matrix of one row");
        check225(matrixMessage(3, 1) == matrixText, "225t: a matrix of one column");
        check225(matrixMessage(2, 2).isEmpty(), "225t: no message for a plot that is drawn");

        Table *t = table225(app, "Ribbon225", { "A", "B", "C" }, { 0 });
        t->setCell(0, 2, 5);
        t->setColPlotDesignation(2, SciDAVis::Z);
        const QString ribbon = messageOf([&]() {
            app.activateSubWindow(t);
            t->deselectAll();
            t->setCellsSelected(0, 2, 0, 2, true);
            app.plot3DRibbon();
        });
        check225(ribbon == ApplicationWindow::tr("The plot is empty: a ribbon needs at least 2 rows "
                                                 "with numbers in both columns."),
                 "225t: a ribbon of one point");
        app.saved = true;
    }

    // 225u: functions at the ends of their range (a sum of narrow peaks must stay finite)
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        auto is = [](double got, double want) {
            return want == 0.0 ? got == 0.0 : std::abs(got - want) <= 1e-12 * std::abs(want);
        };
        struct Case
        {
            const char *formula;
            double want;
            bool inMyParser; // also offered for function curves and fits
        };
        const Case cases[] = {
            { "erfz(39)", 0.0, true },
            { "erfz(-100)", 0.0, true },
            { "hazard(-39)", 0.0, true },
            { "beta(600,600)", 0.0, true },
            { "bessel_jn(0.001,150)", 0.0, true },
            { "erfz(1)", 0.24197072451914337, true },
            { "asinh(-1e8)", -19.113827924512311, true },
            { "asinh(-3e7)", -17.909855120186375, true },
            { "asinh(1e8)", 19.113827924512311, true },
            { "asinh(1e-17)", 1e-17, true },
            { "asinh(-1e200)", -461.2101657793691, true },
            { "acosh(1e200)", 461.2101657793691, true },
            { "atanh(1e-17)", 1e-17, true },
            { "atanh(0.5)", 0.54930614433405485, true },
            { "round(1.602177e-19,22)", 1.602e-19, true },
            { "round(6.62607015e-34,36)", 6.63e-34, true },
            { "round(1.23456e20,-18)", 1.23e20, true },
            { "round(1.23456e-305,307)", 1.23e-305, true },
            { "round(1e300,5)", 1e300, true },
            { "round(1.6e-19,3)", 0.0, true },
            { "round(-2.5)", -3.0, true },
            { "round(123.456,-2)", 100.0, true },
            { "round(1.25,1)", 1.3, true },
            { "prec(1.2345e-305,3)", 1.23e-305, true },
            { "prec(1.602177e-19,4)", 1.602e-19, true },
            { "prec(123456,2)", 120000.0, true },
            { "prec(1.5,1e12)", 1.5, true },
            { "bessel_jn_zero(1,2)", 7.0155866698156188, false },
        };
        Table *t = table225(app, "Spec", { "A", "R" }, { 1 });
        for (const Case &c : cases) {
            setFormula225(t, 1, QString::fromLatin1(c.formula));
            const double cell = t->column(1)->isInvalid(0) ? NAN : t->cell(0, 1);
            if (!is(cell, c.want))
                std::cerr << "  [225u] " << c.formula << " = " << cell << std::endl;
            check225(is(cell, c.want), "225u: value of a function in a column formula");
            if (!c.inMyParser)
                continue;
            double v = NAN;
            const bool ok = evalAxisScalarExpr(QString::fromLatin1(c.formula), &v) && is(v, c.want);
            if (!ok)
                std::cerr << "  [225u] MyParser: " << c.formula << " = " << v << std::endl;
            check225(ok, "225u: the same function in a function curve");
        }
        for (const char *f : { "bessel_jn_zero(1,-1)", "asin(2)", "acosh(0.5)", "gamma(-1)" }) {
            setFormula225(t, 1, QString::fromLatin1(f));
            check225(t->column(1)->isInvalid(0) || !std::isfinite(t->cell(0, 1)),
                     "225u: no value outside the domain");
        }
        app.saved = true;
    }

    // 225v: a renamed column keeps its formulas whatever the new and the old name look like
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        struct Case
        {
            const char *from;
            const char *to;
            const char *formula;
            const char *renamed;
        };
        const Case cases[] = {
            // names that are a constant or the row / column number when written alone
            { "B", "e", "B*2", "col(\"e\")*2" },
            { "B", "i", "B*2", "col(\"i\")*2" },
            { "B", "j", "B*2", "col(\"j\")*2" },
            { "B", "pi", "B*2", "col(\"pi\")*2" },
            { "B", "Pi", "B*2", "col(\"Pi\")*2" },
            { "B", "PI", "B*2", "col(\"PI\")*2" },
            { "B", "i", "B[i]*2", "col(\"i\")[i]*2" },
            { "e", "Q", "e[i]*2", "Q[i]*2" },
            { "pi", "Q", "pi[i]*2", "Q[i]*2" },
            { "B", "E", "B*2", "E*2" },
            { "B", "Q", "B*2", "Q*2" },
            // a variable of the formula
            { "B", "x", "x=A*0, x+B*2", "x=A*0, x+col(\"x\")*2" },
            // a name with '/' in cell()
            { "I/A", "J", "cell(\"I/A\",i)*2", "cell(\"J\",i)*2" },
            { "I/A", "J", "cell(i,\"I/A\")*2", "cell(i,\"J\")*2" },
            { "I/A", "J", "Cell(i,\"I/A\")*2", "Cell(i,\"J\")*2" },
            { "I/A", "J", "col(\"I/A\")+cell(\"I/A\",i)", "col(\"J\")+cell(\"J\",i)" },
            { "I/A", "J/K", "cell(\"I/A\",i)*2", "cell(\"J\\/K\",i)*2" },
            // a new name with quotes
            { "B", "d \"in\"", "B*2", "col(\"d \\\"in\\\"\")*2" },
            { "B", "d \"in\"", "col(\"B\")*2", "col(\"d \\\"in\\\"\")*2" },
            { "B", "d \"in\"", "tablecol(\"%1\",\"B\")*2", "tablecol(\"%1\",\"d \\\"in\\\"\")*2" },
        };
        int k = 0;
        for (const Case &c : cases) {
            const QByteArray name = "Ren" + QByteArray::number(++k);
            Table *t = table225(app, name.constData(), { "A", QString::fromLatin1(c.from), "F" },
                                { 1, 2, 3 });
            for (int r = 0; r < 3; ++r)
                t->setCell(r, 1, 10 * (r + 1));
            setFormula225(t, 2, QString::fromLatin1(c.formula).replace("%1", t->name()));
            check225(equals225(t, 2, { 20, 40, 60 }, c.formula), "225v: before the rename");
            t->setColName(1, QString::fromLatin1(c.to));
            check225(t->column(2)->formula(0)
                             == QString::fromLatin1(c.renamed).replace("%1", t->name()),
                     "225v: the formula follows the renamed column");
            t->recalculate(2, false);
            check225(equals225(t, 2, { 20, 40, 60 }, c.renamed), "225v: after the rename");
            t->setCell(1, 1, 25.0);
            check225(equals225(t, 2, { 20, 50, 60 }, c.renamed), "225v: after an edit");
        }
        // a variable that has the old name is no reference to the column
        Table *v = table225(app, "RenVar", { "A", "B", "F" }, { 1, 2, 3 });
        setFormula225(v, 2, QStringLiteral("B=A*2, B+1"));
        v->setColName(1, QStringLiteral("Q"));
        v->recalculate(2, false);
        check225(equals225(v, 2, { 3, 5, 7 }, "B=A*2, B+1"), "225v: a variable is not renamed");

        // cell("I/A", i) reads the column "I/A": it is calculated after that column
        Table *t = table225(app, "Dep", { "x", "F", "I/A" }, { 1, 2, 3 });
        setFormula225(t, 2, QStringLiteral("x*2"));
        setFormula225(t, 1, QStringLiteral("cell(\"I/A\",i)"));
        t->setCell(1, 0, 10.0);
        check225(equals225(t, 1, { 2, 20, 6 }, "cell(\"I/A\",i)"),
                 "225v: cell(\"I/A\",i) must follow the column I/A");

        // Undo of a faulty formula takes its error mark away
        Table *u = table225(app, "ErrMark", { "A", "B" }, { 1, 2, 3 });
        u->setCommand(1, QStringLiteral("col(\"Nope\")*2"));
        check225(!u->column(1)->formulaError().isEmpty(), "225v: a faulty formula is marked");
        Table::beginUndoRedoReplay();
        u->d_future_table->undoStack()->undo();
        Table::endUndoRedoReplay();
        check225(u->column(1)->formulaIntervals().isEmpty() && u->column(1)->formulaError().isEmpty(),
                 "225v: Undo of the formula takes the mark away");
        app.saved = true;
    }

    // 225w: error bars, histograms, boxes, pies and vectors stay when their column gets a text or a
    // date, and all curves of a closed table come back with it
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        PythonAutomationServer *srv = app.pythonAutomationServer();
        int id = 22500;
        auto rpc = [&](const char *method, const QJsonObject &params) {
            const QJsonObject resp = srv->handleRpcRequest(QJsonObject{
                    { "jsonrpc", "2.0" }, { "id", ++id }, { "method", method }, { "params", params } });
            const QString error = resp.value("error").toObject().value("message").toString();
            if (!error.isEmpty())
                std::cerr << "  [225w] " << method << ": " << error.toStdString() << std::endl;
            check225(error.isEmpty(), "225w: the command");
        };
        // every point of every curve, with the error values
        auto drawn = [&](const char *graph) {
            QStringList out;
            for (MyWidget *w : app.windowsList()) {
                if (!w->inherits("MultiLayer") || w->name() != QLatin1String(graph))
                    continue;
                for (QWidget *l : static_cast<MultiLayer *>(w)->graphPtrs()) {
                    auto *g = static_cast<Graph *>(l);
                    for (int c = 0; c < g->curves(); ++c) {
                        QwtPlotCurve *curve = g->curve(c);
                        QString s = curve->title().text() + QLatin1Char(':');
                        const auto *er = dynamic_cast<QwtErrorPlotCurve *>(curve);
                        for (int p = 0; p < curve->dataSize(); ++p)
                            s += QStringLiteral(" %1,%2,%3")
                                         .arg(curve->x(p))
                                         .arg(curve->y(p))
                                         .arg(er ? er->errorValue(p) : 0.0);
                        out << s;
                    }
                }
            }
            return out;
        };
        auto fill = [&](const char *name) {
            Table *t = table225(app, name, { "A", "B", "N" }, { 1, 2, 3, 4, 5 });
            for (int r = 0; r < 5; ++r) {
                t->setCell(r, 1, r + 3);
                t->setCell(r, 2, 2 * r + 1);
            }
            return t;
        };
        struct Plot
        {
            const char *method;
            QJsonObject params;
            int curves;
        };
        const Plot plots[] = {
            { "plot.xy", { { "x_col", "A" }, { "y_cols", QJsonArray{ "B" } }, { "y_err_col", "N" } }, 2 },
            { "plot.histogram", { { "col", "N" } }, 1 },
            { "plot.box", { { "cols", QJsonArray{ "B", "N" } } }, 2 },
            { "plot.pie", { { "col", "N" } }, 1 },
            { "plot.vectors",
              { { "x_col", "A" }, { "y_col", "N" }, { "u_col", "B" }, { "v_col", "B" } },
              1 },
        };
        int k = 0;
        for (const Plot &p : plots) {
            ++k;
            const QByteArray name = "Keep" + QByteArray::number(k);
            const QByteArray graph = "KeepG" + QByteArray::number(k);
            Table *t = fill(name.constData());
            QJsonObject params = p.params;
            params["table"] = t->name();
            params["graph_name"] = QString::fromLatin1(graph);
            rpc(p.method, params);
            const QStringList before = drawn(graph.constData());
            check225(before.size() == p.curves, "225w: the plot");
            const QJsonObject col{ { "table", t->name() }, { "col", "N" } };
            QJsonObject cell = col, text = col, date = col;
            cell["row"] = 1;
            cell["value"] = "abc";
            text["mode"] = "text";
            date["mode"] = "datetime";
            const QPair<const char *, QJsonObject> edits[] = {
                { "table.set_cell", cell },
                { "table.set_column_meta", text },
                { "table.set_column_meta", date },
            };
            for (const auto &e : edits) {
                rpc(e.first, e.second);
                check225(t->column(2)->columnMode() != SciDAVis::ColumnMode::Numeric
                                 && drawn(graph.constData()).size() == p.curves,
                         "225w: the plot of a column that became text or a date must stay");
                rpc("app.undo", { { "table", t->name() } });
                const QStringList after = drawn(graph.constData());
                if (after != before)
                    std::cerr << "  [225w] " << p.method << " " << e.first << "\n    "
                              << before.join(" | ").toStdString() << "\n    "
                              << after.join(" | ").toStdString() << std::endl;
                check225(after == before, "225w: Undo of the change must bring the plot back");
            }
            // the numbers in the other rows are still shown
            rpc("table.set_cell", cell);
            const QStringList edited = drawn(graph.constData());
            check225(edited != before && edited.size() == p.curves
                             && edited.last().count(QLatin1Char(',')) > 0,
                     "225w: only the cell with the text is left out");
            rpc("app.undo", { { "table", t->name() } });
        }

        // a table closed with a line graph, error bars and a histogram of it
        const QString tn = fill("Hist225")->name();
        rpc("plot.xy",
            { { "table", tn }, { "x_col", "A" }, { "y_cols", QJsonArray{ "B", "N" } }, { "graph_name", "HL" } });
        rpc("plot.xy",
            { { "table", tn }, { "x_col", "A" }, { "y_cols", QJsonArray{ "B" } }, { "y_err_col", "N" }, { "graph_name", "HE" } });
        rpc("plot.histogram", { { "table", tn }, { "col", "N" }, { "graph_name", "HH" } });
        auto all = [&]() { return QList<QStringList>{ drawn("HL"), drawn("HE"), drawn("HH") }; };
        const QList<QStringList> before = all();
        check225(before.at(0).size() == 2 && before.at(1).size() == 2 && before.at(2).size() == 1,
                 "225w: the three graphs");
        rpc("app.close_window", { { "name", tn } });
        check225(all().at(0).isEmpty() && all().at(2).isEmpty(), "225w: closed with the table");
        rpc("app.undo", {});
        check225(all() == before, "225w: Undo of closing the table must bring all curves back");
        rpc("app.redo", {});
        check225(all().at(0).isEmpty() && all().at(2).isEmpty(), "225w: Redo closes it again");
        rpc("app.undo", {});
        check225(all() == before, "225w: the second Undo must bring them back, too");
        app.saved = true;
    }

    // 225x: a 3D plot is filled again when the column, the worksheet or the matrix it shows comes
    // back with Undo
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        PythonAutomationServer *srv = app.pythonAutomationServer();
        int id = 22600;
        auto rpc = [&](const char *method, const QJsonObject &params) {
            const QJsonObject resp = srv->handleRpcRequest(QJsonObject{
                    { "jsonrpc", "2.0" }, { "id", ++id }, { "method", method }, { "params", params } });
            const QString error = resp.value("error").toObject().value("message").toString();
            if (!error.isEmpty())
                std::cerr << "  [225x] " << method << ": " << error.toStdString() << std::endl;
            check225(error.isEmpty(), "225x: the command");
        };
        auto shown = [&](const char *name) {
            for (MyWidget *w : app.windowsList()) {
                auto *g = qobject_cast<Graph3D *>(w);
                if (g && g->name() == QLatin1String(name))
                    return QStringLiteral("%1 %2 %3 %4..%5")
                            .arg(g->hasData())
                            .arg(g->getTable() ? g->getTable()->name() : QString(), g->formula())
                            .arg(g->zStart())
                            .arg(g->zStop());
            }
            return QString();
        };
        Table *t = table225(app, "Sheet3D", { "A", "B", "N" }, { 1, 2, 3, 4, 5 });
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 1, (r * r) % 7);
            t->setCell(r, 2, 2 * r + 1);
        }
        const QString tn = t->name();
        rpc("plot.3d_xyz", { { "table", tn }, { "x_col", "A" }, { "y_col", "B" }, { "z_col", "N" },
                             { "style", "scatter" }, { "graph_name", "S3" } });
        rpc("plot.3d_xyz", { { "table", tn }, { "x_col", "A" }, { "z_col", "N" },
                             { "style", "ribbon" }, { "graph_name", "R3" } });
        rpc("matrix.create", { { "name", "M3" }, { "rows", 2 }, { "cols", 3 } });
        rpc("matrix.set_data",
            { { "matrix", "M3" },
              { "data", QJsonArray{ QJsonArray{ 1, 2, 3 }, QJsonArray{ 4, 5, 9 } } } });
        rpc("plot.3d_matrix", { { "matrix", "M3" }, { "style", "surface" }, { "graph_name", "P3" } });
        auto all = [&]() { return QStringList{ shown("S3"), shown("R3"), shown("P3") }; };
        const QStringList before = all();
        check225(before.filter(QRegularExpression("^1 ")).size() == 3, "225x: the 3D plots");
        struct Step
        {
            const char *method;
            QJsonObject params;
            QList<int> cleared; // the plots it empties
        };
        const Step steps[] = {
            { "table.remove_column", { { "table", tn }, { "col", "N" } }, { 0, 1 } },
            { "table.remove_column", { { "table", tn }, { "col", "B" } }, { 0 } },
            { "app.close_window", { { "name", tn } }, { 0, 1 } },
            { "app.close_window", { { "name", "M3" } }, { 2 } },
        };
        for (const Step &s : steps) {
            rpc(s.method, s.params);
            for (int round = 0; round < 2; ++round) {
                const QStringList out = all();
                for (int i = 0; i < 3; ++i)
                    check225(s.cleared.contains(i) ? out.at(i).startsWith("0 ")
                                                   : out.at(i) == before.at(i),
                             "225x: only the plots of the removed data are emptied");
                rpc("app.undo", {});
                if (all() != before)
                    std::cerr << "  [225x] " << s.method << "\n    "
                              << before.join(" | ").toStdString() << "\n    "
                              << all().join(" | ").toStdString() << std::endl;
                check225(all() == before, "225x: Undo must fill the 3D plots again");
                if (round == 0)
                    rpc("app.redo", {});
            }
        }
        // two columns gone: the plot waits for both
        rpc("table.remove_column", { { "table", tn }, { "col", "N" } });
        rpc("table.remove_column", { { "table", tn }, { "col", "A" } });
        rpc("app.undo", {});
        check225(shown("S3").startsWith("0 "), "225x: one of the two columns is not enough");
        rpc("app.undo", {});
        check225(all() == before, "225x: both columns are back");
        // the plot follows its data again
        t->setCell(4, 2, 50.0);
        check225(shown("S3") != before.at(0), "225x: an edit after Undo reaches the 3D plot");
        app.saved = true;
    }

    // 225y: a date, a month or a text typed into a cell of a formula column replaces its formula
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *t = table225(app, "Typed", { "A", "D", "W", "M" }, { 1, 2, 3 });
        t->setColumnType(1, SciDAVis::ColumnMode::DateTime);
        t->setColumnType(2, SciDAVis::ColumnMode::Text);
        t->setColumnType(3, SciDAVis::ColumnMode::Month);
        setFormula225(t, 1, QStringLiteral("A+20000"));
        setFormula225(t, 2, QStringLiteral("A*2"));
        setFormula225(t, 3, QStringLiteral("A"));
        const QString month = t->column(3)->asStringColumn()->textAt(2);
        const QString date = t->column(1)->asStringColumn()->textAt(0);
        type225(t, 1, 1, date);
        type225(t, 1, 2, QStringLiteral("x"));
        type225(t, 1, 3, month);
        t->setCell(0, 0, 5);
        t->setCell(1, 0, 6);
        is225(t, 1, "2024-10-09T00:00:00 2024-10-05T00:00:00 2024-10-07T00:00:00; f 1 3",
              "225y: the typed date stays");
        is225(t, 2, "10 x 6; f 1 3", "225y: the typed text stays");
        check225(t->column(3)->asStringColumn()->textAt(1) == month && t->column(3)->formula(1).isEmpty(),
                 "225y: the typed month stays");
        // leaving the cell editor without a change is no typed value
        {
            TableModel m(t->d_future_table);
            for (int c : { 1, 2, 3 })
                m.setData(m.index(2, c), m.data(m.index(2, c), Qt::EditRole), Qt::EditRole);
        }
        check225(!t->column(1)->formula(2).isEmpty() && !t->column(2)->formula(2).isEmpty()
                         && !t->column(3)->formula(2).isEmpty(),
                 "225y: an unchanged cell keeps its formula");
        QUndoStack *us = t->d_future_table->undoStack();
        for (int k = 0; k < 3; ++k) // A2, A1, month
            us->undo();
        us->undo();
        is225(t, 2, "2 4 6; f 1 2 3", "225y: Undo brings the formula back");
        app.saved = true;
    }

    // 225z: a formula that fails empties its own rows only
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *t = table225(app, "Fail", { "A", "B", "C", "W", "D" }, { 1, 2, 3, 4, 5, 6 });
        for (int r = 0; r < 6; ++r)
            t->setCell(r, 1, 6 - r);
        t->setColumnType(3, SciDAVis::ColumnMode::Text);
        t->setColumnType(4, SciDAVis::ColumnMode::DateTime);
        t->setCommand(2, QStringLiteral("A+B"));
        t->setCommand(3, QStringLiteral("A*2"));
        t->setCommand(4, QStringLiteral("A+20000"));
        type225(t, 2, 2, QStringLiteral("-1"));
        type225(t, 2, 3, QStringLiteral("x"));
        type225(t, 2, 4, QStringLiteral("2024-05-06 00:00:00"));
        t->column(2)->setFormula(4, QStringLiteral("B*10"));
        t->recalculate(2, false);
        is225(t, 2, "7 7 -1 7 20 7; f 1 2 4 5 6", "225z: before");
        const QString date = t->column(4)->asStringColumn()->textAt(2);
        t->d_future_table->removeColumn(t->column(0)); // B C W D
        is225(t, 1, "- - -1 - 20 -; f 1 2 4 5 6", "225z: the entered number stays");
        check225(!t->column(1)->formulaError().isEmpty(), "225z: the failure is reported");
        is225(t, 2, "- - x - - -; f 1 2 4 5 6", "225z: the entered text stays");
        check225(t->column(3)->asStringColumn()->textAt(2) == date && t->column(3)->isInvalid(1),
                 "225z: the entered date stays");
        t->setCell(4, 0, 7);
        is225(t, 1, "- - -1 - 70 -; f 1 2 4 5 6",
              "225z: the other formula of the column is calculated");
        t->d_future_table->undoStack()->undo();
        t->d_future_table->undoStack()->undo();
        is225(t, 2, "7 7 -1 7 20 7; f 1 2 4 5 6", "225z: Undo");

        // the worksheet the formula reads is closed
        Table *src = table225(app, "FailSrc", { "X" }, { 1, 2, 3, 4 });
        Table *u = table225(app, "FailDst", { "P", "Q" }, { 1, 2, 3, 4 });
        u->setCommand(1, QStringLiteral("tablecol(\"%1\",\"X\")*P").arg(src->name()));
        type225(u, 3, 1, QStringLiteral("77"));
        app.closeWindow(src);
        u->setCell(0, 0, 5);
        is225(u, 1, "- - - 77; f 1 2 3", "225z: closed worksheet");

        // Fill Down of a formula that works, in a column with one that does not
        Table *f = table225(app, "FailFill", { "A", "C" }, { 1, 2, 3, 4 });
        f->column(1)->setFormula(0, QStringLiteral("col(\"Gone\")"));
        f->column(1)->setFormula(1, QStringLiteral("A*2"));
        f->deselectAll();
        for (int r = 1; r < 4; ++r)
            f->setCellSelected(r, 1, true);
        f->fillSelectionDown();
        is225(f, 1, "- 4 6 8; f 1 2 3 4", "225z: Fill Down of a working formula");
        app.saved = true;
    }

    // 225aa: a value entered into a running sum goes on into the rows below and the other columns
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        const auto make = [&]() {
            Table *t = table225(app, "Run", { "A", "Sum", "E" }, { 1, 2, 3, 4, 5 });
            t->setCommand(1, QStringLiteral("if(i==1, col(\"A\"), cell(\"Sum\", i-1) + col(\"A\"))"));
            t->setCommand(2, QStringLiteral("Sum*10"));
            is225(t, 1, "1 3 6 10 15; f 1 2 3 4 5", "225aa: running sum");
            t->deselectAll();
            return t;
        };
        const auto after = [](Table *t, const char *sum, const char *e, const char *what) {
            is225(t, 1, sum, what);
            is225(t, 2, e, what);
        };
        Table *t = make();
        type225(t, 1, 1, QStringLiteral("100"));
        after(t, "1 100 103 107 112; f 1 3 4 5", "10 1000 1030 1070 1120; f 1 2 3 4 5", "225aa: typed");
        t->d_future_table->undoStack()->undo();
        after(t, "1 3 6 10 15; f 1 2 3 4 5", "10 30 60 100 150; f 1 2 3 4 5", "225aa: Undo");
        t->d_future_table->undoStack()->redo();
        after(t, "1 100 103 107 112; f 1 3 4 5", "10 1000 1030 1070 1120; f 1 2 3 4 5", "225aa: Redo");

        t = make();
        t->goToCell(1, 1);
        t->pasteText(QStringLiteral("100\n200"));
        after(t, "1 100 200 204 209; f 1 4 5", "10 1000 2000 2040 2090; f 1 2 3 4 5", "225aa: pasted");

        t = make();
        for (int r : { 1, 3 })
            t->setCellSelected(r, 1, true);
        t->pasteText(QStringLiteral("100"));
        after(t, "1 100 103 100 105; f 1 3 5", "10 1000 1030 1000 1050; f 1 2 3 4 5",
              "225aa: pasted into the selection");

        // two columns at once: the rows below read both
        t = make();
        t->goToCell(1, 0);
        t->pasteText(QStringLiteral("20\t100"));
        after(t, "1 100 103 107 112; f 1 3 4 5", "10 1000 1030 1070 1120; f 1 2 3 4 5",
              "225aa: pasted over two columns");

        t = make();
        check225(t->replaceAllCells(QStringLiteral("3"), QStringLiteral("50"), true, true, false) == 2,
                 "225aa: replaced cells");
        after(t, "1 50 100 104 109; f 1 3 4 5", "10 500 1000 1040 1090; f 1 2 3 4 5",
              "225aa: replaced");

        // an empty cell ends the sum
        for (int k = 0; k < 3; ++k) {
            t = make();
            t->setCellSelected(1, 1, true);
            if (k == 0)
                t->clearSelection();
            else if (k == 1)
                t->d_future_table->clearSelectedCells();
            else
                t->clearCell(1, 1);
            after(t, "1 - - - -; f 1 3 4 5", "10 - - - -; f 1 2 3 4 5", "225aa: cleared");
        }

        t = make();
        t->setCellSelected(1, 1, true);
        t->setCellSelected(2, 1, true);
        t->d_future_table->fillSelectedCellsWithRowNumbers();
        after(t, "1 2 3 7 12; f 1 4 5", "10 20 30 70 120; f 1 2 3 4 5", "225aa: row numbers");

        t = make();
        t->setCellSelected(1, 1, true);
        t->setCellSelected(2, 1, true);
        t->d_future_table->fillSelectedCellsWithRandomNumbers();
        check225(t->cell(1, 1) < 1 && t->cell(2, 1) < 1 && t->column(1)->formula(2).isEmpty()
                         && std::abs(t->cell(4, 1) - t->cell(2, 1) - 9) < 1e-12,
                 "225aa: random numbers");

        t = make();
        type225(t, 4, 1, QString());
        t->d_future_table->normalizeColumns({ t->column(1) });
        after(t, "0.1 0.3 0.6 1 -; f ", "1 3 6 10 -; f 1 2 3 4 5", "225aa: normalized");

        // from Python
        PythonAutomationServer *srv = app.pythonAutomationServer();
        t = make();
        srv->handleRpcRequest(QJsonObject{ { "jsonrpc", "2.0" }, { "id", 22700 },
                                           { "method", "table.set_cell" },
                                           { "params", QJsonObject{ { "table", t->name() }, { "row", 1 },
                                                                    { "col", "Sum" }, { "value", 100 } } } });
        after(t, "1 100 103 107 112; f 1 3 4 5", "10 1000 1030 1070 1120; f 1 2 3 4 5", "225aa: set_cell");
        app.saved = true;
    }

    // 225ab: cells cut at the end of a formula column stay empty
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *t = table225(app, "Cut", { "A", "C", "W" }, { 1, 2, 3, 4, 5 });
        t->setColumnType(2, SciDAVis::ColumnMode::Text);
        t->setCommand(1, QStringLiteral("A*2"));
        t->setCommand(2, QStringLiteral("A*3"));
        t->deselectAll();
        for (int c : { 0, 1, 2 }) {
            t->setCellSelected(3, c, true);
            t->setCellSelected(4, c, true);
        }
        t->d_future_table->clearSelectedCells();
        t->setCell(0, 0, 7);
        t->setCell(4, 0, 9);
        is225(t, 1, "14 4 6 - -; f 1 2 3", "225ab: cut numbers");
        is225(t, 2, "21 6 9 - -; f 1 2 3", "225ab: cut texts");
        app.saved = true;
    }

    // 225ac: a value written from a graph or a tool replaces the formula of its cell, too
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        const auto make = [&](const char *name, Graph **g) {
            Table *t = table225(app, name, { "A", "Y" }, { 1, 2, 3, 4 });
            t->setColPlotDesignation(0, SciDAVis::X);
            t->setColPlotDesignation(1, SciDAVis::Y);
            t->setCommand(1, QStringLiteral("A*10"));
            MultiLayer *ml = app.multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols);
            *g = ml ? ml->activeGraph() : nullptr;
            check225(*g && (*g)->curve(0), "225ac: graph");
            return t;
        };
        const auto recalc = [](Table *t) {
            t->setCell(3, 0, 5);
            t->recalculate(1, false);
        };
        Graph *g = nullptr;
        Table *t = make("PickMove", &g);
        {
            DataPickerTool tool(g, &app, DataPickerTool::Move);
            tool.selectPoint(g->curve(0), 1);
            check225(tool.movePointTo(2.0, 33.0), "225ac: point moved");
        }
        recalc(t);
        is225(t, 1, "10 33 30 50; f 1 3 4", "225ac: the moved point stays");

        t = make("PickRemove", &g);
        {
            struct RemoveTool : DataPickerTool
            {
                using DataPickerTool::DataPickerTool;
                using DataPickerTool::removePoint;
            } tool(g, &app, DataPickerTool::Remove);
            tool.selectPoint(g->curve(0), 1);
            tool.removePoint();
        }
        recalc(t);
        is225(t, 1, "10 - 30 50; f 1 3 4", "225ac: the removed point stays away");

        t = make("Shift", &g);
        {
            TranslateCurveTool tool(g, &app, TranslateCurveTool::Vertical);
            check225(tool.translateCurve(g->curve(0), 1.0), "225ac: curve moved");
        }
        recalc(t);
        is225(t, 1, "11 21 31 41; f ", "225ac: the moved curve stays");

        t = make("Line", &g);
        check225(CurveMathTools::subtractStraightLine(&app, g, g->curve(0)->title().text(), QPointF(0, 5),
                                                      QPointF(1, 5), true)
                         != nullptr,
                 "225ac: line subtracted");
        recalc(t);
        is225(t, 1, "5 15 25 35; f ", "225ac: the subtracted line stays");
        app.saved = true;
    }

    // 225ad: a sort takes an entered value and a formula of a single cell along with its row
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *t = table225(app, "Sort", { "A", "C", "D" }, { 3, 1, 4, 2 });
        t->setCommand(1, QStringLiteral("A*2"));
        t->setCommand(2, QStringLiteral("A*3"));
        type225(t, 0, 1, QStringLiteral("100"));
        t->column(1)->setFormula(1, QStringLiteral("A*7"));
        t->recalculate(1, false);
        is225(t, 1, "100 7 8 4; f 2 3 4", "225ad: before");
        t->d_future_table->sortColumns(t->column(0), { t->column(0), t->column(1), t->column(2) }, true);
        is225(t, 0, "1 2 3 4; f ", "225ad: sorted");
        is225(t, 1, "7 4 100 8; f 1 2 4", "225ad: the entered value stays in its row");
        is225(t, 2, "3 6 9 12; f 1 2 3 4", "225ad: plain formula");
        t->setCell(0, 0, 10);
        is225(t, 1, "70 4 100 8; f 1 2 4", "225ad: the formula of a single cell stays in its row");
        t->d_future_table->undoStack()->undo();
        t->d_future_table->undoStack()->undo();
        is225(t, 1, "100 7 8 4; f 2 3 4", "225ad: Undo");
        app.saved = true;
    }

    // 225ae: Undo of an edit in a column that reads its own rows gives the replaced value back
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        PythonAutomationServer *srv = app.pythonAutomationServer();
        const QString sum = QStringLiteral("if(i==1, col(\"A\"), cell(\"Sum\", i-1) + col(\"A\"))");
        // Sum: row 2 entered (100), row 4 empty
        const auto make = [&]() {
            Table *t = table225(app, "Undo", { "A", "Sum", "E" }, { 1, 2, 3, 4, 5 });
            t->setCommand(1, sum);
            t->setCommand(2, QStringLiteral("Sum*10"));
            type225(t, 1, 1, QStringLiteral("100"));
            t->deselectAll();
            return t;
        };
        const auto select = [](Table *t, std::initializer_list<int> rows) {
            for (int r : rows)
                t->setCellSelected(r, 1, true);
        };
        struct Step
        {
            const char *what;
            std::function<void(Table *)> edit;
        };
        const Step steps[] = {
            { "Delete", [&](Table *t) { select(t, { 1 }); t->clearSelection(); } },
            { "Delete of two cells", [&](Table *t) { select(t, { 1, 2 }); t->clearSelection(); } },
            { "clear cells", [&](Table *t) { select(t, { 1, 3 }); t->d_future_table->clearSelectedCells(); } },
            { "clear a cell", [&](Table *t) { t->clearCell(1, 1); } },
            { "Cut", [&](Table *t) { select(t, { 1 }); t->cutSelection(); } },
            { "typed", [&](Table *t) { type225(t, 1, 1, QStringLiteral("7")); } },
            { "typed text", [&](Table *t) { type225(t, 1, 1, QStringLiteral("bad")); } },
            { "typed below", [&](Table *t) { type225(t, 2, 1, QStringLiteral("7")); } },
            { "pasted", [&](Table *t) { t->goToCell(1, 1); t->pasteText(QStringLiteral("7\n8")); } },
            { "row removed", [&](Table *t) { t->d_future_table->removeRows(1, 1); } },
            { "set_cell(None)", [&](Table *t) {
                  srv->handleRpcRequest(QJsonObject{
                          { "jsonrpc", "2.0" }, { "id", 22801 }, { "method", "table.set_cell" },
                          { "params", QJsonObject{ { "table", t->name() }, { "row", 1 }, { "col", "Sum" },
                                                   { "value", QJsonValue() } } } });
              } },
        };
        for (const Step &s : steps) {
            Table *t = make();
            QUndoStack *us = t->d_future_table->undoStack();
            us->clear(); // (its length is limited)
            const auto all = [&]() {
                return QStringList{ cells225(t, 0), cells225(t, 1), cells225(t, 2) };
            };
            const QStringList before = all();
            const int index = us->index();
            s.edit(t);
            const QStringList edited = all();
            const int steps225 = us->index() - index;
            check225(edited != before && steps225 > 0, "225ae: the edit");
            for (int round = 0; round < 2; ++round) {
                for (int k = 0; k < steps225; ++k)
                    us->undo();
                if (all() != before)
                    std::cerr << "  [225ae] " << s.what << ": " << all().join(" | ").toStdString()
                              << "\n   want " << before.join(" | ").toStdString() << std::endl;
                check225(all() == before, "225ae: Undo gives the replaced values back");
                for (int k = 0; k < steps225; ++k)
                    us->redo();
                if (all() != edited)
                    std::cerr << "  [225ae] Redo " << s.what << ": " << all().join(" | ").toStdString()
                              << "\n   want " << edited.join(" | ").toStdString() << std::endl;
                check225(all() == edited, "225ae: Redo");
            }
        }
        app.saved = true;
    }

    // 225af: '#' rows of pasted text are rows ("#N/A", "#1"), comments are not
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        const auto paste = [&](const char *text, int row, int col, const char *want,
                               const char *what) {
            Table *t = table225(app, "Hash", { "X", "B", "C" }, { 1, 2, 3, 4, 5, 6 });
            t->goToCell(row, col);
            t->pasteText(QString::fromUtf8(text));
            QStringList got;
            for (int c = 0; c < t->numCols(); ++c)
                got << cells225(t, c).section(QLatin1String("; f"), 0, 0);
            for (int c = 0; c < t->numCols(); ++c) {
                if (!t->column(c)->longName().isEmpty())
                    got << QLatin1Char('[') + t->column(c)->longName() + QLatin1Char(']');
            }
            const QString have = got.join(QStringLiteral(" | "));
            if (have != QString::fromUtf8(want))
                std::cerr << "  [225af] " << what << ": " << have.toStdString() << std::endl;
            check225(have == QString::fromUtf8(want), what);
        };
        paste("#N/A\r\n#N/A\r\n1.5\r\n2.5\r\n", 1, 1, "1 2 3 4 5 6 | - - - 1.5 2.5 | ",
              "225af: a column from Excel that starts with #N/A");
        paste("#N/A\t10\n#N/A\t20\n1.5\t30\n2.5\t40\n", 0, 1,
              "1 2 3 4 5 6 | - - 1.5 2.5 | 10 20 30 40", "225af: two columns");
        paste("#1\t10\n#2\t20\nref\t30\n", 0, 1, "1 2 3 4 5 6 | #1 #2 ref | 10 20 30",
              "225af: labels");
        paste("#A1\t10\n#A2\t20\nref\t30\n", 0, 1, "1 2 3 4 5 6 | #A1 #A2 ref | 10 20 30",
              "225af: labels with a letter");
        paste("#1 10\n#2 20\nref 30\n", 0, 1, "1 2 3 4 5 6 | #1 #2 ref | 10 20 30",
              "225af: labels, split at blanks");
        paste("#1\n#2\ncontrol\n", 0, 1, "1 2 3 4 5 6 | #1 #2 control | ",
              "225af: one column of labels");
        // comments, as before
        paste("# note\n10\t20\n30\t40\n", 0, 1, "1 2 3 4 5 6 | 10 30 | 20 40 | [note]",
              "225af: a comment line");
        paste("# made by X\n# x\ty\n1\t2\n3\t4\n", 0, 1,
              "1 2 3 4 5 6 | 1 3 | 2 4 | [x] | [y]", "225af: names in a comment");
        paste("#Temp\t300\nx\ty\n1\t2\n3\t4\n", 0, 1,
              "1 2 3 4 5 6 | 1 3 | 2 4 | [x] | [y]", "225af: a setting above the names");
        paste("#2theta\tI\n1\t2\n3\t4\n", 0, 1, "1 2 3 4 5 6 | 1 3 | 2 4 | [2theta] | [I]",
              "225af: names that start with a digit");
        // empty cells at the end of a column are pasted, the last line break is none
        const auto over = [&](const char *text, const char *want, const char *what) {
            Table *t = table225(app, "Tail", { "B" }, { 91, 92, 93, 94, 95 });
            t->goToCell(0, 0);
            t->pasteText(QString::fromUtf8(text));
            is225(t, 0, want, what);
        };
        over("1\r\n2\r\n\r\n\r\n", "1 2 - - 95; f ", "225af: empty cells at the end");
        over("\r\n\r\n", "- - 93 94 95; f ", "225af: only empty cells");
        over("1\n2\n", "1 2 93 94 95; f ", "225af: the last line break");
        app.saved = true;
    }

    // 225ag: cells copied in ToriGraph come back as they were
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        const auto copy = [](Table *t, bool headers) {
            for (int k = 0; k < 20; ++k) {
                setClipboardTextVerified(QStringLiteral("__225__"));
                if (headers)
                    t->d_future_table->copySelectionWithHeaders();
                else
                    t->copySelection();
                QCoreApplication::processEvents();
                if (QApplication::clipboard()->text() != QLatin1String("__225__"))
                    return;
                QThread::msleep(100);
            }
        };
        const auto text = [&](const QStringList &values) {
            Table *t = table225(app, "Src", { "T" }, QVector<double>(values.size(), 0.0));
            t->setColumnType(0, SciDAVis::ColumnMode::Text);
            for (int r = 0; r < values.size(); ++r)
                t->setText(r, 0, values.at(r));
            return t;
        };
        const auto cells = [](Table *t, int c) {
            QStringList out;
            for (int r = 0; r < t->numRows(); ++r)
                out << t->text(r, c);
            return out;
        };
        const QList<QStringList> columns{
            { "Sample 1", "Sample 2", "Sample 3" }, { "Al, annealed", "Cu, rolled", "Fe, cast" },
            { "a;b", "c;d", "" },                   { "heat 1 h", "heat 2 h", "" },
            { "Al 7075-T6", "Al 6061-T6", "Cu 99.9" }, { "001", "002", "010" },
            { "#1", "# x", "control" },             { "  lead", "trail ", "a\"b" },
            { "", "x", "" },                        { "Al", "5", "6" },
        };
        for (const QStringList &values : columns) {
            Table *src = text(values);
            src->setCellsSelected(0, 0, 2, 0, true);
            copy(src, false);
            for (int kind = 0; kind < 3; ++kind) { // empty, number and text column
                Table *t = table225(app, "Dst", { "A", "B", "C" }, { 1, 2, 3 });
                for (int r = 0; r < 3; ++r)
                    t->setCell(r, 2, 91 + r);
                if (kind == 2)
                    t->setColumnType(1, SciDAVis::ColumnMode::Text);
                const int col = kind == 1 ? 0 : 1;
                t->goToCell(0, col);
                t->pasteSelection();
                const bool ok = cells(t, col) == values && t->numRows() == 3 && t->numCols() == 3
                        && t->column(col)->columnMode() == SciDAVis::ColumnMode::Text
                        && t->column(col)->longName().isEmpty();
                if (!ok)
                    std::cerr << "  [225ag] " << values.join('|').toStdString() << " -> "
                              << cells(t, col).join('|').toStdString() << " kind " << kind << std::endl;
                check225(ok, "225ag: a text column");
                is225(t, 2, "91 92 93; f ", "225ag: the column beside it");
                t->d_future_table->undoStack()->undo();
                check225(t->column(col)->columnMode()
                                 == (kind == 2 ? SciDAVis::ColumnMode::Text : SciDAVis::ColumnMode::Numeric),
                         "225ag: Undo");
            }
        }
        // numbers with all their digits, empty cells at the end, transposed
        const double third = 0.1 + 0.2, big = 1.0 / 3.0 * 1e10;
        Table *n = table225(app, "Num", { "A" }, { third, 100000, big, 0, 0 });
        n->clearCell(3, 0);
        n->clearCell(4, 0);
        n->setCellsSelected(0, 0, 4, 0, true);
        copy(n, false);
        check225(QApplication::clipboard()->text().startsWith(
                         QLocale().toString(third, 'g', 17) + QLatin1String("\n100000\n")),
                 "225ag: the digits of the text");
        Table *t = table225(app, "NumDst", { "A" }, { 91, 92, 93, 94, 95 });
        t->goToCell(0, 0);
        t->pasteSelection();
        check225(t->cell(0, 0) == third && t->cell(1, 0) == 100000 && t->cell(2, 0) == big
                         && t->column(0)->isInvalid(3) && t->column(0)->isInvalid(4),
                 "225ag: numbers and empty cells");
        t = table225(app, "NumRow", { "A", "B", "C", "D", "E", "F" }, { 91 });
        t->setCell(0, 4, 95);
        t->goToCell(0, 0);
        t->pasteSelection(true);
        check225(t->cell(0, 0) == third && t->cell(0, 2) == big && t->column(4)->isInvalid(0)
                         && t->numRows() == 1,
                 "225ag: transposed");
        t = table225(app, "NumRpc", { "A" }, { 91, 92, 93, 94, 95 });
        app.pythonAutomationServer()->handleRpcRequest(
                QJsonObject{ { "jsonrpc", "2.0" }, { "id", 22901 }, { "method", "table.paste_tsv" },
                             { "params", QJsonObject{ { "table", t->name() }, { "header", false } } } });
        check225(t->cell(0, 0) == third && t->cell(2, 0) == big && t->column(0)->isInvalid(3)
                         && t->column(0)->isInvalid(4),
                 "225ag: paste_tsv from the clipboard");
        Matrix *md = app.newMatrix(QStringLiteral("M225Dst"), 5, 1);
        for (int r = 0; r < 5; ++r)
            md->setCell(r, 0, 9);
        md->d_future_matrix->pasteIntoSelection();
        check225(md->cell(0, 0) == third && md->cell(2, 0) == big && std::isnan(md->cell(3, 0))
                         && std::isnan(md->cell(4, 0)),
                 "225ag: pasted into a matrix");
        // one column of a spreadsheet program: its commas and blanks are part of the cells
        for (int k = 0; k < 20; ++k) {
            auto *mime = new QMimeData;
            mime->setText(QStringLiteral("Al, 1 h\r\nCu, 2 h\r\n"));
            mime->setData(QStringLiteral("application/x-qt-windows-mime;value=\"XML Spreadsheet\""), "<x/>");
            QApplication::clipboard()->setMimeData(mime);
            QCoreApplication::processEvents();
            if (QApplication::clipboard()->text().startsWith(QLatin1String("Al, 1 h")))
                break;
            QThread::msleep(100);
        }
        t = table225(app, "Excel", { "A", "B" }, { 1, 2 });
        t->setCell(0, 1, 91);
        t->setCell(1, 1, 92);
        t->goToCell(0, 0);
        t->pasteSelection();
        check225(t->text(0, 0) == QLatin1String("Al, 1 h") && t->text(1, 0) == QLatin1String("Cu, 2 h")
                         && t->cell(0, 1) == 91 && t->numCols() == 2,
                 "225ag: a text column of a spreadsheet program");
        // Copy with Headers
        Table *h = table225(app, "Head", { "A", "W" }, { 5, 6 });
        h->setColLongName(0, QStringLiteral("Time, total"));
        h->setColUnits(0, QStringLiteral("s"));
        h->setColumnType(1, SciDAVis::ColumnMode::Text);
        h->setText(0, 1, QStringLiteral("a 1"));
        h->setText(1, 1, QStringLiteral("b 2"));
        h->setCellsSelected(0, 0, 1, 1, true);
        copy(h, true);
        t = table225(app, "HeadDst", { "A", "B" }, { 1, 2 });
        t->goToCell(0, 0);
        t->pasteSelection();
        check225(t->column(0)->longName() == QLatin1String("Time, total")
                         && t->column(0)->units() == QLatin1String("s") && t->numRows() == 2
                         && t->cell(0, 0) == 5 && t->text(1, 1) == QLatin1String("b 2"),
                 "225ag: Copy with Headers");
        // one number into several selected cells
        n->deselectAll();
        n->setCellsSelected(0, 0, 0, 0, true);
        copy(n, false);
        t = table225(app, "Fill", { "A" }, { 1, 2, 3 });
        t->setCellsSelected(0, 0, 2, 0, true);
        t->pasteSelection();
        check225(t->cell(2, 0) == third, "225ag: one number into three cells");
        // matrix
        Matrix *m = app.newMatrix(QStringLiteral("M225"), 3, 1);
        m->setCell(0, 0, third);
        m->setCell(1, 0, 2);
        m->setCell(2, 0, 3);
        setClipboardTextVerified(QStringLiteral("__225__"));
        m->d_future_matrix->selectAll();
        m->d_future_matrix->copySelection();
        QCoreApplication::processEvents();
        check225(QApplication::clipboard()->text().startsWith(QLocale().toString(third, 'g', 17)),
                 "225ag: the digits of a matrix cell");
        app.saved = true;
    }

    // 225ah: an image copied after a layer or a text of a graph is what is pasted; a copied layer
    // follows the names of its columns
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        Table *t = table225(app, "LayerSrc", { "X", "Y" }, { 1, 2, 3 });
        for (int r = 0; r < 3; ++r)
            t->setCell(r, 1, r + 1);
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        MultiLayer *src = app.multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols);
        MultiLayer *dst = app.multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols);
        const auto images = [&]() { return dst->activeGraph()->imageMarkerKeys().size(); };
        const auto copyImage = []() {
            QImage img(12, 9, QImage::Format_RGB32);
            img.fill(Qt::magenta);
            for (int k = 0; k < 20; ++k) {
                QApplication::clipboard()->setImage(img);
                QCoreApplication::processEvents();
                if (QApplication::clipboard()->image().size() == img.size())
                    return true;
                QThread::msleep(100);
            }
            return false;
        };
        const auto activate = [&](MyWidget *w) {
            app.d_workspace.setActiveSubWindow(w);
            QCoreApplication::processEvents();
        };
        app.show();
        activate(src);
        app.copyActiveLayer();
        activate(dst);
        app.pasteSelection();
        check225(dst->layers() == 2, "225ah: the copied layer");
        t->setColName(1, QStringLiteral("Renamed"));
        app.pasteSelection();
        check225(dst->layers() == 3
                         && dst->activeGraph()->curve(0)->title().text().endsWith(QLatin1String("Renamed")),
                 "225ah: the copied layer follows a renamed column");
        t->setName(QStringLiteral("LayerNew"));
        app.updateTableNames(QStringLiteral("LayerSrc"), t->name());
        app.pasteSelection();
        check225(dst->layers() == 4
                         && dst->activeGraph()->curve(0)->title().text() == t->colName(1),
                 "225ah: the copied layer follows a renamed table");
        const int before = images();
        check225(copyImage(), "225ah: image on the clipboard");
        app.pasteSelection();
        check225(dst->layers() == 4 && images() == before + 1, "225ah: the newer image is pasted");
        setClipboardTextVerified(QStringLiteral("text"));
        app.pasteSelection();
        check225(dst->layers() == 5, "225ah: a copied text does not replace the copied layer");
        activate(src);
        app.copyActiveLayer();
        activate(dst);
        app.pasteSelection();
        check225(dst->layers() == 6, "225ah: a layer copied after the image");
        // the layer has the same size on the page when that page is shown at another zoom
        activate(src);
        src->setPageZoom(1.0);
        app.copyActiveLayer();
        const QSize copied = src->activeGraph()->size();
        activate(dst);
        dst->setPageZoom(2.0);
        app.pasteSelection();
        const QSize pasted = dst->activeGraph()->size();
        check225(dst->layers() == 7 && qAbs(pasted.width() - 2 * copied.width()) <= 2
                         && qAbs(pasted.height() - 2 * copied.height()) <= 2,
                 qPrintable(QStringLiteral("225ah: a layer of %1 x %2 px at 100 % has %3 x %4 px at 200 %")
                         .arg(copied.width()).arg(copied.height()).arg(pasted.width())
                         .arg(pasted.height())));
        // a text of the graph
        Graph *g = dst->activeGraph();
        g->setSelectedMarker(g->textMarkerKeys().value(0), false);
        app.copyMarker();
        const int texts = g->textMarkerKeys().size();
        app.pasteSelection();
        check225(g->textMarkerKeys().size() == texts + 1, "225ah: the copied text");
        const int imagesBefore = images();
        check225(copyImage(), "225ah: image on the clipboard");
        app.pasteSelection();
        check225(g->textMarkerKeys().size() == texts + 1 && images() == imagesBefore + 1,
                 "225ah: the image copied after the text");
        app.saved = true;
    }

    // 225ai: rows are removed or inserted while a live statistics sheet follows the columns: all
    // columns keep the length of the worksheet, the project opens again, Undo gives the rows back
    {
        QTemporaryDir dir;
        const char *formulas[] = { "A/B", "col(\"A\")/col(\"B\")", "col(j-1)/2",
                                   "A/tablecol(\"Rows225-ColStats\",\"Mean\")" };
        enum { Remove, Shorten, Selected, Insert, Edit };
        int file = 0;
        for (const char *formula : formulas) {
            for (int op : { Remove, Shorten, Selected, Insert, Edit }) {
                ApplicationWindow app;
                app.setHeadlessMode(true);
                app.applyUserSettings();
                Table *t = table225(app, "Rows225", { "A", "B", "C", "D" }, { 1, 2, 3, 4, 5 });
                for (int r = 0; r < 5; ++r) {
                    t->setCell(r, 1, 2 * (r + 1));
                    t->setCell(r, 3, 10 * (r + 1));
                }
                // (statistics of C, too, unless its formula reads them)
                QList<int> targets{ 0, 1, 3 };
                if (!QByteArray(formula).contains("tablecol"))
                    targets << 2;
                TableStatistics *st =
                        app.newTableStatistics(t, TableStatistics::StatColumn, targets);
                st->setName(QStringLiteral("Rows225-ColStats"));
                st->setColName(2, QStringLiteral("Mean"));
                setFormula225(t, 2, QString::fromLatin1(formula));
                t->d_future_table->undoStack()->clear();
                const auto state = [&]() {
                    QStringList out;
                    for (int c = 0; c < t->numCols(); ++c) {
                        for (int r = 0; r < t->column(c)->rowCount(); ++r)
                            out << t->text(r, c) + t->column(c)->formula(r);
                        out << QStringLiteral("|");
                    }
                    return out.join(QLatin1Char(' ')) + QString::number(t->numRows());
                };
                const QString before = state();
                if (op == Remove) {
                    t->d_future_table->removeRows(1, 3);
                } else if (op == Shorten) {
                    t->d_future_table->setRowCount(2);
                } else if (op == Insert) {
                    t->d_future_table->insertRows(1, 2);
                } else if (op == Edit) {
                    t->setCell(0, 0, 100);
                } else {
                    t->deselectAll();
                    t->setCellsSelected(1, 0, 3, 3);
                    t->d_future_table->removeSelectedRows();
                }
                const QString what =
                        QStringLiteral("225ai: %1, step %2: ").arg(QLatin1String(formula)).arg(op);
                bool same = t->numRows() == (op == Insert ? 7 : op == Edit ? 5 : 2);
                for (int c = 0; c < t->numCols(); ++c)
                    same = same && t->column(c)->rowCount() == t->numRows();
                check225(same, qPrintable(what + QStringLiteral("rows of the columns")));
                const QString name = dir.filePath(QStringLiteral("rows%1.sciprj").arg(++file));
                check225(app.saveFolder(app.projectFolder(), name), "225ai: save");
                ApplicationWindow *again = app.open(name);
                check225(again && again != &app && again->table(QStringLiteral("Rows225")),
                         qPrintable(what + QStringLiteral("the saved project opens")));
                if (again && again != &app) {
                    again->saved = true;
                    delete again;
                }
                app.activateSubWindow(t);
                const QString after = state();
                app.undo();
                if (state() != before)
                    std::cerr << "  [225ai] before " << before.toStdString() << "\n  Undo gives "
                              << state().toStdString() << std::endl;
                check225(state() == before, qPrintable(what + QStringLiteral("Undo")));
                app.redo();
                check225(state() == after, qPrintable(what + QStringLiteral("Redo")));
                app.saved = true;
            }
        }
    }

    // 225aj: Fill Down, Replace and closing the editor keep the parts of a date that the display
    // format does not show
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        const QDateTime first(QDate(2024, 3, 5), QTime(10, 20, 30, 456));
        const QDateTime second(QDate(2022, 1, 31), QTime(22, 2, 3));
        const auto shown = [](Table *t) {
            QStringList out;
            for (int r = 0; r < t->numRows(); ++r)
                out << (t->column(0)->isInvalid(r)
                                ? QStringLiteral("-")
                                : t->column(0)->dateTimeAt(r).toString(
                                        QStringLiteral("yyyy-MM-dd hh:mm:ss.zzz")));
            return out.join(QLatin1String(" | "));
        };
        const auto make = [&](SciDAVis::ColumnMode mode, const char *format, bool alsoInput) {
            Table *t = app.newTable(QStringLiteral("Dates225"), 3, 1);
            t->setColumnType(0, SciDAVis::ColumnMode::DateTime);
            t->column(0)->setDateTimeAt(0, first);
            t->column(0)->setDateTimeAt(1, second);
            if (mode != SciDAVis::ColumnMode::DateTime)
                t->setColumnType(0, mode);
            if (format) {
                static_cast<DateTime2StringFilter *>(t->column(0)->outputFilter())
                        ->setFormat(QString::fromLatin1(format));
                if (alsoInput)
                    static_cast<String2DateTimeFilter *>(t->column(0)->inputFilter())
                            ->setFormat(QString::fromLatin1(format));
            }
            return t;
        };
        const auto expect = [&](Table *t, const QString &want, const QString &what) {
            const QString got = shown(t);
            if (got != want)
                std::cerr << "  [225aj] " << what.toStdString() << ": " << got.toStdString()
                          << " want " << want.toStdString() << std::endl;
            check225(got == want, qPrintable(QStringLiteral("225aj: ") + what));
        };
        const QString one = QStringLiteral("2024-03-05 10:20:30.456");
        const QString two = QStringLiteral("2022-01-31 22:02:03.000");
        struct
        {
            SciDAVis::ColumnMode mode;
            const char *format;
        } const columns[] = {
            { SciDAVis::ColumnMode::DateTime, nullptr },
            { SciDAVis::ColumnMode::DateTime, "yyyy-MM-dd" },
            { SciDAVis::ColumnMode::DateTime, "hh:mm" },
            { SciDAVis::ColumnMode::DateTime, "dd.MM." },
            { SciDAVis::ColumnMode::DateTime, "dd MMM yyyy" },
            { SciDAVis::ColumnMode::DateTime, "MM/dd/yyyy" },
            { SciDAVis::ColumnMode::Month, nullptr },
            { SciDAVis::ColumnMode::Day, nullptr },
        };
        for (const auto &k : columns) {
            for (bool alsoInput : { false, true }) {
                if (alsoInput && (!k.format || k.mode != SciDAVis::ColumnMode::DateTime))
                    continue;
                const QString what = QStringLiteral("%1 %2 %3")
                                             .arg(int(k.mode))
                                             .arg(QLatin1String(k.format ? k.format : "-"))
                                             .arg(alsoInput);
                Table *t = make(k.mode, k.format, alsoInput);
                t->deselectAll();
                t->setCellsSelected(0, 0, 2, 0);
                t->fillSelectionDown();
                expect(t, QStringList({ one, one, one }).join(QLatin1String(" | ")),
                       QStringLiteral("fill ") + what);
                app.activateSubWindow(t);
                app.undo();
                expect(t, one + QLatin1String(" | ") + two + QLatin1String(" | -"),
                       QStringLiteral("fill, Undo ") + what);
                // the editor closed without a change
                auto model = std::make_unique<TableModel>(t->d_future_table);
                const int steps = t->d_future_table->undoStack()->count();
                for (int r = 0; r < 3; ++r)
                    model->setData(model->index(r, 0), model->data(model->index(r, 0), Qt::EditRole),
                                   Qt::EditRole);
                expect(t, one + QLatin1String(" | ") + two + QLatin1String(" | -"),
                       QStringLiteral("editor ") + what);
                check225(t->d_future_table->undoStack()->count() == steps,
                         "225aj: closing the editor is no Undo step");
            }
        }
        // an empty date fills empty cells
        Table *t = make(SciDAVis::ColumnMode::DateTime, "hh:mm", true);
        t->column(0)->setInvalid(0, true);
        t->deselectAll();
        t->setCellsSelected(0, 0, 1, 0);
        t->fillSelectionDown();
        expect(t, QStringLiteral("- | - | -"), QStringLiteral("fill an empty date"));

        struct
        {
            SciDAVis::ColumnMode mode;
            const char *format, *what, *with;
            bool whole;
            int count;
            const char *want0, *want1;
        } const replacements[] = {
            { SciDAVis::ColumnMode::DateTime, "hh:mm", "20", "21", false, 1,
              "2024-03-05 10:21:30.456", nullptr },
            { SciDAVis::ColumnMode::DateTime, "h:mm", "10:2", "11:2", false, 1,
              "2024-03-05 11:20:30.456", nullptr },
            { SciDAVis::ColumnMode::DateTime, "yyyy-MM-dd", "2022", "2025", false, 1, nullptr,
              "2025-01-31 22:02:03.000" },
            { SciDAVis::ColumnMode::DateTime, "yy/MM/dd", "24/", "26/", false, 1,
              "2026-03-05 10:20:30.456", nullptr },
            { SciDAVis::ColumnMode::DateTime, "MM/dd/yyyy", "03/", "04/", false, 1,
              "2024-04-05 10:20:30.456", nullptr },
            // 31 January -> February: its last day
            { SciDAVis::ColumnMode::DateTime, "yyyy-MM", "-01", "-02", false, 1, nullptr,
              "2022-02-28 22:02:03.000" },
            // a complete date typed as the replacement is taken as it is
            { SciDAVis::ColumnMode::DateTime, "hh:mm", "10:20", "2025-06-07 08:09:10", true, 1,
              "2025-06-07 08:09:10.000", nullptr },
            // no date at all: the cell is left alone
            { SciDAVis::ColumnMode::DateTime, "yyyy-MM-dd", "2024", "abcd", false, 0, nullptr,
              nullptr },
            { SciDAVis::ColumnMode::Month, "M", "3", "4", true, 1, "2024-04-05 10:20:30.456",
              nullptr },
            { SciDAVis::ColumnMode::Month, "MMMM", nullptr, "4", true, 1,
              "2024-04-05 10:20:30.456", nullptr },
            // Tuesday, 5 March 2024 -> Friday of that week
            { SciDAVis::ColumnMode::Day, "dddd", nullptr, "5", true, 1, "2024-03-08 10:20:30.456",
              nullptr },
        };
        for (const auto &k : replacements) {
            for (bool single : { false, true }) {
                t = make(k.mode, k.format, k.mode == SciDAVis::ColumnMode::DateTime);
                const QString what = k.what ? QString::fromLatin1(k.what) : t->text(0, 0);
                const QString with = QString::fromLatin1(k.with);
                const QString label = QStringLiteral("replace %1 in %2 %3")
                                              .arg(what, QLatin1String(k.format))
                                              .arg(single);
                if (!single) {
                    const int n = t->replaceAllCells(what, with, true, k.whole, false);
                    check225(n == k.count, qPrintable(label + QStringLiteral(": count")));
                } else {
                    t->showFindReplaceDialog(true);
                    QDialog *dlg = nullptr;
                    for (QDialog *d : t->findChildren<QDialog *>()) {
                        if (d->findChildren<QLineEdit *>().size() == 2)
                            dlg = d;
                    }
                    check225(dlg != nullptr, "225aj: the Replace dialog");
                    if (!dlg)
                        continue;
                    const auto edits = dlg->findChildren<QLineEdit *>();
                    edits.at(0)->setText(what);
                    edits.at(1)->setText(with);
                    dlg->findChildren<QCheckBox *>().value(0)->setChecked(true);
                    dlg->findChildren<QCheckBox *>().value(1)->setChecked(k.whole);
                    t->deselectAll();
                    t->goToCell(k.want1 ? 1 : 0, 0);
                    for (QPushButton *b : dlg->findChildren<QPushButton *>()) {
                        if (b->text().remove(QLatin1Char('&')) == Table::tr("Replace"))
                            b->click();
                    }
                    delete dlg;
                }
                expect(t,
                       (k.want0 ? QString::fromLatin1(k.want0) : one) + QLatin1String(" | ")
                               + (k.want1 ? QString::fromLatin1(k.want1) : two)
                               + QLatin1String(" | -"),
                       label);
            }
        }
        app.saved = true;
    }

    // 225ak: Export to TeX: asks before it replaces a file, writes texts left in numeric columns,
    // and the whole table unless a range is selected
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        QTemporaryDir dir;
        Table *t = table225(app, "Tex225", { "X", "A" }, { 1, 2, 3 });
        for (int r = 0; r < 3; ++r)
            t->setCell(r, 1, r + 0.5);
        t->column(1)->setInvalid(0, true);
        future::Table::setMixedCellText(t->column(1), 0, QStringLiteral("n.d._1"));
        const auto read = [](const QString &path) {
            QFile f(path);
            return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
        };
        const auto rowsOf = [&]() {
            TeXTableSettings settings;
            const QString path = dir.filePath(QStringLiteral("rows.tex"));
            check225(t->d_future_table->export_to_TeX(path, settings), "225ak: export");
            QStringList rows;
            for (const QString &line : read(path).split(QLatin1Char('\n'))) {
                const int end = line.indexOf(QLatin1String("\\\\"));
                if (end > 0)
                    rows << line.left(end).simplified();
            }
            return rows;
        };
        const QStringList all{ QStringLiteral("1 & n.d.\\_1"), QStringLiteral("2 & 1.5"),
                               QStringLiteral("3 & 2.5") };
        const auto withoutLabels = [&]() {
            QStringList rows = rowsOf();
            while (rows.size() > 0 && rows.first() == QLatin1String("X & A"))
                rows.removeFirst();
            return rows;
        };
        t->deselectAll();
        check225(withoutLabels() == all, "225ak: the text of a numeric column");
        t->setCellSelected(1, 1, true);
        t->goToCell(1, 1);
        check225(withoutLabels() == all, "225ak: one current cell is no selection");
        t->deselectAll();
        t->setCellsSelected(1, 0, 2, 1);
        check225(withoutLabels() == all.mid(1), "225ak: the selected rows");
        t->deselectAll();

        // the dialog: name without a suffix, the file exists
        const QString path = dir.filePath(QStringLiteral("Tex225.tex"));
        for (bool overwrite : { false, true }) {
            QFile f(path);
            check225(f.open(QIODevice::WriteOnly) && f.write("PRECIOUS") > 0, "225ak: old file");
            f.close();
            int asked = 0;
            QTimer poll;
            QObject::connect(&poll, &QTimer::timeout, [&]() {
                QWidget *w = QApplication::activeModalWidget();
                if (auto *box = qobject_cast<QMessageBox *>(w)) {
                    ++asked;
                    box->button(overwrite ? QMessageBox::Yes : QMessageBox::No)->click();
                } else if (auto *dlg = qobject_cast<TeXTableExportDialog *>(w)) {
                    dlg->setDirectory(dir.path());
                    if (auto *name = dlg->findChild<QLineEdit *>(QStringLiteral("fileNameEdit")))
                        name->setText(QStringLiteral("Tex225"));
                    QMetaObject::invokeMethod(dlg, "accept");
                }
            });
            poll.start(50);
            t->d_future_table->showTeXTableExportDialog();
            poll.stop();
            check225(asked == 1, "225ak: asks before an existing file is replaced");
            check225((read(path) == QLatin1String("PRECIOUS")) == !overwrite,
                     "225ak: the answer decides");
        }
        app.saved = true;
    }

    // 225al: a date axis counts the clock times of the cells, also across the night the clocks
    // change; without daylight saving time the axis values are the UTC instants as before
    {
        const QByteArray zoneBefore = qgetenv("TZ");
        for (const char *zone : { "", "JST-9", "EST5EDT" }) {
            if (*zone) {
                _putenv_s("TZ", zone);
                _tzset();
            }
            const bool dst = QByteArray(zone) == "EST5EDT";
            if (dst) // stays 0 in a process that was started in a zone without it
                *__dstbias() = -3600;
            bool even = true, back = true, instant = true;
            for (const QDate &day : { QDate(2026, 3, 7), QDate(2026, 10, 31) }) {
                double before = 0.0;
                for (int k = 0; k <= 96; ++k) {
                    const QDateTime wall =
                            QDateTime(day, QTime(0, 0), Qt::UTC).addSecs(1800 * k);
                    const QDateTime cell = NumericDateTimeBaseFilter::localWallClock(wall);
                    const double x = NumericDateTimeBaseFilter::axisValue(cell);
                    even = even && (k == 0 || std::fabs((x - before) * 48.0 - 1.0) < 1e-6);
                    before = x;
                    const QDateTime again = NumericDateTimeBaseFilter::axisDateTime(x);
                    back = back && again.date() == wall.date() && again.time() == wall.time();
                    instant = instant && x == cell.toMSecsSinceEpoch() / 86400000.0 + 2440587.5;
                }
            }
            const QByteArray label = QByteArray("225al: zone ") + (*zone ? zone : "of the PC");
            check225(even, (label + ": even steps").constData());
            check225(back, (label + ": the clock time of an axis value").constData());
            if (*zone)
                check225(instant == !dst, (label + ": the instants of UTC").constData());
        }
        if (zoneBefore.isNull())
            _putenv_s("TZ", "");
        else
            _putenv_s("TZ", zoneBefore.constData());
        _tzset();
    }

    // 225am: Column > Type tells which texts a date/time column cannot hold; Undo brings them back
    {
        ApplicationWindow app;
        app.setHeadlessMode(false);
        app.applyUserSettings();
        Table *t = table225(app, "Type225", { "t", "y" }, { 1, 2, 3, 4 });
        t->column(0)->setColumnMode(SciDAVis::ColumnMode::Text);
        const QStringList texts{ QStringLiteral("23:59:00"), QStringLiteral("24:00:00"),
                                 QStringLiteral("-"), QStringLiteral("25:30:00") };
        t->column(0)->replaceTexts(0, texts);
        t->deselectAll();
        t->setCellSelected(0, 0, true);
        t->goToCell(0, 0);
        QComboBox *types = t->findChild<QComboBox *>(QStringLiteral("type_box"));
        check225(types != nullptr, "225am: the type box");
        if (types) {
            QString shown;
            QTimer poll;
            QObject::connect(&poll, &QTimer::timeout, [&]() {
                if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                    shown += box->text();
                    box->button(QMessageBox::Ok)->click();
                }
            });
            poll.start(20);
            types->setCurrentIndex(types->findData(int(SciDAVis::ColumnMode::DateTime)));
            QMetaObject::invokeMethod(t, "applyType", Qt::DirectConnection);
            poll.stop();
            check225(t->column(0)->columnMode() == SciDAVis::ColumnMode::DateTime
                             && !t->column(0)->isInvalid(0) && t->column(0)->isInvalid(1),
                     "225am: the column is date/time");
            check225(shown.contains(QLatin1String("24:00:00")) && shown.contains(QLatin1Char('2'))
                             && !shown.contains(QLatin1String("25:30:00")),
                     "225am: the notice names the first text that was lost");
            t->d_future_table->undoStack()->undo();
            QStringList now;
            for (int r = 0; r < texts.size(); ++r)
                now << t->column(0)->textAt(r);
            check225(now == texts, "225am: Undo brings the texts back");
        }
        app.saved = true;
    }

    // 225an: an edit of a Y value does not lay out the names of the X axis again
    {
        ApplicationWindow app;
        app.setHeadlessMode(true);
        app.applyUserSettings();
        const int n = 3000;
        Table *t = app.newTable(QStringLiteral("Names225"), n, 2);
        t->setColName(0, QStringLiteral("x"));
        t->setColName(1, QStringLiteral("y"));
        QStringList names;
        for (int r = 0; r < n; ++r) {
            names << QStringLiteral("%1:%2").arg(r / 60, 2, 10, QLatin1Char('0')).arg(
                    r % 60, 2, 10, QLatin1Char('0'));
            t->setCell(r, 1, r % 7);
        }
        t->column(0)->setColumnMode(SciDAVis::ColumnMode::Text);
        t->column(0)->replaceTexts(0, names);
        MultiLayer *ml = app.multilayerPlot(t, QStringList() << QStringLiteral("Names225_y"),
                                            Graph::Line);
        Graph *g = ml->activeGraph();
        g->setCategoryLabels(QwtPlot::xBottom, names);
        const QwtScaleDraw *before = g->plotWidget()->axisScaleDraw(QwtPlot::xBottom);
        t->setCell(1, 1, 50.0);
        app.updateCurves(t, QStringLiteral("Names225_y"));
        const auto *draw = dynamic_cast<const QwtTextScaleDraw *>(
                g->plotWidget()->axisScaleDraw(QwtPlot::xBottom));
        check225(draw && draw == before, "225an: the labels stay as they are");
        t->column(0)->setTextAt(2, QStringLiteral("new"));
        app.updateCurves(t, QStringLiteral("Names225_x"));
        draw = dynamic_cast<const QwtTextScaleDraw *>(
                g->plotWidget()->axisScaleDraw(QwtPlot::xBottom));
        check225(draw && draw->labelsMap().value(3) == QLatin1String("new"),
                 "225an: a new name is shown");
        app.saved = true;
    }

    if (g225Failures == 0)
        std::cout << "[PASS] Suite 225 passed.\n";
    return g225Failures == 0 ? 0 : 1;
}
