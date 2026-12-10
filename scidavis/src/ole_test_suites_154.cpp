#include "ole_test_common.h"

#include "ArrowMarker.h"
#include "CanvasPicker.h"
#include "Graph3D.h"
#include "GraphInspectorDock.h"
#include "GuiEventRecorder.h"
#include "I18nJapanese.h"
#include "Legend.h"
#include "Matrix.h"
#include "Note.h"
#include "OriginStyleUiManager.h"
#include "PlotDialog.h"
#include "PythonAutomationServer.h"
#include "SelectionMoveResizer.h"
#include "Table.h"

#include <QAbstractButton>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>
#include <QToolBar>
#include <QToolButton>
#include <QUndoStack>

#include <cmath>
#include <iostream>

// =============================================================================
// Suite 154: Wave 3 OriginPro GUI fixes (menus, toolbars, dialogs, multi-select,
//            analysis cancel cleanup, window geometry/cascade/naming/menu,
//            PlotDialog modal/cancel, GuiEventRecorder WF-01 & B-58, ui_lint)
// =============================================================================

namespace {

int g154Failures = 0;

#define CHECK154(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 154" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g154Failures;                                                                        \
        }                                                                                          \
    } while (0)

void pump154(int ms = 30)
{
    QCoreApplication::processEvents(QEventLoop::AllEvents, ms);
}

struct NonInteractiveGuard154
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractiveGuard154()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractiveGuard154()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppWinGuard154
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard154(ApplicationWindow *ptr, bool runApplySettings = true) : w(ptr)
    {
        if (w) {
            w->setHeadlessMode(true);
            if (runApplySettings)
                w->applyUserSettings();
            w->confirmCloseTable = false;
            w->confirmCloseMatrix = false;
            w->confirmClosePlot2D = false;
            w->confirmClosePlot3D = false;
            w->confirmCloseFolder = false;
            w->confirmCloseNotes = false;
            w->resize(1280, 860);
            w->show();
            pump154(40);
        }
    }
    ~AppWinGuard154()
    {
        if (w) {
            w->savedProject();
            w->setOleEmbeddedMode(true);
            delete w;
        }
        pump154(30);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    ApplicationWindow *operator->() const { return w; }
    operator ApplicationWindow *() const { return w; }
};

int countMultiLayers154(ApplicationWindow *w)
{
    int n = 0;
    for (MyWidget *mw : w->windowsList()) {
        if (qobject_cast<MultiLayer *>(mw))
            ++n;
    }
    return n;
}

} // namespace

