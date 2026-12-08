/***************************************************************************
    File                 : TableDoubleHeaderView.h
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2007 by Tilman Benkert,
    Email (use @ for *)  : thzs*gmx.net
    Description          : Horizontal header for TableView displaying comments in a second header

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

#ifndef TABLEDOUBLEHEADERVIEW_H
#define TABLEDOUBLEHEADERVIEW_H

#include <QHeaderView>
#include <QList>
#include <QPoint>
#include <QPointer>
#include "TableModel.h"

class QLineEdit;
class QMouseEvent;

//! Slave header for TableDoubleHeaderView
/**
 * This class is only to be used by TableDoubleHeaderView.
 * It allows for displaying two horizontal headers in a TableView.
 * A TableCommentsHeaderView displays the column comments
 * in a second header below the normal header. It is completely
 * controlled by a TableDoubleHeaderView object and thus has
 * a master-slave relationship to it. This would be an inner class
 * of TableDoubleHeaderView if Qt allowed this.
 */
class TableCommentsHeaderView : public QHeaderView
{
    Q_OBJECT

public:
    TableCommentsHeaderView(QWidget *parent = 0);
    virtual ~TableCommentsHeaderView();

    virtual void setModel(QAbstractItemModel *model);
    virtual QSize sizeHint() const override;
    int subRowLineHeight() const;
    int subRowCount() const;
    bool anyColumnHasFormula() const;
    void setOriginProStyle(bool enabled) { d_origin_pro_style = enabled; update(); }
    bool isOriginProStyle() const { return d_origin_pro_style; }

protected:
    virtual void paintSection(QPainter *painter, const QRect &rect,
                              int logicalIndex) const override;

    // QPointer: TableView deletes its model before ~QWidget, which may still ask for sizeHint().
    QPointer<TableModel> d_table_model;
    bool d_origin_pro_style = false;
    // anyColumnHasFormula() cache, valid while Column::formulaEpoch() stays the same
    mutable quint64 d_formula_scan_epoch = 0;
    mutable const void *d_formula_scan_model = nullptr;
    mutable bool d_formula_scan_result = false;

    friend class TableDoubleHeaderView; // access to paintSection (protected)
};

//! Horizontal header for TableView displaying comments in a second header
/*
 * This class is only to be used by TableView.
 * It allows for displaying two horizontal headers.
 * A TableDoubleHeaderView displays the column name, plot designation, and
 * type icon in a normal QHeaderView and below that a second header
 * which displays the column comments.
 *
 * \sa TableCommentsHeaderView
 * \sa QHeaderView
 */
class TableDoubleHeaderView : public QHeaderView
{
    Q_OBJECT

private:
    TableCommentsHeaderView *d_slave;

public:
    TableDoubleHeaderView(QWidget *parent = 0);
    ~TableDoubleHeaderView();

    virtual void setModel(QAbstractItemModel *model);
    virtual QSize sizeHint() const;
    //! Show or hide (if on = false) the column comments
    void showComments(bool on = true);
    //! Return whether comments are show currently
    bool areCommentsShown() const;
    int topHeaderHeight() const;
    int subRowLineHeight() const { return d_slave ? d_slave->subRowLineHeight() : 22; }
    int subRowCount() const { return d_slave ? d_slave->subRowCount() : 4; }
    bool handleSubHeaderDoubleClick(const QPoint &pos);
    void beginInlineSubHeaderEdit(int logicalCol, int subRow);
    void commitInlineSubHeaderEdit();
    void cancelInlineSubHeaderEdit();
    void setOriginProStyle(bool enabled);
    bool isOriginProStyle() const { return d_origin_pro_style; }

public slots:
    // adjust geometry and repaint header
    void refresh();
    // refresh() once the event loop runs again (several requests are merged into one)
    void scheduleRefresh();
    // refresh() if the formula sub-row appeared or disappeared, checked once the event loop
    // runs again
    void scheduleSubRowCheck();
    // React to a header data change
    void headerDataChanged(Qt::Orientation orientation, int logicalFirst, int logicalLast);

protected slots:
    void sectionsInserted(const QModelIndex &parent, int logicalFirst, int logicalLast);

protected:
    virtual void paintSection(QPainter *painter, const QRect &rect, int logicalIndex) const;
    virtual void mousePressEvent(QMouseEvent *event) override;
    virtual void mouseMoveEvent(QMouseEvent *event) override;
    virtual void mouseReleaseEvent(QMouseEvent *event) override;
    virtual void mouseDoubleClickEvent(QMouseEvent *event) override;
    virtual bool eventFilter(QObject *watched, QEvent *event) override;
    virtual bool viewportEvent(QEvent *event) override;

    //! Flag: show/high column comments
    bool d_show_comments;
    bool d_drag_candidate = false;
    bool d_drag_started = false;
    QPoint d_drag_start_pos;
    int d_pressed_logical_col = -1;
    QList<int> d_saved_selected_cols;
    QPointer<QLineEdit> d_inline_editor;
    int d_inline_col = -1;
    int d_inline_subrow = -1;
    QString d_inline_initial_text;
    bool d_inline_had_multiline_comment = false;
    bool d_committing_inline = false;
    int d_last_subrow_count = 4;
    bool d_refresh_pending = false;
    bool d_subrow_check_pending = false;
    bool d_origin_pro_style = false;
    QPointer<QAbstractItemModel> d_observed_model;
};

#endif // #ifndef TABLEDOUBLEHEADERVIEW_H
