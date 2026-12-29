/***************************************************************************
    File                 : OriginStyleUiManager.cpp
    Project              : ToriGraph
    Description          : OriginPro 2021-compatible GUI mode lifecycle,
                           status bar, and active window synchronization
 ***************************************************************************/

#include "MenuDisposal.h"
#include "OriginStyleUiManager.h"
#include "OriginStyleSideRail.h"

#include "ApplicationWindow.h"
#include "Fit.h"
#include "Graph.h"
#include "Graph3D.h"
#include "I18nJapanese.h"
#include "Matrix.h"
#include "ModernRibbonAndHud.h"
#include "MultiLayer.h"
#include "MyWidget.h"
#include "Note.h"
#include "RecalcEngine.h"
#include "SafeModalDialog.h"
#include "Table.h"
#include "Workbook.h"
#include "core/column/Column.h"
#include "future/table/future_Table.h"

#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QHBoxLayout>
#include <QItemSelection>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMap>
#include <QMenu>
#include <QMenuBar>
#include <QPair>
#include <QPlainTextEdit>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QTableView>
#include <QTextEdit>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUndoStack>
#include <QVector>

#include <algorithm>
#include <cmath>
#include <mutex>

namespace {

void registerOriginUiTranslations()
{
    // All OriginStyleUiManager strings live in ja_dictionary.tsv (with OriginStyleUiManager
    // context where needed) to avoid context-free registerExtraTranslation collisions.
}

} // namespace

OriginStyleUiManager::OriginStyleUiManager(ApplicationWindow *app, QObject *parent)
    : QObject(parent), d_app(app)
{
    registerOriginUiTranslations();
}

OriginStyleUiManager::~OriginStyleUiManager()
{
    if (d_event_filter_installed && qApp) {
        qApp->removeEventFilter(this);
        d_event_filter_installed = false;
    }
    disconnectActiveWindowSignals();
    // Menus are parented to d_app (QWidget), so clean them up if manager is destroyed first.
    const QList<QPointer<QMenu> *> menus = {
        &d_menu_file,      &d_menu_edit,       &d_menu_view,        &d_menu_toolbars,
        &d_menu_data,      &d_menu_plot,       &d_menu_column,      &d_menu_worksheet,
        &d_menu_graph,     &d_menu_matrix,     &d_menu_format,      &d_menu_insert,
        &d_menu_analysis,  &d_menu_statistics, &d_menu_gadgets,     &d_menu_connectivity,
        &d_menu_tools,     &d_menu_preferences,&d_menu_window,      &d_menu_help,
        &d_menu_recalc
    };
    for (QPointer<QMenu> *m : menus) {
        if (m && *m) {
            (*m)->deleteLater();
            *m = nullptr;
        }
    }
}

OriginStyleUiManager::WindowKind OriginStyleUiManager::classifyWindow(const MyWidget *w)
{
    if (!w)
        return WindowKind::None;
    if (w->inherits("Table"))
        return WindowKind::Table;
    if (w->inherits("MultiLayer"))
        return WindowKind::Graph2D;
    if (w->inherits("Matrix"))
        return WindowKind::Matrix;
    if (w->inherits("Graph3D"))
        return WindowKind::Graph3D;
    if (w->inherits("Note"))
        return WindowKind::Note;
    return WindowKind::None;
}

void OriginStyleUiManager::ensureUiBuilt()
{
    if (d_built || !d_app)
        return;
    d_built = true;

    d_side_rail = new OriginStyleSideRail(d_app, d_app);
    d_app->addToolBar(Qt::LeftToolBarArea, d_side_rail);
    d_app->addToolBarBreak(Qt::LeftToolBarArea);
    d_side_rail->hide();

    buildOriginToolbars();
    buildOriginMenus();
    buildStatusBarWidgets();

    for (QToolBar *tb : originToolBars()) {
        if (tb) {
            d_toolbar_user_visible.insert(tb, tb != d_tb_torigraph);
            tb->hide();
        }
    }
    updateStatusBarVisibility(false);
}

