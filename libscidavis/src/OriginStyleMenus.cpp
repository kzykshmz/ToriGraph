/***************************************************************************
    File                 : OriginStyleMenus.cpp
    Project              : ToriGraph
    Description          : Context-sensitive OriginPro 2021 menu bar builder
                           using persistent QMenu instances and live ApplicationWindow actions
 ***************************************************************************/

#include "OriginStyleUiManager.h"
#include "OriginStyleSideRail.h"

#include "ApplicationWindow.h"
#include "ExtraPlotTypes.h"
#include "Graph.h"
#include "Graph3D.h"
#include "GraphInspectorDock.h"
#include "IconLoader.h"
#include "Matrix.h"
#include "ModernUiTheme.h"
#include "MultiLayer.h"
#include "MyWidget.h"
#include "Note.h"
#include "SettingsTransfer.h"
#include "Table.h"
#include "UserAssist.h"
#include "Workbook.h"
#include "future/matrix/future_Matrix.h"
#include "future/table/future_Table.h"

#include <QAction>
#include <QFileDialog>
#include <QFileInfo>
#include <QMenu>
#include <QMenuBar>
#include <QToolBar>

void OriginStyleUiManager::buildOriginMenus()
{
    if (!d_app)
        return;

    auto makeMenu = [this](QPointer<QMenu> &slot, const QString &objName, const QString &title) {
        if (!slot) {
            slot = new QMenu(title, d_app);
            slot->setObjectName(objName);
            slot->setFont(d_app->appFont);
        }
    };

    makeMenu(d_menu_file, QStringLiteral("OriginMenu_File"), tr("&File"));
    makeMenu(d_menu_edit, QStringLiteral("OriginMenu_Edit"), tr("&Edit"));
    makeMenu(d_menu_view, QStringLiteral("OriginMenu_View"), tr("&View"));
    makeMenu(d_menu_toolbars, QStringLiteral("OriginMenu_Toolbars"), tr("&Toolbars"));
    makeMenu(d_menu_data, QStringLiteral("OriginMenu_Data"), tr("&Data"));
    makeMenu(d_menu_plot, QStringLiteral("OriginMenu_Plot"), tr("&Plot"));
    makeMenu(d_menu_column, QStringLiteral("OriginMenu_Column"), tr("&Column"));
    makeMenu(d_menu_worksheet, QStringLiteral("OriginMenu_Worksheet"), tr("Wor&ksheet"));
    makeMenu(d_menu_graph, QStringLiteral("OriginMenu_Graph"), tr("&Graph"));
    makeMenu(d_menu_matrix, QStringLiteral("OriginMenu_Matrix"), tr("&Matrix"));
    makeMenu(d_menu_format, QStringLiteral("OriginMenu_Format"), tr("F&ormat"));
    makeMenu(d_menu_insert, QStringLiteral("OriginMenu_Insert"), tr("&Insert"));
    makeMenu(d_menu_analysis, QStringLiteral("OriginMenu_Analysis"), tr("&Analysis"));
    makeMenu(d_menu_statistics, QStringLiteral("OriginMenu_Statistics"), tr("&Statistics"));
    makeMenu(d_menu_gadgets, QStringLiteral("OriginMenu_Gadgets"), tr("Gadgets"));
    makeMenu(d_menu_tools, QStringLiteral("OriginMenu_Tools"), tr("&Tools"));
    makeMenu(d_menu_preferences, QStringLiteral("OriginMenu_Preferences"), tr("P&references"));
    makeMenu(d_menu_window, QStringLiteral("OriginMenu_Window"), tr("&Window"));
    makeMenu(d_menu_help, QStringLiteral("OriginMenu_Help"), tr("&Help"));
    makeMenu(d_menu_recalc, QStringLiteral("OriginMenu_Recalculation"), tr("&Recalculation"));

    if (d_menu_recalc) {
        auto syncOriginRecalcMenu = [this]() {
            if (!d_app || !d_menu_recalc)
                return;
            d_app->syncRecalcMenuState();
            d_menu_recalc->clear();
            if (!d_app->recalcMenu)
                return;
            for (QAction *a : d_app->recalcMenu->actions()) {
                if (a && a == d_app->actionManageDialogThemes)
                    continue;
                d_menu_recalc->addAction(a);
            }
            const QList<QAction *> acts = d_menu_recalc->actions();
            if (!acts.isEmpty() && acts.last() && acts.last()->isSeparator())
                d_menu_recalc->removeAction(acts.last());
        };
        connect(d_menu_recalc, &QMenu::aboutToShow, this, syncOriginRecalcMenu);
        syncOriginRecalcMenu();
    }

    // Persistent helper actions owned by OriginStyleUiManager
    d_act_import_opj = new QAction(IconLoader::duotoneIcon(QStringLiteral("import-opj"), 16, false),
                                   tr("Import Origin Project (.opj/.opju)..."), this);
    d_act_import_opj->setObjectName(QStringLiteral("OriginActImportOpj"));
    connect(d_act_import_opj, &QAction::triggered, this, [this]() {
        if (!d_app || ApplicationWindow::isNonInteractiveContext(d_app))
            return;
        const QString fn = QFileDialog::getOpenFileName(
                d_app, tr("Import Origin OPJ / OPJU Project"), d_app->workingDir,
                tr("Origin Projects (*.opj *.OPJ *.opju *.OPJU);;All Files (*)"));
        if (!fn.isEmpty()) {
            d_app->workingDir = QFileInfo(fn).absolutePath();
            d_app->importOPJ(fn);
        }
    });

    d_act_copy_with_headers =
            new QAction(IconLoader::duotoneIcon(QStringLiteral("copy"), 16, false),
                        tr("Copy (Including Labels)"), this);
    d_act_copy_with_headers->setObjectName(QStringLiteral("OriginActCopyWithHeaders"));
    connect(d_act_copy_with_headers, &QAction::triggered, this, [this]() {
        if (!d_app)
            return;
        if (Table *tbl = qobject_cast<Table *>(d_app->activeWindow()))
            tbl->copySelectionWithHeaders();
    });

    d_act_find_replace = new QAction(IconLoader::duotoneIcon(QStringLiteral("find"), 16, false),
                                     tr("Find && Replace..."), this);
    d_act_find_replace->setObjectName(QStringLiteral("OriginActFindReplace"));
    connect(d_act_find_replace, &QAction::triggered, this, [this]() {
        if (!d_app)
            return;
        if (Table *tbl = qobject_cast<Table *>(d_app->activeWindow()))
            tbl->showFindReplaceDialog(true);
        else
            d_app->showFindDialogue();
    });

    d_act_sort_table =
            new QAction(IconLoader::duotoneIcon(QStringLiteral("sort-table"), 16, false),
                        tr("Sort Worksheet..."), this);
    d_act_sort_table->setObjectName(QStringLiteral("OriginActSortTable"));
    connect(d_act_sort_table, &QAction::triggered, this, [this]() {
        if (!d_app)
            return;
        if (Table *tbl = qobject_cast<Table *>(d_app->activeWindow())) {
            if (tbl->d_future_table)
                tbl->d_future_table->sortTable();
        }
    });

    d_act_normalize_cols =
            new QAction(IconLoader::duotoneIcon(QStringLiteral("curve-normalize"), 16, false),
                        tr("Normalize Columns"), this);
    d_act_normalize_cols->setObjectName(QStringLiteral("OriginActNormalizeCols"));
    connect(d_act_normalize_cols, &QAction::triggered, this, [this]() {
        if (!d_app)
            return;
        if (Table *tbl = qobject_cast<Table *>(d_app->activeWindow())) {
            if (tbl->d_future_table)
                tbl->d_future_table->normalizeSelectedColumns();
        }
    });

    d_act_col_props = new QAction(IconLoader::duotoneIcon(QStringLiteral("col-formula"), 16, false),
                                  tr("Column Properties && F(x)=..."), this);
    d_act_col_props->setObjectName(QStringLiteral("OriginActColProperties"));
    connect(d_act_col_props, &QAction::triggered, this, [this]() {
        if (!d_app)
            return;
        if (Table *tbl = qobject_cast<Table *>(d_app->activeWindow()))
            tbl->showColumnPropertiesDialog(qMax(0, tbl->firstSelectedColumn()));
    });

    d_act_col_type_format =
            new QAction(IconLoader::duotoneIcon(QStringLiteral("settings"), 16, false),
                        tr("Column Type && Format..."), this);
    d_act_col_type_format->setObjectName(QStringLiteral("OriginActColTypeFormat"));
    connect(d_act_col_type_format, &QAction::triggered, this, [this]() {
        if (!d_app)
            return;
        if (Table *tbl = qobject_cast<Table *>(d_app->activeWindow())) {
            if (tbl->d_future_table)
                tbl->d_future_table->editTypeAndFormatOfSelectedColumns();
        }
    });

    d_act_toggle_comments = new QAction(tr("Show/Hide Comments"), this);
    d_act_toggle_comments->setObjectName(QStringLiteral("OriginActToggleComments"));
    connect(d_act_toggle_comments, &QAction::triggered, this, [this]() {
        if (!d_app)
            return;
        if (Table *tbl = qobject_cast<Table *>(d_app->activeWindow()))
            tbl->toggleComments();
    });

    d_act_toggle_tabbar = new QAction(tr("Column Type && Format Panel"), this);
    d_act_toggle_tabbar->setObjectName(QStringLiteral("OriginActToggleControlTabs"));
    connect(d_act_toggle_tabbar, &QAction::triggered, this, [this]() {
        if (!d_app)
            return;
        if (Table *tbl = qobject_cast<Table *>(d_app->activeWindow()))
            tbl->toggleControlTabBar();
    });

    d_act_table_dims =
            new QAction(IconLoader::duotoneIcon(QStringLiteral("table-dimensions"), 16, false),
                        tr("Worksheet Dimensions..."), this);
    d_act_table_dims->setObjectName(QStringLiteral("OriginActTableDimensions"));
    connect(d_act_table_dims, &QAction::triggered, this, [this]() {
        if (!d_app)
            return;
        if (Table *tbl = qobject_cast<Table *>(d_app->activeWindow())) {
            if (tbl->d_future_table)
                tbl->d_future_table->dimensionsDialog();
        }
    });

    d_act_options = new QAction(IconLoader::duotoneIcon(QStringLiteral("settings"), 16, false),
                                tr("&Options..."), this);
    d_act_options->setObjectName(QStringLiteral("OriginActOptions"));
    connect(d_act_options, &QAction::triggered, this, [this]() {
        if (!d_app)
            return;
        if (d_app->actionShowConfigureDialog)
            d_app->actionShowConfigureDialog->trigger();
        else
            d_app->showPreferencesDialog();
    });

    d_act_shortcuts = new QAction(tr("&Keyboard Shortcuts..."), this);
    d_act_shortcuts->setObjectName(QStringLiteral("OriginActKeyboardShortcuts"));
    connect(d_act_shortcuts, &QAction::triggered, this, [this]() {
        if (!d_app)
            return;
        if (QAction *a = d_app->findChild<QAction *>(QStringLiteral("actionShowKeyboardShortcuts")))
            a->trigger();
        else
            ToriUserAssist::showShortcutDialog(d_app);
    });

    connect(d_menu_window, &QMenu::aboutToShow, this, [this]() {
        if (!d_app || !d_menu_window)
            return;
        d_app->windowsMenuAboutToShow();
        d_menu_window->clear();
        if (d_app->windowsMenu)
            d_menu_window->addActions(d_app->windowsMenu->actions());
    });

    connect(d_menu_view, &QMenu::aboutToShow, this, [this]() {
        if (!d_app)
            return;
        d_app->syncGraphPageAndToolbarMenuState();
        if (d_app->actionToggleGraphInspector) {
            d_app->actionToggleGraphInspector->setChecked(d_app->d_graph_inspector_dock
                                                          && d_app->d_graph_inspector_dock->isVisible());
        }
    });
    connect(d_menu_format, &QMenu::aboutToShow, this, [this]() {
        if (d_app)
            d_app->syncGraphPageAndToolbarMenuState();
    });
    connect(d_menu_tools, &QMenu::aboutToShow, this, [this]() {
        if (d_app)
            d_app->syncGraphPageAndToolbarMenuState();
    });

    populateFileMenu();
    populateEditMenu();
    populateViewMenu();
    populateInsertMenu();
    populateStatisticsMenu();
    populateGadgetsMenu();
    populatePreferencesMenu();
    populateHelpMenu();
    d_has_built_menus_once = true;
}

