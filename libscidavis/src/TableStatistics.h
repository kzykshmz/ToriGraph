/***************************************************************************
        File                 : TableStatistics.h
        Project              : SciDAVis
--------------------------------------------------------------------
        Copyright            : (C) 2006 by Knut Franke
        Email (use @ for *)  : knut.franke*gmx.de
        Description          : Table subclass that displays statistics on
                               columns or rows of another table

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
#ifndef TABLE_STATISTICS_H
#define TABLE_STATISTICS_H

#include "Table.h"

/*!\brief Table that computes and displays statistics on another Table.
 *
 * \section tablestats_future Future Plans
 * Make it possible to add new columns/rows to be monitored.
 */
class TableStatistics : public Table
{
    Q_OBJECT

public:
    //! supported statistics types
    enum Type { StatRow, StatColumn };
    TableStatistics(ScriptingEnv *env, QWidget *parent, Table *base, Type, QList<int> targets);
    //! return the type of statistics
    Type type() const { return d_type; }
    //! return the base table of which statistics are displayed
    Table *base() const { return d_base.data(); }
    //! StatRow: use only these columns of the base table (default: all numeric columns)
    void setSourceColumns(const QList<int> &columns);
    // saving
    virtual QString saveToString(const QString &geometry);
    void saveToDevice(QIODevice *device, const QString &geometry);

public slots:
    //! update statistics after a column has changed (to be connected with Table::modifiedData)
    void update(Table *, const QString &colName);
    //! handle renaming of columns (to be connected with Table::changedColHeader)
    void renameCol(const QString &, const QString &);
    //! remove statistics of removed columns (to be connected with Table::removedCol)
    void removeCol(const QString &);
    //! bring back the statistics of removed columns that are in the base table again after Undo
    //! (to be connected with future::Table::columnsInserted)
    void restoreRemovedCols();

protected:
    bool eventFilter(QObject *watched, QEvent *event);

private:
    QPointer<Table> d_base;
    Type d_type;
    //! Sets d_targets to the present positions of the target columns or rows, which move when
    //! columns or rows of the base table are inserted, moved or removed.
    void syncTargets();
    QList<int> d_targets;
    QList<future::RowRange> d_target_rows; // StatRow: all rows, those removed since included
    QList<QPointer<Column>> d_target_columns; // StatColumn: the columns of d_targets
    bool d_has_source_columns = false; // StatRow: setSourceColumns() was called
    QList<QPointer<Column>> d_source_columns;
    //! StatColumn: removed target columns and the rows they had, in the order of removal
    QList<QPair<QPointer<Column>, int>> d_removed_columns;
};

#endif