void OriginStyleUiManager::buildStatusBarWidgets()
{
    if (!d_app || !d_app->statusBar())
        return;
    QStatusBar *sb = d_app->statusBar();

    d_status_target = new QLabel(sb);
    d_status_target->setObjectName(QStringLiteral("OriginStatusTargetLabel"));
    d_status_target->setAccessibleName(tr("Active Window Indicator"));
    d_status_target->setMinimumWidth(120);
    d_status_target->setStyleSheet(QStringLiteral(
            "QLabel#OriginStatusTargetLabel {"
            "  color: #1E293B; font-weight: 600; padding: 0 8px;"
            "  border-right: 1px solid #CBD5E1;"
            "}"));

    d_status_stats = new QLabel(sb);
    d_status_stats->setObjectName(QStringLiteral("OriginStatusStatsLabel"));
    d_status_stats->setAccessibleName(tr("Worksheet Selection Statistics"));
    d_status_stats->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    d_status_stats->setStyleSheet(QStringLiteral(
            "QLabel#OriginStatusStatsLabel {"
            "  color: #334155; padding: 0 10px;"
            "}"));

    d_status_coord = new QLabel(sb);
    d_status_coord->setObjectName(QStringLiteral("OriginStatusCoordLabel"));
    d_status_coord->setAccessibleName(tr("Cursor or Cell Coordinate"));
    d_status_coord->setMinimumWidth(110);
    d_status_coord->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    d_status_coord->setStyleSheet(QStringLiteral(
            "QLabel#OriginStatusCoordLabel {"
            "  color: #334155; padding: 0 8px; border-left: 1px solid #CBD5E1;"
            "}"));

    d_status_recalc_btn = new QToolButton(sb);
    d_status_recalc_btn->setObjectName(QStringLiteral("OriginStatusAutoRecalcBtn"));
    d_status_recalc_btn->setAccessibleName(tr("Auto Recalculate Indicator"));
    d_status_recalc_btn->setCheckable(true);
    d_status_recalc_btn->setAutoRaise(false);
    d_status_recalc_btn->setCursor(Qt::PointingHandCursor);
    d_status_recalc_btn->setFocusPolicy(Qt::TabFocus);
    d_status_recalc_btn->setContextMenuPolicy(Qt::CustomContextMenu);
    d_status_recalc_btn->setStyleSheet(QStringLiteral(
            "QToolButton#OriginStatusAutoRecalcBtn {"
            "  background-color: #E2E8F0; color: #334155; border: 1px solid #CBD5E1;"
            "  border-radius: 3px; padding: 1px 7px; font-size: 9.5pt; font-weight: 700;"
            "}"
            "QToolButton#OriginStatusAutoRecalcBtn:checked {"
            "  background-color: #DCFCE7; color: #166534; border: 1px solid #86EFAC;"
            "}"
            "QToolButton#OriginStatusAutoRecalcBtn:hover {"
            "  border: 1px solid #2563EB;"
            "}"));

    connect(d_status_recalc_btn, &QToolButton::clicked, this, [this]() {
        if (!d_app)
            return;
        RecalcManager *rm = RecalcManager::instance(d_app);
        if (rm && rm->hasDirtyLinks()) {
            d_app->recalculatePendingLinksNow();
        } else if (rm && rm->recalcMode() == RecalcManager::Auto) {
            d_app->setRecalcModeManual();
        } else {
            d_app->setRecalcModeAuto();
        }
        updateAutoRecalcIndicator();
    });
    connect(d_status_recalc_btn, &QToolButton::customContextMenuRequested, this,
            [this](const QPoint &pos) {
                if (!d_app || !d_status_recalc_btn)
                    return;
                QPointer<OriginStyleUiManager> self(this);
                SafeWidgetGuard<QMenu> menu{ QPointer<QMenu>(new QMenu(d_status_recalc_btn)) };
                if (!menu.ptr)
                    return;
                if (d_app->actionRecalcAuto)
                    menu.ptr->addAction(d_app->actionRecalcAuto);
                if (d_app->actionRecalcManual)
                    menu.ptr->addAction(d_app->actionRecalcManual);
                if (d_app->actionRecalcDisabled)
                    menu.ptr->addAction(d_app->actionRecalcDisabled);
                menu.ptr->addSeparator();
                if (d_app->actionRecalculateNow)
                    menu.ptr->addAction(d_app->actionRecalculateNow);
                d_app->syncRecalcMenuState();
                menu.ptr->exec(d_status_recalc_btn->mapToGlobal(pos));
                if (!self)
                    return;
                updateAutoRecalcIndicator();
            });

    sb->addWidget(d_status_target, 0);
    sb->addWidget(d_status_stats, 1);
    sb->addPermanentWidget(d_status_coord);
    sb->addPermanentWidget(d_status_recalc_btn);

    updateAutoRecalcIndicator();
}

