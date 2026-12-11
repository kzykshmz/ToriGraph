/***************************************************************************
    File                 : ole_test_suites_172.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 172: header row of a decimal-comma
                           import with an explicit separator (R3E-01), column
                           names of app.import_csv in both UI styles with and
                           without a preamble (R3E-02), and the status-bar text
                           of a paste whose texts are kept in a numeric column
                           (R3E-03).
 ***************************************************************************/

// 172a ASCII import with a German / French decimal mark and an explicit ';' or ' ' separator:
//      the header row "Zeit (s);Kraft (N)" gives the column names and units (not a preamble
//      with X / Y columns), the values are read with the decimal comma, and the names / units
//      are those of the same table read with the C locale. Also with the separator left on
//      auto-detect.
// 172b app.import_csv names the columns after the header in both UI styles, with and without
//      a metadata preamble above the header; a Rigaku .ras keeps its fixed names.
// 172c the status-bar text of a paste that keeps texts in a numeric column says so (scalar
//      paste into several cells, and a column paste), in English and in Japanese.
// 172d app.import_xlsx names the columns after the header in both UI styles (R3E-04); the drop
//      / dialog import keeps following the window's style (A, B in the OriginPro style).

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "I18nJapanese.h"
#include "PythonAutomationServer.h"
#include "Table.h"
#include "XlsxImport.h"
#include "core/column/Column.h"
#include "future/table/AsciiTableImportFilter.h"
#include "future/table/TableView.h"
#include "future/table/future_Table.h"

#include <QApplication>
#include <QBuffer>
#include <QCoreApplication>
#include <QItemSelectionModel>
#include <QJsonArray>
#include <QJsonObject>
#include <QStatusBar>
#include <QTableView>
#include <QTemporaryDir>
#include <cmath>
#include <iostream>
#include <memory>

