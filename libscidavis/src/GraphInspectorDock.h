/***************************************************************************
    File                 : GraphInspectorDock.h
    Project              : ToriGraph
    --------------------------------------------------------------------
    Copyright            : (C) 2026 ToriGraph Project
    Description          : OriginPro-Style Non-Modal Object Manager &
                           Context-Sensitive Live Property Inspector Dock
 ***************************************************************************/

/***************************************************************************
 *                                                                         *
 *  This program is free software; you can redistribute it and/or modify   *
 *  it under the terms of the GNU General Public License as published by   *
 *  the Free Software Foundation; either version 2 of the License, or      *
 *  (at your option) any later version.                                    *
 *                                                                         *
 *  This program is distributed in the hope that it will be useful,        *
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of         *
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the          *
 *  GNU General Public License for more details.                           *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program; if not, write to the Free Software           *
 *   Foundation, Inc., 51 Franklin Street, Fifth Floor,                    *
 *   Boston, MA  02110-1301  USA                                           *
 *                                                                         *
 ***************************************************************************/
#ifndef GRAPH_INSPECTOR_DOCK_H
#define GRAPH_INSPECTOR_DOCK_H

#include <QColor>
#include <QDockWidget>
#include <QHash>
#include <QIcon>
#include <QPointer>
#include <QVector>

#include "Graph.h"

class ApplicationWindow;
class Legend;
class MultiLayer;
class Table;
namespace future {
class Table;
}
class QButtonGroup;
class QCheckBox;
class QCloseEvent;
class QComboBox;
class QDoubleSpinBox;
class QEvent;
class QFrame;
class QLabel;
class QLineEdit;
class QMenu;
class QPlainTextEdit;
class QPushButton;
class QResizeEvent;
class QScrollArea;
class QSpinBox;
class QSplitter;
class QStackedWidget;
class QTimer;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;
class QVBoxLayout;
class QWidget;

/**
 * \brief Non-modal right-side OriginPro-style Graph Inspector Dock.
 *
 * Combines:
 *  1) Top Pane: Object Manager (Page -> Layer 1..N -> Curves, Legend, Annotations)
 *     with live curve visibility checkboxes, line+hollow/filled symbol swatches,
 *     Z-order reorder, non-modal Add Curve popover, and 1-click delete.
 *  2) Bottom Pane: Live Context-Sensitive Property Inspector (Page/Layer, Axis,
 *     Curve/Series, Legend/Annotation) guarded by QPointer + QSignalBlocker and
 *     backed by per-MultiLayer snapshot Undo/Redo.
 *  3) Responsive 32 px Vertical Icon Rail mode vs 268 px (240..330 px) Expanded mode.
 */
class GraphInspectorDock : public QDockWidget
{
    Q_OBJECT

public:
    enum InspectorPageIndex {
        PageTabPageLayer = 0,
        PageTabAxis = 1,
        PageTabCurve = 2,
        PageTabLegend = 3
    };

    explicit GraphInspectorDock(ApplicationWindow *app, QWidget *parent = nullptr);
    //! 320 px wide unless collapsed to the rail: the main window lays a dock out at its size
    //! hint when it is first shown, and the pages alone ask for about 250 px (labels cut off).
    QSize sizeHint() const override;
    ~GraphInspectorDock() override;

    void setTargetMultiLayer(MultiLayer *ml, bool forceRefresh = false);
    void setTargetTable(Table *table);
    Table *targetTable() const { return d_target_table.data(); }
    void setOriginProObjectManagerMode(bool enabled);
    bool isOriginProObjectManagerMode() const { return d_origin_object_mgr_mode; }
    bool isOriginInspectorExpanded() const { return d_origin_inspector_expanded; }
    //! Re-selects the default curve palette in the series scheme combo unless the user has
    //! picked one there (called after the default palette changes).
    void syncSeriesSchemeToDefaultPalette();
    //! Palette currently chosen in the series scheme combo (for tests).
    QString seriesSchemePaletteName() const;
    MultiLayer *targetMultiLayer() const { return d_target_ml.data(); }
    Graph *activeLayer() const;

    void setCollapsedRail(bool collapsed);
    bool isCollapsedRail() const { return d_collapsed_rail; }

    void setUserPinned(bool pinned);
    bool isUserPinned() const { return d_user_pinned; }

    void switchToInspectorPage(InspectorPageIndex pageIdx);
    InspectorPageIndex currentInspectorPage() const;

    void refreshAll(bool allowTabSwitch = true);
    void refreshObjectTree();
    void syncInspectorFromSelection(bool allowTabSwitch = true);

    void applyTheme();
    void retranslateUi();

    QTreeWidget *objectTree() const { return d_object_tree; }
    QStackedWidget *propertyStack() const { return d_prop_stack; }
    QWidget *quickStartPanel() const { return d_empty_quickstart_panel; }
    bool isShowingQuickStart() const;

    static bool hasZeroReferenceLine(const Graph *g, int orientation);
    static void toggleZeroReferenceLine(Graph *g, int orientation);
    static void addReferenceLineInteractive(Graph *g, int defaultOrientation = 0);