void OriginStyleUiManager::updateStatusBarVisibility(bool showOrigin)
{
    if (!d_app || !d_app->statusBar())
        return;
    QStatusBar *sb = d_app->statusBar();

    if (d_status_target)
        d_status_target->setVisible(showOrigin);
    if (d_status_stats)
        d_status_stats->setVisible(showOrigin);
    if (d_status_coord)
        d_status_coord->setVisible(showOrigin && !d_status_coord->text().isEmpty());
    if (d_status_recalc_btn)
        d_status_recalc_btn->setVisible(showOrigin);

    if (d_app->d_status_info)
        d_app->d_status_info->setVisible(!showOrigin);

    if (showOrigin) {
        if (QToolButton *zoomBtn = sb->findChild<QToolButton *>(QStringLiteral("StatusBarPageZoomBtn")))
            zoomBtn->hide();
        if (QToolButton *fitBtn = sb->findChild<QToolButton *>(QStringLiteral("StatusBarFitWindowBtn")))
            fitBtn->hide();
    }
}

void OriginStyleUiManager::activate(MyWidget *activeWindow)
{
    if (!d_app)
        return;
    ensureUiBuilt();
    d_active = true;
    if (!d_event_filter_installed && qApp) {
        qApp->installEventFilter(this);
        d_event_filter_installed = true;
    }

    if (d_app->d_ribbon_toolbar)
        d_app->d_ribbon_toolbar->hide();

    QToolBar *legacyBars[] = {
        d_app->file_tools, d_app->edit_tools, d_app->table_tools,
        d_app->plot_tools, d_app->graph_tools, d_app->matrix_plot_tools,
        d_app->graph_3D_tools
    };
    for (QToolBar *tb : legacyBars) {
        if (tb)
            tb->hide();
    }

    if (d_side_rail) {
        d_side_rail->setVisible(true);
        d_side_rail->setRailActive(true);
        d_side_rail->syncDockStates();
    }

    d_programmatic_tb_vis = true;
    for (QToolBar *tb : originToolBars()) {
        if (tb)
            tb->setVisible(d_toolbar_user_visible.value(tb, tb != d_tb_torigraph));
    }
    d_programmatic_tb_vis = false;
    if (d_tb_standard)
        d_tb_standard->setMinimumWidth(0);
    if (d_narrow_col_tb_break && d_tb_column) {
        d_app->removeToolBarBreak(d_tb_column);
        d_narrow_col_tb_break = false;
    }
    updateResponsiveToolbarBreaks();
    QTimer::singleShot(0, this, [this]() {
        if (d_active)
            updateResponsiveToolbarBreaks();
    });

    updateStatusBarVisibility(true);
    updateForActiveWindow(activeWindow ? activeWindow : d_app->activeWindow());
}

void OriginStyleUiManager::deactivate()
{
    if (!d_app)
        return;
    d_active = false;
    if (d_event_filter_installed && qApp) {
        qApp->removeEventFilter(this);
        d_event_filter_installed = false;
    }
    disconnectActiveWindowSignals();
    restoreClassicShortcuts();

    if (!d_built)
        return;

    d_programmatic_tb_vis = true;
    for (QToolBar *tb : originToolBars()) {
        if (tb) {
            d_toolbar_user_visible.insert(tb, tb->isVisible());
            tb->hide();
        }
    }
    d_programmatic_tb_vis = false;
    if (d_tb_standard)
        d_tb_standard->setMinimumWidth(0);
    if (d_narrow_col_tb_break && d_tb_column) {
        d_app->removeToolBarBreak(d_tb_column);
        d_narrow_col_tb_break = false;
    }
    if (d_side_rail) {
        d_side_rail->setRailActive(false);
        d_side_rail->hide();
    }

    updateStatusBarVisibility(false);

    // The Origin Window menu still shows the classic windowsMenu actions. While it does,
    // windowsMenuAboutToShow() cannot delete them (they look shared) and they pile up as
    // children of windowsMenu at every style switch (R5M-01).
    if (d_menu_window)
        MenuDisposal::clearDeferred(d_menu_window);

    if (d_app->d_ribbon_toolbar)
        d_app->d_ribbon_toolbar->show();

    // Restore shared classic/ribbon actions that OriginStyleMenus may have disabled
    // for the previous Origin-mode window before classic customMenu(aw) runs.
    for (QAction *sharedAct : { d_app->actionCopyGraphFormat, d_app->actionPasteGraphFormat,
                                d_app->actionFormatPainter, d_app->actionCopyGraphOle,
                                d_app->actionBatchPlot, d_app->actionUnzoom,
                                d_app->actionCopyWindow, d_app->actionShowColStatistics,
                                d_app->actionShowRowStatistics, d_app->actionSaveNote,
                                d_app->actionReimportData, d_app->actionCloseWindow }) {
        if (sharedAct)
            sharedAct->setEnabled(true);
    }
    if (d_app->pasteFormatSpecialMenu)
        d_app->pasteFormatSpecialMenu->setEnabled(true);

    MyWidget *aw = d_app->activeWindow();
    d_app->customMenu(aw);
    d_app->customToolBars(aw);
    if (d_app->d_modern_ribbon) {
        d_app->d_modern_ribbon->syncCheckableStates();
        d_app->d_modern_ribbon->updateStatusBarZoomIndicator(qobject_cast<MultiLayer *>(aw));
    }
}