void OriginStyleUiManager::populateFileMenu()
{
    if (!d_app || !d_menu_file)
        return;
    qDeleteAll(d_menu_file->findChildren<QMenu *>(QString(), Qt::FindDirectChildrenOnly));
    d_menu_file->clear();

    QMenu *newSub = d_menu_file->addMenu(tr("&New"));
    newSub->setObjectName(QStringLiteral("OriginMenu_File_New"));
    newSub->setFont(d_app->appFont);
    if (d_app->actionNewProject)
        newSub->addAction(d_app->actionNewProject);
    if (d_app->actionNewTable)
        newSub->addAction(d_app->actionNewTable);
    if (WorkbookManager *wb = WorkbookManager::instance(d_app)) {
        if (QAction *wbAct = wb->newWorkbookAction())
            newSub->addAction(wbAct);
    }
    if (d_app->actionNewMatrix)
        newSub->addAction(d_app->actionNewMatrix);
    if (d_app->actionNewNote)
        newSub->addAction(d_app->actionNewNote);
    if (d_app->actionNewGraph)
        newSub->addAction(d_app->actionNewGraph);
    if (d_app->actionNewFunctionPlot)
        newSub->addAction(d_app->actionNewFunctionPlot);
    if (d_app->actionNewSurfacePlot)
        newSub->addAction(d_app->actionNewSurfacePlot);

    if (d_app->actionOpen)
        d_menu_file->addAction(d_app->actionOpen);
    if (d_app->recent)
        d_menu_file->addMenu(d_app->recent);

    d_menu_file->addSeparator();
    QMenu *importSub = d_menu_file->addMenu(tr("&Import"));
    importSub->setObjectName(QStringLiteral("OriginMenu_File_Import"));
    importSub->setFont(d_app->appFont);
    if (d_app->actionLoad)
        importSub->addAction(d_app->actionLoad);
    if (QAction *actExcel = d_app->findChild<QAction *>(QStringLiteral("actionImportExcel")))
        importSub->addAction(actExcel);
    if (d_act_import_opj)
        importSub->addAction(d_act_import_opj);
    importSub->addSeparator();
    if (d_app->actionImportImage)
        importSub->addAction(d_app->actionImportImage);
    if (d_app->actionLoadImage)
        importSub->addAction(d_app->actionLoadImage);
    if (d_app->actionReimportData)
        d_menu_file->addAction(d_app->actionReimportData);
    if (d_app->actionGraphDigitizer)
        d_menu_file->addAction(d_app->actionGraphDigitizer);

    d_menu_file->addSeparator();
    if (d_app->actionSaveProject)
        d_menu_file->addAction(d_app->actionSaveProject);
    if (d_app->actionSaveProjectAs)
        d_menu_file->addAction(d_app->actionSaveProjectAs);

    d_menu_file->addSeparator();
    QMenu *templatesSub = d_menu_file->addMenu(tr("&Templates (.qpt)"));
    templatesSub->setObjectName(QStringLiteral("OriginMenu_File_Templates"));
    templatesSub->setFont(d_app->appFont);
    if (d_app->actionApplyTableTemplate)
        templatesSub->addAction(d_app->actionApplyTableTemplate);
    templatesSub->addSeparator();
    if (d_app->actionOpenTemplate)
        templatesSub->addAction(d_app->actionOpenTemplate);
    if (d_app->actionSaveTemplate)
        templatesSub->addAction(d_app->actionSaveTemplate);

    d_menu_file->addSeparator();
    if (d_app->exportPlot)
        d_menu_file->addMenu(d_app->exportPlot);
    if (d_app->actionShowExportASCIIDialog)
        d_menu_file->addAction(d_app->actionShowExportASCIIDialog);
    if (QAction *actPptx = d_app->findChild<QAction *>(QStringLiteral("actionSendToPowerPoint")))
        d_menu_file->addAction(actPptx);
    if (d_app->actionPrint)
        d_menu_file->addAction(d_app->actionPrint);
    if (d_app->actionPrintAllPlots)
        d_menu_file->addAction(d_app->actionPrintAllPlots);

    d_menu_file->addSeparator();
    if (d_app->actionCloseWindow)
        d_menu_file->addAction(d_app->actionCloseWindow);
    if (d_app->actionCloseAllWindows)
        d_menu_file->addAction(d_app->actionCloseAllWindows);
}

