#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "ArrowMarker.h"
#include "Folder.h"
#include "FormatPainter.h"
#include "Graph.h"
#include "ImageMarker.h"
#include "Legend.h"
#include "MultiLayer.h"
#include "OriginStyleSideRail.h"
#include "SelectionMoveResizer.h"
#include "Table.h"
#include "Workbook.h"
#include "core/column/Column.h"
#include "future/table/TableDoubleHeaderView.h"
#include "future/table/TableModel.h"
#include "future/table/TableView.h"
#include "future/table/future_Table.h"

#include <QApplication>
#include <QComboBox>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QImage>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMdiArea>
#include <QMdiSubWindow>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QToolButton>
#include <QUndoStack>

#include <cmath>
#include <functional>
#include <iostream>

#define CHECK158(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "Suite 158 FAIL: " << msg << std::endl;                                   \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

namespace {

static void pump158(int ms = 25)
{
    QCoreApplication::processEvents(QEventLoop::AllEvents, ms);
}

struct AppWinGuard158
{
    ApplicationWindow *app = nullptr;
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    explicit AppWinGuard158(ApplicationWindow *w)
        : app(w),
          prevNonInteractive(qApp->property("torigraph_noninteractive")),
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
    ~AppWinGuard158()
    {
        if (app) {
            app->savedProject();
            app->setOleEmbeddedMode(true);
            delete app;
        }
        pump158();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

static bool waitUntil158(const std::function<bool()> &pred, int timeoutMs = 6000)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        if (pred())
            return true;
        pump158(30);
    }
    return pred();
}

} // namespace