void OriginStyleUiManager::updateForActiveWindow(MyWidget *w)
{
    if (!d_app || !d_active)
        return;
    ensureUiBuilt();

    connectActiveWindowSignals(w);
    rebuildMenusForWindow(w);
    updateToolbarsForWindow(w);
    syncFormatToolbarFromSelection();
    updateStatusBarTargetText(w);
    updateAutoRecalcIndicator();
    if (d_side_rail)
        d_side_rail->syncDockStates();

    if (Table *tbl = qobject_cast<Table *>(w)) {
        refreshWorksheetSelectionInfo(tbl);
    } else if (MultiLayer *ml = qobject_cast<MultiLayer *>(w)) {
        updateWorksheetSelectionStats(0, 0.0, 0.0, 0.0,
                                      ml->pageViewMode()
                                              ? tr("Zoom: %1%").arg(qRound(ml->pageZoom() * 100.0))
                                              : QString());
    } else {
        updateWorksheetSelectionStats(0, 0.0, 0.0, 0.0, QString());
    }
}

void OriginStyleUiManager::disconnectActiveWindowSignals()
{
    for (const QMetaObject::Connection &c : d_active_conns)
        QObject::disconnect(c);
    d_active_conns.clear();
    d_bound_window.clear();
}

void OriginStyleUiManager::connectActiveWindowSignals(MyWidget *w)
{
    if (d_bound_window.data() == w && !d_active_conns.isEmpty())
        return;
    disconnectActiveWindowSignals();
    if (!w)
        return;
    d_bound_window = w;

    if (MultiLayer *ml = qobject_cast<MultiLayer *>(w)) {
        d_active_conns << connect(ml, &MultiLayer::selectionChanged, this,
                                  [this](MultiLayer *, Graph *, const Graph::GraphSelection &) {
                                      if (d_active) {
                                          syncFormatToolbarFromSelection();
                                          updateStatusBarTargetText(d_bound_window.data());
                                      }
                                  });
        d_active_conns << connect(ml, &MultiLayer::activeLayerChanged, this, [this](Graph *) {
            if (d_active) {
                syncFormatToolbarFromSelection();
                updateStatusBarTargetText(d_bound_window.data());
            }
        });
        QPointer<MultiLayer> mlGuard(ml);
        d_active_conns << connect(ml, &MultiLayer::modifiedPlot, this, [this, mlGuard]() {
            if (!d_active)
                return;
            if (mlGuard && d_bound_window.data() == mlGuard) {
                for (Graph *g : mlGuard->layersList()) {
                    if (!g)
                        continue;
                    if (QMetaObject::Connection c = connect(
                                g, &Graph::cursorInfo, this,
                                &OriginStyleUiManager::onGraphCursorInfo, Qt::UniqueConnection)) {
                        d_active_conns << c;
                    }
                }
            }
            syncFormatToolbarFromSelection();
            updateStatusBarTargetText(d_bound_window.data());
        });
        d_active_conns << connect(ml, &MultiLayer::pageZoomChanged, this, [this, mlGuard](double z) {
            if (d_active && d_status_coord && mlGuard && d_bound_window.data() == mlGuard)
                d_status_coord->setText(tr("Zoom: %1%").arg(qRound(z * 100.0)));
        });
        for (Graph *g : ml->layersList()) {
            if (!g)
                continue;
            d_active_conns << connect(g, &Graph::cursorInfo, this,
                                      &OriginStyleUiManager::onGraphCursorInfo,
                                      Qt::UniqueConnection);
        }
    } else if (Table *tbl = qobject_cast<Table *>(w)) {
        QPointer<Table> tblGuard(tbl);
        d_active_conns << connect(tbl, &TableView::selectionStatsChanged, this,
                                  [this, tblGuard](const QString &) {
                                      if (d_active && tblGuard && d_bound_window.data() == tblGuard)
                                          refreshWorksheetSelectionInfo(tblGuard.data());
                                  });
        d_active_conns << connect(tbl, &Table::modifiedData, this,
                                  [this, tblGuard](Table *, const QString &) {
                                      if (d_active && tblGuard && d_bound_window.data() == tblGuard)
                                          scheduleWorksheetRefresh(tblGuard.data());
                                  });
        d_active_conns << connect(tbl, &MyWidget::modifiedWindow, this,
                                  [this, tblGuard](MyWidget *) {
                                      if (d_active && tblGuard && d_bound_window.data() == tblGuard)
                                          syncFormatToolbarFromSelection();
                                  });
        d_active_conns << connect(qApp, &QApplication::focusChanged, this,
                                  [this, tblGuard](QWidget *oldW, QWidget *nowW) {
                                      if (!d_active || !tblGuard || d_bound_window.data() != tblGuard)
                                          return;
                                      if ((oldW && tblGuard->isAncestorOf(oldW))
                                          || (nowW && tblGuard->isAncestorOf(nowW))) {
                                          syncFormatToolbarFromSelection();
                                      }
                                  });
        if (tbl->d_future_table) {
            if (QUndoStack *stack = tbl->d_future_table->undoStack()) {
                d_active_conns << connect(stack, &QUndoStack::indexChanged, this,
                                          [this, tblGuard](int) {
                                              if (d_active && tblGuard
                                                  && d_bound_window.data() == tblGuard) {
                                                  syncFormatToolbarFromSelection();
                                              }
                                          });
            }
            auto refreshSlot = [this, tblGuard]() {
                if (d_active && tblGuard && d_bound_window.data() == tblGuard)
                    scheduleWorksheetRefresh(tblGuard.data());
            };
            d_active_conns << connect(tbl->d_future_table, &future::Table::dataChanged, this,
                                      [refreshSlot](int, int, int, int) { refreshSlot(); });
            d_active_conns << connect(tbl->d_future_table, &future::Table::columnsInserted, this,
                                      [refreshSlot](int, int) { refreshSlot(); });
            d_active_conns << connect(tbl->d_future_table, &future::Table::columnsReplaced, this,
                                      [refreshSlot](int, int) { refreshSlot(); });
            d_active_conns << connect(tbl->d_future_table, &future::Table::columnsRemoved, this,
                                      [refreshSlot](int, int) { refreshSlot(); });
            d_active_conns << connect(tbl->d_future_table, &future::Table::rowsInserted, this,
                                      [refreshSlot](int, int) { refreshSlot(); });
            d_active_conns << connect(tbl->d_future_table, &future::Table::rowsRemoved, this,
                                      [refreshSlot](int, int) { refreshSlot(); });
            d_active_conns << connect(tbl->d_future_table, &future::Table::aspectDescriptionChanged,
                                      this, [refreshSlot](const AbstractAspect *) { refreshSlot(); });
        }
        if (QTableView *tv = tbl->findChild<QTableView *>()) {
            if (QItemSelectionModel *sm = tv->selectionModel()) {
                d_active_conns << connect(
                        sm, &QItemSelectionModel::currentChanged, this,
                        [this, tblGuard](const QModelIndex &, const QModelIndex &) {
                            if (d_active && tblGuard && d_bound_window.data() == tblGuard)
                                refreshWorksheetSelectionInfo(tblGuard.data());
                        });
                d_active_conns << connect(
                        sm, &QItemSelectionModel::selectionChanged, this,
                        [this, tblGuard](const QItemSelection &, const QItemSelection &) {
                            if (d_active && tblGuard && d_bound_window.data() == tblGuard) {
                                refreshWorksheetSelectionInfo(tblGuard.data());
                                updateToolbarsForWindow(tblGuard.data());
                            }
                        });
            }
        }
    }
}

