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
#include "MenuDisposal.h"
#include "ModernUiTheme.h"
#include "MultiLayer.h"
#include "MyWidget.h"
#include "Note.h"
#include "SettingsTransfer.h"
#include "SafeModalDialog.h"
#include "Table.h"
#include "UserAssist.h"
#include "Workbook.h"
#include "core/column/Column.h"
#include "future/matrix/future_Matrix.h"
#include "future/table/future_Table.h"

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QFileDialog>
#include <QFileInfo>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QRegularExpression>
#include <QThread>
#include <QTimer>
#include <QToolBar>
#include <QVector>

#include <algorithm>
#include <cmath>
#include <limits>

void MenuDisposal::deleteWhenIdle(const QVector<QPointer<QObject>> &objects, int delayMs)
{
    if (objects.isEmpty() || !qApp)
        return;
    QTimer::singleShot(delayMs, qApp, [objects]() {
        if (QThread::currentThread()->loopLevel() > 1 || QApplication::activeModalWidget()
            || QApplication::activePopupWidget()) {
            deleteWhenIdle(objects, 200);
            return;
        }
        for (const QPointer<QObject> &object : objects) {
            if (object)
                object->deleteLater();
        }
    });
}

namespace {

Matrix *gridXYZTableColumnsToMatrix(ApplicationWindow *app, Table *tbl, const QString &purpose)
{
    if (!app || !tbl)
        return nullptr;

    int xCol = -1;
    int yCol = -1;
    int zCol = -1;
    const QStringList selCols = tbl->selectedColumns();
    for (const QString &name : selCols) {
        const int idx = tbl->colIndex(name);
        if (idx < 0 || idx >= tbl->numCols())
            continue;
        const SciDAVis::PlotDesignation pd = tbl->colPlotDesignation(idx);
        if (pd == SciDAVis::X && xCol < 0)
            xCol = idx;
        else if (pd == SciDAVis::Y && yCol < 0)
            yCol = idx;
        else if (pd == SciDAVis::Z && zCol < 0)
            zCol = idx;
    }
    if (zCol < 0) {
        for (int c = 0; c < tbl->numCols(); ++c) {
            if (tbl->colPlotDesignation(c) == SciDAVis::Z) {
                zCol = c;
                break;
            }
        }
    }
    if (xCol < 0) {
        xCol = (zCol >= 0) ? tbl->colX(zCol) : -1;
        if (xCol < 0) {
            for (int c = 0; c < tbl->numCols(); ++c) {
                if (tbl->colPlotDesignation(c) == SciDAVis::X) {
                    xCol = c;
                    break;
                }
            }
        }
    }
    if (yCol < 0) {
        yCol = (zCol >= 0) ? tbl->colY(zCol) : -1;
        if (yCol < 0) {
            for (int c = 0; c < tbl->numCols(); ++c) {
                if (c != xCol && c != zCol && tbl->colPlotDesignation(c) == SciDAVis::Y) {
                    yCol = c;
                    break;
                }
            }
        }
    }
    // Fallback to first 3 columns if designations were not explicitly set to Z
    if ((xCol < 0 || yCol < 0 || zCol < 0) && tbl->numCols() >= 3) {
        QVector<int> picked;
        for (const QString &name : selCols) {
            const int idx = tbl->colIndex(name);
            if (idx >= 0 && !picked.contains(idx))
                picked.append(idx);
        }
        if (picked.size() >= 3) {
            xCol = picked[0];
            yCol = picked[1];
            zCol = picked[2];
        } else {
            if (xCol < 0)
                xCol = 0;
            if (yCol < 0)
                yCol = (xCol == 1) ? 0 : 1;
            if (zCol < 0) {
                for (int c = tbl->numCols() - 1; c >= 0; --c) {
                    if (c != xCol && c != yCol) {
                        zCol = c;
                        break;
                    }
                }
            }
        }
    }

    if (xCol < 0 || yCol < 0 || zCol < 0 || xCol == yCol || yCol == zCol || xCol == zCol) {
        if (!ApplicationWindow::isNonInteractiveContext(app)) {
            SafeModal::information(
                    app, purpose,
                    OriginStyleUiManager::tr(
                            "Please provide at least three columns (X, Y, and Z) in worksheet %1.")
                            .arg(tbl->name()));
        }
        return nullptr;
    }

    const Column *cx = tbl->column(xCol);
    const Column *cy = tbl->column(yCol);
    const Column *cz = tbl->column(zCol);
    if (!cx || !cy || !cz)
        return nullptr;

    const int nRows = qMin(cx->rowCount(), qMin(cy->rowCount(), cz->rowCount()));
    struct Pt3 {
        double x, y, z;
    };
    QVector<Pt3> pts;
    pts.reserve(nRows);
    double xMin = std::numeric_limits<double>::infinity();
    double xMax = -std::numeric_limits<double>::infinity();
    double yMin = std::numeric_limits<double>::infinity();
    double yMax = -std::numeric_limits<double>::infinity();

    for (int r = 0; r < nRows; ++r) {
        if (cx->isInvalid(r) || cy->isInvalid(r) || cz->isInvalid(r))
            continue;
        const double xv = cx->valueAt(r);
        const double yv = cy->valueAt(r);
        const double zv = cz->valueAt(r);
        if (!std::isfinite(xv) || !std::isfinite(yv) || !std::isfinite(zv))
            continue;
        pts.append({ xv, yv, zv });
        xMin = qMin(xMin, xv);
        xMax = qMax(xMax, xv);
        yMin = qMin(yMin, yv);
        yMax = qMax(yMax, yv);
    }

    if (pts.size() < 3) {
        if (!ApplicationWindow::isNonInteractiveContext(app)) {
            SafeModal::information(
                    app, purpose,
                    OriginStyleUiManager::tr(
                            "Need at least 3 valid numeric (X, Y, Z) rows in worksheet %1.")
                            .arg(tbl->name()));
        }
        return nullptr;
    }

    if (qAbs(xMax - xMin) < 1e-12) {
        xMin -= 0.5;
        xMax += 0.5;
    }
    if (qAbs(yMax - yMin) < 1e-12) {
        yMin -= 0.5;
        yMax += 0.5;
    }

    const int gridN = 31;
    const QString mName = app->generateUniqueName(app->defaultMatrixBaseName());
    Matrix *mat = app->newMatrix(mName, gridN, gridN);
    if (!mat)
        return nullptr;
    mat->setCoordinates(xMin, xMax, yMin, yMax);

    const double dx = (xMax - xMin) / double(gridN - 1);
    const double dy = (yMax - yMin) / double(gridN - 1);
    const double spanSq = (xMax - xMin) * (xMax - xMin) + (yMax - yMin) * (yMax - yMin);
    const double exactEpsSq = qMax(1e-24, spanSq * 1e-12);

    for (int r = 0; r < gridN; ++r) {
        const double gy = yMin + double(r) * dy;
        for (int c = 0; c < gridN; ++c) {
            const double gx = xMin + double(c) * dx;
            double wSum = 0.0;
            double wzSum = 0.0;
            bool exact = false;
            double exactZ = 0.0;
            for (const Pt3 &p : pts) {
                const double ddx = gx - p.x;
                const double ddy = gy - p.y;
                const double d2 = ddx * ddx + ddy * ddy;
                if (d2 <= exactEpsSq) {
                    exact = true;
                    exactZ = p.z;
                    break;
                }
                const double w = 1.0 / d2;
                wSum += w;
                wzSum += w * p.z;
            }
            mat->setCell(r, c, exact ? exactZ : (wSum > 0.0 ? wzSum / wSum : 0.0));
        }
    }
    mat->notifyChanges();
    return mat;
}

} // namespace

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
    makeMenu(d_menu_connectivity, QStringLiteral("OriginMenu_Connectivity"), tr("Co&nnectivity"));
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
            MenuDisposal::clearDeferred(d_menu_recalc);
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
    d_act_import_opj = new QAction(IconLoader::duotoneIcon(QStringLiteral("import-opj"), 20, false),
                                   tr("Import Origin Project (.opj/.opju)..."), this);
    d_act_import_opj->setObjectName(QStringLiteral("OriginActImportOpj"));
    connect(d_act_import_opj, &QAction::triggered, this, [this]() {
        if (!d_app || ApplicationWindow::isNonInteractiveContext(d_app))
            return;
        QPointer<OriginStyleUiManager> self(this);
        QPointer<ApplicationWindow> appGuard(d_app);
        SafeWidgetGuard<QFileDialog> dlgGuard{ QPointer<QFileDialog>(new QFileDialog(
                appGuard.data(), tr("Import Origin OPJ / OPJU Project"), appGuard->workingDir,
                tr("Origin Projects (*.opj *.OPJ *.opju *.OPJU);;All Files (*)"))) };
        if (!dlgGuard.ptr)
            return;
        dlgGuard.ptr->setFileMode(QFileDialog::ExistingFile);
        dlgGuard.ptr->setAcceptMode(QFileDialog::AcceptOpen);
        const int res = dlgGuard.ptr->exec();
        if (!self || !appGuard || !dlgGuard.ptr || res != QDialog::Accepted)
            return;
        const QStringList selected = dlgGuard.ptr->selectedFiles();
        const QString fn = selected.isEmpty() ? QString() : selected.first();
        if (!fn.isEmpty()) {
            appGuard->workingDir = QFileInfo(fn).absolutePath();
            appGuard->importOPJ(fn);
        }
    });

    d_act_copy_with_headers =
            new QAction(IconLoader::duotoneIcon(QStringLiteral("copy"), 20, false),
                        tr("Copy (Including Labels)"), this);
    d_act_copy_with_headers->setObjectName(QStringLiteral("OriginActCopyWithHeaders"));
    connect(d_act_copy_with_headers, &QAction::triggered, this, [this]() {
        if (!d_app)
            return;
        if (Table *tbl = qobject_cast<Table *>(d_app->activeWindow()))
            tbl->copySelectionWithHeaders();
    });

    d_act_find_replace = new QAction(IconLoader::duotoneIcon(QStringLiteral("find"), 20, false),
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
            new QAction(IconLoader::duotoneIcon(QStringLiteral("sort-table"), 20, false),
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
            new QAction(IconLoader::duotoneIcon(QStringLiteral("curve-normalize"), 20, false),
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

    d_act_col_props = new QAction(IconLoader::duotoneIcon(QStringLiteral("col-formula"), 20, false),
                                  tr("Column Properties && F(x)=..."), this);
    d_act_col_props->setObjectName(QStringLiteral("OriginActColProperties"));
    d_act_col_props->setShortcutContext(Qt::WindowShortcut);
    if (d_app)
        d_app->addAction(d_act_col_props);
    connect(d_act_col_props, &QAction::triggered, this, [this]() {
        if (!d_app)
            return;
        if (Table *tbl = qobject_cast<Table *>(d_app->activeWindow())) {
            tbl->showColumnPropertiesDialog(qMax(0, tbl->firstSelectedColumn()));
        } else if (Matrix *mat = qobject_cast<Matrix *>(d_app->activeWindow())) {
            if (mat->d_future_matrix)
                mat->d_future_matrix->editFormula();
        }
    });

    d_act_col_type_format =
            new QAction(IconLoader::duotoneIcon(QStringLiteral("settings"), 20, false),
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
            new QAction(IconLoader::duotoneIcon(QStringLiteral("table-dimensions"), 20, false),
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

    d_act_options = new QAction(IconLoader::duotoneIcon(QStringLiteral("settings"), 20, false),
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

    auto registerWindowAction = [this](QAction *act, const QString &objName) {
        if (!act)
            return;
        act->setObjectName(objName);
        if (d_app)
            d_app->addAction(act);
    };

    d_act_import_wizard =
            new QAction(IconLoader::duotoneIcon(QStringLiteral("import-csv"), 20, false),
                        tr("Import &Wizard..."), this);
    registerWindowAction(d_act_import_wizard, QStringLiteral("OriginActImportWizard"));
    connect(d_act_import_wizard, &QAction::triggered, this, [this]() {
        if (d_app)
            d_app->importASCII();
    });

    d_act_go_to_cell = new QAction(IconLoader::duotoneIcon(QStringLiteral("find"), 20, false),
                                   tr("&Go to Cell..."), this);
    registerWindowAction(d_act_go_to_cell, QStringLiteral("OriginActGoToCell"));
    connect(d_act_go_to_cell, &QAction::triggered, this, [this]() {
        if (!d_app)
            return;
        if (Table *tbl = qobject_cast<Table *>(d_app->activeWindow())) {
            if (tbl->d_future_table)
                tbl->d_future_table->goToCell();
        }
    });

    d_act_add_column = new QAction(IconLoader::duotoneIcon(QStringLiteral("col-add"), 20, false),
                                   tr("Add Co&lumn"), this);
    registerWindowAction(d_act_add_column, QStringLiteral("OriginActAddColumn"));
    connect(d_act_add_column, &QAction::triggered, this, [this]() {
        if (!d_app)
            return;
        if (Table *tbl = qobject_cast<Table *>(d_app->activeWindow()))
            tbl->addCol();
    });

    d_act_paste_transposed = new QAction(IconLoader::duotoneIcon(QStringLiteral("paste"), 20, false),
                                         tr("Paste Transp&osed"), this);
    d_act_paste_transposed->setObjectName(QStringLiteral("OriginActPasteTransposed"));
    connect(d_act_paste_transposed, &QAction::triggered, this, [this]() {
        if (!d_app)
            return;
        if (Table *tbl = qobject_cast<Table *>(d_app->activeWindow())) {
            if (tbl->d_future_table)
                tbl->d_future_table->pasteIntoSelectionTransposed();
        }
    });

    d_act_customize_toolbars =
            new QAction(IconLoader::duotoneIcon(QStringLiteral("settings"), 20, false),
                        tr("C&ustomize Toolbars..."), this);
    registerWindowAction(d_act_customize_toolbars, QStringLiteral("OriginActCustomizeToolbars"));
    connect(d_act_customize_toolbars, &QAction::triggered, this,
            [this]() { showCustomizeToolbarsDialog(); });

    d_act_ws_props =
            new QAction(IconLoader::duotoneIcon(QStringLiteral("table-dimensions"), 20, false),
                        tr("Worksheet &Properties..."), this);
    registerWindowAction(d_act_ws_props, QStringLiteral("OriginActWorksheetProperties"));
    connect(d_act_ws_props, &QAction::triggered, this, [this]() {
        if (!d_app || ApplicationWindow::isNonInteractiveContext(d_app))
            return;
        if (Table *tbl = qobject_cast<Table *>(d_app->activeWindow())) {
            if (tbl->d_future_table)
                tbl->d_future_table->dimensionsDialog();
        }
    });

    d_act_replot = new QAction(IconLoader::duotoneIcon(QStringLiteral("recalc-now"), 20, false),
                               tr("Re&fresh / Replot"), this);
    registerWindowAction(d_act_replot, QStringLiteral("OriginActReplot"));
    connect(d_act_replot, &QAction::triggered, this, [this]() {
        if (!d_app)
            return;
        if (MultiLayer *ml = qobject_cast<MultiLayer *>(d_app->activeWindow())) {
            for (Graph *g : ml->layersList()) {
                if (g)
                    g->replot();
            }
        } else if (Graph3D *g3 = qobject_cast<Graph3D *>(d_app->activeWindow())) {
            g3->update();
        }
    });

    d_act_whole_page = new QAction(IconLoader::duotoneIcon(QStringLiteral("fit-page"), 20, false),
                                   tr("&Whole Page"), this);
    registerWindowAction(d_act_whole_page, QStringLiteral("OriginActWholePage"));
    connect(d_act_whole_page, &QAction::triggered, this, [this]() {
        if (!d_app)
            return;
        if (MultiLayer *ml = qobject_cast<MultiLayer *>(d_app->activeWindow()))
            ml->fitPageZoomToViewport();
    });

    d_act_page_zoom_in = new QAction(IconLoader::duotoneIcon(QStringLiteral("zoom-in"), 20, false),
                                     tr("Zoom &In (Page)"), this);
    registerWindowAction(d_act_page_zoom_in, QStringLiteral("OriginActPageZoomIn"));
    connect(d_act_page_zoom_in, &QAction::triggered, this, [this]() {
        if (!d_app)
            return;
        if (MultiLayer *ml = qobject_cast<MultiLayer *>(d_app->activeWindow()))
            ml->setPageZoom(MultiLayer::nextPageZoomStep(ml->pageZoom(), true));
    });

    d_act_page_zoom_out = new QAction(IconLoader::duotoneIcon(QStringLiteral("zoom-out"), 20, false),
                                      tr("Zoom &Out (Page)"), this);
    registerWindowAction(d_act_page_zoom_out, QStringLiteral("OriginActPageZoomOut"));
    connect(d_act_page_zoom_out, &QAction::triggered, this, [this]() {
        if (!d_app)
            return;
        if (MultiLayer *ml = qobject_cast<MultiLayer *>(d_app->activeWindow()))
            ml->setPageZoom(MultiLayer::nextPageZoomStep(ml->pageZoom(), false));
    });

    d_act_learning_center =
            new QAction(IconLoader::duotoneIcon(QStringLiteral("sample-gallery"), 20, false),
                        tr("&Learning Center..."), this);
    registerWindowAction(d_act_learning_center, QStringLiteral("OriginActLearningCenter"));
    connect(d_act_learning_center, &QAction::triggered, this, [this]() {
        if (d_app)
            d_app->showSampleGalleryDialog();
    });

    d_act_plot_xyz_contour =
            new QAction(IconLoader::duotoneIcon(QStringLiteral("plot-contour"), 20, false),
                        tr("Contour from &XYZ..."), this);
    d_act_plot_xyz_contour->setObjectName(QStringLiteral("OriginActPlotXyzContour"));
    connect(d_act_plot_xyz_contour, &QAction::triggered, this, [this]() {
        if (!d_app)
            return;
        Table *tbl = qobject_cast<Table *>(d_app->activeWindow());
        if (Matrix *mat = gridXYZTableColumnsToMatrix(d_app, tbl, tr("Contour from XYZ")))
            d_app->plotContour(mat);
    });

    d_act_plot_xyz_heatmap =
            new QAction(IconLoader::duotoneIcon(QStringLiteral("plot-heatmap"), 20, false),
                        tr("&Heatmap from XYZ..."), this);
    d_act_plot_xyz_heatmap->setObjectName(QStringLiteral("OriginActPlotXyzHeatmap"));
    connect(d_act_plot_xyz_heatmap, &QAction::triggered, this, [this]() {
        if (!d_app)
            return;
        Table *tbl = qobject_cast<Table *>(d_app->activeWindow());
        if (Matrix *mat = gridXYZTableColumnsToMatrix(d_app, tbl, tr("Heatmap from XYZ")))
            d_app->plotColorMap(mat);
    });

    d_act_plot_xyz_surface =
            new QAction(IconLoader::duotoneIcon(QStringLiteral("plot-3d-surface"), 20, false),
                        tr("3D Surfac&e from XYZ..."), this);
    d_act_plot_xyz_surface->setObjectName(QStringLiteral("OriginActPlotXyzSurface"));
    connect(d_act_plot_xyz_surface, &QAction::triggered, this, [this]() {
        if (!d_app)
            return;
        Table *tbl = qobject_cast<Table *>(d_app->activeWindow());
        if (Matrix *mat = gridXYZTableColumnsToMatrix(d_app, tbl, tr("3D Surface from XYZ"))) {
            d_app->activateSubWindow(mat);
            d_app->plot3DWireSurface();
        }
    });

    // Attach remaining key-bound Origin helper actions to d_app so shortcuts trigger globally.
    for (QAction *a : { d_act_col_props, d_act_find_replace, d_act_options }) {
        if (a && d_app)
            d_app->addAction(a);
    }

    connect(d_menu_window, &QMenu::aboutToShow, this, [this]() {
        if (!d_app || !d_menu_window)
            return;
        // Empty the Origin Window menu first: while it still shows the actions of the classic
        // Window menu, windowsMenuAboutToShow() cannot delete them and they piled up.
        MenuDisposal::clearDeferred(d_menu_window);
        d_app->windowsMenuAboutToShow();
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
    connect(d_menu_data, &QMenu::aboutToShow, this, [this]() {
        if (d_app)
            d_app->syncDataMenuCurveActions();
    });
    connect(d_menu_data, &QMenu::aboutToHide, this, [this]() {
        if (!d_app)
            return;
        // The curve context menu and the command palette share these actions.
        for (QAction *a : { d_app->actionEditCurveRange, d_app->actionCurveFullRange,
                            d_app->actionHideCurve, d_app->actionHideOtherCurves })
            a->setEnabled(true);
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
    populateConnectivityMenu();
    populatePreferencesMenu();
    populateHelpMenu();
    d_has_built_menus_once = true;
    for (QMenu *m : { d_menu_file.data(),      d_menu_edit.data(),       d_menu_view.data(),
                      d_menu_toolbars.data(),  d_menu_data.data(),       d_menu_plot.data(),
                      d_menu_column.data(),    d_menu_worksheet.data(),  d_menu_graph.data(),
                      d_menu_matrix.data(),    d_menu_format.data(),     d_menu_insert.data(),
                      d_menu_analysis.data(),  d_menu_statistics.data(), d_menu_gadgets.data(),
                      d_menu_connectivity.data(), d_menu_tools.data(),   d_menu_preferences.data(),
                      d_menu_window.data(),    d_menu_help.data(),       d_menu_recalc.data() }) {
        if (!m)
            continue;
        QPointer<QMenu> safeMenu(m);
        QPointer<ApplicationWindow> safeApp(d_app);
        connect(m, &QMenu::aboutToShow, this, [safeMenu, safeApp]() {
            if (safeMenu && safeApp)
                MenuDisposal::refreshMenuGeometry(safeMenu.data(), &safeApp->appFont);
        });
    }
    refreshOriginMenuGeometries();
}

void OriginStyleUiManager::populateFileMenu()
{
    if (!d_app || !d_menu_file)
        return;
    MenuDisposal::clearWithSubmenusDeferred(d_menu_file);

    QMenu *newSub = d_menu_file->addMenu(tr("&New"));
    newSub->setObjectName(QStringLiteral("OriginMenu_File_New"));
    newSub->setFont(d_app->appFont);
    if (d_app->actionNewProject)
        newSub->addAction(d_app->actionNewProject);
    // A-13: single Workbook entry in New submenu (avoid duplicating New Table + New Workbook)
    if (WorkbookManager *wb = WorkbookManager::instance(d_app)) {
        if (QAction *wbAct = wb->newWorkbookAction())
            newSub->addAction(wbAct);
    } else if (d_app->actionNewTable) {
        newSub->addAction(d_app->actionNewTable);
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
    if (d_act_import_wizard)
        importSub->addAction(d_act_import_wizard);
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
    MenuDisposal::clearDeferred(d_menu_edit);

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
    if (d_app->actionCopyGraphOle)
        d_menu_edit->addAction(d_app->actionCopyGraphOle);
    if (d_app->actionCopyPageImage)
        d_menu_edit->addAction(d_app->actionCopyPageImage);
    if (d_app->actionPasteSelection)
        d_menu_edit->addAction(d_app->actionPasteSelection);
    if (d_act_paste_transposed)
        d_menu_edit->addAction(d_act_paste_transposed);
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
    MenuDisposal::clearDeferred(d_menu_view);

    if (d_menu_toolbars) {
        MenuDisposal::clearDeferred(d_menu_toolbars);
        for (QToolBar *tb : originToolBars()) {
            if (tb && tb->toggleViewAction())
                d_menu_toolbars->addAction(tb->toggleViewAction());
        }
        if (d_side_rail && d_side_rail->toggleViewAction()) {
            d_menu_toolbars->addSeparator();
            d_menu_toolbars->addAction(d_side_rail->toggleViewAction());
        }
        if (d_act_customize_toolbars) {
            d_menu_toolbars->addSeparator();
            d_menu_toolbars->addAction(d_act_customize_toolbars);
        }
        if (d_app->locktoolbar) {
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

    d_menu_view->addSeparator();
    if (d_act_page_zoom_in)
        d_menu_view->addAction(d_act_page_zoom_in);
    if (d_act_page_zoom_out)
        d_menu_view->addAction(d_act_page_zoom_out);
    if (d_act_whole_page)
        d_menu_view->addAction(d_act_whole_page);
    if (d_app->actionToggleFocusHudMode)
        d_menu_view->addAction(d_app->actionToggleFocusHudMode);
    if (d_app->actionTogglePageView)
        d_menu_view->addAction(d_app->actionTogglePageView);
    if (d_app->actionToggleMiniToolbar)
        d_menu_view->addAction(d_app->actionToggleMiniToolbar);

    d_menu_view->addSeparator();
    if (d_app->actionWorkspaceLayoutTabbed)
        d_menu_view->addAction(d_app->actionWorkspaceLayoutTabbed);
    if (d_app->actionWorkspaceLayoutSplit)
        d_menu_view->addAction(d_app->actionWorkspaceLayoutSplit);
    if (d_app->actionWorkspaceLayoutMdi)
        d_menu_view->addAction(d_app->actionWorkspaceLayoutMdi);
}

void OriginStyleUiManager::populateDataMenu(WindowKind kind)
{
    if (!d_app || !d_menu_data)
        return;
    MenuDisposal::clearDeferred(d_menu_data);

    if (kind == WindowKind::Graph2D) {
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
        // A-13: Avoid duplicating File->Import / Worksheet->Sort / Column->Set Column Values;
        // keep Data focused on Go to Cell, Normalize, and Recalculation.
        if (d_act_go_to_cell)
            d_menu_data->addAction(d_act_go_to_cell);
        if (d_act_normalize_cols)
            d_menu_data->addAction(d_act_normalize_cols);
        if (d_menu_recalc) {
            d_menu_data->addSeparator();
            d_menu_data->addMenu(d_menu_recalc);
        }
    }
}

void OriginStyleUiManager::populatePlotMenu(WindowKind kind)
{
    if (!d_app || !d_menu_plot)
        return;
    MenuDisposal::clearWithSubmenusDeferred(d_menu_plot);

    auto makeSub = [this](const QString &objName, const QString &title) -> QMenu * {
        QMenu *sub = d_menu_plot->addMenu(title);
        sub->setObjectName(objName);
        sub->setFont(d_app->appFont);
        return sub;
    };

    if (kind == WindowKind::Matrix) {
        QMenu *contourSub = makeSub(QStringLiteral("OriginMenu_Plot_Contour"), tr("&Contour"));
        if (d_app->actionColorMap)
            contourSub->addAction(d_app->actionColorMap);
        if (d_app->actionContourMap)
            contourSub->addAction(d_app->actionContourMap);
        if (d_app->actionGrayMap)
            contourSub->addAction(d_app->actionGrayMap);

        QMenu *plot3DSub = makeSub(QStringLiteral("OriginMenu_Plot_3D"), tr("&3D"));
        if (d_app->actionPlot3DWireFrame)
            plot3DSub->addAction(d_app->actionPlot3DWireFrame);
        if (d_app->actionPlot3DHiddenLine)
            plot3DSub->addAction(d_app->actionPlot3DHiddenLine);
        if (d_app->actionPlot3DPolygons)
            plot3DSub->addAction(d_app->actionPlot3DPolygons);
        if (d_app->actionPlot3DWireSurface)
            plot3DSub->addAction(d_app->actionPlot3DWireSurface);
        plot3DSub->addSeparator();
        if (d_app->actionPlot3DBars)
            plot3DSub->addAction(d_app->actionPlot3DBars);
        if (d_app->actionPlot3DScatter)
            plot3DSub->addAction(d_app->actionPlot3DScatter);
        return;
    }

    auto addProxyAction = [](QMenu *targetMenu, QAction *src, const QString &textOverride) {
        if (!targetMenu || !src)
            return;
        QAction *proxy = new QAction(src->icon(), textOverride, targetMenu);
        proxy->setEnabled(src->isEnabled());
        proxy->setToolTip(src->toolTip());
        proxy->setCheckable(src->isCheckable());
        if (src->isCheckable())
            proxy->setChecked(src->isChecked());
        QObject::connect(proxy, &QAction::triggered, src, &QAction::trigger);
        targetMenu->addAction(proxy);
    };

    // A-03 & A-42: 8 OriginPro category submenus
    QMenu *basic2d = makeSub(QStringLiteral("OriginMenu_Plot_Basic2D"), tr("Basic &2D"));
    for (QAction *a : { d_app->actionPlotL, d_app->actionPlotP, d_app->actionPlotLP,
                        d_app->actionPlotVerticalDropLines }) {
        if (a)
            basic2d->addAction(a);
    }
    addProxyAction(basic2d, d_app->actionPlotSpline, tr("Spl&ine"));
    for (QAction *a : { d_app->actionPlotVertSteps, d_app->actionPlotHorSteps,
                        d_app->actionPlotBubble }) {
        if (a)
            basic2d->addAction(a);
    }
    addProxyAction(basic2d, ExtraPlotTypes::action(d_app, ExtraPlotTypes::ActColorScatter),
                   tr("Color-Mapped S&catter (Z)..."));

    QMenu *barPieArea = makeSub(QStringLiteral("OriginMenu_Plot_BarPieArea"), tr("&Bar, Pie, Area"));
    for (QAction *a : { d_app->actionPlotVerticalBars, d_app->actionPlotStackedBars,
                        d_app->actionPlotStackedBars100, d_app->actionPlotHorizontalBars,
                        d_app->actionPlotStackedHorizontalBars,
                        d_app->actionPlotStackedHorizontalBars100 }) {
        if (a)
            barPieArea->addAction(a);
    }
    barPieArea->addSeparator();
    for (QAction *a : { d_app->actionPlotArea, d_app->actionPlotStackedArea, d_app->actionPlotPie }) {
        if (a)
            barPieArea->addAction(a);
    }

    QMenu *multiPanel = makeSub(QStringLiteral("OriginMenu_Plot_MultiPanel"),
                                tr("Multi-&Panel / Multi-Axis"));
    for (QAction *a : { d_app->actionPlotDoubleY, d_app->actionPlotYOffsetStack,
                        d_app->actionPlot2VerticalLayers, d_app->actionPlot2HorizontalLayers,
                        d_app->actionPlot4Layers, d_app->actionPlotStackedLayers }) {
        if (a)
            multiPanel->addAction(a);
    }

    QMenu *statSub = makeSub(QStringLiteral("OriginMenu_Plot_Statistical"), tr("&Statistical"));
    for (QAction *a : { d_app->actionPlotHistogram,
                        ExtraPlotTypes::action(d_app, ExtraPlotTypes::ActHistogramCumulative),
                        d_app->actionPlotStackedHistograms, d_app->actionBoxPlot,
                        d_app->actionPlotGroupedBox, d_app->actionPlotViolin,
                        d_app->actionPlotPareto, d_app->actionPlotQQ,
                        ExtraPlotTypes::action(d_app, ExtraPlotTypes::ActLognormalProbability),
                        ExtraPlotTypes::action(d_app, ExtraPlotTypes::ActGumbelProbability),
                        d_app->actionPlotScatterMatrix }) {
        if (a)
            statSub->addAction(a);
    }

    QMenu *contourSub = makeSub(QStringLiteral("OriginMenu_Plot_Contour"), tr("&Contour"));
    if (d_act_plot_xyz_contour)
        contourSub->addAction(d_act_plot_xyz_contour);
    if (d_act_plot_xyz_heatmap)
        contourSub->addAction(d_act_plot_xyz_heatmap);
    if (QAction *dens = ExtraPlotTypes::action(d_app, ExtraPlotTypes::ActDensity2D))
        contourSub->addAction(dens);

    QMenu *spec2d = makeSub(QStringLiteral("OriginMenu_Plot_Specialized2D"),
                            tr("Spec&ialized 2D"));
    for (QAction *a : { d_app->actionPlotPolarData, d_app->actionPlotTernary,
                        d_app->actionPlotVectXYXY, d_app->actionPlotVectXYAM }) {
        if (a)
            spec2d->addAction(a);
    }
    addProxyAction(spec2d, ExtraPlotTypes::action(d_app, ExtraPlotTypes::ActPoleFigure),
                   tr("Pole &Figure (XRD)..."));

    QMenu *plot3DSub = makeSub(QStringLiteral("OriginMenu_Plot_3D"), tr("&3D"));
    for (QAction *a : { d_act_plot_xyz_surface, d_app->actionPlot3DScatter,
                        d_app->actionPlot3DTrajectory, d_app->actionPlot3DBars,
                        d_app->actionPlot3DRibbon }) {
        if (a)
            plot3DSub->addAction(a);
    }

    QMenu *tplLib = makeSub(QStringLiteral("OriginMenu_Plot_TemplateLibrary"),
                            tr("Template &Library"));
    if (d_app->actionApplyTableTemplate)
        tplLib->addAction(d_app->actionApplyTableTemplate);
    if (d_app->actionOpenTemplate)
        tplLib->addAction(d_app->actionOpenTemplate);
    if (d_app->actionSaveTemplate)
        tplLib->addAction(d_app->actionSaveTemplate);
}

static QObject *findTableLangFilter(Table *tbl)
{
    if (!tbl || !tbl->d_future_table)
        return nullptr;
    return tbl->d_future_table->findChild<QObject *>(QStringLiteral("_tg_table_lang_flt"),
                                                     Qt::FindDirectChildrenOnly);
}

void OriginStyleUiManager::populateColumnMenu(Table *tbl)
{
    if (!d_app || !d_menu_column)
        return;
    if (d_last_col_menu_table) {
        disconnect(d_menu_column, nullptr, d_last_col_menu_table.data(), nullptr);
        if (d_last_col_menu_table->d_future_table)
            disconnect(d_menu_column, nullptr, d_last_col_menu_table->d_future_table, nullptr);
        if (QObject *oldFlt = findTableLangFilter(d_last_col_menu_table.data()))
            d_menu_column->removeEventFilter(oldFlt);
    }
    MenuDisposal::clearWithSubmenusDeferred(d_menu_column);
    d_last_col_menu_table = tbl;

    if (tbl && tbl->d_future_table) {
        tbl->d_future_table->createColumnMenu(d_menu_column);
        if (QObject *flt = findTableLangFilter(tbl)) {
            d_menu_column->removeEventFilter(flt);
            d_menu_column->installEventFilter(flt);
        }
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
        if (QObject *oldFlt = findTableLangFilter(d_last_ws_menu_table.data()))
            d_menu_worksheet->removeEventFilter(oldFlt);
    }
    MenuDisposal::clearWithSubmenusDeferred(d_menu_worksheet);
    d_last_ws_menu_table = tbl;

    if (tbl && tbl->d_future_table) {
        tbl->d_future_table->fillProjectMenu(d_menu_worksheet);
        if (QObject *flt = findTableLangFilter(tbl)) {
            d_menu_worksheet->removeEventFilter(flt);
            d_menu_worksheet->installEventFilter(flt);
        }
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
            }
        }
        d_menu_worksheet->setTitle(tr("Wor&ksheet"));
        d_menu_worksheet->addSeparator();
    }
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
    MenuDisposal::clearWithSubmenusDeferred(d_menu_graph);

    if (kind == WindowKind::Graph3D) {
        if (d_act_replot)
            d_menu_graph->addAction(d_act_replot);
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

    if (d_app->actionShowCurvesDialog)
        d_menu_graph->addAction(d_app->actionShowCurvesDialog);

    // A-25: New Layer (Axes) submenu + Extract to Graph / Layers
    QMenu *newLayerSub = d_menu_graph->addMenu(tr("New Layer (A&xes)"));
    newLayerSub->setObjectName(QStringLiteral("OriginMenu_Graph_NewLayer"));
    newLayerSub->setFont(d_app->appFont);
    if (d_app->actionAddLayer)
        newLayerSub->addAction(d_app->actionAddLayer);
    newLayerSub->addSeparator();
    newLayerSub->addAction(tr("Linked: &Top X"), d_app.data(), SLOT(addLinkedTopXLayer()));
    newLayerSub->addAction(tr("Linked: &Right Y"), d_app.data(), SLOT(addLinkedRightYLayer()));
    if (d_app->actionAddLinkedLayer)
        newLayerSub->addAction(d_app->actionAddLinkedLayer);
    newLayerSub->addSeparator();
    newLayerSub->addAction(tr("Independent: Ri&ght Y"), d_app.data(),
                           SLOT(addIndependentRightYLayer()));
    newLayerSub->addAction(tr("Independent: T&op X"), d_app.data(),
                           SLOT(addIndependentTopXLayer()));
    newLayerSub->addAction(tr("Independent: &Both (Top X + Right Y)"), d_app.data(),
                           SLOT(addIndependentTopRightLayer()));
    if (d_app->actionAddInsetLayer) {
        newLayerSub->addSeparator();
        newLayerSub->addAction(d_app->actionAddInsetLayer);
    }

    QAction *actExtGraph =
            d_menu_graph->addAction(tr("Extract to &Graph"), d_app.data(), SLOT(extractToGraph()));
    actExtGraph->setObjectName(QStringLiteral("OriginActExtractToGraph"));
    QAction *actExtLayers = d_menu_graph->addAction(tr("Extract to La&yers"), d_app.data(),
                                                    SLOT(extractToLayers()));
    actExtLayers->setObjectName(QStringLiteral("OriginActExtractToLayers"));

    d_menu_graph->addSeparator();
    if (d_app->actionAutomaticLayout)
        d_menu_graph->addAction(d_app->actionAutomaticLayout);
    if (d_app->actionMergeGraphs)
        d_menu_graph->addAction(d_app->actionMergeGraphs);
    if (d_app->actionDeleteLayer)
        d_menu_graph->addAction(d_app->actionDeleteLayer);
    if (d_app->actionShowLayerDialog)
        d_menu_graph->addAction(d_app->actionShowLayerDialog);

    d_menu_graph->addSeparator();
    if (d_app->actionWaterfallStackOffset)
        d_menu_graph->addAction(d_app->actionWaterfallStackOffset);
    if (d_app->actionResetStackOffsets)
        d_menu_graph->addAction(d_app->actionResetStackOffsets);
    if (d_app->actionBatchPlot)
        d_menu_graph->addAction(d_app->actionBatchPlot);

    d_menu_graph->addSeparator();
    if (d_app->actionFitPageToLayers)
        d_menu_graph->addAction(d_app->actionFitPageToLayers);
    if (d_app->actionFitLayersToPage)
        d_menu_graph->addAction(d_app->actionFitLayersToPage);
    if (d_app->actionUnzoom)
        d_menu_graph->addAction(d_app->actionUnzoom);
    if (d_act_replot)
        d_menu_graph->addAction(d_act_replot);

    // P5: Surface PowerPoint (.pptx / Editable OLE) and Figure Presets directly in Graph menu
    QAction *actPptx = d_app->findChild<QAction *>(QStringLiteral("actionSendToPowerPoint"));
    if (actPptx || d_app->actionCopyGraphOle || d_app->stylePresetsMenu) {
        d_menu_graph->addSeparator();
        QMenu *pptSub = d_menu_graph->addMenu(tr("PowerPoint && Figure &Presets"));
        pptSub->setObjectName(QStringLiteral("OriginMenu_Graph_PowerPointPresets"));
        pptSub->setFont(d_app->appFont);
        if (actPptx)
            pptSub->addAction(actPptx);
        if (d_app->actionCopyGraphOle)
            pptSub->addAction(d_app->actionCopyGraphOle);
        if (d_app->stylePresetsMenu) {
            pptSub->addSeparator();
            pptSub->addMenu(d_app->stylePresetsMenu);
        }
    }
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
    MenuDisposal::clearWithSubmenusDeferred(d_menu_matrix);
    d_last_mat_menu_matrix = mat;

    QPointer<QAction> prevMatFormula = d_act_mat_formula;
    d_act_mat_formula.clear();
    if (mat && mat->d_future_matrix) {
        const bool isActiveMat = d_active && (qobject_cast<Matrix *>(d_app->activeWindow()) == mat);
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
                       || mt == QLatin1String("Set C&oordinates")
                       || mt == QString::fromUtf8("XY 座標範囲の設定(&C)")
                       || mt == QString::fromUtf8("XY 座標範囲の設定(&O)")) {
                ma->setText(tr("Set C&oordinates"));
            } else if (mt == QLatin1String("Set Display &Format")
                       || mt == QLatin1String("Set Displa&y Format")
                       || mt == QString::fromUtf8("数値表示書式の設定(&F)")
                       || mt == QString::fromUtf8("数値表示書式の設定(&Y)")) {
                ma->setText(tr("Set Displa&y Format"));
            } else if (mt == QLatin1String("&Import Image")
                       || mt == QLatin1String("Im&port Image")
                       || mt == QString::fromUtf8("画像のインポート(&I)")
                       || mt == QString::fromUtf8("画像のインポート(&P)")) {
                ma->setText(tr("Im&port Image"));
            }
            if (ma->shortcut() == QKeySequence(Qt::ALT | Qt::Key_Q)
                || ma->shortcut() == QKeySequence(tr("Alt+Q"))
                || ma->shortcut() == QKeySequence(Qt::CTRL | Qt::Key_Q)
                || ma->objectName() == QLatin1String("OriginActMatrixFormula")) {
                d_act_mat_formula = ma;
                ma->setObjectName(QStringLiteral("OriginActMatrixFormula"));
                if (d_active) {
                    if (prevMatFormula && prevMatFormula != ma)
                        prevMatFormula->setShortcut(QKeySequence());
                    ma->setShortcut(isActiveMat ? QKeySequence(Qt::CTRL | Qt::Key_Q)
                                                : QKeySequence());
                    ma->setShortcutContext(Qt::WindowShortcut);
                } else {
                    // Inactive Origin menus must never overwrite active ToriGraph/Ribbon Alt+Q.
                    if (ma->shortcut() != QKeySequence(Qt::ALT | Qt::Key_Q))
                        ma->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Q));
                    ma->setShortcutContext(Qt::WindowShortcut);
                }
            }
        }
        if (!d_active && prevMatFormula && prevMatFormula != d_act_mat_formula
            && prevMatFormula->shortcut() == QKeySequence(Qt::CTRL | Qt::Key_Q)) {
            prevMatFormula->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Q));
        }
        d_menu_matrix->setTitle(tr("&Matrix"));
        d_menu_matrix->addSeparator();
    } else if (prevMatFormula) {
        if (d_active)
            prevMatFormula->setShortcut(QKeySequence());
        else if (prevMatFormula->shortcut() == QKeySequence(Qt::CTRL | Qt::Key_Q))
            prevMatFormula->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Q));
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
    MenuDisposal::clearWithSubmenusDeferred(d_menu_format);

    if (kind == WindowKind::Table) {
        // A-13: Column Properties lives in Column menu; Format keeps Type & Format and view/size items
        if (d_act_col_type_format)
            d_menu_format->addAction(d_act_col_type_format);
        d_menu_format->addSeparator();
        if (d_act_toggle_comments)
            d_menu_format->addAction(d_act_toggle_comments);
        if (d_act_toggle_tabbar)
            d_menu_format->addAction(d_act_toggle_tabbar);
        if (d_act_ws_props)
            d_menu_format->addAction(d_act_ws_props);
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

    // Graph2D (default) — Copy/Paste Format live in Edit; Format holds object/axis/page/alignment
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
    if (d_app->actionPageSetup)
        d_menu_format->addAction(d_app->actionPageSetup);
    if (d_app->actionShowPlotGeometryDialog)
        d_menu_format->addAction(d_app->actionShowPlotGeometryDialog);

    // A-35: Align & Order submenu
    QMenu *alignMenu = d_menu_format->addMenu(tr("Align && &Order"));
    alignMenu->setObjectName(QStringLiteral("OriginMenu_Format_AlignOrder"));
    alignMenu->setFont(d_app->appFont);
    alignMenu->addAction(tr("Align &Left"), d_app.data(), SLOT(alignObjectsLeft()));
    alignMenu->addAction(tr("Align &Right"), d_app.data(), SLOT(alignObjectsRight()));
    alignMenu->addAction(tr("Align &Top"), d_app.data(), SLOT(alignObjectsTop()));
    alignMenu->addAction(tr("Align &Bottom"), d_app.data(), SLOT(alignObjectsBottom()));
    alignMenu->addAction(tr("Align &Horizontal Center"), d_app.data(), SLOT(alignObjectsHCenter()));
    alignMenu->addAction(tr("Align &Vertical Center"), d_app.data(), SLOT(alignObjectsVCenter()));
    alignMenu->addSeparator();
    alignMenu->addAction(tr("Distribute Hori&zontally"), d_app.data(),
                         SLOT(distributeObjectsHorizontally()));
    alignMenu->addAction(tr("Distribute Vert&ically"), d_app.data(),
                         SLOT(distributeObjectsVertically()));
    alignMenu->addSeparator();
    alignMenu->addAction(tr("Same &Width"), d_app.data(), SLOT(makeObjectsSameWidth()));
    alignMenu->addAction(tr("Same H&eight"), d_app.data(), SLOT(makeObjectsSameHeight()));
    alignMenu->addAction(tr("Same &Size"), d_app.data(), SLOT(makeObjectsSameSize()));
    alignMenu->addSeparator();
    alignMenu->addAction(tr("Bring to &Front"), d_app.data(), SLOT(bringSelectedObjectToFront()));
    alignMenu->addAction(tr("Send to Bac&k"), d_app.data(), SLOT(sendSelectedObjectToBack()));
}

void OriginStyleUiManager::populateInsertMenu()
{
    if (!d_app || !d_menu_insert)
        return;
    MenuDisposal::clearDeferred(d_menu_insert);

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
    if (d_app->actionAddErrorBars)
        d_menu_insert->addAction(d_app->actionAddErrorBars);
    d_menu_insert->addAction(ExtraPlotTypes::action(d_app, ExtraPlotTypes::ActErrorBand));
    if (d_app->actionAddFunctionCurve)
        d_menu_insert->addAction(d_app->actionAddFunctionCurve);
}

void OriginStyleUiManager::populateAnalysisMenu(WindowKind kind)
{
    if (!d_app || !d_menu_analysis)
        return;
    MenuDisposal::clearWithSubmenusDeferred(d_menu_analysis);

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

    // A-10: Last Used / Open Last Dialog
    if (d_app->actionRunLastAnalysis)
        d_menu_analysis->addAction(d_app->actionRunLastAnalysis);
    if (d_app->actionReopenLastAnalysisDialog)
        d_menu_analysis->addAction(d_app->actionReopenLastAnalysisDialog);
    if (d_app->actionRunLastAnalysis || d_app->actionReopenLastAnalysisDialog)
        d_menu_analysis->addSeparator();

    if (d_app->materialsAnalysisMenu)
        d_menu_analysis->addMenu(d_app->materialsAnalysisMenu);
    if (d_app->curveMathMenu)
        d_menu_analysis->addMenu(d_app->curveMathMenu);

    // A-10 / C-92: Fitting submenu placing Linear Fit... (dialog) alongside Quick Linear Fit
    if (d_app->advFitMenu) {
        QMenu *fitSub = d_menu_analysis->addMenu(d_app->advFitMenu->title());
        fitSub->setObjectName(QStringLiteral("OriginMenu_Analysis_Fitting"));
        fitSub->setFont(d_app->appFont);
        if (d_app->actionShowLinearFitDialog)
            fitSub->addAction(d_app->actionShowLinearFitDialog);
        for (QAction *a : d_app->advFitMenu->actions()) {
            if (a && a != d_app->actionFitLinear)
                fitSub->addAction(a);
        }
    }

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
    MenuDisposal::clearWithSubmenusDeferred(d_menu_statistics);

    auto makeSub = [this](const QString &objName, const QString &title) -> QMenu * {
        QMenu *sub = d_menu_statistics->addMenu(title);
        sub->setObjectName(objName);
        sub->setFont(d_app->appFont);
        return sub;
    };

    // A-04: Hierarchical Statistics Menu
    QMenu *descSub =
            makeSub(QStringLiteral("OriginMenu_Statistics_Descriptive"), tr("&Descriptive Statistics"));
    if (kind == WindowKind::Table) {
        if (d_app->actionShowColStatistics)
            descSub->addAction(d_app->actionShowColStatistics);
        if (d_app->actionShowRowStatistics)
            descSub->addAction(d_app->actionShowRowStatistics);
        descSub->addSeparator();
    }
    for (QAction *a : { d_app->actionNormalityTest, d_app->actionOutlierTest,
                        d_app->actionCorrelationMatrix, d_app->actionConfidenceEllipse }) {
        if (a)
            descSub->addAction(a);
    }

    QMenu *hypSub =
            makeSub(QStringLiteral("OriginMenu_Statistics_Hypothesis"), tr("&Hypothesis Tests"));
    for (QAction *a : { d_app->actionOneSampleTTest, d_app->actionTwoSampleTTest,
                        d_app->actionPairedTTest }) {
        if (a)
            hypSub->addAction(a);
    }

    QMenu *anovaSub = makeSub(QStringLiteral("OriginMenu_Statistics_ANOVA"), tr("&ANOVA"));
    if (d_app->actionGroupComparison)
        anovaSub->addAction(d_app->actionGroupComparison);
    if (d_app->actionTwoWayANOVA)
        anovaSub->addAction(d_app->actionTwoWayANOVA);

    QMenu *nonparamSub = makeSub(QStringLiteral("OriginMenu_Statistics_Nonparametric"),
                                 tr("&Nonparametric Tests"));
    if (d_app->actionNonparametricTests)
        nonparamSub->addAction(d_app->actionNonparametricTests);

    QMenu *multiSub = makeSub(QStringLiteral("OriginMenu_Statistics_Multivariate"),
                              tr("&Multivariate && Survival"));
    for (QAction *a : { d_app->actionPairedComparisonPlot, d_app->actionClustering,
                        d_app->actionPCABiplot,
                        ExtraPlotTypes::action(d_app, ExtraPlotTypes::ActLognormalProbability),
                        ExtraPlotTypes::action(d_app, ExtraPlotTypes::ActGumbelProbability),
                        d_app->actionBlandAltman, d_app->actionPassingBablokDeming,
                        d_app->actionROCCurve, d_app->actionKaplanMeier }) {
        if (a)
            multiSub->addAction(a);
    }
}

void OriginStyleUiManager::populateGadgetsMenu()
{
    if (!d_app || !d_menu_gadgets)
        return;
    MenuDisposal::clearDeferred(d_menu_gadgets);
    if (d_app->gadgetsMenu) {
        for (QAction *a : d_app->gadgetsMenu->actions())
            d_menu_gadgets->addAction(a);
    }
}

void OriginStyleUiManager::populateConnectivityMenu()
{
    if (!d_app || !d_menu_connectivity)
        return;
    MenuDisposal::clearDeferred(d_menu_connectivity);
    if (d_app->actionOpenPythonConsole)
        d_menu_connectivity->addAction(d_app->actionOpenPythonConsole);
    if (d_app->actionRunPythonScript)
        d_menu_connectivity->addAction(d_app->actionRunPythonScript);
#ifdef SCRIPTING_DIALOG
    if (d_app->actionScriptingLang)
        d_menu_connectivity->addAction(d_app->actionScriptingLang);
#endif
    if (d_app->actionRestartScripting)
        d_menu_connectivity->addAction(d_app->actionRestartScripting);
    if (d_app->actionExportPythonScript) {
        d_menu_connectivity->addSeparator();
        QAction *proxy = new QAction(d_app->actionExportPythonScript->icon(),
                                     tr("Export Reproducible P&ython Script..."),
                                     d_menu_connectivity);
        proxy->setToolTip(d_app->actionExportPythonScript->toolTip());
        connect(proxy, &QAction::triggered, d_app->actionExportPythonScript, &QAction::trigger);
        d_menu_connectivity->addAction(proxy);
    }
}

void OriginStyleUiManager::populateToolsMenu(WindowKind kind)
{
    if (!d_app || !d_menu_tools)
        return;
    MenuDisposal::clearDeferred(d_menu_tools);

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

    if (d_app->actionCommandPalette)
        d_menu_tools->addAction(d_app->actionCommandPalette);
    if (d_act_customize_toolbars)
        d_menu_tools->addAction(d_act_customize_toolbars);
}

void OriginStyleUiManager::populatePreferencesMenu()
{
    if (!d_app || !d_menu_preferences)
        return;
    MenuDisposal::clearWithSubmenusDeferred(d_menu_preferences);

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
        if (d_active)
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
    MenuDisposal::clearDeferred(d_menu_help);
    if (d_app->help) {
        for (QAction *a : d_app->help->actions())
            d_menu_help->addAction(a);
    } else if (d_act_learning_center) {
        d_menu_help->addAction(d_act_learning_center);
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

    d_app->updateUndoRedoActionsForActiveWindow();

    const bool isTbl = (kind == WindowKind::Table);
    const bool isMatrix = (kind == WindowKind::Matrix);
    const bool isGraph2D = (kind == WindowKind::Graph2D);
    const bool isGraph3D = (kind == WindowKind::Graph3D);
    if (d_act_copy_with_headers)
        d_act_copy_with_headers->setEnabled(isTbl);
    if (d_act_sort_table)
        d_act_sort_table->setEnabled(isTbl);
    if (d_act_normalize_cols)
        d_act_normalize_cols->setEnabled(isTbl);
    if (d_act_col_props)
        d_act_col_props->setEnabled(isTbl || isMatrix);
    if (d_act_col_type_format)
        d_act_col_type_format->setEnabled(isTbl);
    if (d_act_toggle_comments)
        d_act_toggle_comments->setEnabled(isTbl);
    if (d_act_toggle_tabbar)
        d_act_toggle_tabbar->setEnabled(isTbl);
    if (d_act_table_dims)
        d_act_table_dims->setEnabled(isTbl);
    if (d_act_ws_props)
        d_act_ws_props->setEnabled(isTbl);
    if (d_act_go_to_cell)
        d_act_go_to_cell->setEnabled(isTbl);
    if (d_act_add_column)
        d_act_add_column->setEnabled(isTbl);
    if (d_act_paste_transposed)
        d_act_paste_transposed->setEnabled(isTbl);
    if (d_act_plot_xyz_contour)
        d_act_plot_xyz_contour->setEnabled(isTbl);
    if (d_act_plot_xyz_heatmap)
        d_act_plot_xyz_heatmap->setEnabled(isTbl);
    if (d_act_plot_xyz_surface)
        d_act_plot_xyz_surface->setEnabled(isTbl);
    if (d_act_replot)
        d_act_replot->setEnabled(isGraph2D || isGraph3D);
    if (d_act_whole_page)
        d_act_whole_page->setEnabled(isGraph2D);
    if (d_act_page_zoom_in)
        d_act_page_zoom_in->setEnabled(isGraph2D);
    if (d_act_page_zoom_out)
        d_act_page_zoom_out->setEnabled(isGraph2D);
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
    if (QAction *actPptx = d_app->findChild<QAction *>(QStringLiteral("actionSendToPowerPoint")))
        actPptx->setEnabled(true);

    if (d_menu_window) {
        d_menu_window->setEnabled(true);
        if (d_app->windowsMenu) {
            MenuDisposal::clearDeferred(d_menu_window);
            d_app->windowsMenuAboutToShow();
            if (!d_app->windowsMenu->actions().isEmpty()) {
                d_menu_window->addActions(d_app->windowsMenu->actions());
            } else {
                d_menu_window->addAction(tr("&Cascade"), d_app.data(), SLOT(cascade()));
                d_menu_window->addAction(tr("&Tile"), &d_app->d_workspace, SLOT(tileSubWindows()));
                if (d_app->actionTileSideBySide)
                    d_menu_window->addAction(d_app->actionTileSideBySide);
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
        // C-25: Place Format consistently after Tools (matching Matrix) and include Connectivity.
        desiredMenus << d_menu_file << d_menu_edit << d_menu_view << d_menu_data << d_menu_plot
                     << d_menu_column << d_menu_worksheet << d_menu_analysis << d_menu_statistics
                     << d_menu_tools << d_menu_format << d_menu_connectivity << d_menu_preferences
                     << d_menu_window << d_menu_help;
        break;
    }
    case WindowKind::Graph2D: {
        populateGraphMenu(kind);
        populateFormatMenu(kind, w);
        populateDataMenu(kind);
        populateAnalysisMenu(kind);
        populateStatisticsMenu(kind);
        populateToolsMenu(kind);
        // A-13: OriginPro Graph2D menu bar order (Insert before Graph).
        desiredMenus << d_menu_file << d_menu_edit << d_menu_view << d_menu_insert << d_menu_graph
                     << d_menu_format << d_menu_data << d_menu_analysis << d_menu_statistics
                     << d_menu_gadgets << d_menu_tools << d_menu_connectivity << d_menu_preferences
                     << d_menu_window << d_menu_help;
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
                     << d_menu_analysis << d_menu_tools << d_menu_format << d_menu_connectivity
                     << d_menu_preferences << d_menu_window << d_menu_help;
        break;
    }
    case WindowKind::Graph3D: {
        populateGraphMenu(kind);
        populateFormatMenu(kind, w);
        populateAnalysisMenu(kind);
        populateToolsMenu(kind);
        desiredMenus << d_menu_file << d_menu_edit << d_menu_view << d_menu_graph << d_menu_format
                     << d_menu_analysis << d_menu_tools << d_menu_connectivity << d_menu_preferences
                     << d_menu_window << d_menu_help;
        break;
    }
    case WindowKind::Note:
    case WindowKind::None:
    default: {
        populateToolsMenu(kind);
        desiredMenus << d_menu_file << d_menu_edit << d_menu_view << d_menu_tools
                     << d_menu_connectivity << d_menu_preferences << d_menu_window << d_menu_help;
        break;
    }
    }

    // Sync Origin shortcuts after window menus (e.g. populateMatrixMenu -> d_act_mat_formula)
    // are populated so Matrix Ctrl+Q and Worksheet Ctrl+Q never both stay bound.
    syncOriginShortcutsForWindow(kind);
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
    refreshOriginMenuGeometries();
}

void OriginStyleUiManager::retranslateOriginMenus()
{
    if (!d_app || !d_has_built_menus_once)
        return;

    // Clear recorded pre-switch classic tooltips so syncOriginShortcutsForWindow()
    // records fresh translated base tooltips in the new language.
    if (d_active)
        d_classic_base_tips.clear();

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
    if (d_menu_connectivity)
        d_menu_connectivity->setTitle(tr("Co&nnectivity"));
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
    if (d_act_import_wizard)
        d_act_import_wizard->setText(tr("Import &Wizard..."));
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
    if (d_act_ws_props)
        d_act_ws_props->setText(tr("Worksheet &Properties..."));
    if (d_act_go_to_cell)
        d_act_go_to_cell->setText(tr("&Go to Cell..."));
    if (d_act_add_column)
        d_act_add_column->setText(tr("Add Co&lumn"));
    if (d_act_paste_transposed)
        d_act_paste_transposed->setText(tr("Paste Transp&osed"));
    if (d_act_customize_toolbars)
        d_act_customize_toolbars->setText(tr("C&ustomize Toolbars..."));
    if (d_act_replot)
        d_act_replot->setText(tr("Re&fresh / Replot"));
    if (d_act_whole_page)
        d_act_whole_page->setText(tr("&Whole Page"));
    if (d_act_page_zoom_in)
        d_act_page_zoom_in->setText(tr("Zoom &In (Page)"));
    if (d_act_page_zoom_out)
        d_act_page_zoom_out->setText(tr("Zoom &Out (Page)"));
    if (d_act_learning_center)
        d_act_learning_center->setText(tr("&Learning Center..."));
    if (d_act_plot_xyz_contour)
        d_act_plot_xyz_contour->setText(tr("Contour from &XYZ..."));
    if (d_act_plot_xyz_heatmap)
        d_act_plot_xyz_heatmap->setText(tr("&Heatmap from XYZ..."));
    if (d_act_plot_xyz_surface)
        d_act_plot_xyz_surface->setText(tr("3D Surfac&e from XYZ..."));
    if (d_act_options)
        d_act_options->setText(tr("&Options..."));
    if (d_act_shortcuts)
        d_act_shortcuts->setText(tr("&Keyboard Shortcuts..."));

    populateFileMenu();
    populateEditMenu();
    populateViewMenu();
    populateDataMenu(d_last_menu_kind);
    populatePlotMenu(d_last_menu_kind);
    populateGraphMenu(d_last_menu_kind);
    populateFormatMenu(d_last_menu_kind, d_app->activeWindow());
    if (Table *tbl = qobject_cast<Table *>(d_app->activeWindow())) {
        populateColumnMenu(tbl);
        populateWorksheetMenu(tbl);
    } else {
        populateColumnMenu(d_last_col_menu_table.data());
        populateWorksheetMenu(d_last_ws_menu_table.data());
    }
    if (Matrix *mat = qobject_cast<Matrix *>(d_app->activeWindow()))
        populateMatrixMenu(mat);
    else
        populateMatrixMenu(d_last_mat_menu_matrix.data());
    populateInsertMenu();
    populateAnalysisMenu(d_last_menu_kind);
    populateStatisticsMenu(d_last_menu_kind);
    populateGadgetsMenu();
    populateToolsMenu(d_last_menu_kind);
    populateConnectivityMenu();
    populatePreferencesMenu();
    populateHelpMenu();
    if (d_active)
        syncOriginShortcutsForWindow(classifyWindow(d_app->activeWindow()));
    retranslateOriginToolbars();
    refreshOriginMenuGeometries();
}

void OriginStyleUiManager::refreshOriginMenuGeometries()
{
    if (!d_app)
        return;
    QSet<QMenu *> visited;
    for (QMenu *m : { d_menu_file.data(),      d_menu_edit.data(),       d_menu_view.data(),
                      d_menu_toolbars.data(),  d_menu_data.data(),       d_menu_plot.data(),
                      d_menu_column.data(),    d_menu_worksheet.data(),  d_menu_graph.data(),
                      d_menu_matrix.data(),    d_menu_format.data(),     d_menu_insert.data(),
                      d_menu_analysis.data(),  d_menu_statistics.data(), d_menu_gadgets.data(),
                      d_menu_connectivity.data(), d_menu_tools.data(),   d_menu_preferences.data(),
                      d_menu_window.data(),    d_menu_help.data(),       d_menu_recalc.data() }) {
        if (m)
            MenuDisposal::refreshMenuGeometry(m, &d_app->appFont, &visited);
    }
    if (QMenuBar *mb = d_app->menuBar()) {
        for (QAction *a : mb->actions()) {
            if (a && a->menu())
                MenuDisposal::refreshMenuGeometry(a->menu(), &d_app->appFont, &visited);
        }
        mb->updateGeometry();
    }
}

void OriginStyleUiManager::refreshActionTooltipWithShortcut(QAction *act, const QString &baseTip)
{
    if (!act)
        return;
    const QString key = act->shortcut().toString(QKeySequence::NativeText);
    QString tip = baseTip;
    // Strip any trailing "(...)" shortcut suffix if caller passed an unstripped string.
    const int openParen = tip.lastIndexOf(QLatin1String(" ("));
    if (openParen > 0 && tip.endsWith(QLatin1Char(')'))) {
        const QString inner = tip.mid(openParen + 2, tip.size() - openParen - 3);
        bool isFnKey = false;
        if (inner.startsWith(QLatin1Char('F')) && inner.size() >= 2 && inner.size() <= 3) {
            const int fnNum = inner.mid(1).toInt(&isFnKey);
            isFnKey = isFnKey && fnNum >= 1 && fnNum <= 12;
        }
        if (inner.contains(QLatin1String("Ctrl")) || inner.contains(QLatin1String("Alt"))
            || inner.contains(QLatin1String("Shift")) || isFnKey || inner.size() == 1) {
            tip = tip.left(openParen);
        }
    }
    act->setToolTip(key.isEmpty() ? tip : QStringLiteral("%1 (%2)").arg(tip, key));
}

static QString cleanOriginActionTextForTip(const QAction *act)
{
    if (!act)
        return QString();
    QString out;
    QString raw = act->text();
    static const QRegularExpression jaMnemRe(QStringLiteral("\\(&[A-Za-z0-9]\\)"));
    raw.remove(jaMnemRe);
    out.reserve(raw.size());
    for (int i = 0; i < raw.size(); ++i) {
        const QChar ch = raw.at(i);
        if (ch == QLatin1Char('&')) {
            if (i + 1 < raw.size() && raw.at(i + 1) == QLatin1Char('&')) {
                out.append(QLatin1Char('&'));
                ++i;
            }
            continue;
        }
        out.append(ch);
    }
    return out.trimmed();
}

void OriginStyleUiManager::syncCtrlJFocusRouting()
{
    if (!d_app || !d_active)
        return;

    const WindowKind kind = classifyWindow(d_app->activeWindow());
    const QKeySequence ctrlJ(Qt::CTRL | Qt::Key_J);

    if (kind == WindowKind::Note) {
        if (d_app->actionNoteExecute)
            d_app->actionNoteExecute->setShortcut(ctrlJ);
        for (int i = 0; i < d_silenced_script_exec_actions.size(); ++i) {
            if (d_silenced_script_exec_actions.at(i))
                d_silenced_script_exec_actions.at(i)->setShortcut(ctrlJ);
        }
        if (d_app->actionCopyGraphOle) {
            d_app->actionCopyGraphOle->setShortcut(QKeySequence());
            refreshActionTooltipWithShortcut(d_app->actionCopyGraphOle,
                                             cleanOriginActionTextForTip(d_app->actionCopyGraphOle));
        }
        return;
    }

    if (d_app->actionNoteExecute)
        d_app->actionNoteExecute->setShortcut(QKeySequence());

    QWidget *fw = QApplication::focusWidget();
    QObject *focusedScriptEdit = nullptr;
    for (QObject *cur = fw; cur; cur = cur->parent()) {
        if (cur->inherits("ScriptEdit")) {
            QObject *sp = cur->parent();
            if (!sp || !sp->inherits("Note"))
                focusedScriptEdit = cur;
            break;
        }
    }

    for (QAction *act : d_app->findChildren<QAction *>()) {
        if (!act || act == d_app->actionCopyGraphOle || act == d_app->actionNoteExecute)
            continue;
        QObject *par = act->parent();
        if (!par || !par->inherits("ScriptEdit"))
            continue;
        if (act->shortcut() == ctrlJ) {
            bool already = false;
            for (int i = 0; i < d_silenced_script_exec_actions.size(); ++i) {
                if (d_silenced_script_exec_actions.at(i) == act) {
                    already = true;
                    break;
                }
            }
            if (!already)
                d_silenced_script_exec_actions.append(act);
        }
    }

    bool focusedUsesScriptCtrlJ = false;
    for (int i = 0; i < d_silenced_script_exec_actions.size(); ++i) {
        QAction *act = d_silenced_script_exec_actions.at(i).data();
        if (!act)
            continue;
        const bool isFocusedOwner = (focusedScriptEdit != nullptr && act->parent() == focusedScriptEdit);
        if (isFocusedOwner) {
            act->setShortcut(ctrlJ);
            focusedUsesScriptCtrlJ = true;
        } else {
            act->setShortcut(QKeySequence());
        }
    }

    if (d_app->actionCopyGraphOle) {
        d_app->actionCopyGraphOle->setShortcut(focusedUsesScriptCtrlJ ? QKeySequence() : ctrlJ);
        refreshActionTooltipWithShortcut(d_app->actionCopyGraphOle,
                                         cleanOriginActionTextForTip(d_app->actionCopyGraphOle));
    }
}

void OriginStyleUiManager::syncOriginShortcutsForWindow(WindowKind kind)
{
    if (!d_app)
        return;

    if (!d_ctrl_j_focus_hooked && qApp) {
        d_ctrl_j_focus_hooked = true;
        connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *) {
            if (d_active)
                syncCtrlJFocusRouting();
        });
    }

    auto recordClassicBaseTip = [this](QAction *act, const QString &cleanTip) {
        if (!act || d_classic_base_tips.contains(act))
            return;
        d_classic_base_tips.insert(act, act->toolTip().isEmpty() ? cleanTip : act->toolTip());
    };
    auto setOriginKey = [this, &recordClassicBaseTip](QAction *act, const QKeySequence &seq) {
        if (!act)
            return;
        const QString derivedTip = cleanOriginActionTextForTip(act);
        recordClassicBaseTip(act, derivedTip);
        act->setShortcuts(seq.isEmpty() ? QList<QKeySequence>() : QList<QKeySequence>{ seq });
        refreshActionTooltipWithShortcut(act, derivedTip);
    };

    // Ctrl+Q opens Set Column Values on a Worksheet, or Assign Formula on a Matrix (no duplicate shortcut).
    if (d_app->actionCloseAllWindows)
        d_app->actionCloseAllWindows->setShortcut(QKeySequence());
    for (MyWidget *mw : d_app->windowsList()) {
        Matrix *m = qobject_cast<Matrix *>(mw);
        if (!m || !m->d_future_matrix)
            continue;
        if (QAction *ma = m->d_future_matrix->findChild<QAction *>(
                    QStringLiteral("OriginActMatrixFormula"))) {
            if (kind != WindowKind::Matrix || ma != d_act_mat_formula)
                ma->setShortcut(QKeySequence());
        }
    }
    if (kind == WindowKind::Matrix && d_act_mat_formula) {
        setOriginKey(d_act_col_props, QKeySequence());
        d_act_mat_formula->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Q));
        d_act_mat_formula->setShortcutContext(Qt::WindowShortcut);
    } else {
        if (d_act_mat_formula)
            d_act_mat_formula->setShortcut(QKeySequence());
        setOriginKey(d_act_col_props, QKeySequence(Qt::CTRL | Qt::Key_Q));
    }

    // A-02: Ctrl+Shift+Z -> Redo (frees Ctrl+Y for Nonlinear Curve Fit).
    if (d_app->actionRedo) {
        recordClassicBaseTip(d_app->actionRedo, cleanOriginActionTextForTip(d_app->actionRedo));
        d_app->actionRedo->setShortcuts(
                { QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z) });
        d_app->actionRedo->setShortcutContext(Qt::WindowShortcut);
    }

    // A-02: Ctrl+F4 closes active window; Ctrl+W fits whole graph page.
    setOriginKey(d_app->actionCloseWindow, QKeySequence(Qt::CTRL | Qt::Key_F4));
    setOriginKey(d_act_whole_page, QKeySequence(Qt::CTRL | Qt::Key_W));

    // A-02: Ctrl+K -> Import Single ASCII; Command Palette moves cleanly to Ctrl+Alt+K.
    setOriginKey(d_app->actionCommandPalette, QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_K));
    setOriginKey(d_app->actionLoad, QKeySequence(Qt::CTRL | Qt::Key_K));
    setOriginKey(d_act_import_wizard, QKeySequence(Qt::CTRL | Qt::Key_3));
    setOriginKey(d_app->actionReimportData, QKeySequence(Qt::CTRL | Qt::Key_4));

    // A-02: Ctrl+U -> Options; Preferences keeps menu slot without shortcut collision.
    if (d_app->actionShowConfigureDialog)
        d_app->actionShowConfigureDialog->setShortcut(QKeySequence());
    setOriginKey(d_act_options, QKeySequence(Qt::CTRL | Qt::Key_U));

    // A-02: Ctrl+T -> Customize Toolbars globally; Table cells intercept Ctrl+T via eventFilter
    // for Paste Transposed, so leave d_act_paste_transposed->shortcut() empty to prevent Qt
    // QShortcutMap ambiguity while deriving the tooltip from its translated label.
    setOriginKey(d_app->actionNewTable, QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_B));
    setOriginKey(d_act_customize_toolbars, QKeySequence(Qt::CTRL | Qt::Key_T));
    if (d_act_paste_transposed) {
        d_act_paste_transposed->setShortcut(QKeySequence());
        d_act_paste_transposed->setToolTip(
                QStringLiteral("%1 (Ctrl+T)")
                        .arg(cleanOriginActionTextForTip(d_act_paste_transposed)));
    }

    // A-02: Ctrl+M / Ctrl+I -> Page Zoom Out / In (displaced New Matrix / Load Image move cleanly).
    setOriginKey(d_app->actionNewMatrix, QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_E));
    setOriginKey(d_act_page_zoom_out, QKeySequence(Qt::CTRL | Qt::Key_M));
    setOriginKey(d_app->actionLoadImage, QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_J));
    setOriginKey(d_act_page_zoom_in, QKeySequence(Qt::CTRL | Qt::Key_I));

    // A-02: Ctrl+D on Table -> Add Column (Data Reader uses '3' on Graph2D).
    setOriginKey(d_act_add_column,
                 kind == WindowKind::Table ? QKeySequence(Qt::CTRL | Qt::Key_D) : QKeySequence());

    // A-02: Ctrl+G -> Go to Cell on Table / Export Graph on Graph2D/3D.
    setOriginKey(d_app->actionNewGraph, QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_G));
    const bool isGraph = (kind == WindowKind::Graph2D || kind == WindowKind::Graph3D);
    if (isGraph) {
        setOriginKey(d_act_go_to_cell, QKeySequence());
        setOriginKey(d_app->actionExportGraph, QKeySequence(Qt::CTRL | Qt::Key_G));
    } else {
        setOriginKey(d_act_go_to_cell,
                     kind == WindowKind::Table ? QKeySequence(Qt::CTRL | Qt::Key_G)
                                               : QKeySequence());
        setOriginKey(d_app->actionExportGraph, QKeySequence(ApplicationWindow::tr("Ctrl+Shift+E")));
    }

    // A-02: Ctrl+Alt+C / Ctrl+Alt+V -> Copy / Paste Format; Ctrl+J scoped to focused ScriptEdit / Note vs CopyGraphOle.
    setOriginKey(d_app->actionCopyGraphFormat, QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_C));
    setOriginKey(d_app->actionPasteGraphFormat, QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_V));
    if (d_app->actionNoteExecute)
        recordClassicBaseTip(d_app->actionNoteExecute,
                             cleanOriginActionTextForTip(d_app->actionNoteExecute));
    if (d_app->actionCopyGraphOle)
        recordClassicBaseTip(d_app->actionCopyGraphOle,
                             cleanOriginActionTextForTip(d_app->actionCopyGraphOle));
    syncCtrlJFocusRouting();

    // A-02: F5 is Replot on Graph2D/3D, so move Next/Previous Window off F5/F6 onto Ctrl+Tab/Ctrl+Shift+Tab.
    setOriginKey(d_app->actionNextWindow, QKeySequence(Qt::CTRL | Qt::Key_Tab));
    setOriginKey(d_app->actionPrevWindow, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Tab));

    // A-02: Ctrl+Shift+O -> Color Manager; Copy Page Image moves cleanly to Ctrl+Alt+O.
    setOriginKey(d_app->actionCopyPageImage, QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_O));
    setOriginKey(d_app->actionColorPaletteEditor, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O));

    // A-02: F4 Worksheet Properties, F5 Replot, F7 Theme Organizer, Ctrl+Y NLFit, F11 Learning Center, F12 Layer Contents.
    setOriginKey(d_act_ws_props,
                 kind == WindowKind::Table ? QKeySequence(Qt::Key_F4) : QKeySequence());
    setOriginKey(d_act_replot, isGraph ? QKeySequence(Qt::Key_F5) : QKeySequence());
    setOriginKey(d_app->actionManageDialogThemes, QKeySequence(Qt::Key_F7));

    setOriginKey(d_app->actionOpenPythonConsole, QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Y));
    if (d_app->actionShowFitDialog) {
        d_app->actionShowFitDialog->setText(tr("Nonlinear Curve Fit (&W)..."));
        d_app->actionShowFitDialog->setShortcutContext(Qt::WindowShortcut);
        setOriginKey(d_app->actionShowFitDialog, QKeySequence(Qt::CTRL | Qt::Key_Y));
    }

    setOriginKey(d_app->actionToggleFocusHudMode, QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_H));
    if (d_app->actionSampleGallery) {
        d_app->actionSampleGallery->setText(tr("&Learning Center..."));
        setOriginKey(d_app->actionSampleGallery, QKeySequence(Qt::Key_F11));
    }
    if (d_app->actionShowCurvesDialog) {
        d_app->actionShowCurvesDialog->setText(tr("Layer &Contents..."));
        setOriginKey(d_app->actionShowCurvesDialog, QKeySequence(Qt::Key_F12));
    }

    // A-02 / A-21: Alt+1/2/3/8 window panes.
    if (d_app->actionShowExplorer) {
        const QString tip = cleanOriginActionTextForTip(d_app->actionShowExplorer);
        recordClassicBaseTip(d_app->actionShowExplorer, tip);
        d_app->actionShowExplorer->setShortcuts(
                { QKeySequence(Qt::ALT | Qt::Key_1), QKeySequence(Qt::CTRL | Qt::Key_E) });
        refreshActionTooltipWithShortcut(d_app->actionShowExplorer, tip);
    }
    setOriginKey(d_app->actionShowLog, QKeySequence(Qt::ALT | Qt::Key_2));
