#include "ole_test_common.h"
#include "GraphInspectorDock.h"

#include <QElapsedTimer>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QUndoStack>

#include <iostream>

// =============================================================================
// Suite 124: major / minor tick length in the Graph Inspector (Axis tab)
//   124a the Axis tab has "Major Tick Length" / "Minor Tick Length" spin boxes (0..1000 px, as in
//        the Axes dialog) next to the tick direction, showing the active layer's lengths
//   124b a changed value reaches the layer (Plot::minorTickLength / majorTickLength, all four
//        axes) and one Undo restores it; minor <= major is kept as in the Axes dialog
//   124c selecting another layer of the page, or another graph window, updates the display
//   124d a change made in the Axes dialog (updatePlot -> commitFrameState) shows in the inspector
//   124e the lengths survive save -> reopen of the project
//   124f the main window losing activation (another application in front) keeps the target
// =============================================================================

namespace {

int g124Failures = 0;

#define CHECK124(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] " << msg << " (line " << __LINE__ << ")" << std::endl;            \
            ++g124Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractiveGuard124
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractiveGuard124()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractiveGuard124()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

//! Lets the inspector's coalesced refresh (16 ms timer) run.
void pumpEvents124(int ms = 120)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms)
        QApplication::processEvents(QEventLoop::AllEvents, 20);
}

//! Drives the real Axes dialog path: the Frame spin boxes, then updatePlot().
struct AxesDialogProbe124 : public AxesDialog
{
    bool applyTickLengths(int minor, int major)
    {
        // same order as a user would need when raising both: major first, then minor
        boxMajorTicksLength->setValue(qMax(major, boxMajorTicksLength->value()));
        boxMinorTicksLength->setValue(minor);
        boxMajorTicksLength->setValue(major);
        return updatePlot();
    }
    int shownMinor() const { return boxMinorTicksLength->value(); }
    int shownMajor() const { return boxMajorTicksLength->value(); }
};

MultiLayer *makeGraph124(ApplicationWindow *w, const QString &tableName)
{
    Table *t = w->newTable(tableName, 5, 2);
    if (!t)
        return nullptr;
    for (int r = 0; r < 5; ++r) {
        t->setCell(r, 0, double(r));
        t->setCell(r, 1, double(r * r));
    }
    return w->multilayerPlot(t, QStringList() << (tableName + QStringLiteral("_2")),
                             Graph::LineSymbols);
}

} // namespace