void OriginStyleUiManager::updateStatusBarTargetText(MyWidget *w)
{
    if (!d_status_target)
        return;
    if (!w) {
        d_status_target->setText(tr("Ready"));
        return;
    }
    if (Table *tbl = qobject_cast<Table *>(w)) {
        WorkbookManager *wb = d_app ? WorkbookManager::existing(d_app) : nullptr;
        const QString book = wb ? wb->bookOf(tbl) : QString();
        const QString bookLabel = !book.isEmpty() ? book : tbl->name();
        const QString sheet = WorkbookManager::effectiveSheetDisplayLabel(d_app, tbl);
        d_status_target->setText(QStringLiteral("[%1]%2!").arg(bookLabel, sheet));
    } else if (MultiLayer *ml = qobject_cast<MultiLayer *>(w)) {
        Graph *ag = ml->activeGraph();
        const int idx = ag ? (ml->layersList().indexOf(ag) + 1) : 1;
        d_status_target->setText(tr("%1 (Layer %2)").arg(ml->name()).arg(qMax(1, idx)));
    } else if (Matrix *mat = qobject_cast<Matrix *>(w)) {
        d_status_target->setText(tr("%1 (%2 × %3)")
                                         .arg(mat->name())
                                         .arg(mat->numRows())
                                         .arg(mat->numCols()));
    } else {
        d_status_target->setText(w->name());
    }
}

