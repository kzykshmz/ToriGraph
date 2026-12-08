#include "ole_test_common.h"
#include "ExpDecayDialog.h"
#include "ExportDialog.h"
#include "GraphInspectorDock.h"
#include "ImportASCIIDialog.h"
#include "ModernRibbonAndHud.h"
#include "TextDialog.h"
#include "UndoHistoryDock.h"
#include "Workbook.h"

#include <QCheckBox>
#include <QComboBox>
#include <QKeySequence>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QToolButton>
#include <QTreeWidget>
#include <QWidget>

#include <cmath>
#include <iostream>

// =============================================================================
// Suite 138: GUI / UX Upgrade Rank B & C (B-1 .. B-5, C-1 .. C-4)
//   B-1: FitDialog custom pane collapsed, ExpDecayDialog "Exponential Fit" title
//   B-2: Inspector Overall font/export, Curve legend label sync, Legend visible/RefLine card, Tree Axes
//   B-3: UndoHistory tabified with Inspector, Ribbon header panel/minimize buttons
//   B-4: LayerDialog panel labels & hide inner axes options
//   B-5: ImportASCIIDialog table preview, encoding, single-workbook toggle
//   C-1..C-4: TextDialog opacity, ExportDialog comma-first & defer save, Workbook duplicateSheet, Ctrl+Shift+O
// =============================================================================

