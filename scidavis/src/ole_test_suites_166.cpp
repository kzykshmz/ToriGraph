/***************************************************************************
    File                 : ole_test_suites_166.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 166: Version 1.0.0, GUI 1.0.0
                           rebranding, AutoUpdater SHA256SUMS & ConfigDialog,
                           B-45, S-09, A-02, A-05, A-08, A-10, A-12, A-13,
                           A-14, P5, B-16/C-21/C-23, B-21, B-44, NoFocus,
                           and GuiEventRecorder Ctrl+N survival.
 ***************************************************************************/

#include "ole_test_common.h"

#include "AutoUpdater.h"
#include "ConfigDialog.h"
#include "CurveMathTools.h"
#include "ErrDialog.h"
#include "FitDialog.h"
#include "Folder.h"
#include "Graph.h"
#include "GraphInspectorDock.h"
#include "GuiEventRecorder.h"
#include "IconLoader.h"
#include "Matrix.h"
#include "ModernRibbonAndHud.h"
#include "MultiLayer.h"
#include "Note.h"
#include "OriginStyleSideRail.h"
#include "OriginStyleUiManager.h"
#include "PythonAutomationServer.h"
#include "RecalcEngine.h"
#include "ScriptEdit.h"
#include "Table.h"
#include "UxNavigation.h"
#include "future/table/TableView.h"
#include "globals.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDialog>
#include <QElapsedTimer>
#include <QFontMetrics>
#include <QGroupBox>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QPixmap>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSettings>
#include <QStatusBar>
#include <QTabBar>
#include <QTableView>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <functional>
#include <iostream>

namespace {

int g166Failures = 0;

#define CHECK166(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 166" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g166Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump166(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

//! Drives the modal dialog opened by the next blocking call. A 25 ms poll waits until a modal
//! widget is really up, hands it to onDialog once, and only from then on closes any modal that is
//! still open closeAfterMs later (fallback so the blocking call always returns). A fixed 150 ms
//! single shot raced a 400/500 ms "close any modal" timer: under ASan the dialog came up late, the
//! single shot found nothing and the fallback closed the dialog before it was ever handled.
class ModalDriver166
{
public:
    ModalDriver166(QObject *ctx, std::function<void(QWidget *)> onDialog, int closeAfterMs)
        : d_onDialog(std::move(onDialog)), d_closeAfterMs(closeAfterMs)
    {
        d_poll.setInterval(25);
        QObject::connect(&d_poll, &QTimer::timeout, ctx, [this]() { tick(); });
        d_poll.start();
    }
    ~ModalDriver166() { d_poll.stop(); }
    bool sawDialog() const { return d_seen; }

private:
    void tick()
    {
        QWidget *modal = QApplication::activeModalWidget();
        if (!d_seen) {
            if (!modal)
                return;
            d_seen = true;
            d_sinceHandled.start();
            d_onDialog(modal);
            return;
        }
        if (modal && d_sinceHandled.elapsed() >= d_closeAfterMs) {
            modal->close();
            d_sinceHandled.restart();
        }
    }

    std::function<void(QWidget *)> d_onDialog;
    int d_closeAfterMs;
    QTimer d_poll;
    QElapsedTimer d_sinceHandled;
    bool d_seen = false;
};

struct InteractiveGuard166
{
    ApplicationWindow *app = nullptr;
    QVariant prevProp;
    bool prevHeadless = true;
    explicit InteractiveGuard166(ApplicationWindow *w)
        : app(w), prevProp(qApp->property("torigraph_noninteractive")),
          prevHeadless(w ? w->isNonInteractive() : true)
    {
        qApp->setProperty("torigraph_noninteractive", false);
        if (app)
            app->setHeadlessMode(false);
    }
    ~InteractiveGuard166()
    {
        if (app)
            app->setHeadlessMode(prevHeadless);
        qApp->setProperty("torigraph_noninteractive", prevProp);
    }
};

struct AppWinGuard166
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard166(ApplicationWindow *ptr, bool applySettings = true) : w(ptr)
    {
        if (w) {
            w->setHeadlessMode(true);
            w->setAttribute(Qt::WA_DontShowOnScreen, true);
            if (applySettings)
                w->applyUserSettings();
            w->resize(1280, 820);
            w->show();
            pump166(40);
        }
    }
    ~AppWinGuard166()
    {
        if (w) {
            w->savedProject();
            w->setOleEmbeddedMode(true);
            delete w;
            w = nullptr;
        }
        pump166(20);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    ApplicationWindow *operator->() const { return w; }
};

bool containsForbiddenOriginBranding(const QString &text)
{
    return text.contains(QStringLiteral("OriginPro"), Qt::CaseInsensitive)
            || text.contains(QStringLiteral("Origin-style"), Qt::CaseInsensitive)
            || text.contains(QStringLiteral("Origin-Compatible"), Qt::CaseInsensitive)
            || text.contains(QStringLiteral("Origin mode"), Qt::CaseInsensitive)
            || text.contains(QString::fromUtf8("Origin風"))
            || text.contains(QString::fromUtf8("Origin 風"))
            || text.contains(QString::fromUtf8("Origin モード"))
            || text.contains(QString::fromUtf8("Origin左"));
}

} // namespace