void OriginStyleUiManager::scheduleWorksheetRefresh(Table *tbl)
{
    if (!tbl || d_stats_refresh_pending)
        return;
    d_stats_refresh_pending = true;
    QPointer<Table> tblGuard(tbl);
    QTimer::singleShot(0, this, [this, tblGuard]() {
        d_stats_refresh_pending = false;
        if (!d_active || !tblGuard || d_bound_window.data() != tblGuard)
            return;
        updateStatusBarTargetText(tblGuard.data());
        refreshWorksheetSelectionInfo(tblGuard.data());
        updateToolbarsForWindow(tblGuard.data());
    });
}

void OriginStyleUiManager::refreshWorksheetSelectionInfo(Table *tbl)
{
    if (!tbl || !tbl->d_future_table) {
        updateWorksheetSelectionStats(0, 0.0, 0.0, 0.0, QString());
        return;
    }

    int curRow = -1, curCol = -1;
    tbl->getCurrentCell(&curRow, &curCol);
    const QString coordText = (curRow >= 0 && curCol >= 0 && curCol < tbl->numCols())
            ? QStringLiteral("R%1C%2").arg(curRow + 1).arg(curCol + 1)
            : QStringLiteral("R1C1");

    auto accumulateColumn = [](const Column *colPtr, int rStart, int rEnd, int &numCount,
                               double &sum, double &mean, double &m2) {
        if (!colPtr || colPtr->columnMode() != SciDAVis::ColumnMode::Numeric)
            return;
        const int maxColRow = colPtr->rowCount() - 1;
        if (maxColRow < 0)
            return;
        const int first = qMax(0, rStart);
        const int last = qMin(rEnd, maxColRow);
        for (int r = first; r <= last; ++r) {
            if (colPtr->isInvalid(r) || colPtr->isMasked(r))
                continue;
            const double v = colPtr->valueAt(r);
            if (!std::isfinite(v))
                continue;
            ++numCount;
            sum += v;
            const double delta = v - mean;
            mean += delta / numCount;
            m2 += delta * (v - mean);
        }
    };

    QTableView *tv = tbl->findChild<QTableView *>();
    QItemSelectionModel *sm = tv ? tv->selectionModel() : nullptr;
    if (!sm || !sm->hasSelection()) {
        updateWorksheetSelectionStats(0, 0.0, 0.0, 0.0, coordText);
        return;
    }

    const QItemSelection sel = sm->selection();
    const int nCols = tbl->numCols();
    const int nRows = tbl->numRows();
    int totalSelectedCells = 0;
    int numCount = 0;
    double sum = 0.0;
    double mean = 0.0;
    double m2 = 0.0;

    // Avoid double-counting overlapping selection ranges per column/row.
    QMap<int, QVector<QPair<int, int>>> colRanges;
    for (const QItemSelectionRange &rng : sel) {
        if (!rng.isValid())
            continue;
        const int c0 = qMax(0, rng.left());
        const int c1 = qMin(nCols - 1, rng.right());
        const int r0 = qMax(0, rng.top());
        const int r1 = qMin(nRows - 1, rng.bottom());
        if (c0 > c1 || r0 > r1)
            continue;
        for (int c = c0; c <= c1; ++c)
            colRanges[c].append(qMakePair(r0, r1));
    }

    for (auto it = colRanges.begin(); it != colRanges.end(); ++it) {
        auto &ivs = it.value();
        std::sort(ivs.begin(), ivs.end(), [](const QPair<int, int> &a, const QPair<int, int> &b) {
            return a.first < b.first;
        });
        QVector<QPair<int, int>> merged;
        for (const auto &iv : ivs) {
            if (!merged.isEmpty() && iv.first <= merged.last().second + 1)
                merged.last().second = qMax(merged.last().second, iv.second);
            else
                merged.append(iv);
        }
        const Column *colPtr = tbl->column(it.key());
        for (const auto &iv : merged) {
            totalSelectedCells += (iv.second - iv.first + 1);
            accumulateColumn(colPtr, iv.first, iv.second, numCount, sum, mean, m2);
        }
    }

    const bool hasColumnSelection = !sm->selectedColumns().isEmpty();
    if (totalSelectedCells < 1 || numCount == 0 || (totalSelectedCells < 2 && !hasColumnSelection)) {
        updateWorksheetSelectionStats(0, 0.0, 0.0, 0.0, coordText);
        return;
    }

    const double sd = (numCount > 1) ? std::sqrt(qMax(0.0, m2 / (numCount - 1))) : 0.0;
    updateWorksheetSelectionStats(numCount, mean, sum, sd, coordText);
}

