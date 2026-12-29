/***************************************************************************
    File                 : ole_test_suites_249.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 249: analyses, tables and import (review round 12).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Table.h"
#include "core/column/Column.h"
#include "core/datatypes/String2DateTimeFilter.h"
#include "future/table/AsciiTableImportFilter.h"
#include "future/table/future_Table.h"

#include <QElapsedTimer>
#include <QTemporaryDir>

#include <cmath>
#include <functional>
#include <memory>

namespace {
int g249Failures = 0;

void check249(bool ok, const QString &what)
{
    if (ok)
        return;
    ++g249Failures;
    std::cerr << "Suite 249 FAIL: " << what.toStdString() << std::endl;
}

void pump249(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

//! A hidden application window in the given language, deleted without questions.
struct Win249
{
    ApplicationWindow *w;
    QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    bool prevQuit = QApplication::quitOnLastWindowClosed();
    explicit Win249(const QString &lang) : w(new ApplicationWindow())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        w->setHeadlessMode(true);
        w->setAttribute(Qt::WA_DontShowOnScreen, true);
        w->applyUserSettings();
        w->switchToLanguage(lang);
        w->resize(1100, 760);
        w->show();
        pump249();
    }
    ~Win249()
    {
        w->savedProject();
        w->setOleEmbeddedMode(true);
        delete w;
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuit);
    }
};

//! A text file read as File > Open and drag & drop read it.
struct Read249
{
    AsciiTableImportFilter::ImportReport report;
    std::unique_ptr<future::Table> table;
    explicit Read249(const QString &text, const QString &file = QStringLiteral("t.csv"))
        : table(AsciiTableImportFilter::importDroppedTextData(text.toUtf8(), QStringLiteral("t"),
                                                              file, &report))
    {
    }
    //! "name[unit],..." of the columns; the long name if there is one
    QString names() const
    {
        QStringList out;
        for (int c = 0; table && c < table->columnCount(); ++c) {
            const Column *col = table->column(c);
            const QString name = col->longName().isEmpty() ? col->name() : col->longName();
            out << name + QLatin1Char('[') + col->units() + QLatin1Char(']');
        }
        return out.join(QLatin1Char(','));
    }
    //! The number in a cell, NaN for an empty cell or a text column
    double at(int col, int row) const
    {
        const Column *c = table ? table->column(col) : nullptr;
        return c && c->columnMode() == SciDAVis::ColumnMode::Numeric && row < c->rowCount()
                        && !c->isInvalid(row)
                ? c->valueAt(row)
                : std::nan("");
    }
};

//! 249a: numbers with thousands separators (R12-batchcsv-1)
void checkGrouped249()
{
    for (int step : { 11, 40 }) { // 9 % and 74 % of the values are 1,000 or more
        QString quoted = QStringLiteral("Time (s),Load (N)\n");
        QString german = QStringLiteral("Zeit (s);Kraft (N)\n");
        for (int k = 0; k < 100; ++k) {
            const QString load = QLocale(QLocale::English).toString(k * step + 0.5, 'f', 1);
            QString swapped = load;
            swapped.replace(',', '_').replace('.', ',').replace('_', '.');
            quoted += QStringLiteral("%1,\"%2\"\n").arg(k * 0.5, 0, 'f', 1).arg(load);
            german += QStringLiteral("%1,5;%2\n").arg(k).arg(swapped);
        }
        for (const QString &text : { quoted, german }) {
            const Read249 r(text);
            bool ok = r.table && r.table->rowCount() == 100;
            for (int k = 0; ok && k < 100; ++k)
                ok = std::fabs(r.at(1, k) - (k * step + 0.5)) < 1e-9;
            check249(ok && r.report.nonNumericCells == 0,
                     QStringLiteral("249a: %1: %2 ... %3")
                             .arg(text.left(12))
                             .arg(r.at(1, 1))
                             .arg(r.at(1, 99)));
        }
    }
    // decimal commas with three digits are not multiplied by 1000 (R13-regr12data-1)
    for (const char *text : { "No\tm\td\n1.1\t12,345\t0,512\n1.2\t13,345\t0,612\n1.3\t14,021\t1,012\n",
                              "Tag;mm;N\n01.03;12,345;100,125\n02.03;13,345;101,125\n",
                              "N\tmm\n1\t1\n2\t2,345\n3\t3,345\n4\t4\n" }) {
        const Read249 r(QString::fromLatin1(text), QStringLiteral("t.txt"));
        check249(r.table && !(r.at(1, 0) > 1000) && !(r.at(1, 1) > 1000),
                 QStringLiteral("249a: decimal comma read as %1").arg(r.at(1, 1)));
    }
    // an empty cell, a word and an unclear "1,520" stay empty; the numbers keep their rows
    QString rows = QStringLiteral("t\tn\n");
    for (int k = 0; k < 40; ++k) {
        rows += QString::number(k) + QLatin1Char('\t')
                + (k == 3         ? QString()
                           : k == 4 ? QStringLiteral("1,520")
                           : k == 9 ? QStringLiteral("over")
                                    : QString::number(1500 + k))
                + QLatin1Char('\n');
    }
    const Read249 r(rows, QStringLiteral("t.txt"));
    bool ok = r.report.nonNumericCells == 2 && r.report.missingCells == 1;
    for (int k = 0; ok && k < 40; ++k) {
        const double v = r.at(1, k);
        ok = (k == 3 || k == 4 || k == 9) ? std::isnan(v) : v == 1500 + k;
    }
    check249(ok, "249a: unclear cells: " + AsciiTableImportFilter::describeImportReport(r.report));
}

//! 249b: metadata lines with numbers above the names (R12-batchcsv-2, -3), a first table left
//! out (lead-2), and a "##" header line (R12-batchcsv-5)
void checkNames249(const QString &lang)
{
    QString curve, pairs;
    for (int k = 0; k < 30; ++k) {
        curve += QStringLiteral("%1,%2,%3\n").arg(k).arg(k * 0.25).arg(k * 3);
        pairs += QStringLiteral("%1,%2\n").arg(k).arg(k * 2);
    }
    const struct
    {
        const char *above;
        const char *names;
    } cases[] = {
        { "Sample,A\nWidth,12.5,Thickness,1.02\nGauge,50,Area,12.75\nRate,1.0,Temp,25\n"
          "Time,Stroke,Force\ns,mm,N\n",
          "Time[s],Stroke[mm],Force[N]" },
        { "Scan range,5.0,90.0\nAngle,Intensity,ESD\n", "Angle[],Intensity[],ESD[]" },
        { "Temp,300,400\ns,MPa,MPa\n", "Temp[s],300[MPa],400[MPa]" },
        { "#INST:x\n#\n##Temp./K,Time/min,DSC\n", "Temp./K[],Time/min[],DSC[]" },
    };
    for (const auto &c : cases) {
        const Read249 r(QString::fromUtf8(c.above) + curve);
        check249(r.names() == QLatin1String(c.names) && r.table && r.table->rowCount() == 30
                         && r.at(2, 29) == 87.0,
                 QStringLiteral("249b: ") + QString::fromUtf8(c.above).left(16) + " -> " + r.names());
    }
    const Read249 r(QStringLiteral("Time,Load\ns,N\n0,1\n1,2\n\nTime,Disp\ns,mm\n") + pairs);
    const QString summary = AsciiTableImportFilter::describeImportReport(r.report);
    check249(r.names() == QLatin1String("Time[s],Disp[mm]") && r.table->rowCount() == 30
                     && summary.contains(lang == QLatin1String("ja")
                                                 ? QStringLiteral("表より上の数値の行 2 行")
                                                 : QStringLiteral("2 row(s) of numbers above")),
             "249b: first table (" + lang + "): " + summary);
}

//! 249c: texts with a '#' at the start of a line in the exported file (R12-batchcsv-4)
void checkHashExport249(ApplicationWindow *w)
{
    QTemporaryDir dir;
    const QStringList labels = { "#A", "# 2", "T6" };
    Table *t = w->newTable(3, 2);
    t->column(0)->setColumnMode(SciDAVis::ColumnMode::Text);
    t->column(0)->replaceTexts(0, labels);
    t->column(1)->replaceValues(0, { 1.5, 2.5, 3.5 });
    for (const QString &sep : { QStringLiteral(","), QStringLiteral("\t"), QStringLiteral(" ") }) {
        const QString path = dir.filePath(QStringLiteral("out.txt"));
        check249(t->exportASCII(path, sep, true), "249c: export");
        QFile f(path);
        f.open(QIODevice::ReadOnly);
        const Read249 r(QString::fromUtf8(f.readAll()), path);
        QStringList back;
        for (int k = 0; r.table && k < r.table->rowCount(); ++k)
            back << r.table->column(0)->textAt(k);
        check249(back == labels && r.at(1, 2) == 3.5,
                 "249c: '" + sep + "': " + back.join(QLatin1Char('|')));
    }
}

//! 249d: "03/13/2026" shows that the month comes first in the whole column (lead-3)
void checkMonthFirst249()
{
    const struct
    {
        QStringList cells;
        const char *format;
        const char *first;
    } cases[] = {
        { { "03/04/2026", "", "03/13/2026" }, "yyyy-MM-dd hh:mm:ss.zzz", "2026-03-04" },
        { { "03/04/2026", "13/04/2026" }, "yyyy-MM-dd hh:mm:ss.zzz", "2026-04-03" },
        { { "03/04/2026", "05/06/2026" }, "yyyy-MM-dd hh:mm:ss.zzz", "2026-04-03" },
        { { "03/04/2026", "03/13/2026" }, "dd/MM/yyyy", "2026-04-03" }, // the format decides
    };
    for (const auto &c : cases) {
        Column source(QStringLiteral("d"), c.cells);
        String2DateTimeFilter filter{ QString::fromLatin1(c.format) };
        filter.input(0, &source);
        const QString got = filter.dateTimeAt(0).toString(QStringLiteral("yyyy-MM-dd"));
        check249(got == QLatin1String(c.first), "249d: " + c.cells.join(' ') + " -> " + got);
    }
}

//! 249e: "1.096" beside decimal commas is 1096, not 1.096 (R14-regr13-1): opened files and paste
void checkPointGroups249(ApplicationWindow *w)
{
    const QLocale de(QLocale::German);
    QString two = QStringLiteral("Kraft (N);Weg (mm)\n");
    QString three = QStringLiteral("Zeit (s);Kraft (N);Weg (mm)\n");
    QString cells;
    for (int k = 0; k < 60; ++k) {
        const QString row = de.toString(137 * k) + ';' + de.toString(0.02 * k, 'f', 2) + '\n';
        two += row;
        three += de.toString(0.1 * k, 'f', 1) + ';' + row;
        cells += row;
    }
    QString tabs = two;
    tabs.replace(';', '\t');
    cells.replace(';', '\t');
    auto check = [](const char *what, int rows, const std::function<double(int)> &force) {
        for (int k = 0; k < rows; ++k) {
            if (force(k) != 137 * k) {
                check249(false, QStringLiteral("249e: %1: row %2 is %3").arg(what).arg(k + 1).arg(
                                        force(k)));
                return;
            }
        }
    };
    const Read249 r2(two), r3(three), rt(tabs, QStringLiteral("t.txt"));
    check249(r2.table && r2.table->columnCount() == 2 && r2.table->rowCount() == 60
                     && r3.table && r3.table->columnCount() == 3 && r3.table->rowCount() == 60
                     && std::fabs(r2.at(1, 59) - 1.18) < 1e-9
                     && std::fabs(r3.at(2, 59) - 1.18) < 1e-9 && r3.at(0, 5) == 0.5,
             "249e: columns and rows");
    check("two columns", 60, [&](int k) { return r2.at(0, k); });
    check("three columns", 60, [&](int k) { return r3.at(1, k); });
    check("TAB file", 60, [&](int k) { return rt.at(0, k); });
    Table *t = w->newTable(QStringLiteral("paste249"), 60, 2);
    check249(t->pasteText(cells), "249e: paste");
    check("paste", 60, [&](int k) { return t->column(0)->valueAt(k); });
    check249(std::fabs(t->column(1)->valueAt(59) - 1.18) < 1e-9, "249e: pasted decimal commas");
    // one mistyped comma does not turn 1.234 into 1234
    t->pasteText(QStringLiteral("1.234\t1\n1.345\t1,5\n1.456\t2\n"));
    check249(t->column(0)->valueAt(0) == 1.234, "249e: one comma");
    // a column that stays a text column keeps the texts as they are
    t->setNumRows(61);
    t->setColumnType(0, SciDAVis::ColumnMode::Text);
    t->setText(60, 0, QStringLiteral("note"));
    t->pasteText(cells);
    check249(t->text(8, 0) == QLatin1String("1.096"), "249e: text column: " + t->text(8, 0));
    w->closeWindow(t);
}
} // namespace

int runSuite249ReviewCalculations(ApplicationWindow *mw)
{
    g249Failures = 0;
    if (!mw)
        return 1;
    for (const QString &lang : { QStringLiteral("en"), QStringLiteral("ja") }) {
        Win249 win(lang);
        checkGrouped249();
        checkNames249(lang);
        checkHashExport249(win.w);
        checkMonthFirst249();
        checkPointGroups249(win.w);
    }
    if (g249Failures == 0)
        std::cout << "[PASS] Suite 249 passed.\n";
    return g249Failures == 0 ? 0 : 1;
}