namespace {

int g138Failures = 0;

#define CHECK138(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 138: " << msg << " (line " << __LINE__ << ")" << std::endl;       \
            ++g138Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct AppGuard138
{
    ApplicationWindow *w = nullptr;
    explicit AppGuard138(ApplicationWindow *ptr) : w(ptr)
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
    ~AppGuard138()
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

int runSuite138GuiUxRankBC(ApplicationWindow *)
{
    std::cout << "[INFO] Running Suite 138: GUI / UX Upgrade Rank B & C (B-1..C-4)...\n";
    g138Failures = 0;
    const QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    const bool prevQuitOnLast = QApplication::quitOnLastWindowClosed();
    qApp->setProperty("torigraph_noninteractive", true);
    QApplication::setQuitOnLastWindowClosed(false);

    // ---- B-1, B-4, B-5, C-1, C-2: Dialog ergonomics ----
    {
        AppGuard138 w(new ApplicationWindow());
        w->switchToLanguage(QStringLiteral("en"));

        FitDialog fd(w);
        QPushButton *addExprBtn = nullptr;
        for (QPushButton *pb : fd.findChildren<QPushButton *>()) {
            if (pb->text().contains(QLatin1String("expression"), Qt::CaseInsensitive)) {
                addExprBtn = pb;
                break;
            }
        }
        CHECK138(addExprBtn != nullptr && !addExprBtn->isVisibleTo(&fd),
                 "B-1: FitDialog customEditPane must be collapsed/hidden by default");

        ExpDecayDialog ed1(1, w);
        CHECK138(ed1.windowTitle() == QLatin1String("Exponential Fit"),
                 "B-1: ExpDecayDialog windowTitle expected 'Exponential Fit', got '"
                         << ed1.windowTitle().toStdString() << "'");

        LayerDialog ld(w);
        auto *chkPanelLbl = ld.findChild<QCheckBox *>(QStringLiteral("layerPanelLabelsCheck"));
        auto *chkHideInner = ld.findChild<QCheckBox *>(QStringLiteral("layerHideInnerAxesCheck"));
        CHECK138(chkPanelLbl != nullptr && chkHideInner != nullptr,
                 "B-4: LayerDialog missing panel labels or hide inner axes checkbox");

        ImportASCIIDialog id(false, w);
        CHECK138(id.findChild<QWidget *>(QStringLiteral("ImportTablePreview")) != nullptr
                         && id.findChild<QComboBox *>(QStringLiteral("ImportEncodingCombo")) != nullptr
                         && id.findChild<QCheckBox *>(QStringLiteral("ImportSingleWorkbookCheck"))
                                    != nullptr,
                 "B-5: ImportASCIIDialog missing table preview, encoding, or single-workbook toggle");

        TextDialog td(TextDialog::TextMarker, w);
        QSpinBox *op = td.findChild<QSpinBox *>();
        CHECK138(op != nullptr && op->minimum() == 0 && op->maximum() == 100
                         && op->suffix() == QStringLiteral("%"),
                 "C-1: TextDialog opacity spinbox must accept 0..100%");

        ExportDialog xd(w);
        xd.setDeferSettingsSave(true);
        QComboBox *sepBox = nullptr;
        for (QComboBox *cb : xd.findChildren<QComboBox *>()) {
            if (cb->count() > 0 && cb->itemText(0).contains(QLatin1String("Comma"))) {
                sepBox = cb;
                break;
            }
        }
        CHECK138(sepBox != nullptr, "C-2: ExportDialog does not put Comma separator first");
    }

    // ---- B-2, B-3, C-3, C-4: Inspector controls, Tabified Docks, Workbook, Shortcuts ----
    {
        AppGuard138 w(new ApplicationWindow());
        Table *t = w->newTable(QStringLiteral("DataB138"), 5, 2);
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, double((r + 1) * 5));
        }

        // C-3: fillSelectionDown & WorkbookManager::duplicateSheet
        t->setCommand(1, QStringLiteral("col(\"1\") * 2"));
        t->deselectAll();
        t->setCellsSelected(0, 1, 4, 1, true);
        t->fillSelectionDown();
        CHECK138(t->column(1) && !t->column(1)->formula(0).isEmpty()
                         && !t->column(1)->formula(4).isEmpty(),
                 "C-3: fillSelectionDown failed to propagate formula");

        if (WorkbookManager *wm = WorkbookManager::instance(w)) {
            QString wbErr;
            const QString bk = wm->createBook(QStringLiteral("Book138"), 1, &wbErr);
            QList<Table *> sheets = wm->sheets(bk);
            Table *dup = (!sheets.isEmpty()) ? wm->duplicateSheet(sheets.first(), &wbErr) : nullptr;
            CHECK138(dup != nullptr && dup->numRows() == sheets.first()->numRows(),
                     "C-3: WorkbookManager::duplicateSheet failed: " << wbErr.toStdString());
        }

        MultiLayer *ml = w->multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK138(ml && g, "B-2: graph missing");
        if (ml && g) {
            GraphInspectorDock *dock = w->graphInspectorDock();
            dock->show();
            dock->setCollapsedRail(false);
            dock->setTargetMultiLayer(ml, true);
            QApplication::processEvents();

            QComboBox *overallFont = nullptr;
            for (QComboBox *cb : dock->findChildren<QComboBox *>()) {
                if (cb->findText(QStringLiteral("Arial"), Qt::MatchContains) >= 0) {
                    overallFont = cb;
                    break;
                }
            }
            QLineEdit *legLblEdit = nullptr;
            for (QLineEdit *le : dock->findChildren<QLineEdit *>()) {
                if (le->placeholderText().contains(QLatin1String("legend"), Qt::CaseInsensitive)
                    || le->placeholderText().contains(QString::fromUtf8("\xE5\x87\xA1\xE4\xBE\x8B"))) {
                    legLblEdit = le;
                    break;
                }
            }
            QCheckBox *legVisChk = nullptr;
            for (QCheckBox *chk : dock->findChildren<QCheckBox *>()) {
                if (chk->text().contains(QLatin1String("Show Legend"), Qt::CaseInsensitive)
                    || chk->text().contains(QString::fromUtf8("\xE5\x87\xA1\xE4\xBE\x8B\xE3\x82\x92\xE8\xA1\xA8\xE7\xA4\xBA"))) {
                    legVisChk = chk;
                    break;
                }
            }
            CHECK138(overallFont != nullptr && legLblEdit != nullptr && legVisChk != nullptr,
                     "B-2: missing upgraded Inspector controls");

            // Tree has Axes node
            bool foundAxesNode = false;
            if (QTreeWidget *tree = dock->objectTree()) {
                for (QTreeWidgetItemIterator it(tree); *it; ++it) {
                    if ((*it)->text(0) == QLatin1String("Axes")
                        || (*it)->text(0).contains(QString::fromUtf8("\xE8\xBB\xB8"))) {
                        foundAxesNode = true;
                        break;
                    }
                }
            }
            CHECK138(foundAxesNode, "B-2: Inspector object tree missing Axes node");

            // Curve legend label edit syncs back to graph legend
            g->setCurrentSelection({ Graph::GraphSelection::Curve, 0, -1 });
            QApplication::processEvents();
            if (legLblEdit) {
                legLblEdit->setText(QStringLiteral("CustomSeries138"));
                legLblEdit->setModified(true);
                emit legLblEdit->editingFinished();
                QApplication::processEvents();
                CHECK138(g->legend() && g->legend()->text().contains(QLatin1String("CustomSeries138")),
                         "B-2: editing Curve Legend Label did not sync to Graph Legend");
            }
        }

        // B-3: UndoHistory tabified with Inspector & Ribbon header toggle buttons
        CHECK138(w->undoHistoryDock() != nullptr
                         && w->tabifiedDockWidgets(w->graphInspectorDock())
                                    .contains(w->undoHistoryDock()),
                 "B-3: UndoHistoryDock must be tabified with GraphInspectorDock");

        ModernRibbonBar *rib = w->modernRibbonBar();
        if (rib) {
            CHECK138(rib->findChild<QToolButton *>(QStringLiteral("RibbonHeaderExplorerBtn")) != nullptr
                             && rib->findChild<QToolButton *>(QStringLiteral("RibbonHeaderLogBtn"))
                                        != nullptr
                             && rib->findChild<QToolButton *>(QStringLiteral("RibbonHeaderInspectorBtn"))
                                        != nullptr
                             && rib->findChild<QToolButton *>(QStringLiteral("RibbonHeaderMinimizeBtn"))
                                        != nullptr,
                     "B-3: Ribbon header compact panel/minimize buttons missing");
        }

        // C-4: Copy Graph OLE shortcut Ctrl+Shift+O
        QAction *copyOleAct = w->findChild<QAction *>(QStringLiteral("actionCopyGraphOle"));
        bool hasCtrlShiftO = false;
        if (copyOleAct) {
            for (const QKeySequence &ks : copyOleAct->shortcuts()) {
                if (ks == QKeySequence(QStringLiteral("Ctrl+Shift+O")))
                    hasCtrlShiftO = true;
            }
        }
        CHECK138(hasCtrlShiftO, "C-4: actionCopyGraphOle missing Ctrl+Shift+O shortcut");
    }

    QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
    std::cout << (g138Failures == 0 ? "[PASS] Suite 138 Rank B & C UX upgrade passed\n"
                                    : "[FAIL] Suite 138 Rank B & C UX upgrade failed\n");
    return g138Failures;
}
