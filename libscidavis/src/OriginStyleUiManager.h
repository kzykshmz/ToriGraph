/***************************************************************************
    File                 : OriginStyleUiManager.h
    Project              : ToriGraph
    Description          : OriginPro 2021-compatible GUI mode manager
                           (menus, 6 toolbars, left side rail, status bar)
 ***************************************************************************/
#ifndef ORIGIN_STYLE_UI_MANAGER_H
#define ORIGIN_STYLE_UI_MANAGER_H

#include <QColor>
#include <QHash>
#include <QList>
#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QString>

class ApplicationWindow;
class Graph;
class Matrix;
class MultiLayer;
class MyWidget;
class OriginStyleSideRail;
class QAction;
class QComboBox;
class QLabel;
class QMenu;
class QToolBar;
class QToolButton;
class Table;

class OriginStyleUiManager : public QObject
{
    Q_OBJECT

public:
    explicit OriginStyleUiManager(ApplicationWindow *app, QObject *parent = nullptr);
    ~OriginStyleUiManager() override;

    void activate(MyWidget *activeWindow);
    void deactivate();
    bool isActive() const { return d_active; }

    void updateForActiveWindow(MyWidget *w);
    void syncFormatToolbarFromSelection();
    void updateWorksheetSelectionStats(int count, double mean, double sum, double sd,
                                       const QString &coordText);
    void updateAutoRecalcIndicator();
    void retranslateUi();
    void reapplyOriginShortcuts();
    void syncToolbarUserVisibilityFromWidgets();

    QList<QToolBar *> originToolBars() const;
    OriginStyleSideRail *sideRail() const { return d_side_rail; }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

public slots:
    void onGraphToolStatusText(const QString &txt);

private slots:
    void onGraphCursorInfo(const QString &txt);

private:
    enum class WindowKind { None = 0, Table, Graph2D, Matrix, Graph3D, Note };

    static WindowKind classifyWindow(const MyWidget *w);
    void ensureUiBuilt();
    void buildStatusBarWidgets();
    void updateStatusBarVisibility(bool showOrigin);
    void connectActiveWindowSignals(MyWidget *w);
    void disconnectActiveWindowSignals();
    void refreshWorksheetSelectionInfo(Table *tbl);
    void scheduleWorksheetRefresh(Table *tbl);
    void updateStatusBarTargetText(MyWidget *w);

    // OriginStyleMenus.cpp
    void buildOriginMenus();
    void rebuildMenusForWindow(MyWidget *w);
    void retranslateOriginMenus();
    void refreshOriginMenuGeometries();
    void populateFileMenu();
    void populateEditMenu();
    void populateViewMenu();
    void populateDataMenu(WindowKind kind);
    void populatePlotMenu(WindowKind kind);
    void populateColumnMenu(Table *tbl);
    void populateWorksheetMenu(Table *tbl);
    void populateGraphMenu(WindowKind kind);
    void populateMatrixMenu(Matrix *mat);
    void populateFormatMenu(WindowKind kind, MyWidget *w = nullptr);
    void populateInsertMenu();
    void populateAnalysisMenu(WindowKind kind);
    void populateStatisticsMenu(WindowKind kind = WindowKind::Table);
    void populateGadgetsMenu();
    void populateConnectivityMenu();
    void populateToolsMenu(WindowKind kind);
    void populatePreferencesMenu();
    void populateHelpMenu();

    void syncOriginShortcutsForWindow(WindowKind kind);
    void syncCtrlJFocusRouting();
    void restoreClassicShortcuts();
    void showCustomizeToolbarsDialog();
    void resetOriginToolbarsToDefaults();
    void refreshActionTooltipWithShortcut(QAction *act, const QString &baseTip);