namespace {

int g172Failures = 0;

#define CHECK172(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 172" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g172Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct AppWinGuard172
{
    ApplicationWindow *app = nullptr;
    QVariant prevNonInteractive;
    QVariant prevOriginStyle;
    bool prevQuitOnLast = true;
    explicit AppWinGuard172(ApplicationWindow *w)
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
    ~AppWinGuard172()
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

void pump172(int ms = 25)
{
    QCoreApplication::processEvents(QEventLoop::AllEvents, ms);
}

// One imported column: name, long name, units and numbers (NaN = invalid cell).
struct Col172
{
    QString name;
    QString longName;
    QString units;
    QVector<double> nums;
};

std::string dump172(const QVector<Col172> &cols)
{
    std::string s = "[";
    for (const Col172 &c : cols) {
        s += " " + c.name.toStdString() + "{" + c.longName.toStdString() + "}("
                + c.units.toStdString() + "):";
        for (double v : c.nums)
            s += " " + (std::isnan(v) ? std::string("NaN") : std::to_string(v));
    }
    return s + " ]";
}

QVector<Col172> columnsOf172(future::Table *ft)
{
    QVector<Col172> out;
    if (!ft)
        return out;
    for (int c = 0; c < ft->columnCount(); ++c) {
        Column *col = ft->column(c);
        Col172 o;
        o.name = col->name();
        o.longName = col->longName();
        o.units = col->units();
        for (int r = 0; r < col->rowCount(); ++r) {
            const bool num = col->columnMode() == SciDAVis::ColumnMode::Numeric;
            o.nums << ((num && !col->isInvalid(r)) ? col->valueAt(r)
                                                    : std::numeric_limits<double>::quiet_NaN());
        }
        out << o;
    }
    return out;
}

// ASCII import as the import dialog runs it (File > Import > ASCII): the dialog's separator and
// decimal mark, no lines skipped, first row = column names, numeric conversion.
QVector<Col172> dialogImport172(const QByteArray &bytes, const QString &sep, const QLocale &loc,
                                bool keepOriginShortNames = false)
{
    AsciiTableImportFilter filter;
    filter.set_separator(sep);
    filter.set_ignored_lines(0);
    filter.set_first_row_names_columns(true);
    filter.set_trim_whitespace(true);
    filter.set_simplify_whitespace(false);
    filter.set_convert_to_numeric(true);
    filter.set_numeric_locale(loc);
    filter.set_keep_origin_short_names(keepOriginShortNames);
    filter.set_file_path_hint(QStringLiteral("r3e01.txt"));
    QByteArray copy = bytes;
    QBuffer buf(&copy);
    buf.open(QIODevice::ReadOnly);
    std::unique_ptr<future::Table> ft(static_cast<future::Table *>(filter.importAspect(buf)));
    return columnsOf172(ft.get());
}

bool numsEqual172(const QVector<double> &a, const QVector<double> &b)
{
    if (a.size() != b.size())
        return false;
    for (int i = 0; i < a.size(); ++i) {
        if (std::isnan(a[i]) != std::isnan(b[i]))
            return false;
        if (!std::isnan(a[i]) && std::abs(a[i] - b[i]) > 1e-12)
            return false;
    }
    return true;
}

QStringList namesOf172(const QVector<Col172> &cols)
{
    QStringList n;
    for (const Col172 &c : cols)
        n << c.name;
    return n;
}

QStringList unitsOf172(const QVector<Col172> &cols)
{
    QStringList n;
    for (const Col172 &c : cols)
        n << c.units;
    return n;
}

QJsonObject callRpc172(PythonAutomationServer &srv, const QString &method,
                       const QJsonObject &params)
{
    QJsonObject req;
    req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    req[QStringLiteral("id")] = 1;
    req[QStringLiteral("method")] = method;
    req[QStringLiteral("params")] = params;
    const QJsonObject resp = srv.handleRpcRequest(req);
    pump172();
    return resp;
}

Table *findTable172(ApplicationWindow *aw, const QString &name)
{
    for (MyWidget *w : aw->windowsList()) {
        if (w && w->name() == name)
            return qobject_cast<Table *>(w);
    }
    return nullptr;
}

// One-sheet workbook "Data": header "Time (s)" / "Force (N)" and three rows of numbers.
QByteArray workbook172()
{
    const QByteArray contentTypes =
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
            "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\"/>";
    const QByteArray rootRels =
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
            "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
            "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"xl/workbook.xml\"/>"
            "</Relationships>";
    const QByteArray workbook =
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
            "<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" "
            "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">"
            "<sheets><sheet name=\"Data\" sheetId=\"1\" r:id=\"rId1\"/></sheets></workbook>";
    const QByteArray wbRels =
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
            "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
            "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" Target=\"worksheets/sheet1.xml\"/>"
            "</Relationships>";
    const QByteArray sheet =
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
            "<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\"><sheetData>"
            "<row r=\"1\"><c r=\"A1\" t=\"inlineStr\"><is><t>Time (s)</t></is></c>"
            "<c r=\"B1\" t=\"inlineStr\"><is><t>Force (N)</t></is></c></row>"
            "<row r=\"2\"><c r=\"A2\"><v>0</v></c><c r=\"B2\"><v>1.5</v></c></row>"
            "<row r=\"3\"><c r=\"A3\"><v>1</v></c><c r=\"B3\"><v>2.5</v></c></row>"
            "<row r=\"4\"><c r=\"A4\"><v>2</v></c><c r=\"B4\"><v>3.5</v></c></row>"
            "</sheetData></worksheet>";
    QList<Suite64ZipEntry> entries;
    entries << Suite64ZipEntry { "[Content_Types].xml", contentTypes, false }
            << Suite64ZipEntry { "_rels/.rels", rootRels, false }
            << Suite64ZipEntry { "xl/workbook.xml", workbook, true }
            << Suite64ZipEntry { "xl/_rels/workbook.xml.rels", wbRels, false }
            << Suite64ZipEntry { "xl/worksheets/sheet1.xml", sheet, true };
    return suite64BuildZip(entries);
}

} // namespace

int runSuite172DecimalCommaHeaderRpcNamesPasteStatus(ApplicationWindow *)
{
    std::cout << "Running Suite 172: decimal-comma header row, app.import_csv column names, "
                 "paste status text (R3E-01..R3E-03)..."
              << std::endl;
    g172Failures = 0;

    // ---- 172a (R3E-01): decimal comma with an explicit separator keeps the header row ----
    {
        const QLocale de(QLocale::German);
        const QLocale fr(QLocale::French);
        const QVector<double> zeit { 0.5, 1.5, 2.5 };
        const QVector<double> kraft { 1.25, 2.5, 3.75 };

        struct Case
        {
            const char *tag;
            QByteArray bytes;
            QString sep;
            QLocale loc;
            QStringList names;
            QStringList units;
            QByteArray cBytes; // the same table with decimal points, read with the C locale
            QString cSep;
        };
        const QVector<Case> cases {
            { "a1 de ';' with units",
              "Zeit (s);Kraft (N)\n0,5;1,25\n1,5;2,5\n2,5;3,75\n", QStringLiteral(";"), de,
              { "Zeit", "Kraft" }, { "s", "N" },
              "Zeit (s);Kraft (N)\n0.5;1.25\n1.5;2.5\n2.5;3.75\n", QStringLiteral(";") },
            { "a2 de ';' without units", "Zeit;Kraft\n0,5;1,25\n1,5;2,5\n2,5;3,75\n",
              QStringLiteral(";"), de, { "Zeit", "Kraft" }, { "", "" },
              "Zeit;Kraft\n0.5;1.25\n1.5;2.5\n2.5;3.75\n", QStringLiteral(";") },
            { "a3 fr ';' with units",
              "Temps (s);Force (N)\n0,5;1,25\n1,5;2,5\n2,5;3,75\n", QStringLiteral(";"), fr,
              { "Temps", "Force" }, { "s", "N" },
              "Temps (s);Force (N)\n0.5;1.25\n1.5;2.5\n2.5;3.75\n", QStringLiteral(";") },
            { "a4 de ' '", "Zeit Kraft\n0,5 1,25\n1,5 2,5\n2,5 3,75\n", QStringLiteral(" "), de,
              { "Zeit", "Kraft" }, { "", "" }, "Zeit Kraft\n0.5 1.25\n1.5 2.5\n2.5 3.75\n",
              QStringLiteral(" ") },
            { "a5 fr ' '", "Temps Force\n0,5 1,25\n1,5 2,5\n2,5 3,75\n", QStringLiteral(" "), fr,
              { "Temps", "Force" }, { "", "" }, "Temps Force\n0.5 1.25\n1.5 2.5\n2.5 3.75\n",
              QStringLiteral(" ") },
            { "a6 de ';' CRLF with units",
              "Zeit (s);Kraft (N)\r\n0,5;1,25\r\n1,5;2,5\r\n2,5;3,75\r\n", QStringLiteral(";"),
              de, { "Zeit", "Kraft" }, { "s", "N" },
              "Zeit (s);Kraft (N)\r\n0.5;1.25\r\n1.5;2.5\r\n2.5;3.75\r\n", QStringLiteral(";") },
            { "a7 de auto-detect", "Zeit (s);Kraft (N)\n0,5;1,25\n1,5;2,5\n2,5;3,75\n",
              QString(), de, { "Zeit", "Kraft" }, { "s", "N" },
              "Zeit (s);Kraft (N)\n0.5;1.25\n1.5;2.5\n2.5;3.75\n", QString() },
        };
        for (const Case &k : cases) {
            const QVector<Col172> got = dialogImport172(k.bytes, k.sep, k.loc);
            CHECK172(namesOf172(got) == k.names,
                     k.tag << ": column names " << dump172(got));
            CHECK172(unitsOf172(got) == k.units, k.tag << ": units " << dump172(got));
            CHECK172(got.size() == 2 && numsEqual172(got[0].nums, zeit)
                             && numsEqual172(got[1].nums, kraft),
                     k.tag << ": values " << dump172(got));
            const AsciiTableImportFilter::ImportReport rep =
                    AsciiTableImportFilter::lastImportReport();
            CHECK172(rep.preamble.isEmpty(),
                     k.tag << ": the header went into the preamble: '"
                           << rep.preamble.toStdString() << "'");
            const QVector<Col172> cRef = dialogImport172(k.cBytes, k.cSep, QLocale::c());
            CHECK172(namesOf172(got) == namesOf172(cRef) && unitsOf172(got) == unitsOf172(cRef)
                             && got.size() == cRef.size(),
                     k.tag << ": differs from the C-locale import " << dump172(got) << " vs "
                           << dump172(cRef));
            for (int c = 0; c < std::min(got.size(), cRef.size()); ++c)
                CHECK172(got[c].longName == cRef[c].longName,
                         k.tag << ": long name of column " << c << " differs from the C import");
        }

        // unchanged: C locale, tab separated with decimal commas, integers only
        {
            const QVector<Col172> cl = dialogImport172("Zeit;Kraft\n0.5;1.25\n1.5;2.5\n",
                                                       QStringLiteral(";"), QLocale::c());
            CHECK172(namesOf172(cl) == QStringList({ "Zeit", "Kraft" }) && cl.size() == 2
                             && numsEqual172(cl[1].nums, { 1.25, 2.5 }),
                     "a8 C locale ';' " << dump172(cl));
            const QVector<Col172> tab = dialogImport172("Zeit (s)\tKraft (N)\n0,5\t1,25\n1,5\t2,5\n",
                                                        QStringLiteral("\t"), de);
            CHECK172(namesOf172(tab) == QStringList({ "Zeit", "Kraft" })
                             && unitsOf172(tab) == QStringList({ "s", "N" }) && tab.size() == 2
                             && numsEqual172(tab[1].nums, { 1.25, 2.5 }),
                     "a9 de tab " << dump172(tab));
            const QVector<Col172> ints =
                    dialogImport172("Zeit;Kraft\n1;2\n3;4\n", QStringLiteral(";"), de);
            CHECK172(namesOf172(ints) == QStringList({ "Zeit", "Kraft" }) && ints.size() == 2
                             && numsEqual172(ints[1].nums, { 2, 4 }),
                     "a10 de integers " << dump172(ints));
            // a decimal-comma file with the comma as an explicit separator stays as it was:
            // the comma splits ("1,5" -> 1 | 5) under the C locale
            const QVector<Col172> comma = dialogImport172("x,y\n1,5\n2,6\n",
                                                          QStringLiteral(","), QLocale::c());
            CHECK172(namesOf172(comma) == QStringList({ "x", "y" }) && comma.size() == 2
                             && numsEqual172(comma[1].nums, { 5, 6 }),
                     "a11 C ',' " << dump172(comma));
        }
        std::cout << "  [OK] 172a decimal comma with an explicit separator keeps the header\n";
    }

    // ---- 172b (R3E-02): app.import_csv names the columns after the header in both styles ----
    {
        QTemporaryDir tmp;
        CHECK172(tmp.isValid(), "b: temporary directory");
        auto writeFile = [&](const QString &name, const QByteArray &bytes) -> QString {
            const QString path = tmp.filePath(name);
            QFile f(path);
            if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                f.write(bytes);
                f.close();
            }
            return path;
        };
        const QString plain = writeFile(QStringLiteral("plain.csv"),
                                        "Time,Force\n0,1.5\n1,2.5\n2,3.5\n");
        const QString semiPre = writeFile(QStringLiteral("semi_pre.csv"),
                                          "; Instrument: XYZ\n; Date 2024-01-01\nTime,Force\n"
                                          "0,1.5\n1,2.5\n2,3.5\n");
        const QString kvPre = writeFile(QStringLiteral("kv_pre.csv"),
                                        "Instrument: Tester 5kN\nOperator: Sato\n"
                                        "Date: 2026-12-11\nTime (s),Force (N)\n0,1.5\n1,2.5\n"
                                        "2,3.5\n3,4.5\n");
        const QString ras = writeFile(QStringLiteral("scan.ras"),
                                      "*RAS_DATA_START\n*RAS_HEADER_START\n"
                                      "*MEAS_SCAN_UNIT_X \"deg.\"\n*RAS_HEADER_END\n"
                                      "*RAS_INT_START\n10.0 100 1\n10.02 110 1\n10.04 120 1\n"
                                      "*RAS_INT_END\n*RAS_DATA_END\n");
        auto readFile = [](const QString &path) -> QByteArray {
            QFile f(path);
            return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
        };
        CHECK172(AsciiTableImportFilter::hasDataPreamble(readFile(semiPre), semiPre),
                 "b: '; Instrument' preamble not detected");
        CHECK172(AsciiTableImportFilter::hasDataPreamble(readFile(kvPre), kvPre),
                 "b: 'Instrument:' preamble not detected");
        CHECK172(!AsciiTableImportFilter::hasDataPreamble(readFile(plain), plain),
                 "b: a plain CSV is said to have a preamble");

        for (const bool originPro : { false, true }) {
            AppWinGuard172 guard(new ApplicationWindow());
            ApplicationWindow *w = guard.app;
            w->setUiStyle(originPro ? ApplicationWindow::UiStyle::OriginPro
                                    : ApplicationWindow::UiStyle::ToriGraph,
                          false);
            pump172();
            PythonAutomationServer *srv = w->pythonAutomationServer();
            CHECK172(srv != nullptr, "b: pythonAutomationServer null");
            if (!srv)
                continue;
            const std::string style = originPro ? "OriginPro" : "classic";
            auto rpcImport = [&](const QString &path) -> Table * {
                const QJsonObject r = callRpc172(*srv, QStringLiteral("app.import_csv"),
                                                 QJsonObject { { "path", path } });
                const QString name = r.value(QStringLiteral("result"))
                                             .toObject()
                                             .value(QStringLiteral("name"))
                                             .toString();
                CHECK172(r.contains(QStringLiteral("result")) && !name.isEmpty(),
                         "b " << style << ": app.import_csv failed for "
                              << QFileInfo(path).fileName().toStdString());
                return name.isEmpty() ? nullptr : findTable172(w, name);
            };
            auto names = [](Table *t) -> QStringList {
                QStringList n;
                for (int c = 0; t && c < t->numCols(); ++c)
                    n << t->column(c)->name();
                return n;
            };
            auto units = [](Table *t) -> QStringList {
                QStringList n;
                for (int c = 0; t && c < t->numCols(); ++c)
                    n << t->column(c)->units();
                return n;
            };
            const QStringList timeForce { QStringLiteral("Time"), QStringLiteral("Force") };

            Table *tPlain = rpcImport(plain);
            CHECK172(names(tPlain) == timeForce,
                     "b1 " << style << ": plain CSV names "
                           << names(tPlain).join(',').toStdString());
            Table *tSemi = rpcImport(semiPre);
            CHECK172(names(tSemi) == timeForce,
                     "b2 " << style << ": '; Instrument' preamble names "
                           << names(tSemi).join(',').toStdString());
            CHECK172(tSemi && tSemi->numRows() >= 3 && tSemi->column(1)
                             && std::abs(tSemi->column(1)->valueAt(2) - 3.5) < 1e-12,
                     "b2 " << style << ": values of the '; Instrument' CSV");
            Table *tKv = rpcImport(kvPre);
            CHECK172(names(tKv) == timeForce && units(tKv) == QStringList({ "s", "N" }),
                     "b3 " << style << ": 'Instrument:' preamble names "
                           << names(tKv).join(',').toStdString() << " units "
                           << units(tKv).join(',').toStdString());
            Table *tRas = rpcImport(ras);
            CHECK172(tRas && tRas->numCols() >= 2
                             && tRas->column(0)->name() == QLatin1String("TwoTheta")
                             && tRas->column(1)->name() == QLatin1String("Intensity"),
                     "b4 " << style << ": .ras names " << names(tRas).join(',').toStdString());
        }
        std::cout << "  [OK] 172b app.import_csv column names follow the header in both styles\n";
    }