    //! Whether \a field (line edit, spin box or editable combo box) holds an entry the user is
    //! still typing for the layer, axis or curve shown: a refresh after somebody else's change
    //! (a script, a data feed) leaves the text alone then.
    bool keepsTypedText(const QWidget *field);
    //! The entry is finished (Enter, Esc, leaving the field, a click or shortcut elsewhere).
    void endTyping();

signals:
    void collapsedStateChanged(bool collapsed);
    void userPinToggled(bool pinned);
    void closeRequestedByUser();

protected:
    void changeEvent(QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    enum class RichTargetMode { AxisTitle, LegendOrAnnot, PlotTitle, SpectrogramCbTitle };

    struct RichTextBarEntry {
        RichTargetMode targetMode = RichTargetMode::AxisTitle;
        QToolButton *btnBold = nullptr;
        QToolButton *btnItalic = nullptr;
        QToolButton *btnSub = nullptr;
        QToolButton *btnSup = nullptr;
        QToolButton *btnGreek = nullptr;
        QPointer<QMenu> menuGreek;
        QToolButton *btnUnit = nullptr;
        QPointer<QMenu> menuUnits;
    };

    struct LegendCurveRow {
        int curveIndex = -1;
        QWidget *rowWidget = nullptr;
        QLabel *swatchLabel = nullptr;
        QLineEdit *edit = nullptr;
        QLabel *previewLabel = nullptr;
        QToolButton *resetBtn = nullptr;
    };

    void buildUi();
    QWidget *buildQuickStartEmptyState();
    QWidget *buildPageLayerInspector();
    QWidget *buildAxisInspector();
    QWidget *buildCurveInspector();
    QWidget *buildLegendInspector();
    QWidget *buildRichTextBar(QWidget *parent, RichTargetMode mode);

    void applyCollapsedGeometry();
    void adjustDefaultSplitterSizes();
    void updatePropScrollCue();
    void updateQuickStartPlotButtonState();
    bool ensureTargetMultiLayerActive(QPointer<MultiLayer> &safeMl);
    void openAxesDialogForQwtAxis(Graph *g, int qwtAxis, bool showAxesTab = true);

    void connectMultiLayerSignals(MultiLayer *ml);
    void connectTableSignals(Table *table);
    void bindLayerSignals(Graph *g);
    //! R6T-01: a table's columns changed (ApplicationWindow::graphSourceTableChanged; nullptr:
    //! table not known). When the target page plots from it, mark the object list stale and
    //! start the coalesced refresh, as modifiedPlot does.
    void onGraphSourceTableChanged(Table *table);
    void updateOriginProInspectorVisibility();
    void updateDockWidthForMode(bool forceResize);

    void onTreeItemClicked(QTreeWidgetItem *item, int column);
    void onTreeItemDoubleClicked(QTreeWidgetItem *item, int column);
    //! C2: open the full dialog for the visible inspector section ("Details..." button)
    void openDetailsDialogForPage();
    void onObjectTreeContextMenu(const QPoint &pos);
    void onTreeItemChanged(QTreeWidgetItem *item, int column);
    void onGraphSelectionChanged(MultiLayer *page, Graph *layer, const Graph::GraphSelection &sel);

    void openAddCurvePopover();
    void moveSelectedCurve(int delta);
    void removeSelectedObject();

    void syncTabPage(InspectorPageIndex pageIdx);
    void syncPageLayerControls();
    void syncInsetControls();
    void syncAxisControls();
    void syncCurveControls();
    void syncLegendControls();

    void applyInsetRoiFromUi(bool fromEdits = true);
    //! What the user changed: only that is written, to each target layer.
    enum AxisScaleEdit { EditAxisRange, EditAxisScaleType, EditAxisMinorTicks, EditAxisReverse };
    enum AxisBreakEdit { EditBreakOnOff, EditBreakLimits, EditBreakScaleBefore, EditBreakScaleAfter };
    void applyAxisScaleFromUi(AxisScaleEdit what, int mergeId = -1);
    void applyAxisBreakFromUi(AxisBreakEdit what);
    //! False (with the field marked and a message in the status bar) when the text of \a ed is
    //! no number, or no date on a date/time axis.
    bool readEditedValue(QLineEdit *ed, double *out,
                         Graph::AxisType type = Graph::AxisType::Numeric,
                         const QString &formatInfo = QString());
    //! False when only one limit was edited and it lies beyond the other: the text then waits in
    //! the field (marked, with a message) for the other limit.
    bool rangeEditComplete(QLineEdit *loEdit, QLineEdit *hiEdit, double lo, double hi);
    void applyTickFormatFromUi(int mergeId = -1);
    void applyTickDivideFromUi(bool fromLineEdit = false);
    void applyTickLengthFromUi(bool majorEdited);
    void updateTickLengthLimits();
    void syncLineWidthControls(Graph *g);
    void applyTickLineWidthFromUi();
    void applyFrameLineWidthFromUi();
    void refreshCategoryColumnCombo();
    void applyCategoryColumnFromUi();
    void resolveRichTarget(RichTargetMode mode, QLineEdit *&outLine, QPlainTextEdit *&outPlain) const;
    void applyRichMarkupToTarget(RichTargetMode mode, const QString &openTag,
                                 const QString &closeTag);
    void insertRichTokenToTarget(RichTargetMode mode, const QString &token,
                                 bool isJournalTemplate = false, bool isUnitOnly = false);
    void updateRichPreviewLabel(QLabel *lbl, const QString &raw, bool showWhenPlain = false);
    void updateAxisTitlePreview(const QString &raw);
    void flushPendingAxisTitleEdit();
    void rebuildRichTextBarMenus();
    void rebuildGreekSymbolMenu(QMenu *menu, RichTargetMode mode);
    void rebuildUnitsSymbolMenu(QMenu *menu, RichTargetMode mode);
    void relabelJournalTemplates(QMenu *menu, RichTargetMode mode);
    void applyAdjacentErrorBars();
    void openErrorBarsDialog();
    void matchRightYAxisColorToCurve();
    void refreshPaletteSchemeCombo();
    void applyGroupAutoStyleFromUi();
    void rebuildLegendCurveEntryRows(Graph *g, Legend *leg);
    void applyArrowControlsFromUi(const QString &undoLabel, int mergeId = -1);
    void applyImageGeometryFromUi();
    void applyPlotTitleFromUi(const QString &undoLabel, int mergeId = -1,
                              Graph *target = nullptr);
    QVector<Graph *> targetLayersForScope() const;

    // --- 2026-12-07 graph operation improvements (B) ---
    //! Curve the curve page edits: the selected curve, or the only data curve of the layer.
    //! Never falls back to the first of several curves when nothing is selected.
    int editableCurveIndex(Graph *g) const;
    //! Curves an edit on the curve page applies to (all curves, the curves picked in the object
    //! tree, or editableCurveIndex()).
    QVector<int> curveEditTargets(Graph *g) const;
    bool curveEditTargetsMany(Graph *g) const;
    //! Error bars the error-bar fields edit: those of every curve in curveEditTargets() when
    //! several curves are edited together, otherwise effectiveSelectedErrorBars() (item 28).
    QVector<QwtErrorPlotCurve *> errorBarEditTargets(Graph *g) const;
    void onObjectTreeSelectionChanged();
    void restoreTreeMultiCurveSelection();
    void applySeriesColorToCurve(QwtPlotCurve *cv, const QColor &chosen, bool linkSym);
    //! The curve picked in \a layer's selection \a sel (error bars count for their curve), as a
    //! curve key, or -1.
    long selectedCurveKey(Graph *layer, const Graph::GraphSelection &sel) const;
    //! Turns "Edit all curves together" off when the graph window, the layer or the picked curve
    //! is no longer the one it was ticked on (item 5).
    void releaseCurveApplyAllIfMoved(MultiLayer *page, Graph *layer,
                                     const Graph::GraphSelection &sel);
    void applyFontFamilyFromUi(const QString &family);
    void refreshFontFamilyCombo(const QString &current);
    //! Fills a typeface combo with the journal typefaces, "(in use)" and "Other Typeface...".
    void fillFontFamilyCombo(QComboBox *combo, const QString &current);
    //! Legend or text label the legend page's size / typeface fields edit, or nullptr.
    Legend *legendFontTarget(Graph *g) const;
    void applyLegendFontFamilyFromUi(const QString &family);
    void commitCurveLegendLabel(Graph *g, int curveIdx, const QString &newLabel);
    void applyReferenceLineFromUi(const QString &undoLabel, int mergeId = -1);
    void updateSlidePtHintLabel(QLabel *lbl, double pt) const;
    QString currentLayerFontFamily(Graph *g) const;
    void syncAxisTitleAutoState(Graph *g, int axis);
    void resetAxisTitleToColumn();
    void applyLegendHeaderFromUi(Graph *g, const Graph::GraphSelection &sel);
    void flushPendingLegendHeaderEdit();
    void flushPendingPlotTitleEdit();
    void buildInsetGeometryControls();
    void syncInsetGeometryControls();
    void applyInsetGeometryFromUi();
    QFont richPreviewFont(RichTargetMode mode) const;

    static QIcon buildCurveSwatchIcon(Graph *g, int curveIndex);
    static QColor pickColorInteractive(QWidget *parent, const QColor &initial, const QString &title);

    QPointer<ApplicationWindow> d_app;
    QPointer<MultiLayer> d_target_ml;
    QPointer<Table> d_target_table;
    QPointer<future::Table> d_bound_table_future;
    QVector<QPointer<Graph>> d_bound_layers;
    QTimer *d_coalesce_refresh_timer = nullptr;
    //! What the entry being typed belongs to: page, layer, axis and, for curves, the selection.
    QString typedTargetKey() const;
    QPointer<QWidget> d_typed_field;
    QString d_typed_target;
    QString d_typed_from; //!< text of the field before the entry
    bool d_typed_sync_skipped = false;
    QObject *d_typing_watch = nullptr; //!< application filter, installed while the user types
    // Set when the page reports a change (modifiedPlot) or a table it plots from changes its
    // columns (onGraphSourceTableChanged, R6T-01), and cleared by refreshObjectTree(). An
    // inspector edit both emits modifiedPlot and rebuilds the object list itself, so the
    // coalesced refresh that follows ~16 ms later only rebuilds the list if something changed
    // after that rebuild (R4T-01).
    bool d_object_tree_stale = false;

    bool d_origin_object_mgr_mode = false;
    bool d_origin_inspector_expanded = true;
    bool d_origin_inspector_user_toggled = false;
    bool d_updating_origin_inspector_vis = false;
    bool d_collapsed_rail = false;
    //! The 320 px default width has been given once (at the first show docked); a width the
    //! user drags to afterwards is kept.
    bool d_default_width_given = false;
    bool d_user_pinned = false;
    bool d_user_resized_splitter = false;
    bool d_syncing_tree = false;
    bool d_syncing_props = false;
    bool d_scope_all_panels = false;
    bool d_tab_dirty[4] = { true, true, true, true };
    int d_active_axis = QwtPlot::xBottom;

    // Root containers (Expanded vs 40 px Rail)
    QWidget *d_root_container = nullptr;
    QStackedWidget *d_mode_stack = nullptr;
    QWidget *d_expanded_panel = nullptr;
    QFrame *d_rail_panel = nullptr;

    // Rail buttons (40 px width)
    QToolButton *d_rail_expand_btn = nullptr;
    QToolButton *d_rail_page_btn = nullptr;
    QToolButton *d_rail_axis_btn = nullptr;
    QToolButton *d_rail_curve_btn = nullptr;
    QToolButton *d_rail_legend_btn = nullptr;

    // Expanded Header & Multi-Panel Scope Bar
    QFrame *d_header_bar = nullptr;
    QLabel *d_header_title_lbl = nullptr;
    QLabel *d_header_target_lbl = nullptr;
    QToolButton *d_btn_pin = nullptr;
    QToolButton *d_btn_collapse = nullptr;

    // Content stack: 0 = Beginner Quick Start (no active graph), 1 = Active Graph Inspector
    QStackedWidget *d_content_stack = nullptr;
    QWidget *d_empty_quickstart_panel = nullptr;
    QWidget *d_inspector_active_panel = nullptr;

    // Quick Start Empty State Widgets
    QLabel *d_qs_title_lbl = nullptr;
    QLabel *d_qs_subtitle_lbl = nullptr;
    QLabel *d_qs_step1_lbl = nullptr;
    QLabel *d_qs_step2_lbl = nullptr;
    QLabel *d_qs_step3_lbl = nullptr;
    QPushButton *d_btn_qs_import_csv = nullptr;
    QPushButton *d_btn_qs_new_graph = nullptr;
    QPushButton *d_btn_qs_sample_gallery = nullptr;
    QPushButton *d_btn_qs_help = nullptr;

    QFrame *d_scope_strip = nullptr;
    QLabel *d_lbl_scope = nullptr;
    QButtonGroup *d_scope_group = nullptr;
    QToolButton *d_btn_scope_active = nullptr;
    QToolButton *d_btn_scope_all = nullptr;

    // Splitter: Top Object Manager + Bottom Inspector
    QSplitter *d_splitter = nullptr;

    // Top Pane: Object Manager
    QFrame *d_tree_header_strip = nullptr;
    QLabel *d_obj_mgr_title_lbl = nullptr;
    QToolButton *d_btn_add_curve = nullptr;
    QToolButton *d_btn_move_up = nullptr;
    QToolButton *d_btn_move_down = nullptr;
    QToolButton *d_btn_remove_obj = nullptr;
    QTreeWidget *d_object_tree = nullptr;
    QLabel *d_empty_hint_lbl = nullptr;
    QWidget *d_bottom_inspector_pane = nullptr;
    QPushButton *d_origin_inspector_toggle_btn = nullptr;

    // Bottom Pane: Context Tabs + Scrollable Stacked Inspector
    QFrame *d_tab_strip = nullptr;
    QButtonGroup *d_page_tab_group = nullptr;
    QToolButton *d_tab_btn_page = nullptr;
    QToolButton *d_tab_btn_axis = nullptr;
    QToolButton *d_tab_btn_curve = nullptr;
    QToolButton *d_tab_btn_legend = nullptr;
    QScrollArea *d_prop_scroll = nullptr;
    QFrame *d_scroll_more_cue = nullptr;
    QLabel *d_scroll_cue_lbl = nullptr;
    QPushButton *d_details_btn = nullptr;
    QStackedWidget *d_prop_stack = nullptr;
    QVector<RichTextBarEntry> d_rich_bars;

    // --- Page 0: Page / Layer Controls ---
    QLabel *d_sec_presets_lbl = nullptr;
    QPushButton *d_btn_preset_isij = nullptr;
    QPushButton *d_btn_preset_slide28 = nullptr;
    QComboBox *d_cb_user_presets = nullptr;
    QPushButton *d_btn_apply_user_preset = nullptr;
    QToolButton *d_btn_manage_presets = nullptr;
    QPushButton *d_btn_square_frame70 = nullptr;

    QLabel *d_sec_aspect_lbl = nullptr;
    QCheckBox *d_chk_keep_aspect = nullptr;
    QPushButton *d_btn_ratio_1_1 = nullptr;
    QPushButton *d_btn_ratio_4_3 = nullptr;
    QPushButton *d_btn_ratio_16_9 = nullptr;
    QPushButton *d_btn_ratio_3_4 = nullptr;
    QPushButton *d_btn_ratio_free = nullptr;

    QLabel *d_sec_page_size_lbl = nullptr;
    QLabel *d_lbl_page_w = nullptr;
    QDoubleSpinBox *d_spin_page_w_mm = nullptr;
    QLabel *d_lbl_page_h = nullptr;
    QDoubleSpinBox *d_spin_page_h_mm = nullptr;
    QLabel *d_lbl_page_dpi = nullptr;
    QSpinBox *d_spin_page_dpi = nullptr;
    QLabel *d_lbl_page_unit = nullptr;
    QComboBox *d_combo_page_unit = nullptr;
    int inspectorPageUnit() const; // MultiLayer::PageUnit
    void configurePageSizeSpins(int unit, double wMm, double hMm);
    QCheckBox *d_chk_page_view = nullptr;

    // Inset Layer ROI & Connector Controls (visible when active layer is an inset)
    QWidget *d_inset_wrap = nullptr;
    QLabel *d_sec_inset_lbl = nullptr;
    QLabel *d_lbl_inset_xmin = nullptr;
    QLineEdit *d_edit_inset_xmin = nullptr;
    QLabel *d_lbl_inset_xmax = nullptr;
    QLineEdit *d_edit_inset_xmax = nullptr;
    QLabel *d_lbl_inset_ymin = nullptr;
    QLineEdit *d_edit_inset_ymin = nullptr;
    QLabel *d_lbl_inset_ymax = nullptr;
    QLineEdit *d_edit_inset_ymax = nullptr;
    QCheckBox *d_chk_inset_connectors = nullptr;
    // Inset frame position and size in mm at 100 % (item 35)
    QWidget *d_inset_geo_wrap = nullptr;
    QLabel *d_lbl_inset_geo = nullptr;
    QLabel *d_lbl_inset_x_mm = nullptr;
    QDoubleSpinBox *d_spin_inset_x_mm = nullptr;
    QLabel *d_lbl_inset_y_mm = nullptr;
    QDoubleSpinBox *d_spin_inset_y_mm = nullptr;
    QLabel *d_lbl_inset_w_mm = nullptr;
    QDoubleSpinBox *d_spin_inset_w_mm = nullptr;
    QLabel *d_lbl_inset_h_mm = nullptr;
    QDoubleSpinBox *d_spin_inset_h_mm = nullptr;

    QLabel *d_sec_layer_frame_lbl = nullptr;
    QLabel *d_lbl_overall_font = nullptr;
    QComboBox *d_combo_overall_font = nullptr;
    QPushButton *d_btn_box_inward = nullptr;
    QPushButton *d_btn_link_right_y = nullptr;
    QToolButton *d_btn_link_top_x = nullptr;
    QPointer<QMenu> d_menu_link_top_x;
    QPushButton *d_btn_export_image = nullptr;
    QPushButton *d_btn_copy_pptx = nullptr;
    QPushButton *d_btn_auto_adjust_margins = nullptr;
    QCheckBox *d_chk_panel_labels = nullptr;
    QComboBox *d_combo_panel_pos = nullptr;

    // --- Page 1: Axis Controls ---
    QButtonGroup *d_axis_sel_group = nullptr;
    QToolButton *d_btn_axis_bottom = nullptr;
    QToolButton *d_btn_axis_left = nullptr;
    QToolButton *d_btn_axis_top = nullptr;
    QToolButton *d_btn_axis_right = nullptr;
    QCheckBox *d_chk_axis_visible = nullptr;
    QCheckBox *d_chk_tick_labels = nullptr;

    QLabel *d_sec_axis_range_lbl = nullptr;
    QLabel *d_lbl_axis_min = nullptr;
    QLineEdit *d_edit_axis_min = nullptr;
    QLabel *d_lbl_axis_max = nullptr;
    QLineEdit *d_edit_axis_max = nullptr;
    QLabel *d_lbl_axis_step = nullptr;
    QLineEdit *d_edit_axis_step = nullptr;
    QPushButton *d_btn_axis_autoscale = nullptr;
    QLabel *d_lbl_axis_scale_type = nullptr;
    QComboBox *d_combo_axis_scale = nullptr;
    QCheckBox *d_chk_axis_reverse = nullptr;
    QLabel *d_lbl_minor_subdiv = nullptr;
    QComboBox *d_combo_minor_subdiv = nullptr;

    QCheckBox *d_chk_axis_break = nullptr;
    QLabel *d_lbl_break_from = nullptr;
    QLineEdit *d_edit_break_from = nullptr;
    QLabel *d_lbl_break_to = nullptr;
    QLineEdit *d_edit_break_to = nullptr;
    QLabel *d_lbl_break_scale_before = nullptr;
    QComboBox *d_combo_break_scale_before = nullptr;
    QLabel *d_lbl_break_scale_after = nullptr;
    QComboBox *d_combo_break_scale_after = nullptr;

    QLabel *d_sec_ref_lines_lbl = nullptr;
    QPushButton *d_btn_ref_zero_y = nullptr;
    QPushButton *d_btn_ref_zero_x = nullptr;
    QPushButton *d_btn_ref_add_custom = nullptr;

    QLabel *d_sec_axis_ticks_lbl = nullptr;
    QLabel *d_lbl_tick_dir = nullptr;
    QComboBox *d_combo_tick_dir = nullptr;
    // 目盛りの長さ (px)。Plot が層ごとに 1 組だけ持つ値 (AxesDialog の Major/Minor ticks length と同じ)
    QLabel *d_lbl_tick_major_len = nullptr;
    QSpinBox *d_spin_tick_major_len = nullptr;
    QLabel *d_lbl_tick_minor_len = nullptr;
    QSpinBox *d_spin_tick_minor_len = nullptr;
    // 目盛り線と枠線 (4 辺の軸線) の太さ (px)。目盛り線の 0 は「枠線と同じ」
    QLabel *d_lbl_tick_line_width = nullptr;
    QSpinBox *d_spin_tick_line_width = nullptr;
    QLabel *d_lbl_frame_line_width = nullptr;
    QSpinBox *d_spin_frame_line_width = nullptr;
    QLabel *d_lbl_tick_format = nullptr;
    QComboBox *d_combo_tick_format = nullptr;
    QLabel *d_lbl_tick_prec = nullptr;
    QSpinBox *d_spin_tick_prec = nullptr;
    QLabel *d_lbl_tick_divide = nullptr;
    QComboBox *d_combo_tick_divide = nullptr;
    QLabel *d_lbl_category_col = nullptr;
    QComboBox *d_combo_category_col = nullptr;
    QCheckBox *d_chk_major_grid = nullptr;
    QCheckBox *d_chk_minor_grid = nullptr;

    QLabel *d_sec_axis_title_lbl = nullptr;
    QLabel *d_lbl_unit_format = nullptr;
    QComboBox *d_combo_unit_format = nullptr;
    QLineEdit *d_edit_axis_title = nullptr;
    QLabel *d_lbl_axis_title_preview = nullptr;
    QTimer *d_axis_title_timer = nullptr;
    QPointer<Graph> d_axis_title_edit_layer;
    int d_axis_title_edit_axis = -1;
    QWidget *d_axis_sym_bar = nullptr;
    QCheckBox *d_chk_lock_all_axes_font = nullptr;
    // Axis title: column-derived or typed, and the way back to the column name (item 26)
    QLabel *d_lbl_axis_title_auto_state = nullptr;
    QPushButton *d_btn_axis_title_reset = nullptr;
    // Typeface for the graph text (item 9)
    QLabel *d_lbl_font_family = nullptr;
    QComboBox *d_combo_font_family = nullptr;
    QComboBox *d_combo_font_scope = nullptr;
    QLabel *d_lbl_axis_edit_hint = nullptr;
    QLabel *d_lbl_title_pt = nullptr;
    QDoubleSpinBox *d_spin_axis_title_pt = nullptr; // pt, 0.1 steps shown (12.9)
    QLabel *d_lbl_axis_title_slide_pt = nullptr;
    QLabel *d_lbl_tick_pt = nullptr;
    QDoubleSpinBox *d_spin_axis_tick_pt = nullptr;
    QLabel *d_lbl_axis_tick_slide_pt = nullptr;

    // --- Page 2: Curve / Series / ErrorBar / Heatmap Controls ---
    QLabel *d_lbl_active_curve_name = nullptr;
    QWidget *d_curve_pt_bar = nullptr;
    QLabel *d_lbl_curve_pt_info = nullptr;
    QPushButton *d_btn_curve_pt_table = nullptr;
    QPushButton *d_btn_curve_pt_mask = nullptr;
    QLabel *d_lbl_curve_leg_label = nullptr;
    QLineEdit *d_edit_curve_leg_label = nullptr;
    QCheckBox *d_chk_curve_apply_all = nullptr; //!< edits on this page go to every curve
    //! Where "Edit all curves together" was ticked (graph window, layer, curve picked then);
    //! picking another curve or going to another graph turns it off again (item 5).
    QPointer<MultiLayer> d_apply_all_page;
    int d_apply_all_layer = -1;
    long d_apply_all_curve_key = -1;
    QVector<long> d_multi_curve_keys;           //!< curves picked together in the object tree
    QPointer<Graph> d_multi_curve_layer;
    QWidget *d_curve_regular_wrap = nullptr;
    QLabel *d_lbl_plot_style = nullptr;
    QComboBox *d_combo_curve_style = nullptr;

    QLabel *d_sec_line_style_lbl = nullptr;
    QLabel *d_lbl_line_color = nullptr;
    QPushButton *d_btn_line_color = nullptr;
    QLabel *d_lbl_line_width = nullptr;
    QDoubleSpinBox *d_spin_line_width = nullptr;
    QLabel *d_lbl_line_pen = nullptr;
    QComboBox *d_combo_line_pen = nullptr;
    QLabel *d_lbl_curve_opacity = nullptr;
    QSpinBox *d_spin_curve_opacity = nullptr;
    //! The alpha values the opacity box wrote last and the fill's share of the line's alpha, which
    //! rounding (or 0 %) in between must not change.
    struct FillShare {
        int line = -1;
        int fill = -1;
        double share = 1.0;
    };
    QHash<const QwtPlotCurve *, FillShare> d_fill_shares;

    QLabel *d_sec_symbol_style_lbl = nullptr;
    QLabel *d_lbl_sym_shape = nullptr;
    QComboBox *d_combo_sym_shape = nullptr;
    QLabel *d_lbl_sym_size = nullptr;
    QSpinBox *d_spin_sym_size = nullptr;
    QLabel *d_lbl_sym_skip = nullptr;
    QSpinBox *d_spin_sym_skip = nullptr;
    QCheckBox *d_chk_sym_hollow = nullptr;
    QCheckBox *d_chk_link_sym_color = nullptr;
    QWidget *d_sym_custom_colors_wrap = nullptr;
    QLabel *d_lbl_sym_edge_color = nullptr;
    QPushButton *d_btn_sym_edge_color = nullptr;
    QLabel *d_lbl_sym_fill_color = nullptr;
    QPushButton *d_btn_sym_fill_color = nullptr;
    QLabel *d_lbl_sym_edge_width = nullptr;
    QDoubleSpinBox *d_spin_sym_edge_width = nullptr;
    QCheckBox *d_chk_curve_right_y = nullptr;
    QPushButton *d_btn_match_right_y_color = nullptr;

    QLabel *d_sec_err_bars_lbl = nullptr;
    QPushButton *d_btn_err_adjacent = nullptr;
    QPushButton *d_btn_err_dialog = nullptr;
    QWidget *d_err_style_wrap = nullptr;
    QLabel *d_sec_err_style_lbl = nullptr;
    QLabel *d_lbl_err_width = nullptr;
    QDoubleSpinBox *d_spin_err_width = nullptr;
    QLabel *d_lbl_err_cap = nullptr;
    QSpinBox *d_spin_err_cap = nullptr;
    QLabel *d_lbl_err_dir = nullptr;
    QComboBox *d_combo_err_dir = nullptr;
    QLabel *d_lbl_err_color = nullptr;
    QPushButton *d_btn_err_color = nullptr;
    QPushButton *d_btn_err_match_curve = nullptr;
    QCheckBox *d_chk_err_band = nullptr;
    QLabel *d_lbl_err_band_opacity = nullptr;
    QSpinBox *d_spin_err_band_opacity = nullptr;

    // Color-Mapped Scatter (PointColorMap) Controls
    QWidget *d_point_cmap_wrap = nullptr;
    QLabel *d_sec_pcm_lbl = nullptr;
    QLabel *d_lbl_pcm_cmap = nullptr;
    QComboBox *d_combo_pcm_cmap = nullptr;
    QCheckBox *d_chk_pcm_reverse = nullptr;
    QCheckBox *d_chk_pcm_colorbar = nullptr;
    QLabel *d_lbl_pcm_cb_title = nullptr;
    QLineEdit *d_edit_pcm_cb_title = nullptr;
    QCheckBox *d_chk_pcm_custom_z = nullptr;
    QLabel *d_lbl_pcm_zmin = nullptr;
    QLineEdit *d_edit_pcm_zmin = nullptr;
    QLabel *d_lbl_pcm_zmax = nullptr;
    QLineEdit *d_edit_pcm_zmax = nullptr;

    QLabel *d_sec_series_scheme_lbl = nullptr;
    QComboBox *d_combo_series_scheme = nullptr;
    bool d_series_scheme_user_chosen = false; //!< user picked a scheme in the combo
    QCheckBox *d_chk_cycle_sym_shapes = nullptr;
    QCheckBox *d_chk_paired_hollow = nullptr;
    QCheckBox *d_chk_cycle_line_styles = nullptr;
    QPushButton *d_btn_apply_scheme_all = nullptr;

    QLabel *d_sec_y_stack_lbl = nullptr;
    QLabel *d_lbl_stack_gap = nullptr;
    QDoubleSpinBox *d_spin_stack_gap = nullptr;
    QPushButton *d_btn_apply_stack = nullptr;
    QPushButton *d_btn_reset_stack = nullptr;

    // Spectrogram / Heatmap Color Scale Controls
    QWidget *d_spectrogram_wrap = nullptr;
    QLabel *d_sec_spec_lbl = nullptr;
    QLabel *d_lbl_spec_cmap = nullptr;
    QComboBox *d_combo_spec_cmap = nullptr;
    QCheckBox *d_chk_spec_reverse = nullptr;
    QCheckBox *d_chk_spec_log_scale = nullptr;
    QCheckBox *d_chk_spec_cell_blocks = nullptr;
    QCheckBox *d_chk_spec_colorbar = nullptr;
    QLabel *d_lbl_spec_cb_title = nullptr;
    QLineEdit *d_edit_spec_cb_title = nullptr;
    QWidget *d_spec_cb_sym_bar = nullptr;
    QLabel *d_lbl_spec_cb_width = nullptr;
    QSpinBox *d_spin_spec_cb_width = nullptr;
    QCheckBox *d_chk_spec_contours = nullptr;
    QLabel *d_lbl_spec_levels = nullptr;
    QSpinBox *d_spin_spec_levels = nullptr;
    QCheckBox *d_chk_spec_custom_z = nullptr;
    QLabel *d_lbl_spec_zmin = nullptr;
    QLineEdit *d_edit_spec_zmin = nullptr;
    QLabel *d_lbl_spec_zmax = nullptr;
    QLineEdit *d_edit_spec_zmax = nullptr;

    // --- Page 3: Legend / Annotation / Plot Title Controls ---
    QLabel *d_lbl_legend_target = nullptr;
    QWidget *d_leg_text_wrap = nullptr;
    QLabel *d_sec_legend_pos_lbl = nullptr;
    QPushButton *d_btn_leg_tl = nullptr;
    QPushButton *d_btn_leg_tc = nullptr;
    QPushButton *d_btn_leg_tr = nullptr;
    QPushButton *d_btn_leg_bl = nullptr;
    QPushButton *d_btn_leg_br = nullptr;
    QPushButton *d_btn_leg_out_r = nullptr;
    QPushButton *d_btn_leg_auto_avoid = nullptr;
    QPushButton *d_btn_leg_rebuild = nullptr;

    QLabel *d_sec_legend_style_lbl = nullptr;
    QCheckBox *d_chk_leg_visible = nullptr;
    QLabel *d_lbl_leg_text_color = nullptr;
    QPushButton *d_btn_leg_text_color = nullptr;
    QLabel *d_lbl_leg_frame = nullptr;
    QComboBox *d_combo_leg_frame = nullptr;
    QLabel *d_lbl_leg_header = nullptr;
    QLineEdit *d_edit_leg_header = nullptr;
    QTimer *d_leg_header_timer = nullptr;
    QPointer<Graph> d_leg_header_edit_layer;
    Graph::GraphSelection d_leg_header_edit_sel;
    QLabel *d_lbl_leg_edit_hint = nullptr;
    // C16: text annotations can have several lines, so they get a multi-line editor.
    QPlainTextEdit *d_edit_annot_text = nullptr;
    QLabel *d_lbl_leg_preview = nullptr;
    QTimer *d_annot_commit_timer = nullptr;
    QPointer<Graph> d_annot_edit_layer;
    int d_annot_edit_id = -1;
    void flushPendingAnnotationEdit();
    QWidget *d_leg_sym_bar = nullptr;
    QPointer<QLineEdit> d_last_legend_focus_edit;
    QLabel *d_lbl_leg_cols = nullptr;
    QSpinBox *d_spin_leg_cols = nullptr;
    QLabel *d_lbl_leg_font_pt = nullptr;
    QDoubleSpinBox *d_spin_leg_font_pt = nullptr;
    QLabel *d_lbl_leg_slide_pt = nullptr;
    QLabel *d_lbl_leg_font_family = nullptr;
    QComboBox *d_combo_leg_font_family = nullptr;

    // Per-curve legend label editor (primary legend only)
    QWidget *d_leg_entries_wrap = nullptr;
    QLabel *d_sec_leg_entries_lbl = nullptr;
    QVBoxLayout *d_leg_entries_layout = nullptr;
    QPointer<Graph> d_leg_rows_graph;
    QVector<LegendCurveRow> d_leg_curve_rows;

    // Arrow / Line Annotation editor
    QWidget *d_arrow_editor_wrap = nullptr;
    QLabel *d_sec_arrow_lbl = nullptr;
    QLabel *d_lbl_arrow_color = nullptr;
    QPushButton *d_btn_arrow_color = nullptr;
    QLabel *d_lbl_arrow_width = nullptr;
    QDoubleSpinBox *d_spin_arrow_width = nullptr;
    QLabel *d_lbl_arrow_style = nullptr;
    QComboBox *d_combo_arrow_style = nullptr;
    QCheckBox *d_chk_arrow_start = nullptr;
    QCheckBox *d_chk_arrow_end = nullptr;
    QLabel *d_lbl_arrow_head_len = nullptr;
    QSpinBox *d_spin_arrow_head_len = nullptr;
    QLabel *d_lbl_arrow_head_angle = nullptr;
    QSpinBox *d_spin_arrow_head_angle = nullptr;
    QCheckBox *d_chk_arrow_filled = nullptr;

    // Image Annotation editor
    QWidget *d_image_editor_wrap = nullptr;
    QLabel *d_sec_img_lbl = nullptr;
    QLabel *d_lbl_img_filename = nullptr;
    QLabel *d_lbl_img_x = nullptr;
    QSpinBox *d_spin_img_x = nullptr;
    QLabel *d_lbl_img_y = nullptr;
    QSpinBox *d_spin_img_y = nullptr;
    QLabel *d_lbl_img_w = nullptr;
    QSpinBox *d_spin_img_w = nullptr;
    QLabel *d_lbl_img_h = nullptr;
    QSpinBox *d_spin_img_h = nullptr;
    QPushButton *d_btn_img_replace = nullptr;

    // Plot Title editor
    QWidget *d_plot_title_wrap = nullptr;
    QLabel *d_sec_plot_title_lbl = nullptr;
    QLabel *d_lbl_plot_title_text = nullptr;
    QLineEdit *d_edit_plot_title = nullptr;
    QTimer *d_plot_title_timer = nullptr;
    QPointer<Graph> d_plot_title_edit_layer;
    QLabel *d_lbl_plot_title_edit_hint = nullptr;
    QLabel *d_lbl_plot_title_preview = nullptr;
    QWidget *d_plot_title_sym_bar = nullptr;
    QLabel *d_lbl_plot_title_pt = nullptr;
    QDoubleSpinBox *d_spin_plot_title_pt = nullptr;
    QLabel *d_lbl_plot_title_slide_pt = nullptr;
    QCheckBox *d_chk_plot_title_bold = nullptr;
    QLabel *d_lbl_plot_title_color = nullptr;
    QPushButton *d_btn_plot_title_color = nullptr;

    // Reference Line editor
    QWidget *d_ref_editor_wrap = nullptr;
    QLabel *d_sec_ref_editor_lbl = nullptr;
    QLabel *d_lbl_ref_orient = nullptr;
    QComboBox *d_combo_ref_orient = nullptr;
    QLabel *d_lbl_ref_val = nullptr;
    QLineEdit *d_edit_ref_val = nullptr;
    QLabel *d_lbl_ref_label = nullptr;
    QLineEdit *d_edit_ref_label = nullptr;
    QLabel *d_lbl_ref_style = nullptr;
    QComboBox *d_combo_ref_style = nullptr;
    QLabel *d_lbl_ref_width = nullptr;
    QDoubleSpinBox *d_spin_ref_width = nullptr;
    QLabel *d_lbl_ref_color = nullptr;
    QPushButton *d_btn_ref_color = nullptr;
    QPushButton *d_btn_ref_delete = nullptr;
    bool d_style_refresh_queued = false;
};

#endif // GRAPH_INSPECTOR_DOCK_H