int runSuite154OriginGuiFixesWave3(ApplicationWindow * /*mw*/)
{
    g154Failures = 0;
    NonInteractiveGuard154 niGuard;

    // -------------------------------------------------------------------------
    // 154a (S-09 remaining): empty sheet guard, human-readable error, cancel discards temp graph
    // -------------------------------------------------------------------------
    {
        AppWinGuard154 w(new ApplicationWindow());
        w->switchToEnglish();
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        pump154();
        Table *emptyTbl = w->newTable(QStringLiteral("Empty154"), 10, 2);
        w->activateSubWindow(emptyTbl);
        pump154();

        w->analysis(QStringLiteral("fitLinear"));
        pump154();
        CHECK154(countMultiLayers154(w) == 0,
                 "a: S-09 empty table analysis must not leave an empty MultiLayer");

        // Verify non-empty worksheet + cancelling analysis dialog discards temp graph
        Table *tbl = w->newTable(QStringLiteral("Data154"), 10, 2);
        for (int r = 0; r < 10; ++r) {
            tbl->setCell(r, 0, double(r + 1));
            tbl->setCell(r, 1, 2.0 * double(r + 1) + 1.0);
        }
        w->activateSubWindow(tbl);
        tbl->setCellsSelected(0, 1, 9, 1);
        pump154();

        // Schedule closing whichever modal/modeless analysis QDialog opens
        QTimer::singleShot(40, w, []() {
            for (QWidget *tlw : QApplication::topLevelWidgets()) {
                if (QDialog *dlg = qobject_cast<QDialog *>(tlw)) {
                    if (dlg->isVisible())
                        dlg->reject();
                }
            }
        });
        // Temporarily allow dialog creation via non-interactive override if needed
        qApp->setProperty("torigraph_noninteractive", false);
        w->showFitPolynomDialog();
        pump154(80);
        qApp->setProperty("torigraph_noninteractive", true);
        CHECK154(countMultiLayers154(w) == 0,
                 "a: S-09 cancelling analysis dialog from table must discard temp MultiLayer");
    }

    // -------------------------------------------------------------------------
    // 154b (A-38, B-108, B-104, C-91): maximize geometry preservation, cascade wrapping,
    //       smallest-free unique window number, and windows menu filtering/activation
    // -------------------------------------------------------------------------
    {
        AppWinGuard154 w(new ApplicationWindow());
        w->switchToEnglish();
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        pump154();
        pump154();

        // B-104: smallest unused number after deletion
        Table *t1 = w->newTable(QStringLiteral("B104Item1"), 5, 2);
        Table *t2 = w->newTable(QStringLiteral("B104Item2"), 5, 2);
        Table *t3 = w->newTable(QStringLiteral("B104Item3"), 5, 2);
        Q_UNUSED(t1);
        Q_UNUSED(t3);
        w->closeWindow(t2);
        pump154();
        const QString nextName = w->generateUniqueName(QStringLiteral("B104Item"));
        CHECK154(nextName == QLatin1String("B104Item2"),
                 "b: B-104 expected B104Item2 after closing #2, got '"
                         << nextName.toStdString() << "'");

        // B-108: 7th..10th newly cascaded windows wrap rather than piling at same point
        QList<QPoint> positions;
        for (int i = 0; i < 10; ++i) {
            Table *tw = w->newTable(w->generateUniqueName(QStringLiteral("CasTbl")), 4, 2);
            pump154(10);
            if (tw)
                positions.append(tw->pos());
        }
        QSet<QString> tailPos;
        for (int i = 6; i < positions.size(); ++i)
            tailPos.insert(QStringLiteral("%1,%2").arg(positions[i].x()).arg(positions[i].y()));
        CHECK154(tailPos.size() >= 3,
                 "b: B-108 expected 7th..10th cascaded windows to spread across >=3 positions, got "
                         << tailPos.size());

        // C-91: use a fresh window (<10 subwindows) so Windows menu lists window items directly
        {
            AppWinGuard154 wc91(new ApplicationWindow());
            wc91->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
            Table *visA = wc91->newTable(QStringLiteral("WinVisA"), 4, 2);
            Table *visB = wc91->newTable(QStringLiteral("WinVisB"), 4, 2);
            Table *auxHidden = wc91->newTable(QStringLiteral("GadgetFit_HiddenAux"), 4, 2);
            wc91->hideWindow(auxHidden);
            wc91->activateSubWindow(visB);
            pump154();

            QMenu *winMenu = wc91->findChild<QMenu *>(QStringLiteral("OriginMenu_Window"));
            CHECK154(winMenu != nullptr, "b: C-91 OriginMenu_Window missing");
            QAction *actVisA = nullptr;
            bool sawHiddenAux = false;
            if (winMenu) {
                emit winMenu->aboutToShow();
                pump154();
                for (QAction *a : winMenu->actions()) {
                    if (!a)
                        continue;
                    if (a->text() == QLatin1String("GadgetFit_HiddenAux"))
                        sawHiddenAux = true;
                    if (a->text() == QLatin1String("WinVisA"))
                        actVisA = a;
                }
            }
            CHECK154(!sawHiddenAux,
                     "b: C-91 hidden GadgetFit_ auxiliary table appeared in Windows menu");
            CHECK154(actVisA != nullptr, "b: C-91 WinVisA missing from Windows menu");
            if (actVisA) {
                actVisA->trigger();
                pump154();
                CHECK154(wc91->activeWindow() == visA,
                         "b: C-91 triggering Windows menu action did not activate WinVisA");
            }

            // A-38: normal geometry preserved across maximize + save + reopen
            visA->showNormal();
            visA->setGeometry(40, 50, 520, 380);
            pump154();
            wc91->maximizeWindow(visA);
            pump154();
            CHECK154(visA->isMaximized(), "b: A-38 visA should be maximized");
            const QString geoInfo = wc91->windowGeometryInfo(visA);
            CHECK154(geoInfo.contains(QStringLiteral("maximized"))
                             && geoInfo.contains(QStringLiteral("520\t380")),
                     "b: A-38 serialized maximized geometry lost normal size 520x380: "
                             << geoInfo.toStdString());

            QTemporaryDir tmpDir;
            CHECK154(tmpDir.isValid(), "b: temp dir invalid");
            const QString prjPath = QDir(tmpDir.path()).filePath(QStringLiteral("wave3_a38.sciprj"));
            wc91->saveFolder(wc91->projectFolder(), prjPath);
            wc91->savedProject();

            AppWinGuard154 w2(wc91->openProject(prjPath), false);
            CHECK154(w2 != nullptr, "b: A-38 failed to reopen saved project");
            if (w2) {
                if (!w2->isOriginProUiStyle())
                    w2->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
                w2->changeFolder(w2->projectFolder(), true);
                pump154(50);
                MyWidget *reopened = w2->window(QStringLiteral("WinVisA"));
                CHECK154(reopened != nullptr && reopened->isMaximized(),
                         "b: A-38 reopened WinVisA should remain maximized");
                if (reopened) {
                    reopened->showNormal();
                    pump154(40);
                    CHECK154(reopened->width() >= 480 && reopened->width() <= 560
                                     && reopened->height() >= 340 && reopened->height() <= 420,
                             "b: A-38 un-maximizing reopened window did not keep ~520x380 normal size ("
                                     << reopened->width() << "x" << reopened->height() << ")");
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 154c (A-18 remaining & B-105): editable sym-size/line-width combos show exact 9,
    //       auto-layout button tooltip matches Automatic Layout
    // -------------------------------------------------------------------------
    {
        AppWinGuard154 w(new ApplicationWindow());
        w->switchToEnglish();
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        pump154();
        Table *t = w->newTable(QStringLiteral("Fmt154"), 6, 2);
        for (int r = 0; r < 6; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, double((r + 1) * (r + 1)));
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList() << QStringLiteral("Fmt154_2"),
                                           Graph::LineSymbols);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK154(g != nullptr, "c: failed to create LineSymbols plot");
        if (g && g->curve(0)) {
            if (auto *pc = dynamic_cast<PlotCurve *>(g->curve(0))) {
                QwtSymbol sym = pc->symbol();
                sym.setSize(QSize(9, 9));
                pc->setSymbol(sym);
                QPen p = pc->pen();
                p.setWidthF(2.5);
                pc->setPen(p);
                g->replot();
            }
        }
        w->activateSubWindow(ml);
        if (g)
            g->setCurrentSelection({ Graph::GraphSelection::Curve, 0, -1 });
        pump154(50);

        QComboBox *symCb =
                w->findChild<QComboBox *>(QStringLiteral("OriginTbFmt_SymbolSizeCombo"));
        QComboBox *lwCb = w->findChild<QComboBox *>(QStringLiteral("OriginTbFmt_LineWidthCombo"));
        CHECK154(symCb && symCb->isEditable(), "c: A-18 SymSizeCombo must be editable");
        CHECK154(lwCb && lwCb->isEditable(), "c: A-18 LineWidthCombo must be editable");
        if (symCb) {
            CHECK154(symCb->currentText() == QLatin1String("9"),
                     "c: A-18 expected exact symbol size '9', got '"
                             << symCb->currentText().toStdString() << "'");
        }
        if (lwCb) {
            CHECK154(lwCb->currentText() == QLatin1String("2.5"),
                     "c: A-18 expected exact line width '2.5', got '"
                             << lwCb->currentText().toStdString() << "'");
        }

        QToolButton *autoBtn =
                w->findChild<QToolButton *>(QStringLiteral("OriginTbGraph_AutoLayoutBtn"));
        CHECK154(autoBtn != nullptr, "c: B-105 OriginTbGraph_AutoLayoutBtn missing");
        if (autoBtn) {
            CHECK154(!autoBtn->toolTip().contains(QLatin1String("Arrange"))
                             && !autoBtn->toolTip().contains(QString::fromUtf8("レイヤ管理")),
                     "c: B-105 AutoLayoutBtn tooltip still says Arrange Layers / レイヤ管理: '"
                             << autoBtn->toolTip().toStdString() << "'");
        }
    }

    // -------------------------------------------------------------------------
    // 154d (A-28 remaining): Origin PlotDialog is ApplicationModal, centered, and Cancel
    //       neither changes MultiLayer size nor leaves cancelled Redo step
    // -------------------------------------------------------------------------
    {
        AppWinGuard154 w(new ApplicationWindow());
        w->switchToEnglish();
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        pump154();
        Table *t = w->newTable(QStringLiteral("Pd154"), 6, 2);
        for (int r = 0; r < 6; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, double(r + 2));
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList() << QStringLiteral("Pd154_2"),
                                           Graph::LineSymbols);
        CHECK154(ml != nullptr, "d: failed to create MultiLayer");
        if (ml) {
            ml->resize(520, 400);
            pump154();
            const QSize beforeSize = ml->size();
            QUndoStack *st = ml->undoStack();
            if (st)
                st->clear();

            PlotDialog *pd = new PlotDialog(true, w);
            pd->setAttribute(Qt::WA_DeleteOnClose);
            pd->setMultiLayer(ml);
            pd->showAll(true);
            pd->show();
            pump154(60);

            CHECK154(pd->windowModality() == Qt::ApplicationModal,
                     "d: A-28 Origin PlotDialog must be ApplicationModal");
            CHECK154(w->frameGeometry().contains(pd->frameGeometry().center()),
                     "d: A-28 Origin PlotDialog center must lie inside ApplicationWindow");

            // Simulate dialog live edit + resize, then Cancel
            QWidget *symPage = pd->findChild<QWidget *>(QStringLiteral("PlotDialogSymbolPage"));
            if (symPage) {
                for (QSpinBox *sb : symPage->findChildren<QSpinBox *>()) {
                    if (sb->maximum() >= 50 && sb->suffix().isEmpty()) {
                        sb->setValue(11);
                        break;
                    }
                }
            }
            ml->resize(beforeSize.width() + 80, beforeSize.height() + 40);
            pump154(50);
            pd->reject();
            pump154(50);

            CHECK154(ml->size() == beforeSize,
                     "d: A-28 PlotDialog Cancel must restore original MultiLayer size");
            CHECK154(!st || !st->canRedo(),
                     "d: A-28 PlotDialog Cancel must not leave cancelled Redo steps");
        }
    }

    // -------------------------------------------------------------------------
    // 154e (A-34 remaining): Ctrl+click toggle, arrow-first multi-select, marquee rubber-band
    // -------------------------------------------------------------------------
    {
        AppWinGuard154 w(new ApplicationWindow());
        w->switchToEnglish();
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        pump154();
        Table *t = w->newTable(QStringLiteral("Sel154"), 6, 2);
            for (int r = 0; r < 6; ++r) {
                t->setCell(r, 0, double(r + 1));
                t->setCell(r, 1, 1.0);
            }
        MultiLayer *ml = w->multilayerPlot(t, QStringList() << QStringLiteral("Sel154_2"),
                                           Graph::Scatter);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK154(g != nullptr, "e: Graph missing");
        if (g) {
            ml->resize(640, 480);
            g->resize(560, 400);
            pump154();

            Legend *leg1 = g->newLegend(QStringLiteral("MarkerOne"));
            leg1->setOrigin(QPoint(55, 50));
            const int leg1Key = g->textMarkerKeys().isEmpty() ? -1 : g->textMarkerKeys().last();
            Legend *leg2 = g->newLegend(QStringLiteral("MarkerTwo"));
            leg2->setOrigin(QPoint(160, 50));
            const int leg2Key = g->textMarkerKeys().isEmpty() ? -1 : g->textMarkerKeys().last();
            ArrowMarker mrk;
            mrk.attach(g->plotWidget());
            mrk.setStartPoint(QPoint(80, 220));
            mrk.setEndPoint(QPoint(180, 220));
            mrk.drawEndArrow(true);
            g->addArrow(&mrk);
            mrk.detach();
            g->replot();
            pump154();

            QWidget *canvas = g->plotWidget()->canvas();
            const QPoint pArr(130, 220);
            const QPoint pLeg1 = leg1->rect().center();
            const QPoint pLeg2 = leg2->rect().center();

            auto sendPress = [&](QWidget *target, const QPoint &pt, Qt::KeyboardModifiers mods) {
                QMouseEvent ev(QEvent::MouseButtonPress, pt, target->mapToGlobal(pt),
                               Qt::LeftButton, Qt::LeftButton, mods);
                QApplication::sendEvent(target, &ev);
                pump154(15);
            };
            auto sendMove = [&](QWidget *target, const QPoint &pt, Qt::MouseButtons btns) {
                QMouseEvent ev(QEvent::MouseMove, pt, target->mapToGlobal(pt), Qt::NoButton, btns,
                               Qt::NoModifier);
                QApplication::sendEvent(target, &ev);
                pump154(10);
            };
            auto sendRelease = [&](QWidget *target, const QPoint &pt, Qt::KeyboardModifiers mods) {
                QMouseEvent ev(QEvent::MouseButtonRelease, pt, target->mapToGlobal(pt),
                               Qt::LeftButton, Qt::NoButton, mods);
                QApplication::sendEvent(target, &ev);
                pump154(15);
            };

            // 1) Click arrow first, then Ctrl+click leg1 -> multi-selection of 2 markers
            sendPress(canvas, pArr, Qt::NoModifier);
            sendRelease(canvas, pArr, Qt::NoModifier);
            sendPress(canvas, pLeg1, Qt::ControlModifier);
            sendRelease(canvas, pLeg1, Qt::ControlModifier);
            CHECK154(g->selectedMarkerKeys().size() >= 2,
                     "e: A-34 arrow-first + Ctrl+click leg1 should select >=2 markers, got "
                             << g->selectedMarkerKeys().size());

            // Ctrl+click leg1 again toggles it off
            if (auto *sel = g->findChild<SelectionMoveResizer *>()) {
                const QPoint pLeg1InSel = sel->mapFrom(canvas, pLeg1);
                sendPress(sel, pLeg1InSel, Qt::ControlModifier);
                sendRelease(sel, pLeg1InSel, Qt::ControlModifier);
            } else {
                sendPress(canvas, pLeg1, Qt::ControlModifier);
                sendRelease(canvas, pLeg1, Qt::ControlModifier);
            }
            CHECK154(g->selectedMarkerKeys().size() == 1,
                     "e: A-34 Ctrl+click toggle off should leave 1 selected marker, got "
                             << g->selectedMarkerKeys().size());

            // Deselect by clicking blank space
            const QPoint blankPt(canvas->width() - 25, canvas->height() - 25);
            sendPress(canvas, blankPt, Qt::NoModifier);
            sendRelease(canvas, blankPt, Qt::NoModifier);
            pump154();

            // 2) Blank-space rubber-band marquee enclosing leg1, leg2 & arrow
            const QPoint dragStart(8, 8);
            const QPoint dragEnd(
                    qMax(qMax(leg1->rect().right(), leg2->rect().right()), pArr.x()) + 25,
                    qMax(qMax(leg1->rect().bottom(), leg2->rect().bottom()), pArr.y()) + 25);
            sendPress(canvas, dragStart, Qt::NoModifier);
            sendMove(canvas, (dragStart + dragEnd) / 2, Qt::LeftButton);
            sendMove(canvas, dragEnd, Qt::LeftButton);
            sendRelease(canvas, dragEnd, Qt::NoModifier);
            CHECK154(g->selectedMarkerKeys().size() >= 3,
                     "e: A-34 pointer marquee drag should select >=3 enclosed markers, got "
                             << g->selectedMarkerKeys().size());
            if (GraphInspectorDock *dock = w->graphInspectorDock()) {
                dock->setTargetMultiLayer(ml, true);
                QTreeWidget *omTree =
                        dock->findChild<QTreeWidget *>(QStringLiteral("GraphObjectManagerTree"));
                auto countAnnItems = [omTree]() -> int {
                    if (!omTree)
                        return -1;
                    return omTree->findItems(QStringLiteral("Annotations ("),
                                             Qt::MatchStartsWith | Qt::MatchRecursive)
                            .size();
                };
                CHECK154(countAnnItems() == 1,
                         "e: A-34 GraphObjectManagerTree should show Annotations group before Delete");
                // Focus QwtPlotCanvas (not SelectionMoveResizer) and press Delete
                int spySel = 0;
                const QMetaObject::Connection spyConn = QObject::connect(
                        ml, &MultiLayer::selectionChanged, ml,
                        [&spySel](MultiLayer *, Graph *, const Graph::GraphSelection &) {
                            ++spySel;
                        });
                canvas->setFocus();
                QKeyEvent delPress(QEvent::KeyPress, Qt::Key_Delete, Qt::NoModifier);
                QKeyEvent delRel(QEvent::KeyRelease, Qt::Key_Delete, Qt::NoModifier);
                QCoreApplication::sendEvent(canvas, &delPress);
                QCoreApplication::sendEvent(canvas, &delRel);
                QCoreApplication::processEvents();
                QObject::disconnect(spyConn);
                CHECK154(g->lineMarkerKeys().isEmpty() && !g->textMarkerKeys().contains(leg1Key)
                                 && !g->textMarkerKeys().contains(leg2Key)
                                 && g->selectedMarkerKeys().isEmpty() && spySel >= 1,
                         "e: A-34 canvas-focused Delete should delete all marquee-selected markers "
                         "(lines="
                                 << g->lineMarkerKeys().size()
                                 << ", texts=" << g->textMarkerKeys().size()
                                 << ", sel=" << g->selectedMarkerKeys().size()
                                 << ", spySel=" << spySel << ")");
                CHECK154(countAnnItems() == 0,
                         "e: A-34 GraphObjectManagerTree must remove Annotations group synchronously after Delete (count="
                                 << countAnnItems() << ")");
            }
            Q_UNUSED(pLeg2);
        }
    }

    // -------------------------------------------------------------------------
    // 154f (A-12, A-13, A-42, B-95, C-88): recursive ui_lint in EN & JA across
    //       window kinds, empty Window menu enabled, 3D Copy enabled, Pie/Pareto/7 plots
    // -------------------------------------------------------------------------
    {
        AppWinGuard154 w(new ApplicationWindow());
        w->switchToEnglish();
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        pump154();
        PythonAutomationServer *srv = w->pythonAutomationServer();
        CHECK154(srv != nullptr, "f: PythonAutomationServer null");

        auto checkUiLintClean = [&](const char *tag) {
            if (!srv)
                return;
            QJsonObject req;
            req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
            req[QStringLiteral("id")] = 15401;
            req[QStringLiteral("method")] = QStringLiteral("gui.ui_lint");
            req[QStringLiteral("params")] = QJsonObject {};
            const QJsonObject resp = srv->handleRpcRequest(req);
            const QJsonObject res = resp.value(QStringLiteral("result")).toObject();
            const QJsonArray probs = res.value(QStringLiteral("problems")).toArray();
            if (!probs.isEmpty()) {
                for (const QJsonValue &v : probs) {
                    std::cerr << "[ui_lint " << tag << "] "
                              << v.toObject().value("kind").toString().toStdString() << ": "
                              << v.toObject().value("message").toString().toStdString()
                              << std::endl;
                }
            }
            CHECK154(res.value(QStringLiteral("ok")).toBool(false) && probs.isEmpty(),
                     "f: gui.ui_lint (" << tag << ") reported " << probs.size() << " problem(s)");
        };

        // Empty workspace -> Window menu still enabled
        QMenu *winMenu = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Window"));
        CHECK154(winMenu != nullptr && winMenu->isEnabled(),
                 "f: A-13 OriginMenu_Window must remain enabled when workspace is empty");
        checkUiLintClean("EN-Empty");

        // Top menu mnemonics in EN
        QMenu *statMenu = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Statistics"));
        QMenu *toolsMenu = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Tools"));
        QMenu *fmtMenu = w->findChild<QMenu *>(QStringLiteral("OriginMenu_Format"));
        CHECK154(statMenu && statMenu->title().contains(QLatin1String("&S")),
                 "f: A-13 OriginMenu_Statistics EN mnemonic must be &S");
        CHECK154(toolsMenu && toolsMenu->title().contains(QLatin1String("&T")),
                 "f: A-13 OriginMenu_Tools EN mnemonic must be &T");
        CHECK154(fmtMenu && fmtMenu->title().contains(QLatin1String("&O"), Qt::CaseInsensitive),
                 "f: A-13 OriginMenu_Format EN mnemonic must be &O: "
                         << (fmtMenu ? fmtMenu->title().toStdString() : ""));

        // A-42: Pie & Pareto visible, 7 new actions exist
        const QStringList advHidden = ApplicationWindow::advancedDomainActionNames();
        CHECK154(!advHidden.contains(QLatin1String("actionPlotPie"))
                         && !advHidden.contains(QLatin1String("actionPlotPareto")),
                 "f: A-42 Pie and Pareto must not be hidden in OriginPro mode");
        for (const char *actName :
             { "actionPlotStackedBars100", "actionPlotStackedHorizontalBars",
               "actionPlotStackedHorizontalBars100", "actionPlotStackedArea",
               "actionPlotBubble", "actionPlotScatterMatrix", "actionPlotGroupedBox" }) {
            CHECK154(w->findChild<QAction *>(QLatin1String(actName)) != nullptr,
                     "f: A-42 missing action " << actName);
        }

        // Table + Graph2D + Matrix + Graph3D in EN & JA
        Table *tbl = w->newTable(QStringLiteral("LintTbl154"), 6, 3);
        for (int r = 0; r < 6; ++r) {
            tbl->setCell(r, 0, double(r + 1));
            tbl->setCell(r, 1, double(r * 2));
            tbl->setCell(r, 2, double(r * 3));
        }
        w->activateSubWindow(tbl);
        pump154();
        checkUiLintClean("EN-Table");

        MultiLayer *ml = w->multilayerPlot(tbl, QStringList() << QStringLiteral("LintTbl154_2"),
                                           Graph::LineSymbols);
        w->activateSubWindow(ml);
        pump154();
        checkUiLintClean("EN-Graph2D");

        Matrix *mat = w->newMatrix(QStringLiteral("LintMat154"), 5, 5);
        w->initMatrix(mat);
        w->activateSubWindow(mat);
        pump154();
        checkUiLintClean("EN-Matrix");

        Graph3D *g3 = w->newPlot3D();
        if (g3) {
            w->activateSubWindow(g3);
            pump154();
            QAction *aCopyImg = w->findChild<QAction *>(QStringLiteral("actionCopyPageImage"));
            QAction *aCopyOle = w->findChild<QAction *>(QStringLiteral("actionCopyGraphOle"));
            CHECK154(aCopyImg && aCopyImg->isEnabled(),
                     "f: B-95 actionCopyPageImage must be enabled for active Graph3D");
            CHECK154(aCopyOle && aCopyOle->isEnabled(),
                     "f: B-95 actionCopyGraphOle must be enabled for active Graph3D");
            checkUiLintClean("EN-Graph3D");
        }

        // Switch to Japanese and re-run recursive ui_lint across window kinds
        w->switchToJapanese();
        pump154(50);
        CHECK154(statMenu && statMenu->title().contains(QLatin1String("(&S)")),
                 "f: A-13 OriginMenu_Statistics JA mnemonic must be (&S): "
                         << (statMenu ? statMenu->title().toStdString() : ""));
        CHECK154(toolsMenu && toolsMenu->title().contains(QLatin1String("(&T)")),
                 "f: A-13 OriginMenu_Tools JA mnemonic must be (&T): "
                         << (toolsMenu ? toolsMenu->title().toStdString() : ""));
        CHECK154(fmtMenu && fmtMenu->title().contains(QLatin1String("(&O)")),
                 "f: A-13 OriginMenu_Format JA mnemonic must be (&O): "
                         << (fmtMenu ? fmtMenu->title().toStdString() : ""));

        w->activateSubWindow(tbl);
        pump154();
        checkUiLintClean("JA-Table");
        w->activateSubWindow(ml);
        pump154();
        checkUiLintClean("JA-Graph2D");
        w->activateSubWindow(mat);
        pump154();
        checkUiLintClean("JA-Matrix");
        if (g3) {
            w->activateSubWindow(g3);
            pump154();
            checkUiLintClean("JA-Graph3D");
        }

        // Round-trip to ToriGraph mode and verify 0 mnemonic duplicates in JA & EN
        w->setUiStyle(ApplicationWindow::UiStyle::ToriGraph, false);
        pump154();
        w->activateSubWindow(tbl);
        pump154();
        checkUiLintClean("JA-ToriGraph-Table");
        w->activateSubWindow(ml);
        pump154();
        checkUiLintClean("JA-ToriGraph-Graph2D");
        w->activateSubWindow(mat);
        pump154();
        checkUiLintClean("JA-ToriGraph-Matrix");
        if (g3) {
            w->activateSubWindow(g3);
            pump154();
            checkUiLintClean("JA-ToriGraph-Graph3D");
        }
        w->switchToEnglish();
        pump154(50);
        w->activateSubWindow(tbl);
        pump154();
        checkUiLintClean("EN-ToriGraph-Table");
        w->activateSubWindow(ml);
        pump154();
        checkUiLintClean("EN-ToriGraph-Graph2D");
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        pump154();

        // C-88: PE popup menu cleanup does not leak child QMenu after exec/deleteLater
        QMenu *peMenu = w->showWindowPopupMenuImpl(nullptr);
        CHECK154(peMenu != nullptr, "f: C-88 showWindowPopupMenuImpl returned null");
        if (peMenu) {
            QPointer<QMenu> guardMenu(peMenu);
            peMenu->deleteLater();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            pump154();
            CHECK154(guardMenu.isNull(), "f: C-88 popup QMenu was not deleted via deleteLater");
        }
    }

    // -------------------------------------------------------------------------
    // 154g (WF-01 & B-58): ReplayRunner handles closed ApplicationWindow cleanly,
    //       and legacy 3-button QMessageBox closes via escapeButton (not index 0 Yes)
    // -------------------------------------------------------------------------
    {
        AppWinGuard154 w(new ApplicationWindow());
        w->resize(800, 600);
        w->show();
        pump154();

        // B-58: 3-button QMessageBox opened inside exec() during replay closes via Cancel
        QPushButton *triggerBtn = new QPushButton(QStringLiteral("OpenB58Msg"), w);
        triggerBtn->setObjectName(QStringLiteral("BtnTriggerB58"));
        triggerBtn->move(300, 300);
        triggerBtn->resize(140, 40);
        triggerBtn->show();
        triggerBtn->raise();
        pump154();

        QPointer<QMessageBox> box;
        QPushButton *bYes = nullptr;
        QObject::connect(triggerBtn, &QPushButton::clicked, w, [&]() {
            box = new QMessageBox(QMessageBox::Information, QStringLiteral("B58"),
                                  QStringLiteral("Legacy 3-btn prompt"),
                                  QMessageBox::NoButton, w);
            bYes = box->addButton(QStringLiteral("&Yes"), QMessageBox::YesRole);
            box->addButton(QStringLiteral("&No"), QMessageBox::NoRole);
            QPushButton *bCancel = box->addButton(QStringLiteral("&Cancel"), QMessageBox::RejectRole);
            box->setEscapeButton(bCancel);
            box->setDefaultButton(bYes);
            box->exec();
        });

        QJsonArray evs;
        QJsonObject clickEv;
        clickEv[QStringLiteral("t")] = 0;
        clickEv[QStringLiteral("type")] = QStringLiteral("press");
        clickEv[QStringLiteral("button")] = QStringLiteral("left");
        clickEv[QStringLiteral("buttons")] = QJsonArray { QStringLiteral("left") };
        clickEv[QStringLiteral("mods")] = QJsonArray {};
        QJsonObject anchor;
        anchor[QStringLiteral("kind")] = QStringLiteral("main");
        QJsonArray path;
        QJsonObject step;
        step[QStringLiteral("class")] = QStringLiteral("QPushButton");
        step[QStringLiteral("name")] = QStringLiteral("BtnTriggerB58");
        step[QStringLiteral("index")] = 0;
        path.append(step);
        QJsonObject tgt;
        tgt[QStringLiteral("anchor")] = anchor;
        tgt[QStringLiteral("path")] = path;
        clickEv[QStringLiteral("target")] = tgt;
        clickEv[QStringLiteral("pos")] = QJsonArray { 70, 20 };
        clickEv[QStringLiteral("rel")] = QJsonArray { 0.5, 0.5 };
        evs.append(clickEv);
        QJsonObject relEv = clickEv;
        relEv[QStringLiteral("type")] = QStringLiteral("release");
        relEv[QStringLiteral("buttons")] = QJsonArray {};
        evs.append(relEv);

        QJsonObject rec;
        rec[QStringLiteral("events")] = evs;

        GuiReplayOptions opt;
        opt.speed = 0.0;
        opt.settleMs = 20;
        opt.timeoutMs = 150;

        const GuiReplayResult res = GuiEventRecorder::replay(w, rec, opt);
        pump154(30);
        CHECK154(res.closedModal, "g: B-58 expected GuiEventRecorder::replay to close modal QMessageBox");
        CHECK154(box && box->clickedButton() != bYes,
                 "g: B-58 QMessageBox must NOT pick Yes button on replay cleanup");
        delete box.data();
        delete triggerBtn;
        pump154();
    }

    if (g154Failures == 0)
        std::cout << "[PASS] Suite 154: Wave 3 OriginPro GUI fixes\n";
    else
        std::cerr << "[FAIL] Suite 154: " << g154Failures << " failure(s)\n";
    return g154Failures == 0 ? 0 : 1;
}
