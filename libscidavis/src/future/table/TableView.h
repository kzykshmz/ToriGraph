/***************************************************************************
    File                 : TableView.h
    Project              : SciDAVis
    Description          : View class for Table
    --------------------------------------------------------------------
    Copyright            : (C) 2007 Tilman Benkert (thzs*gmx.net)
                           (replace * with @ in the email addresses)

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

#ifndef TABLEVIEW_H
#define TABLEVIEW_H

#include <QWidget>
#include <QTableView>
#include <QMessageBox>
#include <QHeaderView>
#include <QSize>
#include <QTabWidget>
#include <QPushButton>
#include <QToolButton>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QTextEdit>
#include <QPushButton>
#include <QComboBox>
#include <QSpinBox>
#include <QScrollArea>
#include "ui_controltabs.h"
#include <QtDebug>
#include <QHash>
#include <QPersistentModelIndex>
#include <QPointer>
#include <QSet>
#include "globals.h"
#include "MyWidget.h"
#include "lib/IntervalAttribute.h"

class ApplicationWindow;
class Column;
class MultiLayer;
class QFrame;
class Table;
namespace future {
class Table;
}
class TableModel;
class TableItemDelegate;
class TableDoubleHeaderView;
class AbstractAspect;

//! Helper class for TableView
class QAbstractButton;
class QAbstractItemModel;
class QMenu;
class TableViewWidget : public QTableView
{
    Q_OBJECT

public:
    //! Constructor
    TableViewWidget(QWidget *parent = 0) : QTableView(parent) {};
    using QTableView::sizeHintForColumn;
    //! While deferred, updateGeometries() only notes that it is due; it runs once when the
    //! deferral ends (used while many columns are inserted or removed one by one)
    void setGeometryUpdatesDeferred(bool deferred);

protected:
    //! Overloaded function (cf. Qt documentation)
    virtual void keyPressEvent(QKeyEvent *event);
    void updateGeometries() override;

private:
    bool d_defer_geometries = false;
    bool d_geometries_pending = false;
    QPersistentModelIndex d_shift_anchor;

signals:
    void advanceCell();

protected slots:
    //! Cause a repaint of the header
    void updateHeaderGeometry(Qt::Orientation o, int first, int last);
public slots:
    void selectAll();
};

//! View class for Table
class TableView : public MyWidget
{
    Q_OBJECT

public:
    //! Constructor
#ifndef LEGACY_CODE_0_2_x
    TableView(future::Table *table);
#else
    TableView(const QString &label, QWidget *parent = 0, const QString name = 0,
              Qt::WindowFlags f = Qt::Widget);
    void setTable(future::Table *table);
#endif
    //! Destructor
    virtual ~TableView();
    bool isControlTabBarVisible() { return d_control_tabs->isVisible(); }
    //! Show or hide (if on = false) the column comments
    void showComments(bool on = true);
    //! Return whether comments are show currently
    bool areCommentsShown() const;

    //! \name selection related functions
    //@{
    //! Return how many columns are selected
    /**
     * If full is true, this function only returns the number of fully
     * selected columns.
     */
    int selectedColumnCount(bool full = false);
    //! Return how many columns with the given plot designation are (at least partly) selected
    int selectedColumnCount(SciDAVis::PlotDesignation pd);
    //! Returns true if column 'col' is selected; otherwise false
    /**
     * If full is true, this function only returns true if the whole
     * column is selected.
     */
    bool isColumnSelected(int col, bool full = false);
    //! Return all selected columns
    /**
     * If full is true, this function only returns a column if the whole
     * column is selected.
     */
    QList<Column *> selectedColumns(bool full = false);
    //! Return indices of all selected columns in ascending order
    QList<int> selectedColumnIndices(bool full = false);
    //! Build structured UTF-8 JSON MIME payload for MultiLayer::kColumnMimeType
    static QByteArray buildColumnMimePayload(future::Table *table, const QList<int> &colIndices,
                                             int anchorCol = -1);
    static QList<MultiLayer *> open2DGraphs(ApplicationWindow *app);
    static void addTableToGraphTarget(ApplicationWindow *app, ::Table *legacyTbl, TableView *view,
                                      MultiLayer *targetMl, bool rightY);
    static void populateAddToGraphMenu(QMenu *menu, ::Table *legacyTbl, TableView *view,
                                       bool includeDirectActions = true);
    QByteArray buildSelectedColumnsMimePayload(int clickedCol = -1);
    bool startColumnDrag(const QList<int> &explicitCols, int clickedCol = -1,
                         QWidget *dragSource = nullptr);
    //! Return how many rows are (at least partly) selected
    /**
     * If full is true, this function only returns the number of fully
     * selected rows.
     */
    int selectedRowCount(bool full = false);
    //! Returns true if row 'row' is selected; otherwise false
    /**
     * If full is true, this function only returns true if the whole
     * row is selected.
     */
    bool isRowSelected(int row, bool full = false);
    //! Return the index of the first selected column
    /**
     * If full is true, this function only looks for fully
     * selected columns.
     */
    int firstSelectedColumn(bool full = false);
    //! Return the index of the last selected column
    /**
     * If full is true, this function only looks for fully
     * selected columns.
     */
    int lastSelectedColumn(bool full = false);
    //! Return the index of the first selected row
    /**
     * If full is true, this function only looks for fully
     * selected rows.
     */
    int firstSelectedRow(bool full = false);
    //! Return the index of the last selected row
    /**
     * If full is true, this function only looks for fully
     * selected rows.
     */
    int lastSelectedRow(bool full = false);
    //! Get the complete set of selected rows.
    IntervalAttribute<bool> selectedRows(bool full = false);
    //! Return whether multiple regions are selected
    bool hasMultiSelection();
    //! Return whether a cell is selected
    bool isCellSelected(int row, int col);
    //! Select/Deselect a cell
    void setCellSelected(int row, int col, bool select = true);
    //! Select/Deselect a range of cells
    void setCellsSelected(int first_row, int first_col, int last_row, int last_col,
                          bool select = true);
    //! Determine the current cell (-1 if no cell is designated as the current)
    void getCurrentCell(int *row, int *col);
    //@}

    void setColumnWidth(int col, int width);
    //! Give the column the width that the table already has, whatever columns are selected
    void showColumnWidth(int col, int width);
    int columnWidth(int col) const;
    void autoExpandColumnWidthForHeader(int col, bool fitDataCellsToo = false);
    bool formulaModeActive() const;
    void setOriginProStyle(bool enabled);
    bool isOriginProStyle() const { return d_origin_pro_style; }
    //! Merge the view relayouts of a run of single-column inserts/removals into one (nestable)
    void beginBulkColumnChange();
    void endBulkColumnChange();
    void syncOriginWorksheetTabBar();

