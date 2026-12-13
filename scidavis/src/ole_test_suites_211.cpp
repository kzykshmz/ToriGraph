/***************************************************************************
    File                 : ole_test_suites_211.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 211 (#853 & #852 #2):
                           1) #853: AsciiTableImportFilter::hasDataPreamble()
                              and importLabTextDataInternal() must NOT
                              misclassify the header and leading numeric
                              rows above a 3-col mixed outlier row
                              ("3,OVER,OVER") as instrument preamble, while
                              still detecting genuine preambles above such
                              a table.
                           2) #852 #2: Visible QTabBar widgets in torigraph
                              mode (ModernRibbonTabBar, WorkspaceTabBar,
                              DockTabBar*, Workbook tabs) must have unique
                              objectName and non-empty localized
                              accessibleName across EN <-> JA switches.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "MultiLayer.h"
#include "PythonAutomationServer.h"
#include "Table.h"
#include "Workbook.h"
#include "future/core/column/Column.h"
#include "future/table/AsciiTableImportFilter.h"
#include "future/table/future_Table.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QTabBar>
#include <QTemporaryDir>

#include <cmath>
#include <iostream>
#include <memory>

namespace {

int g211Failures = 0;

#define CHECK211(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 211 " << msg << " (line " << __LINE__ << ")" << std::endl;        \
            ++g211Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump211(int ms = 35)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

bool hasJapaneseChars211(const QString &s)
{
    return s.contains(QRegularExpression(
            QStringLiteral("[\\x{3000}-\\x{30FF}\\x{4E00}-\\x{9FFF}\\x{FF00}-\\x{FFEF}]")));
}

struct AppWinGuard211
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard211(ApplicationWindow *ptr) : w(ptr)
    {
        if (w) {
            w->setHeadlessMode(true);
            w->setAttribute(Qt::WA_DontShowOnScreen, true);
            w->applyUserSettings();
            w->confirmCloseTable = false;
            w->confirmCloseMatrix = false;
            w->confirmClosePlot2D = false;
            w->confirmClosePlot3D = false;
            w->confirmCloseFolder = false;
            w->confirmCloseNotes = false;
            w->resize(1280, 860);
            w->show();
            pump211(50);
        }
    }
    ~AppWinGuard211()
    {
        if (w) {
            w->savedProject();
            w->setOleEmbeddedMode(true);
            delete w;
            w = nullptr;
        }
        QCoreApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
};

QJsonObject callRpc211(PythonAutomationServer &srv, const QString &method,
                       const QJsonObject &params)
{
    QJsonObject req;
    req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    req[QStringLiteral("id")] = 21101;
    req[QStringLiteral("method")] = method;
    req[QStringLiteral("params")] = params;
    const QJsonObject resp = srv.handleRpcRequest(req);
    QCoreApplication::processEvents();
    return resp;
}

QByteArray makeMixed3ColRows211(bool includeHeader, bool row4HasLod, const QByteArray &preamble)
{
    QByteArray out = preamble;
    if (includeHeader)
        out += "X,Y_90,Y_80\n";
    out += "1,10.5,10.5\n";
    out += "2,20.5,20.5\n";
    out += "3,OVER,OVER\n";
    out += row4HasLod ? "4,40.5,<0.01\n" : "4,40.5,40.5\n";
    out += "5,50.5,<0.01\n";
    for (int r = 6; r <= 10; ++r) {
        const QByteArray v = QByteArray::number(r * 10) + ".5";
        out += QByteArray::number(r) + "," + v + "," + v + "\n";
    }
    return out;
}

} // namespace

int runSuite211CsvPreambleMixedAndTabBarA11y(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    std::cout << "\n=== Suite 211: #853 3-col mixed CSV preamble & #852 QTabBar a11y ===\n";
    g211Failures = 0;

    // -----------------------------------------------------------------------
    // 211a: #853 3-column mixed CSV preamble misdetection
    // -----------------------------------------------------------------------
    {
        AppWinGuard211 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK211(w != nullptr, "a: ApplicationWindow created");
        QTemporaryDir tmp;
        CHECK211(tmp.isValid(), "a: QTemporaryDir valid");
        if (w && tmp.isValid()) {
            PythonAutomationServer srv(w);
            auto writeCsv = [&](const QString &name, const QByteArray &bytes) -> QString {
                const QString p = tmp.filePath(name);
                QFile f(p);
                if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                    f.write(bytes);
                    f.close();
                }
                return p;
            };

            // Exact #853 repro: X,Y_90,Y_80 + 10 rows with row 3 = 3,OVER,OVER and row 5 = 5,50.5,<0.01
            const QByteArray exactBytes = makeMixed3ColRows211(true, false, QByteArray());
            const QString exactPath = writeCsv(QStringLiteral("mixed_3col_exact.csv"), exactBytes);
            CHECK211(!AsciiTableImportFilter::hasDataPreamble(exactBytes, exactPath),
                     "a1: exact 3-col mixed CSV must NOT trigger hasDataPreamble");

            AsciiTableImportFilter::ImportReport guiRep;
            std::unique_ptr<future::Table> guiTbl(AsciiTableImportFilter::importDroppedTextData(
                    exactBytes, QStringLiteral("GuiMixed211"), exactPath, &guiRep));
            CHECK211(guiTbl != nullptr && guiRep.preamble.isEmpty(),
                     "a1: GUI importDroppedTextData preamble must be empty, got '"
                             << guiRep.preamble.toStdString() << "'");
            if (guiTbl) {
                CHECK211(guiTbl->columnCount() == 3 && guiTbl->rowCount() == 10,
                         "a1: GUI cols=" << guiTbl->columnCount()
                                         << " rows=" << guiTbl->rowCount());
                if (guiTbl->columnCount() == 3 && guiTbl->rowCount() == 10) {
                    Column *cx = guiTbl->column(0);
                    Column *cy90 = guiTbl->column(1);
                    Column *cy80 = guiTbl->column(2);
                    CHECK211(cx->name() == QLatin1String("X")
                                     && cy90->name() == QLatin1String("Y_90")
                                     && cy80->name() == QLatin1String("Y_80"),
                             "a1: GUI header names mismatch");
                    CHECK211(cx->columnMode() == SciDAVis::ColumnMode::Numeric
                                     && std::abs(cx->valueAt(0) - 1.0) < 1e-9
                                     && std::abs(cx->valueAt(2) - 3.0) < 1e-9
                                     && cy90->columnMode() == SciDAVis::ColumnMode::Numeric
                                     && cy90->isInvalid(2)
                                     && std::abs(cy90->valueAt(0) - 10.5) < 1e-9
                                     && std::abs(cy90->valueAt(3) - 40.5) < 1e-9,
                             "a1: GUI X numeric 1..10 & Y_90 numeric with row 2 marked invalid");
                    CHECK211(cy80->columnMode() == SciDAVis::ColumnMode::Text
                                     && cy80->textAt(2) == QLatin1String("OVER")
                                     && cy80->textAt(4) == QLatin1String("<0.01"),
                             "a1: GUI Y_80 must be Text with OVER & <0.01");
                }
            }

            // Default app.import_csv via JSON-RPC
            const QJsonObject impResp = callRpc211(
                    srv, QStringLiteral("app.import_csv"),
                    QJsonObject { { QStringLiteral("path"), exactPath } });
            CHECK211(!impResp.contains(QStringLiteral("error")), "a1: RPC app.import_csv succeeded");
            const QString tblName =
                    impResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("name")).toString();
            const QJsonObject info = callRpc211(
                    srv, QStringLiteral("table.get_info"),
                    QJsonObject { { QStringLiteral("table"), tblName } })
                                             .value(QStringLiteral("result"))
                                             .toObject();
            const QJsonArray cols = info.value(QStringLiteral("columns")).toArray();
            CHECK211(cols.size() == 3 && info.value(QStringLiteral("rows")).toInt() == 10,
                     "a1: RPC cols=" << cols.size()
                                     << " rows=" << info.value(QStringLiteral("rows")).toInt());
            if (cols.size() == 3) {
                CHECK211(cols[0].toObject().value(QStringLiteral("name")).toString()
                                         == QLatin1String("X")
                                 && cols[1].toObject().value(QStringLiteral("name")).toString()
                                         == QLatin1String("Y_90")
                                 && cols[2].toObject().value(QStringLiteral("name")).toString()
                                         == QLatin1String("Y_80"),
                         "a1: RPC header names mismatch");
                CHECK211(cols[1].toObject().value(QStringLiteral("mode")).toString()
                                         == QLatin1String("numeric")
                                 && cols[2].toObject().value(QStringLiteral("mode")).toString()
                                         == QLatin1String("text"),
                         "a1: RPC Y_90 must be numeric and Y_80 must be text");
            }
            const QJsonObject c21 = callRpc211(
                    srv, QStringLiteral("table.get_cell"),
                    QJsonObject { { QStringLiteral("table"), tblName },
                                  { QStringLiteral("row"), 2 },
                                  { QStringLiteral("col"), 1 } })
                                            .value(QStringLiteral("result"))
                                            .toObject();
            CHECK211(c21.value(QStringLiteral("invalid")).toBool(false)
                             && c21.value(QStringLiteral("text")).toString() == QLatin1String("OVER")
                             && c21.value(QStringLiteral("value")).toString()
                                     == QLatin1String("OVER"),
                     "a1: RPC table.get_cell(2, 1) must preserve OVER");
            const QJsonObject c42 = callRpc211(
                    srv, QStringLiteral("table.get_cell"),
                    QJsonObject { { QStringLiteral("table"), tblName },
                                  { QStringLiteral("row"), 4 },
                                  { QStringLiteral("col"), 2 } })
                                            .value(QStringLiteral("result"))
                                            .toObject();
            CHECK211(c42.value(QStringLiteral("text")).toString() == QLatin1String("<0.01"),
                     "a1: RPC table.get_cell(4, 2) must be '<0.01'");

            // Variant a2: row 4 immediately below 3,OVER,OVER also has <0.01 (bestStartAllNumeric == false)
            const QByteArray lodNextBytes = makeMixed3ColRows211(true, true, QByteArray());
            const QString lodNextPath =
                    writeCsv(QStringLiteral("mixed_3col_lod_next.csv"), lodNextBytes);
            CHECK211(!AsciiTableImportFilter::hasDataPreamble(lodNextBytes, lodNextPath),
                     "a2: mixed CSV with 4,40.5,<0.01 must NOT trigger hasDataPreamble");
            const QJsonObject imp2 = callRpc211(
                    srv, QStringLiteral("app.import_csv"),
                    QJsonObject { { QStringLiteral("path"), lodNextPath } })
                                             .value(QStringLiteral("result"))
                                             .toObject();
            const QString t2Name = imp2.value(QStringLiteral("name")).toString();
            const QJsonObject info2 = callRpc211(
                    srv, QStringLiteral("table.get_info"),
                    QJsonObject { { QStringLiteral("table"), t2Name } })
                                              .value(QStringLiteral("result"))
                                              .toObject();
            CHECK211(info2.value(QStringLiteral("rows")).toInt() == 10
                             && info2.value(QStringLiteral("columns"))
                                             .toArray()[0]
                                             .toObject()
                                             .value(QStringLiteral("name"))
                                             .toString()
                                     == QLatin1String("X"),
                     "a2: mixed CSV with 4,40.5,<0.01 kept header X and 10 rows");

            // Variant a3: genuine metadata preamble above the same 3-col mixed CSV still detected
            const QByteArray preBytes =
                    makeMixed3ColRows211(true, false, "Device: XRD\nOperator: Tanaka\n\n");
            const QString prePath = writeCsv(QStringLiteral("mixed_3col_preamble.csv"), preBytes);
            CHECK211(AsciiTableImportFilter::hasDataPreamble(preBytes, prePath),
                     "a3: genuine metadata preamble above 3-col mixed CSV must be detected");
            AsciiTableImportFilter::ImportReport preRep;
            std::unique_ptr<future::Table> preTbl(AsciiTableImportFilter::importDroppedTextData(
                    preBytes, QStringLiteral("PreMixed211"), prePath, &preRep));
            CHECK211(preTbl && preRep.preamble.contains(QLatin1String("Device: XRD"))
                             && preTbl->columnCount() == 3 && preTbl->rowCount() == 10
                             && preTbl->column(0)->name() == QLatin1String("X"),
                     "a3: genuine preamble preserved and all 10 data rows kept under X,Y_90,Y_80");

            // Variant a4: headerless 3-col mixed CSV keeps all 10 rows without preamble
            const QByteArray hdrlessBytes = makeMixed3ColRows211(false, false, QByteArray());
            const QString hdrlessPath =
                    writeCsv(QStringLiteral("mixed_3col_headerless.csv"), hdrlessBytes);
            CHECK211(!AsciiTableImportFilter::hasDataPreamble(hdrlessBytes, hdrlessPath),
                     "a4: headerless 3-col mixed CSV must NOT trigger hasDataPreamble");
            std::unique_ptr<future::Table> hlTbl(AsciiTableImportFilter::importDroppedTextData(
                    hdrlessBytes, QStringLiteral("HdrlessMixed211"), hdrlessPath, nullptr));
            CHECK211(hlTbl && hlTbl->columnCount() == 3 && hlTbl->rowCount() == 10,
                     "a4: headerless 3-col mixed CSV must keep all 10 rows");
        }
    }

    // -----------------------------------------------------------------------
    // 211b: #852 #2 Visible QTabBar objectName & localized accessibleName
    // -----------------------------------------------------------------------
    {
        AppWinGuard211 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK211(w != nullptr, "b: ApplicationWindow created");
        if (w) {
            w->setUiStyleByName(QStringLiteral("torigraph"), false);
            w->setTabbedWorkspaceView(true);
            w->switchToEnglish();
            pump211(50);

            Table *t1 = w->newTable(QStringLiteral("BookTab211_1"), 5, 2);
            Table *t2 = w->newTable(QStringLiteral("BookTab211_2"), 5, 2);
            MultiLayer *ml = w->newGraph(QStringLiteral("GraphTab211"));
            CHECK211(t1 && t2 && ml, "b: created tables and graph");
            if (t1 && t2) {
                WorkbookManager *wb = WorkbookManager::instance(w);
                CHECK211(wb != nullptr, "b: WorkbookManager::instance exists");
                if (wb) {
                    QString err;
                    wb->createBookFromTables(QStringLiteral("WB211"), { t1, t2 }, t1, &err);
                }
            }
            // Show both tabified docks so the QMainWindow dock QTabBar is visible too
            if (QDockWidget *undoDock = w->findChild<QDockWidget *>(QStringLiteral("UndoHistoryDock")))
                undoDock->show();
            if (QDockWidget *inspDock =
                        w->findChild<QDockWidget *>(QStringLiteral("GraphInspectorDock"))) {
                inspDock->show();
                inspDock->raise();
            }
            if (t1)
                w->activateSubWindow(t1);
            pump211(60);

            auto checkVisibleTabBars = [&](const char *phase, bool expectJa) {
                const QList<QTabBar *> allBars = w->findChildren<QTabBar *>();
                int visibleCount = 0;
                QSet<QString> seenNames;
                bool sawRibbon = false;
                bool sawWorkspace = false;
                bool sawDock = false;
                bool sawWorkbook = false;
                for (QTabBar *tb : allBars) {
                    if (!tb || !tb->isVisible())
                        continue;
                    ++visibleCount;
                    const QString obj = tb->objectName();
                    const QString acc = tb->accessibleName();
                    CHECK211(!obj.isEmpty(),
                             phase << ": visible QTabBar has empty objectName");
                    if (!obj.isEmpty()) {
                        CHECK211(!seenNames.contains(obj),
                                 phase << ": duplicate visible QTabBar objectName '"
                                       << obj.toStdString() << "'");
                        seenNames.insert(obj);
                    }
                    CHECK211(!acc.isEmpty(),
                             phase << ": visible QTabBar '" << obj.toStdString()
                                   << "' has empty accessibleName");
                    if (obj == QLatin1String("ModernRibbonTabBar")
                        || obj == QLatin1String("WorkspaceTabBar")
                        || obj.startsWith(QLatin1String("DockTabBar"))
                        || obj == QLatin1String("torigraph_workbook_tabs")) {
                        CHECK211(hasJapaneseChars211(acc) == expectJa,
                                 phase << ": QTabBar '" << obj.toStdString()
                                       << "' accessibleName='" << acc.toStdString()
                                       << "' expectJa=" << expectJa);
                    }
                    if (obj == QLatin1String("ModernRibbonTabBar"))
                        sawRibbon = true;
                    else if (obj == QLatin1String("WorkspaceTabBar"))
                        sawWorkspace = true;
                    else if (obj.startsWith(QLatin1String("DockTabBar")))
                        sawDock = true;
                    else if (obj == QLatin1String("torigraph_workbook_tabs"))
                        sawWorkbook = true;
                }
                CHECK211(visibleCount >= 3 && sawRibbon && sawWorkspace && sawDock && sawWorkbook,
                         phase << ": expected ribbon=" << sawRibbon << " workspace=" << sawWorkspace
                               << " dock=" << sawDock << " workbook=" << sawWorkbook
                               << " visible=" << visibleCount);
            };

            checkVisibleTabBars("b-EN-1", false);
            w->switchToJapanese();
            pump211(50);
            checkVisibleTabBars("b-JA", true);
            w->switchToEnglish();
            pump211(50);
            checkVisibleTabBars("b-EN-2", false);

            PythonAutomationServer srv(w);
            const QJsonObject lintRes = callRpc211(
                    srv, QStringLiteral("gui.ui_lint"),
                    QJsonObject { { QStringLiteral("window"), QStringLiteral("main") },
                                  { QStringLiteral("check_mnemonics"), true },
                                  { QStringLiteral("check_context_menus"), true } })
                                                .value(QStringLiteral("result"))
                                                .toObject();
            CHECK211(lintRes.value(QStringLiteral("ok")).toBool(false)
                             && lintRes.value(QStringLiteral("problems")).toArray().isEmpty(),
                     "b: gui.ui_lint in torigraph mode must be clean");
        }
    }

    CHECK_COND(g211Failures == 0, "211: " << g211Failures << " failure(s)");
    std::cout << "[PASS] Suite 211: #853 mixed CSV & #852 QTabBar a11y passed!\n";
    return 0;
}