void OriginStyleUiManager::populateEditMenu()
{
    if (!d_app || !d_menu_edit)
        return;
    d_menu_edit->clear();

    if (d_app->actionUndo)
        d_menu_edit->addAction(d_app->actionUndo);
    if (d_app->actionRedo)
        d_menu_edit->addAction(d_app->actionRedo);
    d_menu_edit->addSeparator();
    if (d_app->actionCutSelection)
        d_menu_edit->addAction(d_app->actionCutSelection);
    if (d_app->actionCopySelection)
        d_menu_edit->addAction(d_app->actionCopySelection);
    if (d_act_copy_with_headers)
        d_menu_edit->addAction(d_act_copy_with_headers);
    if (d_app->actionCopyPageImage)
        d_menu_edit->addAction(d_app->actionCopyPageImage);
    if (d_app->actionPasteSelection)
        d_menu_edit->addAction(d_app->actionPasteSelection);
    if (d_app->actionClearSelection)
        d_menu_edit->addAction(d_app->actionClearSelection);
    if (d_act_find_replace) {
        d_menu_edit->addSeparator();
        d_menu_edit->addAction(d_act_find_replace);
    }

    d_menu_edit->addSeparator();
    if (d_app->actionCopyGraphFormat)
        d_menu_edit->addAction(d_app->actionCopyGraphFormat);
    if (d_app->actionPasteGraphFormat)
        d_menu_edit->addAction(d_app->actionPasteGraphFormat);
    if (d_app->actionFormatPainter)
        d_menu_edit->addAction(d_app->actionFormatPainter);
    if (d_app->pasteFormatSpecialMenu)
        d_menu_edit->addMenu(d_app->pasteFormatSpecialMenu);
    if (d_app->actionCopyGraphOle)
        d_menu_edit->addAction(d_app->actionCopyGraphOle);
    if (d_app->actionOleEmbedWholeProject)
        d_menu_edit->addAction(d_app->actionOleEmbedWholeProject);
    if (d_app->actionCopyWindow)
        d_menu_edit->addAction(d_app->actionCopyWindow);
    if (d_app->actionBatchPlot)
        d_menu_edit->addAction(d_app->actionBatchPlot);

    d_menu_edit->addSeparator();
    if (d_app->actionDeleteFitTables)
        d_menu_edit->addAction(d_app->actionDeleteFitTables);
    if (d_app->actionClearLogInfo)
        d_menu_edit->addAction(d_app->actionClearLogInfo);
}

void OriginStyleUiManager::populateViewMenu()
{
    if (!d_app || !d_menu_view)
        return;
    d_menu_view->clear();

    if (d_app->uiStyleMenu) {
        d_menu_view->addMenu(d_app->uiStyleMenu);
        d_menu_view->addSeparator();
    }

    if (d_menu_toolbars) {
        d_menu_toolbars->clear();
        for (QToolBar *tb : originToolBars()) {
            if (tb && tb->toggleViewAction())
                d_menu_toolbars->addAction(tb->toggleViewAction());
        }
        if (d_side_rail && d_side_rail->toggleViewAction()) {
            d_menu_toolbars->addSeparator();
            d_menu_toolbars->addAction(d_side_rail->toggleViewAction());
        }
        if (d_app->locktoolbar) {
            d_menu_toolbars->addSeparator();
            d_menu_toolbars->addAction(d_app->locktoolbar);
        }
        d_menu_view->addMenu(d_menu_toolbars);
    }

    d_menu_view->addSeparator();
    if (d_app->actionShowExplorer)
        d_menu_view->addAction(d_app->actionShowExplorer);
    if (d_app->actionShowLog)
        d_menu_view->addAction(d_app->actionShowLog);
    if (d_app->actionToggleGraphInspector)
        d_menu_view->addAction(d_app->actionToggleGraphInspector);
    if (d_app->actionShowUndoHistoryPanel)
        d_menu_view->addAction(d_app->actionShowUndoHistoryPanel);
    else if (d_app->actionShowHistory)
        d_menu_view->addAction(d_app->actionShowHistory);
#ifdef SCRIPTING_CONSOLE
    if (d_app->actionShowConsole)
        d_menu_view->addAction(d_app->actionShowConsole);
#endif
    if (d_app->actionOpenPythonConsole)
        d_menu_view->addAction(d_app->actionOpenPythonConsole);

    d_menu_view->addSeparator();
    if (d_app->actionCommandPalette)
        d_menu_view->addAction(d_app->actionCommandPalette);
    if (d_app->actionToggleFocusHudMode)
        d_menu_view->addAction(d_app->actionToggleFocusHudMode);
    if (d_app->actionTogglePageView)
        d_menu_view->addAction(d_app->actionTogglePageView);
    if (d_app->actionToggleMiniToolbar)
        d_menu_view->addAction(d_app->actionToggleMiniToolbar);
    if (d_app->actionShowPlotWizard)
        d_menu_view->addAction(d_app->actionShowPlotWizard);

    d_menu_view->addSeparator();
    if (d_app->actionWorkspaceLayoutTabbed)
        d_menu_view->addAction(d_app->actionWorkspaceLayoutTabbed);
    if (d_app->actionWorkspaceLayoutSplit)
        d_menu_view->addAction(d_app->actionWorkspaceLayoutSplit);
    if (d_app->actionWorkspaceLayoutMdi)
        d_menu_view->addAction(d_app->actionWorkspaceLayoutMdi);

    if (d_app->languageMenu) {
        d_menu_view->addSeparator();
        d_menu_view->addMenu(d_app->languageMenu);
    }
}

void OriginStyleUiManager::populateDataMenu(WindowKind kind)
{
    if (!d_app || !d_menu_data)
        return;
    d_menu_data->clear();

    if (kind == WindowKind::Graph2D) {
        if (d_app->actionShowCurvesDialog)
            d_menu_data->addAction(d_app->actionShowCurvesDialog);
        if (d_app->actionEditCurveRange)
            d_menu_data->addAction(d_app->actionEditCurveRange);
        if (d_app->actionCurveFullRange)
            d_menu_data->addAction(d_app->actionCurveFullRange);
        d_menu_data->addSeparator();
        if (d_app->actionHideCurve)
            d_menu_data->addAction(d_app->actionHideCurve);
        if (d_app->actionHideOtherCurves)
            d_menu_data->addAction(d_app->actionHideOtherCurves);
        if (d_app->actionShowAllCurves)
            d_menu_data->addAction(d_app->actionShowAllCurves);
        if (d_app->dataMaskMenu) {
            d_menu_data->addSeparator();
            d_menu_data->addMenu(d_app->dataMaskMenu);
        }
        if (d_app->actionGraphDigitizer) {
            d_menu_data->addSeparator();
            d_menu_data->addAction(d_app->actionGraphDigitizer);
        }
    } else {
        if (d_app->actionLoad)
            d_menu_data->addAction(d_app->actionLoad);
        if (QAction *actExcel = d_app->findChild<QAction *>(QStringLiteral("actionImportExcel")))
            d_menu_data->addAction(actExcel);
        if (d_app->actionReimportData)
            d_menu_data->addAction(d_app->actionReimportData);
        d_menu_data->addSeparator();
        if (d_act_sort_table)
            d_menu_data->addAction(d_act_sort_table);
        if (d_act_normalize_cols)
            d_menu_data->addAction(d_act_normalize_cols);
        if (d_act_col_props)
            d_menu_data->addAction(d_act_col_props);
        if (d_menu_recalc) {
            d_menu_data->addSeparator();
            d_menu_data->addMenu(d_menu_recalc);
        }
        if (d_app->actionConvertTable) {
            d_menu_data->addSeparator();
            d_menu_data->addAction(d_app->actionConvertTable);
        }
    }
}