void OriginStyleUiManager::updateWorksheetSelectionStats(int count, double mean, double sum,
                                                         double sd, const QString &coordText)
{
    if (d_status_stats) {
        if (count <= 0) {
            d_status_stats->clear();
        } else if (count == 1) {
            const QLocale loc;
            d_status_stats->setText(tr("Mean = %1   Sum = %2   Count = 1")
                                            .arg(loc.toString(mean, 'g', 5),
                                                 loc.toString(sum, 'g', 5)));
        } else {
            const QLocale loc;
            d_status_stats->setText(tr("Mean = %1   Sum = %2   SD = %3   Count = %4")
                                            .arg(loc.toString(mean, 'g', Fit::digitsForError(mean, sd, 5)),
                                                 loc.toString(sum, 'g', Fit::digitsForError(sum, sd, 5)),
                                                 loc.toString(sd, 'g', 5))
                                            .arg(count));
        }
    }
    if (d_status_coord) {
        d_status_coord->setText(coordText);
        d_status_coord->setVisible(d_active && !coordText.isEmpty());
    }
}

void OriginStyleUiManager::updateAutoRecalcIndicator()
{
    if (!d_status_recalc_btn || !d_app)
        return;
    RecalcManager *rm = RecalcManager::existing(d_app);
    const bool isAuto = !rm || (rm->recalcMode() == RecalcManager::Auto);
    const bool hasDirty = rm && rm->hasDirtyLinks();
    // The active worksheet may keep automatic recalculation off in Auto mode (formulas imported
    // from Origin wait with the file's values, R6I-02); say so instead of a plain "ON".
    const Table *activeTable = qobject_cast<Table *>(d_app->activeWindow());
    const bool sheetOff = isAuto && activeTable && !activeTable->autoRecalcFormulas();
    {
        QSignalBlocker b(d_status_recalc_btn);
        d_status_recalc_btn->setChecked(isAuto);
    }
    if (sheetOff && !hasDirty) {
        d_status_recalc_btn->setText(tr("AU: ON (sheet OFF)"));
        d_status_recalc_btn->setToolTip(
                tr("Auto Recalculate is ON, but this worksheet keeps it off (its formulas were "
                   "imported from Origin with the file's values). Use Recalculate Now to "
                   "evaluate them."));
    } else if (hasDirty) {
        d_status_recalc_btn->setText(isAuto ? tr("AU: ON *") : tr("AU: OFF *"));
        d_status_recalc_btn->setToolTip(
                tr("Pending recalculation links exist — click to recalculate now"));
    } else {
        d_status_recalc_btn->setText(isAuto ? tr("AU: ON") : tr("AU: OFF"));
        d_status_recalc_btn->setToolTip(
                isAuto ? tr("Auto Recalculate is ON (click to switch to Manual, right-click for options)")
                       : tr("Auto Recalculate is OFF (click to switch to Auto, right-click for options)"));
    }
}

void OriginStyleUiManager::retranslateUi()
{
    if (!d_built)
        return;
    if (d_side_rail)
        d_side_rail->retranslateUi();
    retranslateOriginMenus();
    if (d_status_target)
        d_status_target->setAccessibleName(tr("Active Window Indicator"));
    if (d_status_stats)
        d_status_stats->setAccessibleName(tr("Worksheet Selection Statistics"));
    if (d_status_coord)
        d_status_coord->setAccessibleName(tr("Cursor or Cell Coordinate"));
    if (d_status_recalc_btn)
        d_status_recalc_btn->setAccessibleName(tr("Auto Recalculate Indicator"));
    updateAutoRecalcIndicator();
    if (d_active && d_app)
        updateForActiveWindow(d_app->activeWindow());
}

