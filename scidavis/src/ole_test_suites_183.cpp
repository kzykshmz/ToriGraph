/***************************************************************************
    File                 : ole_test_suites_183.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 183: MatrixValuesDialog JA<->EN
                           runtime retranslation, accessibleName sync across
                           GUI 1.0.0 toolbars/status-bar, Object Manager pin
                           button, Ribbon header toggles, Control Tabs toggle,
                           and gui.ui_lint(check_context_menus=true).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Graph.h"
#include "GraphInspectorDock.h"
#include "Matrix.h"
#include "ModernRibbonAndHud.h"
#include "OriginStyleUiManager.h"
#include "PythonAutomationServer.h"
#include "ScriptEdit.h"
#include "Table.h"
#include "future/matrix/MatrixView.h"
#include "future/table/TableView.h"

#include <QAbstractButton>
#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QGroupBox>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QPushButton>
#include <QRegularExpression>
#include <QStatusBar>
#include <QToolBar>
#include <QToolButton>
#include <iostream>

namespace {

int g183Failures = 0;

#define CHECK183(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 183" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g183Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump183(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

bool hasJapaneseChars183(const QString &s)
{
    return s.contains(QRegularExpression(QStringLiteral("[^\\x00-\\x7F]")));
}

struct AppWinGuard183
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard183(ApplicationWindow *ptr) : w(ptr)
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
            pump183(40);
        }
    }
    ~AppWinGuard183()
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
    ApplicationWindow *operator->() const { return w; }
};

QToolButton *findControlTabsToggle183(QWidget *root)
{
    if (!root)
        return nullptr;
    for (QToolButton *b : root->findChildren<QToolButton *>()) {
        if (!b)
            continue;
        if (b->arrowType() == Qt::LeftArrow || b->arrowType() == Qt::RightArrow) {
            if (b->toolTip().contains(QLatin1String("control tabs"), Qt::CaseInsensitive)
                || b->toolTip().contains(QString::fromUtf8("コントロールタブ"))) {
                return b;
            }
        }
    }
    return nullptr;
}

} // namespace

int runSuite183RuntimeRetranslationAndAccessibleNames(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    std::cout << "\n=== Suite 183: Runtime JA<->EN retranslation & accessibleName sync ===\n";
    g183Failures = 0;

    AppWinGuard183 app(new ApplicationWindow());
    ApplicationWindow *w = app.w;
    CHECK183(w != nullptr, ": ApplicationWindow created");
    if (!w)
        return 1;

    // -----------------------------------------------------------------------
    // 183a: MatrixValuesDialog JA -> EN (reopen) -> JA (live open)
    // -----------------------------------------------------------------------
    w->switchToJapanese();
    w->setUiStyleByName(QStringLiteral("gui_1_0_0"), false);
    pump183(30);

    Matrix *mat = w->newMatrix(QStringLiteral("M183"), 4, 4);
    CHECK183(mat != nullptr, "a: Matrix created");
    if (mat) {
        w->activateSubWindow(mat);
        pump183(20);
        mat->showMatrixValuesDialog();
        pump183(30);

        QDialog *dlg = mat->findChild<QDialog *>(QStringLiteral("MatrixValuesDialog"));
        CHECK183(dlg != nullptr && dlg->isVisible(), "a: MatrixValuesDialog opened in JA");
        if (dlg) {
            auto *guideGroup =
                    dlg->findChild<QGroupBox *>(QStringLiteral("matrixValuesVarGuideGroup"));
            auto *guideLbl =
                    dlg->findChild<QLabel *>(QStringLiteral("matrixValuesVarGuideLabel"));
            auto *fnAddBtn =
                    dlg->findChild<QPushButton *>(QStringLiteral("matrixValuesAddFuncBtn"));
            auto *formulaLbl =
                    dlg->findChild<QLabel *>(QStringLiteral("matrixValuesFormulaLabel"));
            auto *formulaEdit =
                    dlg->findChild<ScriptEdit *>(QStringLiteral("matrixValuesFormulaEdit"));
            auto *xBtn = dlg->findChild<QPushButton *>(QStringLiteral("matrixInsertXBtn"));
            auto *fnCombo = dlg->findChild<QComboBox *>(QStringLiteral("matrixValuesFuncCombo"));
            auto *btnBox =
                    dlg->findChild<QDialogButtonBox *>(QStringLiteral("matrixValuesButtonBox"));
            auto *okBtn = dlg->findChild<QPushButton *>(QStringLiteral("matrixValuesOkBtn"));

            CHECK183(hasJapaneseChars183(dlg->windowTitle()),
                     "a: JA MatrixValuesDialog windowTitle should be Japanese");
            CHECK183(hasJapaneseChars183(dlg->accessibleName()),
                     "a: JA MatrixValuesDialog accessibleName should be Japanese");
            CHECK183(guideGroup && hasJapaneseChars183(guideGroup->title())
                             && hasJapaneseChars183(guideGroup->accessibleName()),
                     "a: JA guideGroup title and accessibleName should be Japanese");
            CHECK183(guideLbl && hasJapaneseChars183(guideLbl->text())
                             && hasJapaneseChars183(guideLbl->accessibleName()),
                     "a: JA guideLbl text and accessibleName should be Japanese");
            CHECK183(fnAddBtn && hasJapaneseChars183(fnAddBtn->text())
                             && hasJapaneseChars183(fnAddBtn->accessibleName()),
                     "a: JA fnAddBtn text and accessibleName should be Japanese");
            CHECK183(formulaLbl && hasJapaneseChars183(formulaLbl->text())
                             && hasJapaneseChars183(formulaLbl->accessibleName()),
                     "a: JA formulaLbl text and accessibleName should be Japanese");
            CHECK183(xBtn && hasJapaneseChars183(xBtn->accessibleName()),
                     "a: JA matrixInsertXBtn accessibleName should be Japanese");
            CHECK183(fnCombo && hasJapaneseChars183(fnCombo->accessibleName()),
                     "a: JA matrixValuesFuncCombo accessibleName should be Japanese");
            CHECK183(formulaEdit && hasJapaneseChars183(formulaEdit->accessibleName()),
                     "a: JA matrixValuesFormulaEdit accessibleName should be Japanese");

            // Close -> switch JA -> EN -> reopen (reproduces #524 issue 1)
            dlg->close();
            pump183(20);
            w->switchToEnglish();
            pump183(30);
            mat->showMatrixValuesDialog();
            pump183(30);

            CHECK183(dlg->windowTitle() == QStringLiteral("Set Matrix Values - M183"),
                     "a: EN windowTitle mismatch: " << dlg->windowTitle().toStdString());
            CHECK183(dlg->accessibleName() == QStringLiteral("Set Matrix Values Dialog"),
                     "a: EN dialog accessibleName mismatch: "
                             << dlg->accessibleName().toStdString());
            CHECK183(guideGroup
                             && guideGroup->title()
                                     == QStringLiteral("Matrix Coordinates and Variables"),
                     "a: EN guideGroup title mismatch: "
                             << (guideGroup ? guideGroup->title().toStdString() : "<null>"));
            CHECK183(guideGroup
                             && guideGroup->accessibleName()
                                     == QStringLiteral("Matrix Coordinates and Variables Guide"),
                     "a: EN guideGroup accessibleName mismatch");
            CHECK183(guideLbl && guideLbl->text().contains(QStringLiteral("<b>Variables:</b>"))
                             && guideLbl->text().contains(QStringLiteral("Dimensions:"))
                             && !hasJapaneseChars183(guideLbl->text()),
                     "a: EN guideLbl text contains stale non-ASCII/JA");
            CHECK183(guideLbl
                             && guideLbl->accessibleName()
                                     == QStringLiteral("Matrix Formula Variables Reference"),
                     "a: EN guideLbl accessibleName mismatch");
            CHECK183(fnAddBtn && fnAddBtn->text() == QStringLiteral("Insert Function")
                             && fnAddBtn->accessibleName()
                                     == QStringLiteral("Insert Selected Function"),
                     "a: EN fnAddBtn text/accessibleName mismatch");
            CHECK183(formulaLbl && formulaLbl->text() == QStringLiteral("Formula:")
                             && formulaLbl->accessibleName()
                                     == QStringLiteral("Matrix Formula Label"),
                     "a: EN formulaLbl text/accessibleName mismatch");
            CHECK183(xBtn
                             && xBtn->accessibleName()
                                     == QStringLiteral("Insert x coordinate variable"),
                     "a: EN matrixInsertXBtn accessibleName mismatch");
            CHECK183(fnCombo
                             && fnCombo->accessibleName()
                                     == QStringLiteral("Matrix Formula Function Selector"),
                     "a: EN matrixValuesFuncCombo accessibleName mismatch");
            CHECK183(formulaEdit
                             && formulaEdit->accessibleName()
                                     == QStringLiteral("Matrix Values Formula Editor"),
                     "a: EN matrixValuesFormulaEdit accessibleName mismatch");
            CHECK183(btnBox
                             && btnBox->accessibleName()
                                     == QStringLiteral("Matrix Values Dialog Actions"),
                     "a: EN matrixValuesButtonBox accessibleName mismatch");
            CHECK183(okBtn
                             && okBtn->accessibleName()
                                     == QStringLiteral("Apply Matrix Formula and Close"),
                     "a: EN matrixValuesOkBtn accessibleName mismatch");

            // Live EN -> JA switch while dialog remains open
            w->switchToJapanese();
            pump183(30);
            CHECK183(hasJapaneseChars183(dlg->windowTitle())
                             && hasJapaneseChars183(dlg->accessibleName()),
                     "a: live EN->JA dialog title/accessibleName must return to Japanese");
            CHECK183(guideGroup && hasJapaneseChars183(guideGroup->title())
                             && hasJapaneseChars183(guideGroup->accessibleName()),
                     "a: live EN->JA guideGroup must return to Japanese");
            CHECK183(fnAddBtn && hasJapaneseChars183(fnAddBtn->text())
                             && hasJapaneseChars183(fnAddBtn->accessibleName()),
                     "a: live EN->JA fnAddBtn must return to Japanese");
            CHECK183(formulaLbl && hasJapaneseChars183(formulaLbl->text())
                             && hasJapaneseChars183(formulaLbl->accessibleName()),
                     "a: live EN->JA formulaLbl must return to Japanese");
            dlg->close();
            pump183(20);
        }
    }

    // -----------------------------------------------------------------------
    // 183b: GUI 1.0.0 toolbars, status bar, Object Manager pin button, Control Tabs toggle
    // -----------------------------------------------------------------------
    Table *tbl = w->newTable(QStringLiteral("T183"), 5, 2);
    MultiLayer *ml = w->newGraph(QStringLiteral("G183"));
    CHECK183(tbl != nullptr && ml != nullptr, "b: Table and MultiLayer created");
    if (GraphInspectorDock *insp = w->graphInspectorDock()) {
        insp->show();
        insp->setCollapsedRail(false);
    }
    w->switchToJapanese();
    w->setUiStyleByName(QStringLiteral("gui_1_0_0"), false);
    w->activateSubWindow(tbl);
    pump183(40);

    auto *tbStd = w->findChild<QToolBar *>(QStringLiteral("OriginToolbar_Standard"));
    auto *tbCol = w->findChild<QToolBar *>(QStringLiteral("OriginToolbar_Column"));
    auto *tbFmt = w->findChild<QToolBar *>(QStringLiteral("OriginToolbar_Format"));
    auto *tbTools = w->findChild<QToolBar *>(QStringLiteral("OriginToolbar_Tools"));
    auto *tb2D = w->findChild<QToolBar *>(QStringLiteral("OriginToolbar_2DGraphs"));
    auto *tbGraph = w->findChild<QToolBar *>(QStringLiteral("OriginToolbar_Graph"));
    auto *tbObj = w->findChild<QToolBar *>(QStringLiteral("OriginToolbar_ObjectEdit"));
    auto *importBtn = w->findChild<QToolButton *>(QStringLiteral("OriginTbStd_ImportBtn"));
    auto *stTarget = w->findChild<QLabel *>(QStringLiteral("OriginStatusTargetLabel"));
    auto *stStats = w->findChild<QLabel *>(QStringLiteral("OriginStatusStatsLabel"));
    auto *stCoord = w->findChild<QLabel *>(QStringLiteral("OriginStatusCoordLabel"));
    auto *stRecalc = w->findChild<QToolButton *>(QStringLiteral("OriginStatusAutoRecalcBtn"));
    auto *pinBtn = w->findChild<QToolButton *>(QStringLiteral("InspectorPinBtn"));
    QToolButton *tblCtrlToggle = findControlTabsToggle183(tbl);
    QToolButton *matCtrlToggle = findControlTabsToggle183(mat);

    CHECK183(tbStd && tbCol && tbFmt && tbTools && tb2D && tbGraph && tbObj,
             "b: all OriginToolbar_* found");
    CHECK183(importBtn && stTarget && stStats && stCoord && stRecalc && pinBtn,
             "b: status bar, import, and Object Manager pin button found");
    CHECK183(tblCtrlToggle != nullptr && matCtrlToggle != nullptr,
             "b: Table and Matrix Control Tabs toggles found");

    // Verify JA state first (ensure modern polish ran on toggles)
    if (tblCtrlToggle)
        tblCtrlToggle->ensurePolished();
    if (matCtrlToggle)
        matCtrlToggle->ensurePolished();
    if (pinBtn)
        pinBtn->ensurePolished();
    pump183(20);

    if (tbStd && importBtn && stTarget && pinBtn && tblCtrlToggle) {
        CHECK183(hasJapaneseChars183(tbStd->accessibleName()),
                 "b: JA OriginToolbar_Standard accessibleName should be Japanese");
        CHECK183(hasJapaneseChars183(importBtn->accessibleName()),
                 "b: JA OriginTbStd_ImportBtn accessibleName should be Japanese");
        CHECK183(hasJapaneseChars183(stTarget->accessibleName()),
                 "b: JA OriginStatusTargetLabel accessibleName should be Japanese");
        CHECK183(hasJapaneseChars183(pinBtn->accessibleName()),
                 "b: JA InspectorPinBtn accessibleName should be Japanese");
        CHECK183(hasJapaneseChars183(tblCtrlToggle->accessibleName()),
                 "b: JA Table Control Tabs toggle accessibleName should be Japanese");
    }

    // Switch JA -> EN in GUI 1.0.0
    w->switchToEnglish();
    pump183(40);

    struct TbExpected {
        QToolBar *tb;
        const char *enTitle;
    };
    const TbExpected expectedTbs[] = {
        { tbStd, "Standard" },  { tbCol, "Column" },    { tbFmt, "Format" },
        { tbTools, "Tools" },   { tb2D, "2D Graphs" },  { tbGraph, "Graph" },
        { tbObj, "Object Edit" },
    };
    for (const TbExpected &item : expectedTbs) {
        CHECK183(item.tb && item.tb->windowTitle() == QString::fromLatin1(item.enTitle)
                         && item.tb->accessibleName() == QString::fromLatin1(item.enTitle),
                 "b: EN toolbar " << item.enTitle << " accessibleName mismatch: '"
                         << (item.tb ? item.tb->accessibleName().toStdString() : "<null>") << "'");
    }
    CHECK183(importBtn && importBtn->toolTip() == QStringLiteral("Import...")
                     && importBtn->accessibleName() == QStringLiteral("Import..."),
             "b: EN OriginTbStd_ImportBtn accessibleName mismatch: '"
                     << (importBtn ? importBtn->accessibleName().toStdString() : "<null>") << "'");
    CHECK183(stTarget && stTarget->accessibleName() == QStringLiteral("Active Window Indicator"),
             "b: EN OriginStatusTargetLabel accessibleName mismatch");
    CHECK183(stStats
                     && stStats->accessibleName()
                             == QStringLiteral("Worksheet Selection Statistics"),
             "b: EN OriginStatusStatsLabel accessibleName mismatch");
    CHECK183(stCoord && stCoord->accessibleName() == QStringLiteral("Cursor or Cell Coordinate"),
             "b: EN OriginStatusCoordLabel accessibleName mismatch");
    CHECK183(stRecalc && stRecalc->accessibleName() == QStringLiteral("Auto Recalculate Indicator")
                     && !hasJapaneseChars183(stRecalc->text())
                     && !hasJapaneseChars183(stRecalc->toolTip()),
             "b: EN OriginStatusAutoRecalcBtn text/toolTip/accessibleName mismatch");
    CHECK183(pinBtn
                     && pinBtn->toolTip()
                             == QStringLiteral("Pin Inspector Open (Prevent Auto-Collapse)")
                     && pinBtn->accessibleName()
                             == QStringLiteral("Pin Inspector Open (Prevent Auto-Collapse)"),
             "b: EN InspectorPinBtn accessibleName mismatch: '"
                     << (pinBtn ? pinBtn->accessibleName().toStdString() : "<null>") << "'");
    CHECK183(tblCtrlToggle && tblCtrlToggle->toolTip() == QStringLiteral("Show/hide control tabs")
                     && tblCtrlToggle->accessibleName()
                             == QStringLiteral("Show/hide control tabs"),
             "b: EN Table Control Tabs toggle accessibleName mismatch: '"
                     << (tblCtrlToggle ? tblCtrlToggle->accessibleName().toStdString() : "<null>")
                     << "'");
    CHECK183(matCtrlToggle && matCtrlToggle->toolTip() == QStringLiteral("Show/hide control tabs")
                     && matCtrlToggle->accessibleName()
                             == QStringLiteral("Show/hide control tabs"),
             "b: EN Matrix Control Tabs toggle accessibleName mismatch");

    // -----------------------------------------------------------------------
    // 183c: Ribbon header toggles & Control Tabs toggle across JA <-> EN + ui_lint
    // -----------------------------------------------------------------------
    w->switchToJapanese();
    w->setUiStyleByName(QStringLiteral("torigraph"), false);
    w->activateSubWindow(tbl);
    pump183(40);

    auto *hdrExp = w->findChild<QToolButton *>(QStringLiteral("RibbonHeaderExplorerBtn"));
    auto *hdrLog = w->findChild<QToolButton *>(QStringLiteral("RibbonHeaderLogBtn"));
    auto *hdrInsp = w->findChild<QToolButton *>(QStringLiteral("RibbonHeaderInspectorBtn"));
    auto *hdrMin = w->findChild<QToolButton *>(QStringLiteral("RibbonHeaderMinimizeBtn"));
    CHECK183(hdrExp && hdrLog && hdrInsp && hdrMin, "c: Ribbon header toggle buttons found");

    for (QToolButton *b : { hdrExp, hdrLog, hdrInsp, hdrMin }) {
        if (b)
            b->ensurePolished();
    }
    pump183(20);
    if (hdrExp && hdrLog && hdrInsp) {
        CHECK183(hasJapaneseChars183(hdrExp->accessibleName()),
                 "c: JA RibbonHeaderExplorerBtn accessibleName should be Japanese");
        CHECK183(hasJapaneseChars183(hdrLog->accessibleName()),
                 "c: JA RibbonHeaderLogBtn accessibleName should be Japanese");
        CHECK183(hasJapaneseChars183(hdrInsp->accessibleName()),
                 "c: JA RibbonHeaderInspectorBtn accessibleName should be Japanese");
    }

    w->switchToEnglish();
    pump183(40);

    CHECK183(hdrExp && hdrExp->accessibleName() == QStringLiteral("Toggle Explorer Panel (Ctrl+E)"),
             "c: EN RibbonHeaderExplorerBtn accessibleName mismatch: '"
                     << (hdrExp ? hdrExp->accessibleName().toStdString() : "<null>") << "'");
    CHECK183(hdrLog && hdrLog->accessibleName() == QStringLiteral("Toggle Results Log Panel"),
             "c: EN RibbonHeaderLogBtn accessibleName mismatch: '"
                     << (hdrLog ? hdrLog->accessibleName().toStdString() : "<null>") << "'");
    CHECK183(hdrInsp
                     && hdrInsp->accessibleName()
                             == QStringLiteral("Toggle Graph Inspector Dock (Ctrl+Shift+I)"),
             "c: EN RibbonHeaderInspectorBtn accessibleName mismatch: '"
                     << (hdrInsp ? hdrInsp->accessibleName().toStdString() : "<null>") << "'");
    CHECK183(hdrMin
                     && hdrMin->accessibleName()
                             == QStringLiteral("Minimize or Expand Ribbon (Ctrl+F1)"),
             "c: EN RibbonHeaderMinimizeBtn accessibleName mismatch: '"
                     << (hdrMin ? hdrMin->accessibleName().toStdString() : "<null>") << "'");
    CHECK183(tblCtrlToggle && tblCtrlToggle->accessibleName()
                     == QStringLiteral("Show/hide control tabs"),
             "c: EN Ribbon Table Control Tabs toggle accessibleName mismatch");

    // Round-trip EN -> JA check
    w->switchToJapanese();
    pump183(40);
    CHECK183(hdrExp && hasJapaneseChars183(hdrExp->accessibleName()),
             "c: EN->JA RibbonHeaderExplorerBtn accessibleName must return to Japanese");
    CHECK183(hdrInsp && hasJapaneseChars183(hdrInsp->accessibleName()),
             "c: EN->JA RibbonHeaderInspectorBtn accessibleName must return to Japanese");
    CHECK183(pinBtn && hasJapaneseChars183(pinBtn->accessibleName()),
             "c: EN->JA InspectorPinBtn accessibleName must return to Japanese");

    // gui.ui_lint(check_context_menus=true, check_mnemonics=true) across GUI 1.0.0 and Ribbon (JA & EN)
    PythonAutomationServer srv(w);
    auto runUiLint = [&](const char *tag, MyWidget *win) {
        w->activateSubWindow(win);
        pump183(25);
        QJsonObject req;
        req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
        req[QStringLiteral("id")] = 18301;
        req[QStringLiteral("method")] = QStringLiteral("gui.ui_lint");
        req[QStringLiteral("params")] = QJsonObject {
            { QStringLiteral("check_mnemonics"), true },
            { QStringLiteral("check_context_menus"), true }
        };
        const QJsonObject resp = srv.handleRpcRequest(req);
        const QJsonObject res = resp.value(QStringLiteral("result")).toObject();
        const QJsonArray probs = res.value(QStringLiteral("problems")).toArray();
        if (!res.value(QStringLiteral("ok")).toBool(false) || !probs.isEmpty()) {
            for (const QJsonValue &pv : probs) {
                std::cerr << "  [183 ui_lint " << tag << "] "
                          << pv.toObject().value(QStringLiteral("message")).toString().toStdString()
                          << std::endl;
            }
        }
        CHECK183(res.value(QStringLiteral("ok")).toBool(false) && probs.isEmpty(),
                 "c: gui.ui_lint(check_context_menus=true) failed for " << tag);
    };

    for (bool useEn : { false, true }) {
        if (useEn)
            w->switchToEnglish();
        else
            w->switchToJapanese();

        w->setUiStyleByName(QStringLiteral("gui_1_0_0"), false);
        pump183(35);
        runUiLint(useEn ? "GUI100_EN_Graph" : "GUI100_JA_Graph", ml);
        runUiLint(useEn ? "GUI100_EN_Table" : "GUI100_JA_Table", tbl);
        runUiLint(useEn ? "GUI100_EN_Matrix" : "GUI100_JA_Matrix", mat);

        w->setUiStyleByName(QStringLiteral("torigraph"), false);
        pump183(35);
        runUiLint(useEn ? "Ribbon_EN_Graph" : "Ribbon_JA_Graph", ml);
        runUiLint(useEn ? "Ribbon_EN_Table" : "Ribbon_JA_Table", tbl);
        runUiLint(useEn ? "Ribbon_EN_Matrix" : "Ribbon_JA_Matrix", mat);
    }

    if (g183Failures == 0)
        std::cout << "[PASS] Suite 183\n";
    else
        std::cerr << "[FAIL] Suite 183: " << g183Failures << " failure(s)\n";
    return g183Failures;
}