void OriginStyleUiManager::populatePlotMenu(WindowKind kind)
{
    if (!d_app || !d_menu_plot)
        return;
    d_menu_plot->clear();

    if (kind == WindowKind::Matrix) {
        if (d_app->plot3DMenu) {
            for (QAction *a : d_app->plot3DMenu->actions())
                d_menu_plot->addAction(a);
        }
        return;
    }

    if (d_app->plot2D) {
        for (QAction *a : d_app->plot2D->actions())
            d_menu_plot->addAction(a);
    }
}

void OriginStyleUiManager::populateColumnMenu(Table *tbl)
{
    if (!d_app || !d_menu_column)
        return;
    if (d_last_col_menu_table) {
        disconnect(d_menu_column, nullptr, d_last_col_menu_table.data(), nullptr);
        if (d_last_col_menu_table->d_future_table)
            disconnect(d_menu_column, nullptr, d_last_col_menu_table->d_future_table, nullptr);
    }
    qDeleteAll(d_menu_column->findChildren<QMenu *>(QString(), Qt::FindDirectChildrenOnly));
    d_menu_column->clear();
    d_last_col_menu_table = tbl;

    if (tbl && tbl->d_future_table) {
        tbl->d_future_table->createColumnMenu(d_menu_column);
        if (QAction *dupAct = tbl->d_future_table->editColumnLabelsFormulaAction())
            d_menu_column->removeAction(dupAct);
        d_menu_column->addSeparator();
    }
    if (d_act_col_props)
        d_menu_column->addAction(d_act_col_props);
}

void OriginStyleUiManager::populateWorksheetMenu(Table *tbl)
{
    if (!d_app || !d_menu_worksheet)
        return;
    if (d_last_ws_menu_table) {
        disconnect(d_menu_worksheet, nullptr, d_last_ws_menu_table.data(), nullptr);
        if (d_last_ws_menu_table->d_future_table)
            disconnect(d_menu_worksheet, nullptr, d_last_ws_menu_table->d_future_table, nullptr);
    }
    qDeleteAll(d_menu_worksheet->findChildren<QMenu *>(QString(), Qt::FindDirectChildrenOnly));
    d_menu_worksheet->clear();
    d_last_ws_menu_table = tbl;

    if (tbl && tbl->d_future_table) {
        tbl->d_future_table->fillProjectMenu(d_menu_worksheet);
        if (QAction *reimpAct = tbl->d_future_table->reimportSourceAction())
            reimpAct->setEnabled(tbl->hasImportSource());
        for (QAction *wa : d_menu_worksheet->actions()) {
            if (!wa)
                continue;
            const QString wt = wa->text();
            if (wt == QLatin1String("&Dimensions")
                || wt == QString::fromUtf8("行数・列数の設定(&D)")
                || wt == QString::fromUtf8("次元(&D)")) {
                wa->setText(tr("Dimensio&ns"));
            } else if (wt == QLatin1String("&Find and Replace...")
                       || wt == QString::fromUtf8("検索と置換(&F)...")) {
                wa->setText(tr("Find and &Replace..."));
            }
        }
        d_menu_worksheet->setTitle(tr("Wor&ksheet"));
        d_menu_worksheet->addSeparator();
    }
    if (d_app->actionApplyTableTemplate)
        d_menu_worksheet->addAction(d_app->actionApplyTableTemplate);
    if (d_app->actionShowExportASCIIDialog)
        d_menu_worksheet->addAction(d_app->actionShowExportASCIIDialog);
    d_menu_worksheet->addSeparator();
    if (d_app->actionConvertTable)
        d_menu_worksheet->addAction(d_app->actionConvertTable);
    ModernUiTheme::upgradeMenuIcons(d_menu_worksheet);
}

void OriginStyleUiManager::populateGraphMenu(WindowKind kind)
{
    if (!d_app || !d_menu_graph)
        return;
    d_menu_graph->clear();

    if (kind == WindowKind::Graph3D) {
        if (d_app->actionEditSurfacePlot)
            d_menu_graph->addAction(d_app->actionEditSurfacePlot);
        if (d_app->actionAdd3DData)
            d_menu_graph->addAction(d_app->actionAdd3DData);
        d_menu_graph->addSeparator();
        for (QAction *a : { d_app->wireframe, d_app->hiddenline, d_app->polygon, d_app->filledmesh,
                            d_app->pointstyle, d_app->barstyle, d_app->conestyle,
                            d_app->crossHairStyle }) {
            if (a)
                d_menu_graph->addAction(a);
        }
        d_menu_graph->addSeparator();
        for (QAction *a : { d_app->Box, d_app->Frame, d_app->None }) {
            if (a)
                d_menu_graph->addAction(a);
        }
        d_menu_graph->addSeparator();
        for (QAction *a : { d_app->floordata, d_app->flooriso, d_app->floornone }) {
            if (a)
                d_menu_graph->addAction(a);
        }
        d_menu_graph->addSeparator();
        for (QAction *a : { d_app->actionPerspective, d_app->actionResetRotation,
                            d_app->actionFitFrame, d_app->actionAnimate }) {
            if (a)
                d_menu_graph->addAction(a);
        }
        return;
    }

    if (d_app->graph) {
        for (QAction *a : d_app->graph->actions())
            d_menu_graph->addAction(a);
    }
    d_menu_graph->addSeparator();
    if (d_app->actionFitPageToLayers)
        d_menu_graph->addAction(d_app->actionFitPageToLayers);
    if (d_app->actionFitLayersToPage)
        d_menu_graph->addAction(d_app->actionFitLayersToPage);
    if (d_app->actionUnzoom)
        d_menu_graph->addAction(d_app->actionUnzoom);
}

void OriginStyleUiManager::populateMatrixMenu(Matrix *mat)
{
    if (!d_app || !d_menu_matrix)
        return;
    if (d_last_mat_menu_matrix) {
        disconnect(d_menu_matrix, nullptr, d_last_mat_menu_matrix.data(), nullptr);
        if (d_last_mat_menu_matrix->d_future_matrix)
            disconnect(d_menu_matrix, nullptr, d_last_mat_menu_matrix->d_future_matrix, nullptr);
    }
    qDeleteAll(d_menu_matrix->findChildren<QMenu *>(QString(), Qt::FindDirectChildrenOnly));
    d_menu_matrix->clear();
    d_last_mat_menu_matrix = mat;

    if (mat && mat->d_future_matrix) {
        mat->d_future_matrix->fillProjectMenu(d_menu_matrix);
        for (QAction *ma : d_menu_matrix->actions()) {
            if (!ma)
                continue;
            const QString mt = ma->text();
            if (mt == QLatin1String("&Dimensions")
                || mt == QString::fromUtf8("行数・列数の設定(&D)")
                || mt == QString::fromUtf8("次元(&D)")) {
                ma->setText(tr("Dimensio&ns"));
            } else if (mt == QLatin1String("Set &Coordinates")
                       || mt == QString::fromUtf8("XY 座標範囲の設定(&C)")) {
                ma->setText(tr("Set C&oordinates"));
            } else if (mt == QLatin1String("Set Display &Format")
                       || mt == QString::fromUtf8("数値表示書式の設定(&F)")) {
                ma->setText(tr("Set Displa&y Format"));
            } else if (mt == QLatin1String("&Import Image")
                       || mt == QString::fromUtf8("画像のインポート(&I)")) {
                ma->setText(tr("Im&port Image"));
            }
        }
        d_menu_matrix->setTitle(tr("&Matrix"));
        d_menu_matrix->addSeparator();
    }
    if (d_app->actionInvertMatrix)
        d_menu_matrix->addAction(d_app->actionInvertMatrix);
    if (d_app->actionMatrixDeterminant)
        d_menu_matrix->addAction(d_app->actionMatrixDeterminant);
    d_menu_matrix->addSeparator();
    if (d_app->actionMatrixFFT2D)
        d_menu_matrix->addAction(d_app->actionMatrixFFT2D);
    if (d_app->actionMatrixIFFT2D)
        d_menu_matrix->addAction(d_app->actionMatrixIFFT2D);
    if (d_app->actionMatrixFilter2D)
        d_menu_matrix->addAction(d_app->actionMatrixFilter2D);
    if (d_app->actionSurfaceFit3D)
        d_menu_matrix->addAction(d_app->actionSurfaceFit3D);
    if (d_app->action2DPeakAnalysis)
        d_menu_matrix->addAction(d_app->action2DPeakAnalysis);
    d_menu_matrix->addSeparator();
    if (d_app->actionConvertMatrix)
        d_menu_matrix->addAction(d_app->actionConvertMatrix);
    ModernUiTheme::upgradeMenuIcons(d_menu_matrix);
}