int runSuite166Gui100AndUpdater(ApplicationWindow * /*mw*/)
{
    g166Failures = 0;
    std::cout << "[INFO] Running Suite 166: Version 1.0.0, GUI 1.0.0 rebranding, AutoUpdater "
                 "SHA256SUMS, and spec items...\n";

    // =========================================================================
    // 166a: Version 1.0.0, GUI 1.0.0 rebranding (EN/JA), B-45 persist=false
    // =========================================================================
    CHECK166(SciDAVis::versionString() == QLatin1String("ToriGraph 1.1.0"),
             "a: versionString() must be 'ToriGraph 1.1.0' (got "
                     << SciDAVis::versionString().toStdString() << ")");
    CHECK166(SciDAVis::releaseDateString() == QLatin1String("2026-12-25"),
             "a: releaseDateString() must be 2026-12-25");
    CHECK166(AutoUpdater::currentAppVersion() == QLatin1String("1.1.0"),
             "a: AutoUpdater::currentAppVersion() must be 1.1.0");

    {
        QSettings &stInit = ApplicationWindow::getSettings();
        stInit.remove(QStringLiteral("/General/UiStyle"));
        stInit.sync();
        AppWinGuard166 w(new ApplicationWindow());
        CHECK166(w->isOriginProUiStyle(), "a: default UI style is GUI 1.0.0 ('origin' id)");
        CHECK166(w->uiStyleName() == QLatin1String("origin"),
                 "a: canonical internal UI style id stays 'origin'");

        // Accept 'gui_1_0_0' and '1.0.0' aliases alongside 'origin'
        CHECK166(w->setUiStyleByName(QStringLiteral("torigraph"), false) && !w->isOriginProUiStyle(),
                 "a: switch to torigraph preview");
        CHECK166(w->setUiStyleByName(QStringLiteral("gui_1_0_0"), false) && w->isOriginProUiStyle(),
                 "a: setUiStyleByName('gui_1_0_0') must activate GUI 1.0.0");
        CHECK166(w->setUiStyleByName(QStringLiteral("torigraph"), false) && !w->isOriginProUiStyle(),
                 "a: switch to torigraph preview 2");
        CHECK166(w->setUiStyleByName(QStringLiteral("1.0.0"), false) && w->isOriginProUiStyle(),
                 "a: setUiStyleByName('1.0.0') must activate GUI 1.0.0");

        // B-45: persist=false preview must not overwrite /General/UiStyle in saveSettings()
        {
            InteractiveGuard166 ig(w.w);
            w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, true);
            w->saveSettings();
            {
                QSettings &st = ApplicationWindow::getSettings();
                CHECK166(st.value(QStringLiteral("/General/UiStyle")).toString()
                                 == QLatin1String("origin"),
                         "a: baseline /General/UiStyle is 'origin'");
            }
            w->setUiStyleByName(QStringLiteral("torigraph"), false);
            w->saveSettings();
            {
                QSettings &st = ApplicationWindow::getSettings();
                CHECK166(st.value(QStringLiteral("/General/UiStyle")).toString()
                                 == QLatin1String("origin"),
                         "a: B-45 persist=false preview must not overwrite /General/UiStyle");
            }
            w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, true);
        }

        // Zero "OriginPro"/"Origin風" branding leaks in EN and JA
        for (bool ja : { false, true }) {
            if (ja)
                w->switchToJapanese();
            else
                w->switchToEnglish();
            pump166(30);

            if (QAction *actOrigin = w->findChild<QAction *>(QStringLiteral("actionUiStyleOriginPro"))) {
                CHECK166(actOrigin->text() == QLatin1String("GUI 1.0.0"),
                         "a: actionUiStyleOriginPro must be 'GUI 1.0.0' (got "
                                 << actOrigin->text().toStdString() << ")");
                CHECK166(!containsForbiddenOriginBranding(actOrigin->toolTip()),
                         "a: actionUiStyleOriginPro tooltip leaked Origin branding");
            }
            if (QToolButton *rbBtn =
                        w->findChild<QToolButton *>(QStringLiteral("RibbonOriginStyleUiBtn"))) {
                CHECK166(rbBtn->text() == QLatin1String("GUI 1.0.0")
                                 && !containsForbiddenOriginBranding(rbBtn->toolTip()),
                         "a: Ribbon UI style button must be 'GUI 1.0.0' without Origin branding");
            }
            if (OriginStyleSideRail *rail = w->findChild<OriginStyleSideRail *>()) {
                CHECK166(!containsForbiddenOriginBranding(rail->accessibleName()),
                         "a: side rail accessibleName leaked Origin branding");
            }
            {
                InteractiveGuard166 ig(w.w);
                ConfigDialog cfg(w.w);
                auto *uiCb = cfg.findChild<QComboBox *>(QStringLiteral("ConfigUiStyleCombo"));
                CHECK166(uiCb != nullptr && uiCb->count() >= 2, "a: ConfigUiStyleCombo present");
                if (uiCb) {
                    const QString item0 = uiCb->itemText(0);
                    CHECK166(item0 == QLatin1String("GUI 1.0.0")
                                     && !containsForbiddenOriginBranding(item0),
                             "a: ConfigDialog UI style item 0 must be 'GUI 1.0.0' (got '"
                                     << item0.toStdString() << "')");
                }
            }
        }
        w->switchToEnglish();
        pump166(20);
    }

    // =========================================================================
    // 166b: AutoUpdater SHA256SUMS.txt + ConfigDialog controls + Help menu + throttle
    // =========================================================================
    CHECK166(!AutoUpdater::requireCodeSignature(),
             "b: AutoUpdater::requireCodeSignature() must default to false");

    const QString dummySha =
            QStringLiteral("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef");
    const QString otherSha =
            QStringLiteral("fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210");
    const QString manifestText = QStringLiteral(
            "# SHA256SUMS\n%1  ToriGraph-1.1.0-win64-setup.exe\n%2  ToriGraph-1.1.0-win64.zip\n")
                                         .arg(otherSha, dummySha);
    CHECK166(AutoUpdater::extractSha256FromChecksumsText(
                     manifestText, QStringLiteral("ToriGraph-1.1.0-win64.zip"))
                     == dummySha,
             "b: extractSha256FromChecksumsText must select the matching asset digest");
    CHECK166(AutoUpdater::extractSha256FromChecksumsText(
                     manifestText, QStringLiteral("MissingAsset.zip"))
                     .isEmpty(),
             "b: extractSha256FromChecksumsText must not match a sibling asset in multi-file list");

    {
        AppWinGuard166 w(new ApplicationWindow());
        QAction *actUpd = w->findChild<QAction *>(QStringLiteral("actionCheckUpdates"));
        CHECK166(actUpd != nullptr, "b: actionCheckUpdates exists");
        if (QMenu *helpMenu = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Help"))) {
            CHECK166(helpMenu->actions().contains(actUpd),
                     "b: Help -> Check for Updates... wired in GUI 1.0.0 Help menu");
        }
        {
            InteractiveGuard166 ig(w.w);
            ConfigDialog cfg(w.w);
            auto *grp = cfg.findChild<QGroupBox *>(QStringLiteral("ConfigUpdatesGroup"));
            auto *chkAuto = cfg.findChild<QCheckBox *>(QStringLiteral("ConfigAutoCheckUpdatesCheck"));
            auto *chkPre = cfg.findChild<QCheckBox *>(QStringLiteral("ConfigUpdatePreReleaseCheck"));
            auto *btnNow = cfg.findChild<QPushButton *>(QStringLiteral("ConfigCheckUpdatesNowBtn"));
            CHECK166(grp && chkAuto && chkPre && btnNow,
                     "b: ConfigDialog General page exposes startup toggle + Check Now button");
            if (chkAuto && btnNow) {
                CHECK166(!chkAuto->accessibleName().isEmpty()
                                 && !btnNow->accessibleName().isEmpty(),
                         "b: ConfigDialog update controls have accessibleName");
            }
        }

        // Mock HTTP server serving release JSON WITHOUT body hash + SHA256SUMS.txt asset
        QTcpServer srv;
        CHECK166(srv.listen(QHostAddress::LocalHost, 0), "b: local mock server started");
        const quint16 port = srv.serverPort();
        const QString baseUrl = QStringLiteral("http://127.0.0.1:%1").arg(port);
        const QByteArray sumsPayload =
                QStringLiteral("%1  ToriGraph-9.9.9-win64.zip\n").arg(dummySha).toUtf8();
        const QByteArray relPayload = QJsonDocument(QJsonObject {
                { QStringLiteral("tag_name"), QStringLiteral("v9.9.9") },
                { QStringLiteral("name"), QStringLiteral("ToriGraph 9.9.9") },
                { QStringLiteral("body"), QStringLiteral("Release notes without checksum.") },
                { QStringLiteral("html_url"),
                  QStringLiteral("https://github.com/kzykshmz/ToriGraph/releases/tag/v9.9.9") },
                { QStringLiteral("assets"),
                  QJsonArray {
                          QJsonObject {
                                  { QStringLiteral("name"),
                                    QStringLiteral("ToriGraph-9.9.9-win64.zip") },
                                  { QStringLiteral("browser_download_url"),
                                    baseUrl + QStringLiteral("/dl/ToriGraph-9.9.9-win64.zip") },
                                  { QStringLiteral("size"), 1024 } },
                          QJsonObject {
                                  { QStringLiteral("name"), QStringLiteral("SHA256SUMS.txt") },
                                  { QStringLiteral("browser_download_url"),
                                    baseUrl + QStringLiteral("/dl/SHA256SUMS.txt") },
                                  { QStringLiteral("size"), sumsPayload.size() } } } } })
                                              .toJson(QJsonDocument::Compact);

        QObject::connect(&srv, &QTcpServer::newConnection, &srv, [&]() {
            while (QTcpSocket *sock = srv.nextPendingConnection()) {
                QObject::connect(sock, &QTcpSocket::readyRead, sock, [sock, relPayload, sumsPayload]() {
                    const QByteArray req = sock->readAll();
                    const bool isSums = req.contains("/dl/SHA256SUMS.txt");
                    const bool isCurrent = req.contains("/current");
                    const QByteArray curPayload = QJsonDocument(QJsonObject {
                            { QStringLiteral("tag_name"),
                              QStringLiteral("v") + AutoUpdater::currentAppVersion() },
                            { QStringLiteral("name"),
                              QStringLiteral("ToriGraph ") + AutoUpdater::currentAppVersion() },
                            { QStringLiteral("body"), QStringLiteral("Current release.") } })
                                                          .toJson(QJsonDocument::Compact);
                    const QByteArray body = isSums ? sumsPayload
                                                   : (isCurrent ? curPayload : relPayload);
                    const QByteArray hdr =
                            QByteArray("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                                       "Content-Length: ")
                            + QByteArray::number(body.size())
                            + QByteArray("\r\nConnection: close\r\n\r\n");
                    sock->write(hdr + body);
                    sock->flush();
                    sock->disconnectFromHost();
                });
                QObject::connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
            }
        });

        AutoUpdater *upd = w->autoUpdater();
        CHECK166(upd != nullptr, "b: autoUpdater exists");
        if (upd) {
            const QJsonObject feedRes =
                    upd->checkFeedBlocking(QUrl(baseUrl + QStringLiteral("/latest")), 5000);
            CHECK166(feedRes.value(QStringLiteral("ok")).toBool()
                             && feedRes.value(QStringLiteral("latest_version")).toString()
                                     == QLatin1String("9.9.9")
                             && feedRes.value(QStringLiteral("sha256")).toString() == dummySha,
                     "b: checkFeedBlocking resolved SHA-256 automatically from SHA256SUMS.txt (got '"
                             << feedRes.value(QStringLiteral("sha256")).toString().toStdString()
                             << "')");

            // Startup auto-check throttling (24h cooldown, silent up-to-date v1.0.0 feed)
            // Set torigraph_noninteractive=true so loopback http://127.0.0.1 test feed is
            // permitted without triggering modal dialogs, while setHeadlessMode(false) lets
            // searchForUpdates() execute the throttled startup check.
            const QVariant prevNi = qApp->property("torigraph_noninteractive");
            qApp->setProperty("torigraph_noninteractive", true);
            ApplicationWindow::getSettings().remove(QStringLiteral("/General/LastAutoUpdateCheckUtc"));
            upd->setFeedUrl(QUrl(baseUrl + QStringLiteral("/current")));
            w->setHeadlessMode(false);
            const int beforeCount = upd->networkCheckCount();
            w->autoSearchUpdatesRequest = true;
            w->searchForUpdates();
            pump166(80);
            const int afterFirst = upd->networkCheckCount();
            CHECK166(afterFirst == beforeCount + 1,
                     "b: first startup auto-check runs network check");
            w->autoSearchUpdatesRequest = true;
            w->searchForUpdates();
            pump166(40);
            CHECK166(upd->networkCheckCount() == afterFirst,
                     "b: repeated startup auto-check within 24h is throttled");
            w->setHeadlessMode(true);
            qApp->setProperty("torigraph_noninteractive", prevNi);
        }
    }

    // =========================================================================
    // 166c: A-05 paired X + unselected warning, A-10 FitDialog header/recalc, NoFocus QScrollArea
    // =========================================================================
    {
        AppWinGuard166 w(new ApplicationWindow());
        Table *t = w->newTable(QStringLiteral("FitSrc166"), 10, 4);
        CHECK166(t != nullptr, "c: created FitSrc166");
        if (t) {
            t->setColPlotDesignation(0, SciDAVis::X);
            t->setColPlotDesignation(1, SciDAVis::Y);
            t->setColPlotDesignation(2, SciDAVis::X);
            t->setColPlotDesignation(3, SciDAVis::Y);
            for (int r = 0; r < 10; ++r) {
                t->setCell(r, 0, double(r));
                t->setCell(r, 1, double(r) * 2.0);
                t->setCell(r, 2, double(r) + 100.0);
                t->setCell(r, 3, 5.0 + 3.0 * (double(r) + 100.0));
            }
            // Select only column 3 (Y2); paired X immediately preceding it must be column 2 (X2)
            t->deselectAll();
            if (QTableView *tv = t->findChild<QTableView *>())
                tv->selectColumn(3);
            w->activateSubWindow(t);
            pump166(30);

            {
                FitDialog fd(w.w);
                fd.setSourceTable(t);
                auto *inX = fd.findChild<QComboBox *>(QStringLiteral("fitInputXColBox"));
                auto *inY = fd.findChild<QComboBox *>(QStringLiteral("fitInputYColBox"));
                CHECK166(inX && inY && inY->currentIndex() == 3 && inX->currentIndex() == 2,
                         "c: A-05 paired X immediately preceding Y2 must select col 2 (got X="
                                 << (inX ? inX->currentIndex() : -1) << " Y="
                                 << (inY ? inY->currentIndex() : -1) << ")");

                // A-10: Unified X-Function header & recalc mode bar
                auto *hdrBar = fd.findChild<QFrame *>(QStringLiteral("FitXFuncHeaderBar"));
                auto *themeCb = fd.findChild<QComboBox *>(QStringLiteral("xfThemeCombo_NLFit"));
                auto *recalcCb = fd.findChild<QComboBox *>(QStringLiteral("xfRecalcCombo_NLFit"));
                CHECK166(hdrBar && themeCb && recalcCb && themeCb->width() >= 190
                                 && recalcCb->count() == 3,
                         "c: A-10 FitDialog exposes X-Function theme & recalc bar");

                // All dialog QScrollArea widgets must use Qt::NoFocus
                const QList<QScrollArea *> scrolls = fd.findChildren<QScrollArea *>();
                CHECK166(!scrolls.isEmpty(), "c: FitDialog has scroll areas");
                for (QScrollArea *sa : scrolls) {
                    CHECK166(sa->focusPolicy() == Qt::NoFocus,
                             "c: FitDialog QScrollArea must have Qt::NoFocus");
                }
            }

            // S-09 / A-05: showFitDialog when Note is active must warn and not steal Table
            const QWidgetList beforeShowFit = QApplication::topLevelWidgets();
            Note *n = w->newNote(QStringLiteral("NoteFit166"));
            w->activateSubWindow(n);
            pump166(20);
            InteractiveGuard166 ig(w.w);
            w->showFitDialog();
            pump166(30);
            QString sbMsg = w->statusBar() ? w->statusBar()->currentMessage() : QString();
            CHECK166(!sbMsg.isEmpty(), "c: A-05 showFitDialog warns when no graph/table is active");
            for (QWidget *tlw : QApplication::topLevelWidgets()) {
                if (beforeShowFit.contains(tlw))
                    continue;
                if (auto *openedFd = qobject_cast<FitDialog *>(tlw)) {
                    openedFd->close();
                    openedFd->deleteLater();
                }
            }
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        }
    }

    // =========================================================================
    // 166d: A-02, A-08, A-12, A-13, A-14, P5, B-16/C-21/C-23, B-21, B-44, Ctrl+N
    // =========================================================================
    {
        AppWinGuard166 w(new ApplicationWindow());
        Table *t = w->newTable(QStringLiteral("Tbl166"), 6, 2);
        for (int r = 0; r < 6; ++r) {
            t->setCell(r, 0, r + 1.0);
            t->setCell(r, 1, (r + 1.0) * 2.0);
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList { t->colName(1) }, Graph::LineSymbols,
                                           0, -1, t->colName(0));
        Matrix *mat = w->newMatrix(QStringLiteral("Mat166"), 4, 4);
        CHECK166(t && ml && mat, "d: created Table, Graph2D, Matrix");

        // A-02: ScriptEdit Ctrl+J + FolderListView F7 ShortcutOverride
        ScriptEdit *se = t->findChild<ScriptEdit *>();
        CHECK166(se != nullptr, "d: A-02 no formula editor in the table");
        if (se) {
            QKeyEvent ovJ(QEvent::ShortcutOverride, Qt::Key_J, Qt::ControlModifier);
            QApplication::sendEvent(se, &ovJ);
            CHECK166(ovJ.isAccepted(), "d: A-02 ScriptEdit accepts Ctrl+J ShortcutOverride");
        }
        if (FolderListView *flv = w->findChild<FolderListView *>()) {
            if (flv->topLevelItemCount() > 0)
                flv->setCurrentItem(flv->topLevelItem(0));
            QKeyEvent ovF7(QEvent::ShortcutOverride, Qt::Key_F7, Qt::NoModifier);
            QApplication::sendEvent(flv, &ovF7);
            CHECK166(ovF7.isAccepted(), "d: A-02 FolderListView accepts F7 ShortcutOverride");
        }

        // A-08: menuPosOutsideGraph near button [1] in GUI 1.0.0 & outside canvas in Ribbon
        if (ml && ml->activeGraph()) {
            QMenu ctx(w.w);
            ctx.addAction(QStringLiteral("Item 1"));
            ctx.addAction(QStringLiteral("Item 2"));
            const QRect anchorBtn(400, 300, 22, 22);
            const QPoint posBtn = ToriUx::menuPosOutsideGraph(&ctx, anchorBtn.center(),
                                                              ml->activeGraph(), ml, anchorBtn);
            CHECK166(posBtn.y() >= anchorBtn.bottom() || posBtn.y() + ctx.sizeHint().height() <= anchorBtn.top(),
                     "d: A-08 layer button menu placed cleanly adjacent to button without covering it");
        }

        // A-12: Japanese tooltips derived from act->text() (no English leaks)
        w->switchToJapanese();
        w->activateSubWindow(t);
        pump166(30);
        QAction *actLoad = w->findChild<QAction *>(QStringLiteral("actionLoad"));
        QAction *actColorMgr = w->findChild<QAction *>(QStringLiteral("actionColorPaletteEditor"));
        QAction *actReimport = w->findChild<QAction *>(QStringLiteral("actionReimportData"));
        if (actLoad && actColorMgr && actReimport) {
            auto hasAsciiLettersOnly = [](const QString &s) {
                return !s.isEmpty() && !s.contains(QRegularExpression(QStringLiteral("[^\\x00-\\x7F]")));
            };
            CHECK166(!hasAsciiLettersOnly(actLoad->toolTip()),
                     "d: A-12 JA actionLoad tooltip must be Japanese (got '"
                             << actLoad->toolTip().toStdString() << "')");
            CHECK166(!hasAsciiLettersOnly(actColorMgr->toolTip()),
                     "d: A-12 JA actionColorPaletteEditor tooltip must be Japanese");
            CHECK166(!hasAsciiLettersOnly(actReimport->toolTip()),
                     "d: A-12 JA actionReimportData tooltip must be Japanese");
        }
        w->switchToEnglish();
        pump166(20);

        // A-13: gui.ui_lint with check_context_menus=true across Graph2D, Table, Matrix
        if (PythonAutomationServer *srv = w->pythonAutomationServer()) {
            auto checkUiLint = [&](MyWidget *win, const char *lbl) {
                w->activateSubWindow(win);
                pump166(25);
                QJsonObject req;
                req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
                req[QStringLiteral("id")] = 16601;
                req[QStringLiteral("method")] = QStringLiteral("gui.ui_lint");
                req[QStringLiteral("params")] = QJsonObject {
                    { QStringLiteral("check_context_menus"), true }
                };
                const QJsonObject resp = srv->handleRpcRequest(req);
                const QJsonObject res = resp.value(QStringLiteral("result")).toObject();
                const QJsonArray probs = res.value(QStringLiteral("problems")).toArray();
                CHECK166(res.value(QStringLiteral("ok")).toBool(false) && probs.isEmpty(),
                         "d: A-13 gui.ui_lint(check_context_menus=true) failed on " << lbl
                                 << " (" << probs.size() << " problem(s))");
            };
            checkUiLint(ml, "Graph2D");
            checkUiLint(t, "Table");
            checkUiLint(mat, "Matrix");
        }

        // A-14: All Origin toolbars floatable; Left/Right toolbars movable + in Left/Right areas
        if (OriginStyleUiManager *om = w->findChild<OriginStyleUiManager *>()) {
            for (QToolBar *tb : om->originToolBars()) {
                CHECK166(tb && tb->isFloatable(),
                         "d: A-14 toolbar must be floatable: "
                                 << (tb ? tb->objectName().toStdString() : "<null>"));
            }
            if (QToolBar *toolsTb = w->findChild<QToolBar *>(QStringLiteral("OriginToolbar_Tools"))) {
                CHECK166(toolsTb->isMovable() && w->toolBarArea(toolsTb) == Qt::LeftToolBarArea,
                         "d: A-14 OriginToolbar_Tools movable in Qt::LeftToolBarArea");
            }
            if (QToolBar *graphTb = w->findChild<QToolBar *>(QStringLiteral("OriginToolbar_Graph"))) {
                CHECK166(graphTb->isMovable() && w->toolBarArea(graphTb) == Qt::RightToolBarArea,
                         "d: A-14 OriginToolbar_Graph movable in Qt::RightToolBarArea");
            }
        }

        // P5: Send to PowerPoint, Copy for PowerPoint (Editable), and Style Presets exposed
        if (ml) {
            w->activateSubWindow(ml);
            pump166(25);
            QAction *actPptx = w->findChild<QAction *>(QStringLiteral("actionSendToPowerPoint"));
            QAction *actCopyOle = w->findChild<QAction *>(QStringLiteral("actionCopyGraphOle"));
            QMenu *pptSub = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Graph_PowerPointPresets"));
            CHECK166(actPptx && actPptx->isEnabled() && actCopyOle
                             && actCopyOle->isEnabled() && w->stylePresetsMenu
                             && pptSub && pptSub->actions().contains(actPptx),
                     "d: P5 PowerPoint & Figure Presets exposed cleanly in GUI 1.0.0 menus");
        }

        // B-16 / C-21 / C-23 + B-44: Disabled reason tooltips + live language refresh on toolbars
        if (Note *n = w->newNote(QStringLiteral("NoteDis166"))) {
            w->activateSubWindow(n);
            pump166(25);
            QToolButton *statBtn =
                    w->findChild<QToolButton *>(QStringLiteral("OriginTbCol_StatsBtn"));
            if (!statBtn) {
                if (QToolBar *colTb = w->findChild<QToolBar *>(QStringLiteral("OriginToolbar_Column"))) {
                    const QList<QToolButton *> btns = colTb->findChildren<QToolButton *>();
                    if (!btns.isEmpty())
                        statBtn = btns.first();
                }
            }
            CHECK166(statBtn && !statBtn->isEnabled()
                             && statBtn->toolTip().contains(QLatin1String("Disabled")),
                     "d: B-16/C-21/C-23 disabled button carries reason tooltip in Note context");
            w->switchToJapanese();
            pump166(25);
            CHECK166(statBtn && statBtn->toolTip().contains(QString::fromUtf8("無効")),
                     "d: B-44 disabled toolbar tooltip refreshed in JA");
            w->switchToEnglish();
            pump166(20);
        }

        // B-21: Distinct Stacked vs 100%-Stacked bar icons
        auto pixBytes = [](QAction *a) -> QByteArray {
            if (!a)
                return QByteArray();
            const QImage img = a->icon().pixmap(24, 24).toImage().convertToFormat(QImage::Format_RGBA8888);
            return QByteArray(reinterpret_cast<const char *>(img.constBits()), img.sizeInBytes());
        };
        const QByteArray pxV = pixBytes(w->findChild<QAction *>(QStringLiteral("actionPlotVerticalBars")));
        const QByteArray pxVS = pixBytes(w->findChild<QAction *>(QStringLiteral("actionPlotStackedBars")));
        const QByteArray pxVS100 = pixBytes(w->findChild<QAction *>(QStringLiteral("actionPlotStackedBars100")));
        const QByteArray pxH = pixBytes(w->findChild<QAction *>(QStringLiteral("actionPlotHorizontalBars")));
        const QByteArray pxHS = pixBytes(w->findChild<QAction *>(QStringLiteral("actionPlotStackedHorizontalBars")));
        const QByteArray pxHS100 = pixBytes(w->findChild<QAction *>(QStringLiteral("actionPlotStackedHorizontalBars100")));
        CHECK166(!pxV.isEmpty() && pxV != pxVS && pxVS != pxVS100 && pxV != pxVS100,
                 "d: B-21 vertical/stacked/100%-stacked bar icons must be distinct");
        CHECK166(!pxH.isEmpty() && pxH != pxHS && pxHS != pxHS100 && pxH != pxHS100,
                 "d: B-21 horizontal/stacked/100%-stacked bar icons must be distinct");
    }

    // GuiEventRecorder Ctrl+N (newProject) survival without UAF crash
    {
        const QWidgetList preTopLevels = QApplication::topLevelWidgets();
        QPointer<ApplicationWindow> firstApp = new ApplicationWindow();
        firstApp->setHeadlessMode(true);
        firstApp->setAttribute(Qt::WA_DontShowOnScreen, true);
        firstApp->applyUserSettings();
        firstApp->show();
        pump166(30);

        QJsonObject rec;
        rec[QStringLiteral("format")] = QStringLiteral("torigraph-gui-recording");
        rec[QStringLiteral("version")] = 1;
        rec[QStringLiteral("events")] = QJsonArray {
            QJsonObject {
                    { QStringLiteral("t"), 0.0 },
                    { QStringLiteral("type"), QStringLiteral("key_press") },
                    { QStringLiteral("key"), int(Qt::Key_N) },
                    { QStringLiteral("mods"), QJsonArray { QStringLiteral("Ctrl") } },
                    { QStringLiteral("target"),
                      QJsonObject { { QStringLiteral("anchor"), QStringLiteral("main") },
                                    { QStringLiteral("path"), QJsonArray {} } } } }
        };
        GuiReplayOptions opt;
        opt.speed = 0.0;
        opt.settleMs = 30;
        opt.timeoutMs = 5000;
        opt.shortcuts = true;
        const GuiReplayResult r = GuiEventRecorder::replay(firstApp.data(), rec, opt);
        pump166(50);
        CHECK166(r.ok, "d: GuiEventRecorder Ctrl+N replay survived cleanly: "
                               << r.error.toStdString());
        if (firstApp) {
            firstApp->savedProject();
            firstApp->setOleEmbeddedMode(true);
            delete firstApp.data();
        }
        for (QWidget *tlw : QApplication::topLevelWidgets()) {
            if (preTopLevels.contains(tlw))
                continue;
            if (auto *extraAw = qobject_cast<ApplicationWindow *>(tlw)) {
                extraAw->savedProject();
                extraAw->setOleEmbeddedMode(true);
                extraAw->deleteLater();
            }
        }
        pump166(30);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }

    // 166e: Round 1 fixes (checksum exact match, OriginMenu_Worksheet no dup Alt+D,
    //       Ctrl+Q on Matrix, MatrixValuesDialog & TableDialog JA, ErrDialog/UpdateAvailableDialog sizing)
    {
        const QString dummySha =
                QStringLiteral("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef");
        const QString decoySha =
                QStringLiteral("fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210");
        const QString trickyManifest = QStringLiteral(
                "%1  ToriGraph-1.1.0-win64.zip.sig\n%1  old_ToriGraph-1.1.0-win64.zip\n%2  ToriGraph-1.1.0-win64.zip\n")
                                               .arg(decoySha, dummySha);
        CHECK166(AutoUpdater::extractSha256FromChecksumsText(
                         trickyManifest, QStringLiteral("ToriGraph-1.1.0-win64.zip"))
                         == dummySha,
                 "e: extractSha256FromChecksumsText must match exact filename token");
        const QString onlySuperstrings = QStringLiteral(
                "%1  ToriGraph-1.1.0-win64.zip.sig\n%1  old_ToriGraph-1.1.0-win64.zip\n")
                                                 .arg(decoySha);
        CHECK166(AutoUpdater::extractSha256FromChecksumsText(
                         onlySuperstrings, QStringLiteral("ToriGraph-1.1.0-win64.zip"))
                         .isEmpty(),
                 "e: extractSha256FromChecksumsText must reject prefix/suffix superstring filenames");

        AppWinGuard166 w(new ApplicationWindow());
        w->switchToJapanese();
        pump166(20);

        Table *tbl = w->newTable(QStringLiteral("T166_MenuChk"), 3, 2);
        w->activateSubWindow(tbl);
        pump166(20);
        if (QMenu *wsMenu = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Worksheet"))) {
            int dMnemonicCount = 0;
            for (QAction *a : wsMenu->actions()) {
                if (!a || !a->isVisible() || a->isSeparator())
                    continue;
                const QString t = a->text();
                const int amp = t.indexOf(QLatin1Char('&'));
                if (amp >= 0 && amp + 1 < t.size() && t.at(amp + 1).toUpper() == QLatin1Char('D'))
                    ++dMnemonicCount;
            }
            CHECK166(dMnemonicCount <= 1,
                     "e: OriginMenu_Worksheet JA must not have duplicate Alt+D mnemonic");
        }
        if (TableView *tv = qobject_cast<TableView *>(tbl)) {
            QComboBox *fmtBox = tv->findChild<QComboBox *>(QStringLiteral("format_box"));
            QCheckBox *thCheck = tv->findChild<QCheckBox *>(QStringLiteral("thousands_check"));
            CHECK166(fmtBox && fmtBox->findText(QString::fromUtf8("有効桁数 (n)")) >= 0,
                     "e: TableDialog format_box missing JA '有効桁数 (n)'");
            CHECK166(thCheck && thCheck->text() == QString::fromUtf8("桁区切り記号を使用 (1,000)"),
                     "e: TableDialog thousands_check missing JA translation");
        }

        w->switchToEnglish();
        pump166(20);
        if (QMenu *wsMenu = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Worksheet"))) {
            int dMnemonicCount = 0;
            for (QAction *a : wsMenu->actions()) {
                if (!a || !a->isVisible() || a->isSeparator())
                    continue;
                const QString t = a->text();
                const int amp = t.indexOf(QLatin1Char('&'));
                if (amp >= 0 && amp + 1 < t.size() && t.at(amp + 1).toUpper() == QLatin1Char('D'))
                    ++dMnemonicCount;
            }
            CHECK166(dMnemonicCount <= 1,
                     "e: OriginMenu_Worksheet EN must not have duplicate Alt+D mnemonic");
        }

        // Ctrl+Q on Matrix & MatrixValuesDialog JA translation
        w->switchToJapanese();
        pump166(20);
        Matrix *mat = w->newMatrix(QStringLiteral("M166_CtrlQ"), 4, 4);
        w->activateSubWindow(mat);
        pump166(20);
        QAction *colPropsAct = w->findChild<QAction *>(QStringLiteral("OriginActColProperties"));
        CHECK166(colPropsAct && colPropsAct->isEnabled() && w->actions().contains(colPropsAct),
                 "e: OriginActColProperties (Ctrl+Q) must be attached to main window and enabled on Matrix");
        colPropsAct->trigger();
        pump166(20);
        QDialog *mvDlg = mat->findChild<QDialog *>(QStringLiteral("MatrixValuesDialog"));
        CHECK166(mvDlg != nullptr, "e: Ctrl+Q action failed to open MatrixValuesDialog");
        if (mvDlg) {
            auto *addBtn = mvDlg->findChild<QPushButton *>(QStringLiteral("matrixValuesAddFuncBtn"));
            auto *grp = mvDlg->findChild<QGroupBox *>(QStringLiteral("matrixValuesVarGuideGroup"));
            CHECK166(addBtn && addBtn->text() == QString::fromUtf8("関数を挿入"),
                     "e: matrixValuesAddFuncBtn JA text must be '関数を挿入'");
            CHECK166(grp && grp->title() == QString::fromUtf8("行列座標と変数"),
                     "e: MatrixValuesDialog group title must be JA '行列座標と変数'");
            mvDlg->close();
        }

        // ErrDialog combo width & UpdateAvailableDialog asset summary no clipping
        {
            InteractiveGuard166 ig(w.w);
            ErrDialog errDlg(w.w);
            QList<MyWidget *> *tbls = w->tableList();
            errDlg.setSrcTables(tbls);
            errDlg.resize(errDlg.sizeHint());
            errDlg.show();
            pump166(20);
            for (QComboBox *cb : errDlg.findChildren<QComboBox *>()) {
                if (cb->currentText() == tbl->name()) {
                    const int tw = cb->fontMetrics().horizontalAdvance(tbl->name());
                    CHECK166(cb->width() >= tw + 24,
                             "e: ErrDialog table QComboBox clipped table name");
                }
            }
            errDlg.close();

            AutoUpdater::ReleaseInfo info;
            info.version = QStringLiteral("1.1.0");
            info.assetName = QStringLiteral("ToriGraph-1.1.0-win64-setup.exe");
            info.assetSize = 58762199; // ~56.04 MB
            info.expectedSha256 = dummySha;
            UpdateAvailableDialog updDlg(info, QStringLiteral("1.0.0"), w.w, w.w);
            updDlg.show();
            pump166(20);
            for (QLabel *lbl : updDlg.findChildren<QLabel *>()) {
                if (lbl->text().contains(QStringLiteral("56."))) {
                    CHECK166(lbl->width() >= lbl->fontMetrics().horizontalAdvance(lbl->text()),
                             "e: UpdateAvailableDialog asset summary clipped");
                }
            }
            updDlg.close();
        }
    }

    // ---- f. Round 2 GUI regressions: Matrix viewport Ctrl+Q, narrow 911x760, JA Ribbon & Eng(k) ----
    {
        AppWinGuard166 w(new ApplicationWindow());
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        w->resize(1280, 820);
        w->show();
        pump166(30);

        // (1) Matrix viewport Ctrl+Q + OriginTbCol_FormulaBtn + no Alt+Q in Matrix menu
        w->switchToJapanese();
        pump166(20);
        Matrix *mat = w->newMatrix(QStringLiteral("M166_ViewportQ"), 4, 4);
        w->activateSubWindow(mat);
        pump166(25);
        auto *formulaBtn = w->findChild<QToolButton *>(QStringLiteral("OriginTbCol_FormulaBtn"));
        CHECK166(formulaBtn && formulaBtn->isEnabled(),
                 "f: OriginTbCol_FormulaBtn must be enabled on active Matrix");
        CHECK166(formulaBtn && formulaBtn->toolTip().contains(QStringLiteral("Ctrl+Q")),
                 "f: OriginTbCol_FormulaBtn tooltip must mention Ctrl+Q on Matrix");
        if (QMenu *matMenu = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Matrix"))) {
            for (QAction *ma : matMenu->actions()) {
                CHECK166(!ma || ma->shortcut() != QKeySequence(Qt::ALT | Qt::Key_Q),
                         "f: OriginMenu_Matrix must not show conflicting Alt+Q shortcut");
            }
        }
        QTableView *matTv = mat->findChild<QTableView *>();
        QWidget *matVp = matTv ? matTv->viewport() : nullptr;
        CHECK166(matVp != nullptr, "f: Matrix QTableView viewport missing");
        if (matVp) {
            // The keys are typed into this window. Qt matches a sent key against the shortcuts
            // of the active window: another window left active took Ctrl+Q for its own command
            // (on the CI runner the shared main window, shown by an earlier suite). This window
            // is off screen, so Windows never activates it; make it Qt's active window.
            QApplication::setActiveWindow(w.w);
            matVp->setFocus(Qt::MouseFocusReason);
            pump166(10);
            if (QApplication::activeWindow() != w.w) { // taken back while events were processed
                QApplication::setActiveWindow(w.w);
                matVp->setFocus(Qt::MouseFocusReason);
            }
            const std::string kbState = oleTestKeyboardStateText();
            QKeyEvent ov(QEvent::ShortcutOverride, Qt::Key_Q, Qt::ControlModifier);
            QApplication::sendEvent(matVp, &ov);
            QKeyEvent kp(QEvent::KeyPress, Qt::Key_Q, Qt::ControlModifier);
            QApplication::sendEvent(matVp, &kp);
            pump166(20);
            QDialog *mvDlg = mat->findChild<QDialog *>(QStringLiteral("MatrixValuesDialog"));
            if (!(mvDlg && mvDlg->isVisible()))
                std::cerr << "[DEBUG 166f] dialog " << (mvDlg ? "hidden" : "missing")
                          << ", before the key: " << kbState << "\n";
            CHECK166(mvDlg && mvDlg->isVisible(),
                     "f: Ctrl+Q sent to focused Matrix viewport must open MatrixValuesDialog");
            if (mvDlg) {
                mvDlg->reject();
                pump166(10);
            }
        }

        // (2) EN unique menu mnemonics + narrow 911x760 fit (Help reachable, Column toolbar no overflow)
        w->switchToEnglish();
        Table *tbl = w->newTable(QStringLiteral("T166_Narrow"), 4, 3);
        w->activateSubWindow(tbl);
        pump166(25);
        if (QMenuBar *mb = w->menuBar()) {
            QSet<QChar> seenMenuKeys;
            for (QAction *act : mb->actions()) {
                if (!act || !act->isVisible() || act->isSeparator())
                    continue;
                const QString txt = act->text();
                for (int i = 0; i + 1 < txt.size(); ++i) {
                    if (txt.at(i) == QLatin1Char('&')) {
                        if (txt.at(i + 1) == QLatin1Char('&')) {
                            ++i;
                            continue;
                        }
                        const QChar key = txt.at(i + 1).toUpper();
                        CHECK166(!seenMenuKeys.contains(key),
                                 "f: Duplicate top-level EN menu mnemonic Alt+"
                                         << key.toLatin1() << " on '" << txt.toStdString() << "'");
                        seenMenuKeys.insert(key);
                        break;
                    }

                }
            }
        }
        w->resize(911, 760);
        pump166(35);
        if (QMenu *helpMenu = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Help"))) {
            const QRect hg = w->menuBar()->actionGeometry(helpMenu->menuAction());
            CHECK166(hg.isValid() && hg.right() <= w->menuBar()->width() + 1,
                     "f: EN GUI 1.0.0 at 911x760 pushed OriginMenu_Help off menuBar (right="
                             << hg.right() << " vs width=" << w->menuBar()->width() << ")");
        }
        if (QToolBar *colTb = w->findChild<QToolBar *>(QStringLiteral("OriginToolbar_Column"))) {
            QToolButton *extBtn =
                    colTb->findChild<QToolButton *>(QStringLiteral("qt_toolbar_ext_button"));
            CHECK166(!extBtn || !extBtn->isVisible(),
                     "f: OriginToolbar_Column overflowed at 911x760");
        }

        // (3) JA Ribbon InspectorLegendFontFamily width & 'Engineering (k)' JA dictionary entry
        w->resize(1280, 820);
        w->switchToJapanese();
        pump166(20);
        CHECK166(QCoreApplication::translate("TableView", "Engineering (k)")
                         == QString::fromUtf8("工学表記 (k)"),
                 "f: TableView 'Engineering (k)' JA translation missing/mismatch");
        MultiLayer *ml = w->multilayerPlot(tbl, QStringList { QStringLiteral("T166_Narrow_2") },
                                            Graph::Line);
        w->activateSubWindow(ml);
        w->setUiStyleByName(QStringLiteral("torigraph"), false);
        if (auto *dock = w->graphInspectorDock()) {
            dock->show();
            dock->raise();
        }
        pump166(30);
        if (auto *cb = w->findChild<QComboBox *>(QStringLiteral("InspectorLegendFontFamily"))) {
            CHECK166(cb->minimumWidth() >= 162,
                     "f: InspectorLegendFontFamily minimumWidth too small (" << cb->minimumWidth()
                                                                            << ")");
            if (cb->isVisible() && !cb->currentText().isEmpty()) {
                const int textPx = cb->fontMetrics().horizontalAdvance(cb->currentText());
                CHECK166(cb->width() >= textPx + 24,
                         "f: InspectorLegendFontFamily clipped JA text (" << textPx << "px in "
                                                                          << cb->width() << "px)");
            }
        }

        // ---- g. Clean Streak R1 fixes: Matrix JA tooltip & menu Ctrl+Q, GuiReplay viewport, JA labels ----
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        w->switchToJapanese();
        w->activateSubWindow(mat);
        pump166(30);
        if (formulaBtn) {
            CHECK166(formulaBtn->toolTip().contains(QString::fromUtf8("行列値の設定..."))
                             && formulaBtn->toolTip().contains(QStringLiteral("Ctrl+Q")),
                     "g: OriginTbCol_FormulaBtn JA Matrix tooltip mismatch: "
                             << formulaBtn->toolTip().toStdString());
        }
        QAction *matActFound = nullptr;
        if (QMenu *matMenu = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Matrix"))) {
            for (QAction *a : matMenu->actions()) {
                if (a && a->objectName() == QLatin1String("OriginActMatrixFormula")) {
                    matActFound = a;
                    break;
                }
            }
        }
        if (matActFound) {
            CHECK166(matActFound->shortcut() == QKeySequence(Qt::CTRL | Qt::Key_Q),
                     "g: OriginMenu_Matrix formula action must display Ctrl+Q");
        } else {
            CHECK166(false, "g: OriginActMatrixFormula missing in OriginMenu_Matrix");
        }
        if (matVp) {
            matVp->setFocus(Qt::MouseFocusReason);
            pump166(10);
            QJsonObject rec;
            rec[QStringLiteral("format")] = QStringLiteral("torigraph-gui-recording");
            rec[QStringLiteral("version")] = 1;
            rec[QStringLiteral("events")] = QJsonArray {
                QJsonObject { { QStringLiteral("t"), 0.0 },
                              { QStringLiteral("type"), QStringLiteral("key_press") },
                              { QStringLiteral("target"), GuiEventRecorder::describeWidget(matVp, w.w) },
                              { QStringLiteral("key"), int(Qt::Key_Q) },
                              { QStringLiteral("mods"), QJsonArray { QStringLiteral("ctrl") } } }
            };
            GuiReplayOptions ropt;
            ropt.speed = 0.0;
            ropt.settleMs = 20;
            ropt.timeoutMs = 5000;
            ropt.shortcuts = true;
            const GuiReplayResult rep = GuiEventRecorder::replay(w.w, rec, ropt);
            pump166(20);
            QDialog *mvDlg = mat->findChild<QDialog *>(QStringLiteral("MatrixValuesDialog"));
            CHECK166(rep.ok && mvDlg && mvDlg->isVisible(),
                     "g: gui.replay Ctrl+Q on Matrix viewport must open MatrixValuesDialog: "
                             << rep.error.toStdString());
            if (mvDlg) {
                mvDlg->reject();
                pump166(10);
            }
        }
        CHECK166(QCoreApplication::translate("TableView", "Decimal Places (n)")
                         == QString::fromUtf8("小数点以下の桁数 (n)"),
                 "g: TableView 'Decimal Places (n)' JA translation mismatch");
        CHECK166(QCoreApplication::translate("PlotDialog", "Label Column")
                         == QString::fromUtf8("ラベル列"),
                 "g: PlotDialog 'Label Column' JA translation mismatch");
        CHECK166(QCoreApplication::translate("PlotDialog", "Auto (Label Column)")
                         == QString::fromUtf8("自動 (ラベル列)"),
                 "g: PlotDialog 'Auto (Label Column)' JA translation mismatch");
        CHECK166(QCoreApplication::translate("PlotDialog", "Auto Above")
                         == QString::fromUtf8("自動 (上)"),
                 "g: PlotDialog 'Auto Above' JA translation mismatch");
        CHECK166(QCoreApplication::translate("PlotDialog", "Offset X / Y (px)")
                         == QString::fromUtf8("オフセット X / Y (px)"),
                 "g: PlotDialog 'Offset X / Y (px)' JA translation mismatch");

        // ---- h. Self-enforcing gui.ui_lint sweep across ALL Ribbon GraphInspectorDock tabs (JA & EN) ----
        w->resize(1280, 860);
        w->setUiStyleByName(QStringLiteral("torigraph"), false);
        w->activateSubWindow(ml);
        if (auto *dock = w->graphInspectorDock()) {
            dock->show();
            dock->raise();
            dock->setCollapsedRail(false);
        }
        pump166(40);
        if (auto *chkCycle = w->findChild<QCheckBox *>(QStringLiteral("InspectorSchemeCycleShapes"))) {
            const int txtW = chkCycle->fontMetrics().horizontalAdvance(chkCycle->text());
            const int availW = qMax(chkCycle->width(), 198) - 24;
            CHECK166(txtW <= availW,
                     "g: InspectorSchemeCycleShapes JA text too wide (" << txtW << "px > "
                                                                        << availW << "px)");
        }

        PythonAutomationServer srv(w.w);
        const GraphInspectorDock::InspectorPageIndex inspTabs[] = {
            GraphInspectorDock::PageTabPageLayer,
            GraphInspectorDock::PageTabAxis,
            GraphInspectorDock::PageTabCurve,
            GraphInspectorDock::PageTabLegend,
        };
        for (int langIdx = 0; langIdx < 2; ++langIdx) {
            const bool useJa = (langIdx == 0);
            if (useJa)
                w->switchToJapanese();
            else
                w->switchToEnglish();
            w->activateSubWindow(ml);
            pump166(40);
            GraphInspectorDock *dock = w->graphInspectorDock();
            CHECK166(dock != nullptr && !dock->isCollapsedRail(),
                     "h: GraphInspectorDock must be expanded at 1280x860 in Ribbon mode");
            if (!dock)
                continue;
            for (GraphInspectorDock::InspectorPageIndex tabIdx : inspTabs) {
                dock->switchToInspectorPage(tabIdx);
                pump166(30);
                QJsonObject req;
                req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
                req[QStringLiteral("id")] = int(tabIdx) + 1;
                req[QStringLiteral("method")] = QStringLiteral("gui.ui_lint");
                req[QStringLiteral("params")] = QJsonObject {
                    { QStringLiteral("window"), QStringLiteral("main") },
                    { QStringLiteral("check_mnemonics"), true },
                    { QStringLiteral("check_context_menus"), true }
                };
                const QJsonObject res =
                        srv.handleRpcRequest(req).value(QStringLiteral("result")).toObject();
                const int probCnt = res.value(QStringLiteral("problem_count")).toInt(-1);
                if (probCnt != 0) {
                    const QJsonArray probs = res.value(QStringLiteral("problems")).toArray();
                    std::cerr << "  [ui_lint] lang=" << (useJa ? "JA" : "EN")
                              << " tab=" << int(tabIdx) << " probs="
                              << QJsonDocument(probs).toJson(QJsonDocument::Compact).toStdString()
                              << "\n";
                }
                CHECK166(res.value(QStringLiteral("clean")).toBool() && probCnt == 0,
                         "h: Ribbon GraphInspectorDock gui.ui_lint failed in "
                                 << (useJa ? "JA" : "EN") << " tab=" << int(tabIdx)
                                 << " problem_count=" << probCnt);
            }
        }
    }

    // ---- i. JA analysis & setup dialog ui_lint + translation + unlayouted-widget check ----
    {
        AppWinGuard166 w(new ApplicationWindow());
        InteractiveGuard166 ig(w.w);
        w->setUiStyleByName(QStringLiteral("origin"), false);
        w->switchToJapanese();
        pump166(40);

        Table *t = w->newTable(QStringLiteral("Book166I"), 8, 4);
        CHECK166(t != nullptr, "i: failed to create Book166I");
        if (t) {
            t->setColPlotDesignation(0, SciDAVis::X);
            t->setColPlotDesignation(1, SciDAVis::Y);
            t->setColPlotDesignation(2, SciDAVis::yErr);
            t->setColPlotDesignation(3, SciDAVis::noDesignation);
            for (int r = 0; r < 8; ++r) {
                t->setCell(r, 0, 0.01 * double(r));
                t->setCell(r, 1, 100.0 + 40.0 * double(r));
                t->setCell(r, 2, 2.0);
                t->setCell(r, 3, double(r));
            }
            w->activateSubWindow(t);
            pump166(30);

            PythonAutomationServer srv(w.w);
            auto checkDialogLint = [&](const QString &winName, const char *label) {
                QJsonObject req;
                req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
                req[QStringLiteral("id")] = 1;
                req[QStringLiteral("method")] = QStringLiteral("gui.ui_lint");
                req[QStringLiteral("params")] = QJsonObject {
                    { QStringLiteral("window"), winName },
                    { QStringLiteral("check_mnemonics"), true },
                    { QStringLiteral("check_context_menus"), true }
                };
                const QJsonObject res =
                        srv.handleRpcRequest(req).value(QStringLiteral("result")).toObject();
                const int probCnt = res.value(QStringLiteral("problem_count")).toInt(-1);
                if (probCnt != 0) {
                    std::cerr << "  [166i ui_lint " << label << "] probs="
                              << QJsonDocument(res.value(QStringLiteral("problems")).toArray())
                                         .toJson(QJsonDocument::Compact)
                                         .toStdString()
                              << "\n";
                }
                CHECK166(res.value(QStringLiteral("clean")).toBool() && probCnt == 0,
                         "i: " << label << " gui.ui_lint failed (problem_count=" << probCnt
                               << ")");
            };

            // (i1) Tensile & Rp0.2 dialog with no graphs open: cbSourceMode must be hidden
            bool sawTensileModal = false;
            QTimer::singleShot(120, w.w, [&]() {
                QDialog *dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (dlg && dlg->objectName() == QLatin1String("TensileAnalysisDialog")) {
                    sawTensileModal = true;
                    QComboBox *cbSrc =
                            dlg->findChild<QComboBox *>(QStringLiteral("TensileSourceModeCombo"));
                    CHECK166(cbSrc && !cbSrc->isVisible(),
                             "i1: TensileSourceModeCombo must be hidden when no graph exists");
                    for (QObject *ch : dlg->children()) {
                        if (QWidget *cw = qobject_cast<QWidget *>(ch)) {
                            if (cw->isVisible() && cw->pos() == QPoint(0, 0)
                                && !cw->inherits("QSizeGrip")) {
                                CHECK166(false,
                                         "i1: visible orphan widget at (0,0) in Tensile dialog: "
                                                 << cw->metaObject()->className());
                            }
                        }
                    }
                    checkDialogLint(QStringLiteral("TensileAnalysisDialog"), "TensileDialog");
                    dlg->reject();
                }
            });
            CurveMathTools::showTensileYieldDialog(w.w);
            pump166(30);
            CHECK166(sawTensileModal, "i1: TensileAnalysisDialog did not open");

            // (i2) OriginPlotSetupDialog JA checkbox translation + ui_lint
            QSettings &st166i = ApplicationWindow::getSettings();
            const QVariant prevAutoPlot =
                    st166i.value(QStringLiteral("/Origin/AutoPlotAllYWhenUnselected"));
            st166i.setValue(QStringLiteral("/Origin/AutoPlotAllYWhenUnselected"), false);
            bool sawPlotSetupModal = false;
            QTimer::singleShot(120, w.w, [&]() {
                QDialog *dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (dlg && dlg->objectName() == QLatin1String("OriginPlotSetupDialog")) {
                    sawPlotSetupModal = true;
                    QCheckBox *chkErr = dlg->findChild<QCheckBox *>(
                            QStringLiteral("OriginPlotSetup_AttachErrCheck"));
                    CHECK166(chkErr
                                     && chkErr->text().contains(QString::fromUtf8("誤差列")),
                             "i2: OriginPlotSetup_AttachErrCheck not translated to JA: "
                                     << (chkErr ? chkErr->text().toStdString() : "<null>"));
                    checkDialogLint(QStringLiteral("OriginPlotSetupDialog"),
                                    "OriginPlotSetupDialog");
                    dlg->reject();
                }
            });
            w->plotColumnsFromTable(t, Graph::LineSymbols);
            pump166(30);
            if (prevAutoPlot.isValid())
                st166i.setValue(QStringLiteral("/Origin/AutoPlotAllYWhenUnselected"), prevAutoPlot);
            else
                st166i.remove(QStringLiteral("/Origin/AutoPlotAllYWhenUnselected"));
            CHECK166(sawPlotSetupModal, "i2: OriginPlotSetupDialog did not open");

            // (i3) LinearFitXDialog JA translations + ui_lint
            LinearFitXDialog linDlg(w.w, nullptr, t, w.w);
            linDlg.setAttribute(Qt::WA_DontShowOnScreen, true);
            linDlg.show();
            pump166(40);
            auto *cbTheme = linDlg.findChild<QComboBox *>(QStringLiteral("xfThemeCombo_LinearFit"));
            auto *btnManage =
                    linDlg.findChild<QPushButton *>(QStringLiteral("xfManageThemeBtn_LinearFit"));
            auto *chkApparent =
                    linDlg.findChild<QCheckBox *>(QStringLiteral("linFitApparentCheck"));
            auto *chkTwoPts = linDlg.findChild<QCheckBox *>(QStringLiteral("linFitTwoPtsCheck"));
            auto *chkSumBox =
                    linDlg.findChild<QCheckBox *>(QStringLiteral("linFitSummaryBoxCheck"));
            auto *gbOut = linDlg.findChild<QGroupBox *>(QStringLiteral("xfOutputGroup_LinearFit"));
            CHECK166(cbTheme && cbTheme->itemText(0) == QString::fromUtf8("<既定設定>"),
                     "i3: xfThemeCombo_LinearFit default item not JA: "
                             << (cbTheme ? cbTheme->itemText(0).toStdString() : "<null>"));
            CHECK166(btnManage && btnManage->text() == QString::fromUtf8("管理..."),
                     "i3: xfManageThemeBtn_LinearFit not JA: "
                             << (btnManage ? btnManage->text().toStdString() : "<null>"));
            CHECK166(chkApparent
                             && chkApparent->text().contains(
                                     QString::fromUtf8("見かけのフィット")),
                     "i3: linFitApparentCheck not JA");
            CHECK166(chkTwoPts && chkTwoPts->text() == QString::fromUtf8("2点フィット曲線"),
                     "i3: linFitTwoPtsCheck not JA");
            CHECK166(chkSumBox
                             && chkSumBox->text()
                                        == QString::fromUtf8("グラフにフィット結果ボックスを表示"),
                     "i3: linFitSummaryBoxCheck not JA");
            CHECK166(gbOut && gbOut->title() == QString::fromUtf8("出力"),
                     "i3: xfOutputGroup_LinearFit title not JA");
            bool foundRowsFromJa = false;
            for (QLabel *lbl : linDlg.findChildren<QLabel *>()) {
                if (lbl->text() == QString::fromUtf8("開始行:"))
                    foundRowsFromJa = true;
            }
            CHECK166(foundRowsFromJa, "i3: 'Rows From:' label not translated to '開始行:'");
            checkDialogLint(QStringLiteral("LinearFitXDialog"), "LinearFitXDialog");
            linDlg.close();
        }
    }

    // ---- j. Ribbon JA -> LearningCenter/WorkHardening -> ui_lint(check_context_menus=True) -> EN -> Alt+V/U/Down/Return -> GUI 1.0.0 crash repro ----
    {
        AppWinGuard166 w(new ApplicationWindow());
        InteractiveGuard166 ig(w.w);
        w->setUiStyleByName(QStringLiteral("torigraph"), false);
        w->resize(1280, 860);
        w->show();
        w->switchToJapanese();
        pump166(30);

        PythonAutomationServer srv(w.w);
        auto callRpc = [&](const QString &method, const QJsonObject &params) -> QJsonObject {
            QJsonObject req;
            req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
            req[QStringLiteral("id")] = 1;
            req[QStringLiteral("method")] = method;
            req[QStringLiteral("params")] = params;
            return srv.handleRpcRequest(req);
        };

        // Step 1: Open Sample Gallery (Learning Center) -> AA7075-T6 -> Generate & Run Recommended Analysis
        bool sawGallery = false;
        {
            ModalDriver166 galDriver(w.w, [&](QWidget *modal) {
                QDialog *dlg = qobject_cast<QDialog *>(modal);
                if (!dlg)
                    return;
                sawGallery = true;
                QListWidget *lw = dlg->findChild<QListWidget *>();
                if (lw) {
                    for (int i = 0; i < lw->count(); ++i) {
                        if (lw->item(i)->data(Qt::UserRole).toString()
                            == QLatin1String("tensile_alznmg")) {
                            lw->setCurrentRow(i);
                            break;
                        }

                    }
                }
                for (QPushButton *pb : dlg->findChildren<QPushButton *>()) {
                    if (pb->text().contains(QStringLiteral("Recommended"))
                        || pb->text().contains(QStringLiteral("推奨"))) {
                        pb->click();
                        return;
                    }
                }
                dlg->accept();
            }, 500);
            w->showSampleGalleryDialog();
        }
        pump166(40);
        CHECK166(sawGallery, "j: Sample Gallery modal dialog did not open");

        // Run ui_lint(check_context_menus=true) on ConsiderePlot11 before WorkHardeningAnalysisDialog
        callRpc(QStringLiteral("gui.ui_lint"),
                QJsonObject { { QStringLiteral("window"), QStringLiteral("main") },
                              { QStringLiteral("check_mnemonics"), true },
                              { QStringLiteral("check_context_menus"), true } });

        // Activate AA7075TensilePlot so WorkHardeningAnalysisDialog analyzes the tensile curve cleanly
        for (MyWidget *mw : w->windowsList()) {
            if (auto *ml = qobject_cast<MultiLayer *>(mw)) {
                if (ml->name().startsWith(QLatin1String("AA7075TensilePlot"))) {
                    w->activateSubWindow(ml);
                    pump166(15);
                    break;
                }
            }
        }

        // Step 2: Open WorkHardeningAnalysisDialog and accept to create ConsiderePlot12
        bool sawWh = false;
        {
            ModalDriver166 whDriver(w.w, [&](QWidget *modal) {
                QDialog *dlg = qobject_cast<QDialog *>(modal);
                if (dlg && dlg->objectName() == QLatin1String("WorkHardeningAnalysisDialog")) {
                    sawWh = true;
                    dlg->accept();
                }
            }, 400);
            CurveMathTools::showWorkHardeningDialog(w.w);
        }
        pump166(30);
        CHECK166(sawWh, "j: WorkHardeningAnalysisDialog did not open");

        auto lintRibbonTabs = [&](const char *tag) {
            QTabBar *tb = w->modernRibbonBar()
                    ? w->modernRibbonBar()->findChild<QTabBar *>()
                    : nullptr;
            const int cnt = tb ? qMin(4, tb->count()) : 1;
            for (int ti = 0; ti < cnt; ++ti) {
                if (tb) {
                    tb->setCurrentIndex(ti);
                    pump166(10);
                }
                const QJsonObject res = callRpc(
                        QStringLiteral("gui.ui_lint"),
                        QJsonObject { { QStringLiteral("window"), QStringLiteral("main") },
                                      { QStringLiteral("check_mnemonics"), true },
                                      { QStringLiteral("check_context_menus"), true } })
                                                .value(QStringLiteral("result"))
                                                .toObject();
                const int probCnt = res.value(QStringLiteral("problem_count")).toInt(-1);
                if (probCnt != 0) {
                    std::cerr << "  [" << tag << " tab=" << ti << "] probs="
                              << QJsonDocument(res.value(QStringLiteral("problems")).toArray())
                                         .toJson(QJsonDocument::Compact)
                                         .toStdString()
                              << "\n";
                }
                CHECK166(res.value(QStringLiteral("clean")).toBool(false) && probCnt == 0,
                         tag << " gui.ui_lint failed on tab " << ti);
            }
        };

        lintRibbonTabs("j_JA");
        w->switchToEnglish();
        pump166(25);
        lintRibbonTabs("j_EN");

        // Switch from EN Ribbon to GUI 1.0.0 via QMenu::keyPressEvent (View -> UI Style -> Down -> Return)
        QMenu *uiStyleMenu = w->findChild<QMenu *>(QStringLiteral("menuUiStyle"));
        QMenu *viewMenu = nullptr;
        if (uiStyleMenu && w->menuBar()) {
            for (QAction *act : w->menuBar()->actions()) {
                if (act->menu() && act->menu()->actions().contains(uiStyleMenu->menuAction())) {
                    viewMenu = act->menu();
                    break;
                }
            }
        }
        CHECK166(viewMenu != nullptr && uiStyleMenu != nullptr, "j: View/UI Style menu not found");
        if (viewMenu && uiStyleMenu) {
            viewMenu->popup(w->mapToGlobal(QPoint(120, 40)));
            viewMenu->setActiveAction(uiStyleMenu->menuAction());
            QKeyEvent rightOpen(QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier);
            QApplication::sendEvent(viewMenu, &rightOpen);
            QKeyEvent downKey(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
            QApplication::sendEvent(uiStyleMenu, &downKey);
            QKeyEvent retKey(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            QApplication::sendEvent(uiStyleMenu, &retKey);
        } else {
            w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        }
        pump166(40);
        CHECK166(w->isOriginProUiStyle(), "j: switch from EN Ribbon to GUI 1.0.0 failed");

        // Switch EN GUI 1.0.0 -> JA GUI 1.0.0 -> Ribbon -> EN -> GUI 1.0.0 -> JA at 1280x860
        // and verify OriginToolbar_Standard/Column/Format have no overflow chevron (#474).
        auto checkOriginTopBarsClean = [&](const char *phaseTag) {
            for (const char *tbName :
                 { "OriginToolbar_Standard", "OriginToolbar_Column", "OriginToolbar_Format" }) {
                if (QToolBar *tb = w->findChild<QToolBar *>(QString::fromLatin1(tbName))) {
                    if (!tb->isVisible())
                        continue;
                    QToolButton *ext =
                            tb->findChild<QToolButton *>(QStringLiteral("qt_toolbar_ext_button"));
                    CHECK166(!ext || !ext->isVisible(),
                             phaseTag << ": " << tbName
                                      << " overflow chevron visible at 1280x860 (w=" << tb->width()
                                      << ")");
                }
            }
        };
        w->switchToJapanese();
        pump166(40);
        checkOriginTopBarsClean("j_JA_GUI100_1");
        w->setUiStyle(ApplicationWindow::UiStyle::ToriGraph, false);
        pump166(30);
        w->switchToEnglish();
        pump166(25);
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        pump166(30);
        w->switchToJapanese();
        pump166(50);
        checkOriginTopBarsClean("j_JA_GUI100_2");

        // Verify queued actionUiStyleToriGraph returns cleanly to Ribbon mode
        if (QAction *actTg = w->findChild<QAction *>(QStringLiteral("actionUiStyleToriGraph"))) {
            actTg->trigger();
            pump166(40);
            CHECK166(!w->isOriginProUiStyle(),
                     "j: queued switch from GUI 1.0.0 back to Ribbon failed");
        }
        w->setUiStyle(ApplicationWindow::UiStyle::ToriGraph, false);
    }

    if (g166Failures == 0) {
        std::cout << "[PASS] Suite 166: Version 1.0.0, GUI 1.0.0, AutoUpdater & Spec items\n";
    }
    return g166Failures;
}