    // ---- 172c (R3E-03): status-bar text of a paste whose texts stay in a numeric column ----
    {
        const QString kEn = QStringLiteral(
                "%n pasted cell(s) were not numbers; their text is kept in the numeric column.");
        const QString ja = ToriGraphFullJapaneseTranslator::lookupJapanese(kEn);
        CHECK172(!ja.isEmpty() && ja.contains(QStringLiteral("%n")),
                 "c: no Japanese text for the paste status message");
        CHECK172(!ja.contains(QStringLiteral("空欄")),
                 "c: the Japanese text still says the cells were left empty: "
                         << ja.toStdString());
        // the message shown: the English text or its Japanese translation (UI language), with
        // the number of cells
        auto isStatus = [&](const QString &msg, int n) -> bool {
            QString en = kEn;
            en.replace(QStringLiteral("%n"), QString::number(n));
            QString jaMsg = ja;
            jaMsg.replace(QStringLiteral("%n"), QString::number(n));
            return !msg.isEmpty() && (msg == en || msg == jaMsg);
        };

        AppWinGuard172 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;
        w->setUiStyle(ApplicationWindow::UiStyle::ToriGraph, false);
        pump172();
        QStatusBar *sb = w->statusBar();
        CHECK172(sb != nullptr, "c: status bar missing");

        // (1) one text pasted into B1 and B2 of a column that has another number (B3)
        {
            Table *t = w->newTable(QStringLiteral("R3ePasteScalar"), 3, 2);
            for (int r = 0; r < 3; ++r) {
                t->setCell(r, 0, double(r + 1));
                t->setCell(r, 1, double((r + 1) * 10));
            }
            TableViewWidget *tv = t->findChild<TableViewWidget *>();
            CHECK172(tv && tv->selectionModel() && tv->model(), "c: table view missing");
            if (tv && tv->selectionModel() && tv->model() && sb) {
                QItemSelectionModel *sm = tv->selectionModel();
                sm->select(tv->model()->index(0, 1), QItemSelectionModel::ClearAndSelect);
                sm->select(tv->model()->index(1, 1), QItemSelectionModel::Select);
                pump172();
                sb->clearMessage();
                CHECK172(t->pasteText(QStringLiteral("abc")), "c1: pasting 'abc' failed");
                pump172();
                const QString msg = sb->currentMessage();
                CHECK172(isStatus(msg, 2), "c1: status text '" << msg.toStdString() << "'");
                CHECK172(future::Table::mixedCellText(t->column(1), 0) == QStringLiteral("abc"),
                         "c1: the pasted text must be kept in B1");
            }
        }
        // (2) a column paste with one text among ten numbers: the column stays numeric
        {
            Table *t = w->newTable(QStringLiteral("R3ePasteColumn"), 12, 2);
            for (int r = 0; r < 12; ++r) {
                t->setCell(r, 0, double(r + 1));
                t->setCell(r, 1, double(r));
            }
            TableViewWidget *tv = t->findChild<TableViewWidget *>();
            if (tv && tv->selectionModel() && tv->model() && sb) {
                QItemSelectionModel *sm = tv->selectionModel();
                sm->select(tv->model()->index(0, 1), QItemSelectionModel::ClearAndSelect);
                pump172();
                sb->clearMessage();
                QStringList lines;
                for (int r = 0; r < 10; ++r)
                    lines << QString::number(r * 2);
                lines << QStringLiteral("BelowDL");
                CHECK172(t->pasteText(lines.join(QLatin1Char('\n'))),
                         "c2: column paste failed");
                pump172();
                const QString msg = sb->currentMessage();
                CHECK172(isStatus(msg, 1), "c2: status text '" << msg.toStdString() << "'");
                CHECK172(t->column(1)->columnMode() == SciDAVis::ColumnMode::Numeric
                                 && future::Table::mixedCellText(t->column(1), 10)
                                         == QStringLiteral("BelowDL"),
                         "c2: 'BelowDL' must be kept in the numeric column");
            }
        }
        std::cout << "  [OK] 172c paste status text matches the kept texts\n";
    }

