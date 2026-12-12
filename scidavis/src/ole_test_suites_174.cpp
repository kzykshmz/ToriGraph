/***************************************************************************
    File                 : ole_test_suites_174.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 174: Origin date columns and column
                           formulas on .opj / .opju import (R5E-01, R5E-02, R6I-01..03, R7R-01,
                           R8W-01).
 ***************************************************************************/

// 174a .opju (XML, written to a temp file): Date / DateTime cells are Origin date values. They
//      were written to a numeric column and converted with the 1970-01-01 base (the year 8682),
//      and then read with 2440588 as 1970-01-01 (one day early). Origin's date value (@DSP=0) is
//      the astronomical Julian day minus 0.5, days starting at midnight (OriginLab "Date and Time
//      in Origin", FAQ-936, LabTalk date()): 2450975.890984 = 1998-06-11 21:23:01,
//      2456721 = 2014-03-05 00:00, 2440587 = 1970-01-01 00:00, date(1/1/2000) = 2451544.
//      Time cells stay a fraction of a day.
// 174b .opju column formulas in Origin's LabTalk (Col(B)*10, data(1,5), normal(3)) were evaluated
//      on import (automatic recalculation): the columns ToriGraph cannot parse were emptied and
//      the random column got new numbers. The sheet now keeps automatic recalculation off, the
//      file's values and the formulas stay; editing a source cell does not recalculate; a manual
//      recalculation still evaluates a formula ToriGraph understands. A sheet without formulas
//      keeps automatic recalculation on as before.
// 174c .opj (test/Histo.opj, test/USstates.opj): every formula column keeps the values liborigin
//      reads from the file, the sheet keeps automatic recalculation off, and every Date column
//      shows the date of the Julian day liborigin reads (none of the two files has one today;
//      the check is reported as skipped then).
// 174d R6I-02: the sheet keeps its imported Origin formulas pending. syncRecalcMenuState(), the
//      Recalculation menus' aboutToShow and app.set_recalc_mode auto turned automatic
//      recalculation back on for every sheet and evaluated the formulas, emptying C, D and E. Now
//      they keep the file's values, also after the project is saved and opened again; a sheet
//      without formulas follows the mode; once the sheet has no formula left the mark goes.
// 174e R6I-03: an axis plotting a Date column took Origin's from / to as they are, half a day
//      before the curves (which sit at the astronomical Julian day); now from / to + 0.5.
//      R7R-01: an axis plotting a Time column (a fraction of a day, written as that time on
//      1970-01-01) kept Origin's 0.25 .. 0.75 while the curve sat at 2440587.x, so every point
//      fell outside it. Date, DateTime and Time .opju axes now end at the curve's first / last
//      point; the .opj conversion (ImportOPJ::axisPlotRange) is checked on a built
//      Origin::GraphAxis, as no .opj sample has a Time axis.
//      R8W-01: .opj chose the conversion from the tick labels alone: a numeric column shown with
//      Time / Date labels was moved to 2440587.x while the curve kept 0.25, and a Time / Date
//      column with numeric labels was not converted. ImportOPJ::layerAxisKind now takes the kind
//      from the column the layer's first worksheet curve plots (built Origin::SpreadSheet /
//      GraphLayer), on X and Y; the tick labels only without such a column.

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "ImportOPJU.h"
#include "PythonAutomationServer.h"
#include "RecalcEngine.h"
#include "Table.h"
#include "core/column/Column.h"
#include "future/core/datatypes/DateTime2StringFilter.h"
#include "future/core/datatypes/NumericDateTimeBaseFilter.h"
#ifdef ORIGIN_IMPORT
#include "importOPJ.h"
#endif

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QMenu>
#include <QTemporaryDir>

#include <qwt_plot_curve.h>
#include <qwt_scale_div.h>

#include <cmath>
#include <iostream>

