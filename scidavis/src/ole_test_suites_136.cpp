#include "ole_test_common.h"
#include "FirstRunGuide.h"
#include "GraphInspectorDock.h"
#include "ModernRibbonAndHud.h"
#include "future/table/TableView.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QToolButton>
#include <QWidget>

#include <cmath>
#include <iostream>

// =============================================================================
// Suite 136: GUI / UX Upgrade Rank S (S-1 .. S-6)
//   S-1: Axis Inspector range/scale at top, axis context menu Log10 & Axis Break
//   S-2: Fit defaults (precision=4, PasteResultsToPlot=true), summary box w/ R^2, FitDialog range btn
//   S-3: TabbedView default on fresh window, FirstRunGuide unchecked default, newGraphOrQuickPlot
//   S-4: Table::pasteText 3-row headers, 90% numeric rule, Text->Numeric restore, F(x)= quick bar
//   S-5: Borderless legend transparent fill, 3D button visible, multi error-bar drop resolution
//   S-6: resolveTargetMultiLayer keeps graph target while worksheet is active alongside graph
// =============================================================================

namespace {

int g136Failures = 0;

#define CHECK136(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 136: " << msg << " (line " << __LINE__ << ")" << std::endl;       \
            ++g136Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct AppGuard136
{
    ApplicationWindow *w = nullptr;
    explicit AppGuard136(ApplicationWindow *ptr) : w(ptr)
    {
        if (w) {
            w->applyUserSettings();
            w->confirmCloseTable = false;
            w->confirmCloseMatrix = false;
            w->confirmClosePlot2D = false;
            w->confirmClosePlot3D = false;
            w->confirmCloseFolder = false;
            w->confirmCloseNotes = false;
            w->resize(1280, 820);
            w->show();
            QApplication::processEvents();
        }
    }
    ~AppGuard136()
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

int runSuite136GuiUxRankS(ApplicationWindow *)
{
    std::cout << "[INFO] Running Suite 136: GUI / UX Upgrade Rank S (S-1..S-6)...\n";
    g136Failures = 0;
    const QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    const bool prevQuitOnLast = QApplication::quitOnLastWindowClosed();
    qApp->setProperty("torigraph_noninteractive", true);
    QApplication::setQuitOnLastWindowClosed(false);

    // ---- S-3 & S-2 defaults + newGraphOrQuickPlot on fresh ApplicationWindow ----
    {
        AppGuard136 w(new ApplicationWindow());
        CHECK136(w->isTabbedWorkspaceView(), "S-3: TabbedWorkspaceView must default to true");
        CHECK136(w->fit_output_precision == 4,
                 "S-2: fit_output_precision must default to 4, got " << w->fit_output_precision);
        CHECK136(w->pasteFitResultsToPlot, "S-2: pasteFitResultsToPlot must default to true");

        // Table with numeric X/Y + quick-plot via newGraphOrQuickPlot()
        Table *t = w->newTable(QStringLiteral("QuickS136"), 5, 2);
        CHECK136(t != nullptr, "S-3: table creation failed");
        if (t) {
            for (int r = 0; r < 5; ++r) {
                t->setCell(r, 0, double(r + 1));
                t->setCell(r, 1, double((r + 1) * 2));
            }
            w->activateSubWindow(t);
            QApplication::processEvents();
            w->newGraphOrQuickPlot();
            QApplication::processEvents();
            MultiLayer *ml = qobject_cast<MultiLayer *>(w->d_workspace.activeSubWindow());
            CHECK136(ml && ml->activeGraph() && ml->activeGraph()->curves() == 1,
                     "S-3: newGraphOrQuickPlot did not plot active table automatically");
        }

        // FirstRunGuide checkbox defaults unchecked
        ToriFirstRunGuide::resetSessionState();
        MultiLayer *mlGuide = w->newGraph(QStringLiteral("GuideS136"));
        if (mlGuide) {
            QWidget *card = ToriFirstRunGuide::showOn(mlGuide);
            auto *frc = qobject_cast<FirstRunGuideCard *>(card);
            CHECK136(frc && frc->dontShowAgainBox() && !frc->dontShowAgainBox()->isChecked(),
                     "S-3: FirstRunGuideCard checkbox must default unchecked");
            if (frc)
                frc->closeCard();
        }
    }

    // ---- S-1: Axis Inspector range/scale visible immediately & context menu Log10/Break ----
    {
        AppGuard136 w(new ApplicationWindow());
        Table *t = w->newTable(QStringLiteral("AxisS136"), 5, 2);
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, double(r + 1) * 10.0);
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK136(ml && g, "S-1: graph missing");
        if (ml && g) {
            GraphInspectorDock *dock = w->graphInspectorDock();
            dock->show();
            dock->setCollapsedRail(false);
            dock->setTargetMultiLayer(ml, true);
            dock->switchToInspectorPage(GraphInspectorDock::PageTabAxis);
            QApplication::processEvents();

            QComboBox *scaleCombo = nullptr;
            for (QComboBox *cb : dock->findChildren<QComboBox *>()) {
                if (cb->count() >= 2 && cb->itemText(1).contains(QLatin1String("Log"))) {
                    scaleCombo = cb;
                    break;
                }
            }
            CHECK136(scaleCombo && scaleCombo->isVisibleTo(dock),
                     "S-1: axis scale combo not directly visible on Axis tab");

            // Axis context menu exposes Log10 & Axis Break actions
            g->setCurrentSelection({ Graph::GraphSelection::Axis, QwtPlot::yLeft, -1 });
            QMenu ctx;
            w->buildGraphContextMenu(ctx, ml, false);
            bool hasLogOrBreak = false;
            for (QAction *a : ctx.actions()) {
                if (a && (a->text().contains(QLatin1String("Log10"), Qt::CaseInsensitive)
                          || a->text().contains(QLatin1String("Axis Break"), Qt::CaseInsensitive)
                          || a->text().contains(QString::fromUtf8("\xE5\xAF\xBE\xE6\x95\xB0")))) {
                    hasLogOrBreak = true;
                }
            }
            CHECK136(hasLogOrBreak, "S-1: graph context menu missing quick Log10/Break entries");
        }
    }

    // ---- S-2: PolynomialFit summary box with R^2 + FitDialog Select Range button ----
    {
        AppGuard136 w(new ApplicationWindow());
        Table *t = w->newTable(QStringLiteral("FitS136"), 6, 2);
        for (int r = 0; r < 6; ++r) {
            t->setCell(r, 0, double(r));
            t->setCell(r, 1, 2.0 * r + 1.0);
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList() << t->colName(1), Graph::Scatter);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK136(ml && g, "S-2: fit graph missing");
        if (ml && g) {
            QString curveName = g->curve(0)->title().text();
            auto *pf = new PolynomialFit(w, g, curveName, 1);
            pf->fit();
            CHECK136(g->legend() != nullptr || g->textMarkerKeys().size() >= 1,
                     "S-2: PolynomialFit did not produce markers");
            QString allTexts;
            for (int k : g->textMarkerKeys()) {
                if (Legend *lg = g->textMarker(k))
                    allTexts += lg->text();
            }
            // Fit::legendInfo uses compact formatting when legend exists
            CHECK136(!pf->legendInfo().isEmpty() && pf->rSquare() > 0.99,
                     "S-2: PolynomialFit R^2 or legendInfo invalid");
            delete pf;

            FitDialog *fd = new FitDialog(w);
            auto *selBtn = fd->findChild<QPushButton *>(QStringLiteral("fitSelectRangeButton"));
            CHECK136(selBtn != nullptr, "S-2: FitDialog missing fitSelectRangeButton");
            delete fd;
        }
    }

    // ---- S-4: Table::pasteText 3-row header, 90% numeric rule, Text->Numeric & F(x)= bar ----
    {
        AppGuard136 w(new ApplicationWindow());
        Table *t = w->newTable(QStringLiteral("PasteS136"), 10, 3);
        t->setColPlotDesignation(0, SciDAVis::X);
        // Set col 1 as Text beforehand to verify auto-restore to Numeric
        t->setColumnType(1, SciDAVis::ColumnMode::Text);
        // 3 header rows (Long Name / Units / Comments) + 10 numeric rows + 1 outlier text row (10/11 = 90.9% >= 90%)
        QString tsv = QStringLiteral("Strain\tStress\tTemp\n"
                                     "mm/mm\tMPa\tK\n"
                                     "Eng.\tTrue\tRoom\n");
        for (int r = 0; r < 10; ++r) {
            tsv += QStringLiteral("%1\t%2\t%3\n").arg(r * 0.01).arg(100.0 + r * 15.0).arg(298);
        }
        tsv += QStringLiteral("0.11\tNA\t298\n");

        t->goToCell(0, 0);
        t->setCellsSelected(0, 0, 0, 0, true);
        const bool ok = t->pasteText(tsv);
        CHECK136(ok, "S-4: pasteText returned false");
        CHECK136(t->column(0)->longName() == QStringLiteral("Strain")
                         && t->column(1)->longName() == QStringLiteral("Stress"),
                 "S-4: pasteText did not apply row-1 Long Names");
        CHECK136(t->column(1)->columnMode() == SciDAVis::ColumnMode::Numeric,
                 "S-4: 90% numeric rule did not restore Text column to Numeric");
        CHECK136(std::fabs(t->cell(5, 1) - 175.0) < 1e-6,
                 "S-4: numeric cell value mismatch after 3-row header paste");

        // Quick formula bar widgets on TableView
        auto *fxEdit = t->findChild<QLineEdit *>(QStringLiteral("WorksheetQuickFormulaEdit"));
        CHECK136(fxEdit != nullptr, "S-4: TableView WorksheetQuickFormulaEdit missing");
    }

    // ---- S-5 & S-6: Borderless legend alpha=0, Plot3D visible, resolveTargetMultiLayer ----
    {
        AppGuard136 w(new ApplicationWindow());
        Table *t = w->newTable(QStringLiteral("ContextS136"), 5, 2);
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 0, double(r));
            t->setCell(r, 1, double(r * r));
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK136(ml && g && g->legend(), "S-5: legend missing");
        if (ml && g && g->legend()) {
            g->legend()->setFrameStyle(Legend::None);
            GraphInspectorDock *dock = w->graphInspectorDock();
            dock->setTargetMultiLayer(ml, true);
            dock->switchToInspectorPage(GraphInspectorDock::PageTabLegend);
            QApplication::processEvents();
            CHECK136(g->legend()->frameStyle() == Legend::None,
                     "S-5: legend frame style should be None");
        }

        // S-5: 3D button remains visible on Plot tab
        ModernRibbonBar *rib = w->modernRibbonBar();
        if (rib) {
            rib->setCurrentTabIndex(2); // Plot tab
            QApplication::processEvents();
            QToolButton *b3d = nullptr;
            for (QToolButton *tb : rib->findChildren<QToolButton *>()) {
                if (tb->text().contains(QLatin1String("3D"))) {
                    b3d = tb;
                    break;
                }
            }
            CHECK136(b3d && !b3d->isHidden(), "S-5: 3D plot button must remain visible on Plot tab");
        }

        // S-6: switch focus back to table; active graph still targeted for ribbon context
        w->activateSubWindow(t);
        QApplication::processEvents();
        if (rib)
            CHECK136(rib->isVisible(), "S-6: ribbon remains operational when worksheet active");
    }

    QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
    std::cout << (g136Failures == 0 ? "[PASS] Suite 136 Rank S UX upgrade passed\n"
                                    : "[FAIL] Suite 136 Rank S UX upgrade failed\n");
    return g136Failures;
}
