/***************************************************************************
    File                 : ole_test_suites_234.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 234: paste, import and conversion of worksheet data.
                           One lettered block per fixed defect (234a, 234b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "ImportASCIIDialog.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "Note.h"
#include "TeXTableSettings.h"
#include "future/core/column/Column.h"
#include "future/matrix/future_Matrix.h"
#include "future/table/AsciiTableImportFilter.h"
#include "future/table/future_Table.h"

#include <QClipboard>
#include <QFile>
#include <QLocale>
#include <QMimeData>
#include <QPrinter>
#include <QTableView>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QTextEdit>

#include <cmath>
#include <limits>

namespace {
int g234Failures = 0;

void check234(bool ok, const char *what)
{
    if (ok)
        return;
    ++g234Failures;
    std::cerr << "Suite 234 FAIL: " << what << std::endl;
}

void check234(bool ok, const QString &what)
{
    check234(ok, what.toUtf8().constData());
}

struct LocaleGuard234
{
    QLocale previous;
    explicit LocaleGuard234(const char *name, bool groups = false)
    {
        QLocale loc { QString::fromLatin1(name) };
        loc.setNumberOptions(groups ? loc.numberOptions() & ~QLocale::OmitGroupSeparator
                                    : loc.numberOptions() | QLocale::OmitGroupSeparator);
        QLocale::setDefault(loc);
    }
    ~LocaleGuard234() { QLocale::setDefault(previous); }
};

//! No dialogs while the suite runs.
struct NonInteractive234
{
    QVariant previous = qApp->property("torigraph_noninteractive");
    NonInteractive234() { qApp->setProperty("torigraph_noninteractive", true); }
    ~NonInteractive234() { qApp->setProperty("torigraph_noninteractive", previous); }
};

bool same234(double a, double b)
{
    return (std::isnan(a) && std::isnan(b)) || std::fabs(a - b) <= 1e-12 * std::fabs(b);
}

//! Numbers of a table as text, "|" between the columns: "0.125 0.25|3 4"; '?' for an empty
//! cell, the text of a text cell in quotes.
QString cells234(Table *t)
{
    QStringList cols;
    for (int c = 0; t && c < t->numCols(); ++c) {
        QStringList vals;
        Column *col = t->column(c);
        for (int r = 0; r < col->rowCount(); ++r) {
            if (col->columnMode() == SciDAVis::ColumnMode::Text)
                vals << QLatin1Char('\'') + col->textAt(r) + QLatin1Char('\'');
            else if (!future::Table::mixedCellText(col, r).isEmpty())
                vals << QLatin1Char('\'') + future::Table::mixedCellText(col, r) + QLatin1Char('\'');
            else if (col->isInvalid(r))
                vals << QStringLiteral("?");
            else
                vals << QString::number(col->valueAt(r), 'g', 12);
        }
        cols << vals.join(QLatin1Char(' '));
    }
    return cols.join(QLatin1Char('|'));
}

QString pasted234(ApplicationWindow *mw, const QString &text)
{
    Table *t = mw->newTable(QStringLiteral("Paste234"), 1, 1);
    t->deselectAll();
    t->goToCell(0, 0);
    t->setCellSelected(0, 0);
    t->pasteText(text);
    return cells234(t);
}

QString write234(const QTemporaryDir &dir, const char *name, const QString &text)
{
    QFile f(dir.filePath(QString::fromLatin1(name)));
    if (f.open(QIODevice::WriteOnly))
        f.write(text.toUtf8());
    return f.fileName();
}
} // namespace

int runSuite234ReviewWorksheetInput(ApplicationWindow *mw)
{
    g234Failures = 0;
    if (!mw)
        return 1;
    NonInteractive234 noDialogs;

    // 234a: a decimal comma is not a digit group. "0,125" was 125, and next to it "1,250" was 1250.
    {
        LocaleGuard234 loc("ja_JP");
        const QVector<QPair<QString, QString>> cases = {
            { "0,125\tx", "0.125|'x'" },
            { "-0,250\t1", "-0.25|1" },
            { "0,125\n1,250\n2,375", "0.125 1.25 2.375" },
            { "0,5\t1,125\n0,6\t2,250", "0.5 0.6|1.125 2.25" },
            { "12,5\t7\n1,250\t8", "12.5 1.25|7 8" },
            // digit groups stay digit groups
            { "1,234\n2,345", "1234 2345" },
            { "1,234\t0.5\n2,345\t0.6", "1234 2345|0.5 0.6" },
            { "1,234,567\t0,5", "1234567|0.5" },
            { "1,234.5\t1", "1234.5|1" },
        };
        for (const auto &c : cases) {
            const QString got = pasted234(mw, c.first);
            check234(got == c.second,
                     QStringLiteral("234a: paste %1 gives %2, expected %3").arg(c.first, got, c.second));
        }
    }
    {
        LocaleGuard234 loc("de_DE");
        const QVector<QPair<QString, QString>> cases = {
            { "0,125\t1,234", "0.125|1.234" },
            { "1,5\n2,5", "1.5 2.5" },
            { "Kraft\n1,5\n2,5", "1.5 2.5" },
            { "1,5 2,5\n3,5 4,5", "1.5 3.5|2.5 4.5" },
            { "0,5;1,25\n1,5;2,25", "0.5 1.5|1.25 2.25" },
            { "1.234,50\t2", "1234.5|2" },
            { "x,y\n1,2\n3,4", "1 3|2 4" },
        };
        for (const auto &c : cases) {
            const QString got = pasted234(mw, c.first);
            check234(got == c.second,
                     QStringLiteral("234a: German paste %1 gives %2, expected %3")
                             .arg(c.first, got, c.second));
        }
    }

    // 234b: one text, one number, whichever way it gets into a cell. A path may leave the text as
    // it is (a cell without a number), but never store another number.
    {
        struct Case
        {
            const char *locale;
            bool groups;
            const char *text;
            double value;
        };
        const double nan = std::numeric_limits<double>::quiet_NaN();
        const QVector<Case> cases = {
            { "ja_JP", false, "0,125", 0.125 },   { "ja_JP", false, "-0,250", -0.25 },
            { "ja_JP", false, "0,125e2", 12.5 },  { "ja_JP", false, "1,5", 1.5 },
            { "ja_JP", false, "12,5000", 12.5 },  { "ja_JP", false, "1,25e-3", 0.00125 },
            { "ja_JP", false, "1,234.5", 1234.5 }, { "ja_JP", false, "2.5", 2.5 },
            { "ja_JP", false, "1.0D+02", 100 },   { "ja_JP", false, "1,23,4", nan },
            { "ja_JP", false, "1.234,5", nan },   { "ja_JP", false, "n/a", nan },
            { "ja_JP", false, "-", nan },         { "ja_JP", false, "5 MPa", nan },
            { "ja_JP", true, "0,125", 0.125 },    { "ja_JP", true, "1,234", 1234 },
            { "de_DE", false, "0,125", 0.125 },   { "de_DE", false, "1,234", 1.234 },
            { "de_DE", false, "-0,250", -0.25 },  { "de_DE", false, "0.125", 0.125 },
            { "de_DE", false, "1.234,5", 1234.5 }, { "de_DE", true, "0.125", 0.125 },
            { "de_DE", true, "1,234", 1.234 },
        };
        QTemporaryDir dir;
        for (const Case &k : cases) {
            LocaleGuard234 loc(k.locale, k.groups);
            const QString text = QString::fromLatin1(k.text);
            auto expect = [&](const char *path, double got, bool mayBeMissing) {
                check234(same234(got, k.value) || (mayBeMissing && std::isnan(got)),
                         QStringLiteral("234b: %1 %2%3 by %4 gives %5")
                                 .arg(QLatin1String(k.locale), text,
                                      QLatin1String(k.groups ? " (groups)" : ""),
                                      QLatin1String(path))
                                 .arg(got));
            };
            auto number = [&](Table *t) {
                Column *col = t->column(0);
                return col->columnMode() != SciDAVis::ColumnMode::Numeric || col->isInvalid(0)
                        ? nan
                        : col->valueAt(0);
            };
            Table *t = mw->newTable(QStringLiteral("Path234"), 2, 2);
            t->deselectAll();
            t->goToCell(0, 0);
            t->setCellSelected(0, 0);
            t->pasteText(text + QStringLiteral("\tx"));
            expect("paste", number(t), false);

            t = mw->newTable(QStringLiteral("Path234"), 2, 2);
            t->column(0)->setValueAt(1, 3.0);
            QAbstractItemModel *model = t->findChildren<QTableView *>().first()->model();
            model->setData(model->index(0, 0), text);
            expect("typing", number(t), true);

            t = mw->newTable(QStringLiteral("Path234"), 2, 2);
            t->column(0)->setColumnMode(SciDAVis::ColumnMode::Text);
            t->column(0)->setTextAt(0, text);
            expect("text cell", t->exactCellValue(0, 0), true);
            t->column(0)->setColumnMode(SciDAVis::ColumnMode::Numeric);
            expect("column type", number(t), true);

            t = mw->newTable(QStringLiteral("Path234"), 2, 2);
            t->column(0)->setValueAt(0, 77);
            t->column(0)->setValueAt(1, 3.0);
            t->replaceAllCells(QStringLiteral("77"), text, false, true, false);
            // (a text is not put into the numbers without asking: the cell keeps its 77)
            const double replaced = number(t);
            expect("replace", replaced == 77 ? nan : replaced, std::isnan(k.value));

            const QString csv =
                    write234(dir, "path.txt", QStringLiteral("a\tb\n%1\t2\n%1\t3\n").arg(text));
            t = mw->newTable(csv, QStringLiteral("\t"), 0, true, true, false, true, QLocale());
            expect("import", number(t), true);

            Matrix *m = mw->newMatrix(QStringLiteral("Path234M"), 2, 2);
            m->setCell(0, 0, 9);
            m->setText(0, 0, text);
            expect("matrix typing", m->cell(0, 0), false);
        }
        // an editor closed without a change leaves the value as it is
        LocaleGuard234 loc("ja_JP");
        Matrix *m = mw->newMatrix(QStringLiteral("Edit234M"), 1, 1);
        m->setCell(0, 0, 1.0 / 3.0);
        QAbstractItemModel *model = m->findChildren<QTableView *>().first()->model();
        model->setData(model->index(0, 0), model->data(model->index(0, 0), Qt::EditRole));
        check234(m->cell(0, 0) == 1.0 / 3.0, "234b: matrix editor rounds an unchanged value");
        m->setText(0, 0, QStringLiteral("2*3+1"));
        check234(m->cell(0, 0) == 7.0, "234b: a formula in a matrix cell");
    }

    // 234c: empty cells and texts pasted into a matrix are missing values, not 0
    {
        LocaleGuard234 loc("ja_JP");
        auto paste = [&](const QString &text) {
            Matrix *m = mw->newMatrix(QStringLiteral("Paste234M"), 2, 3);
            for (int i = 0; i < 6; ++i)
                m->setCell(i / 3, i % 3, 9);
            QApplication::clipboard()->setText(text);
            m->setCellsSelected(0, 0, 1, 2);
            m->d_future_matrix->pasteIntoSelection();
            QStringList out;
            for (int i = 0; i < 6; ++i)
                out << QString::number(m->cell(i / 3, i % 3));
            return out.join(QLatin1Char(' '));
        };
        const QString missing = paste(QStringLiteral("1\t\tn/a\nabc\t0\t5"));
        check234(missing == QLatin1String("1 nan nan nan 0 5"),
                 QStringLiteral("234c: missing cells pasted as ") + missing);
        const QString decimals = paste(QStringLiteral("0,125\t1\t1,234\n1,250\t2\t2,5"));
        check234(decimals == QLatin1String("0.125 1 1.234 1.25 2 2.5"),
                 QStringLiteral("234c: decimal commas pasted as ") + decimals);
        Matrix *m = mw->newMatrix(QStringLiteral("Empty234M"), 1, 1);
        m->setCell(0, 0, 9);
        m->setText(0, 0, QString());
        check234(std::isnan(m->cell(0, 0)), "234c: an emptied matrix cell is 0");
    }

    // 234d: two-digit years are 1950-2049, and yy/M/d columns are read as such
    {
        LocaleGuard234 loc("en_US");
        auto dates = [&](const QStringList &texts) {
            Table *t = mw->newTable(QStringLiteral("Dates234"), texts.size(), 1);
            Column *col = t->column(0);
            col->setColumnMode(SciDAVis::ColumnMode::Text);
            col->replaceTexts(0, texts);
            col->setColumnMode(SciDAVis::ColumnMode::DateTime);
            QStringList out;
            for (int r = 0; r < texts.size(); ++r)
                out << (col->isInvalid(r) ? QStringLiteral("?")
                                          : col->dateTimeAt(r).toString(QStringLiteral("yyyy-MM-dd")));
            return out.join(QLatin1Char(' '));
        };
        const QVector<QPair<QStringList, QString>> cases = {
            { { "01/02/26", "15/02/26", "28/02/26" }, "2026-02-01 2026-02-15 2026-02-28" },
            { { "26/12/24", "26/12/25" }, "2026-12-24 2026-12-25" },
            { { "26/12/30", "26/12/31", "27/01/01" }, "2026-12-30 2026-12-31 2027-01-01" },
            { { "24.12.26", "31.12.26", "05.01.27" }, "2026-12-24 2026-12-31 2027-01-05" },
            { { "01-11-25", "01-12-25", "01-01-26" }, "2025-11-01 2025-12-01 2026-01-01" },
            { { "31/12/99", "01/01/00" }, "1999-12-31 2000-01-01" },
            { { "99/12/31", "00/01/01" }, "1999-12-31 2000-01-01" },
            { { "01/02/1926", "1926-02-01" }, "1926-02-01 1926-02-01" },
        };
        for (const auto &c : cases) {
            const QString got = dates(c.first);
            check234(got == c.second,
                     QStringLiteral("234d: %1 read as %2").arg(c.first.join(' '), got));
        }
    }

    QTemporaryDir dir;
    // 234e: "sigma" is a stress unless it is the sigma of the column before it
    {
        LocaleGuard234 loc("ja_JP");
        auto designations = [&](const QString &header) {
            const int n = header.count(QLatin1Char(',')) + 1;
            QString text = header + QLatin1Char('\n');
            for (int r = 1; r <= 4; ++r) {
                for (int c = 0; c < n; ++c)
                    text += QString::number(r * 10 + c) + QLatin1Char(c + 1 < n ? ',' : '\n');
            }
            Table *t = mw->newTable(write234(dir, "sigma.csv", text), QStringLiteral(","), 0, true,
                                    true, false, true, QLocale::c());
            QString out;
            for (int c = 0; c < t->numCols(); ++c) {
                const auto pd = t->colPlotDesignation(c);
                out += pd == SciDAVis::X ? 'X' : pd == SciDAVis::Y ? 'Y' : pd == SciDAVis::yErr ? 'E' : '?';
            }
            return out;
        };
        const QVector<QPair<const char *, const char *>> cases = {
            { "temperature,sigma_y,sigma_uts", "XYY" }, { "time,strain,sigma", "XYY" },
            { "strain,sigma_1,sigma_2,sigma_3", "XYYY" }, { "x,y,sigma", "XYE" },
            { "x,y1,sigma1,y2,sigma2", "XYEYE" },         { "x,y,sigma(y)", "XYE" },
            { "t,Load,Load sigma", "XYE" },               { "t,Load,sigma_Load", "XYE" },
            { "x,Load,SD", "XYE" },
        };
        for (const auto &c : cases) {
            const QString got = designations(QString::fromLatin1(c.first));
            check234(got == QLatin1String(c.second),
                     QStringLiteral("234e: %1 imported as %2").arg(QLatin1String(c.first), got));
        }
    }

    // 234f: a table template keeps the column names, which its formulas use
    {
        Table *t = mw->newTable(QStringLiteral("Template234"), 3, 2);
        t->setColName(0, QStringLiteral("E_mod"));
        t->setColName(1, QStringLiteral("strain_pct"));
        t->setCommand(1, QStringLiteral("col(\"E_mod\")*2"));
        QStringList lines = t->saveAsTemplate(QStringLiteral("geometry\n")).split(QLatin1Char('\n'));
        lines = lines.mid(2); // "<table>" and the geometry, read by openTemplate()
        Table *r = mw->newTable(QStringLiteral("Restored234"), 3, 2);
        r->restore(lines);
        check234(r->column(0)->name() == QLatin1String("E_mod")
                         && r->column(1)->name() == QLatin1String("strain_pct"),
                 QStringLiteral("234f: template columns reopened as %1, %2")
                         .arg(r->column(0)->name(), r->column(1)->name()));
        r->setCell(0, 0, 4.0);
        r->recalculate(1, false);
        check234(r->cell(0, 1) == 8.0, "234f: the formula of a reopened template");
        // the 0.1 format has no LongNames line and writes '_' for '-'
        QStringList old;
        for (const QString &line : lines) {
            if (line.startsWith(QLatin1String("LongNames")))
                break;
            old << line;
        }
        Table *o = mw->newTable(QStringLiteral("Old234"), 3, 2);
        o->restore(old);
        check234(o->column(0)->name() == QLatin1String("E-mod"), "234f: names of an old template");
    }

    // 234g: a re-import uses the options of the first import, also after saving the project
    {
        LocaleGuard234 loc("ja_JP");
        const QString ids = write234(dir, "ids.txt", QStringLiteral("id\tv\n007\t1\n012\t2\n"));
        Table *t = mw->newTable(ids, QStringLiteral("\t"), 0, true, true, false, false, QLocale::c());
        const QString first = cells234(t);
        check234(first == QLatin1String("'007' '012'|'1' '2'"), "234g: text import " + first);
        check234(t->reimportFromSource(), "234g: re-import of text columns failed");
        QString again = cells234(t);
        check234(again == first, "234g: re-import of text columns gives " + again);

        const QString rows = write234(dir, "rows.txt", QStringLiteral("Fe\tAl\nx\ty\nu\tw\n"));
        t = mw->newTable(rows, QStringLiteral("\t"), 0, false, true, false, true, QLocale::c());
        const QString all = cells234(t);
        check234(all == QLatin1String("'Fe' 'x' 'u'|'Al' 'y' 'w'"), "234g: import without names " + all);
        QString xml;
        {
            QXmlStreamWriter w(&xml);
            t->d_future_table->save(&w);
        }
        future::Table loaded(0, 0, QStringLiteral("Loaded234"));
        XmlStreamReader reader(xml);
        reader.readNextStartElement();
        check234(loaded.load(&reader)
                         && loaded.importSourcePath() == t->d_future_table->importSourcePath(),
                 "234g: import source not saved");
        check234(xml.contains(QLatin1String("import_source_options")), "234g: options not saved");
        check234(t->reimportFromSource(), "234g: re-import without names failed");
        again = cells234(t);
        check234(again == all, "234g: re-import without names gives " + again);
    }

    // 234h: names narrower than the data ("Time (s),Load (N)" above "0,0.1,start")
    {
        LocaleGuard234 loc("ja_JP");
        const QVector<QPair<QString, QString>> cases = {
            { "Time (s),Load (N)\n0,0.1,start\n1,20.5\n2,30.5\n3,31.0,yield\n4,33\n",
              "Time,Load,3: 0 1 2 3 4|0.1 20.5 30.5 31 33|'start' '' '' 'yield' ''" },
            { "x,y\n1,10,a\n2,20,b\n3,30,c\n", "x,y,3: 1 2 3|10 20 30|'a' 'b' 'c'" },
            { "Time,Load\ns,N\n0,0.1,start\n1,20.5\n2,30.5\n",
              "Time,Load,3: 0 1 2|0.1 20.5 30.5|'start' '' ''" },
        };
        for (const auto &c : cases) {
            Table *t = mw->newTable(write234(dir, "remark.csv", c.first), QStringLiteral(","), 0,
                                    true, true, false, true, QLocale::c());
            QStringList names;
            for (int i = 0; i < t->numCols(); ++i)
                names << t->column(i)->name();
            const QString got = names.join(QLatin1Char(',')) + QStringLiteral(": ") + cells234(t);
            check234(got == c.second, QStringLiteral("234h: %1 imported as %2").arg(c.first, got));
        }
    }

    // 234i: Edit > Delete Selection in a note removes the selected text only, with Undo
    {
        Note *note = mw->newNote(QStringLiteral("Note234"));
        QTextEdit *edit = note->textWidget();
        edit->setPlainText(QStringLiteral("alpha beta gamma"));
        mw->activateSubWindow(note);
        mw->clearSelection();
        check234(edit->toPlainText() == QLatin1String("alpha beta gamma"),
                 "234i: Delete Selection without a selection changes the note");
        QTextCursor cur = edit->textCursor();
        cur.setPosition(6);
        cur.setPosition(11, QTextCursor::KeepAnchor);
        edit->setTextCursor(cur);
        mw->clearSelection();
        check234(edit->toPlainText() == QLatin1String("alpha gamma"),
                 QStringLiteral("234i: note after Delete Selection: ") + edit->toPlainText());
        edit->undo();
        check234(edit->toPlainText() == QLatin1String("alpha beta gamma"), "234i: Undo");
    }

    // 234j: the TeX export is UTF-8 and escapes the characters TeX reads as commands
    {
        Table *t = mw->newTable(QStringLiteral("Al_Zn"), 1, 2);
        t->setColName(0, QStringLiteral("E_mod"));
        t->setColName(1, QStringLiteral("R&D"));
        t->column(1)->setColumnMode(SciDAVis::ColumnMode::Text);
        t->column(0)->setValueAt(0, 2.0);
        t->column(1)->setTextAt(0, QString::fromUtf8("50% H₂ α相 #1 $x^2~{a\\b}"));
        TeXTableSettings settings;
        settings.set_with_caption(true);
        settings.set_with_labels(true);
        const QString path = dir.filePath(QStringLiteral("t.tex"));
        t->deselectAll();
        check234(t->d_future_table->export_to_TeX(path, settings), "234j: TeX export failed");
        QFile f(path);
        check234(f.open(QIODevice::ReadOnly), "234j: no TeX file");
        const QString tex = QString::fromUtf8(f.readAll());
        check234(tex.contains(QStringLiteral("\\caption{Al\\_Zn")), "234j: caption: " + tex);
        check234(tex.contains(QStringLiteral("E\\_mod & R\\&D\\\\ \\hline")), "234j: labels: " + tex);
        check234(tex.contains(QString::fromUtf8("50\\% H₂ α相 \\#1 \\$x\\textasciicircum{}2"
                                                "\\textasciitilde{}\\{a\\textbackslash{}b\\}")),
                 "234j: cells: " + tex);
    }

    // 234k: Print All Plots prints one page per plot, or the chosen pages
    {
        QList<QPointer<MultiLayer>> plots;
        for (int i = 0; i < 3; ++i)
            plots << mw->multilayerPlot(QStringLiteral("Print234_%1").arg(i));
        auto pages = [&](int from, int to) {
            const QString path = dir.filePath(QStringLiteral("p%1.pdf").arg(from));
            {
                QPrinter printer;
                printer.setOutputFormat(QPrinter::PdfFormat);
                printer.setOutputFileName(path);
                if (from > 0) {
                    printer.setPrintRange(QPrinter::PageRange);
                    printer.setFromTo(from, to);
                }
                ApplicationWindow::printPlots(printer, plots);
            }
            QFile f(path);
            f.open(QIODevice::ReadOnly);
            return f.readAll().count("/Type /Page\n");
        };
        const int all = pages(0, 0), one = pages(2, 2);
        check234(all == 3, QStringLiteral("234k: 3 plots on %1 pages").arg(all));
        check234(one == 1, QStringLiteral("234k: page 2 only gives %1 pages").arg(one));
    }

    if (g234Failures == 0)
        std::cout << "[PASS] Suite 234 passed.\n";
    return g234Failures == 0 ? 0 : 1;
}