    // OriginStyleToolbars.cpp
    void buildOriginToolbars();
    void updateToolbarsForWindow(MyWidget *w);
    void updateResponsiveToolbarBreaks();
    void updateFormulaButtonState(WindowKind kind, bool hasColTarget);
    void retranslateOriginToolbars();
    void syncMirroredButtons();
    void syncMirroredButtonsForWindow(MyWidget *w);
    void populateFontCombo();
    void populateGreekMenu();
    void populateColorMenu(QMenu *menu, bool isFillColor);
    void applyColumnRoleToActiveTable(int roleCode);
    void sortActiveTableColumns(bool ascending);
    void applyFormatFontFamily(const QString &family);
    void applyFormatFontSize(double pt);
    void applyFormatTextFlag(int flagKind); // 0=bold, 1=italic, 2=underline
    void applyFormatSubSup(bool isSup);
    void insertFormatGreekSymbol(const QString &sym);
    void applyFormatLineColor(const QColor &color);
    void applyFormatFillColor(const QColor &color, bool noBrush, bool hollowWhite);
    void applyFormatLineWidth(double widthPt);
    void applyFormatLineStyle(int penStyleInt);
    void applyFormatSymbolShape(int symStyleInt);
    void applyFormatSymbolSize(int symSizePx);
    void updateColorSwatchButtonIcon(QToolButton *btn, const QString &semanticId,
                                     const QColor &color);

    QPointer<ApplicationWindow> d_app;
    bool d_built = false;
    bool d_active = false;
    bool d_syncing_format = false;
    bool d_programmatic_tb_vis = false;
    bool d_stats_refresh_pending = false;
    WindowKind d_last_menu_kind = WindowKind::None;
    bool d_has_built_menus_once = false;

    OriginStyleSideRail *d_side_rail = nullptr;
    QToolBar *d_tb_standard = nullptr;
    QToolBar *d_tb_column = nullptr;
    QToolBar *d_tb_format = nullptr;
    QToolBar *d_tb_tools = nullptr;
    QToolBar *d_tb_2dgraphs = nullptr;
    QToolBar *d_tb_graph = nullptr;
    QToolBar *d_tb_object_edit = nullptr;
    QToolBar *d_tb_torigraph = nullptr;
    QHash<QToolBar *, bool> d_toolbar_user_visible;

    struct MirroredButtonBinding
    {
        QPointer<QToolButton> btn;
        QPointer<QAction> act;
        QString iconId;
        QString fallbackTip;
    };
    QList<MirroredButtonBinding> d_mirrored_buttons;
    QToolButton *d_std_switch_ui_btn = nullptr;
    QToolButton *d_btn_std_side_by_side = nullptr;
    QToolButton *d_std_import_btn = nullptr;
    QMenu *d_std_import_menu = nullptr;
    QToolButton *d_tools_reader_btn = nullptr;
    QMenu *d_tools_reader_menu = nullptr;
    QToolButton *d_tools_selector_btn = nullptr;
    QMenu *d_tools_selector_menu = nullptr;

    // Column toolbar buttons
    QToolButton *d_col_btn_x = nullptr;
    QToolButton *d_col_btn_y = nullptr;
    QToolButton *d_col_btn_z = nullptr;
    QToolButton *d_col_btn_yerr = nullptr;
    QToolButton *d_col_btn_xerr = nullptr;
    QToolButton *d_col_btn_label = nullptr;
    QToolButton *d_col_btn_none = nullptr;
    QToolButton *d_col_btn_add = nullptr;
    QToolButton *d_col_btn_formula = nullptr;
    QToolButton *d_col_btn_sort_asc = nullptr;
    QToolButton *d_col_btn_sort_desc = nullptr;
    QToolButton *d_col_btn_stats = nullptr;

    // Format toolbar widgets
    QComboBox *d_fmt_font_combo = nullptr;
    QComboBox *d_fmt_size_combo = nullptr;
    QToolButton *d_fmt_bold_btn = nullptr;
    QToolButton *d_fmt_italic_btn = nullptr;
    QToolButton *d_fmt_underline_btn = nullptr;
    QToolButton *d_fmt_sub_btn = nullptr;
    QToolButton *d_fmt_sup_btn = nullptr;
    QToolButton *d_fmt_greek_btn = nullptr;
    QMenu *d_fmt_greek_menu = nullptr;
    QToolButton *d_fmt_line_color_btn = nullptr;
    QMenu *d_fmt_line_color_menu = nullptr;
    QToolButton *d_fmt_fill_color_btn = nullptr;
    QMenu *d_fmt_fill_color_menu = nullptr;
    QComboBox *d_fmt_line_width_combo = nullptr;
    QComboBox *d_fmt_line_style_combo = nullptr;
    QComboBox *d_fmt_sym_shape_combo = nullptr;
    QComboBox *d_fmt_sym_size_combo = nullptr;
    QToolButton *d_fmt_preset_isij_btn = nullptr;
    QToolButton *d_fmt_preset_slide_btn = nullptr;
    QColor d_last_line_color { Qt::black };
    QColor d_last_fill_color { Qt::white };