#ifdef SCRIPTING_CONSOLE
    if (d_app->actionShowConsole) {
        d_app->actionShowConsole->setText(tr("&Command Window"));
        setOriginKey(d_app->actionShowConsole, QKeySequence(Qt::ALT | Qt::Key_3));
    }
#endif
    if (d_app->actionToggleGraphInspector) {
        // the panel is titled "Object Manager" in this style
        d_app->actionToggleGraphInspector->setText(tr("Object Manager (&Z)"));
        const QString tip = cleanOriginActionTextForTip(d_app->actionToggleGraphInspector);
        recordClassicBaseTip(d_app->actionToggleGraphInspector, tip);
        d_app->actionToggleGraphInspector->setShortcuts(
                { QKeySequence(Qt::ALT | Qt::Key_8),
                  QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_I) });
        refreshActionTooltipWithShortcut(d_app->actionToggleGraphInspector, tip);
    }

    // A-02: Single-key graph tools 2/3/4/6 (only bound when a 2D graph is active).
    if (kind == WindowKind::Graph2D) {
        setOriginKey(d_app->btnPicker, QKeySequence(Qt::Key_2));
        setOriginKey(d_app->btnCursor, QKeySequence(Qt::Key_3));
        setOriginKey(d_app->btnSelect, QKeySequence(Qt::Key_4));
        setOriginKey(d_app->actionAddText, QKeySequence(Qt::Key_6));
    } else {
        setOriginKey(d_app->btnPicker, QKeySequence());
        setOriginKey(d_app->btnCursor, QKeySequence());
        setOriginKey(d_app->btnSelect, QKeySequence());
        setOriginKey(d_app->actionAddText, QKeySequence());
    }

    setOriginKey(d_act_find_replace, QKeySequence::Find);
    syncMirroredButtons();
}

