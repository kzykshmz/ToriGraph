/***************************************************************************
        File                 : TableStatistics.cpp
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
#include "TableStatistics.h"
#include "table/TableModel.h"
#include "table/TableView.h"
#include "table/future_Table.h"
#include "table/TableDoubleHeaderView.h"
#include "core/Project.h"
#include "core/column/Column.h"
#include "core/datatypes/Double2StringFilter.h"

#include <QIODevice>
#include <QList>
#include <QMenu>
#include <QContextMenuEvent>
#include <QTextCodec>
#include <QTextStream>
#include <gsl/gsl_vector.h>
#include <gsl/gsl_statistics.h>

TableStatistics::TableStatistics(ScriptingEnv *env, QWidget *parent, Table *base, Type t,
                                 QList<int> targets)
    : Table(env, 1, 1, "", parent, ""), d_base(base), d_type(t), d_targets(targets)
{
#ifdef LEGACY_CODE_0_2_x
    static_cast<TableModel *>(d_view_widget->model())->setReadOnly(true);
    d_hide_button->hide();
    d_control_tabs->hide();

    d_future_table->action_cut_selection->setEnabled(false);
    d_future_table->action_paste_into_selection->setEnabled(false);
    d_future_table->action_paste_into_selection_transposed->setEnabled(false);
    d_future_table->action_set_formula->setEnabled(false);
    d_future_table->action_clear_selection->setEnabled(false);
    d_future_table->action_recalculate->setEnabled(false);
    d_future_table->action_fill_row_numbers->setEnabled(false);
    d_future_table->action_fill_random->setEnabled(false);
    d_future_table->action_add_column->setEnabled(false);
    d_future_table->action_clear_table->setEnabled(false);
    d_future_table->action_sort_table->setEnabled(false);
    d_future_table->action_dimensions_dialog->setEnabled(false);
    d_future_table->action_insert_columns->setEnabled(false);
    d_future_table->action_remove_columns->setEnabled(false);
    d_future_table->action_clear_columns->setEnabled(false);
    d_future_table->action_add_columns->setEnabled(false);
    d_future_table->action_normalize_columns->setEnabled(false);
    d_future_table->action_normalize_selection->setEnabled(false);
    d_future_table->action_sort_columns->setEnabled(false);
    d_future_table->action_statistics_columns->setEnabled(false);
    d_future_table->action_type_format->setEnabled(false);
    d_future_table->action_edit_description->setEnabled(false);
    d_future_table->action_insert_rows->setEnabled(false);
    d_future_table->action_remove_rows->setEnabled(false);
    d_future_table->action_clear_rows->setEnabled(false);
    d_future_table->action_add_rows->setEnabled(false);
    d_future_table->action_statistics_rows->setEnabled(false);
    d_future_table->action_toggle_tabbar->setEnabled(false);

#endif
    setCaptionPolicy(MyWidget::Both);
    if (!d_base)
        return;
    if (d_type == TableStatistics::StatRow) {
        for (int target : d_targets)
            d_target_rows << future::RowRange(d_base->d_future_table, target, target);
        setName(QString(d_base->name()) + "-" + tr("RowStats"));
        setWindowLabel(tr("Row Statistics of %1").arg(d_base->name()));
        d_future_table->setRowCount(d_targets.size());
        d_future_table->setColumnCount(9);
        setColName(0, tr("Row"));
        setColName(1, tr("Cols"));
        setColName(2, tr("Mean"));
        setColName(3, tr("StandardDev"));
        setColName(4, tr("Variance"));
        setColName(5, tr("Sum"));
        setColName(6, tr("Max"));
        setColName(7, tr("Min"));
        setColName(8, "N");

        for (int i = 0; i < 9; i++)
            setColumnType(i, SciDAVis::ColumnMode::Numeric);

        Double2StringFilter *pFilter =
                qobject_cast<Double2StringFilter *>(column(0)->outputFilter());
        Q_ASSERT(pFilter != NULL);
        pFilter->setNumDigits(0);
        pFilter->setNumericFormat('f');
        pFilter = qobject_cast<Double2StringFilter *>(column(1)->outputFilter());
        Q_ASSERT(pFilter != NULL);
        pFilter->setNumDigits(0);
        pFilter->setNumericFormat('f');
        pFilter = qobject_cast<Double2StringFilter *>(column(8)->outputFilter());
        Q_ASSERT(pFilter != NULL);
        pFilter->setNumDigits(0);
        pFilter->setNumericFormat('f');

        update(d_base, QString());
    } else if (d_type == TableStatistics::StatColumn) {
        for (int target : d_targets)
            d_target_columns << d_base->column(target);
        setName(QString(d_base->name()) + "-" + tr("ColStats"));
        setWindowLabel(tr("Column Statistics of %1").arg(d_base->name()));
        d_future_table->setRowCount(d_targets.size());
        d_future_table->setColumnCount(11);
        setColName(0, tr("Col"));
        setColName(1, tr("Rows"));
        setColName(2, tr("Mean"));
        setColName(3, tr("StandardDev"));
        setColName(4, tr("Variance"));
        setColName(5, tr("Sum"));
        setColName(6, tr("iMax"));
        setColName(7, tr("Max"));
        setColName(8, tr("iMin"));
        setColName(9, tr("Min"));
        setColName(10, "N");

        for (int i = 0; i < 2; i++)
            setColumnType(i, SciDAVis::ColumnMode::Text);

        for (int i = 2; i < 11; i++)
            setColumnType(i, SciDAVis::ColumnMode::Numeric);

        Double2StringFilter *pFilter =
                qobject_cast<Double2StringFilter *>(column(6)->outputFilter());
        Q_ASSERT(pFilter != NULL);
        pFilter->setNumDigits(0);
        pFilter->setNumericFormat('f');
        pFilter = qobject_cast<Double2StringFilter *>(column(8)->outputFilter());
        Q_ASSERT(pFilter != NULL);
        pFilter->setNumDigits(0);
        pFilter->setNumericFormat('f');
        pFilter = qobject_cast<Double2StringFilter *>(column(10)->outputFilter());
        Q_ASSERT(pFilter != NULL);
        pFilter->setNumDigits(0);
        pFilter->setNumericFormat('f');

        for (int i = 0; i < d_targets.size(); i++)
            update(d_base, d_base->colName(d_targets.at(i)));
    }
    setColPlotDesignation(0, SciDAVis::X);
}

void TableStatistics::syncTargets()
{
    if (d_type == TableStatistics::StatRow) {
        d_targets.clear();
        for (future::RowRange &r : d_target_rows) {
            r.follow();
            if (r.first() <= r.last())
                d_targets << r.first();
        }
        return;
    }
    for (int k = 0; k < d_target_columns.size(); ++k) {
        const int idx = d_base->d_future_table->columnIndex(d_target_columns.at(k));
        if (idx >= 0)
            d_targets[k] = idx;
    }
}

void TableStatistics::setSourceColumns(const QList<int> &columns)
{
    if (!d_base || d_type != TableStatistics::StatRow)
        return;
    d_has_source_columns = true;
    d_source_columns.clear();
    for (int col : columns) {
        if (Column *c = d_base->column(col))
            d_source_columns << c;
    }
    update(d_base, QString());
}

void TableStatistics::update(Table *t, const QString &colName)
{
    if (!d_base || t != d_base)
        return;
    syncTargets();

    ScopedProjectUndoSuppressor undoSuppress(d_future_table ? d_future_table->project() : nullptr);

    if (d_type == TableStatistics::StatRow) {
        QList<Column *> columns;
        if (d_has_source_columns) {
            for (const QPointer<Column> &c : d_source_columns) {
                if (c && d_base->d_future_table->columnIndex(c) >= 0)
                    columns << c;
            }
        } else {
            for (int col = 0; col < d_base->numCols(); col++)
                columns << d_base->column(col);
        }
        d_future_table->setRowCount(d_targets.size()); // rows were removed, or came back
        for (int destRow = 0; destRow < d_targets.size(); destRow++) {
            int srcRow = d_targets[destRow];

            QList<Column *> validCells;
            for (Column *srcCol : columns) {
                if (srcCol && srcCol->rowCount() > srcRow
                    && srcCol->columnMode() == SciDAVis::ColumnMode::Numeric
                    && !srcCol->isInvalid(srcRow) && !srcCol->isMasked(srcRow)
                    && std::isfinite(srcCol->valueAt(srcRow)))
                    validCells.append(srcCol);
            }

            column(0)->setValueAt(destRow, srcRow + 1);
            column(1)->setValueAt(destRow, columns.size());
            if (validCells.count() > 0) {
                double *data = new double[validCells.count()];
                gsl_vector *y = gsl_vector_alloc(validCells.count());

                int index = 0;
                foreach (Column *srcCol, validCells) {
                    double val = srcCol->valueAt(srcRow);
                    gsl_vector_set(y, index, val);
                    data[index++] = val;
                }
                double mean = gsl_stats_mean(data, 1, validCells.count());
                double min, max;
                gsl_vector_minmax(y, &min, &max);

                column(2)->setValueAt(destRow, mean);
                // The sample SD / variance need n >= 2 (GSL returns NaN for n = 1): leave the
                // cells empty instead of writing NaN into the statistics table.
                if (validCells.count() >= 2) {
                    column(3)->setValueAt(destRow, gsl_stats_sd(data, 1, validCells.count()));
                    column(4)->setValueAt(destRow,
                                          gsl_stats_variance(data, 1, validCells.count()));
                } else {
                    column(3)->setInvalid(destRow, true);
                    column(4)->setInvalid(destRow, true);
                }
                column(5)->setValueAt(destRow, mean * validCells.count());
                column(6)->setValueAt(destRow, max);
                column(7)->setValueAt(destRow, min);
                column(8)->setValueAt(destRow, validCells.count());

                gsl_vector_free(y);
                delete[] data;
            } else {
                for (int i = 2; i < 8; i++)
                    column(i)->setInvalid(destRow, true);
                column(8)->setValueAt(destRow, 0);
            }
        }
    } else if (d_type == TableStatistics::StatColumn) {
        for (int destRow = 0; destRow < d_targets.size(); destRow++) {
            if (colName == QString(d_base->name()) + "_" + d_base->colLabel(d_targets[destRow])) {
                int colIndex = d_base->colIndex(colName);
                Column *col = (colIndex >= 0) ? d_base->column(colIndex) : nullptr;
                if (!col)
                    continue;

                auto clearStatsRow = [&](int rowsCount) {
                    column(0)->setTextAt(destRow, d_base->colLabel(colIndex));
                    column(1)->setTextAt(destRow,
                                         rowsCount > 0
                                                 ? ("[1:" + QString::number(rowsCount) + "]")
                                                 : QString());
                    for (int i = 2; i < 10; ++i)
                        column(i)->setInvalid(destRow, true);
                    column(10)->setValueAt(destRow, 0);
                };

                if (col->columnMode() != SciDAVis::ColumnMode::Numeric) {
                    clearStatsRow(col->rowCount());
                    continue;
                }

                int rows = col->rowCount();
                if (rows == 0) {
                    clearStatsRow(0);
                    continue;
                }

                QList<int> validCells;
                for (int row = 0; row < rows; ++row) {
                    if (!col->isInvalid(row) && !col->isMasked(row)
                        && std::isfinite(col->valueAt(row)))
                        validCells.append(row);
                }
                if (validCells.count() == 0) {
                    clearStatsRow(rows);
                    continue;
                }

                double *data = new double[validCells.count()];
                gsl_vector *y = gsl_vector_alloc(validCells.count());

                int minIndex = validCells.at(0);
                int maxIndex = validCells.at(0);
                double val = col->valueAt(validCells.at(0));
                gsl_vector_set(y, 0, val);
                data[0] = val;
                double min = val, max = val;
                int index = 0;
                foreach (int row, validCells) {
                    if (index > 0) {
                        val = col->valueAt(row);
                        gsl_vector_set(y, index, val);
                        data[index] = val;
                        if (val < min) {
                            min = val;
                            minIndex = row;
                        }
                        if (val > max) {
                            max = val;
                            maxIndex = row;
                        }
                    }
                    index++;
                }
                double mean = gsl_stats_mean(data, 1, validCells.count());

                column(0)->setTextAt(destRow, d_base->colLabel(colIndex));
                column(1)->setTextAt(destRow, "[1:" + QString::number(rows) + "]");
                column(2)->setValueAt(destRow, mean);
                // The sample SD / variance need n >= 2 (GSL returns NaN for n = 1): leave the
                // cells empty instead of writing NaN into the statistics table.
                if (validCells.count() >= 2) {
                    column(3)->setValueAt(destRow, gsl_stats_sd(data, 1, validCells.count()));
                    column(4)->setValueAt(destRow,
                                          gsl_stats_variance(data, 1, validCells.count()));
                } else {
                    column(3)->setInvalid(destRow, true);
                    column(4)->setInvalid(destRow, true);
                }
                column(5)->setValueAt(destRow, mean * validCells.count());
                column(6)->setValueAt(destRow, maxIndex + 1);
                column(7)->setValueAt(destRow, max);
                column(8)->setValueAt(destRow, minIndex + 1);
                column(9)->setValueAt(destRow, min);
                column(10)->setValueAt(destRow, validCells.count());

                gsl_vector_free(y);
                delete[] data;
            }
        }
    }

    for (int i = 0; i < numCols(); i++)
        emit modifiedData(this, Table::colName(i));
}

void TableStatistics::renameCol(const QString &from, const QString &to)
{
    if (!d_base || d_type == TableStatistics::StatRow)
        return;
    ScopedProjectUndoSuppressor undoSuppress(d_future_table ? d_future_table->project() : nullptr);
    const QString prefix = QString(d_base->name()) + QLatin1Char('_');
    const QString newLabel = to.startsWith(prefix) ? to.mid(prefix.size()) : to.section('_', 1);
    for (int c = 0; c < d_targets.size(); c++)
        if (from == prefix + text(c, 0)) {
            column(0)->setTextAt(c, newLabel);
            return;
        }
}

void TableStatistics::removeCol(const QString &col)
{
    if (!d_base)
        return;
    ScopedProjectUndoSuppressor undoSuppress(d_future_table ? d_future_table->project() : nullptr);
    if (d_type == TableStatistics::StatRow) {
        update(d_base, col);
        return;
    }
    const QString prefix = QString(d_base->name()) + QLatin1Char('_');
    for (int c = 0; c < d_targets.size(); c++) {
        if (col == prefix + text(c, 0)) {
            d_targets.removeAt(c);
            d_removed_columns.append(qMakePair(d_target_columns.takeAt(c), c));
            d_future_table->removeRows(c, 1);
            break;
        }
    }
    syncTargets();
}

void TableStatistics::restoreRemovedCols()
{
    if (!d_base || d_type == TableStatistics::StatRow)
        return;
    ScopedProjectUndoSuppressor undoSuppress(d_future_table ? d_future_table->project() : nullptr);
    // last removed first, so that every row returns to the place it was taken from
    for (int i = d_removed_columns.size() - 1; i >= 0; --i) {
        Column *col = d_removed_columns.at(i).first;
        const int idx = col ? d_base->d_future_table->columnIndex(col) : -1;
        if (col && idx < 0)
            continue; // still removed
        const int row = qMin(d_removed_columns.at(i).second, d_targets.size());
        d_removed_columns.removeAt(i);
        if (!col)
            continue; // deleted: its removal can no longer be undone
        d_targets.insert(row, idx);
        d_target_columns.insert(row, col);
        d_future_table->insertRows(row, 1);
        update(d_base, d_base->colName(idx));
    }
}

QString TableStatistics::saveToString(const QString &geometry)
{
    if (!d_base)
        return QString();
    syncTargets();
    QString s = "<TableStatistics>\n";
    s += QString(name()) + "\t";
    s += QString(d_base->name()) + "\t";
    s += QString(d_type == StatRow ? "row" : "col") + "\t";
    s += birthDate() + "\n";
    s += "Targets";
    for (QList<int>::iterator i = d_targets.begin(); i != d_targets.end(); ++i)
        s += "\t" + QString::number(*i);
    s += "\n";
    s += geometry;
    s += saveHeader();
    s += saveColumnWidths();
    s += saveCommands();
    s += saveColumnTypes();
    s += saveComments();
    if (d_has_source_columns) {
        s += "StatColumns";
        for (const QPointer<Column> &c : d_source_columns) {
            const int idx = c ? d_base->d_future_table->columnIndex(c) : -1;
            if (idx >= 0)
                s += "\t" + QString::number(idx);
        }
        s += "\n";
    }
    s += "WindowLabel\t" + windowLabel() + "\t" + QString::number(captionPolicy()) + "\n";
    return s + "</TableStatistics>\n";
}

void TableStatistics::saveToDevice(QIODevice *device, const QString &geometry)
{
    if (!device)
        return;
    QTextStream stream(device);
    stream.setCodec(QTextCodec::codecForName("UTF-8"));
    stream << saveToString(geometry);
    stream.flush();
}

#ifdef LEGACY_CODE_0_2_x
bool TableStatistics::eventFilter(QObject *watched, QEvent *event)
{
    QHeaderView *v_header = d_view_widget->verticalHeader();

    if (event->type() == QEvent::ContextMenu) {
        QContextMenuEvent *cm_event = static_cast<QContextMenuEvent *>(event);
        QPoint global_pos = cm_event->globalPos();
        if (watched == v_header) {
            // no enabled actions for rows
        } else if (watched == d_horizontal_header) {
            QMenu context_menu;

            if (d_future_table->d_plot_menu) {
                context_menu.addMenu(d_future_table->d_plot_menu);
                context_menu.addSeparator();
            }

            QMenu *submenu = new QMenu(tr("S&et Column(s) As"), &context_menu);
            submenu->addAction(d_future_table->action_set_as_x);
            submenu->addAction(d_future_table->action_set_as_y);
            submenu->addAction(d_future_table->action_set_as_z);
            submenu->addSeparator();
            submenu->addAction(d_future_table->action_set_as_xerr);
            submenu->addAction(d_future_table->action_set_as_yerr);
            submenu->addSeparator();
            submenu->addAction(d_future_table->action_set_as_none);
            context_menu.addMenu(submenu);
            context_menu.addSeparator();

            connect(&context_menu, SIGNAL(aboutToShow()), d_future_table,
                    SLOT(adjustActionNames()));
            context_menu.addAction(d_future_table->action_toggle_comments);

            context_menu.exec(global_pos);
        } else if (watched == d_view_widget) {
            QMenu context_menu;

            if (d_future_table->d_plot_menu) {
                context_menu.addMenu(d_future_table->d_plot_menu);
                context_menu.addSeparator();
            }

            context_menu.addAction(d_future_table->action_copy_selection);
            context_menu.addSeparator();
            context_menu.addSeparator();

            connect(&context_menu, SIGNAL(aboutToShow()), d_future_table,
                    SLOT(adjustActionNames()));
            context_menu.addAction(d_future_table->action_toggle_comments);
            context_menu.addSeparator();
            context_menu.addAction(d_future_table->action_select_all);
            context_menu.addSeparator();
            context_menu.addAction(d_future_table->action_go_to_cell);

            context_menu.exec(global_pos);
        } else
            return TableView::eventFilter(watched, event);

        return true;
    } else
        return TableView::eventFilter(watched, event);
}
#endif