    // Status bar widgets
    QLabel *d_status_target = nullptr;
    QLabel *d_status_stats = nullptr;
    QToolButton *d_status_recalc_btn = nullptr;
    QLabel *d_status_coord = nullptr;

    // Persistent Origin menus (owned by QPointer / d_app)
    QPointer<QMenu> d_menu_file;
    QPointer<QMenu> d_menu_edit;
    QPointer<QMenu> d_menu_view;
    QPointer<QMenu> d_menu_toolbars;
    QPointer<QMenu> d_menu_data;
    QPointer<QMenu> d_menu_plot;
    QPointer<QMenu> d_menu_column;
    QPointer<QMenu> d_menu_worksheet;
    QPointer<QMenu> d_menu_graph;
    QPointer<QMenu> d_menu_matrix;
    QPointer<QMenu> d_menu_format;
    QPointer<QMenu> d_menu_insert;
    QPointer<QMenu> d_menu_analysis;
    QPointer<QMenu> d_menu_statistics;
    QPointer<QMenu> d_menu_gadgets;
    QPointer<QMenu> d_menu_connectivity;
    QPointer<QMenu> d_menu_tools;
    QPointer<QMenu> d_menu_preferences;
    QPointer<QMenu> d_menu_window;
    QPointer<QMenu> d_menu_help;
    QPointer<QMenu> d_menu_recalc;

    // Persistent helper actions owned by OriginStyleUiManager
    QAction *d_act_import_opj = nullptr;
    QAction *d_act_import_wizard = nullptr;
    QAction *d_act_copy_with_headers = nullptr;
    QAction *d_act_find_replace = nullptr;
    QAction *d_act_sort_table = nullptr;
    QAction *d_act_normalize_cols = nullptr;
    QAction *d_act_col_props = nullptr;
    QAction *d_act_col_type_format = nullptr;
    QAction *d_act_toggle_comments = nullptr;
    QAction *d_act_toggle_tabbar = nullptr;
    QAction *d_act_table_dims = nullptr;
    QAction *d_act_ws_props = nullptr;
    QAction *d_act_go_to_cell = nullptr;
    QAction *d_act_add_column = nullptr;
    QAction *d_act_paste_transposed = nullptr;
    QAction *d_act_customize_toolbars = nullptr;
    QAction *d_act_replot = nullptr;
    QAction *d_act_whole_page = nullptr;
    QAction *d_act_page_zoom_in = nullptr;
    QAction *d_act_page_zoom_out = nullptr;
    QAction *d_act_learning_center = nullptr;
    QAction *d_act_plot_xyz_contour = nullptr;
    QAction *d_act_plot_xyz_heatmap = nullptr;
    QAction *d_act_plot_xyz_surface = nullptr;
    QAction *d_act_options = nullptr;
    QAction *d_act_shortcuts = nullptr;
    QHash<QAction *, QString> d_classic_base_tips;
    bool d_event_filter_installed = false;
    bool d_ctrl_j_focus_hooked = false;
    bool d_narrow_col_tb_break = false;

    QPointer<MyWidget> d_bound_window;
    QList<QMetaObject::Connection> d_active_conns;
    QPointer<Table> d_last_col_menu_table;
    QPointer<Table> d_last_ws_menu_table;
    QPointer<Matrix> d_last_mat_menu_matrix;
    QPointer<QAction> d_act_mat_formula;
    QList<QPointer<QAction>> d_silenced_script_exec_actions;
};

#endif // ORIGIN_STYLE_UI_MANAGER_H