namespace {

int g174Failures = 0;

#define CHECK174(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] " << msg << " (line " << __LINE__ << ")" << std::endl;            \
            ++g174Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractiveGuard174
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractiveGuard174()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractiveGuard174()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppWinGuard174
{
    ApplicationWindow *win = nullptr;
    RecalcManager::RecalcMode prevMode = RecalcManager::Auto;
    explicit AppWinGuard174(ApplicationWindow *w) : win(w)
    {
        win->setHeadlessMode(true);
        win->applyUserSettings();
        win->confirmCloseTable = false;
        win->confirmCloseMatrix = false;
        win->confirmClosePlot2D = false;
        win->confirmClosePlot3D = false;
        win->confirmCloseFolder = false;
        win->confirmCloseNotes = false;
        // the bug needs automatic recalculation (the default mode)
        if (RecalcManager *rm = RecalcManager::instance(win)) {
            prevMode = rm->recalcMode();
            rm->setRecalcMode(RecalcManager::Auto);
        }
    }
    ~AppWinGuard174()
    {
        if (win) {
            if (RecalcManager *rm = RecalcManager::instance(win))
                rm->setRecalcMode(prevMode);
            win->savedProject();
            win->setOleEmbeddedMode(true);
            delete win;
            QCoreApplication::processEvents();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        }
    }
    ApplicationWindow *operator->() const { return win; }
    operator ApplicationWindow *() const { return win; }
};

QString sourceFile174(const QString &rel)
{
#ifdef TORIGRAPH_SOURCE_DIR
    return QDir(QStringLiteral(TORIGRAPH_SOURCE_DIR)).filePath(rel);
#else
    const QStringList bases = {
        QCoreApplication::applicationDirPath() + QStringLiteral("/../.."),
        QCoreApplication::applicationDirPath() + QStringLiteral("/../../.."),
        QDir::currentPath(),
        QDir::currentPath() + QStringLiteral("/.."),
    };
    for (const QString &base : bases) {
        const QString cand = QDir(base).filePath(rel);
        if (QFileInfo::exists(cand))
            return cand;
    }
    return QDir(QCoreApplication::applicationDirPath() + QStringLiteral("/../..")).filePath(rel);
#endif
}

// The date / time an Origin date value (astronomical Julian day - 0.5) stands for (wall clock,
// no time zone).
QDateTime wallFromJulian174(double jd)
{
    return QDateTime(QDate(1970, 1, 1), QTime(0, 0), Qt::UTC)
            .addMSecs(std::llround((jd - 2440587.0) * 86400000.0));
}

bool sameWall174(const QDateTime &got, const QDateTime &want)
{
    return got.isValid() && got.date() == want.date() && got.time() == want.time();
}

std::string wallStr174(const QDateTime &dt)
{
    return dt.isValid() ? QString(dt.date().toString(Qt::ISODate) + QLatin1Char(' ')
                                  + dt.time().toString(QStringLiteral("HH:mm:ss.zzz")))
                                  .toStdString()
                        : std::string("(invalid)");
}

// Minimal STORE-only ZIP (as Suite 114).
QByteArray makeStoreZip174(const QString &name, const QByteArray &payload)
{
    auto crc32 = [](const QByteArray &data) -> quint32 {
        quint32 c = 0xFFFFFFFFu;
        for (unsigned char b : data) {
            c ^= b;
            for (int k = 0; k < 8; ++k)
                c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        }
        return ~c;
    };
    auto u16 = [](QByteArray &out, quint16 v) {
        out.append(char(v & 0xFF));
        out.append(char((v >> 8) & 0xFF));
    };
    auto u32 = [](QByteArray &out, quint32 v) {
        for (int s = 0; s < 32; s += 8)
            out.append(char((v >> s) & 0xFF));
    };
    const QByteArray nameBytes = name.toUtf8();
    const quint32 crc = crc32(payload);
    QByteArray out;
    u32(out, 0x04034B50u);
    u16(out, 20);
    u16(out, 0);
    u16(out, 0);
    u16(out, 0);
    u16(out, 0);
    u32(out, crc);
    u32(out, quint32(payload.size()));
    u32(out, quint32(payload.size()));
    u16(out, quint16(nameBytes.size()));
    u16(out, 0);
    out.append(nameBytes);
    out.append(payload);
    QByteArray cd;
    u32(cd, 0x02014B50u);
    u16(cd, 20); // version made by
    u16(cd, 20); // version needed
    u16(cd, 0);  // flags
    u16(cd, 0);  // STORE
    u16(cd, 0);  // time
    u16(cd, 0);  // date
    u32(cd, crc);
    u32(cd, quint32(payload.size()));
    u32(cd, quint32(payload.size()));
    u16(cd, quint16(nameBytes.size()));
    u16(cd, 0); // extra
    u16(cd, 0); // comment
    u16(cd, 0); // disk
    u16(cd, 0); // internal attributes
    u32(cd, 0); // external attributes
    u32(cd, 0); // local header offset
    cd.append(nameBytes);
    const quint32 cdOffset = quint32(out.size());
    out.append(cd);
    u32(out, 0x06054B50u);
    u16(out, 0);
    u16(out, 0);
    u16(out, 1);
    u16(out, 1);
    u32(out, quint32(cd.size()));
    u32(out, cdOffset);
    u16(out, 0);
    return out;
}

int colIndex174(Table *t, const QString &name)
{
    for (int c = 0; t && c < t->numCols(); ++c) {
        if (t->column(c) && t->column(c)->name() == name)
            return c;
    }
    return -1;
}

} // namespace

