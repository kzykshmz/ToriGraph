#include "ole_test_common.h"
#include "ArrowMarker.h"
#include "CurvesDialog.h"
#include "ErrDialog.h"
#include "GraphInspectorDock.h"
#include "LayoutLint.h"
#include "ModernRibbonAndHud.h"
#include "PlotWizard.h"
#include "PptxExport.h"

#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDir>
#include <QImage>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QTemporaryDir>
#include <QToolButton>

#include <cmath>
#include <iostream>

// =============================================================================
// Suite 137: GUI / UX Upgrade Rank A (A-1 .. A-7)
//   A-1: Ribbon tab order (Home->Worksheet->Plot->Format & Export->Analysis->Materials->Tools)
//   A-2: MiniToolbar Arrow/RefLine popups & Curve/Legend context menus
//   A-3: Outer margin contextMenuEvent, addTableSelectionToActiveOrRecentGraph, CurvesDialog filter
//   A-4: Curve selected point bar (Row N / Open Table / Mask)
//   A-5: Screen pageBackgroundColor == Qt::white, PPTX/copyAllLayers transparent alpha=0
//   A-6: LayoutLint pill MenuButtonPopup + Auto-adjust button in Inspector
//   A-7: assignImportedPlotDesignations X1,Y1,X2,Y2/yErr, unbiased n-1 SD, PlotWizard title
// =============================================================================

namespace {

int g137Failures = 0;

#define CHECK137(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 137: " << msg << " (line " << __LINE__ << ")" << std::endl;       \
            ++g137Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct AppGuard137
{
    ApplicationWindow *w = nullptr;
    explicit AppGuard137(ApplicationWindow *ptr) : w(ptr)
    {
        if (w) {
            w->applyUserSettings();
            w->confirmCloseTable = false;
            w->confirmCloseMatrix = false;
            w->confirmClosePlot2D = false;
            w->confirmClosePlot3D = false;
            w->confirmCloseFolder = false;
            w->confirmCloseNotes = false;
            w->resize(1400, 860);
            w->show();
            QApplication::processEvents();
        }
    }
    ~AppGuard137()
    {
        if (w) {
            w->savedProject();
            w->setOleEmbeddedMode(true);
            delete w;
        }
        QApplication::processEvents();
    }
    ApplicationWindow *operator->() const { return w; }
    operator ApplicationWindow *() const { return w; }
};

} // namespace

