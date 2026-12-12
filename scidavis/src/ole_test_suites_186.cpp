/***************************************************************************
    File                 : ole_test_suites_186.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 186:
                           (a) FirstRunGuideCard Ribbon JA ui_lint across viewports
                           (b) Text -> Numeric column mode toggle preserves _tg_mixed_texts
                               with Undo/Redo (RPC set_meta & TableView::applyType)
                           (c) Runtime JA <-> EN retranslation for TableView widgets
                               and QwtScaleWidget axis tooltips
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "FirstRunGuide.h"
#include "Graph.h"
#include "MultiLayer.h"
#include "PythonAutomationServer.h"
#include "ScalePicker.h"
#include "Table.h"
#include "future/core/column/Column.h"
#include "future/table/TableModel.h"
#include "future/table/TableView.h"
#include "future/table/future_Table.h"

#include <qwt_plot.h>
#include <qwt_scale_widget.h>

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QPushButton>
#include <QRegularExpression>
#include <QTabBar>
#include <QToolButton>
#include <QUndoStack>
#include <cmath>
#include <iostream>

namespace {

int g186Failures = 0;

#define CHECK186(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 186" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g186Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump186(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

bool hasJapaneseChars186(const QString &s)
{
    return s.contains(
            QRegularExpression(QStringLiteral("[\\x{3000}-\\x{30FF}\\x{4E00}-\\x{9FFF}\\x{FF00}-\\x{FFEF}]")));
}

struct AppWinGuard186
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard186(ApplicationWindow *ptr) : w(ptr)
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
            pump186(40);
        }
    }
    ~AppWinGuard186()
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

QJsonObject callRpc186(PythonAutomationServer &srv, const QString &method,
                       const QJsonObject &params)
{
    QJsonObject req;
    req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    req[QStringLiteral("id")] = 18601;
    req[QStringLiteral("method")] = method;
    req[QStringLiteral("params")] = params;
    return srv.handleRpcRequest(req);
}

} // namespace

int runSuite186FirstRunGuideMixedNumericAndTableRetranslate(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    std::cout << "\n=== Suite 186: FirstRunGuide JA clip, Text->Numeric mixed texts, Table/Axis JA->EN ===\n";
    g186Failures = 0;

    // -----------------------------------------------------------------------
    // 186a: FirstRunGuideCard Ribbon JA across 1024x720, 1280x860, 1920x1080
    // -----------------------------------------------------------------------
    {
        AppWinGuard186 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK186(w != nullptr, "a: ApplicationWindow created");
        if (w) {
            ToriFirstRunGuide::resetSessionState();
            ToriFirstRunGuide::setDismissed(false);
            w->switchToJapanese();
            w->setUiStyleByName(QStringLiteral("gui_1_0_0"), false);
            pump186(40);

            MultiLayer *ml = w->newGraph();
            CHECK186(ml != nullptr, "a: MultiLayer created");
            if (ml) {
                w->activateSubWindow(ml);
                pump186(30);
                QWidget *cardW = ToriFirstRunGuide::showOn(ml);
                auto *card = qobject_cast<FirstRunGuideCard *>(cardW);
                CHECK186(card != nullptr && card->isVisible(), "a: FirstRunGuideCard visible");
                if (card) {
                    PythonAutomationServer srv(w);
                    const QSize viewports[] = { QSize(1024, 720), QSize(1280, 860),
                                                QSize(1920, 1080) };
                    for (const QSize &vp : viewports) {
                        w->resize(vp);
                        pump186(40);
                        auto *chk = card->findChild<QCheckBox *>(
                                QStringLiteral("firstRunGuideDontShow"));
                        auto *btnShort = card->findChild<QPushButton *>(
                                QStringLiteral("firstRunGuideShortcuts"));
                        auto *btnClose = card->findChild<QPushButton *>(
                                QStringLiteral("firstRunGuideClose"));
                        CHECK186(chk && chk->width() >= chk->sizeHint().width(),
                                 "a: firstRunGuideDontShow clipped at " << vp.width() << "x"
                                                                        << vp.height()
                                                                        << " w=" << (chk ? chk->width() : -1)
                                                                        << " hint=" << (chk ? chk->sizeHint().width() : -1));
                        CHECK186(btnShort && btnShort->width() >= btnShort->sizeHint().width(),
                                 "a: firstRunGuideShortcuts clipped at " << vp.width() << "x"
                                                                         << vp.height());
                        CHECK186(btnClose && btnClose->width() >= btnClose->sizeHint().width(),
                                 "a: firstRunGuideClose clipped at " << vp.width() << "x"
                                                                     << vp.height());

                        const QJsonObject lintResp = callRpc186(
                                srv, QStringLiteral("gui.ui_lint"),
                                QJsonObject { { QStringLiteral("window"), QStringLiteral("main") },
                                              { QStringLiteral("check_mnemonics"), true } });
                        const QJsonObject res =
                                lintResp.value(QStringLiteral("result")).toObject();
                        const QJsonArray probs = res.value(QStringLiteral("problems")).toArray();
                        if (!res.value(QStringLiteral("ok")).toBool(false) || !probs.isEmpty()) {
                            for (const QJsonValue &pv : probs) {
                                std::cerr << "  [186a ui_lint " << vp.width() << "x" << vp.height()
                                          << "] "
                                          << pv.toObject()
                                                     .value(QStringLiteral("message"))
                                                     .toString()
                                                     .toStdString()
                                          << std::endl;
                            }
                        }
                        CHECK186(res.value(QStringLiteral("ok")).toBool(false) && probs.isEmpty(),
                                 "a: gui.ui_lint failed in Ribbon JA at " << vp.width() << "x"
                                                                          << vp.height());
                    }

                    // Narrow graph host reflow check (2-row footer fallback)
                    ml->resize(360, 320);
                    pump186(30);
                    auto *chk = card->findChild<QCheckBox *>(
                            QStringLiteral("firstRunGuideDontShow"));
                    CHECK186(chk && chk->width() >= chk->sizeHint().width(),
                             "a: narrow reflow firstRunGuideDontShow must not clip");

                    // EN -> JA retranslation on card
                    w->switchToEnglish();
                    pump186(30);
                    CHECK186(chk && !hasJapaneseChars186(chk->text()),
                             "a: FirstRunGuideCard must switch to EN");
                    w->switchToJapanese();
                    pump186(30);
                    CHECK186(chk && hasJapaneseChars186(chk->text()),
                             "a: FirstRunGuideCard must switch back to JA");

                    card->closeCard();
                    pump186(20);
                }
            }
            ToriFirstRunGuide::setDismissed(false);
            ToriFirstRunGuide::resetSessionState();
        }
    }

    // -----------------------------------------------------------------------
    // 186b: Text -> Numeric preserves _tg_mixed_texts with Undo/Redo
    // -----------------------------------------------------------------------
    {
        AppWinGuard186 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK186(w != nullptr, "b: ApplicationWindow created");
        if (w) {
            PythonAutomationServer srv(w);
            Table *t = w->newTable(QStringLiteral("MixedRoundTrip186"), 22, 2);
            CHECK186(t != nullptr, "b: Table created");
            if (t) {
                QStringList rows;
                for (int r = 0; r < 22; ++r) {
                    if (r == 2)
                        rows << QStringLiteral("%1\tOVER").arg(r + 1);
                    else if (r == 5)
                        rows << QStringLiteral("%1\t").arg(r + 1);
                    else if (r == 14)
                        rows << QStringLiteral("%1\t<0.01").arg(r + 1);
                    else
                        rows << QStringLiteral("%1\t%2").arg(r + 1).arg((r + 1) * 1.5);
                }
                const QJsonObject pasteResp = callRpc186(
                        srv, QStringLiteral("table.paste_tsv"),
                        QJsonObject { { QStringLiteral("table"), t->name() },
                                      { QStringLiteral("text"), rows.join(QLatin1Char('\n')) },
                                      { QStringLiteral("start_row"), 0 },
                                      { QStringLiteral("start_col"), 0 },
                                      { QStringLiteral("header"), false } });
                pump186(20);
                CHECK186(pasteResp.contains(QStringLiteral("result")), "b: paste_tsv failed");

                Column *col1 = t->column(1);
                CHECK186(col1 && col1->columnMode() == SciDAVis::ColumnMode::Numeric,
                         "b: initial pasted col1 should be Numeric");
                CHECK186(future::Table::mixedCellText(col1, 2) == QStringLiteral("OVER")
                                 && future::Table::mixedCellText(col1, 14) == QStringLiteral("<0.01"),
                         "b: initial paste must keep OVER & <0.01 in _tg_mixed_texts");

                // Numeric -> Text via RPC table.set_column_meta
                const QJsonObject toTextResp = callRpc186(
                        srv, QStringLiteral("table.set_column_meta"),
                        QJsonObject { { QStringLiteral("table"), t->name() },
                                      { QStringLiteral("col"), 1 },
                                      { QStringLiteral("mode"), QStringLiteral("text") } });
                pump186(20);
                CHECK186(toTextResp.contains(QStringLiteral("result")), "b: set_column_meta text failed");
                CHECK186(col1->columnMode() == SciDAVis::ColumnMode::Text
                                 && col1->textAt(2) == QStringLiteral("OVER")
                                 && col1->textAt(14) == QStringLiteral("<0.01"),
                         "b: Numeric->Text must keep OVER & <0.01 as cell texts");

                // Text -> Numeric via RPC table.set_column_meta
                const QJsonObject toNumResp = callRpc186(
                        srv, QStringLiteral("table.set_column_meta"),
                        QJsonObject { { QStringLiteral("table"), t->name() },
                                      { QStringLiteral("col"), 1 },
                                      { QStringLiteral("mode"), QStringLiteral("numeric") } });
                pump186(20);
                CHECK186(toNumResp.contains(QStringLiteral("result")),
                         "b: set_column_meta numeric failed");
                auto checkNumericMixed = [&](const char *tag) {
                    CHECK186(col1->columnMode() == SciDAVis::ColumnMode::Numeric,
                             "b: " << tag << " col1 must be Numeric");
                    CHECK186(!col1->isInvalid(0) && std::abs(col1->valueAt(0) - 1.5) < 1e-12,
                             "b: " << tag << " row 0 must keep 1.5");
                    CHECK186(col1->isInvalid(2)
                                     && future::Table::mixedCellText(col1, 2)
                                             == QStringLiteral("OVER"),
                             "b: " << tag << " row 2 must preserve 'OVER' in _tg_mixed_texts");
                    CHECK186(col1->isInvalid(5)
                                     && future::Table::mixedCellText(col1, 5).isEmpty(),
                             "b: " << tag << " row 5 empty cell must stay empty");
                    CHECK186(col1->isInvalid(14)
                                     && future::Table::mixedCellText(col1, 14)
                                             == QStringLiteral("<0.01"),
                             "b: " << tag << " row 14 must preserve '<0.01' in _tg_mixed_texts");
                };
                checkNumericMixed("set_meta Text->Numeric");

                const QJsonObject cell2 = callRpc186(
                        srv, QStringLiteral("table.get_cell"),
                        QJsonObject { { QStringLiteral("table"), t->name() },
                                      { QStringLiteral("row"), 2 },
                                      { QStringLiteral("col"), 1 } });
                const QJsonObject cell14 = callRpc186(
                        srv, QStringLiteral("table.get_cell"),
                        QJsonObject { { QStringLiteral("table"), t->name() },
                                      { QStringLiteral("row"), 14 },
                                      { QStringLiteral("col"), 1 } });
                const QJsonObject cell2Res = cell2.value(QStringLiteral("result")).toObject();
                const QJsonObject cell14Res = cell14.value(QStringLiteral("result")).toObject();
                CHECK186(cell2Res.value(QStringLiteral("value")).toString()
                                         == QStringLiteral("OVER")
                                 && cell2Res.value(QStringLiteral("text")).toString()
                                         == QStringLiteral("OVER"),
                         "b: get_cell(2,1) must return 'OVER'");
                CHECK186(cell14Res.value(QStringLiteral("value")).toString()
                                         == QStringLiteral("<0.01")
                                 && cell14Res.value(QStringLiteral("text")).toString()
                                         == QStringLiteral("<0.01"),
                         "b: get_cell(14,1) must return '<0.01'");

                // Numeric -> Text again (roundtrip)
                const QJsonObject backTextResp = callRpc186(
                        srv, QStringLiteral("table.set_column_meta"),
                        QJsonObject { { QStringLiteral("table"), t->name() },
                                      { QStringLiteral("col"), 1 },
                                      { QStringLiteral("mode"), QStringLiteral("text") } });
                pump186(20);
                CHECK186(backTextResp.contains(QStringLiteral("result"))
                                 && col1->columnMode() == SciDAVis::ColumnMode::Text
                                 && col1->textAt(2) == QStringLiteral("OVER")
                                 && col1->textAt(14) == QStringLiteral("<0.01"),
                         "b: Text->Numeric->Text roundtrip must preserve OVER & <0.01");

                // Undo Numeric -> Text, then Undo Text -> Numeric -> back to Text
                QUndoStack *us = t->d_future_table ? t->d_future_table->undoStack() : nullptr;
                CHECK186(us != nullptr, "b: undoStack exists");
                if (us) {
                    us->undo();
                    pump186(20);
                    checkNumericMixed("Undo Numeric->Text");

                    us->undo();
                    pump186(20);
                    CHECK186(col1->columnMode() == SciDAVis::ColumnMode::Text
                                     && col1->textAt(2) == QStringLiteral("OVER")
                                     && col1->textAt(14) == QStringLiteral("<0.01")
                                     && future::Table::mixedCellTextsMap(col1).isEmpty(),
                             "b: Undo of Text->Numeric must restore Text column without stale mixed map");

                    // Redo Text->Numeric
                    us->redo();
                    pump186(20);
                    checkNumericMixed("Redo Text->Numeric");
                }

                // Also verify TableView::applyType() path (Column Properties Type -> Numeric)
                Table *t2 = w->newTable(QStringLiteral("ApplyTypeMixed186"), 4, 1);
                CHECK186(t2 != nullptr, "b: Table2 created");
                if (t2) {
                    Column *c0 = t2->column(0);
                    c0->setColumnMode(SciDAVis::ColumnMode::Text);
                    c0->setTextAt(0, QStringLiteral("12.5"));
                    c0->setTextAt(1, QStringLiteral("OVER"));
                    c0->setTextAt(2, QStringLiteral("<0.01"));
                    c0->setTextAt(3, QStringLiteral("25"));
                    pump186(20);

                    auto *tv = static_cast<TableView *>(t2);
                    t2->d_future_table->setCurrentColumn(0);
                    tv->goToCell(0, 0);
                    QComboBox *typeBox = t2->findChild<QComboBox *>(QStringLiteral("type_box"));
                    QPushButton *applyBtn =
                            t2->findChild<QPushButton *>(QStringLiteral("button_set_type"));
                    CHECK186(typeBox != nullptr && applyBtn != nullptr,
                             "b: TableView type_box and button_set_type exist");
                    if (typeBox && applyBtn) {
                        const int numIdx = typeBox->findData(int(SciDAVis::ColumnMode::Numeric));
                        CHECK186(numIdx >= 0, "b: Numeric item exists in type_box");
                        if (numIdx >= 0) {
                            typeBox->setCurrentIndex(numIdx);
                            applyBtn->click();
                            pump186(20);
                            CHECK186(c0->columnMode() == SciDAVis::ColumnMode::Numeric
                                             && future::Table::mixedCellText(c0, 1)
                                                     == QStringLiteral("OVER")
                                             && future::Table::mixedCellText(c0, 2)
                                                     == QStringLiteral("<0.01")
                                             && !c0->isInvalid(0)
                                             && std::abs(c0->valueAt(0) - 12.5) < 1e-12,
                                     "b: TableView::applyType(Numeric) must preserve OVER & <0.01");

                            if (QUndoStack *us2 = t2->d_future_table->undoStack()) {
                                us2->undo();
                                pump186(20);
                                CHECK186(c0->columnMode() == SciDAVis::ColumnMode::Text
                                                 && c0->textAt(1) == QStringLiteral("OVER")
                                                 && c0->textAt(2) == QStringLiteral("<0.01"),
                                         "b: Undo of applyType(Numeric) must restore Text cells");
                                us2->redo();
                                pump186(20);
                                CHECK186(c0->columnMode() == SciDAVis::ColumnMode::Numeric
                                                 && future::Table::mixedCellText(c0, 1)
                                                         == QStringLiteral("OVER")
                                                 && future::Table::mixedCellText(c0, 2)
                                                         == QStringLiteral("<0.01"),
                                         "b: Redo of applyType(Numeric) must restore mixed texts");
                            }
                        }
                    }
                }
            }
        }
    }

    // -----------------------------------------------------------------------
    // 186c: Runtime JA -> EN -> JA retranslation for TableView & QwtScaleWidget
    // -----------------------------------------------------------------------
    {
        AppWinGuard186 app(new ApplicationWindow());
        ApplicationWindow *w = app.w;
        CHECK186(w != nullptr, "c: ApplicationWindow created");
        if (w) {
            w->switchToJapanese();
            w->setUiStyleByName(QStringLiteral("gui_1_0_0"), false);
            pump186(40);

            Table *tbl = w->newTable(QStringLiteral("T186"), 4, 2);
            MultiLayer *ml = w->newGraph();
            CHECK186(tbl != nullptr && ml != nullptr, "c: Table and MultiLayer created");
            if (tbl && ml) {
                w->activateSubWindow(tbl);
                pump186(25);

                QWidget *tabBar = tbl->findChild<QWidget *>(QStringLiteral("OriginWorksheetTabBar"));
                auto *viewWidget =
                        tbl->findChild<QAbstractItemView *>(QStringLiteral("ToriTableViewWidget"));
                QWidget *vp = viewWidget ? viewWidget->viewport() : nullptr;
                auto *moreRoleBtn =
                        tbl->findChild<QToolButton *>(QStringLiteral("WorksheetMoreRoleBtn"));
                auto *prevColBtn =
                        tbl->findChild<QToolButton *>(QStringLiteral("previous_column_button"));
                auto *nextColBtn =
                        tbl->findChild<QToolButton *>(QStringLiteral("next_column_button"));

                CHECK186(tabBar && hasJapaneseChars186(tabBar->accessibleName()),
                         "c: JA OriginWorksheetTabBar accessibleName must be Japanese");
                CHECK186(vp && hasJapaneseChars186(vp->toolTip()),
                         "c: JA qt_scrollarea_viewport tooltip must be Japanese");
                CHECK186(moreRoleBtn && hasJapaneseChars186(moreRoleBtn->toolTip())
                                 && hasJapaneseChars186(moreRoleBtn->accessibleName()),
                         "c: JA WorksheetMoreRoleBtn tooltip & accessibleName must be Japanese");
                CHECK186(prevColBtn && hasJapaneseChars186(prevColBtn->toolTip())
                                 && hasJapaneseChars186(prevColBtn->accessibleName()),
                         "c: JA previous_column_button must be Japanese");
                CHECK186(nextColBtn && hasJapaneseChars186(nextColBtn->toolTip())
                                 && hasJapaneseChars186(nextColBtn->accessibleName()),
                         "c: JA next_column_button must be Japanese");

                Graph *g = ml->activeGraph();
                QwtScaleWidget *swLeft =
                        (g && g->plotWidget()) ? g->plotWidget()->axisWidget(QwtPlot::yLeft)
                                               : nullptr;
                QwtScaleWidget *swBottom =
                        (g && g->plotWidget()) ? g->plotWidget()->axisWidget(QwtPlot::xBottom)
                                               : nullptr;
                CHECK186(swLeft && hasJapaneseChars186(swLeft->toolTip()),
                         "c: JA QwtScaleWidget yLeft tooltip must be Japanese");
                CHECK186(swBottom && hasJapaneseChars186(swBottom->toolTip()),
                         "c: JA QwtScaleWidget xBottom tooltip must be Japanese");

                // Switch JA -> EN
                w->switchToEnglish();
                pump186(40);

                CHECK186(tabBar && tabBar->accessibleName() == QStringLiteral("Worksheet Tab Bar")
                                 && !hasJapaneseChars186(tabBar->accessibleName()),
                         "c: EN OriginWorksheetTabBar accessibleName stale: '"
                                 << (tabBar ? tabBar->accessibleName().toStdString() : "<null>")
                                 << "'");
                CHECK186(vp
                                 && vp->toolTip()
                                         == QStringLiteral(
                                                 "Paste data from Excel (Ctrl+V) or drag and drop "
                                                 "a CSV / Excel (.xlsx) file here")
                                 && !hasJapaneseChars186(vp->toolTip()),
                         "c: EN qt_scrollarea_viewport tooltip stale: '"
                                 << (vp ? vp->toolTip().toStdString() : "<null>") << "'");
                CHECK186(moreRoleBtn && !hasJapaneseChars186(moreRoleBtn->toolTip())
                                 && !hasJapaneseChars186(moreRoleBtn->accessibleName())
                                 && moreRoleBtn->accessibleName() == moreRoleBtn->toolTip(),
                         "c: EN WorksheetMoreRoleBtn tooltip/accessibleName stale: '"
                                 << (moreRoleBtn ? moreRoleBtn->accessibleName().toStdString()
                                                 : "<null>")
                                 << "'");
                CHECK186(prevColBtn && !hasJapaneseChars186(prevColBtn->toolTip())
                                 && !hasJapaneseChars186(prevColBtn->accessibleName()),
                         "c: EN previous_column_button stale: '"
                                 << (prevColBtn ? prevColBtn->accessibleName().toStdString()
                                                : "<null>")
                                 << "'");
                CHECK186(nextColBtn && !hasJapaneseChars186(nextColBtn->toolTip())
                                 && !hasJapaneseChars186(nextColBtn->accessibleName()),
                         "c: EN next_column_button stale: '"
                                 << (nextColBtn ? nextColBtn->accessibleName().toStdString()
                                                : "<null>")
                                 << "'");
                for (QTabBar *tb : tbl->findChildren<QTabBar *>()) {
                    if (!tb)
                        continue;
                    if (auto *lb = tb->findChild<QAbstractButton *>(
                                QStringLiteral("ScrollLeftButton"))) {
                        CHECK186(!hasJapaneseChars186(lb->accessibleName())
                                         && !hasJapaneseChars186(lb->toolTip()),
                                 "c: EN ScrollLeftButton stale");
                    }
                    if (auto *rb = tb->findChild<QAbstractButton *>(
                                QStringLiteral("ScrollRightButton"))) {
                        CHECK186(!hasJapaneseChars186(rb->accessibleName())
                                         && !hasJapaneseChars186(rb->toolTip()),
                                 "c: EN ScrollRightButton stale");
                    }
                }
                CHECK186(swLeft && swLeft->toolTip() == ScalePicker::axisToolTip()
                                 && !hasJapaneseChars186(swLeft->toolTip()),
                         "c: EN QwtScaleWidget yLeft tooltip stale: '"
                                 << (swLeft ? swLeft->toolTip().toStdString() : "<null>") << "'");
                CHECK186(swBottom && swBottom->toolTip() == ScalePicker::axisToolTip()
                                 && !hasJapaneseChars186(swBottom->toolTip()),
                         "c: EN QwtScaleWidget xBottom tooltip stale: '"
                                 << (swBottom ? swBottom->toolTip().toStdString() : "<null>")
                                 << "'");

                // Round-trip EN -> JA
                w->switchToJapanese();
                pump186(40);
                CHECK186(tabBar && hasJapaneseChars186(tabBar->accessibleName()),
                         "c: EN->JA OriginWorksheetTabBar must return to Japanese");
                CHECK186(vp && hasJapaneseChars186(vp->toolTip()),
                         "c: EN->JA qt_scrollarea_viewport must return to Japanese");
                CHECK186(moreRoleBtn && hasJapaneseChars186(moreRoleBtn->accessibleName()),
                         "c: EN->JA WorksheetMoreRoleBtn must return to Japanese");
                CHECK186(swLeft && hasJapaneseChars186(swLeft->toolTip()),
                         "c: EN->JA QwtScaleWidget yLeft tooltip must return to Japanese");
            }
        }
    }

    if (g186Failures == 0)
        std::cout << "[PASS] Suite 186\n";
    else
        std::cerr << "[FAIL] Suite 186: " << g186Failures << " failure(s)\n";
    return g186Failures;
}