void OriginStyleUiManager::reapplyOriginShortcuts()
{
    if (!d_active || !d_app)
        return;
    MyWidget *aw = d_app->activeWindow();
    syncOriginShortcutsForWindow(classifyWindow(aw));
    updateToolbarsForWindow(aw);
    refreshOriginMenuGeometries();
}

bool OriginStyleUiManager::eventFilter(QObject *watched, QEvent *event)
{
    if (!d_active || !d_app || !event)
        return QObject::eventFilter(watched, event);

    const QEvent::Type et = event->type();
    if (watched == d_app.data() && (et == QEvent::Resize || et == QEvent::Show))
        updateResponsiveToolbarBreaks();
    if (et == QEvent::ShortcutOverride) {
        auto *ke = static_cast<QKeyEvent *>(event);
        const int key = ke->key();
        if (ke->modifiers() == Qt::NoModifier
            && (key == Qt::Key_2 || key == Qt::Key_3 || key == Qt::Key_4 || key == Qt::Key_6)) {
            QWidget *fw = QApplication::focusWidget();
            const bool inInput = QApplication::activeModalWidget()
                    || QApplication::activePopupWidget()
                    || (fw
                        && (qobject_cast<QLineEdit *>(fw) != nullptr
                            || qobject_cast<QTextEdit *>(fw) != nullptr
                            || qobject_cast<QPlainTextEdit *>(fw) != nullptr
                            || qobject_cast<QAbstractSpinBox *>(fw) != nullptr));
            if (inInput) {
                ke->accept();
                return true;
            }
        }
    }
    if ((et == QEvent::ShortcutOverride || et == QEvent::KeyPress)
        && !QApplication::activeModalWidget() && !QApplication::activePopupWidget()) {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (ke->modifiers() == Qt::ControlModifier
            && (ke->key() == Qt::Key_T || ke->key() == Qt::Key_D)) {
            if (Table *tbl = qobject_cast<Table *>(d_app->activeWindow())) {
                QWidget *fw = QApplication::focusWidget();
                QWidget *ww = qobject_cast<QWidget *>(watched);
                const bool inTable = (fw && (fw == tbl || tbl->isAncestorOf(fw)))
                        || (ww && (ww == tbl || tbl->isAncestorOf(ww)));
                const bool inTextEditor = fw
                        && (qobject_cast<QLineEdit *>(fw) != nullptr
                            || qobject_cast<QTextEdit *>(fw) != nullptr
                            || qobject_cast<QPlainTextEdit *>(fw) != nullptr);
                if (inTable && !inTextEditor) {
                    if (ke->key() == Qt::Key_T && tbl->d_future_table) {
                        if (et == QEvent::ShortcutOverride) {
                            ke->accept();
                            return true;
                        }
                        tbl->d_future_table->pasteIntoSelectionTransposed();
                        ke->accept();
                        return true;
                    }
                    if (ke->key() == Qt::Key_D) {
                        if (et == QEvent::ShortcutOverride) {
                            ke->accept();
                            return true;
                        }
                        tbl->addColByUser();
                        ke->accept();
                        return true;
                    }
                }
            }
        }
    }
    return QObject::eventFilter(watched, event);
}

QList<QToolBar *> OriginStyleUiManager::originToolBars() const
{
    QList<QToolBar *> list;
    for (QToolBar *tb : { d_tb_standard, d_tb_column, d_tb_format, d_tb_tools, d_tb_2dgraphs,
                          d_tb_graph, d_tb_object_edit, d_tb_torigraph }) {
        if (tb)
            list.append(tb);
    }
    return list;
}

void OriginStyleUiManager::syncToolbarUserVisibilityFromWidgets()
{
    for (QToolBar *tb : originToolBars()) {
        if (tb)
            d_toolbar_user_visible.insert(tb, tb->isVisible());
    }
    if (d_active) {
        if (d_tb_standard)
            d_tb_standard->setMinimumWidth(0);
        updateResponsiveToolbarBreaks();
        QTimer::singleShot(0, this, [this]() {
            if (d_active)
                updateResponsiveToolbarBreaks();
        });
    }
}

void OriginStyleUiManager::onGraphToolStatusText(const QString &txt)
{
    if (!d_active || !d_status_stats)
        return;
    d_status_stats->setText(txt);
    d_status_stats->setVisible(true);
}

void OriginStyleUiManager::onGraphCursorInfo(const QString &txt)
{
    if (d_active && d_status_coord) {
        d_status_coord->setText(txt);
        d_status_coord->setVisible(!txt.isEmpty());
    }
}