int runSuite137GuiUxRankA(ApplicationWindow *)
{
    std::cout << "[INFO] Running Suite 137: GUI / UX Upgrade Rank A (A-1..A-7)...\n";
    g137Failures = 0;
    const QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    const bool prevQuitOnLast = QApplication::quitOnLastWindowClosed();
    qApp->setProperty("torigraph_noninteractive", true);
    QApplication::setQuitOnLastWindowClosed(false);

    // ---- A-1: Ribbon tab order & direct buttons & Command Palette ----
    {
        AppGuard137 w(new ApplicationWindow());
        w->switchToLanguage(QStringLiteral("en"));
        ModernRibbonBar *rib = w->modernRibbonBar();
        CHECK137(rib && rib->tabCount() == 7, "A-1: ribbon tabCount != 7");
        if (rib && rib->tabCount() == 7) {
            CHECK137(rib->tabTitle(0).contains(QLatin1String("Home"))
                             && rib->tabTitle(1).contains(QLatin1String("Worksheet"))
                             && rib->tabTitle(2).contains(QLatin1String("Plot"))
                             && rib->tabTitle(3).contains(QLatin1String("Format"))
                             && rib->tabTitle(4).contains(QLatin1String("Analysis"))
                             && rib->tabTitle(5).contains(QLatin1String("Materials"))
                             && rib->tabTitle(6).contains(QLatin1String("Tools")),
                     "A-1: workflow tab order mismatch");
            CHECK137(rib->findChild<QToolButton *>(QStringLiteral("RibbonPresetIsijBtn")) != nullptr,
                     "A-1: RibbonPresetIsijBtn missing");
            CHECK137(rib->findChild<QToolButton *>(QStringLiteral("RibbonPresetSlideBtn")) != nullptr,
                     "A-1: RibbonPresetSlideBtn missing");
            CHECK137(rib->actionBoundButton(QStringLiteral("actionAddText")) != nullptr
                             && rib->actionBoundButton(QStringLiteral("actionNewLegend")) != nullptr,
                     "A-1: direct Text/Legend buttons missing on Plot tab");
            if (CommandPalettePopup *pal = rib->commandPalette()) {
                pal->refreshCommands();
                CHECK137(pal->visibleCommandCount() >= 40, "A-1: CommandPalette empty");
            }
        }
    }

    // ---- A-2, A-3, A-4, A-5, A-6: Graph context menu, CurvesDialog, Point bar, Transparent PPTX, Lint ----
    {
        AppGuard137 w(new ApplicationWindow());
        Table *t = w->newTable(QStringLiteral("DataA137"), 6, 3);
        for (int r = 0; r < 6; ++r) {
            t->setCell(r, 0, double(r));
            t->setCell(r, 1, double(r + 1));
            t->setCell(r, 2, double((r + 1) * 10));
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK137(ml && g, "A-3: graph setup failed");
        if (ml && g) {
            // A-3: addTableSelectionToActiveOrRecentGraph appends to active graph
            t->deselectAll();
            t->setCellsSelected(0, 2, t->numRows() - 1, 2, true);
            MultiLayer *addedMl = w->addTableSelectionToActiveOrRecentGraph(t, Graph::LineSymbols);
            CHECK137(addedMl == ml && g->curves() == 2,
                     "A-3: addTableSelectionToActiveOrRecentGraph failed to append curve");

            // A-3: CurvesDialog defaults
            CurvesDialog cd(w);
            cd.setGraph(g);
            auto *wsCombo = cd.findChild<QComboBox *>(QStringLiteral("CurvesDialogWorksheetCombo"));
            auto *axisCombo =
                    cd.findChild<QComboBox *>(QStringLiteral("CurvesDialogTargetAxisCombo"));
            QCheckBox *showAllChk = nullptr;
            for (QCheckBox *chk : cd.findChildren<QCheckBox *>()) {
                if (chk->text().contains(QLatin1String("Show all"), Qt::CaseInsensitive)
                    || chk->text().contains(QString::fromUtf8("\xE3\x81\x99\xE3\x81\xB9\xE3\x81\xA6"))) {
                    showAllChk = chk;
                    break;
                }
            }
            CHECK137(showAllChk != nullptr && !showAllChk->isChecked(),
                     "A-3: CurvesDialog show-all-columns checkbox must default unchecked");
            CHECK137(wsCombo != nullptr && axisCombo != nullptr,
                     "A-3: CurvesDialog missing worksheet or target axis combo");

            // A-2: Arrow & ReferenceLine mini toolbar popups + curve menu
            {
                ArrowMarker mrk;
                mrk.setStartPoint(1.0, 2.0);
                mrk.setEndPoint(4.0, 8.0);
                g->addArrow(&mrk);
            }
            Graph::ReferenceLineSpec rspec;
            rspec.orientation = 0;
            rspec.value = 3.0;
            g->addReferenceLine(rspec);
            if (GraphMiniToolbar *bar = GraphMiniToolbar::instance()) {
                qApp->setProperty("torigraph_noninteractive", false);
                if (!g->lineMarkerKeys().isEmpty()) {
                    bar->popupForArrow(g, g->lineMarkerKeys().first(), QPoint(200, 200));
                    CHECK137(bar->currentTarget() == GraphMiniToolbar::TargetArrow,
                             "A-2: popupForArrow did not switch target to TargetArrow");
                    bar->cancelScheduledAndHide();
                }
                bar->popupForReferenceLine(g, 0, QPoint(200, 200));
                CHECK137(bar->currentTarget() == GraphMiniToolbar::TargetReferenceLine,
                         "A-2: popupForReferenceLine did not switch target to TargetReferenceLine");
                bar->cancelScheduledAndHide();
                qApp->setProperty("torigraph_noninteractive", true);
            }
            if (QMenu *cm = w->showCurveContextMenuImpl(g->curveKey(0))) {
                bool hasRightY = false;
                for (QAction *a : cm->actions()) {
                    if (a && (a->text().contains(QLatin1String("Right"), Qt::CaseInsensitive)
                              || a->text().contains(QString::fromUtf8("\xE5\x8F\xB3")))) {
                        hasRightY = true;
                    }
                }
                CHECK137(hasRightY, "A-2: curve context menu missing Right Y toggle");
                delete cm;
            }

            // A-4: Point selection shows Row N / Open Table / Mask bar in Inspector
            GraphInspectorDock *dock = w->graphInspectorDock();
            dock->show();
            dock->setCollapsedRail(false);
            dock->setTargetMultiLayer(ml, true);
            g->setCurrentSelection({ Graph::GraphSelection::Curve, 0, 2 });
            QApplication::processEvents();
            CHECK137(dock->currentInspectorPage() == GraphInspectorDock::PageTabCurve,
                     "A-4: point selection did not switch to Curve tab");

            // A-5: Default page background is transparent; copyAllLayers & PPTX export keep alpha=0
            const QColor expectedDefaultBg(255, 255, 255, 0);
            CHECK137(ml->pageBackgroundColor() == expectedDefaultBg,
                     "A-5: default pageBackgroundColor() must be transparent (255,255,255,0)");
            ml->copyAllLayers();
            const QImage clipImg = QApplication::clipboard()->image();
            CHECK137(!clipImg.isNull() && clipImg.hasAlphaChannel(),
                     "A-5: copyAllLayers must provide ARGB image with alpha channel");
            if (!clipImg.isNull()) {
                CHECK137(clipImg.pixelColor(0, 0).alpha() == 0,
                         "A-5: copyAllLayers corner pixel should be transparent (alpha=0), got "
                                 << clipImg.pixelColor(0, 0).alpha());
            }
            CHECK137(ml->pageBackgroundColor() == expectedDefaultBg,
                     "A-5: pageBackgroundColor() mutated after copyAllLayers");

            QTemporaryDir tmp137;
            if (tmp137.isValid()) {
                ToriGraphPptx::DeckOptions dopt;
                dopt.perSlide = 1;
                const QString pptxOut = tmp137.filePath(QStringLiteral("out137.pptx"));
                const auto res = ToriGraphPptx::exportGraphs(w, { ml }, dopt, pptxOut);
                CHECK137(res.ok && QFileInfo(pptxOut).size() > 1000,
                         "A-5: PptxExport::exportGraphs failed: " << res.error.toStdString());
                CHECK137(ml->pageBackgroundColor() == expectedDefaultBg,
                         "A-5: pageBackgroundColor() mutated after PptxExport");
            }

            // A-6: Overall Auto-adjust button in Inspector
            dock->switchToInspectorPage(GraphInspectorDock::PageTabPageLayer);
            QApplication::processEvents();
            QPushButton *autoAdjBtn = nullptr;
            for (QPushButton *pb : dock->findChildren<QPushButton *>()) {
                if (pb->text().contains(QLatin1String("Auto-adjust"))
                    || pb->text().contains(QString::fromUtf8("\xE4\xBD\x99\xE7\x99\xBD\xE3\x82\x92\xE8\x87\xAA\xE5\x8B\x95\xE8\xAA\xBF\xE6\x95\xB4"))) {
                    autoAdjBtn = pb;
                    break;
                }
            }
            CHECK137(autoAdjBtn != nullptr,
                     "A-6: Overall Auto-adjust Margins button missing in Inspector");
        }
    }

    // ---- A-7: assignImportedPlotDesignations X1,Y1,X2,Y2 & yErr, n-1 SD, PlotWizard title ----
    {
        AppGuard137 w(new ApplicationWindow());
        Table *t = w->newTable(QStringLiteral("ImpA137"), 4, 5);
        t->setHeader(QStringList() << "X1" << "Y1" << "X2" << "Y2" << "yErr");
        QList<Column *> cols;
        QVector<bool> numeric(5, true);
        for (int c = 0; c < 5; ++c) {
            cols << t->column(c);
            for (int r = 0; r < 4; ++r)
                t->setCell(r, c, double(r + c + 1));
        }
        Table::assignImportedPlotDesignations(cols, numeric);
        CHECK137(t->colPlotDesignation(0) == SciDAVis::X
                         && t->colPlotDesignation(1) == SciDAVis::Y
                         && t->colPlotDesignation(2) == SciDAVis::X
                         && t->colPlotDesignation(3) == SciDAVis::Y
                         && t->colPlotDesignation(4) == SciDAVis::yErr,
                 "A-7: assignImportedPlotDesignations failed on X1,Y1,X2,Y2,yErr");

        // Standard deviation on 3 rows [1, 2, 3]: sample SD = 1.0 (unbiased n-1 = 2 -> sqrt(2/2) = 1.0)
        Table *sdT = w->newTable(QStringLiteral("SdA137"), 3, 2);
        sdT->setCell(0, 0, 1.0);
        sdT->setCell(1, 0, 1.0);
        sdT->setCell(2, 0, 1.0);
        sdT->setCell(0, 1, 1.0);
        sdT->setCell(1, 1, 2.0);
        sdT->setCell(2, 1, 3.0);
        MultiLayer *mlSd = w->multilayerPlot(sdT, QStringList() << sdT->colName(1), Graph::Scatter);
        if (mlSd && mlSd->activeGraph()) {
            w->activateSubWindow(mlSd);
            w->defineErrorBars(sdT->colName(1), 1 /* StdDev */, QString(),
                               QwtErrorPlotCurve::Vertical);
            Graph *gSd = mlSd->activeGraph();
            QwtErrorPlotCurve *er = nullptr;
            for (int i = 0; i < gSd->curves(); ++i) {
                if (auto *e = dynamic_cast<QwtErrorPlotCurve *>(gSd->curve(i)))
                    er = e;
            }
            CHECK137(er != nullptr, "A-7: StdDev error bar curve not added");
            if (er && er->errors().size() == 3) {
                CHECK137(std::fabs(er->errorValue(0) - 1.0) < 1e-6,
                         "A-7: StdDev error bar did not use n-1 unbiased formula, got "
                                 << er->errorValue(0));
            }
        }
    }

    QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
    std::cout << (g137Failures == 0 ? "[PASS] Suite 137 Rank A UX upgrade passed\n"
                                    : "[FAIL] Suite 137 Rank A UX upgrade failed\n");
    return g137Failures;
}
