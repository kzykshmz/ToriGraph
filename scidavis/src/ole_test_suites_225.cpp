/***************************************************************************
    File                 : ole_test_suites_225.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 225: tables, workbooks, formulas and recalculation.
                           One lettered block per fixed defect (225a, 225b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "future/table/AsciiTableImportFilter.h"

#include <QDialog>
#include <QMenu>
#include <QTimer>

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

    if (g225Failures == 0)
        std::cout << "[PASS] Suite 225 passed.\n";
    return g225Failures == 0 ? 0 : 1;
}
