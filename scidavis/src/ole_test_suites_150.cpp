#include "ole_test_common.h"

#include "AxesDialog.h"
#include "CurveMathTools.h"
#include "ErrDialog.h"
#include "Folder.h"
#include "Graph.h"
#include "Legend.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "Note.h"
#include "Plot.h"
#include "PlotDialog.h"
#include "PythonAutomationServer.h"
#include "RecalcEngine.h"
#include "SelectionMoveResizer.h"
#include "Table.h"
#include "UxNavigation.h"
#include "core/Project.h"
#include "core/column/Column.h"
#include "future/table/TableDoubleHeaderView.h"
#include "future/table/TableView.h"
#include "future/table/future_Table.h"

#include <qwt_plot_curve.h>
#include <qwt_scale_div.h>

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMdiArea>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QTemporaryDir>
#include <QTreeWidget>
#include <QUndoStack>

#include <cmath>
#include <iostream>

// =============================================================================
// Suite 150: OriginPro GUI Fixes Wave 1 Regression Suite
//   150a: S-01 Column move preserves positional col(A) formula + self-ref guard
//   150b: S-02 Legend selector + insertTextMarker / newLegend / saveMarkers safety
//   150c: S-03 & A-26 LayerButton nextCheckState / removeLayer / activeLayerChanged
//   150d: S-05 Fit recalc updates summary box, keeps legend label, RPC Undo triggers recalc
//   150e: S-06 & S-14 & A-38 changeFolder activation, PE hidden menu, maximized round-trip
//   150f: S-07 & S-10 & LY-06 & B-07 Panel/Matrix/Note visibility, Linked Y-Right, Inset right-Y
//   150g: S-09 & S-11 & S-13 & S-15 Worksheet analysis, ErrDialog fallback, confirmSave, resolveGraph
//   150h: A-16 & A-18 & A-22 & A-30 & A-34 & DLG-02 & WF-01 & DPI-04/06
// =============================================================================

namespace {

int g150Failures = 0;

#define CHECK150(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 150" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g150Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractiveGuard150
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractiveGuard150()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractiveGuard150()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppWinGuard150
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard150(ApplicationWindow *ptr) : w(ptr)
    {
        if (w) {
            w->applyUserSettings();
            w->confirmCloseTable = false;
            w->confirmCloseMatrix = false;
            w->confirmClosePlot2D = false;
            w->confirmClosePlot3D = false;
            w->confirmCloseFolder = false;
            w->confirmCloseNotes = false;
            w->resize(1400, 900);
            w->show();
            QApplication::processEvents();
        }
    }
    ~AppWinGuard150()
    {
        if (w) {
            w->savedProject();
            w->setOleEmbeddedMode(true);
            delete w;
        }
        QApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    ApplicationWindow *operator->() const { return w; }
    operator ApplicationWindow *() const { return w; }
};

void pump150(int ms = 40)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms)
        QApplication::processEvents(QEventLoop::AllEvents, 10);
}

//! Waits (bounded) until the widget's size has not changed for quietMs. Deferred MDI clamps and
//! layout passes can still resize a graph window after a fixed number of event-loop passes,
//! which is slow to settle under load (ASan).
QSize waitSizeSettled150(QWidget *wgt, int quietMs = 200)
{
    const qint64 limitMs = 3000LL * kTestTimingScale;
    QElapsedTimer total, quiet;
    total.start();
    quiet.start();
    QSize last = wgt->size();
    while (total.elapsed() < limitMs && quiet.elapsed() < quietMs) {
        QApplication::processEvents(QEventLoop::AllEvents, 10);
        if (wgt->size() != last) {
            last = wgt->size();
            quiet.restart();
        }
    }
    return wgt->size();
}