public slots:
    void activateFormulaMode(bool on);
    void goToCell(int row, int col);
    void rereadSectionSizes();
    void selectAll();
    void deselectAll();
    void toggleControlTabBar();
    void toggleComments();
    void showControlDescriptionTab();
    void showControlTypeTab();
    void showControlFormulaTab();
    void handleHorizontalSectionResized(int logicalIndex, int oldSize, int newSize);
    void goToNextColumn();
    void goToPreviousColumn();

signals:
    //! Emitted for multi-cell numeric selections with N / Mean / SD (empty otherwise).
    void selectionStatsChanged(const QString &summary);
    void worksheetSelectionStatsDetailed(int count, double mean, double sum, double sd,
                                         const QString &coordText);

protected slots:
    //! Advance current cell after [Return] or [Enter] was pressed
    void advanceCell();
    void handleHorizontalSectionMoved(int index, int from, int to);
    void handleHorizontalHeaderDoubleClicked(int index);
    void handleFormatLineEditChange();
    void handleAspectDescriptionChanged(const AbstractAspect *aspect);
    void handleAspectAdded(const AbstractAspect *aspect);
    void handleAspectAboutToBeRemoved(const AbstractAspect *aspect, int index);
    void updateTypeInfo();
    void updateFormatBox();
    void handleHeaderDataChanged(Qt::Orientation orientation, int first, int last);
    void currentColumnChanged(const QModelIndex &current, const QModelIndex &previous);
    void selectionChanged(const QItemSelection &selected, const QItemSelection &deselected);
    void applyDescription();
    void applyType();