void OriginStyleUiManager::populateFormatMenu(WindowKind kind, MyWidget *w)
{
    if (!d_app || !d_menu_format)
        return;
    d_menu_format->clear();

    if (kind == WindowKind::Table) {
        if (d_act_col_props)
            d_menu_format->addAction(d_act_col_props);
        if (d_act_col_type_format)
            d_menu_format->addAction(d_act_col_type_format);
        d_menu_format->addSeparator();
        if (d_act_toggle_comments)
            d_menu_format->addAction(d_act_toggle_comments);
        if (d_act_toggle_tabbar)
            d_menu_format->addAction(d_act_toggle_tabbar);
        if (d_act_table_dims)
            d_menu_format->addAction(d_act_table_dims);
        if (d_app->actionApplyTableTemplate) {
            d_menu_format->addSeparator();
            d_menu_format->addAction(d_app->actionApplyTableTemplate);
        }
        return;
    }

    if (kind == WindowKind::Graph3D) {
        if (d_app->actionShowPlotDialog)
            d_menu_format->addAction(d_app->actionShowPlotDialog);
        if (d_app->actionShowScaleDialog)
            d_menu_format->addAction(d_app->actionShowScaleDialog);
        if (d_app->actionShowAxisDialog)
            d_menu_format->addAction(d_app->actionShowAxisDialog);
        if (d_app->actionShowTitleDialog)
            d_menu_format->addAction(d_app->actionShowTitleDialog);
        if (d_app->actionSurfaceFit3D) {
            d_menu_format->addSeparator();
            d_menu_format->addAction(d_app->actionSurfaceFit3D);
        }
        return;
    }

    if (kind == WindowKind::Matrix) {
        Matrix *mat = qobject_cast<Matrix *>(w ? w : d_app->activeWindow());
        if (mat && mat->d_future_matrix) {
            if (QAction *aDim = mat->d_future_matrix->dimensionsDialogAction())
                d_menu_format->addAction(aDim);
            if (QAction *aCoord = mat->d_future_matrix->editCoordinatesAction())
                d_menu_format->addAction(aCoord);
            if (QAction *aFmt = mat->d_future_matrix->editFormatAction())
                d_menu_format->addAction(aFmt);
            if (QAction *aTab = mat->d_future_matrix->toggleTabBarAction()) {
                d_menu_format->addSeparator();
                d_menu_format->addAction(aTab);
            }
        }
        if (d_app->actionColorPaletteEditor) {
            if (!d_menu_format->actions().isEmpty())
                d_menu_format->addSeparator();
            d_menu_format->addAction(d_app->actionColorPaletteEditor);
        }
        return;
    }

    // Graph2D (default)
    if (d_app->actionShowPlotDialog)
        d_menu_format->addAction(d_app->actionShowPlotDialog);
    d_menu_format->addSeparator();
    if (d_app->actionShowScaleDialog)
        d_menu_format->addAction(d_app->actionShowScaleDialog);
    if (d_app->actionShowAxisDialog)
        d_menu_format->addAction(d_app->actionShowAxisDialog);
    if (d_app->actionShowGridDialog)
        d_menu_format->addAction(d_app->actionShowGridDialog);
    if (d_app->actionShowTitleDialog)
        d_menu_format->addAction(d_app->actionShowTitleDialog);
    d_menu_format->addSeparator();
    if (d_app->actionColorPaletteEditor)
        d_menu_format->addAction(d_app->actionColorPaletteEditor);
    if (d_app->colorPaletteMenu)
        d_menu_format->addMenu(d_app->colorPaletteMenu);
    if (d_app->aspectRatioMenu)
        d_menu_format->addMenu(d_app->aspectRatioMenu);
    if (d_app->framePresetsMenu)
        d_menu_format->addMenu(d_app->framePresetsMenu);
    if (d_app->stylePresetsMenu)
        d_menu_format->addMenu(d_app->stylePresetsMenu);
    if (d_app->actionApplyStyleToMultipleGraphs)
        d_menu_format->addAction(d_app->actionApplyStyleToMultipleGraphs);
    d_menu_format->addSeparator();
    if (d_app->actionCopyGraphFormat)
        d_menu_format->addAction(d_app->actionCopyGraphFormat);
    if (d_app->actionPasteGraphFormat)
        d_menu_format->addAction(d_app->actionPasteGraphFormat);
    if (d_app->actionFormatPainter)
        d_menu_format->addAction(d_app->actionFormatPainter);
    if (d_app->pasteFormatSpecialMenu)
        d_menu_format->addMenu(d_app->pasteFormatSpecialMenu);
    d_menu_format->addSeparator();
    if (d_app->actionPageSetup)
        d_menu_format->addAction(d_app->actionPageSetup);
    if (d_app->actionShowPlotGeometryDialog)
        d_menu_format->addAction(d_app->actionShowPlotGeometryDialog);
    if (d_app->actionFitPageToLayers)
        d_menu_format->addAction(d_app->actionFitPageToLayers);
    if (d_app->actionFitLayersToPage)
        d_menu_format->addAction(d_app->actionFitLayersToPage);
}

void OriginStyleUiManager::populateInsertMenu()
{
    if (!d_app || !d_menu_insert)
        return;
    d_menu_insert->clear();

    if (d_app->actionAddText)
        d_menu_insert->addAction(d_app->actionAddText);
    if (d_app->btnArrow)
        d_menu_insert->addAction(d_app->btnArrow);
    if (d_app->btnLine)
        d_menu_insert->addAction(d_app->btnLine);
    if (d_app->actionAddImage)
        d_menu_insert->addAction(d_app->actionAddImage);
    if (d_app->actionNewLegend)
        d_menu_insert->addAction(d_app->actionNewLegend);
    if (d_app->actionTimeStamp)
        d_menu_insert->addAction(d_app->actionTimeStamp);
    d_menu_insert->addSeparator();
    if (d_app->actionShowCurvesDialog)
        d_menu_insert->addAction(d_app->actionShowCurvesDialog);
    if (d_app->actionAddErrorBars)
        d_menu_insert->addAction(d_app->actionAddErrorBars);
    d_menu_insert->addAction(ExtraPlotTypes::action(d_app, ExtraPlotTypes::ActErrorBand));
    if (d_app->actionAddFunctionCurve)
        d_menu_insert->addAction(d_app->actionAddFunctionCurve);
    d_menu_insert->addSeparator();
    if (d_app->actionAddLayer)
        d_menu_insert->addAction(d_app->actionAddLayer);
    if (d_app->actionAddLinkedLayer)
        d_menu_insert->addAction(d_app->actionAddLinkedLayer);
    if (d_app->actionAddInsetLayer)
        d_menu_insert->addAction(d_app->actionAddInsetLayer);
}