int runSuite124InspectorTickLength(ApplicationWindow * /*mw*/)
{
    std::cout << "[INFO] Running Suite 124: Graph Inspector major / minor tick length...\n";
    g124Failures = 0;
    NonInteractiveGuard124 guard;

    QTemporaryDir tmp;
    CHECK124(tmp.isValid(), "124: temp dir creation failed");
    const QString prj = tmp.filePath(QStringLiteral("ticklen_124.sciprj"));

    ApplicationWindow *w = new ApplicationWindow();
    w->applyUserSettings();
    w->confirmCloseTable = false;
    w->confirmClosePlot2D = false;
    w->confirmCloseFolder = false;

    GraphInspectorDock *dock = w->graphInspectorDock();
    CHECK124(dock != nullptr, "124: graph inspector dock missing");

    MultiLayer *mlA = makeGraph124(w, QStringLiteral("TickLenA124"));
    MultiLayer *mlB = makeGraph124(w, QStringLiteral("TickLenB124"));
    CHECK124(mlA && mlA->activeGraph() && mlB && mlB->activeGraph(), "124: graphs not created");

    if (dock && mlA && mlA->activeGraph() && mlB && mlB->activeGraph()) {
        Graph *gA = mlA->activeGraph();
        Graph *gB = mlB->activeGraph();
        gA->changeTicksLength(5, 9);
        gB->changeTicksLength(3, 14);

        w->activateSubWindow(mlA);
        mlA->show();
        dock->setTargetMultiLayer(mlA, true);
        dock->switchToInspectorPage(GraphInspectorDock::PageTabAxis);
        pumpEvents124();

        // ---- 124a: the spin boxes, their range and what they show -----------------------------
        QSpinBox *majSpin =
                dock->findChild<QSpinBox *>(QStringLiteral("InspectorMajorTickLengthSpin"));
        QSpinBox *minSpin =
                dock->findChild<QSpinBox *>(QStringLiteral("InspectorMinorTickLengthSpin"));
        CHECK124(majSpin && minSpin, "124a: tick length spin boxes missing from the inspector");
        if (majSpin && minSpin) {
            QWidget *axisPage = dock->propertyStack()
                    ? dock->propertyStack()->widget(GraphInspectorDock::PageTabAxis)
                    : nullptr;
            CHECK124(axisPage && axisPage->isAncestorOf(majSpin) && axisPage->isAncestorOf(minSpin),
                     "124a: tick length spin boxes are not on the Axis tab");
            CHECK124(majSpin->suffix() == QLatin1String(" px")
                             && minSpin->suffix() == QLatin1String(" px"),
                     "124a: tick length spin boxes must be in px");
            CHECK124(majSpin->maximum() == 1000 && minSpin->minimum() == 0,
                     "124a: range must be 0..1000 px as in the Axes dialog (major max "
                             << majSpin->maximum() << ", minor min " << minSpin->minimum() << ")");
            CHECK124(majSpin->value() == 9 && minSpin->value() == 5,
                     "124a: shown " << majSpin->value() << "/" << minSpin->value()
                                    << " (want major 9 / minor 5)");
            CHECK124(minSpin->maximum() == 9 && majSpin->minimum() == 5,
                     "124a: minor <= major limits not set (minor max " << minSpin->maximum()
                                                                        << ", major min "
                                                                        << majSpin->minimum()
                                                                        << ")");

            // ---- 124b: apply and one Undo ---------------------------------------------------------
            QUndoStack *us = mlA->undoStack();
            CHECK124(us != nullptr, "124b: page undo stack missing");
            const int idx0 = us ? us->index() : 0;
            minSpin->setValue(2);
            pumpEvents124(400); // beyond the 350 ms merge window of the next step
            CHECK124(gA->minorTickLength() == 2 && gA->majorTickLength() == 9,
                     "124b: minor length not applied: " << gA->minorTickLength() << "/"
                                                        << gA->majorTickLength());
            CHECK124(majSpin->minimum() == 2, "124b: major minimum did not follow the minor length");
            if (us) {
                CHECK124(us->index() == idx0 + 1,
                         "124b: one change made " << (us->index() - idx0) << " undo steps");
                us->undo();
                pumpEvents124();
                gA = mlA->activeGraph(); // the snapshot restore may rebuild the layer
                CHECK124(gA && gA->minorTickLength() == 5 && gA->majorTickLength() == 9,
                         "124b: one Undo did not restore the minor length: "
                                 << (gA ? gA->minorTickLength() : -1) << "/"
                                 << (gA ? gA->majorTickLength() : -1));
                CHECK124(gA && majSpin->value() == 9 && minSpin->value() == 5,
                         "124b: inspector not refreshed after Undo: " << majSpin->value() << "/"
                                                                       << minSpin->value());
            }

            majSpin->setValue(20);
            pumpEvents124(400);
            gA = mlA->activeGraph();
            CHECK124(gA->majorTickLength() == 20 && gA->minorTickLength() == 5,
                     "124b: major length not applied: " << gA->minorTickLength() << "/"
                                                        << gA->majorTickLength());
            CHECK124(minSpin->maximum() == 20, "124b: minor maximum did not follow the major length");
            minSpin->setValue(50); // above the major length: held at 20 as in the Axes dialog
            pumpEvents124(400);
            gA = mlA->activeGraph();
            CHECK124(gA->minorTickLength() == 20 && gA->minorTickLength() <= gA->majorTickLength(),
                     "124b: minor length exceeded the major length: " << gA->minorTickLength()
                                                                      << "/"
                                                                      << gA->majorTickLength());
            if (us) {
                us->undo();
                us->undo();
                pumpEvents124();
                gA = mlA->activeGraph();
                CHECK124(gA->minorTickLength() == 5 && gA->majorTickLength() == 9,
                         "124b: two Undos did not get back to 5/9: " << gA->minorTickLength()
                                                                     << "/"
                                                                     << gA->majorTickLength());
            }

            // ---- 124c: another layer of the page / another graph ----------------------------------
            Graph *gA2 = mlA->addLayer();
            CHECK124(gA2 != nullptr, "124c: second layer not added");
            if (gA2) {
                gA2->changeTicksLength(7, 12);
                mlA->setActiveGraph(gA2);
                dock->refreshAll(false);
                pumpEvents124();
                CHECK124(majSpin->value() == 12 && minSpin->value() == 7,
                         "124c: second layer shown as " << majSpin->value() << "/"
                                                        << minSpin->value() << " (want 12/7)");
                minSpin->setValue(4);
                pumpEvents124(400);
                CHECK124(gA2->minorTickLength() == 4
                                 && mlA->layer(1)->minorTickLength() == 5,
                         "124c: change on layer 2 must not touch layer 1 ("
                                 << gA2->minorTickLength() << ", "
                                 << mlA->layer(1)->minorTickLength() << ")");
                mlA->setActiveGraph(mlA->layer(1));
                dock->refreshAll(false);
                pumpEvents124();
                CHECK124(majSpin->value() == 9 && minSpin->value() == 5,
                         "124c: layer 1 shown as " << majSpin->value() << "/" << minSpin->value()
                                                   << " (want 9/5)");
            }

            w->activateSubWindow(mlB);
            dock->setTargetMultiLayer(mlB, true);
            pumpEvents124();
            CHECK124(majSpin->value() == 14 && minSpin->value() == 3,
                     "124c: graph B shown as " << majSpin->value() << "/" << minSpin->value()
                                               << " (want 14/3)");

            // ---- 124d: the Axes dialog changes the lengths, the inspector follows -----------------
            {
                AxesDialogProbe124 dlg;
                dlg.setGraph(gB);
                CHECK124(dlg.shownMinor() == 3 && dlg.shownMajor() == 14,
                         "124d: Axes dialog shows " << dlg.shownMajor() << "/" << dlg.shownMinor());
                CHECK124(dlg.applyTickLengths(6, 16), "124d: Axes dialog updatePlot failed");
            }
            pumpEvents124();
            Graph *gBnow = mlB->activeGraph();
            CHECK124(gBnow && gBnow->minorTickLength() == 6 && gBnow->majorTickLength() == 16,
                     "124d: Axes dialog did not change the layer");
            CHECK124(majSpin->value() == 16 && minSpin->value() == 6,
                     "124d: inspector did not follow the Axes dialog: " << majSpin->value() << "/"
                                                                        << minSpin->value());
        }

        CHECK124(w->saveFolder(w->projectFolder(), prj), "124e: saving the project failed");
    }

    w->savedProject();
    w->setOleEmbeddedMode(true);
    delete w;
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

    // ---- 124e: save -> reopen ------------------------------------------------------------------
    {
        ApplicationWindow *rd = new ApplicationWindow();
        rd->setHeadlessMode(true);
        rd->applyUserSettings();
        rd->confirmCloseTable = false;
        rd->confirmClosePlot2D = false;
        rd->confirmCloseFolder = false;
        CHECK124(rd->loadProject(prj), "124e: reopening the project failed");
        QCoreApplication::processEvents();
        // page A is the one with two layers, page B the one with one
        MultiLayer *ra = nullptr, *rb = nullptr;
        for (MyWidget *wd : rd->windowsList()) {
            if (MultiLayer *m = qobject_cast<MultiLayer *>(wd)) {
                if (m->layers() == 2)
                    ra = m;
                else if (m->layers() == 1)
                    rb = m;
            }
        }
        CHECK124(ra && rb && ra->layers() == 2 && rb->layers() == 1,
                 "124e: reopened pages not found");
        if (ra && rb && ra->layers() == 2 && rb->layers() == 1) {
            CHECK124(ra->layer(1)->minorTickLength() == 5 && ra->layer(1)->majorTickLength() == 9,
                     "124e: layer 1 reopened as " << ra->layer(1)->minorTickLength() << "/"
                                                  << ra->layer(1)->majorTickLength());
            CHECK124(ra->layer(2)->minorTickLength() == 4 && ra->layer(2)->majorTickLength() == 12,
                     "124e: layer 2 reopened as " << ra->layer(2)->minorTickLength() << "/"
                                                  << ra->layer(2)->majorTickLength());
            CHECK124(rb->layer(1)->minorTickLength() == 6 && rb->layer(1)->majorTickLength() == 16,
                     "124e: graph B reopened as " << rb->layer(1)->minorTickLength() << "/"
                                                  << rb->layer(1)->majorTickLength());
        }
        rd->savedProject();
        rd->setOleEmbeddedMode(true);
        delete rd;
        QApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }

    // ---- 124f: the main window losing activation keeps the inspector's graph -----------------
    // Another application coming to the front makes QMdiArea report "no active sub-window".
    // The inspector kept its graph only when the graph window was visible, which a graph of an
    // application window that was never shown is not (as here and in the parallel test runs,
    // where other test processes took the focus): the target went to null and edits were lost
    // (124b failed now and then). A window being closed is hidden first and is still dropped.
    {
        ApplicationWindow *fw = new ApplicationWindow();
        fw->applyUserSettings();
        fw->confirmCloseTable = false;
        fw->confirmClosePlot2D = false;
        fw->confirmCloseFolder = false;
        GraphInspectorDock *fdock = fw->graphInspectorDock();
        MultiLayer *fml = makeGraph124(fw, QStringLiteral("TickLenF124"));
        CHECK124(fdock && fml && fml->activeGraph(), "124f: graph or inspector missing");
        if (fdock && fml && fml->activeGraph()) {
            fw->activateSubWindow(fml);
            fml->show();
            fdock->setTargetMultiLayer(fml, true);
            pumpEvents124();
            fw->windowActivated(nullptr); // the application lost the activation
            CHECK124(fdock->targetMultiLayer() == fml,
                     "124f: focus loss dropped the inspector's graph (target "
                             << (void *)fdock->targetMultiLayer() << ")");
            fml->hide(); // what closing a window does before it is removed
            fw->windowActivated(nullptr);
            CHECK124(fdock->targetMultiLayer() == nullptr,
                     "124f: a hidden (closing) graph window stayed the inspector's target");
        }
        fw->savedProject();
        fw->setOleEmbeddedMode(true);
        delete fw;
        QApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }

    if (g124Failures == 0)
        std::cout << "[PASS] Suite 124 Graph Inspector tick length passed" << std::endl;
    return g124Failures == 0 ? 0 : 1;
}
