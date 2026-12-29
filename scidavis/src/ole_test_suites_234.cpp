/***************************************************************************
    File                 : ole_test_suites_234.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 234: paste, import and conversion of worksheet data.
                           One lettered block per fixed defect (234a, 234b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "ArrowMarker.h"
#include "ColorMapEditor.h"
#include "DataPickerTool.h"
#include "DataValueSpinBox.h"
#include "Filter.h"
#include "GraphInspectorDock.h"
#include "GraphMiniToolbar.h"
#include "GraphStatsAndSurfaceFit.h"
#include "I18nJapanese.h"
#include "ImportASCIIDialog.h"
#include "LineDialog.h"
#include "Matrix.h"
#include "ModernRibbonAndHud.h"
#include "MultiPeakFitTool.h"
#include "MultiLayer.h"
#include "Note.h"
#include "OriginGadgets.h"
#include "PenWidget.h"
#include "Plot.h"
#include "PxMmSpinBox.h"
#include "RecalcEngine.h"
#include "ScaleDraw.h"
#include "ScreenPickerTool.h"
#include "SelectionMoveResizer.h"
#include "TeXTableSettings.h"
#include "TranslateCurveTool.h"
#include "future/core/column/Column.h"
#include "future/matrix/future_Matrix.h"
#include "future/table/AsciiTableImportFilter.h"
#include "future/table/future_Table.h"

#include <QAction>
#include <QActionGroup>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QFile>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPrinter>
#include <QPushButton>
#include <QStatusBar>
#include <QTableView>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QTextEdit>
#include <QToolButton>

#include <qwt_plot_canvas.h>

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

double upper234(Graph *g, int axis)
{
    return g->plotWidget()->axisScaleDiv(axis)->upperBound();
}

//! Type \a text in the field and press Enter.
void enter234(QWidget *parent, const char *name, const QString &text)
{
    QLineEdit *ed = parent->findChild<QLineEdit *>(QLatin1String(name));
    check234(ed != nullptr, QStringLiteral("field %1 is missing").arg(QLatin1String(name)));
    if (!ed)
        return;
    ed->setText(text);
    ed->setModified(true);
    emit ed->textEdited(text);
    emit ed->editingFinished();
    QCoreApplication::processEvents();
}

//! A line graph of \a ys over \a x0, x0 + step, ... or, with \a start, over date-times whose
//! steps are \a step seconds.
Graph *graph234(ApplicationWindow *mw, double x0, double step, const QVector<double> &ys,
                const QDateTime &start = QDateTime())
{
    Table *t = mw->newTable(mw->generateUniqueName(QStringLiteral("Read234")), ys.size(), 2);
    if (start.isValid())
        t->column(0)->setColumnMode(SciDAVis::ColumnMode::DateTime);
    for (int r = 0; r < ys.size(); ++r) {
        if (start.isValid())
            t->column(0)->setDateTimeAt(r, start.addSecs(qint64(step) * r));
        else
            t->setCell(r, 0, x0 + step * r);
        t->setCell(r, 1, ys.at(r));
    }
    MultiLayer *ml = mw->multilayerPlot(t, { t->colName(1) }, Graph::Line);
    ml->show();
    mw->activateSubWindow(ml);
    QCoreApplication::processEvents();
    return ml->activeGraph();
}

void mouse234(Graph *g, QEvent::Type type, const QPoint &at, Qt::MouseButton button,
              Qt::MouseButtons buttons)
{
    QWidget *cv = g->plotWidget()->canvas();
    QMouseEvent e(type, at, cv->mapToGlobal(at), button, buttons, Qt::NoModifier);
    QCoreApplication::sendEvent(cv, &e);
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
        // without tabs, as from a text editor or a CSV file
        const QString blanks = paste(QStringLiteral("1 2 3\n4 5 6\n"));
        check234(blanks == QLatin1String("1 2 3 4 5 6"),
                 QStringLiteral("234c: numbers between blanks pasted as ") + blanks);
        const QString commas = paste(QStringLiteral("1.5,2.5\r\n3.5,4.5\r\n"));
        check234(commas == QLatin1String("1.5 2.5 9 3.5 4.5 9"),
                 QStringLiteral("234c: numbers between commas pasted as ") + commas);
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

    // 234l: "3,125" typed in the inspector, the mini toolbar or the table drawer of a German user
    // is 3.125, as in the worksheet and the Axes dialog. It was 3125.
    {
        LocaleGuard234 loc("de_DE");
        const int x = QwtPlot::xBottom;
        Graph *g = graph234(mw, 0.5, 0.5, { 1.5, 2.25, 3.125, 4.0 });
        MultiLayer *ml = g->multiLayerParent();
        GraphInspectorDock *dock = mw->graphInspectorDock();
        dock->show();
        dock->setCollapsedRail(false);
        dock->setTargetMultiLayer(ml, true);
        dock->switchToInspectorPage(GraphInspectorDock::PageTabAxis);
        for (QToolButton *b : dock->findChildren<QToolButton *>(QStringLiteral("InspectorAxisPillBtn"))) {
            if (b->text() == GraphInspectorDock::tr("Bottom X"))
                b->click();
        }
        QCoreApplication::processEvents();
        const QVector<QPair<QString, double>> typed = {
            { "3,125", 3.125 }, { "3,1259", 3.1259 }, { "3.250", 3.25 }, { "4e0", 4.0 }
        };
        for (const auto &c : typed) {
            enter234(dock, "InspectorAxisMaxEdit", c.first);
            check234(same234(upper234(g, x), c.second),
                     QStringLiteral("234l: inspector: Max '%1' became %2").arg(c.first).arg(upper234(g, x)));
        }
        {
            qApp->setProperty("torigraph_noninteractive", QVariant());
            const bool hidden = mw->isHidden();
            mw->show();
            QCoreApplication::processEvents();
            const bool enabled = GraphMiniToolbar::isMiniToolbarEnabled();
            GraphMiniToolbar::setMiniToolbarEnabled(true);
            GraphMiniToolbar *bar = GraphMiniToolbar::instance();
            bar->popupForAxis(g, x, mw->mapToGlobal(QPoint(50, 50)));
            QMetaObject::invokeMethod(bar, "onPopupTimerTimeout", Qt::DirectConnection);
            QLineEdit *ed = bar->findChild<QLineEdit *>(QStringLiteral("MiniAxisMaxEdit"));
            check234(ed != nullptr, "234l: no Max field in the mini toolbar");
            if (ed) {
                ed->setText(QStringLiteral("2,875"));
                QKeyEvent key(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
                QCoreApplication::sendEvent(ed, &key);
                QCoreApplication::processEvents();
                check234(same234(upper234(g, x), 2.875),
                         QStringLiteral("234l: mini toolbar: Max '2,875' became %1").arg(upper234(g, x)));
            }
            bar->cancelScheduledAndHide();
            GraphMiniToolbar::setMiniToolbarEnabled(enabled);
            mw->setHidden(hidden);
            qApp->setProperty("torigraph_noninteractive", true);
        }

        Graph::ReferenceLineSpec line;
        line.value = 2.5;
        g->addReferenceLine(line);
        g->setCurrentSelection({ Graph::GraphSelection::ReferenceLine, 0, -1 });
        dock->refreshAll(false);
        QLineEdit *value = nullptr;
        for (QLineEdit *e : dock->findChildren<QLineEdit *>()) {
            if (e->text() == QLatin1String("2.5") && e->isEnabled())
                value = e;
        }
        check234(value != nullptr, "234l: no field with the value of the reference line");
        if (value) {
            value->setText(QStringLiteral("2,375"));
            emit value->editingFinished();
            check234(g->referenceLines().at(0).value == 2.375,
                     QStringLiteral("234l: reference line '2,375' is at %1").arg(g->referenceLines().at(0).value));
        }

        // widths are shown with '.', so a width of 1.125 must not come back as 1125
        PenWidget pen(nullptr, QPen(Qt::black, 1.125));
        QMetaObject::invokeMethod(&pen, "updateWidth", Q_ARG(QString, QStringLiteral("1.125")));
        check234(pen.pen().widthF() == 1.125,
                 QStringLiteral("234l: line width 1.125 became %1").arg(pen.pen().widthF()));
        DataValueSpinBox box;
        box.findChild<QLineEdit *>()->setText(QStringLiteral("1.234"));
        box.interpretText();
        check234(box.value() == 1.234, QStringLiteral("234l: '1.234' became %1").arg(box.value()));
        box.findChild<QLineEdit *>()->setText(QStringLiteral("2,345"));
        box.interpretText();
        check234(box.value() == 2.345, QStringLiteral("234l: '2,345' became %1").arg(box.value()));
        PxMmSpinBox size;
        size.setRange(0, 100000);
        size.setMmMode(true);
        size.findChild<QLineEdit *>()->setText(QStringLiteral("60.125 mm"));
        size.interpretText();
        check234(size.value() == PxMmSpinBox::mmToPx(60.125),
                 QStringLiteral("234l: '60.125 mm' became %1 px").arg(size.value()));
    }

    // 234m: OK in the Properties of an arrow leaves its ends where they are. "1.234" was read as
    // 1234 with a German number format, and a coordinate of 17 digits was rounded.
    for (const char *name : { "de_DE", "en_US" }) {
        LocaleGuard234 loc(name);
        Graph *g = graph234(mw, 0.5, 0.5, { 1.5, 2.25, 3.125, 4.0 });
        ArrowMarker arrow;
        g->addArrow(&arrow);
        auto *m = dynamic_cast<ArrowMarker *>(g->arrow(g->lineMarkerKeys().last()));
        m->setStartPoint(0.5, 1.0 / 3.0);
        m->setEndPoint(1.234, 2.345);
        const QwtDoublePoint from = m->startPointCoord(), to = m->endPointCoord();
        LineDialog d(m, mw);
        d.apply();
        check234(m->startPointCoord() == from && m->endPointCoord() == to,
                 QStringLiteral("234m: %1: Apply moved the arrow to %2, %3")
                         .arg(QLatin1String(name)).arg(m->endPointCoord().x()).arg(m->endPointCoord().y()));
        for (QLineEdit *e : d.findChildren<QLineEdit *>()) {
            if (e->text() == QLatin1String("2.345"))
                e->setText(QStringLiteral("0,125"));
        }
        d.apply();
        check234(m->startPointCoord() == from && m->endPointCoord().x() == to.x()
                         && m->endPointCoord().y() == 0.125,
                 QStringLiteral("234m: %1: typed '0,125' is %2").arg(QLatin1String(name)).arg(m->endPointCoord().y()));

        // The levels of a colour map: the shown form is read back as the same number, and a level
        // that is not edited keeps all its digits.
        ColorMapEditor ed;
        ed.setRange(0.0, 1.0);
        QwtLinearColorMap cmap(Qt::blue, Qt::red);
        cmap.addColorStop(0.123456789, Qt::green);
        cmap.addColorStop(0.5, Qt::yellow);
        ed.setColorMap(cmap);
        QTableWidget *levels = ed.findChild<QTableWidget *>();
        levels->item(2, 0)->setText(QStringLiteral("0.250"));
        const QwtArray<double> stops = ed.colorMap().colorStops();
        check234(stops.size() == 4 && std::fabs(stops[2] - 0.25) < 1e-12,
                 QStringLiteral("234m: %1: level '0.250' is %2").arg(QLatin1String(name)).arg(stops[2]));
        check234(std::fabs(stops[1] - 0.123456789) < 1e-12,
                 QStringLiteral("234m: %1: level 0.123456789 became %2").arg(QLatin1String(name)).arg(stops[1], 0, 'g', 12));
    }

    // 234n: Apply on the Coordinates tab of a matrix changes the edited coordinate only. The boxes
    // cut the others to 10 decimals and to 1e12.
    {
        const double ranges[][2] = { { 1.23456e-9, 4.56789e-9 }, { 1e-12, 5e-12 },
                                     { 4.1e14, 7.5e14 }, { 1.0 / 3.0, 2.0 / 3.0 },
                                     { -1e-15, 1e15 } };
        Matrix *m = mw->newMatrix(QStringLiteral("Coord234"), 4, 4);
        for (const char *name : { "ja_JP", "de_DE" }) {
            LocaleGuard234 loc(name);
            for (const auto &r : ranges) {
                m->setCoordinates(r[0], r[1], 0.0, 2.5e-9);
                auto *lastRow = m->findChild<QDoubleSpinBox *>(QStringLiteral("last_row_spinbox"));
                auto *lastCol = m->findChild<QDoubleSpinBox *>(QStringLiteral("last_col_spinbox"));
                auto *button = m->findChild<QPushButton *>(QStringLiteral("button_set_coordinates"));
                check234(lastRow && lastCol && button, "234n: fields of the Coordinates tab");
                if (!lastRow || !lastCol || !button)
                    break;
                lastCol->findChild<QLineEdit *>()->selectAll();
                lastCol->interpretText(); // as Enter in an unchanged field
                lastRow->findChild<QLineEdit *>()->setText(QStringLiteral("3"));
                lastRow->interpretText();
                button->click();
                check234(m->xStart() == r[0] && m->xEnd() == r[1] && m->yStart() == 0.0 && m->yEnd() == 3.0,
                         QStringLiteral("234n: %1: %2..%3 became %4..%5")
                                 .arg(QLatin1String(name)).arg(r[0], 0, 'g', 17).arg(r[1], 0, 'g', 17)
                                 .arg(m->xStart(), 0, 'g', 17).arg(m->xEnd(), 0, 'g', 17));
                lastCol->findChild<QLineEdit *>()->setText(QStringLiteral("7.125e14"));
                lastCol->interpretText();
                button->click();
                check234(m->xStart() == r[0] && m->xEnd() == 7.125e14,
                         QStringLiteral("234n: typed 7.125e14 is %1").arg(m->xEnd(), 0, 'g', 17));
            }
        }
    }

    // 234o: the readouts of a point, of the cursors and of a reference line name the place to the
    // resolution of the axis, and as a date on a date axis.
    {
        const int x = QwtPlot::xBottom;
        QVector<double> ys;
        for (int i = 0; i < 60; ++i)
            ys << 100200.25 + i;
        const QDateTime start(QDate(2026, 12, 1), QTime(9, 0));
        for (bool dates : { true, false }) {
            Graph *g = graph234(mw, 100200.5, dates ? 600.0 : 1.0, ys, dates ? start : QDateTime());
            Plot *p = g->plotWidget();
            QwtPlotCurve *c = g->curve(0);
            check234(!dates || g->axesType().value(x) == Graph::AxisType::DateTime, "234o: no date axis");
            // 10:40 and 17:20
            const QString a = dates ? axisValueText(p->axisScaleDraw(x), c->x(10)) : QStringLiteral("100210.5");
            const QString b = dates ? axisValueText(p->axisScaleDraw(x), c->x(50)) : QStringLiteral("100250.5");
            check234(a != b && (!dates || a.contains(QLatin1String("10:40"))), "234o: axis text: " + a);

            QString status;
            const auto conn = QObject::connect(g, &Graph::cursorInfo,
                                               [&status](const QString &s) { status = s; });
            for (int i : { 10, 50 }) {
                const QPoint at(qRound(p->canvasMap(x).xTransform(c->x(i))),
                                qRound(p->canvasMap(QwtPlot::yLeft).xTransform(c->y(i))));
                mouse234(g, QEvent::MouseMove, at + QPoint(1, 0), Qt::NoButton, Qt::NoButton);
                check234(status.contains(QStringLiteral("X=") + (i == 10 ? a : b))
                                 && status.contains(QString::number(ys.at(i), 'f', 2)),
                         QStringLiteral("234o: point %1: ").arg(i) + status);
            }
            mouse234(g, QEvent::MouseMove, QPoint(p->canvas()->width() - 30, p->canvas()->height() - 30),
                     Qt::NoButton, Qt::NoButton);
            check234(!status.contains(QLatin1String("e+")), "234o: free position: " + status);

            // a vertical line with an automatic label, moved with the arrow key and with the mouse
            Graph::ReferenceLineSpec line;
            line.orientation = 1;
            line.value = c->x(10);
            line.label = QStringLiteral("X = 1");
            g->addReferenceLine(line);
            g->setCurrentSelection({ Graph::GraphSelection::ReferenceLine, 0, -1 });
            auto names = [&]() {
                const Graph::ReferenceLineSpec &l = g->referenceLines().at(0);
                const QString text = l.label.mid(4);
                if (dates)
                    return text == axisValueText(p->axisScaleDraw(x), l.value);
                return std::fabs(text.toDouble() - l.value) <= 0.051; // the axis is 60 wide
            };
            QKeyEvent key(QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier);
            QCoreApplication::sendEvent(p->canvas(), &key);
            check234(g->referenceLines().at(0).value != line.value && names(),
                     QStringLiteral("234o: arrow key: line at %1 is labelled '%2'")
                             .arg(g->referenceLines().at(0).value, 0, 'g', 12).arg(g->referenceLines().at(0).label));
            const QPoint grip(qRound(p->canvasMap(x).xTransform(g->referenceLines().at(0).value)),
                              p->canvas()->height() / 2);
            mouse234(g, QEvent::MouseButtonPress, grip, Qt::LeftButton, Qt::LeftButton);
            mouse234(g, QEvent::MouseMove, grip + QPoint(60, 0), Qt::NoButton, Qt::LeftButton);
            const QString dragged = status;
            mouse234(g, QEvent::MouseButtonRelease, grip + QPoint(60, 0), Qt::LeftButton, Qt::NoButton);
            check234(g->referenceLines().at(0).value > c->x(12) && names()
                             && dragged.contains(g->referenceLines().at(0).label.mid(4)),
                     QStringLiteral("234o: mouse: line at %1 is labelled '%2', status '%3'")
                             .arg(g->referenceLines().at(0).value, 0, 'g', 12)
                             .arg(g->referenceLines().at(0).label, dragged));
            QObject::disconnect(conn);

            {
                MultiPeakFitTool peaks(g, mw, MultiPeakFit::Gauss, 2, nullptr, nullptr);
                QString picked;
                QObject::connect(&peaks, &MultiPeakFitTool::statusText,
                                 [&picked](const QString &t) { picked = t; });
                QMetaObject::invokeMethod(&peaks, "selectPeak", Q_ARG(QwtPlotCurve *, c), Q_ARG(int, 10));
                check234(picked.contains(QStringLiteral("x=%1, y=100210.25").arg(a)),
                         "234o: picked peak: " + picked);
            }

            auto *cursors = DeltaCursorTool::attach(mw, g, DeltaCursorTool::SnapInterpolateCurve);
            cursors->setCursorPositions(c->x(10), c->x(50));
            const QString text = cursors->readoutText();
            check234(text.contains(QStringLiteral("C1: (%1, 100210.25)").arg(a))
                             && text.contains(QStringLiteral("C2: (%1, 100250.25)").arg(b)),
                     "234o: Delta Cursor: " + text);
            check234(!dates || text.contains(QStringLiteral("ΔX = 0.277778 d")),
                     "234o: ΔX of the Delta Cursor: " + text);
            auto *cursor = VerticalCursorTool::attachCursor(mw, g, true);
            cursor->setCursorX(c->x(50));
            check234(cursor->readoutText().startsWith(QStringLiteral("X = ") + b)
                             && cursor->readoutText().contains(QLatin1String("100250.25")),
                     "234o: Vertical Cursor: " + cursor->readoutText());
        }
        // small numbers are shown as before
        Graph *g = graph234(mw, 1.0, 1.0, { 1.5, 2.5, 3.5 });
        auto *cursor = VerticalCursorTool::attachCursor(mw, g, true);
        cursor->setCursorX(5.0 / 3.0);
        check234(cursor->readoutText().startsWith(QLatin1String("X = 1.666667 |")),
                 "234o: X = 5/3: " + cursor->readoutText());
    }

    // 234p: texts name the shortcuts of the interface in use
    {
        auto shortcut = [](const QAction *act) { return act->shortcut().toString(QKeySequence::NativeText); };
        ModernRibbonBar *ribbon = mw->findChild<ModernRibbonBar *>();
        const auto style = mw->uiStyle();
        for (auto s : { ApplicationWindow::UiStyle::OriginPro, ApplicationWindow::UiStyle::ToriGraph }) {
            mw->setUiStyle(s, false);
            graph234(mw, 1.0, 1.0, { 1.5, 2.5, 3.5 });
            const QString focus = shortcut(mw->findChild<QAction *>(QStringLiteral("actionToggleFocusHudMode")));
            const QString palette = shortcut(mw->findChild<QAction *>(QStringLiteral("actionCommandPalette")));
            check234((s == ApplicationWindow::UiStyle::OriginPro) == (focus != QLatin1String("F11")),
                     "234p: focus shortcut " + focus);
            mw->toggleFocusHudMode();
            QCoreApplication::processEvents();
            FocusCanvasHudOverlay *hud = ribbon->focusHudOverlay();
            QToolButton *leave = hud ? hud->exitFocusButton() : nullptr;
            check234(leave && leave->text().contains(QStringLiteral("(%1)").arg(focus))
                             && leave->toolTip().contains(QStringLiteral("(%1)").arg(focus)),
                     "234p: exit button: " + (leave ? leave->text() + " / " + leave->toolTip() : QString()));
            bool found = false;
            for (QToolButton *b : hud ? hud->findChildren<QToolButton *>() : QList<QToolButton *>())
                found = found || b->toolTip().contains(QStringLiteral("(%1)").arg(palette));
            check234(found, "234p: no button of the focus mode names " + palette);
            mw->toggleFocusHudMode();
            QCoreApplication::processEvents();

            CommandPalettePopup popup(mw, ribbon);
            popup.refreshCommands();
            popup.setFilterText(QStringLiteral("focus hud"));
            QString shown;
            for (int i = 0; i < popup.resultsList()->count(); ++i) {
                const QListWidgetItem *item = popup.resultsList()->item(i);
                shown += item->text() + '/' + item->data(Qt::UserRole + 2).toString() + '\n';
            }
            check234(shown.contains('/' + focus + '\n')
                             && (focus == QLatin1String("F11") || !shown.contains(QLatin1String("F11"))),
                     "234p: palette: " + shown);
        }
        mw->setUiStyle(style, false);
        if (auto *greek = mw->findChild<QToolButton *>(QStringLiteral("OriginTbFmt_GreekBtn")))
            check234(!greek->toolTip().contains(QLatin1String("&&")), "234p: tooltip " + greek->toolTip());
        if (auto *isij = mw->findChild<QToolButton *>(QStringLiteral("OriginTbFmt_PresetIsijBtn")))
            check234(isij->toolTip().contains(QLatin1String("11/10/9pt")), "234p: tooltip " + isij->toolTip());
    }

    // 234q: Japanese texts that named another command, tab or graph
    {
        ToriGraphFullJapaneseTranslator t;
        check234(t.translate("ApplicationWindow", "Bars") == QString::fromUtf8("棒グラフ"),
                 "234q: Bars: " + t.translate("ApplicationWindow", "Bars"));
        check234(t.translate("ApplicationWindow", "3D Bars") == QString::fromUtf8("3D棒グラフ"),
                 "234q: 3D Bars: " + t.translate("ApplicationWindow", "3D Bars"));
        check234(t.translate("ApplicationWindow", "Create a new project")
                         == QString::fromUtf8("新しいプロジェクトを作成"),
                 "234q: New Project: " + t.translate("ApplicationWindow", "Create a new project"));
        for (const char *text : { "Line + symbol graph of all Y columns (use the Plot tab for other styles)" }) {
            const QString ja = t.translate("ModernRibbonBar", text);
            check234(ja.contains(QString::fromUtf8("「作図」タブ")), "234q: " + ja);
        }
        QAction *hardening = mw->findChild<QAction *>(QStringLiteral("actionWorkHardeningDialog"));
        check234(hardening && !hardening->toolTip().contains(QLatin1String("Crussard")),
                 "234q: Work Hardening promises Crussard-Jaoul");
        Table *digits = mw->newTable(QStringLiteral("Digits234"), 1, 1);
        if (QWidget *box = digits->findChild<QWidget *>(QStringLiteral("digits_box")))
            check234(!box->toolTip().contains(QLatin1String("decimal digits"))
                             && !box->toolTip().contains(QString::fromUtf8("する小数点以下桁数")),
                     "234q: digits box: " + box->toolTip());
    }

    // 234r: a number in a text column is the same number in every tool. A German "3,125" was 3125
    // in the summary formulas.
    {
        LocaleGuard234 loc("de_DE");
        Table *t = mw->newTable(QStringLiteral("Text234"), 3, 2);
        t->column(1)->setColumnMode(SciDAVis::ColumnMode::Text);
        const char *cells[] = { "3,125", "1.234", "2,5" };
        for (int r = 0; r < 3; ++r) {
            t->setCell(r, 0, r + 1);
            t->column(1)->setTextAt(r, QString::fromLatin1(cells[r]));
        }
        struct Reader : Filter
        {
            using Filter::tableSignal;
        };
        const std::vector<double> y = Reader::tableSignal(t, 1);
        check234(y.size() == 3 && same234(y[0], 3.125) && same234(y[1], 1.234) && same234(y[2], 2.5),
                 QStringLiteral("234r: filter input %1 %2 %3")
                         .arg(y.size() > 0 ? y[0] : 0).arg(y.size() > 1 ? y[1] : 0).arg(y.size() > 2 ? y[2] : 0));
        std::vector<double> xs, read;
        std::vector<size_t> rows;
        RecalcManager::readTableXYData(t, t->colName(0), t->colName(1), 0, -1, -1e300, 1e300, false, xs, read, rows);
        check234(read == y, QStringLiteral("234r: recalculated fits read %1 values, the first is %2")
                                    .arg(read.size()).arg(read.empty() ? 0.0 : read[0]));
    }

    // 234s: a selected legend covers the canvas with its frame, which took the first drag of a tool
    // away. The next drag then went on with the old point and overwrote the wrong table row.
    {
        Graph *g = graph234(mw, 1.0, 1.0, { 2, 4, 3, 6, 5 });
        const auto select = [&]() {
            g->newLegend(QStringLiteral("frame"));
            g->setSelectedMarker(g->textMarkerKeys().last(), false);
            check234(g->markerSelected(), "234s: legend selected");
        };
        const auto free = [&](const char *what) {
            check234(!g->markerSelected()
                             && !g->plotWidget()->canvas()->findChild<SelectionMoveResizer *>(),
                     QStringLiteral("234s: the frame stays in front of %1").arg(QLatin1String(what)));
            g->disableTools();
            g->deselectMarker();
        };
        select();
        g->zoom(true);
        free("Zoom In");
        select();
        g->enableRangeSelectors(nullptr, "");
        free("Select Data Range");
        select();
        g->setActiveTool(new DataPickerTool(g, mw, DataPickerTool::Move));
        free("Move Data Points");
        select();
        g->drawLine(true);
        free("Draw Line");
        select();
        g->drawText(true);
        free("Add Text");

        g->setActiveTool(new DataPickerTool(g, mw, DataPickerTool::Move));
        DataCurve *c = dynamic_cast<DataCurve *>(g->curve(0));
        Table *t = c->table();
        Plot *p = g->plotWidget();
        const auto at = [&](int i) {
            return QPoint(p->transform(QwtPlot::xBottom, c->x(i)), p->transform(QwtPlot::yLeft, c->y(i)));
        };
        const QPoint first = at(3), second = at(1);
        mouse234(g, QEvent::MouseButtonPress, first, Qt::LeftButton, Qt::LeftButton); // no release
        mouse234(g, QEvent::MouseButtonPress, second, Qt::LeftButton, Qt::LeftButton);
        mouse234(g, QEvent::MouseMove, second + QPoint(9, 20), Qt::NoButton, Qt::LeftButton);
        mouse234(g, QEvent::MouseButtonRelease, second + QPoint(9, 20), Qt::LeftButton, Qt::NoButton);
        check234(t->cell(3, 0) == 4 && t->cell(3, 1) == 6, "234s: the point of the lost drag moved: " + cells234(t));
        check234(t->cell(1, 0) > 2 && t->cell(1, 1) < 4, "234s: the dragged point stays: " + cells234(t));
        g->disableTools();
    }

    // 234t: Translate moves the cells of rows without a point too; the X column stayed behind there
    {
        const auto moved = [&](TranslateCurveTool::Direction dir, int emptyCol, int lastRow) {
            Graph *g = graph234(mw, 1.0, 1.0, { 2, 4, 3, 6, 5 });
            DataCurve *c = dynamic_cast<DataCurve *>(g->curve(0));
            Table *t = c->table();
            t->column(emptyCol)->setInvalid(2, true);
            c->setRowRange(0, lastRow);
            c->loadData();
            TranslateCurveTool tool(g, mw, dir);
            check234(tool.translateCurve(c, 1.5), "234t: translated");
            return cells234(t);
        };
        const QString x = moved(TranslateCurveTool::Horizontal, 1, 4);
        check234(x == QLatin1String("2.5 3.5 4.5 5.5 6.5|2 4 ? 6 5"), "234t: horizontal: " + x);
        const QString y = moved(TranslateCurveTool::Vertical, 0, 4);
        check234(y == QLatin1String("1 2 ? 4 5|3.5 5.5 4.5 7.5 6.5"), "234t: vertical: " + y);
        const QString part = moved(TranslateCurveTool::Horizontal, 1, 3);
        check234(part == QLatin1String("2.5 3.5 4.5 5.5 5|2 4 ? 6 5"), "234t: row range: " + part);
    }

    // 234u: Enter before a destination is chosen moved the curve to 0
    {
        Graph *g = graph234(mw, 1.0, 1.0, { 2, 4, 3, 6, 5 });
        Table *t = dynamic_cast<DataCurve *>(g->curve(0))->table();
        const QString before = cells234(t);
        const auto key = [&](int k) {
            QKeyEvent e(QEvent::KeyPress, k, Qt::NoModifier);
            QCoreApplication::sendEvent(g->plotWidget()->canvas(), &e);
        };
        g->setActiveTool(new TranslateCurveTool(g, mw, TranslateCurveTool::Vertical));
        key(Qt::Key_Right); // the first point
        key(Qt::Key_Return);
        key(Qt::Key_Return);
        check234(cells234(t) == before, "234u: moved without a destination: " + cells234(t));
        check234(g->activeTool() != nullptr, "234u: the tool waits for the destination");
        if (g->activeTool()) {
            Plot *p = g->plotWidget();
            const QPoint to(p->transform(QwtPlot::xBottom, 2.0), p->transform(QwtPlot::yLeft, 5.0));
            mouse234(g, QEvent::MouseButtonPress, to, Qt::LeftButton, Qt::LeftButton);
            mouse234(g, QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
            key(Qt::Key_Return);
            check234(std::fabs(t->cell(0, 1) - 5.0) < 0.1 && !g->activeTool(),
                     "234u: the destination: " + cells234(t));
        }
    }

    // 234v: Pointer and Esc end the tools of every panel; a gadget stays on the other panels
    {
        Graph *g = graph234(mw, 1.0, 1.0, { 2, 4, 3, 6, 5 });
        MultiLayer *ml = g->multiLayerParent();
        Graph *other = ml->addLayer();
        const auto prepare = [&]() {
            g->setActiveTool(new DataPickerTool(g, mw, DataPickerTool::Mask));
            other->zoom(true);
            ml->setActiveGraph(other);
        };
        prepare();
        mw->pickPointerCursor();
        check234(!g->activeTool() && !other->zoomOn(), "234v: Pointer leaves Mask on in the other panel");
        prepare();
        other->handleEscapeKey();
        check234(!g->activeTool() && !other->zoomOn(), "234v: Esc leaves Mask on in the other panel");
        prepare();
        other->zoom(false);
        other->handleEscapeKey();
        check234(!g->activeTool(), "234v: Esc in a panel without a tool");
        g->disableTools();
        RoiGadgetTool::attachGadget(mw, g, RoiGadgetTool::RegionStats);
        g->zoom(true);
        mw->pickPointerCursor();
        check234(g->activeTool() && !g->zoomOn(), "234v: the ROI of the other panel is gone");
        ml->setActiveGraph(g);
        mw->pickPointerCursor();
        check234(!g->activeTool(), "234v: Pointer ends the ROI of the active panel");
    }

    // 234w: the cross of the Screen Reader and the picked peaks are no part of an export
    {
        Graph *g = graph234(mw, 1.0, 1.0, { 2, 4, 3, 6, 5 });
        const auto picture = [&]() {
            QImage img(600, 400, QImage::Format_RGB32);
            img.fill(Qt::white);
            QPainter painter(&img);
            g->print(&painter, img.rect());
            return img;
        };
        const QImage plain = picture();
        g->setActiveTool(new ScreenPickerTool(g));
        const QPoint mid = g->plotWidget()->canvas()->rect().center();
        mouse234(g, QEvent::MouseButtonPress, mid, Qt::LeftButton, Qt::LeftButton);
        mouse234(g, QEvent::MouseButtonRelease, mid, Qt::LeftButton, Qt::NoButton);
        check234(picture() == plain, "234w: Screen Reader");
        g->disableTools();
        auto *peaks = new MultiPeakFitTool(g, mw, MultiPeakFit::Gauss, 2, nullptr, "");
        g->setActiveTool(peaks);
        check234(QMetaObject::invokeMethod(peaks, "selectPeak", Qt::DirectConnection,
                                           Q_ARG(QwtPlotCurve *, g->curve(0)), Q_ARG(int, 1)),
                 "234w: peak picked");
        check234(picture() == plain, "234w: peaks picked for a fit");
        g->disableTools();
    }

    // 234x: the badge and the checked action name Move / Remove, also after the pointer was checked
    // while the question before them was open
    {
        Graph *g = graph234(mw, 1.0, 1.0, { 2, 4, 3, 6, 5 });
        const struct { DataPickerTool::Mode mode; const char *name, *action; } modes[] = {
            { DataPickerTool::Move, "Move Data Points", "&Move Data Points..." },
            { DataPickerTool::Remove, "Remove Data Points", "Remo&ve Bad Data Points..." },
        };
        for (const auto &m : modes) {
            QAction *pointer = mw->findChild<QAction *>(QStringLiteral("btnPointer"));
            pointer->setChecked(true);
            g->setActiveTool(new DataPickerTool(g, mw, m.mode));
            mw->refreshToolModeIndicator();
            QAction *checked = pointer->actionGroup()->checkedAction();
            check234(mw->currentToolModeName() == QCoreApplication::translate("ApplicationWindow", m.name),
                     "234x: badge " + mw->currentToolModeName());
            check234(checked && checked->text() == QCoreApplication::translate("ApplicationWindow", m.action),
                     "234x: checked action " + (checked ? checked->text() : QString()));
        }
        g->disableTools();
    }

    // 234y: the popup of the Data Reader is hidden while another window is in front of the graph
    {
        const bool shown = mw->isVisible();
        mw->show();
        const auto style = mw->uiStyle();
        mw->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        Graph *g = graph234(mw, 1.0, 1.0, { 2, 4, 3, 6, 5 });
        Table *t = dynamic_cast<DataCurve *>(g->curve(0))->table();
        auto *reader = new DataPickerTool(g, mw, DataPickerTool::Display);
        g->setActiveTool(reader);
        reader->selectPoint(g->curve(0), 1);
        QWidget *popup = reader->infoPopupWidget();
        check234(popup && popup->isVisible(), "234y: popup of the point");
        mw->activateSubWindow(t);
        QCoreApplication::processEvents();
        check234(popup && !popup->isVisible(), "234y: popup in front of the worksheet");
        t->setCell(1, 1, 4.5);
        mw->activateSubWindow(g->multiLayerParent());
        QCoreApplication::processEvents();
        check234(popup && popup->isVisible() && reader->dataInfoText().contains(QLatin1String("4.5")),
                 "234y: popup after the return to the graph: " + reader->dataInfoText());
        g->disableTools();
        mw->setUiStyle(style, false);
        mw->setVisible(shown);
    }

    // 234z: a tool from the menu ends Zoom In; every click for the tool could zoom the axes
    {
        Graph *g = graph234(mw, 1.0, 1.0, { 2, 4, 3, 6, 5 });
        g->zoom(true);
        g->setActiveTool(new TranslateCurveTool(g, mw, TranslateCurveTool::Horizontal));
        check234(!g->zoomOn() && g->activeTool(), "234z: Zoom In stays on during Translate");
        g->disableTools();
    }

    // 234aa: a Grouped Box Plot of more than 16 groups put all values into one box without a word
    {
        const auto boxes = [&](int groups, int perGroup, bool text) {
            Table *t = mw->newTable(mw->generateUniqueName(QStringLiteral("Lots234")),
                                    groups * perGroup, 2);
            if (text)
                t->column(0)->setColumnMode(SciDAVis::ColumnMode::Text);
            for (int r = 0; r < groups * perGroup; ++r) {
                if (text)
                    t->column(0)->setTextAt(r, QStringLiteral("lot %1").arg(r % groups + 1));
                else
                    t->setCell(r, 0, 0.5 * (r % groups));
                t->setCell(r, 1, r % groups + 0.1 * (r / groups));
            }
            mw->activateSubWindow(t);
            t->deselectAll();
            mw->statusBar()->clearMessage();
            mw->plotGroupedBox();
            auto *ml = qobject_cast<MultiLayer *>(mw->activeWindow());
            return ml && ml->activeGraph() ? ml->activeGraph()->curves() : -1;
        };
        const auto message = [&]() { return mw->statusBar()->currentMessage(); };
        int n = boxes(17, 4, true);
        check234(n == 17 && message().isEmpty(), QStringLiteral("234aa: 17 names, boxes: %1").arg(n));
        n = boxes(20, 3, false);
        check234(n == 20 && message().isEmpty(), QStringLiteral("234aa: 20 numbers, boxes: %1").arg(n));
        n = boxes(30, 1, false); // the X values of a curve
        check234(n == 1 && message().contains(QLatin1String("30")),
                 QStringLiteral("234aa: 30 X values, boxes: %1, ").arg(n) + message());
        n = boxes(120, 2, true);
        check234(n == 1 && message().contains(QLatin1String("120")),
                 QStringLiteral("234aa: 120 names, boxes: %1, ").arg(n) + message());
    }

    // 234ab: values far from zero with a small spread, 101325.4 +- 0.5: the texts said 1.0133e+05
    {
        const QVector<double> ys { 101325.4, 101326.1, 101324.9, 101325.7, 101325.2, 101326.3 };
        const auto digitsLost = [](const QString &text) {
            return text.contains(QLatin1String("e+05")) || !text.contains(QLatin1String("10132"));
        };
        Graph *g = graph234(mw, 1.0, 1.0, ys);
        Table *t = dynamic_cast<DataCurve *>(g->curve(0))->table();
        RoiGadgetTool *roi = RoiGadgetTool::attachGadget(mw, g, RoiGadgetTool::RegionStats);
        roi->setRoiRect(QRectF(0.0, 101300.0, 10.0, 50.0));
        check234(roi->summaryText().contains(QLatin1String("101325.6"))
                         && roi->summaryText().contains(QLatin1String("101324.9")),
                 "234ab: Region Stats: " + roi->summaryText());
        g->disableTools();

        QString shown;
        const auto link = QObject::connect(t, &TableView::selectionStatsChanged,
                                           [&shown](const QString &s) { shown = s; });
        mw->activateSubWindow(t);
        t->deselectAll();
        t->setCellsSelected(0, 1, 5, 1);
        QCoreApplication::processEvents();
        QObject::disconnect(link);
        LocaleGuard234 loc("en_US");
        check234(!digitsLost(shown), "234ab: selected cells: " + shown);

        const bool log = mw->writeFitResultsToLog;
        mw->writeFitResultsToLog = true;
        const QString before = mw->logInfo;
        const auto res = GraphStatsAndSurfaceFit::runTTest(
                mw, t, t->colName(1), QString(), GraphStatsAndSurfaceFit::TTestOneSample);
        mw->writeFitResultsToLog = log;
        const QString added = mw->logInfo.mid(before.size());
        check234(res.valid && added.contains(QLatin1String("Mean=101325.6"))
                         && added.contains(QLatin1String("CI=[101325.04, 101326.16]")),
                 "234ab: log of the t test: " + added);
        check234(res.resultTable && !digitsLost(res.resultTable->column(4)->textAt(1)),
                 "234ab: confidence interval: "
                         + (res.resultTable ? res.resultTable->column(4)->textAt(1) : QString()));
    }

    // 234ac: words that one tool translates in its own way keep their meaning in all others
    {
        ToriGraphFullJapaneseTranslator t;
        const struct { const char *context, *text, *ja; } words[] = {
            { "NonLinearFit", "Value", "値" },
            { "GraphStatsAndSurfaceFit", "Value", "測定値" },
            { "FitResultTable", "Error", "標準誤差" },
            { "ApplicationWindow", "Error", "エラー" },
            { "GraphMiniToolbar", "Mask", "マスク" },
            { "OriginGadgets", "Mask", "マスク確定" },
            { "LayerDialog", "Custom", "カスタム" },
            { "FitDialog", "Built-in", "組み込みモデル" },
        };
        for (const auto &w : words)
            check234(t.translate(w.context, w.text) == QString::fromUtf8(w.ja),
                     QStringLiteral("234ac: %1 in %2: ").arg(QLatin1String(w.text), QLatin1String(w.context))
                             + t.translate(w.context, w.text));
    }

    if (g234Failures == 0)
        std::cout << "[PASS] Suite 234 passed.\n";
    return g234Failures == 0 ? 0 : 1;
}