protected:
    //! Tells which texts (\a unread by row) a change of the type of \a col has emptied.
    static QString unreadTextsNotice(const Column *col, const QMap<int, QString> &unread);
    void applySelectedType(QStringList *notices);
    //! Shows the notices of a type change; does nothing if there are none.
    void showUnreadTexts(QWidget *parent, const QStringList &notices);
    //! Pointer to the item delegate
    TableItemDelegate *d_delegate;
    //! Pointer to the current underlying model
    TableModel *d_model;

    virtual void changeEvent(QEvent *event);
    void retranslateStrings();
    void setColumnForControlTabs(int col);
    void initWorksheetQuickBar(QWidget *parentWidget);
    void initOriginWorksheetTabBar(QWidget *parentWidget);
    QString originLongNameHeaderLabel() const;
    void syncQuickBarState();
    //! syncQuickBarState() once the event loop runs again (merges per-column requests)
    void scheduleQuickBarSync();
    void applyQuickColumnRole(int roleCode);
    void applyQuickFormula();
    void cancelQuickFormula();
    void insertQuickFxSnippet(const QString &snippet, int selectStartInSnippet = -1,
                              int selectLen = 0);
    void triggerQuickPlot(int curveStyle);
    void triggerQuickAddToGraph();
    void updateSelectionStats();
    void updateCornerLabelsMinWidth();
    void ensureSubWindowActivationHook();

    bool eventFilter(QObject *watched, QEvent *event);

    //! UI with options tabs (description, format, formula etc.)
    Ui::ControlTabs ui;
    //! The table view (first part of the UI)
    TableViewWidget *d_view_widget;
    //! Widget that contains the control tabs UI from #ui
    QWidget *d_control_tabs;
    //! Button to toogle the visibility of #d_tool_box
    QToolButton *d_hide_button;
    QHBoxLayout *d_main_layout;
    QFrame *d_quick_bar = nullptr;
    QToolButton *d_btn_role_x = nullptr;
    QToolButton *d_btn_role_y = nullptr;
    QToolButton *d_btn_role_yerr = nullptr;
    QToolButton *d_btn_role_xerr = nullptr;
    QToolButton *d_btn_role_z = nullptr;
    QToolButton *d_btn_role_label = nullptr;
    QToolButton *d_btn_role_none = nullptr;
    QLabel *d_lbl_quick_fx = nullptr;
    QLineEdit *d_edit_quick_fx = nullptr;
    QToolButton *d_btn_quick_fx_col = nullptr;
    QToolButton *d_btn_quick_fx_func = nullptr;
    QToolButton *d_btn_quick_fx_apply = nullptr;
    QToolButton *d_btn_quick_fx_cancel = nullptr;
    QToolButton *d_btn_quick_plot_lp = nullptr;
    QToolButton *d_btn_quick_plot_scatter = nullptr;
    QToolButton *d_btn_quick_plot_line = nullptr;
    QToolButton *d_btn_quick_add_graph = nullptr;
    QMenu *d_menu_quick_add_graph = nullptr;
    QToolButton *d_btn_quick_col_props = nullptr;
    QFrame *d_origin_tab_bar = nullptr;
    QToolButton *d_origin_sheet_prev_btn = nullptr;
    QToolButton *d_origin_sheet_next_btn = nullptr;
    QPushButton *d_origin_sheet_tab_btn = nullptr;
    QToolButton *d_origin_sheet_add_btn = nullptr;
    QPointer<QAbstractButton> d_corner_btn;
    TableDoubleHeaderView *d_horizontal_header;
    QPointer<future::Table> d_table;
    QLabel *d_long_name_label = nullptr;
    QLineEdit *d_long_name_edit = nullptr;
    QLabel *d_units_label = nullptr;
    QLineEdit *d_units_edit = nullptr;
    QPointer<QWidget> d_last_desc_edit;
    bool d_updating_ui = false;
    bool d_quick_bar_sync_pending = false;
    bool d_quick_fx_dirty = false;
    bool d_mdi_hooked = false;
    int d_bulk_column_change = 0;
    bool d_comment_dirty = false;
    bool d_user_hid_comments = false;
    bool d_cell_drag_candidate = false;
    bool d_cell_drag_started = false;
    bool d_cell_drag_was_edge = false;
    bool d_edge_hover_cursor = false;
    QPoint d_cell_drag_start_pos;
    int d_cell_drag_col = -1;
    QString d_last_selection_stats;
    bool d_origin_pro_style = false;
    bool d_programmatic_col_resize = false;
    QHash<const Column *, int> d_saved_pre_origin_col_widths;
    QSet<const Column *> d_origin_manual_resized_cols;
    int d_last_stats_count = -1;
    double d_last_stats_mean = 0.0;
    double d_last_stats_sum = 0.0;
    double d_last_stats_sd = 0.0;
    QString d_last_stats_coord;

    bool isPointOnSelectionEdge(const QPoint &viewportPos);

    //! Initialization
    void init();
};

#endif