void OriginStyleUiManager::restoreClassicShortcuts()
{
    if (!d_app)
        return;

    auto restoreTip = [this](QAction *act) {
        if (!act)
            return;
        auto it = d_classic_base_tips.constFind(act);
        if (it != d_classic_base_tips.constEnd())
            act->setToolTip(it.value());
    };

    for (QAction *a : { d_act_find_replace, d_act_col_props, d_act_go_to_cell, d_act_add_column,
                        d_act_paste_transposed, d_act_customize_toolbars, d_act_ws_props,
                        d_act_replot, d_act_whole_page, d_act_page_zoom_in, d_act_page_zoom_out,
                        d_act_import_wizard, d_act_options }) {
        if (a)
            a->setShortcut(QKeySequence());
    }
    if (d_act_mat_formula)
        d_act_mat_formula->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Q));
    for (MyWidget *mw : d_app->windowsList()) {
        Matrix *m = qobject_cast<Matrix *>(mw);
        if (!m || !m->d_future_matrix)
            continue;
        if (QAction *ma = m->d_future_matrix->findChild<QAction *>(
                    QStringLiteral("OriginActMatrixFormula"))) {
            ma->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Q));
        }
    }
    if (d_app->actionReimportData)
        d_app->actionReimportData->setShortcut(QKeySequence());
    if (d_app->actionRedo) {
        d_app->actionRedo->setShortcuts(
                { QKeySequence(ApplicationWindow::tr("Ctrl+Y")),
                  QKeySequence(ApplicationWindow::tr("Ctrl+Shift+Z")) });
    }
    if (d_app->actionCloseAllWindows)
        d_app->actionCloseAllWindows->setShortcut(ApplicationWindow::tr("Ctrl+Q"));
    if (d_app->actionCloseWindow) {
        d_app->actionCloseWindow->setShortcuts(
                { QKeySequence(ApplicationWindow::tr("Ctrl+W")),
                  QKeySequence(Qt::CTRL | Qt::Key_F4) });
    }
    if (d_app->actionCommandPalette)
        d_app->actionCommandPalette->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_K));
    if (d_app->actionLoad)
        d_app->actionLoad->setShortcut(ApplicationWindow::tr("Ctrl+Alt+I"));
    if (d_app->actionNewTable)
        d_app->actionNewTable->setShortcut(ApplicationWindow::tr("Ctrl+T"));
    if (d_app->actionNewGraph)
        d_app->actionNewGraph->setShortcut(ApplicationWindow::tr("Ctrl+G"));
    if (d_app->actionNewMatrix)
        d_app->actionNewMatrix->setShortcut(ApplicationWindow::tr("Ctrl+M"));
    if (d_app->actionLoadImage)
        d_app->actionLoadImage->setShortcut(ApplicationWindow::tr("Ctrl+I"));
    if (d_app->actionExportGraph)
        d_app->actionExportGraph->setShortcut(ApplicationWindow::tr("Ctrl+Shift+E"));
    if (d_app->actionCopyGraphFormat)
        d_app->actionCopyGraphFormat->setShortcut(ApplicationWindow::tr("Ctrl+Shift+C"));
    if (d_app->actionPasteGraphFormat)
        d_app->actionPasteGraphFormat->setShortcut(ApplicationWindow::tr("Ctrl+Shift+V"));
    if (d_app->actionCopyGraphOle)
        d_app->actionCopyGraphOle->setShortcut(ApplicationWindow::tr("Ctrl+Shift+O"));
    if (d_app->actionColorPaletteEditor)
        d_app->actionColorPaletteEditor->setShortcut(QKeySequence());
    if (d_app->actionManageDialogThemes)
        d_app->actionManageDialogThemes->setShortcut(QKeySequence());
    if (d_app->actionNoteExecute)
        d_app->actionNoteExecute->setShortcut(ApplicationWindow::tr("Ctrl+J"));
    for (int i = 0; i < d_silenced_script_exec_actions.size(); ++i) {
        if (d_silenced_script_exec_actions.at(i))
            d_silenced_script_exec_actions.at(i)->setShortcut(ApplicationWindow::tr("Ctrl+J"));
    }
    d_silenced_script_exec_actions.clear();
    if (d_app->actionNextWindow)
        d_app->actionNextWindow->setShortcut(
                QKeySequence(ApplicationWindow::tr("F5", "next window shortcut")));
    if (d_app->actionPrevWindow)
        d_app->actionPrevWindow->setShortcut(
                QKeySequence(ApplicationWindow::tr("F6", "previous window shortcut")));
    if (d_app->actionCopyPageImage)
        d_app->actionCopyPageImage->setShortcut(ApplicationWindow::tr("Ctrl+Alt+C"));
    if (d_app->actionShowExplorer)
        d_app->actionShowExplorer->setShortcut(ApplicationWindow::tr("Ctrl+E"));
    if (d_app->actionShowLog)
        d_app->actionShowLog->setShortcut(QKeySequence());
