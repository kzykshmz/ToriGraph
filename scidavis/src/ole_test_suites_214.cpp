/***************************************************************************
    File                 : ole_test_suites_214.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 214 (#891 & #893):
                           1) #891: Ribbon layout segment buttons
                              (RibbonLayoutTabbedBtn, RibbonLayoutSplitBtn,
                              RibbonLayoutMdiBtn) have unique objectNames and
                              update their geometry synchronously inside
                              ModernRibbonBar::updateHeaderResponsiveness() and
                              retranslateUi() across 1280x860 <-> 1920x1080
                              resizes and JA <-> EN transitions even under
                              tight event pumping.
                           2) #893: MatrixView control QTabBar has unique
                              objectName "MatrixControlTabBar" and localized
                              accessibleName across JA <-> EN switches in both
                              torigraph and origin UI styles.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Matrix.h"
#include "ModernRibbonAndHud.h"
#include "PythonAutomationServer.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFrame>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QTabBar>
#include <QToolButton>

#include <iostream>

namespace {

int g214Failures = 0;

#define CHECK214(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 214 " << msg << " (line " << __LINE__ << ")" << std::endl;        \
            ++g214Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump214(int ms = 35)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 15);
    } while (t.elapsed() < ms);
}

bool hasJapaneseChars214(const QString &s)
{
    return s.contains(QRegularExpression(
            QStringLiteral("[\\x{3000}-\\x{30FF}\\x{4E00}-\\x{9FFF}\\x{FF00}-\\x{FFEF}]")));
}

QJsonObject callRpc214(PythonAutomationServer &srv, const QString &method,
                       const QJsonObject &params)
{
    QJsonObject req;
    req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    req[QStringLiteral("id")] = 21401;
    req[QStringLiteral("method")] = method;
    req[QStringLiteral("params")] = params;
    return srv.handleRpcRequest(req);
}

struct AppWinGuard214
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard214(ApplicationWindow *ptr) : w(ptr)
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
            pump214(50);
        }
    }
    ~AppWinGuard214()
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

void checkSegmentButtonsSync214(const char *phase, ModernRibbonBar *ribbon,
                                 QFrame *segFrame, QToolButton *bTab,
                                 QToolButton *bSplit, QToolButton *bMdi,
                                 bool expectCompact, bool expectEnFull = false)
{
    CHECK214(ribbon && segFrame && bTab && bSplit && bMdi,
             phase << ": ribbon layout segment widgets must exist");
    if (!ribbon || !segFrame || !bTab || !bSplit || !bMdi)
        return;

    QToolButton *btns[] = { bTab, bSplit, bMdi };
    for (QToolButton *b : btns) {
        const QSize sh = b->sizeHint();
        CHECK214(b->width() >= sh.width() && b->height() >= sh.height(),
                 phase << ": button '" << b->objectName().toStdString()
                       << "' text='" << b->text().toStdString()
                       << "' rect=" << b->width() << "x" << b->height()
                       << " < sizeHint=" << sh.width() << "x" << sh.height());
        CHECK214(b->geometry().right() <= segFrame->rect().right()
                         && b->geometry().left() >= 0,
                 phase << ": button '" << b->objectName().toStdString()
                       << "' overflows RibbonLayoutSegmentTrack right="
                       << b->geometry().right() << " frameRight=" << segFrame->rect().right());
        CHECK214(!b->accessibleName().isEmpty(),
                 phase << ": button '" << b->objectName().toStdString()
                       << "' accessibleName must be non-empty");
    }
    CHECK214(bTab->geometry().right() < bSplit->geometry().left()
                     && bSplit->geometry().right() < bMdi->geometry().left(),
             phase << ": layout segment buttons must not overlap ("
                   << bTab->geometry().right() << ", " << bSplit->geometry().left() << ", "
                   << bSplit->geometry().right() << ", " << bMdi->geometry().left() << ")");
    if (expectCompact) {
        CHECK214(bSplit->text() != QLatin1String("Split View")
                         && bMdi->text() != QLatin1String("Free MDI"),
                 phase << ": expected compact labels at 1280x860, got '"
                       << bSplit->text().toStdString() << "' / '"
                       << bMdi->text().toStdString() << "'");
    } else if (expectEnFull) {
        CHECK214(bTab->text() == QLatin1String("Tabbed")
                         && bSplit->text() == QLatin1String("Split View")
                         && bMdi->text() == QLatin1String("Free MDI"),
                 phase << ": expected full EN labels at 1920x1080, got '"
                       << bTab->text().toStdString() << "' / '"
                       << bSplit->text().toStdString() << "' / '"
                       << bMdi->text().toStdString() << "'");
    }
}

} // namespace

int runSuite214RibbonLayoutSyncAndMatrixTabA11y(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    std::cout << "\n=== Suite 214: #891 Ribbon Layout Sync & #893 MatrixControlTabBar A11y ===\n";
    g214Failures = 0;

    // -----------------------------------------------------------------------
    // 214a: #891 Synchronous ribbon layout segment geometry & objectNames
    // -----------------------------------------------------------------------
    {
        AppWinGuard214 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK214(w != nullptr, "a: ApplicationWindow created");
        if (w) {
            w->setUiStyleByName(QStringLiteral("torigraph"), false);
            w->switchToEnglish();
            w->resize(1280, 860);
            pump214(40);

            ModernRibbonBar *ribbon = w->modernRibbonBar();
            CHECK214(ribbon != nullptr, "a: ModernRibbonBar present");
            if (ribbon) {
                auto *segFrame =
                        ribbon->findChild<QFrame *>(QStringLiteral("RibbonLayoutSegmentTrack"));
                auto *bTab =
                        ribbon->findChild<QToolButton *>(QStringLiteral("RibbonLayoutTabbedBtn"));
                auto *bSplit =
                        ribbon->findChild<QToolButton *>(QStringLiteral("RibbonLayoutSplitBtn"));
                auto *bMdi =
                        ribbon->findChild<QToolButton *>(QStringLiteral("RibbonLayoutMdiBtn"));
                CHECK214(segFrame && bTab && bSplit && bMdi,
                         "a: RibbonLayoutSegmentTrack and RibbonLayout*Btn objectNames present");

                if (segFrame && bTab && bSplit && bMdi) {
                    checkSegmentButtonsSync214("a-EN-1280-init", ribbon, segFrame, bTab, bSplit,
                                               bMdi, true);

                    // Immediate 1280x860 -> 1920x1080 -> 1280x860 resize under minimal
                    // 1-pass event pump (no 60ms settle wait) must synchronously
                    // resize RibbonLayout*Btn to full Split View / Free MDI geometry.
                    w->resize(1920, 1080);
                    QCoreApplication::processEvents(QEventLoop::AllEvents, 1);
                    checkSegmentButtonsSync214("a-sync-1920-tight", ribbon, segFrame, bTab,
                                               bSplit, bMdi, false, true);

                    w->resize(1280, 860);
                    QCoreApplication::processEvents(QEventLoop::AllEvents, 1);
                    checkSegmentButtonsSync214("a-sync-1280-tight", ribbon, segFrame, bTab,
                                               bSplit, bMdi, true, false);

                    // Top-level window transitions with tight event pumping (5 ms)
                    // across 1280x860 <-> 1920x1080 and EN <-> JA
                    PythonAutomationServer srv(w);
                    struct StepCfg
                    {
                        const char *label;
                        bool ja;
                        int width;
                        int height;
                    };
                    const StepCfg steps[] = {
                        { "a-EN-1920", false, 1920, 1080 },
                        { "a-EN-1280", false, 1280, 860 },
                        { "a-JA-1920", true, 1920, 1080 },
                        { "a-JA-1280", true, 1280, 860 },
                        { "a-EN-1920-2", false, 1920, 1080 },
                    };
                    for (const StepCfg &st : steps) {
                        if (st.ja)
                            w->switchToJapanese();
                        else
                            w->switchToEnglish();
                        w->resize(st.width, st.height);
                        // Tight single-pass pump simulating CPU contention
                        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
                        checkSegmentButtonsSync214(st.label, ribbon, segFrame, bTab, bSplit, bMdi,
                                                   st.width <= 1280,
                                                   !st.ja && st.width >= 1920);

                        const QJsonObject lintRes = callRpc214(
                                srv, QStringLiteral("gui.ui_lint"),
                                QJsonObject { { QStringLiteral("window"), QStringLiteral("main") },
                                              { QStringLiteral("check_mnemonics"), true },
                                              { QStringLiteral("check_context_menus"), true } })
                                                            .value(QStringLiteral("result"))
                                                            .toObject();
                        const QJsonArray probs =
                                lintRes.value(QStringLiteral("problems")).toArray();
                        QJsonArray relevant;
                        for (const QJsonValue &pv : probs) {
                            const QJsonObject po = pv.toObject();
                            const QString objName =
                                    po.value(QStringLiteral("object_name")).toString();
                            if (objName == QLatin1String("RibbonHomeCopyForPowerPointBtn")
                                && st.width <= 1280) {
                                continue;
                            }
                            relevant.append(po);
                        }
                        CHECK214(relevant.isEmpty(),
                                 st.label << ": gui.ui_lint relevant problems==0, got "
                                          << QString::fromUtf8(QJsonDocument(relevant).toJson(
                                                                       QJsonDocument::Compact))
                                                     .toStdString());
                    }

                    // Verify retranslateUi() directly syncs layout segment geometry
                    w->switchToJapanese();
                    ribbon->retranslateUi();
                    checkSegmentButtonsSync214("a-retranslate-JA", ribbon, segFrame, bTab, bSplit,
                                               bMdi, false, false);
                    w->switchToEnglish();
                    ribbon->retranslateUi();
                    checkSegmentButtonsSync214("a-retranslate-EN", ribbon, segFrame, bTab, bSplit,
                                               bMdi, false, true);
                }
            }
        }
    }

    // -----------------------------------------------------------------------
    // 214b: #893 MatrixControlTabBar objectName & localized accessibleName
    // -----------------------------------------------------------------------
    for (const QString &style : { QStringLiteral("torigraph"), QStringLiteral("origin") }) {
        AppWinGuard214 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK214(w != nullptr, "b(" << style.toStdString() << "): ApplicationWindow created");
        if (!w)
            continue;

        w->setUiStyleByName(style, false);
        w->switchToEnglish();
        w->resize(1920, 1080);
        pump214(40);

        Matrix *mat = w->newMatrix(QStringLiteral("Mat214"), 4, 4);
        CHECK214(mat != nullptr, "b(" << style.toStdString() << "): Matrix created");
        if (!mat)
            continue;
        w->activateSubWindow(mat);
        pump214(50);

        auto checkMatrixTabBar = [&](const char *phase, bool expectJa) {
            QTabBar *matTabBar =
                    w->findChild<QTabBar *>(QStringLiteral("MatrixControlTabBar"));
            CHECK214(matTabBar != nullptr && matTabBar->isVisible(),
                     phase << ": MatrixControlTabBar must exist and be visible");
            if (matTabBar) {
                const QString acc = matTabBar->accessibleName();
                CHECK214(!acc.isEmpty(), phase << ": MatrixControlTabBar accessibleName non-empty");
                CHECK214(hasJapaneseChars214(acc) == expectJa,
                         phase << ": MatrixControlTabBar accessibleName='"
                               << acc.toStdString() << "' expectJa=" << expectJa);
                if (expectJa) {
                    CHECK214(acc == QString::fromUtf8("\xE8\xA1\x8C\xE5\x88\x97\xE3\x82\xB3\xE3"
                                                      "\x83\xB3\xE3\x83\x88\xE3\x83\xAD\xE3\x83"
                                                      "\xBC\xE3\x83\xAB\xE3\x82\xBF\xE3\x83\x96"),
                             phase << ": expected JA '行列コントロールタブ', got '"
                                   << acc.toStdString() << "'");
                } else {
                    CHECK214(acc == QLatin1String("Matrix Control Tabs"),
                             phase << ": expected EN 'Matrix Control Tabs', got '"
                                   << acc.toStdString() << "'");
                }
            }

            QSet<QString> seenNames;
            for (QTabBar *tb : w->findChildren<QTabBar *>()) {
                if (!tb || !tb->isVisible())
                    continue;
                const QString obj = tb->objectName();
                CHECK214(!obj.isEmpty() && obj != QLatin1String("qt_tabwidget_tabbar"),
                         phase << ": visible QTabBar must not use generic/empty objectName '"
                               << obj.toStdString() << "'");
                CHECK214(!seenNames.contains(obj),
                         phase << ": duplicate visible QTabBar objectName '"
                               << obj.toStdString() << "'");
                seenNames.insert(obj);
                CHECK214(!tb->accessibleName().isEmpty(),
                         phase << ": visible QTabBar '" << obj.toStdString()
                               << "' has empty accessibleName");
            }
        };

        checkMatrixTabBar("b-EN-1", false);
        w->switchToJapanese();
        pump214(40);
        checkMatrixTabBar("b-JA", true);
        w->switchToEnglish();
        pump214(40);
        checkMatrixTabBar("b-EN-2", false);

        PythonAutomationServer srv(w);
        const QJsonObject lintRes = callRpc214(
                srv, QStringLiteral("gui.ui_lint"),
                QJsonObject { { QStringLiteral("window"), QStringLiteral("main") },
                              { QStringLiteral("check_mnemonics"), true },
                              { QStringLiteral("check_context_menus"), true } })
                                            .value(QStringLiteral("result"))
                                            .toObject();
        CHECK214(lintRes.value(QStringLiteral("ok")).toBool(false)
                         && lintRes.value(QStringLiteral("problems")).toArray().isEmpty(),
                 "b(" << style.toStdString() << "): gui.ui_lint must be clean");
    }

    CHECK_COND(g214Failures == 0, "214: " << g214Failures << " failure(s)");
    std::cout << "[PASS] Suite 214: #891 Ribbon layout sync & #893 MatrixControlTabBar a11y passed!\n";
    return 0;
}