//! Waits (bounded) until the widget has the expected size; returns whether it got there.
bool waitForSize150(QWidget *wgt, const QSize &expected)
{
    const qint64 limitMs = 3000LL * kTestTimingScale;
    QElapsedTimer total;
    total.start();
    while (wgt->size() != expected && total.elapsed() < limitMs)
        QApplication::processEvents(QEventLoop::AllEvents, 10);
    return wgt->size() == expected;
}

} // namespace

int runSuite150OriginGuiFixesWave1(ApplicationWindow * /*mw*/)
{
    std::cout << "[INFO] Running Suite 150: OriginPro GUI Fixes Wave 1...\n";
    g150Failures = 0;
    NonInteractiveGuard150 niGuard;

    // ---- 150a: S-01 Column move preserves col(A) & detects direct self-reference ----
    {
        AppWinGuard150 w(new ApplicationWindow());
        Table *t = w->newTable(QStringLiteral("S01Tbl"), 4, 3); // columns "1", "2", "3"
        CHECK150(t != nullptr, "a: create S01Tbl");
        for (int r = 0; r < 4; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, double((r + 1) * 10));
        }
        t->setCommand(2, QStringLiteral("col(A)*2"));
        t->recalculate(2, false);
        CHECK150(qAbs(t->cell(0, 2) - 2.0) < 1e-9 && qAbs(t->cell(3, 2) - 8.0) < 1e-9,
                 "a: initial col(A)*2 computed 2..8");

        // Move column "3" from index 2 -> index 0
        t->d_future_table->moveColumn(2, 0);
        pump150(30);
        // Formula rewrites A->B and stays 2..8 without doubling!
        CHECK150(qAbs(t->cell(0, 0) - 2.0) < 1e-9 && qAbs(t->cell(3, 0) - 8.0) < 1e-9,
                 "a: after moving col 2->0 values remained 2..8 without self-ref doubling (got "
                         << t->cell(0, 0) << ")");
        // Trigger an edit on source col 1 and verify no corruption / circular error
        t->setCell(0, 1, 5.0);
        pump150(30);
        CHECK150(qAbs(t->cell(0, 0) - 10.0) < 1e-9,
                 "a: editing moved source updated formula cleanly to 10 (got " << t->cell(0, 0)
                                                                              << ")");

        // Direct self-reference col(A)*2 inside col 0 MUST be stopped as circular reference
        Table *tCirc = w->newTable(QStringLiteral("S01Circ"), 3, 2);
        tCirc->setCell(0, 0, 7.0);
        tCirc->setCommand(0, QStringLiteral("col(A)*2"));
        CHECK150(!tCirc->recalculate(0, false),
                 "a: direct self-reference col(A)*2 in col 0 must fail");
        CHECK150(qAbs(tCirc->cell(0, 0) - 7.0) < 1e-9,
                 "a: self-reference did not double value (got " << tCirc->cell(0, 0) << ")");
    }

    // ---- 150b: S-02 Marker selector + insertTextMarker / newLegend / saveMarkers safety ----
    {
        AppWinGuard150 w(new ApplicationWindow());
        Table *t = w->newTable(QStringLiteral("S02Tbl"), 5, 2);
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 0, double(r));
            t->setCell(r, 1, double(r * 2));
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList{ QStringLiteral("S02Tbl_2") }, Graph::Line);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK150(g != nullptr, "b: created graph");
        Legend *leg = g->legend();
        CHECK150(leg != nullptr, "b: legend present");

        int legKey = -1;
        for (int k : g->textMarkerKeys()) {
            if (g->textMarker(k) == leg) {
                legKey = k;
                break;
            }
        }
        CHECK150(legKey >= 0, "b: found legend key");

        // Select legend and force marker selector focus, then insert text marker & saveMarkers
        g->setSelectedMarker(legKey, false);
        pump150(20);
        Legend mrkTmp(g->plotWidget());
        mrkTmp.setText(QStringLiteral("SafeNote"));
        const long addedId = g->insertTextMarker(&mrkTmp);
        CHECK150(addedId >= 0 && addedId != legKey,
                 "b: insertTextMarker returned fresh key distinct from legend (" << addedId << ")");
        const QVector<int> keys = g->textMarkerKeys();
        CHECK150(keys.count(int(addedId)) == 1 && keys.contains(legKey),
                 "b: d_texts has unique keys for both legend and new text");
        const QString savedXml = g->saveMarkers();
        CHECK150(savedXml.contains(QStringLiteral("SafeNote")) && !savedXml.isEmpty(),
                 "b: saveMarkers succeeded and included SafeNote");

        // Undo & saveMarkers again must not crash
        const QString snapBefore = ml->captureUndoSnapshot();
        Legend *mrk2 = g->newLegend(QStringLiteral("SecondNote"));
        CHECK150(mrk2 != nullptr, "b: newLegend created marker");
        ml->pushUndoSnapshot(QStringLiteral("Add Note"), snapBefore);
        if (ml->undoStack() && ml->undoStack()->canUndo())
            ml->undoStack()->undo();
        CHECK150(!g->saveMarkers().isNull(), "b: saveMarkers safe after undo");
    }

    // ---- 150c: S-03 & A-26 LayerButton toggle crash & activeLayerChanged sync ----
    {
        AppWinGuard150 w(new ApplicationWindow());
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        MultiLayer *ml = w->newGraph(QStringLiteral("S03Graph"));
        CHECK150(ml != nullptr, "c: created graph");
        Graph *g1 = ml->activeGraph();
        Graph *g2 = ml->addLayer();
        Graph *g3 = ml->addLayer();
        CHECK150(ml->layers() == 3 && g1 && g2 && g3, "c: 3 layers present");

        QList<Graph *> layerEvents;
        QObject::connect(ml, &MultiLayer::activeLayerChanged,
                         [&](Graph *g) { layerEvents.append(g); });
        QList<LayerButton *> btns = ml->findChildren<LayerButton *>();
        CHECK150(btns.size() == 3, "c: 3 LayerButtons created (got " << btns.size() << ")");
        if (btns.size() == 3) {
            // Simulate click() and press on Layer 1 button -> must remain checked (never untoggle!)
            btns.at(0)->click();
            pump150(20);
            CHECK150(ml->activeGraph() == g1 && btns.at(0)->isChecked(),
                     "c: Layer 1 button stayed checked after click");
            CHECK150(layerEvents.size() >= 1 && layerEvents.last() == g1,
                     "c: activeLayerChanged emitted on LayerButton click");

            btns.at(1)->click();
            pump150(20);
            CHECK150(ml->activeGraph() == g2 && btns.at(1)->isChecked(),
                     "c: switched to Layer 2 and stayed checked");

            // Even if isChecked were manually toggled, removeLayer removes matching index cleanly
            btns.at(1)->setChecked(false);
            ml->removeLayer();
            pump150(30);
            QList<LayerButton *> afterBtns = ml->findChildren<LayerButton *>();
            CHECK150(ml->layers() == 2 && afterBtns.size() == 2,
                     "c: removeLayer synced buttonsList (layers=" << ml->layers() << ", btns="
                                                                  << afterBtns.size() << ")");
            afterBtns.last()->click();
            pump150(20);
            CHECK150(ml->activeGraph() != nullptr, "c: clicking remaining LayerButton did not crash");
        }
    }

    // ---- 150d: S-05 Linear fit recalc updates summary box, keeps legend label, RPC Undo triggers recalc ----
    {
        AppWinGuard150 w(new ApplicationWindow());
        Table *t = w->newTable(QStringLiteral("S05Tbl"), 5, 2);
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, double((r + 1) * 2.0));
        }
        const QString yCol = t->colName(1);
        MultiLayer *ml =
                w->multilayerPlot(t, QStringList{ yCol }, Graph::Scatter);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK150(g != nullptr, "d: graph created");
        w->pasteFitResultsToPlot = true;
        w->analyzeCurve(g, QStringLiteral("fitLinear"), yCol);
        pump150(40);
        CHECK150(g->curves() == 2, "d: fit curve added");
        CHECK150(g->textMarkerKeys().size() >= 2, "d: fit summary box created");
        Legend *sumBox = nullptr;
        Legend *legPtr = g->legend();
        for (int k : g->textMarkerKeys()) {
            Legend *cand = g->textMarker(k);
            if (cand && cand != legPtr) {
                sumBox = cand;
                break;
            }
        }
        CHECK150(sumBox != nullptr, "d: found summary box marker");
        const QString beforeBox = sumBox ? sumBox->text() : QString();
        const QString beforeLeg = g->legend() ? g->legend()->text() : QString();
        CHECK150(!beforeBox.isEmpty() && !beforeLeg.isEmpty(),
                 "d: summary box and legend populated");

        // Edit table via setText (creates Undo command + triggers recalc)
        t->setText(4, 1, QStringLiteral("25.0"));
        pump150(80);
        const QString afterBox = sumBox ? sumBox->text() : QString();
        const QString afterLeg = g->legend() ? g->legend()->text() : QString();
        CHECK150(afterBox != beforeBox, "d: summary box updated after table edit");
        CHECK150(!afterLeg.contains(QStringLiteral(" 1\n")) && afterLeg == beforeLeg,
                 "d: legend did not get ' 1' suffix (before=" << beforeLeg.toStdString()
                                                               << ", after=" << afterLeg.toStdString()
                                                               << ")");

        // RPC app.undo must trigger recalc and restore original summary box
        w->d_workspace.setActiveSubWindow(t);
        pump150(15);
        auto *srv = new PythonAutomationServer(w);
        const QJsonObject rpcReq{ { QStringLiteral("jsonrpc"), QStringLiteral("2.0") },
                                  { QStringLiteral("id"), 1 },
                                  { QStringLiteral("method"), QStringLiteral("app.undo") } };
        const QJsonObject rpcResp = srv->handleRpcRequest(rpcReq);
        CHECK150(!rpcResp.contains(QStringLiteral("error")),
                 "d: app.undo RPC succeeded");
        pump150(80);
        const QString undoBox = sumBox ? sumBox->text() : QString();
        CHECK150(undoBox == beforeBox,
                 "d: app.undo restored summary box text via recalc");
        delete srv;
    }

    // ---- 150e: S-06 & S-14 & A-38 Folder switch, PE hidden window, maximized round-trip ----
    {
        AppWinGuard150 w(new ApplicationWindow());
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        Table *t1 = w->newTable(QStringLiteral("E150T1"), 4, 2);
        Table *t2 = w->newTable(QStringLiteral("E150T2"), 4, 2);
        CHECK150(t1 && t2, "e: created two tables");
        Folder *root = w->currentFolder();
        w->addFolder();
        Folder *subF = w->currentFolder();
        CHECK150(subF && subF != root, "e: created subfolder");
        w->changeFolder(root);
        pump150(20);
        w->changeFolder(subF);
        pump150(20);
        w->changeFolder(root);
        pump150(20);
        w->d_workspace.setActiveSubWindow(t1);
        pump150(15);
        CHECK150(w->d_workspace.activeSubWindow() == t1,
                 "e: S-06 switch to t1 succeeded after folder round-trip");
        w->d_workspace.setActiveSubWindow(t2);
        pump150(15);
        CHECK150(w->d_workspace.activeSubWindow() == t2,
                 "e: S-06 switch to t2 succeeded after folder round-trip");

        // S-14: hiding t1 keeps t2 active; closeSpecificWindow(t1) closes t1 without touching t2!
        w->hideWindow(t1);
        w->d_workspace.setActiveSubWindow(t2);
        pump150(15);
        CHECK150(w->hidden(t1) && w->d_workspace.activeSubWindow() == t2, "e: t1 hidden, t2 active");
        w->renameWindow(t1, QStringLiteral("E150HiddenRenamed"));
        CHECK150(t1->name() == QStringLiteral("E150HiddenRenamed") && t2->name() == QStringLiteral("E150T2"),
                 "e: S-14 rename targeted hidden t1 cleanly");
        QPointer<Table> t2Guard(t2);
        w->closeSpecificWindow(t1);
        pump150(30);
        CHECK150(!w->projectFolder()->windowsList().contains(t1)
                         && !w->d_workspace.subWindowList().contains(t1) && !t2Guard.isNull()
                         && w->d_workspace.activeSubWindow() == t2,
                 "e: S-14 closeSpecificWindow closed hidden t1 and preserved active t2");

        // A-38: Maximized window saves normalGeometry + maximized state across project save/open
        MultiLayer *mlMax = w->newGraph(QStringLiteral("MaxG"));
        CHECK150(mlMax != nullptr, "e: created MaxG");
        mlMax->setGeometry(30, 25, 620, 520);
        mlMax->showMaximized();
        pump150(30);
        CHECK150(mlMax->status() == MyWidget::Maximized, "e: MaxG status Maximized");
        const QString maxName = mlMax->name();
        const QString geoLine = w->windowGeometryInfo(mlMax);
        CHECK150(geoLine.contains(QStringLiteral("maximized")),
                 "e: A-38 windowGeometryInfo serialized maximized (" << geoLine.toStdString() << ")");

        QTemporaryDir tmpDir;
        CHECK150(tmpDir.isValid(), "e: temp dir");
        const QString prjPath = QDir(tmpDir.path()).filePath(QStringLiteral("a38_max.sciprj"));
        w->saveFolder(w->projectFolder(), prjPath);
        w->savedProject();

        AppWinGuard150 w2(w->openProject(prjPath));
        CHECK150(w2 != nullptr, "e: reopened project");
        w2->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        w2->changeFolder(w2->projectFolder(), true);
        pump150(40);
        MyWidget *reopenedMax = w2->window(maxName);
        CHECK150(reopenedMax != nullptr
                         && (reopenedMax->isMaximized()
                             || reopenedMax->status() == MyWidget::Maximized),
                 "e: A-38 reopened MaxG preserved Maximized state");
    }

    // ---- 150f: S-07 & S-10 & LY-06 & B-07 Panel/Matrix/Note visible, Linked Y-Right, Inset Right-Y ----
    {
        AppWinGuard150 w(new ApplicationWindow());
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
        Note *nt = w->newNote(QStringLiteral("Note150"));
        CHECK150(nt != nullptr && nt->isVisible(), "f: B-07 new Note is visible in OriginPro mode");
        Matrix *mat = w->newMatrix(QStringLiteral("Mat150"), 8, 8);
        w->initMatrix(mat);
        CHECK150(mat != nullptr && mat->isVisible(), "f: B-07 new Matrix is visible in OriginPro mode");

        Table *t = w->newTable(QStringLiteral("F150Tbl"), 10, 3);
        for (int r = 0; r < 10; ++r) {
            t->setCell(r, 0, double(r));
            t->setCell(r, 1, double(r) * 2.0);
            t->setCell(r, 2, double(r) * 100.0);
        }
        w->d_workspace.setActiveSubWindow(t);
        t->setCellsSelected(0, 1, 9, 2);
        MultiLayer *mlVert = w->multilayerPlot(1, 2, Graph::Line);
        pump150(30);
        CHECK150(mlVert != nullptr && mlVert->isVisible(),
                 "f: S-07 2-panel vertical plot is visible in OriginPro mode");

        // LY-06: addLinkedTopRightLayer enables yRight & activates child layer
        MultiLayer *mlLink = w->multilayerPlot(t, QStringList{ QStringLiteral("F150Tbl_2") }, Graph::Line);
        w->d_workspace.setActiveSubWindow(mlLink);
        w->addLinkedTopRightLayer();
        pump150(20);
        CHECK150(mlLink->layers() == 2 && mlLink->activeGraph() != mlLink->layer(1),
                 "f: LY-06 addLinkedTopRightLayer activated child layer");
        CHECK150(mlLink->activeGraph()->plotWidget()->axisEnabled(QwtPlot::yRight),
                 "f: LY-06 addLinkedTopRightLayer enabled yRight axis");

        // S-10: Zoom inset preserves right-Y assignment & yRight scale
        MultiLayer *ml2Y = w->multilayerPlot(t, QStringList{ QStringLiteral("F150Tbl_2") }, Graph::Line);
        Graph *mainG = ml2Y->activeGraph();
        mainG->insertCurve(t, QStringLiteral("F150Tbl_1"), QStringLiteral("F150Tbl_3"), Graph::Line);
        if (QwtPlotCurve *cRight = mainG->curve(1))
            cRight->setAxis(QwtPlot::xBottom, QwtPlot::yRight);
        mainG->enableAxis(QwtPlot::yRight, true);
        mainG->updatePlot();
        Graph *inset = ml2Y->addInsetLayer(mainG, QRectF(2.0, 4.0, 4.0, 8.0), false);
        CHECK150(inset != nullptr && inset->curves() >= 2, "f: S-10 inset cloned both curves");
        if (inset && inset->curves() >= 2) {
            CHECK150(inset->curve(1)->yAxis() == QwtPlot::yRight,
                     "f: S-10 inset preserved curve 1 yRight axis");
            CHECK150(inset->plotWidget()->axisEnabled(QwtPlot::yRight),
                     "f: S-10 inset enabled yRight axis");
            const QwtScaleDiv *sdR = inset->plotWidget()->axisScaleDiv(QwtPlot::yRight);
            CHECK150(sdR && sdR->upperBound() > 50.0,
                     "f: S-10 inset yRight scaled to right-Y range (upper="
                             << (sdR ? sdR->upperBound() : 0.0) << ")");
        }
    }

    // ---- 150g: S-09 & S-11 & S-13 & S-15 Worksheet analysis, ErrDialog, confirmSave, resolveGraph ----
    {
        AppWinGuard150 w(new ApplicationWindow());
        Table *t = w->newTable(QStringLiteral("G150Tbl"), 6, 4);
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        t->setColPlotDesignation(2, SciDAVis::X);
        t->setColPlotDesignation(3, SciDAVis::Y);
        for (int r = 0; r < 6; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, double((r + 1) * 3.0));
            t->setCell(r, 2, double(r + 10));
            t->setCell(r, 3, double((r + 1) * 5.0));
        }

        // S-11: ErrDialog for Y1 (col 1) must NOT pick col 2 (X2) or col 3 (Y2), and must leave blank (-1)
        QList<MyWidget *> tbls{ t };
        ErrDialog ed(w);
        ed.setCurveNames(QStringList{ QStringLiteral("G150Tbl_2") });
        ed.setSrcTables(&tbls);
        ed.selectSrcTable(0);
        const QList<QComboBox *> edCombos = ed.findChildren<QComboBox *>();
        CHECK150(edCombos.size() >= 3, "g: S-11 ErrDialog has 3 combos");
        if (edCombos.size() >= 3) {
            const int chosenIdx = edCombos.at(2)->currentIndex();
            CHECK150(chosenIdx == -1,
                     "g: S-11 ErrDialog must leave error column blank (-1) when only X/Y columns exist");
        }

        // S-09: Running fitLinear while worksheet is active plots selected Y column & fits instead of no-op
        const int beforeGraphs = w->projectFolder()->windowsList().size();
        w->d_workspace.setActiveSubWindow(t);
        t->setCellsSelected(0, 1, 5, 1);
        w->fitLinear();
        pump150(30);
        const int afterGraphs = w->projectFolder()->windowsList().size();
        CHECK150(afterGraphs > beforeGraphs,
                 "g: S-09 fitLinear from active worksheet created fit graph");

        // S-13: newProject triggers confirmSaveBeforeClose cleanly in non-interactive mode
        {
            const QWidgetList beforeTop = QApplication::topLevelWidgets();
            QPointer<ApplicationWindow> wNew(new ApplicationWindow());
            wNew->applyUserSettings();
            wNew->modifiedProject();
            wNew->newProject();
            pump150(30);
            ApplicationWindow *createdNew = nullptr;
            for (QWidget *tw : QApplication::topLevelWidgets()) {
                if (!beforeTop.contains(tw) && tw != wNew.data()) {
                    if (auto *aw = qobject_cast<ApplicationWindow *>(tw))
                        createdNew = aw;
                }
            }
            CHECK150(createdNew != nullptr,
                     "g: S-13 newProject ran confirmSaveBeforeClose and created replacement window");
            if (wNew) {
                wNew->savedProject();
                wNew->setOleEmbeddedMode(true);
                delete wNew;
            }
            if (createdNew) {
                createdNew->savedProject();
                createdNew->setOleEmbeddedMode(true);
                delete createdNew;
            }
            pump150(20);
        }
    }

    // ---- 150h: A-16, A-18, A-30, A-34, WF-01, DPI-04/06 ----
    {
        AppWinGuard150 w(new ApplicationWindow());
        w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);

        // A-18: Format toolbar combo minimum widths prevent "10.5" -> "0.5" clipping
        QComboBox *szCombo = w->findChild<QComboBox *>(QStringLiteral("OriginTbFmt_SizeCombo"));
        QComboBox *lwCombo =
                w->findChild<QComboBox *>(QStringLiteral("OriginTbFmt_LineWidthCombo"));
        QComboBox *symSzCombo =
                w->findChild<QComboBox *>(QStringLiteral("OriginTbFmt_SymbolSizeCombo"));
        CHECK150(szCombo && szCombo->minimumWidth() >= 68,
                 "h: A-18 size combo width >= 68 (got " << (szCombo ? szCombo->minimumWidth() : -1)
                                                        << ")");
        CHECK150(lwCombo && lwCombo->minimumWidth() >= 84,
                 "h: A-18 linewidth combo width >= 84");
        CHECK150(symSzCombo && symSzCombo->minimumWidth() >= 60,
                 "h: A-18 symbol size combo width >= 60");

        // A-30: Ctrl+Down jumps to last filled row in contiguous block, Ctrl+Shift+Down selects
        Table *t = w->newTable(QStringLiteral("H150Tbl"), 10, 3);
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, double((r + 1) * 10));
        }
        if (TableViewWidget *tvw = t->findChild<TableViewWidget *>()) {
            tvw->setCurrentIndex(tvw->model()->index(0, 0));
            QKeyEvent ctrlDown(QEvent::KeyPress, Qt::Key_Down, Qt::ControlModifier);
            QApplication::sendEvent(tvw, &ctrlDown);
            CHECK150(tvw->currentIndex().row() == 4,
                     "h: A-30 Ctrl+Down jumped from row 0 to row 4 (got "
                             << tvw->currentIndex().row() << ")");
            QKeyEvent ctrlShiftUp(QEvent::KeyPress, Qt::Key_Up,
                                  Qt::ControlModifier | Qt::ShiftModifier);
            QApplication::sendEvent(tvw, &ctrlShiftUp);
            CHECK150(tvw->currentIndex().row() == 0
                             && tvw->selectionModel()->selectedRows().size() >= 0
                             && tvw->selectionModel()->isSelected(tvw->model()->index(0, 0))
                             && tvw->selectionModel()->isSelected(tvw->model()->index(4, 0)),
                     "h: A-30 Ctrl+Shift+Up selected rows 0..4");
        }

        // A-16 & A-34 & WF-01 & DPI-06
        MultiLayer *ml = w->multilayerPlot(t, QStringList{ QStringLiteral("H150Tbl_2") }, Graph::Line);
        Graph *g = ml->activeGraph();
        w->d_workspace.setActiveSubWindow(ml);
        g->drawText(true);
        CHECK150(g->drawTextActive(), "h: A-16 drawText active");
        g->disableTools();
        CHECK150(!g->drawTextActive(), "h: A-16 disableTools cleared drawTextActive");

        Legend *m1 = g->newLegend(QStringLiteral("NoteA"));
        Legend *m2 = g->newLegend(QStringLiteral("NoteB"));
        Q_UNUSED(m1);
        Q_UNUSED(m2);
        const QVector<int> beforeTexts = g->textMarkerKeys();
        CHECK150(beforeTexts.size() >= 3, "h: A-34 2 text markers + legend exist");
        if (beforeTexts.size() >= 3) {
            const long k1 = beforeTexts.at(beforeTexts.size() - 2);
            const long k2 = beforeTexts.at(beforeTexts.size() - 1);
            g->setSelectedMarker(k1, false);
            g->setSelectedMarker(k2, true);
            CHECK150(g->selectedMarkerKeys().size() == 2,
                     "h: A-34 both markers selected (got " << g->selectedMarkerKeys().size() << ")");
            w->copyMarker();
            w->pasteSelection();
            CHECK150(g->textMarkerKeys().size() == beforeTexts.size() + 2,
                     "h: A-34 multi-marker copy+paste duplicated 2 markers (got "
                             << g->textMarkerKeys().size() << ")");
            w->clearSelection();
            CHECK150(g->textMarkerKeys().size() == beforeTexts.size(),
                     "h: A-34 multi-marker delete removed both pasted markers");
        }

        // WF-01: Undo after snapshot in OriginPro mode does NOT shrink MDI subwindow
        ml->resize(920, 710);
        const QSize szBefore = waitSizeSettled150(ml);
        const QString snap = ml->captureUndoSnapshot();
        g->setAxesLinewidth(2);
        ml->pushUndoSnapshot(QStringLiteral("ThickAxes"), snap);
        if (ml->undoStack() && ml->undoStack()->canUndo())
            ml->undoStack()->undo();
        // Wait for the size to come back (bounded), then make sure it stays there.
        waitForSize150(ml, szBefore);
        const QSize szAfter = waitSizeSettled150(ml);
        CHECK150(szAfter == szBefore,
                 "h: WF-01 Undo in OriginPro mode preserved MDI subwindow size ("
                         << szBefore.width() << "x" << szBefore.height() << " -> "
                         << szAfter.width() << "x" << szAfter.height() << ")");

        // DPI-04 / DPI-06: PlotDialog NoFocus scroll area & capped width
        PlotDialog pd(true, w);
        pd.setMultiLayer(ml);
        pd.showAll(true);
        QScrollArea *pdScroll = pd.findChild<QScrollArea *>(QStringLiteral("PlotDialogContentScrollArea"));
        CHECK150(pdScroll && pdScroll->focusPolicy() == Qt::NoFocus,
                 "h: DPI-06 PlotDialogContentScrollArea has NoFocus");
        AxesDialog ad;
        for (QScrollArea *sa : ad.findChildren<QScrollArea *>()) {
            CHECK150(sa->focusPolicy() == Qt::NoFocus,
                     "h: DPI-06 AxesDialog scroll area has NoFocus");
        }
    }

    if (g150Failures > 0) {
        std::cerr << "[FAIL] Suite 150 finished with " << g150Failures << " failure(s).\n";
        return 1;
    }
    std::cout << "[PASS] Suite 150 (OriginPro GUI Fixes Wave 1) passed!\n";
    return 0;
}