void OriginStyleUiManager::populateAnalysisMenu(WindowKind kind)
{
    if (!d_app || !d_menu_analysis)
        return;
    d_menu_analysis->clear();

    if (kind == WindowKind::Matrix) {
        if (d_app->actionMatrixFFT2D)
            d_menu_analysis->addAction(d_app->actionMatrixFFT2D);
        if (d_app->actionMatrixIFFT2D)
            d_menu_analysis->addAction(d_app->actionMatrixIFFT2D);
        if (d_app->actionMatrixFilter2D)
            d_menu_analysis->addAction(d_app->actionMatrixFilter2D);
        d_menu_analysis->addSeparator();
        if (d_app->actionSurfaceFit3D)
            d_menu_analysis->addAction(d_app->actionSurfaceFit3D);
        if (d_app->action2DPeakAnalysis)
            d_menu_analysis->addAction(d_app->action2DPeakAnalysis);
        return;
    }

    if (kind == WindowKind::Graph3D) {
        if (d_app->actionSurfaceFit3D)
            d_menu_analysis->addAction(d_app->actionSurfaceFit3D);
        if (d_app->action2DPeakAnalysis)
            d_menu_analysis->addAction(d_app->action2DPeakAnalysis);
        return;
    }

    if (d_app->materialsAnalysisMenu)
        d_menu_analysis->addMenu(d_app->materialsAnalysisMenu);
    if (d_app->curveMathMenu)
        d_menu_analysis->addMenu(d_app->curveMathMenu);
    if (d_app->advFitMenu)
        d_menu_analysis->addMenu(d_app->advFitMenu);
    if (d_app->peaksBaselineMenu)
        d_menu_analysis->addMenu(d_app->peaksBaselineMenu);
    if (d_app->advSignalMenu)
        d_menu_analysis->addMenu(d_app->advSignalMenu);
    if (d_app->translateMenu)
        d_menu_analysis->addMenu(d_app->translateMenu);
    if (d_menu_recalc)
        d_menu_analysis->addMenu(d_menu_recalc);
    d_menu_analysis->addSeparator();
    if (d_app->actionShowFitDialog)
        d_menu_analysis->addAction(d_app->actionShowFitDialog);
    if (kind == WindowKind::Table) {
        d_menu_analysis->addSeparator();
        if (d_app->actionCorrelate)
            d_menu_analysis->addAction(d_app->actionCorrelate);
        if (d_app->actionAutoCorrelate)
            d_menu_analysis->addAction(d_app->actionAutoCorrelate);
        if (d_app->actionConvolute)
            d_menu_analysis->addAction(d_app->actionConvolute);
        if (d_app->actionDeconvolute)
            d_menu_analysis->addAction(d_app->actionDeconvolute);
    }
}

void OriginStyleUiManager::populateStatisticsMenu(WindowKind kind)
{
    if (!d_app || !d_menu_statistics)
        return;
    d_menu_statistics->clear();

    if (kind == WindowKind::Table) {
        if (d_app->actionShowColStatistics)
            d_menu_statistics->addAction(d_app->actionShowColStatistics);
        if (d_app->actionShowRowStatistics)
            d_menu_statistics->addAction(d_app->actionShowRowStatistics);
    }
    if (d_app->graphStatsMenu) {
        if (!d_menu_statistics->actions().isEmpty())
            d_menu_statistics->addSeparator();
        for (QAction *a : d_app->graphStatsMenu->actions())
            d_menu_statistics->addAction(a);
    }
}

void OriginStyleUiManager::populateGadgetsMenu()
{
    if (!d_app || !d_menu_gadgets)
        return;
    d_menu_gadgets->clear();
    if (d_app->gadgetsMenu) {
        for (QAction *a : d_app->gadgetsMenu->actions())
            d_menu_gadgets->addAction(a);
    }
}

void OriginStyleUiManager::populateToolsMenu(WindowKind kind)
{
    if (!d_app || !d_menu_tools)
        return;
    d_menu_tools->clear();

    if (kind == WindowKind::Note) {
        if (d_app->actionNoteExecute)
            d_menu_tools->addAction(d_app->actionNoteExecute);
        if (d_app->actionNoteExecuteAll)
            d_menu_tools->addAction(d_app->actionNoteExecuteAll);
        if (d_app->actionNoteEvaluate)
            d_menu_tools->addAction(d_app->actionNoteEvaluate);
        if (d_app->actionSaveNote) {
            d_menu_tools->addSeparator();
            d_menu_tools->addAction(d_app->actionSaveNote);
        }
        d_menu_tools->addSeparator();
    } else if (kind == WindowKind::Graph2D && d_app->plotDataMenu) {
        for (QAction *a : d_app->plotDataMenu->actions())
            d_menu_tools->addAction(a);
        d_menu_tools->addSeparator();
    } else if (d_app->actionGraphDigitizer) {
        d_menu_tools->addAction(d_app->actionGraphDigitizer);
        d_menu_tools->addSeparator();
    }

    if (d_app->actionOpenPythonConsole)
        d_menu_tools->addAction(d_app->actionOpenPythonConsole);
    if (d_app->actionRunPythonScript)
        d_menu_tools->addAction(d_app->actionRunPythonScript);
#ifdef SCRIPTING_DIALOG
    if (d_app->actionScriptingLang)
        d_menu_tools->addAction(d_app->actionScriptingLang);
#endif
    if (d_app->actionRestartScripting)
        d_menu_tools->addAction(d_app->actionRestartScripting);
    d_menu_tools->addSeparator();
    if (d_app->actionCommandPalette)
        d_menu_tools->addAction(d_app->actionCommandPalette);
}

void OriginStyleUiManager::populatePreferencesMenu()
{
    if (!d_app || !d_menu_preferences)
        return;
    qDeleteAll(d_menu_preferences->findChildren<QMenu *>(QString(), Qt::FindDirectChildrenOnly));
    d_menu_preferences->clear();

    if (d_act_options)
        d_menu_preferences->addAction(d_act_options);
    else if (d_app->actionShowConfigureDialog)
        d_menu_preferences->addAction(d_app->actionShowConfigureDialog);
    if (d_act_shortcuts)
        d_menu_preferences->addAction(d_act_shortcuts);

    QMenu *settingsFiles = d_menu_preferences->addMenu(tr("Settings &File"));
    settingsFiles->setObjectName(QStringLiteral("OriginMenu_Preferences_SettingsFile"));
    settingsFiles->setFont(d_app->appFont);
    for (int i = 0; i < SettingsTransfer::ActCount; ++i)
        settingsFiles->addAction(SettingsTransfer::action(d_app, SettingsTransfer::ActionId(i)));

    if (d_app->actionManageDialogThemes) {
        d_app->actionManageDialogThemes->setVisible(true);
        d_menu_preferences->addAction(d_app->actionManageDialogThemes);
    }

    d_menu_preferences->addSeparator();
    if (d_app->languageMenu)
        d_menu_preferences->addMenu(d_app->languageMenu);
    if (d_app->uiStyleMenu)
        d_menu_preferences->addMenu(d_app->uiStyleMenu);
}

void OriginStyleUiManager::populateHelpMenu()
{
    if (!d_app || !d_menu_help)
        return;
    d_menu_help->clear();
    if (d_app->help) {
        for (QAction *a : d_app->help->actions())
            d_menu_help->addAction(a);
    }
}