int runSuite158Wave4SheetAndWindow(ApplicationWindow *mw)
{
    Q_UNUSED(mw);

    // ---- 158a (A-21 & B-68): Left side rail overlay/pin, MDI clamp, Command Window REPL, dirty title ----
    {
        AppWinGuard158 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        w->resize(1024, 720);
        w->show();
        pump158(50);

        // B-68: Unsaved title marker " *"
        w->savedProject();
        pump158();
        CHECK158(!w->windowTitle().endsWith(QStringLiteral(" *")),
                 "158a B-68: saved window title must not end with ' *'");
        w->modifiedProject();
        pump158();
        CHECK158(w->windowTitle().endsWith(QStringLiteral(" *")),
                 "158a B-68: dirty window title must end with ' *'");
        w->markProjectSaved();
        pump158();
        CHECK158(!w->windowTitle().endsWith(QStringLiteral(" *")),
                 "158a B-68: markProjectSaved must clear ' *' title marker");

        // A-21: Side rail naming & Command Window tooltip (Alt+3 preserved)
        auto *rail = w->findChild<OriginStyleSideRail *>(QStringLiteral("OriginLeftSideRail"));
        CHECK158(rail != nullptr, "158a A-21: OriginLeftSideRail missing");
        auto *consoleBtn = rail->findChild<QToolButton *>(QStringLiteral("OriginRailConsoleBtn"));
        auto *explorerBtn =
                rail->findChild<QToolButton *>(QStringLiteral("OriginRailProjectExplorerBtn"));
        CHECK158(consoleBtn && explorerBtn, "158a A-21: rail buttons missing");
        CHECK158(consoleBtn->toolTip().contains(QStringLiteral("Alt+3")),
                 "158a A-21: console rail button tooltip must keep Alt+3");
        CHECK158(consoleBtn->text().contains(QStringLiteral("Command Window"))
                         || consoleBtn->text().contains(QStringLiteral("コマンドウィンドウ")),
                 "158a A-21: console rail button must use unified Command Window name");

        // A-21: Overlay panel opens without pinning, auto-hides on Escape, pins when toggled
        QDockWidget *explorerDock = w->findChild<QDockWidget *>(QStringLiteral("explorerWindow"));
        CHECK158(explorerDock != nullptr, "158a A-21: explorerWindow dock missing");
        if (explorerDock->isVisible()) {
            explorerDock->hide();
            pump158();
        }
        explorerBtn->click();
        pump158(40);
        CHECK158(explorerDock->isVisible(), "158a A-21: clicking rail Explorer must open panel");
        CHECK158(!rail->isPanelPinned(OriginStyleSideRail::PanelExplorer),
                 "158a A-21: rail-opened panel must start unpinned (overlay)");
        auto *pinBtn = w->findChild<QToolButton *>(
                QStringLiteral("OriginPanelPin_explorerWindow"));
        CHECK158(pinBtn != nullptr, "158a A-21: title bar pin button missing");

        QKeyEvent escEv(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QCoreApplication::sendEvent(explorerDock, &escEv);
        pump158(40);
        CHECK158(!explorerDock->isVisible(),
                 "158a A-21: unpinned overlay panel must auto-hide on Escape");

        // Re-open and pin as permanent dock
        explorerBtn->click();
        pump158(40);
        CHECK158(explorerDock->isVisible(), "158a A-21: explorer panel did not re-open");
        pinBtn->click();
        pump158(40);
        CHECK158(rail->isPanelPinned(OriginStyleSideRail::PanelExplorer),
                 "158a A-21: clicking pin button must pin panel");
        CHECK158(!explorerDock->isFloating() && explorerDock->isVisible(),
                 "158a A-21: pinned panel must remain visible and docked");

        // A-21: MDI subwindow clamping so right-side close button is not pushed off-screen
        Table *clampTbl = w->newTable(QStringLiteral("ClampTest"), 4, 2);
        CHECK158(clampTbl != nullptr, "158a A-21: failed to create ClampTest table");
        QMdiArea *mdi = w->findChild<QMdiArea *>();
        QMdiSubWindow *sub = mdi ? mdi->activeSubWindow() : nullptr;
        CHECK158(mdi && sub && mdi->viewport(), "158a A-21: MDI subwindow missing");
        const int vpW = mdi->viewport()->width();
        sub->resize(500, 320);
        sub->move(vpW - 120, -25);
        pump158(40);
        // Trigger a resize to invoke viewport clamping
        w->resize(960, 680);
        pump158(60);
        const QRect vpRect = mdi->viewport()->rect();
        CHECK158(sub->geometry().right() <= vpRect.right() + 2 && sub->geometry().top() >= 0,
                 "158a A-21: MDI subwindow must clamp within viewport so close button stays reachable");

        // A-21: Command Window interactive Python REPL + Up/Down history
        consoleBtn->click();
        pump158(40);
        auto *cmdOut = w->findChild<QTextEdit *>(QStringLiteral("CommandWindowOutput"));
        auto *cmdInput = w->findChild<QLineEdit *>(QStringLiteral("CommandWindowInput"));
        auto *cmdRun = w->findChild<QToolButton *>(QStringLiteral("CommandWindowRunBtn"));
        auto *cmdDock = w->findChild<QDockWidget *>(QStringLiteral("consoleWindow"));
        CHECK158(cmdOut && cmdInput && cmdRun && cmdDock,
                 "158a A-21: Command Window interactive widgets missing");
        CHECK158(cmdDock->windowTitle().contains(QStringLiteral("Command Window"))
                         || cmdDock->windowTitle().contains(QStringLiteral("コマンドウィンドウ")),
                 "158a A-21: Command Window dock title mismatch");

        cmdInput->setText(QStringLiteral("w4_val = 21"));
        cmdRun->click();
        CHECK158(waitUntil158([&]() {
                     return cmdOut->toPlainText().contains(QStringLiteral("w4_val = 21"));
                 }),
                 "158a A-21: first Command Window line was not echoed");
        cmdInput->setText(QStringLiteral("w4_val * 2"));
        cmdRun->click();
        CHECK158(waitUntil158([&]() {
                     const QString txt = cmdOut->toPlainText();
                     return txt.contains(QStringLiteral("42"))
                             || txt.contains(QStringLiteral("[Error]"));
                 }, 8000),
                 "158a A-21: Command Window failed to evaluate or report output");
        if (!cmdOut->toPlainText().contains(QStringLiteral("[Error] Python interpreter not found"))) {
            CHECK158(cmdOut->toPlainText().contains(QStringLiteral("42")),
                     "158a A-21: persistent Python REPL evaluation failed to print 42");
        }

        // Up/Down history navigation
        QKeyEvent up1(QEvent::KeyPress, Qt::Key_Up, Qt::NoModifier);
        QCoreApplication::sendEvent(cmdInput, &up1);
        CHECK158(cmdInput->text() == QStringLiteral("w4_val * 2"),
                 "158a A-21: Up arrow history #1 mismatch");
        QKeyEvent up2(QEvent::KeyPress, Qt::Key_Up, Qt::NoModifier);
        QCoreApplication::sendEvent(cmdInput, &up2);
        CHECK158(cmdInput->text() == QStringLiteral("w4_val = 21"),
                 "158a A-21: Up arrow history #2 mismatch");
        QKeyEvent down1(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
        QCoreApplication::sendEvent(cmdInput, &down1);
        CHECK158(cmdInput->text() == QStringLiteral("w4_val * 2"),
                 "158a A-21: Down arrow history mismatch");
    }

    // ---- 158b (A-23, B-55, C-02): Numeric+Text mixed cell protection, "--" missing, no [] units ----
    {
        AppWinGuard158 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        pump158();

        Table *t = w->newTable(QStringLiteral("MixedTbl"), 4, 2);
        CHECK158(t && t->tableModel(), "158b: failed to create MixedTbl");
        t->setCell(0, 0, 10.0);
        t->setCell(1, 0, 20.0);
        t->setCell(3, 0, 40.0);
        TableModel *model = t->tableModel();

        // B-55: missing/invalid numeric cell displays "--" in OriginPro mode
        CHECK158(model->data(model->index(2, 0), Qt::DisplayRole).toString() == QStringLiteral("--"),
                 "158b B-55: Origin mode empty numeric cell must display '--'");

        // A-23: typing non-numeric text into numeric column with existing numbers preserves both
        CHECK158(model->setData(model->index(2, 0), QStringLiteral("sampleA"), Qt::EditRole),
                 "158b A-23: setData mixed text failed");
        CHECK158(t->column(0)->columnMode() == SciDAVis::ColumnMode::Numeric,
                 "158b A-23: column must remain Numeric (Text & Numeric)");
        CHECK158(!t->column(0)->isInvalid(0) && std::abs(t->cell(0, 0) - 10.0) < 1e-9,
                 "158b A-23: existing numeric row 0 corrupted");
        CHECK158(!t->column(0)->isInvalid(1) && std::abs(t->cell(1, 0) - 20.0) < 1e-9,
                 "158b A-23: existing numeric row 1 corrupted");
        CHECK158(t->column(0)->isInvalid(2),
                 "158b A-23: mixed text cell must remain marked invalid for numeric math");
        CHECK158(model->data(model->index(2, 0), Qt::DisplayRole).toString()
                         == QStringLiteral("sampleA")
                         && t->d_future_table->text(2, 0) == QStringLiteral("sampleA"),
                 "158b A-23: mixed text must be preserved in DisplayRole and future::Table::text()");

        // Undo / Redo mixed text
        t->d_future_table->undoStack()->undo();
        pump158();
        CHECK158(model->data(model->index(2, 0), Qt::DisplayRole).toString() == QStringLiteral("--"),
                 "158b A-23: undo must restore '--'");
        t->d_future_table->undoStack()->redo();
        pump158();
        CHECK158(model->data(model->index(2, 0), Qt::DisplayRole).toString()
                         == QStringLiteral("sampleA"),
                 "158b A-23: redo must restore 'sampleA'");

        // Type & "Text & Numeric" label in TableView combobox
        auto *typeBox = t->findChild<QComboBox *>(QStringLiteral("type_box"));
        CHECK158(typeBox && typeBox->count() > 0
                         && (typeBox->itemText(0) == QStringLiteral("Text & Numeric")
                             || typeBox->itemText(0) == QStringLiteral("テキスト & 数値")
                             || typeBox->itemText(0) == QStringLiteral("テキスト&数値")),
                 "158b A-23: type_box item 0 must say 'Text & Numeric'");

        // Empty column datetime text -> converts to Text and posts Date/Time hint on status bar
        CHECK158(model->setData(model->index(0, 1), QStringLiteral("2026-12-09 10:30:00"),
                                Qt::EditRole),
                 "158b A-23: datetime string on empty column failed");
        CHECK158(t->column(1)->columnMode() == SciDAVis::ColumnMode::Text
                         && t->text(0, 1) == QStringLiteral("2026-12-09 10:30:00"),
                 "158b A-23: empty column datetime string must be preserved in Text mode");
        const QString dtHint = w->statusBar() ? w->statusBar()->currentMessage() : QString();
        CHECK158(dtHint.contains(QStringLiteral("Date and time"))
                         || dtHint.contains(QStringLiteral("日時")),
                 "158b A-23: status bar must suggest Date and time type");

        // C-02: Units stored and opened in header editor without wrapping [...]
        t->column(0)->setUnits(QStringLiteral("m/s"));
        auto *hdr = t->findChild<TableDoubleHeaderView *>();
        CHECK158(hdr != nullptr, "158b C-02: TableDoubleHeaderView missing");
        // the middle of the second line below the column name: Units
        const QPoint clickPos(hdr->sectionViewportPosition(0) + 12,
                              hdr->topHeaderHeight() + 2 + hdr->subRowLineHeight() * 3 / 2);
        QMouseEvent dbl(QEvent::MouseButtonDblClick, clickPos, Qt::LeftButton, Qt::LeftButton,
                        Qt::NoModifier);
        // the editor only opens in an interactive session
        qApp->setProperty("torigraph_noninteractive", false);
        w->setHeadlessMode(false);
        QCoreApplication::sendEvent(hdr->viewport(), &dbl);
        pump158();
        QLineEdit *unitEd = hdr->findChild<QLineEdit *>();
        const QString shownUnits = unitEd ? unitEd->text() : QString();
        if (unitEd) {
            QKeyEvent ret(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            QCoreApplication::sendEvent(unitEd, &ret);
            pump158();
        }
        w->setHeadlessMode(true);
        qApp->setProperty("torigraph_noninteractive", true);
        CHECK158(shownUnits == QStringLiteral("m/s"),
                 "158b C-02: inline unit editor must show verbatim 'm/s' without brackets");
        CHECK158(t->column(0)->units() == QStringLiteral("m/s"),
                 "158b C-02: units must remain 'm/s'");

        // ToriGraph mode regression check: Suite 93h missing display still "-"
        w->setUiStyle(ApplicationWindow::UiStyle::ToriGraph, false);
        pump158();
        Table *tgTbl = w->newTable(QStringLiteral("TgTbl"), 3, 1);
        CHECK158(tgTbl && tgTbl->tableModel(), "158b: failed to create TgTbl");
        tgTbl->setCell(1, 0, 5.0);
        CHECK158(tgTbl->tableModel()->data(tgTbl->tableModel()->index(0, 0), Qt::DisplayRole)
                                 .toString()
                         == QStringLiteral("-"),
                 "158b: ToriGraph mode missing numeric cell must still display '-'");
    }

    // ---- 158c (A-24): Complete 6-item sheet tab menu for 1-sheet tables & 1-row tabs ----
    {
        AppWinGuard158 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        pump158();

        Table *t = w->newTable(QStringLiteral("SheetOne"), 4, 2);
        WorkbookManager *wm = WorkbookManager::instance(w);
        CHECK158(t && wm, "158c A-24: table or WorkbookManager missing");
        QMenu menu;
        wm->buildSheetMenu(&menu, t, true);
        QStringList labels;
        for (QAction *a : menu.actions()) {
            if (!a->isSeparator())
                labels << a->text().remove(QLatin1Char('&'));
        }
        auto hasAny = [&](const QString &en, const QString &ja) {
            for (const QString &l : labels) {
                if (l.contains(en) || l.contains(ja))
                    return true;
            }
            return false;
        };
        CHECK158(hasAny(QStringLiteral("Insert Sheet"), QStringLiteral("シートを挿入")),
                 "158c A-24: missing Insert Sheet");
        CHECK158(hasAny(QStringLiteral("Add Sheet"), QStringLiteral("シートを追加")),
                 "158c A-24: missing Add Sheet");
        CHECK158(hasAny(QStringLiteral("Delete Sheet"), QStringLiteral("シートを削除")),
                 "158c A-24: missing Delete Sheet");
        CHECK158(hasAny(QStringLiteral("Rename Sheet"), QStringLiteral("シート名の変更")),
                 "158c A-24: missing Rename Sheet");
        CHECK158(hasAny(QStringLiteral("Duplicate Sheet"), QStringLiteral("シートを複製")),
                 "158c A-24: missing Duplicate Sheet");
        CHECK158(hasAny(QStringLiteral("Properties"), QStringLiteral("プロパティ")),
                 "158c A-24: missing Properties");

        // Adding a sheet must convert to Workbook and hide standalone single-sheet bar (1 row only)
        QAction *addAct = nullptr;
        for (QAction *a : menu.actions()) {
            if (a->text().contains(QStringLiteral("Add")) || a->text().contains(QStringLiteral("追加"))) {
                addAct = a;
                break;
            }
        }
        CHECK158(addAct != nullptr, "158c A-24: Add action missing");
        addAct->trigger();
        pump158(40);
        const QString bookName = wm->bookOf(t);
        CHECK158(!bookName.isEmpty() && wm->sheets(bookName).size() == 2,
                 "158c A-24: Add Sheet from 1-sheet menu must create 2-sheet Workbook");
        QWidget *standaloneBar = t->findChild<QWidget *>(QStringLiteral("OriginWorksheetTabBar"));
        CHECK158(!standaloneBar || !standaloneBar->isVisible(),
                 "158c A-24: standalone tab bar must stay hidden in Workbook (1 row only)");
    }

    // ---- 158d (A-35 & A-36): Object alignment, Z-order, object format copy/paste & FormatPainter ----
    {
        AppWinGuard158 guard(new ApplicationWindow());
        ApplicationWindow *w = guard.app;
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        w->resize(900, 700);
        w->show();
        pump158(40);

        MultiLayer *ml = w->newGraph();
        CHECK158(ml && ml->activeGraph(), "158d: newGraph failed");
        Graph *g = ml->activeGraph();
        ml->resize(640, 480);
        ml->show();
        pump158(40);
        g->replot();
        pump158(20);

        ArrowMarker proto1;
        proto1.setColor(Qt::red);
        proto1.setWidthF(3.0);
        proto1.drawStartArrow(true);
        proto1.drawEndArrow(true);
        g->addArrow(&proto1);

        ArrowMarker proto2;
        proto2.setColor(Qt::blue);
        proto2.setWidthF(1.0);
        proto2.drawStartArrow(false);
        proto2.drawEndArrow(true);
        g->addArrow(&proto2);

        const auto arrowKeys = g->lineMarkerKeys();
        CHECK158(arrowKeys.size() == 2, "158d: arrow keys missing");
        const int keyA1 = arrowKeys.at(0);
        const int keyA2 = arrowKeys.at(1);
        ArrowMarker *a1 = g->arrow(keyA1);
        ArrowMarker *a2 = g->arrow(keyA2);
        CHECK158(a1 && a2, "158d: arrow instances missing");
        a1->setStartPoint(QPoint(20, 40));
        a1->setEndPoint(QPoint(80, 70));
        a2->setStartPoint(QPoint(120, 90));
        a2->setEndPoint(QPoint(220, 140));

        Legend *lbl = g->newLegend(QStringLiteral("ObjLabel"));
        CHECK158(lbl != nullptr, "158d: newLegend failed");
        lbl->setOrigin(QPoint(300, 180));
        g->replot();

        // Multi-select a1, a2, lbl via SelectionMoveResizer and test A-35 alignment
        auto *smr = new SelectionMoveResizer(a1);
        smr->add(a2);
        smr->add(lbl);
        pump158();

        w->alignObjectsLeft();
        pump158();
        CHECK158(a1->rect().left() == a2->rect().left() && a2->rect().left() == lbl->rect().left(),
                 "158d A-35: alignObjectsLeft failed");

        // Spread horizontally and test Distribute Horizontally
        a1->setStartPoint(QPoint(20, 40));
        a1->setEndPoint(QPoint(60, 70));   // width ~41
        a2->setStartPoint(QPoint(100, 90));
        a2->setEndPoint(QPoint(140, 120)); // width ~41
        lbl->setOrigin(QPoint(260, 180));
        smr->recalcBoundingRect();
        w->distributeObjectsHorizontally();
        pump158();
        const int gap1 = a2->rect().left() - a1->rect().right() - 1;
        const int gap2 = lbl->rect().left() - a2->rect().right() - 1;
        CHECK158(std::abs(gap1 - gap2) <= 2,
                 "158d A-35: distributeObjectsHorizontally did not equalize gaps");

        // Same Size between a1 and a2
        delete smr;
        smr = new SelectionMoveResizer(a1);
        smr->add(a2);
        a2->setEndPoint(QPoint(a2->startPoint().x() + 120, a2->startPoint().y() + 90));
        smr->recalcBoundingRect();
        w->makeObjectsSameSize();
        pump158();
        CHECK158(std::abs(a2->rect().width() - a1->rect().width()) <= 1
                         && std::abs(a2->rect().height() - a1->rect().height()) <= 1,
                 "158d A-35: makeObjectsSameSize failed");

        // Z-order Bring to Front / Send to Back
        delete smr;
        smr = new SelectionMoveResizer(a1);
        pump158();
        w->bringSelectedObjectToFront();
        pump158();
        CHECK158(a1->z() > a2->z() && a1->z() > lbl->z(),
                 "158d A-35: bringSelectedObjectToFront failed");
        w->sendSelectedObjectToBack();
        pump158();
        CHECK158(a1->z() < a2->z() && a1->z() < lbl->z(),
                 "158d A-35: sendSelectedObjectToBack failed");
        delete smr;

        // A-36: copyGraphFormat / pasteGraphFormat on ArrowAnnotation
        g->setCurrentSelection({ Graph::GraphSelection::ArrowAnnotation, keyA1, -1 });
        w->copyGraphFormat();
        g->setCurrentSelection({ Graph::GraphSelection::ArrowAnnotation, keyA2, -1 });
        w->pasteGraphFormat();
        CHECK158(a2->color() == Qt::red && std::abs(a2->widthF() - 3.0) < 1e-6
                         && a2->hasStartArrow() && a2->hasEndArrow(),
                 "158d A-36: object copy/paste format failed on ArrowAnnotation");

        // A-36: FormatPainter on ImageAnnotation
        QTemporaryDir tmpDir;
        CHECK158(tmpDir.isValid(), "158d: QTemporaryDir invalid");
        const QString imgPath = tmpDir.filePath(QStringLiteral("swatch.png"));
        QImage swatch(40, 30, QImage::Format_ARGB32);
        swatch.fill(Qt::green);
        CHECK158(swatch.save(imgPath), "158d: failed to save test png");

        ImageMarker *im1 = g->addImage(imgPath);
        ImageMarker *im2 = g->addImage(imgPath);
        CHECK158(im1 && im2, "158d: addImage failed");
        im1->setSize(QSize(44, 33));
        im2->setSize(QSize(110, 80));
        int keyIm1 = -1, keyIm2 = -1;
        for (int k : g->imageMarkerKeys()) {
            if (g->imageMarker(k) == im1)
                keyIm1 = k;
            else if (g->imageMarker(k) == im2)
                keyIm2 = k;
        }
        CHECK158(keyIm1 >= 0 && keyIm2 >= 0, "158d: image keys missing");
        FormatPainter *fp = FormatPainter::instance();
        CHECK158(fp && fp->pickUp(g, { Graph::GraphSelection::ImageAnnotation, keyIm1, -1 }),
                 "158d A-36: FormatPainter pickUp failed for ImageAnnotation");
        CHECK158(fp->applyTo(g, { Graph::GraphSelection::ImageAnnotation, keyIm2, -1 }),
                 "158d A-36: FormatPainter applyTo failed for ImageAnnotation");
        CHECK158(im2->size() == QSize(44, 33),
                 "158d A-36: FormatPainter did not copy ImageAnnotation size");

        // Whole-graph copy/paste fallback check (must not break Suite 26/48)
        g->setCurrentSelection({ Graph::GraphSelection::None, -1, -1 });
        ml->setPageBackgroundColor(QColor(0xEE, 0xF5, 0xFF));
        w->copyGraphFormat();
        MultiLayer *ml2 = w->newGraph();
        CHECK158(ml2 != nullptr, "158d: second graph failed");
        w->pasteGraphFormat();
        CHECK158(ml2->pageBackgroundColor() == QColor(0xEE, 0xF5, 0xFF),
                 "158d A-36: whole-graph copy/paste fallback broke");
    }

    std::cout << "Suite 158 PASSED" << std::endl;
    return 0;
}
