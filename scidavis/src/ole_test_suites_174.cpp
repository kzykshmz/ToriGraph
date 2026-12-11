/***************************************************************************
    File                 : ole_test_suites_174.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 174: Origin date columns and column
                           formulas on .opj / .opju import (R5E-01, R5E-02, R6I-01..03).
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

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "ImportOPJU.h"
#include "PythonAutomationServer.h"
#include "RecalcEngine.h"
#include "Table.h"
#include "core/column/Column.h"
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

    // ---------------- 174e: Date axis range (R6I-03) ----------------
    {
        const QByteArray xml = QByteArray(
                "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                "<OriginProject name=\"P174e\">\n"
                "  <Spreadsheet name=\"Dates174e\">\n"
                "    <Column name=\"A\" type=\"X\" dataType=\"date\"><Data>"
                "<Cell>2456721</Cell><Cell>2456722</Cell><Cell>2456723</Cell></Data></Column>\n"
                "    <Column name=\"B\" type=\"Y\"><Data>"
                "<Cell>1</Cell><Cell>2</Cell><Cell>3</Cell></Data></Column>\n"
                "  </Spreadsheet>\n"
                "  <Graph name=\"GDate174e\">\n"
                "    <Layer>\n"
                "      <Curve table=\"Dates174e\" x=\"A\" y=\"B\" type=\"line\"/>\n"
                "      <XAxis from=\"2456721\" to=\"2456723\"/>\n"
                "      <YAxis from=\"0\" to=\"4\"/>\n"
                "    </Layer>\n"
                "  </Graph>\n"
                "</OriginProject>\n");
        const QString path = tmp.filePath(QStringLiteral("dateaxis174.opju"));
        QFile f(path);
        CHECK174(f.open(QIODevice::WriteOnly | QIODevice::Truncate), "174e: cannot write .opju");
        f.write(makeStoreZip174(QStringLiteral("Project.xml"), xml));
        f.close();

        AppWinGuard174 app(new ApplicationWindow());
        QString err;
        CHECK174(ImportOPJU::importFile(app, path, &err),
                 "174e: ImportOPJU failed: " << err.toStdString());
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
        CHECK174(g != nullptr, "174e: the date graph was not imported");
        if (g && g->plotWidget()) {
            QwtPlotCurve *cv = g->curve(0);
            CHECK174(cv && cv->dataSize() == 3, "174e: the curve has no 3 points");
            const QwtScaleDiv *sd = g->plotWidget()->axisScaleDiv(QwtPlot::xBottom);
            CHECK174(sd != nullptr, "174e: no x scale");
            if (cv && cv->dataSize() == 3 && sd) {
                const double lo = std::min(sd->lowerBound(), sd->upperBound());
                const double hi = std::max(sd->lowerBound(), sd->upperBound());
                // the curve's first / last points are Origin's from / to, so they sit on the ends
                CHECK174(std::fabs(cv->x(0) - lo) < 1e-6 && std::fabs(cv->x(2) - hi) < 1e-6,
                         "174e: x axis " << std::fixed << lo << " .. " << hi << " but the curve x "
                                         << cv->x(0) << " .. " << cv->x(2));
                // 2014-03-05 00:00 as a cell in this PC's zone (2456721.5 in UTC)
                const QDateTime cell = NumericDateTimeBaseFilter::localWallClock(
                        QDateTime(QDate(2014, 3, 5), QTime(0, 0), Qt::UTC));
                const double want = cell.toMSecsSinceEpoch() / 86400000.0 + 2440587.5;
                CHECK174(std::fabs(lo - want) < 1e-6,
                         "174e: x axis starts at " << std::fixed << lo << ", expected " << want
                                                   << " (2014-03-05 00:00)");
            }
            // the conversion itself: + 0.5 in UTC, i.e. the zone offset of that date otherwise
            for (const double v : { 2456721.0, 2450975.890984, 2440587.0, 2459580.25 }) {
                const double got = ImportOPJU::originDateToPlotCoordinate(v);
                const QDateTime wall = QDateTime(QDate(1970, 1, 1), QTime(0, 0), Qt::UTC)
                                               .addMSecs(std::llround((v - 2440587.0) * 86400000.0));
                const QDateTime cell = NumericDateTimeBaseFilter::localWallClock(wall);
                const double want = v + 0.5 - cell.offsetFromUtc() / 86400.0;
                CHECK174(std::fabs(got - want) < 1e-6,
                         "174e: originDateToPlotCoordinate(" << std::fixed << v << ") = " << got
                                                             << ", expected " << want);
            }
            const QwtScaleDiv *sy = g->plotWidget()->axisScaleDiv(QwtPlot::yLeft);
            CHECK174(sy && std::fabs(std::min(sy->lowerBound(), sy->upperBound())) < 1e-9
                             && std::fabs(std::max(sy->lowerBound(), sy->upperBound()) - 4.0) < 1e-9,
                     "174e: the numeric y axis was shifted");
        }
    }

    if (g174Failures) {
        std::cerr << "[FAIL] Suite 174: " << g174Failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "[PASS] Suite 174\n";
    return 0;
}