void OriginStyleUiManager::rebuildMenusForWindow(MyWidget *w)
{
    if (!d_app || !d_active)
        return;
    if (!d_has_built_menus_once)
        buildOriginMenus();

    const WindowKind kind = classifyWindow(w);

    // Sync ApplicationWindow action enabled states identically to customMenu(w)
    if (d_app->actionNoteExecute)
        d_app->actionNoteExecute->setEnabled(false);
    if (d_app->actionNoteExecuteAll)
        d_app->actionNoteExecuteAll->setEnabled(false);
    if (d_app->actionNoteEvaluate)
        d_app->actionNoteEvaluate->setEnabled(false);

    if (w) {
        if (d_app->actionPrintAllPlots)
            d_app->actionPrintAllPlots->setEnabled(d_app->projectHas2DPlots());
        if (d_app->actionPrint)
            d_app->actionPrint->setEnabled(true);
        if (d_app->actionCutSelection)
            d_app->actionCutSelection->setEnabled(true);
        if (d_app->actionCopySelection)
            d_app->actionCopySelection->setEnabled(true);
        if (d_app->actionCopyPageImage)
            d_app->actionCopyPageImage->setEnabled(kind == WindowKind::Graph2D
                                                   || kind == WindowKind::Graph3D);
        if (d_app->actionPasteSelection)
            d_app->actionPasteSelection->setEnabled(true);
        if (d_app->actionClearSelection)
            d_app->actionClearSelection->setEnabled(true);
        if (d_app->actionSaveTemplate)
            d_app->actionSaveTemplate->setEnabled(kind != WindowKind::Note);
        if (d_app->exportPlot)
            d_app->exportPlot->setEnabled(kind == WindowKind::Graph2D
                                          || kind == WindowKind::Graph3D);
        if (d_app->actionShowExportASCIIDialog)
            d_app->actionShowExportASCIIDialog->setEnabled(kind == WindowKind::Table);
        if (d_app->actionShowAxisDialog) {
            bool axisDlgOk = true;
            if (kind == WindowKind::Graph3D)
                axisDlgOk = (static_cast<Graph3D *>(w)->coordStyle() != Qwt3D::NOCOORD);
            d_app->actionShowAxisDialog->setEnabled(axisDlgOk);
        }
        if (kind == WindowKind::Note) {
            if (d_app->actionNoteExecute) {
                d_app->actionNoteExecute->setEnabled(true);
                d_app->actionNoteExecute->disconnect(SIGNAL(triggered()));
                connect(d_app->actionNoteExecute, SIGNAL(triggered()), w, SLOT(execute()));
            }
            if (d_app->actionNoteExecuteAll) {
                d_app->actionNoteExecuteAll->setEnabled(true);
                d_app->actionNoteExecuteAll->disconnect(SIGNAL(triggered()));
                connect(d_app->actionNoteExecuteAll, SIGNAL(triggered()), w, SLOT(executeAll()));
            }
            if (d_app->actionNoteEvaluate) {
                d_app->actionNoteEvaluate->setEnabled(true);
                d_app->actionNoteEvaluate->disconnect(SIGNAL(triggered()));
                connect(d_app->actionNoteEvaluate, SIGNAL(triggered()), w, SLOT(evaluate()));
            }
        }
    } else {
        d_app->disableActions();
    }

    const bool isTbl = (kind == WindowKind::Table);
    const bool isGraph2D = (kind == WindowKind::Graph2D);
    if (d_act_copy_with_headers)
        d_act_copy_with_headers->setEnabled(isTbl);
    if (d_act_sort_table)
        d_act_sort_table->setEnabled(isTbl);
    if (d_act_normalize_cols)
        d_act_normalize_cols->setEnabled(isTbl);
    if (d_act_col_props)
        d_act_col_props->setEnabled(isTbl);
    if (d_act_col_type_format)
        d_act_col_type_format->setEnabled(isTbl);
    if (d_act_toggle_comments)
        d_act_toggle_comments->setEnabled(isTbl);
    if (d_act_toggle_tabbar)
        d_act_toggle_tabbar->setEnabled(isTbl);
    if (d_act_table_dims)
        d_act_table_dims->setEnabled(isTbl);
    if (d_app->actionReimportData) {
        d_app->actionReimportData->setEnabled(isTbl && w
                                              && static_cast<Table *>(w)->hasImportSource());
    }

    if (d_app->actionCopyGraphFormat)
        d_app->actionCopyGraphFormat->setEnabled(isGraph2D);
    if (d_app->actionPasteGraphFormat)
        d_app->actionPasteGraphFormat->setEnabled(isGraph2D);
    if (d_app->actionFormatPainter)
        d_app->actionFormatPainter->setEnabled(isGraph2D);
    if (d_app->pasteFormatSpecialMenu)
        d_app->pasteFormatSpecialMenu->setEnabled(isGraph2D);
    if (d_app->actionCopyGraphOle)
        d_app->actionCopyGraphOle->setEnabled(isGraph2D || kind == WindowKind::Graph3D);
    if (d_app->actionBatchPlot)
        d_app->actionBatchPlot->setEnabled(isGraph2D);
    if (d_app->actionUnzoom)
        d_app->actionUnzoom->setEnabled(isGraph2D);
    if (d_app->actionCopyWindow)
        d_app->actionCopyWindow->setEnabled(w != nullptr);
    if (d_app->actionShowColStatistics)
        d_app->actionShowColStatistics->setEnabled(isTbl);
    if (d_app->actionShowRowStatistics)
        d_app->actionShowRowStatistics->setEnabled(isTbl);
    if (d_app->actionSaveNote)
        d_app->actionSaveNote->setEnabled(kind == WindowKind::Note);
    if (d_app->actionManageDialogThemes)
        d_app->actionManageDialogThemes->setVisible(true);
    syncOriginShortcutsForWindow(kind);

    if (d_menu_window) {
        d_menu_window->setEnabled(true);
        if (d_app->windowsMenu) {
            d_app->windowsMenuAboutToShow();
            d_menu_window->clear();
            if (!d_app->windowsMenu->actions().isEmpty()) {
                d_menu_window->addActions(d_app->windowsMenu->actions());
            } else {
                d_menu_window->addAction(tr("&Cascade"), d_app.data(), SLOT(cascade()));
                d_menu_window->addAction(tr("&Tile"), &d_app->d_workspace, SLOT(tileSubWindows()));
                d_menu_window->addSeparator();
                if (d_app->actionNextWindow)
                    d_menu_window->addAction(d_app->actionNextWindow);
                if (d_app->actionPrevWindow)
                    d_menu_window->addAction(d_app->actionPrevWindow);
            }
        }
    }
    if (d_app->windowsMenu)
        d_app->windowsMenu->setEnabled(true);

    QList<QMenu *> desiredMenus;
    switch (kind) {
    case WindowKind::Table: {
        Table *tbl = static_cast<Table *>(w);
        populateDataMenu(kind);
        populatePlotMenu(kind);
        populateColumnMenu(tbl);
        populateWorksheetMenu(tbl);
        populateFormatMenu(kind, w);
        populateAnalysisMenu(kind);
        populateStatisticsMenu(kind);
        populateToolsMenu(kind);
        desiredMenus << d_menu_file << d_menu_edit << d_menu_view << d_menu_data << d_menu_plot
                     << d_menu_column << d_menu_worksheet << d_menu_format << d_menu_analysis
                     << d_menu_statistics << d_menu_tools << d_menu_preferences << d_menu_window
                     << d_menu_help;
        break;
    }
    case WindowKind::Graph2D: {
        populateGraphMenu(kind);
        populateFormatMenu(kind, w);
        populateDataMenu(kind);
        populateAnalysisMenu(kind);
        populateStatisticsMenu(kind);
        populateToolsMenu(kind);
        desiredMenus << d_menu_file << d_menu_edit << d_menu_view << d_menu_graph << d_menu_format
                     << d_menu_insert << d_menu_data << d_menu_analysis << d_menu_statistics
                     << d_menu_gadgets << d_menu_tools << d_menu_preferences << d_menu_window
                     << d_menu_help;
        break;
    }
    case WindowKind::Matrix: {
        Matrix *mat = static_cast<Matrix *>(w);
        populatePlotMenu(kind);
        populateMatrixMenu(mat);
        populateAnalysisMenu(kind);
        populateToolsMenu(kind);
        populateFormatMenu(kind, w);
        desiredMenus << d_menu_file << d_menu_edit << d_menu_view << d_menu_plot << d_menu_matrix
                     << d_menu_analysis << d_menu_tools << d_menu_format << d_menu_preferences
                     << d_menu_window << d_menu_help;
        break;
    }
    case WindowKind::Graph3D: {
        populateGraphMenu(kind);
        populateFormatMenu(kind, w);
        populateAnalysisMenu(kind);
        populateToolsMenu(kind);
        desiredMenus << d_menu_file << d_menu_edit << d_menu_view << d_menu_graph << d_menu_format
                     << d_menu_analysis << d_menu_tools << d_menu_preferences << d_menu_window
                     << d_menu_help;
        break;
    }
    case WindowKind::Note:
    case WindowKind::None:
    default: {
        populateToolsMenu(kind);
        desiredMenus << d_menu_file << d_menu_edit << d_menu_view << d_menu_tools
                     << d_menu_preferences << d_menu_window << d_menu_help;
        break;
    }
    }

    d_last_menu_kind = kind;
    d_app->syncGraphPageAndToolbarMenuState();

    QList<QAction *> desiredActs;
    desiredActs.reserve(desiredMenus.size());
    for (QMenu *m : desiredMenus) {
        if (m && m->menuAction())
            desiredActs << m->menuAction();
    }
    if (d_app->menuBar()->actions() != desiredActs) {
        d_app->menuBar()->clear();
        for (QMenu *m : desiredMenus) {
            if (m)
                d_app->menuBar()->addMenu(m);
        }
    }
}