int runSuite174OriginDateAndFormulaImport(ApplicationWindow *mw)
{
    std::cout << "[INFO] Suite 174: runSuite174OriginDateAndFormulaImport\n";
    (void)mw;
    g174Failures = 0;
    NonInteractiveGuard174 niGuard;
    QTemporaryDir tmp;
    CHECK174(tmp.isValid(), "174: temp dir");

    const QString opjuPath = tmp.filePath(QStringLiteral("dates174.opju"));
    // ---------------- 174a / 174b: .opju ----------------
    {
        const QByteArray xml = QByteArray(
                "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                "<OriginProject name=\"P174\">\n"
                "  <Spreadsheet name=\"Book174\">\n"
                "    <Column name=\"A\" type=\"X\" dataType=\"date\"><Data>"
                "<Cell>2450975.890984</Cell><Cell>2456721</Cell><Cell>2440587</Cell></Data></Column>\n"
                "    <Column name=\"B\" type=\"Y\"><Data>"
                "<Cell>1</Cell><Cell>2</Cell><Cell>3</Cell></Data></Column>\n"
                "    <Column name=\"C\" type=\"Y\" formula=\"Col(B)*10\"><Data>"
                "<Cell>10</Cell><Cell>20</Cell><Cell>30</Cell></Data></Column>\n"
                "    <Column name=\"D\" type=\"Y\" formula=\"data(1,5)\"><Data>"
                "<Cell>1</Cell><Cell>2</Cell><Cell>3</Cell></Data></Column>\n"
                "    <Column name=\"E\" type=\"Y\" formula=\"normal(3)\"><Data>"
                "<Cell>0.25</Cell><Cell>-1.5</Cell><Cell>0.75</Cell></Data></Column>\n"
                "    <Column name=\"F\" type=\"Y\" formula=\"col(B)*2\"><Data>"
                "<Cell>7</Cell><Cell>7</Cell><Cell>7</Cell></Data></Column>\n"
                "    <Column name=\"G\" type=\"Y\" dataType=\"datetime\"><Data>"
                "<Cell>2459580.25</Cell><Cell>2440587</Cell><Cell>2451543.5</Cell></Data></Column>\n"
                "    <Column name=\"H\" type=\"Y\" dataType=\"time\"><Data>"
                "<Cell>0.5</Cell><Cell>0.25</Cell><Cell>0.75</Cell></Data></Column>\n"
                "  </Spreadsheet>\n"
                "  <Spreadsheet name=\"Plain174\">\n"
                "    <Column name=\"A\" type=\"X\"><Data><Cell>1</Cell><Cell>2</Cell></Data></Column>\n"
                "    <Column name=\"B\" type=\"Y\"><Data><Cell>3</Cell><Cell>4</Cell></Data></Column>\n"
                "  </Spreadsheet>\n"
                "</OriginProject>\n");
        QFile f(opjuPath);
        CHECK174(f.open(QIODevice::WriteOnly | QIODevice::Truncate), "174a: cannot write .opju");
        f.write(makeStoreZip174(QStringLiteral("Project.xml"), xml));
        f.close();

        AppWinGuard174 app(new ApplicationWindow());
        QString err;
        const bool ok = ImportOPJU::importFile(app, opjuPath, &err);
        QCoreApplication::processEvents();
        CHECK174(ok, "174a: ImportOPJU failed: " << err.toStdString());
        Table *t = app->table(QStringLiteral("Book174"));
        CHECK174(t != nullptr, "174a: Book174 missing");
        if (t) {
            // 174a: Date column A
            const int a = colIndex174(t, QStringLiteral("A"));
            CHECK174(a >= 0 && t->column(a)->columnMode() == SciDAVis::ColumnMode::DateTime,
                     "174a: column A is not a date/time column");
            if (a >= 0) {
                // OriginLab's own examples (the first one rounded to the second)
                const QDateTime want[] = {
                    QDateTime(QDate(1998, 6, 11), QTime(21, 23, 1), Qt::UTC),
                    QDateTime(QDate(2014, 3, 5), QTime(0, 0), Qt::UTC),
                    QDateTime(QDate(1970, 1, 1), QTime(0, 0), Qt::UTC),
                };
                const char *const src[] = { "2450975.890984", "2456721", "2440587" };
                for (int r = 0; r < 3; ++r) {
                    const QDateTime got = t->column(a)->dateTimeAt(r);
                    const QDateTime gotWall(got.date(), got.time(), Qt::UTC);
                    const qint64 diffMs = got.isValid() ? gotWall.msecsTo(want[r]) : 1LL << 40;
                    CHECK174(std::llabs(diffMs) <= 1000,
                             "174a: A row " << r << " (" << src[r] << ") is " << wallStr174(got)
                                            << ", expected " << wallStr174(want[r]));
                }
            }
            // DateTime column G
            const int g = colIndex174(t, QStringLiteral("G"));
            CHECK174(g >= 0 && t->column(g)->columnMode() == SciDAVis::ColumnMode::DateTime,
                     "174a: column G is not a date/time column");
            if (g >= 0) {
                const QDateTime want0(QDate(2022, 1, 1), QTime(6, 0), Qt::UTC);
                CHECK174(sameWall174(t->column(g)->dateTimeAt(0), want0),
                         "174a: G row 0 (2459580.25) is "
                                 << wallStr174(t->column(g)->dateTimeAt(0))
                                 << ", expected 2022-01-01 06:00");
                const QDateTime want2(QDate(1999, 12, 31), QTime(12, 0), Qt::UTC);
                CHECK174(sameWall174(t->column(g)->dateTimeAt(2), want2),
                         "174a: G row 2 (2451543.5) is "
                                 << wallStr174(t->column(g)->dateTimeAt(2))
                                 << ", expected 1999-12-31 12:00");
                const double jd[] = { 2459580.25, 2440587.0, 2451543.5 };
                for (int r = 0; r < 3; ++r) {
                    const QDateTime got = t->column(g)->dateTimeAt(r);
                    CHECK174(sameWall174(got, wallFromJulian174(jd[r])),
                             "174a: G row " << r << " is " << wallStr174(got) << ", expected "
                                            << wallStr174(wallFromJulian174(jd[r])));
                }
            }
            // Time column H: a fraction of a day, unchanged
            const int h = colIndex174(t, QStringLiteral("H"));
            CHECK174(h >= 0 && t->column(h)->columnMode() == SciDAVis::ColumnMode::DateTime,
                     "174a: column H is not a date/time column");
            if (h >= 0) {
                const QTime want[] = { QTime(12, 0), QTime(6, 0), QTime(18, 0) };
                for (int r = 0; r < 3; ++r) {
                    const QDateTime got = t->column(h)->dateTimeAt(r);
                    CHECK174(got.isValid() && got.time() == want[r],
                             "174a: H row " << r << " is " << wallStr174(got) << ", expected "
                                            << want[r].toString().toStdString());
                }
            }

            // 174b: formulas and the file's values
            CHECK174(!t->autoRecalcFormulas(),
                     "174b: the sheet with Origin formulas has automatic recalculation on");
            struct Expect
            {
                const char *col;
                const char *formula;
                double v[3];
            };
            const Expect ex[] = { { "C", "Col(B)*10", { 10, 20, 30 } },
                                  { "D", "data(1,5)", { 1, 2, 3 } },
                                  { "E", "normal(3)", { 0.25, -1.5, 0.75 } },
                                  { "F", "col(B)*2", { 7, 7, 7 } } };
            for (const Expect &e : ex) {
                const int c = colIndex174(t, QString::fromLatin1(e.col));
                CHECK174(c >= 0, "174b: column " << e.col << " missing");
                if (c < 0)
                    continue;
                Column *col = t->column(c);
                CHECK174(col->formula(0) == QString::fromLatin1(e.formula),
                         "174b: column " << e.col << " formula is '"
                                         << col->formula(0).toStdString() << "'");
                for (int r = 0; r < 3; ++r) {
                    CHECK174(!col->isInvalid(r) && col->valueAt(r) == e.v[r],
                             "174b: column " << e.col << " row " << r << " is "
                                             << (col->isInvalid(r) ? std::string("empty")
                                                                   : std::to_string(col->valueAt(r)))
                                             << ", file value " << e.v[r]);
                }
            }
            // editing a source cell does not evaluate the imported formulas
            const int b = colIndex174(t, QStringLiteral("B"));
            const int c = colIndex174(t, QStringLiteral("C"));
            const int fcol = colIndex174(t, QStringLiteral("F"));
            if (b >= 0 && c >= 0 && fcol >= 0) {
                t->setCell(0, b, 5.0);
                QCoreApplication::processEvents();
                CHECK174(!t->column(c)->isInvalid(0) && t->column(c)->valueAt(0) == 10.0,
                         "174b: editing B emptied / recalculated column C");
                CHECK174(t->column(fcol)->valueAt(0) == 7.0,
                         "174b: editing B recalculated column F automatically");
                // a manual recalculation still evaluates a formula ToriGraph understands
                t->recalculate(fcol, false);
                QCoreApplication::processEvents();
                CHECK174(t->column(fcol)->valueAt(0) == 10.0 && t->column(fcol)->valueAt(1) == 4.0
                                 && t->column(fcol)->valueAt(2) == 6.0,
                         "174b: manual recalculation of F gave " << t->column(fcol)->valueAt(0)
                                                                 << ", "
                                                                 << t->column(fcol)->valueAt(1)
                                                                 << ", "
                                                                 << t->column(fcol)->valueAt(2));
            }
        }
        Table *plain = app->table(QStringLiteral("Plain174"));
        CHECK174(plain != nullptr, "174b: Plain174 missing");
        if (plain)
            CHECK174(plain->autoRecalcFormulas(),
                     "174b: a sheet without formulas lost automatic recalculation");
    }

    // ---------------- 174c: .opj ----------------
#ifdef ORIGIN_IMPORT
    for (const QString &rel : { QStringLiteral("test/Histo.opj"), QStringLiteral("test/USstates.opj") }) {
        const QString path = sourceFile174(rel);
        if (!QFileInfo::exists(path)) {
            std::cout << "[INFO] 174c: " << rel.toStdString() << " not found, skipped\n";
            continue;
        }
        OriginFile opj(QDir::toNativeSeparators(path).toLocal8Bit().toStdString());
        CHECK174(opj.parse(), "174c: liborigin cannot parse " << rel.toStdString());
        // the sheets importTables() makes, by table name
        QList<QPair<QString, Origin::SpreadSheet>> sheets;
        for (unsigned s = 0; s < opj.spreadCount(); ++s)
            sheets << qMakePair(QString::fromLocal8Bit(opj.spread(s).name.c_str()), opj.spread(s));
        for (unsigned e = 0; e < opj.excelCount(); ++e) {
            const Origin::Excel &wb = opj.excel(e);
            for (unsigned j = 0; j < wb.sheets.size(); ++j) {
                QString name = QString::fromLocal8Bit(wb.name.c_str());
                if (j > 0)
                    name += QStringLiteral("@%1").arg(j + 1);
                sheets << qMakePair(name, wb.sheets[j]);
            }
        }

        AppWinGuard174 app(new ApplicationWindow());
        ImportOPJ importer(app, path, QString());
        QCoreApplication::processEvents();
        CHECK174(importer.error() == 0, "174c: import of " << rel.toStdString() << " failed");

        int formulaCols = 0, formulaCells = 0, dateCols = 0, dateCells = 0;
        for (const auto &sh : sheets) {
            Table *t = app->table(sh.first);
            if (!t)
                continue;
            bool sheetHasFormula = false;
            const int nCols = std::min<int>(int(sh.second.columns.size()), t->numCols());
            for (int j = 0; j < nCols; ++j) {
                const Origin::SpreadColumn &oc = sh.second.columns[j];
                Column *col = t->column(j);
                const int nRows = std::min<int>(int(oc.data.size()), t->numRows());
                if (!oc.command.empty()) {
                    sheetHasFormula = true;
                    CHECK174(!col->formula(0).isEmpty(), "174c: " << rel.toStdString() << " "
                                                                  << sh.first.toStdString() << " col "
                                                                  << j << " lost its formula");
                    if (col->columnMode() != SciDAVis::ColumnMode::Numeric)
                        continue;
                    ++formulaCols;
                    for (int r = 0; r < nRows; ++r) {
                        if (oc.data[r].type() != Origin::variant::V_DOUBLE)
                            continue;
                        const double v = oc.data[r].as_double();
                        if (v == _ONAN || !std::isfinite(v))
                            continue;
                        ++formulaCells;
                        const double got = col->isInvalid(r) ? std::nan("") : col->valueAt(r);
                        CHECK174(got == v, "174c: " << rel.toStdString() << " "
                                                    << sh.first.toStdString() << " col " << j
                                                    << " (" << oc.command << ") row " << r
                                                    << " is " << got << ", file value " << v);
                    }
                }
                if (oc.valueType == Origin::Date) {
                    ++dateCols;
                    for (int r = 0; r < nRows; ++r) {
                        if (oc.data[r].type() != Origin::variant::V_DOUBLE)
                            continue;
                        const double v = oc.data[r].as_double();
                        if (v == _ONAN || !std::isfinite(v))
                            continue;
                        ++dateCells;
                        const QDateTime got = col->dateTimeAt(r);
                        CHECK174(sameWall174(got, wallFromJulian174(v)),
                                 "174c: " << rel.toStdString() << " " << sh.first.toStdString()
                                          << " date col " << j << " row " << r << " (JD " << v
                                          << ") is " << wallStr174(got) << ", expected "
                                          << wallStr174(wallFromJulian174(v)));
                    }
                }
            }
            if (sheetHasFormula)
                CHECK174(!t->autoRecalcFormulas(),
                         "174c: " << rel.toStdString() << " " << sh.first.toStdString()
                                  << " has Origin formulas but automatic recalculation on");
        }
        std::cout << "[INFO] 174c: " << rel.toStdString() << ": " << formulaCols
                  << " formula column(s), " << formulaCells << " cell(s) checked; " << dateCols
                  << " date column(s), " << dateCells << " cell(s) checked\n";
    }
#else
    std::cout << "[INFO] 174c: built without ORIGIN_IMPORT, .opj checks skipped\n";
#endif

    // ---------------- 174d: imported Origin formulas stay pending (R6I-02) ----------------
    {
        // C, D, E keep the file's values and the sheet stays off
        auto checkKept = [](ApplicationWindow *app, const std::string &tag) {
            Table *t = app->table(QStringLiteral("Book174"));
            CHECK174(t != nullptr, "174d (" << tag << "): Book174 missing");
            if (!t)
                return;
            CHECK174(t->originFormulasPending(),
                     "174d (" << tag << "): the sheet lost the pending Origin formula mark");
            CHECK174(!t->autoRecalcFormulas(),
                     "174d (" << tag << "): automatic recalculation was turned back on");
            struct Expect
            {
                const char *col;
                double v[3];
            };
            const Expect ex[] = { { "C", { 10, 20, 30 } },
                                  { "D", { 1, 2, 3 } },
                                  { "E", { 0.25, -1.5, 0.75 } } };
            for (const Expect &e : ex) {
                const int c = colIndex174(t, QString::fromLatin1(e.col));
                CHECK174(c >= 0, "174d (" << tag << "): column " << e.col << " missing");
                if (c < 0)
                    continue;
                Column *col = t->column(c);
                for (int r = 0; r < 3; ++r) {
                    CHECK174(!col->isInvalid(r) && col->valueAt(r) == e.v[r],
                             "174d (" << tag << "): column " << e.col << " row " << r << " is "
                                      << (col->isInvalid(r) ? std::string("empty")
                                                            : std::to_string(col->valueAt(r)))
                                      << ", file value " << e.v[r]);
                }
            }
            Table *plain = app->table(QStringLiteral("Plain174"));
            CHECK174(plain && !plain->originFormulasPending(),
                     "174d (" << tag << "): Plain174 missing or marked");
        };
        // every way the mode is shown or set
        auto exercise = [&](ApplicationWindow *app, PythonAutomationServer &srv,
                            const std::string &tag) {
            app->syncRecalcMenuState();
            QCoreApplication::processEvents();
            checkKept(app, tag + ", syncRecalcMenuState");
            CHECK174(app->recalcMenu != nullptr, "174d: no Recalculation menu");
            if (app->recalcMenu) {
                emit app->recalcMenu->aboutToShow();
                QCoreApplication::processEvents();
                checkKept(app, tag + ", Recalculation menu aboutToShow");
            }
            for (QMenu *m : app->findChildren<QMenu *>(QStringLiteral("OriginMenu_Recalculation"))) {
                emit m->aboutToShow();
                QCoreApplication::processEvents();
                checkKept(app, tag + ", Origin Recalculation menu aboutToShow");
            }
            int id = 17400;
            auto rpc = [&](const QString &mode) {
                QJsonObject req;
                req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
                req[QStringLiteral("id")] = ++id;
                req[QStringLiteral("method")] = QStringLiteral("app.set_recalc_mode");
                req[QStringLiteral("params")] = QJsonObject{ { QStringLiteral("mode"), mode } };
                const QJsonObject resp = srv.handleRpcRequest(req);
                QCoreApplication::processEvents();
                CHECK174(!resp.contains(QStringLiteral("error")),
                         "174d (" << tag << "): app.set_recalc_mode " << mode.toStdString()
                                  << " failed");
            };
            rpc(QStringLiteral("manual"));
            rpc(QStringLiteral("auto"));
            checkKept(app, tag + ", app.set_recalc_mode auto");
            Table *plain = app->table(QStringLiteral("Plain174"));
            CHECK174(plain && plain->autoRecalcFormulas(),
                     "174d (" << tag << "): Plain174 did not follow the Auto mode");
            app->setRecalcModeAuto();
            QCoreApplication::processEvents();
            checkKept(app, tag + ", setRecalcModeAuto");
        };

        const QString prj = tmp.filePath(QStringLiteral("pending174.sciprj"));
        {
            AppWinGuard174 app(new ApplicationWindow());
            PythonAutomationServer srv(app);
            QString err;
            CHECK174(ImportOPJU::importFile(app, opjuPath, &err),
                     "174d: ImportOPJU failed: " << err.toStdString());
            QCoreApplication::processEvents();
            checkKept(app, "after import");
            exercise(app, srv, "imported");
            CHECK174(app->saveFolder(app->projectFolder(), prj), "174d: saving the project failed");
            QFile f(prj);
            CHECK174(f.open(QIODevice::ReadOnly)
                             && f.readAll().contains("origin_formulas_pending=\"1\""),
                     "174d: the saved project has no origin_formulas_pending mark");
        }
        {
            AppWinGuard174 app(new ApplicationWindow());
            PythonAutomationServer srv(app);
            CHECK174(app->loadProject(prj), "174d: reopening the saved project failed");
            QCoreApplication::processEvents();
            checkKept(app, "reopened");
            exercise(app, srv, "reopened");

            // once no formula is left on the sheet, it follows the mode again
            if (Table *t = app->table(QStringLiteral("Book174"))) {
                for (int c = 0; c < t->numCols(); ++c)
                    t->column(c)->clearFormulas();
                app->setRecalcModeManual();
                app->setRecalcModeAuto();
                QCoreApplication::processEvents();
                CHECK174(!t->originFormulasPending() && t->autoRecalcFormulas(),
                         "174d: a sheet without formulas kept the mark / stayed off in Auto");
            }
        }
    }

    // ---------------- 174e: Date / DateTime / Time axis range (R6I-03, R7R-01) ----------------
    // Where a curve puts a cell whose wall clock is `wall` (read in this PC's zone).
    auto plotCoordOfWall174 = [](const QDateTime &wall) {
        const QDateTime cell = NumericDateTimeBaseFilter::localWallClock(wall);
        return cell.toMSecsSinceEpoch() / 86400000.0 + 2440587.5;
    };
    using AxisKind174 = ImportOPJU::OriginAxisValueKind;
    struct AxisCase174
    {
        const char *tag;
        const char *dataType;
        const char *cells;
        const char *from;
        const char *to;
        QDateTime wallFrom; // the wall clock Origin's from / to stand for
        QDateTime wallTo;
    };
    const AxisCase174 axisCases174[] = {
        { "date", "date",
          "<Cell>2456721</Cell><Cell>2456722</Cell><Cell>2456723</Cell>", "2456721", "2456723",
          QDateTime(QDate(2014, 3, 5), QTime(0, 0), Qt::UTC),
          QDateTime(QDate(2014, 3, 7), QTime(0, 0), Qt::UTC) },
        { "datetime", "datetime",
          "<Cell>2456721.25</Cell><Cell>2456721.5</Cell><Cell>2456721.75</Cell>", "2456721.25",
          "2456721.75", QDateTime(QDate(2014, 3, 5), QTime(6, 0), Qt::UTC),
          QDateTime(QDate(2014, 3, 5), QTime(18, 0), Qt::UTC) },
        // R7R-01: a Time cell is a fraction of a day, written as that time on 1970-01-01; the
        // from / to stayed 0.25 .. 0.75 and every point fell outside the axis
        { "time", "time", "<Cell>0.25</Cell><Cell>0.5</Cell><Cell>0.75</Cell>", "0.25", "0.75",
          QDateTime(QDate(1970, 1, 1), QTime(6, 0), Qt::UTC),
          QDateTime(QDate(1970, 1, 1), QTime(18, 0), Qt::UTC) },
    };
    for (const AxisCase174 &ac : axisCases174) {
        const std::string tag = std::string("174e[") + ac.tag + "]";
        const QByteArray xml = QByteArray("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                                          "<OriginProject name=\"P174e\">\n"
                                          "  <Spreadsheet name=\"Dates174e\">\n"
                                          "    <Column name=\"A\" type=\"X\" dataType=\"")
                + ac.dataType + "\"><Data>" + ac.cells
                + "</Data></Column>\n"
                  "    <Column name=\"B\" type=\"Y\"><Data>"
                  "<Cell>1</Cell><Cell>2</Cell><Cell>3</Cell></Data></Column>\n"
                  "  </Spreadsheet>\n"
                  "  <Graph name=\"GDate174e\">\n"
                  "    <Layer>\n"
                  "      <Curve table=\"Dates174e\" x=\"A\" y=\"B\" type=\"line\"/>\n"
                  "      <XAxis from=\""
                + ac.from + "\" to=\"" + ac.to
                + "\"/>\n"
                  "      <YAxis from=\"0\" to=\"4\"/>\n"
                  "    </Layer>\n"
                  "  </Graph>\n"
                  "</OriginProject>\n";
        const QString path =
                tmp.filePath(QStringLiteral("dateaxis174_%1.opju").arg(QLatin1String(ac.tag)));
        QFile f(path);
        CHECK174(f.open(QIODevice::WriteOnly | QIODevice::Truncate), tag << ": cannot write .opju");
        f.write(makeStoreZip174(QStringLiteral("Project.xml"), xml));
        f.close();

        AppWinGuard174 app(new ApplicationWindow());
        QString err;
        CHECK174(ImportOPJU::importFile(app, path, &err),
                 tag << ": ImportOPJU failed: " << err.toStdString());
        QCoreApplication::processEvents();
        Graph *g = nullptr;
        for (MyWidget *w : app->windowsList()) {
            if (auto *ml = qobject_cast<MultiLayer *>(w)) {
                if (ml->activeGraph() && ml->activeGraph()->curves() > 0) {
                    g = ml->activeGraph();
                    break;
                }
            }
        }
        CHECK174(g != nullptr, tag << ": the graph was not imported");
        if (!g || !g->plotWidget())
            continue;
        QwtPlotCurve *cv = g->curve(0);
        CHECK174(cv && cv->dataSize() == 3, tag << ": the curve has no 3 points");
        const QwtScaleDiv *sd = g->plotWidget()->axisScaleDiv(QwtPlot::xBottom);
        CHECK174(sd != nullptr, tag << ": no x scale");
        if (cv && cv->dataSize() == 3 && sd) {
            const double lo = std::min(sd->lowerBound(), sd->upperBound());
            const double hi = std::max(sd->lowerBound(), sd->upperBound());
            double xmin = cv->x(0), xmax = cv->x(0);
            for (int i = 1; i < 3; ++i) {
                xmin = std::min(xmin, cv->x(i));
                xmax = std::max(xmax, cv->x(i));
            }
            // the curve's first / last points are Origin's from / to, so they sit on the ends
            CHECK174(std::fabs(xmin - lo) < 1e-6 && std::fabs(xmax - hi) < 1e-6,
                     tag << ": x axis " << std::fixed << lo << " .. " << hi << " but the curve x "
                         << xmin << " .. " << xmax);
            const double wantLo = plotCoordOfWall174(ac.wallFrom);
            const double wantHi = plotCoordOfWall174(ac.wallTo);
            CHECK174(std::fabs(lo - wantLo) < 1e-6 && std::fabs(hi - wantHi) < 1e-6,
                     tag << ": x axis " << std::fixed << lo << " .. " << hi << ", expected "
                         << wantLo << " .. " << wantHi);
        }
        const QwtScaleDiv *sy = g->plotWidget()->axisScaleDiv(QwtPlot::yLeft);
        CHECK174(sy && std::fabs(std::min(sy->lowerBound(), sy->upperBound())) < 1e-9
                         && std::fabs(std::max(sy->lowerBound(), sy->upperBound()) - 4.0) < 1e-9,
                 tag << ": the numeric y axis was shifted");
    }
    // the conversions themselves: + 0.5 in UTC, i.e. the zone offset of that date otherwise
    for (const double v : { 2456721.0, 2450975.890984, 2440587.0, 2459580.25 }) {
        const double got = ImportOPJU::originDateToPlotCoordinate(v);
        const QDateTime wall = QDateTime(QDate(1970, 1, 1), QTime(0, 0), Qt::UTC)
                                       .addMSecs(std::llround((v - 2440587.0) * 86400000.0));
        const QDateTime cell = NumericDateTimeBaseFilter::localWallClock(wall);
        const double want = v + 0.5 - cell.offsetFromUtc() / 86400.0;
        CHECK174(std::fabs(got - want) < 1e-6,
                 "174e: originDateToPlotCoordinate(" << std::fixed << v << ") = " << got
                                                     << ", expected " << want);
        CHECK174(ImportOPJU::originAxisValueToPlotCoordinate(v, AxisKind174::Date) == got
                         && ImportOPJU::originAxisValueToPlotCoordinate(v, AxisKind174::DateTime)
                                 == got
                         && ImportOPJU::originAxisValueToPlotCoordinate(v, AxisKind174::Plain) == v,
                 "174e: originAxisValueToPlotCoordinate(" << std::fixed << v
                                                          << ") Date / DateTime / Plain differ");
    }
    // Time: a fraction of a day (also above one day) on 1970-01-01
    for (const double v : { 0.0, 0.25, 0.5, 0.999, 1.5 }) {
        const double got = ImportOPJU::originAxisValueToPlotCoordinate(v, AxisKind174::Time);
        const double want = plotCoordOfWall174(QDateTime(QDate(1970, 1, 1), QTime(0, 0), Qt::UTC)
                                                       .addMSecs(std::llround(v * 86400000.0)));
        CHECK174(std::fabs(got - want) < 1e-6,
                 "174e: originAxisValueToPlotCoordinate(" << std::fixed << v << ", Time) = " << got
                                                          << ", expected " << want);
    }
#ifdef ORIGIN_IMPORT
    // .opj: the kind comes from the axis's tick labels (Origin::Date / Origin::Time); the cells
    // importSpreadsheet writes are the same as .opju's (Date: value - 2440587, Time: as it is)
    {
        auto opjAxis174 = [](Origin::ValueType vt, double mn, double mx) {
            Origin::GraphAxis ax = Origin::GraphAxis();
            ax.min = mn;
            ax.max = mx;
            ax.tickAxis[0].valueType = vt;
            ax.tickAxis[1].valueType = Origin::Numeric;
            return ax;
        };
        CHECK174(ImportOPJ::originAxisKind(opjAxis174(Origin::Time, 0.25, 0.75))
                         == AxisKind174::Time,
                 "174e[opj]: a Time axis was not recognised");
        const auto tr = ImportOPJ::axisPlotRange(opjAxis174(Origin::Time, 0.25, 0.75));
        const double wantLo =
                plotCoordOfWall174(QDateTime(QDate(1970, 1, 1), QTime(6, 0), Qt::UTC));
        const double wantHi =
                plotCoordOfWall174(QDateTime(QDate(1970, 1, 1), QTime(18, 0), Qt::UTC));
        CHECK174(std::fabs(tr.first - wantLo) < 1e-6 && std::fabs(tr.second - wantHi) < 1e-6,
                 "174e[opj]: Time axis " << std::fixed << tr.first << " .. " << tr.second
                                         << ", expected " << wantLo << " .. " << wantHi);
        const auto dr = ImportOPJ::axisPlotRange(opjAxis174(Origin::Date, 2456721.0, 2456723.0));
        CHECK174(std::fabs(dr.first - ImportOPJU::originDateToPlotCoordinate(2456721.0)) < 1e-9
                         && std::fabs(dr.second - ImportOPJU::originDateToPlotCoordinate(2456723.0))
                                 < 1e-9,
                 "174e[opj]: Date axis " << std::fixed << dr.first << " .. " << dr.second);
        Origin::GraphAxis dr2 = opjAxis174(Origin::Numeric, 2456721.0, 2456723.0);
        dr2.tickAxis[1].valueType = Origin::Date; // top / right labels only
        CHECK174(ImportOPJ::originAxisKind(dr2) == AxisKind174::Date,
                 "174e[opj]: a Date axis (opposite labels) was not recognised");
        const auto nr = ImportOPJ::axisPlotRange(opjAxis174(Origin::Numeric, 0.25, 0.75));
        CHECK174(nr.first == 0.25 && nr.second == 0.75, "174e[opj]: a numeric axis was shifted");

        // R8W-01: the plotted column decides, not the tick labels. A numeric column shown with
        // Time / Date labels was converted to 2440587.x while the curve kept 0.25; a Time / Date
        // column with numeric labels was not converted while the curve sat at 2440587.x.
        struct OpjLayerCase174
        {
            const char *tag;
            Origin::ValueType column; // the X column (and, for the Y check, the Y column)
            Origin::ValueType ticks; // the axis's tick labels
            double from, to;
            AxisKind174 want;
        };
        const OpjLayerCase174 layerCases174[] = {
            { "numeric col + Time ticks", Origin::Numeric, Origin::Time, 0.25, 0.75,
              AxisKind174::Plain },
            { "numeric col + Date ticks", Origin::Numeric, Origin::Date, 2456721.0, 2456723.0,
              AxisKind174::Plain },
            { "Time col + Numeric ticks", Origin::Time, Origin::Numeric, 0.25, 0.75,
              AxisKind174::Time },
            { "Date col + Numeric ticks", Origin::Date, Origin::Numeric, 2456721.0, 2456723.0,
              AxisKind174::Date },
            { "Date col + Date ticks", Origin::Date, Origin::Date, 2456721.0, 2456723.0,
              AxisKind174::Date },
        };
        for (const OpjLayerCase174 &lc : layerCases174) {
            for (const bool onX : { true, false }) {
                const std::string tag = std::string("174e[opj layer ") + (onX ? "X " : "Y ")
                        + lc.tag + "]";
                Origin::SpreadSheet sheet("Book174");
                Origin::SpreadColumn colA("Book174_A", 0);
                colA.type = Origin::SpreadColumn::X;
                colA.valueType = onX ? lc.column : Origin::Numeric;
                Origin::SpreadColumn colB("Book174_B", 1);
                colB.type = Origin::SpreadColumn::Y;
                colB.valueType = onX ? Origin::Numeric : lc.column;
                sheet.columns.push_back(colA);
                sheet.columns.push_back(colB);
                const std::vector<Origin::SpreadSheet> sheets174 { sheet };

                Origin::Graph graph("Graph174");
                graph.layers.push_back(Origin::GraphLayer());
                Origin::GraphLayer &layer = graph.layers.back();
                Origin::GraphCurve curve {};
                curve.type = Origin::GraphCurve::Line;
                curve.dataName = "T_Book174";
                curve.xColumnName = "Book174_A";
                curve.yColumnName = "Book174_B";
                layer.curves.push_back(curve);
                Origin::GraphAxis &ax = onX ? layer.xAxis : layer.yAxis;
                ax.min = lc.from;
                ax.max = lc.to;
                ax.tickAxis[0].valueType = lc.ticks;
                ax.tickAxis[1].valueType = lc.ticks;
                Origin::GraphAxis &other = onX ? layer.yAxis : layer.xAxis;
                other.min = 0.0;
                other.max = 4.0;
                other.tickAxis[0].valueType = Origin::Numeric;
                other.tickAxis[1].valueType = Origin::Numeric;

                const AxisKind174 got = ImportOPJ::layerAxisKind(layer, onX, sheets174);
                CHECK174(got == lc.want,
                         tag << ": axis kind " << int(got) << ", expected " << int(lc.want));
                const auto r = ImportOPJ::axisPlotRange(ax, got);
                const double wantLo = ImportOPJU::originAxisValueToPlotCoordinate(lc.from, lc.want);
                const double wantHi = ImportOPJU::originAxisValueToPlotCoordinate(lc.to, lc.want);
                CHECK174(std::fabs(r.first - wantLo) < 1e-9 && std::fabs(r.second - wantHi) < 1e-9,
                         tag << ": range " << std::fixed << r.first << " .. " << r.second
                             << ", expected " << wantLo << " .. " << wantHi);
                if (lc.want == AxisKind174::Plain)
                    CHECK174(r.first == lc.from && r.second == lc.to,
                             tag << ": a numeric column's range was converted");
                // the other axis plots a numeric column and stays as it is
                CHECK174(ImportOPJ::layerAxisKind(layer, !onX, sheets174) == AxisKind174::Plain,
                         tag << ": the numeric other axis was converted");
            }
        }
        // the ToriGraph column the curve plots: one imported as numbers / text holds the plain
        // value even if the Origin column is a Date column; a DateTime column without the Origin
        // column is a Date or Time column by its display format
        {
            Origin::SpreadSheet sheet("Book174b");
            Origin::SpreadColumn colA("A", 0);
            colA.valueType = Origin::Date;
            sheet.columns.push_back(colA);
            const std::vector<Origin::SpreadSheet> sheets174 { sheet };
            Origin::GraphLayer layer;
            Origin::GraphCurve curve {};
            curve.dataName = "T_Book174b";
            curve.xColumnName = "A";
            curve.yColumnName = "B";
            layer.curves.push_back(curve);
            layer.xAxis.tickAxis[0].valueType = Origin::Numeric;
            layer.xAxis.tickAxis[1].valueType = Origin::Numeric;

            Column numCol(QStringLiteral("A"), SciDAVis::ColumnMode::Numeric);
            const ImportOPJ::ImportedColumnLookup numLookup =
                    [&numCol](const Origin::GraphCurve &, bool) -> const Column * {
                return &numCol;
            };
            CHECK174(ImportOPJ::layerAxisKind(layer, true, sheets174, numLookup)
                             == AxisKind174::Plain,
                     "174e[opj]: a column imported as numbers was converted");
            CHECK174(ImportOPJ::layerAxisKind(layer, true, sheets174) == AxisKind174::Date,
                     "174e[opj]: the Origin Date column was not recognised");

            Column timeCol(QStringLiteral("T"), SciDAVis::ColumnMode::DateTime);
            if (auto *f = dynamic_cast<DateTime2StringFilter *>(timeCol.outputFilter()))
                f->setFormat(QStringLiteral("hh:mm:ss"));
            Column dateCol(QStringLiteral("D"), SciDAVis::ColumnMode::DateTime);
            if (auto *f = dynamic_cast<DateTime2StringFilter *>(dateCol.outputFilter()))
                f->setFormat(QStringLiteral("dd.MM.yyyy"));
            CHECK174(ImportOPJ::originColumnKind(nullptr, &timeCol) == AxisKind174::Time
                             && ImportOPJ::originColumnKind(nullptr, &dateCol) == AxisKind174::Date
                             && ImportOPJ::originColumnKind(nullptr, &numCol)
                                     == AxisKind174::Plain,
                     "174e[opj]: a DateTime column's kind from its format was wrong");
            // Y has no Origin column ("B" is not in the sheet): only the ToriGraph column decides
            const ImportOPJ::ImportedColumnLookup timeLookup =
                    [&timeCol](const Origin::GraphCurve &, bool x) -> const Column * {
                return x ? nullptr : &timeCol;
            };
            CHECK174(ImportOPJ::layerAxisKind(layer, false, sheets174, timeLookup)
                             == AxisKind174::Time,
                     "174e[opj]: a Time column found only in ToriGraph was not recognised");
        }
        // no worksheet column: a function curve or no curve at all -> the tick labels decide
        {
            Origin::GraphLayer layer;
            layer.xAxis.tickAxis[0].valueType = Origin::Time;
            layer.yAxis.tickAxis[0].valueType = Origin::Date;
            const std::vector<Origin::SpreadSheet> none;
            CHECK174(ImportOPJ::layerAxisKind(layer, true, none) == AxisKind174::Time
                             && ImportOPJ::layerAxisKind(layer, false, none) == AxisKind174::Date,
                     "174e[opj]: a layer without curves did not fall back to the tick labels");
            Origin::GraphCurve fn {};
            fn.dataName = "F_f174";
            layer.curves.push_back(fn);
            CHECK174(ImportOPJ::layerAxisKind(layer, true, none) == AxisKind174::Time,
                     "174e[opj]: a function curve's axis did not fall back to the tick labels");
        }
    }
#endif

    if (g174Failures) {
        std::cerr << "[FAIL] Suite 174: " << g174Failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "[PASS] Suite 174\n";
    return 0;
}