#ifdef SCRIPTING_CONSOLE
    if (d_app->actionShowConsole) {
        d_app->actionShowConsole->setText(ApplicationWindow::tr("&Console"));
        d_app->actionShowConsole->setShortcut(QKeySequence());
    }
#endif
    if (d_app->actionOpenPythonConsole)
        d_app->actionOpenPythonConsole->setShortcut(QKeySequence(Qt::Key_F9));
    if (d_app->actionShowFitDialog) {
        d_app->actionShowFitDialog->setText(ApplicationWindow::tr("Fit &Wizard..."));
        d_app->actionShowFitDialog->setShortcut(ApplicationWindow::tr("Ctrl+Shift+Y"));
    }
    if (d_app->actionToggleFocusHudMode)
        d_app->actionToggleFocusHudMode->setShortcut(QKeySequence(Qt::Key_F11));
    if (d_app->actionSampleGallery) {
        d_app->actionSampleGallery->setText(ApplicationWindow::tr("Sample Project &Gallery..."));
        d_app->actionSampleGallery->setShortcut(QKeySequence());
    }
    if (d_app->actionShowCurvesDialog) {
        d_app->actionShowCurvesDialog->setText(ApplicationWindow::tr("Add/Remove &Curve..."));
        d_app->actionShowCurvesDialog->setShortcut(ApplicationWindow::tr("Ctrl+Shift+D"));
    }
    if (d_app->actionToggleGraphInspector) {
        d_app->actionToggleGraphInspector->setText(ApplicationWindow::tr("Graph Inspector Dock (&Z)"));
        d_app->actionToggleGraphInspector->setShortcut(
                QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_I));
    }
    if (d_app->btnPicker)
        d_app->btnPicker->setShortcut(QKeySequence());
    if (d_app->btnCursor)
        d_app->btnCursor->setShortcut(ApplicationWindow::tr("CTRL+D"));
    if (d_app->btnSelect)
        d_app->btnSelect->setShortcut(ApplicationWindow::tr("Ctrl+Alt+S"));
    if (d_app->actionAddText)
        d_app->actionAddText->setShortcut(ApplicationWindow::tr("Ctrl+Shift+T"));

    for (auto it = d_classic_base_tips.constBegin(); it != d_classic_base_tips.constEnd(); ++it)
        restoreTip(it.key());
    d_classic_base_tips.clear();
}