void OriginStyleUiManager::retranslateOriginMenus()
{
    if (!d_app || !d_has_built_menus_once)
        return;

    if (d_menu_file)
        d_menu_file->setTitle(tr("&File"));
    if (d_menu_edit)
        d_menu_edit->setTitle(tr("&Edit"));
    if (d_menu_view)
        d_menu_view->setTitle(tr("&View"));
    if (d_menu_toolbars)
        d_menu_toolbars->setTitle(tr("&Toolbars"));
    if (d_menu_data)
        d_menu_data->setTitle(tr("&Data"));
    if (d_menu_plot)
        d_menu_plot->setTitle(tr("&Plot"));
    if (d_menu_column)
        d_menu_column->setTitle(tr("&Column"));
    if (d_menu_worksheet)
        d_menu_worksheet->setTitle(tr("Wor&ksheet"));
    if (d_menu_graph)
        d_menu_graph->setTitle(tr("&Graph"));
    if (d_menu_matrix)
        d_menu_matrix->setTitle(tr("&Matrix"));
    if (d_menu_format)
        d_menu_format->setTitle(tr("F&ormat"));
    if (d_menu_insert)
        d_menu_insert->setTitle(tr("&Insert"));
    if (d_menu_analysis)
        d_menu_analysis->setTitle(tr("&Analysis"));
    if (d_menu_statistics)
        d_menu_statistics->setTitle(tr("&Statistics"));
    if (d_menu_gadgets)
        d_menu_gadgets->setTitle(tr("Gadgets"));
    if (d_menu_tools)
        d_menu_tools->setTitle(tr("&Tools"));
    if (d_menu_preferences)
        d_menu_preferences->setTitle(tr("P&references"));
    if (d_menu_window)
        d_menu_window->setTitle(tr("&Window"));
    if (d_menu_help)
        d_menu_help->setTitle(tr("&Help"));
    if (d_menu_recalc)
        d_menu_recalc->setTitle(tr("&Recalculation"));

    if (d_act_import_opj)
        d_act_import_opj->setText(tr("Import Origin Project (.opj/.opju)..."));
    if (d_act_copy_with_headers)
        d_act_copy_with_headers->setText(tr("Copy (Including Labels)"));
    if (d_act_find_replace)
        d_act_find_replace->setText(tr("Find && Replace..."));
    if (d_act_sort_table)
        d_act_sort_table->setText(tr("Sort Worksheet..."));
    if (d_act_normalize_cols)
        d_act_normalize_cols->setText(tr("Normalize Columns"));
    if (d_act_col_props)
        d_act_col_props->setText(tr("Column Properties && F(x)=..."));
    if (d_act_col_type_format)
        d_act_col_type_format->setText(tr("Column Type && Format..."));
    if (d_act_toggle_comments)
        d_act_toggle_comments->setText(tr("Show/Hide Comments"));
    if (d_act_toggle_tabbar)
        d_act_toggle_tabbar->setText(tr("Column Type && Format Panel"));
    if (d_act_table_dims)
        d_act_table_dims->setText(tr("Worksheet Dimensions..."));
    if (d_act_options)
        d_act_options->setText(tr("&Options..."));
    if (d_act_shortcuts)
        d_act_shortcuts->setText(tr("&Keyboard Shortcuts..."));

    populateFileMenu();
    populateEditMenu();
    populateViewMenu();
    populateInsertMenu();
    populateStatisticsMenu(d_last_menu_kind);
    populateGadgetsMenu();
    populatePreferencesMenu();
    populateHelpMenu();
    if (d_active)
        syncOriginShortcutsForWindow(d_last_menu_kind);
}

void OriginStyleUiManager::syncOriginShortcutsForWindow(WindowKind kind)
{
    if (!d_app)
        return;
    // Ctrl+Q opens Set Column Values on a Worksheet in OriginPro instead of quitting the app.
    if (d_app->actionCloseAllWindows)
        d_app->actionCloseAllWindows->setShortcut(QKeySequence());
    if (d_act_col_props)
        d_act_col_props->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Q));

    // Ctrl+J copies the Graph page in OriginPro (Note still uses Ctrl+J when Note is active).
    if (kind == WindowKind::Note) {
        if (d_app->actionNoteExecute)
            d_app->actionNoteExecute->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_J));
        if (d_app->actionCopyPageImage)
            d_app->actionCopyPageImage->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_C));
    } else {
        if (d_app->actionNoteExecute)
            d_app->actionNoteExecute->setShortcut(QKeySequence());
        if (d_app->actionCopyPageImage) {
            d_app->actionCopyPageImage->setShortcuts({ QKeySequence(Qt::CTRL | Qt::Key_J),
                                                       QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_C) });
        }
    }

    if (d_app->actionShowExplorer) {
        d_app->actionShowExplorer->setShortcuts(
                { QKeySequence(Qt::ALT | Qt::Key_1), QKeySequence(Qt::CTRL | Qt::Key_E) });
    }
    if (d_app->actionShowLog)
        d_app->actionShowLog->setShortcut(QKeySequence(Qt::ALT | Qt::Key_2));
#ifdef SCRIPTING_CONSOLE
    if (d_app->actionShowConsole)
        d_app->actionShowConsole->setShortcut(QKeySequence(Qt::ALT | Qt::Key_3));
#endif
    if (d_act_find_replace)
        d_act_find_replace->setShortcut(QKeySequence::Find);
}

void OriginStyleUiManager::restoreClassicShortcuts()
{
    if (!d_app)
        return;
    if (d_act_find_replace)
        d_act_find_replace->setShortcut(QKeySequence());
    if (d_act_col_props)
        d_act_col_props->setShortcut(QKeySequence());
    if (d_app->actionCloseAllWindows)
        d_app->actionCloseAllWindows->setShortcut(ApplicationWindow::tr("Ctrl+Q"));
    if (d_app->actionNoteExecute)
        d_app->actionNoteExecute->setShortcut(ApplicationWindow::tr("Ctrl+J"));
    if (d_app->actionCopyPageImage)
        d_app->actionCopyPageImage->setShortcut(ApplicationWindow::tr("Ctrl+Alt+C"));
    if (d_app->actionShowExplorer)
        d_app->actionShowExplorer->setShortcut(ApplicationWindow::tr("Ctrl+E"));
    if (d_app->actionShowLog)
        d_app->actionShowLog->setShortcut(QKeySequence());
#ifdef SCRIPTING_CONSOLE
    if (d_app->actionShowConsole)
        d_app->actionShowConsole->setShortcut(QKeySequence());
#endif
}