    // ---- 172d (R3E-04): app.import_xlsx names the columns after the header in both styles;
    //      the dialog / drop import keeps following the window's UI style ----
    {
        QTemporaryDir tmp;
        CHECK172(tmp.isValid(), "d: temporary directory");
        const QString xlsxPath = tmp.filePath(QStringLiteral("r3e04.xlsx"));
        CHECK172(suite59WriteFile(xlsxPath, workbook172()), "d: write xlsx");

        auto names = [](Table *t) -> QStringList {
            QStringList n;
            for (int c = 0; t && c < t->numCols(); ++c)
                n << t->column(c)->name();
            return n;
        };
        auto longNames = [](Table *t) -> QStringList {
            QStringList n;
            for (int c = 0; t && c < t->numCols(); ++c)
                n << t->column(c)->longName();
            return n;
        };
        auto units = [](Table *t) -> QStringList {
            QStringList n;
            for (int c = 0; t && c < t->numCols(); ++c)
                n << t->column(c)->units();
            return n;
        };
        const QStringList timeForce { QStringLiteral("Time"), QStringLiteral("Force") };
        const QStringList sN { QStringLiteral("s"), QStringLiteral("N") };
        const QStringList letters { QStringLiteral("A"), QStringLiteral("B") };

        for (const bool originPro : { false, true }) {
            AppWinGuard172 guard(new ApplicationWindow());
            ApplicationWindow *w = guard.app;
            w->setUiStyle(originPro ? ApplicationWindow::UiStyle::OriginPro
                                    : ApplicationWindow::UiStyle::ToriGraph,
                          false);
            pump172();
            const std::string style = originPro ? "OriginPro" : "classic";
            PythonAutomationServer *srv = w->pythonAutomationServer();
            CHECK172(srv != nullptr, "d: pythonAutomationServer null");
            if (!srv)
                continue;

            // d1: RPC, whole file (one workbook) and one sheet as a separate worksheet
            for (const bool oneSheet : { false, true }) {
                QJsonObject params { { "path", xlsxPath } };
                if (oneSheet) {
                    params[QStringLiteral("sheet")] = QStringLiteral("Data");
                    params[QStringLiteral("workbook")] = false;
                }
                const QJsonObject r =
                        callRpc172(*srv, QStringLiteral("app.import_xlsx"), params);
                const QJsonArray tables = r.value(QStringLiteral("result"))
                                                  .toObject()
                                                  .value(QStringLiteral("tables"))
                                                  .toArray();
                CHECK172(r.contains(QStringLiteral("result")) && tables.size() == 1,
                         "d1 " << style << (oneSheet ? " sheet" : " file")
                               << ": app.import_xlsx failed");
                Table *t = tables.isEmpty() ? nullptr
                                            : findTable172(w, tables.first().toString());
                CHECK172(names(t) == timeForce && units(t) == sN,
                         "d1 " << style << (oneSheet ? " sheet" : " file") << ": RPC names "
                               << names(t).join(',').toStdString() << " units "
                               << units(t).join(',').toStdString());
                CHECK172(t && t->numRows() == 3 && t->column(1)
                                 && std::abs(t->column(1)->valueAt(2) - 3.5) < 1e-12,
                         "d1 " << style << ": RPC values");
            }

            // d2: the drop / dialog import follows the window's UI style (unchanged)
            {
                QString summary;
                const int before = w->windowsList().size();
                CHECK172(XlsxImport::importDroppedFile(w, xlsxPath, &summary),
                         "d2 " << style << ": drop import failed");
                Table *t = nullptr;
                const QList<MyWidget *> wins = w->windowsList();
                for (int i = wins.size() - 1; i >= before && !t; --i)
                    t = qobject_cast<Table *>(wins.at(i));
                if (originPro) {
                    CHECK172(names(t) == letters && longNames(t) == timeForce,
                             "d2 OriginPro: drop names " << names(t).join(',').toStdString()
                                                         << " long names "
                                                         << longNames(t).join(',').toStdString());
                } else {
                    CHECK172(names(t) == timeForce,
                             "d2 classic: drop names " << names(t).join(',').toStdString());
                }
                CHECK172(units(t) == sN, "d2 " << style << ": drop units "
                                               << units(t).join(',').toStdString());
            }

            // d3: importIntoProject's default and explicit namings
            {
                QString err;
                XlsxImport::ImportResult res;
                CHECK172(XlsxImport::importIntoProject(w, xlsxPath, QString(), &err, &res, false),
                         "d3 " << style << ": default import " << err.toStdString());
                Table *t = res.tables.isEmpty() ? nullptr : findTable172(w, res.tables.first());
                CHECK172(names(t) == (originPro ? letters : timeForce),
                         "d3 " << style << ": default names " << names(t).join(',').toStdString());

                XlsxImport::ImportResult resH;
                CHECK172(XlsxImport::importIntoProject(w, xlsxPath, QString(), &err, &resH, false,
                                                       false, XlsxImport::ColumnNaming::Header),
                         "d3 " << style << ": header import " << err.toStdString());
                Table *tH = resH.tables.isEmpty() ? nullptr : findTable172(w, resH.tables.first());
                CHECK172(names(tH) == timeForce,
                         "d3 " << style << ": Header names " << names(tH).join(',').toStdString());

                XlsxImport::ImportResult resO;
                CHECK172(XlsxImport::importIntoProject(w, xlsxPath, QString(), &err, &resO, false,
                                                       false,
                                                       XlsxImport::ColumnNaming::OriginLetters),
                         "d3 " << style << ": letters import " << err.toStdString());
                Table *tO = resO.tables.isEmpty() ? nullptr : findTable172(w, resO.tables.first());
                CHECK172(names(tO) == letters && longNames(tO) == timeForce,
                         "d3 " << style << ": OriginLetters names "
                               << names(tO).join(',').toStdString());
            }
        }
        std::cout << "  [OK] 172d app.import_xlsx column names follow the header in both styles\n";
    }

    if (g172Failures == 0)
        std::cout << "Suite 172 passed." << std::endl;
    else
        std::cerr << "Suite 172: " << g172Failures << " failure(s)." << std::endl;
    return g172Failures;
}
