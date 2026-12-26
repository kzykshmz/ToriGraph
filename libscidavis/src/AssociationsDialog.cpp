/***************************************************************************
    File                 : AssociationsDialog.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Plot associations dialog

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
#include "AssociationsDialog.h"
#include "MultiLayer.h"
#include "Table.h"
#include "core/column/Column.h"
#include "FunctionCurve.h"
#include "PlotCurve.h"
#include "QwtErrorPlotCurve.h"
#include "VectorCurve.h"

#include <QLabel>
#include <QComboBox>
#include <QPointer>
#include <QSignalBlocker>
#include <QListWidget>
#include <QPushButton>
#include <QTableWidget>
#include <QHeaderView>
#include <QCheckBox>
#include <QEvent>
#include <QKeyEvent>
#include <QLayout>
#include <QScopedValueRollback>
#include <QScopedValueRollback>
#include <QApplication>
#include <QMessageBox>

namespace {
struct DataCurveTableRebinder : public DataCurve
{
    static void rebindTable(DataCurve *c, Table *newTable)
    {
        if (!c || !newTable || c->table() == newTable)
            return;
        const bool wasFull = c->isFullRange();
        QPointer<Table> DataCurve::*tblMember = &DataCurveTableRebinder::d_table;
        int DataCurve::*startMember = &DataCurveTableRebinder::d_start_row;
        int DataCurve::*endMember = &DataCurveTableRebinder::d_end_row;
        c->*tblMember = newTable;
        const int maxEnd = qMax(0, newTable->numRows() - 1);
        if (wasFull || (c->*endMember) > maxEnd) {
            c->*startMember = 0;
            c->*endMember = maxEnd;
        }
    }
};
} // namespace

AssociationsDialog::AssociationsDialog(QWidget *parent, Qt::WindowFlags fl)
    : QDialog(parent, fl)
{
    setWindowTitle(tr("Plot Associations"));
    setSizeGripEnabled(true);
    setFocus();

    QVBoxLayout *vl = new QVBoxLayout();

    QHBoxLayout *hbox1 = new QHBoxLayout();
    hbox1->addWidget(new QLabel(tr("Worksheet:")));

    boxTable = new QComboBox();
    boxTable->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    hbox1->addWidget(boxTable, 1);

    tableCaptionLabel = new QLabel();
    tableCaptionLabel->hide();
    hbox1->addWidget(tableCaptionLabel);
    vl->addLayout(hbox1);

    table = new QTableWidget(3, 5);
    table->verticalHeader()->hide();
#if QT_VERSION >= 0x050000
    table->horizontalHeader()->setSectionsClickable(false);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
#else
    table->horizontalHeader()->setClickable(false);
    table->horizontalHeader()->setResizeMode(QHeaderView::Stretch);
    table->verticalHeader()->setResizeMode(QHeaderView::ResizeToContents);
#endif

    table->setMaximumHeight(8 * table->rowHeight(0));
    table->setHorizontalHeaderLabels(QStringList() << tr("Column") << tr("X") << tr("Y")
                                                   << tr("xErr") << tr("yErr"));
    vl->addWidget(table);

    associations = new QListWidget();
    associations->setSelectionMode(QListWidget::SingleSelection);
    vl->addWidget(associations);

    btnApply = new QPushButton(tr("&Update curves"));
    btnOK = new QPushButton(tr("&OK"));
    btnOK->setDefault(true);
    btnCancel = new QPushButton(tr("&Cancel"));

    QHBoxLayout *hbox2 = new QHBoxLayout();
    hbox2->addStretch();
    hbox2->addWidget(btnApply);
    hbox2->addWidget(btnOK);
    hbox2->addWidget(btnCancel);
    vl->addStretch();
    vl->addLayout(hbox2);
    setLayout(vl);

    active_table = 0;
    tables = 0;

    connect(associations, SIGNAL(currentRowChanged(int)), this, SLOT(updateTable(int)));
    connect(boxTable, SIGNAL(currentIndexChanged(int)), this, SLOT(selectWorksheet(int)));
    connect(btnOK, SIGNAL(clicked()), this, SLOT(accept()));
    connect(btnCancel, SIGNAL(clicked()), this, SLOT(reject()));
    connect(btnApply, SIGNAL(clicked()), this, SLOT(updateCurves()));
}

void AssociationsDialog::done(int result)
{
    QDialog::done(result);
    if (testAttribute(Qt::WA_DeleteOnClose))
        deleteLater();
}

void AssociationsDialog::accept()
{
    updateCurves();
    QDialog::accept();
}

void AssociationsDialog::updateCurves()
{
    if (!graphGuard)
        return;

    QPointer<MultiLayer> mlGuard = graphGuard->multiLayerParent();
    const QString beforeSnap = mlGuard ? mlGuard->captureUndoSnapshot() : QString();

    QApplication::setOverrideCursor(Qt::WaitCursor);

    bool addedAnyErrorCurve = false;
    for (int i = 0; i < associations->count(); i++) {
        if (associations->item(i)) {
            const int beforeCurves = graphGuard->curves();
            changePlotAssociation(i, plotAssociation(associations->item(i)->text()));
            if (graphGuard->curves() != beforeCurves)
                addedAnyErrorCurve = true;
        }
    }
    if (graphGuard)
        graphGuard->updatePlot();

    QApplication::restoreOverrideCursor();

    if (mlGuard && !beforeSnap.isEmpty())
        mlGuard->pushUndoSnapshot(tr("Plot Associations"), beforeSnap);
    if (addedAnyErrorCurve && graphGuard) {
        const int curRow = associations->currentRow();
        setGraph(graphGuard.data());
        if (curRow >= 0 && curRow < associations->count())
            associations->setCurrentRow(curRow);
    }
}

void AssociationsDialog::changePlotAssociation(int curve, const QString &text)
{
    if (!graphGuard || curve < 0 || curve >= dataCurvesList.size() || text.isEmpty())
        return;
    DataCurve *c = dynamic_cast<DataCurve *>(graphGuard->curve(dataCurvesList[curve]));
    if (!c || c->type() == Graph::Function)
        return;

    Table *targetTable = findTable(curve);
    if (c->plotAssociation() == text && (!targetTable || c->table() == targetTable))
        return;

    if (targetTable && targetTable != c->table())
        DataCurveTableRebinder::rebindTable(c, targetTable);

#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    QStringList lst = text.split(",", Qt::SkipEmptyParts);
#else
    QStringList lst = text.split(",", QString::SkipEmptyParts);
#endif
    if (lst.count() == 2) {
        c->setXColumnName(lst[0].remove("(X)"));
        c->setTitle(lst[1].remove("(Y)"));
        c->loadData();
    } else if (lst.count() >= 3 && !dynamic_cast<QwtErrorPlotCurve *>(c)
               && !dynamic_cast<VectorCurve *>(c)) {
        // XY DataCurve with newly assigned or updated xErr / yErr column(s)
        c->setXColumnName(lst[0].remove("(X)"));
        c->setTitle(lst[1].remove("(Y)"));
        c->loadData();
        for (int k = 2; k < lst.count(); ++k) {
            QString tok = lst[k];
            if (!tok.contains("(xErr)") && !tok.contains("(yErr)"))
                continue;
            const int dir = tok.contains("(xErr)") ? QwtErrorPlotCurve::Horizontal
                                                   : QwtErrorPlotCurve::Vertical;
            const QString erColShort = tok.remove("(xErr)").remove("(yErr)").trimmed();
            if (erColShort.isEmpty() || !c->table())
                continue;
            QwtErrorPlotCurve *existingEr = nullptr;
            for (int ci = 0; ci < graphGuard->curves(); ++ci) {
                auto *er = dynamic_cast<QwtErrorPlotCurve *>(graphGuard->curve(ci));
                if (er && er->masterCurve() == c && er->direction() == dir) {
                    existingEr = er;
                    break;
                }
            }
            if (existingEr) {
                if (existingEr->table() != c->table())
                    DataCurveTableRebinder::rebindTable(existingEr, c->table());
                existingEr->setTitle(erColShort);
                existingEr->loadData();
            } else {
                const QString prefix = c->table()->name() + QLatin1Char('_');
                const QString fullErr =
                        erColShort.startsWith(prefix) ? erColShort : (prefix + erColShort);
                if (graphGuard->addErrorBars(c->xColumnName(), c->title().text(), c->table(),
                                             fullErr, dir)
                    && graphGuard->curves() > 0) {
                    auto *addedEr = dynamic_cast<QwtErrorPlotCurve *>(
                            graphGuard->curve(graphGuard->curves() - 1));
                    if (addedEr && addedEr->masterCurve() != c) {
                        addedEr->detachFromMasterCurve();
                        addedEr->setMasterCurve(c);
                        addedEr->setVisible(c->isVisible());
                    }
                }
            }
        }
    } else if (lst.count() == 3) { // curve with error bars
        QwtErrorPlotCurve *er = dynamic_cast<QwtErrorPlotCurve *>(c);
        if (!er)
            return;
        QString xColName = lst[0].remove("(X)");
        QString yColName = lst[1].remove("(Y)");
        QString erColName = lst[2].remove("(xErr)").remove("(yErr)");
        DataCurve *master_curve = graphGuard->masterCurve(xColName, yColName);
        if (!master_curve)
            return;

        int type = QwtErrorPlotCurve::Vertical;
        if (text.contains("(xErr)"))
            type = QwtErrorPlotCurve::Horizontal;
        er->setDirection(type);
        er->setTitle(erColName);
        if (master_curve != er->masterCurve())
            er->setMasterCurve(master_curve);
        else
            er->loadData();
    } else if (lst.count() == 4) {
        VectorCurve *v = dynamic_cast<VectorCurve *>(c);
        if (!v)
            return;
        v->setXColumnName(lst[0].remove("(X)"));
        v->setTitle(lst[1].remove("(Y)"));

        QString xEndCol = lst[2].remove("(X)").remove("(A)");
        QString yEndCol = lst[3].remove("(Y)").remove("(M)");
        if (v->vectorEndXAColName() != xEndCol || v->vectorEndYMColName() != yEndCol)
            v->setVectorEnd(xEndCol, yEndCol);
        else
            v->loadData();
    }
    if (graphGuard)
        graphGuard->notifyChanges();
}

QString AssociationsDialog::plotAssociation(const QString &text)
{
    QString s = text;
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    QStringList lst = s.split(": ", Qt::SkipEmptyParts);
    if (lst.size() < 2)
        return QString();
    QStringList cols = lst[1].split(",", Qt::SkipEmptyParts);
#else
    QStringList lst = s.split(": ", QString::SkipEmptyParts);
    if (lst.size() < 2)
        return QString();
    QStringList cols = lst[1].split(",", QString::SkipEmptyParts);
#endif
    if (cols.isEmpty())
        return QString();

    QString tableName = lst[0];
    s = tableName + "_" + cols[0];
    for (int i = 1; i < (int)cols.count(); i++)
        s += "," + tableName + "_" + cols[i];
    return s;
}

void AssociationsDialog::initTablesList(QList<MyWidget *> *lst, int curve)
{
    if (tables != lst) {
        delete tables;
        tables = lst;
    }
    active_table = 0;

    {
        QSignalBlocker blocker(boxTable);
        boxTable->clear();
        if (tables) {
            for (int i = 0; i < tables->count(); i++) {
                Table *t = qobject_cast<Table *>(tables->at(i));
                if (t) {
                    boxTable->addItem(t->name(), t->objectName());
                    connect(t, &QObject::destroyed, this, &QWidget::close);
                }
            }
        }
    }

    if (associations->count() <= 0) {
        boxTable->setEnabled(false);
        table->setEnabled(false);
        table->setRowCount(0);
        btnApply->setEnabled(false);
        return;
    }

    boxTable->setEnabled(true);
    table->setEnabled(true);
    btnApply->setEnabled(true);

    int targetRow = dataCurvesList.indexOf(curve);
    if (targetRow < 0)
        targetRow = (curve >= 0 && curve < associations->count()) ? curve : 0;

    associations->setCurrentRow(targetRow);
}

Table *AssociationsDialog::findTable(int index)
{
    if (!tables || index < 0 || index >= associations->count() || !associations->item(index))
        return 0;
    QString text = associations->item(index)->text();
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    QStringList lst = text.split(":", Qt::SkipEmptyParts);
#else
    QStringList lst = text.split(":", QString::SkipEmptyParts);
#endif
    if (lst.isEmpty())
        return 0;
    const QString tblName = lst[0].trimmed();
    for (int i = 0; i < (int)tables->count(); i++) {
        Table *t = qobject_cast<Table *>(tables->at(i));
        if (t && (t->name() == tblName || t->objectName() == tblName))
            return t;
    }
    return 0;
}

void AssociationsDialog::selectWorksheet(int comboIdx)
{
    if (!tables || comboIdx < 0 || comboIdx >= boxTable->count())
        return;
    const int curveRow = associations->currentRow();
    if (curveRow < 0 || curveRow >= associations->count() || !associations->item(curveRow))
        return;

    const QString targetName = boxTable->itemText(comboIdx);
    Table *newT = 0;
    for (int i = 0; i < tables->count(); ++i) {
        Table *t = qobject_cast<Table *>(tables->at(i));
        if (t && t->name() == targetName) {
            newT = t;
            break;
        }
    }
    if (!newT || newT->numCols() <= 0 || newT == active_table)
        return;

    const QString curText = associations->item(curveRow)->text();
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    QStringList lst = curText.split(": ", Qt::SkipEmptyParts);
    if (lst.size() < 2)
        return;
    QStringList cols = lst[1].split(",", Qt::SkipEmptyParts);
#else
    QStringList lst = curText.split(": ", QString::SkipEmptyParts);
    if (lst.size() < 2)
        return;
    QStringList cols = lst[1].split(",", QString::SkipEmptyParts);
#endif

    const QStringList newColNames = newT->colNames();
    auto mapColumnToNewTable = [&](const QString &colWithRole) -> QString {
        static const char *kRoles[] = { "(xErr)", "(yErr)", "(X)", "(Y)", "(A)", "(M)" };
        QString role;
        QString base = colWithRole;
        for (const char *r : kRoles) {
            const QString rs = QLatin1String(r);
            if (colWithRole.endsWith(rs)) {
                role = rs;
                base.chop(rs.size());
                break;
            }
        }
        if (newColNames.contains(base))
            return base + role;

        if (role == QLatin1String("(X)")) {
            const int xIdx = newT->firstXCol();
            return newColNames.at(xIdx >= 0 ? xIdx : 0) + role;
        }
        if (role == QLatin1String("(Y)")) {
            for (int c = 0; c < newT->numCols(); ++c) {
                if (newT->colPlotDesignation(c) == SciDAVis::Y)
                    return newColNames.at(c) + role;
            }
            return newColNames.at(qMin(1, newColNames.size() - 1)) + role;
        }
        if (role == QLatin1String("(xErr)")) {
            for (int c = 0; c < newT->numCols(); ++c) {
                if (newT->colPlotDesignation(c) == SciDAVis::xErr)
                    return newColNames.at(c) + role;
            }
        }
        if (role == QLatin1String("(yErr)")) {
            for (int c = 0; c < newT->numCols(); ++c) {
                if (newT->colPlotDesignation(c) == SciDAVis::yErr)
                    return newColNames.at(c) + role;
            }
        }
        return newColNames.last() + role;
    };

    for (int i = 0; i < cols.size(); ++i)
        cols[i] = mapColumnToNewTable(cols[i]);

    const QString newText = newT->name() + ": " + cols.join(",");
    const QString oldAs = plotAssociationsList[curveRow];
    for (int i = 0; i < plotAssociationsList.count(); ++i) {
        QString as = plotAssociationsList[i];
        if (i != curveRow && as.startsWith(oldAs + ",")
            && (as.contains("(xErr)") || as.contains("(yErr)"))) {
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
            QStringList ls = as.split(",", Qt::SkipEmptyParts);
#else
            QStringList ls = as.split(",", QString::SkipEmptyParts);
#endif
            if (ls.size() >= 3) {
                const QString updatedErr = newText + "," + mapColumnToNewTable(ls[2]);
                plotAssociationsList[i] = updatedErr;
                if (associations->item(i))
                    associations->item(i)->setText(updatedErr);
            }
        }
    }

    plotAssociationsList[curveRow] = newText;
    associations->item(curveRow)->setText(newText);
    updateTable(curveRow);
}

void AssociationsDialog::updateTable(int index)
{
    Table *t = findTable(index);
    if (!t)
        return;

    if (boxTable) {
        QSignalBlocker blocker(boxTable);
        const int cIdx = boxTable->findText(t->name());
        if (cIdx >= 0)
            boxTable->setCurrentIndex(cIdx);
    }

    if (active_table != t) {
        active_table = t;
        tableCaptionLabel->setText(t->name());
        table->clearContents();
        table->setRowCount(t->numCols());

        QStringList colNames = t->colNames();
        for (int i = 0; i < table->rowCount(); i++) {
            QTableWidgetItem *cell = new QTableWidgetItem(colNames[i]);
            if (Column *cp = t->column(i))
                cell->setToolTip(cp->formattedAxisTitle());
            cell->setBackground(QBrush(Qt::lightGray));
            cell->setFlags(Qt::ItemIsEnabled);
            table->setItem(i, 0, cell);
        }

        for (int j = 1; j < table->columnCount(); j++) {
            for (int i = 0; i < table->rowCount(); i++) {
                QTableWidgetItem *cell = new QTableWidgetItem();
                cell->setBackground(QBrush(Qt::lightGray));
                table->setItem(i, j, cell);

                QCheckBox *cb = new QCheckBox(table);
                cb->installEventFilter(this);
                connect(cb, &QCheckBox::toggled, this, [this, cb](bool checked) {
                    if (d_updatingCheckboxes)
                        return;
                    int row = -1, col = -1;
                    if (!findCheckboxPosition(cb, &row, &col))
                        return;
                    if (!checked) {
                        QScopedValueRollback<bool> guard(d_updatingCheckboxes, true);
                        cb->setChecked(true);
                        return;
                    }
                    selectCheckboxAt(row, col);
                });
                table->setCellWidget(i, j, cb);
            }
        }
    }
    updateColumnTypes();
}

void AssociationsDialog::updateColumnTypes()
{
    QListWidgetItem *curItem = associations->currentItem();
    if (!curItem)
        return;
    QString text = curItem->text();
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    QStringList lst = text.split(": ", Qt::SkipEmptyParts);
    if (lst.size() < 2)
        return;
    QStringList cols = lst[1].split(",", Qt::SkipEmptyParts);
#else
    QStringList lst = text.split(": ", QString::SkipEmptyParts);
    if (lst.size() < 2)
        return;
    QStringList cols = lst[1].split(",", QString::SkipEmptyParts);
#endif
    if (cols.size() < 2)
        return;

    QString xColName = cols[0].remove("(X)");
    QString yColName = cols[1].remove("(Y)");

    int n = (int)cols.count();
    table->showColumn(3);
    table->showColumn(4);
    if (n == 2) {
        table->horizontalHeaderItem(3)->setText(tr("xErr"));
        table->horizontalHeaderItem(4)->setText(tr("yErr"));
    }

    QScopedValueRollback<bool> guard(d_updatingCheckboxes, true);
    for (int i = 0; i < table->rowCount(); i++) {
        QTableWidgetItem *colItem = table->item(i, 0);
        const QString colName = colItem ? colItem->text() : QString();
        if (auto *it = qobject_cast<QCheckBox *>(table->cellWidget(i, 1))) {
            QSignalBlocker b(it);
            it->setChecked(colName == xColName);
        }
        if (auto *it = qobject_cast<QCheckBox *>(table->cellWidget(i, 2))) {
            QSignalBlocker b(it);
            it->setChecked(colName == yColName);
        }
    }

    bool xerr = false, yerr = false, vectors = false;
    QString errColName, xEndColName, yEndColName;
    QString existingXErrCol, existingYErrCol;
    if (n == 2 && graphGuard) {
        const int rowIdx = associations->currentRow();
        if (rowIdx >= 0 && rowIdx < dataCurvesList.size()) {
            DataCurve *curDc = dynamic_cast<DataCurve *>(graphGuard->curve(dataCurvesList[rowIdx]));
            if (curDc) {
                for (int ci = 0; ci < graphGuard->curves(); ++ci) {
                    auto *er = dynamic_cast<QwtErrorPlotCurve *>(graphGuard->curve(ci));
                    if (!er || er->masterCurve() != curDc)
                        continue;
                    QString shortErr = er->title().text();
                    if (er->table()) {
                        const QString pfx = er->table()->name() + QLatin1Char('_');
                        if (shortErr.startsWith(pfx))
                            shortErr = shortErr.mid(pfx.length());
                    }
                    if (er->direction() == QwtErrorPlotCurve::Horizontal)
                        existingXErrCol = shortErr;
                    else
                        existingYErrCol = shortErr;
                }
            }
        }
    }
    if (n > 2) {
        if (cols[2].contains("(xErr)") || cols[2].contains("(yErr)")) { // if error bars
            table->horizontalHeaderItem(3)->setText(tr("xErr"));
            table->horizontalHeaderItem(4)->setText(tr("yErr"));
        }

        for (int k = 2; k < n; ++k) {
            if (cols[k].contains("(xErr)")) {
                xerr = true;
                QString s = cols[k];
                errColName = s.remove("(xErr)");
                existingXErrCol = errColName;
            } else if (cols[k].contains("(yErr)")) {
                yerr = true;
                QString s = cols[k];
                errColName = s.remove("(yErr)");
                existingYErrCol = errColName;
            }
        }
        if (!xerr && !yerr && cols.count() > 3 && cols[2].contains("(X)") && cols[3].contains("(Y)")) {
            vectors = true;
            xEndColName = cols[2].remove("(X)");
            yEndColName = cols[3].remove("(Y)");
            table->horizontalHeaderItem(3)->setText(tr("xEnd"));
            table->horizontalHeaderItem(4)->setText(tr("yEnd"));
        } else if (!xerr && !yerr && cols.count() > 3 && cols[2].contains("(A)")
                   && cols[3].contains("(M)")) {
            vectors = true;
            xEndColName = cols[2].remove("(A)");
            yEndColName = cols[3].remove("(M)");
            table->horizontalHeaderItem(3)->setText(tr("Angle"));
            table->horizontalHeaderItem(4)->setText(tr("Magn.", "Magnitude, vector length"));
        }
    }

    for (int i = 0; i < table->rowCount(); i++) {
        QTableWidgetItem *colItem = table->item(i, 0);
        const QString colName = colItem ? colItem->text() : QString();
        if (auto *it = qobject_cast<QCheckBox *>(table->cellWidget(i, 3))) {
            QSignalBlocker b(it);
            it->setChecked((!existingXErrCol.isEmpty() && colName == existingXErrCol)
                           || (vectors && colName == xEndColName));
        }
        if (auto *it = qobject_cast<QCheckBox *>(table->cellWidget(i, 4))) {
            QSignalBlocker b(it);
            it->setChecked((!existingYErrCol.isEmpty() && colName == existingYErrCol)
                           || (vectors && colName == yEndColName));
        }
    }
}

void AssociationsDialog::uncheckCol(int col)
{
    for (int i = 0; i < table->rowCount(); i++) {
        if (auto *it = qobject_cast<QCheckBox *>(table->cellWidget(i, col))) {
            QSignalBlocker b(it);
            it->setChecked(false);
        }
    }
}

void AssociationsDialog::setGraph(Graph *g)
{
    graphGuard = g;
    plotAssociationsList.clear();
    dataCurvesList.clear();
    associations->clear();
    if (!graphGuard)
        return;

    for (int i = 0; i < graphGuard->curves(); i++) {
        QwtPlotItem *it = (QwtPlotItem *)graphGuard->plotItem(i);
        if (!it)
            continue;
        if (it->rtti() != QwtPlotItem::Rtti_PlotCurve)
            continue;

        // the copy of a polar curve in an inset is no DataCurve, whatever its type
        DataCurve *dc = dynamic_cast<DataCurve *>(it);
        if (dc && dc->type() != Graph::Function) {
            if (!dc->table())
                continue;
            QString s = dc->plotAssociation();
            QString tableName = dc->table()->name();
            const QString prefix = tableName + QLatin1Char('_');
            QStringList tokens = s.split(QLatin1Char(','));
            for (int t = 0; t < tokens.size(); ++t) {
                const QString trimmed = tokens[t].trimmed();
                if (!tableName.isEmpty() && trimmed.startsWith(prefix))
                    tokens[t] = trimmed.mid(prefix.length());
                else
                    tokens[t] = trimmed;
            }
            plotAssociationsList << tableName + ": " + tokens.join(QLatin1Char(','));
            dataCurvesList << i;
        }
    }
    associations->addItems(plotAssociationsList);
    if (associations->count() > 0 && associations->item(0)) {
        associations->setMaximumHeight(
                (plotAssociationsList.count() + 1)
                * associations->visualItemRect(associations->item(0)).height());
    }
}

void AssociationsDialog::updatePlotAssociation(int row, int col)
{
    int index = associations->currentRow();
    QListWidgetItem *curItem = associations->currentItem();
    QTableWidgetItem *rowItem = table->item(row, 0);
    if (!curItem || !rowItem || index < 0 || index >= plotAssociationsList.count())
        return;
    QString text = curItem->text();
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    QStringList lst = text.split(": ", Qt::SkipEmptyParts);
    if (lst.size() < 2)
        return;
    QStringList cols = lst[1].split(",", Qt::SkipEmptyParts);
#else
    QStringList lst = text.split(": ", QString::SkipEmptyParts);
    if (lst.size() < 2)
        return;
    QStringList cols = lst[1].split(",", QString::SkipEmptyParts);
#endif
    if (cols.size() < 2)
        return;

    const QString oldXyPrefix =
            lst[0] + QStringLiteral(": ") + cols[0] + QLatin1Char(',') + cols[1];
    DataCurve *curDc = (index < dataCurvesList.size() && graphGuard)
            ? dynamic_cast<DataCurve *>(graphGuard->curve(dataCurvesList[index]))
            : nullptr;
    const bool isPlainDataCurve = (curDc != nullptr
                                   && !dynamic_cast<QwtErrorPlotCurve *>(curDc)
                                   && !dynamic_cast<VectorCurve *>(curDc));

    if (col == 1) {
        cols[0] = rowItem->text() + "(X)";
        text = lst[0] + ": " + cols.join(",");
    } else if (col == 2) {
        cols[1] = rowItem->text() + "(Y)";
        text = lst[0] + ": " + cols.join(",");
    } else if (col == 3) {
        if (cols.size() >= 3 && (text.contains("(A)") || text.count("(X)") == 2)) {
            cols[2] = rowItem->text() + (text.contains("(A)") ? "(A)" : "(X)");
            text = lst[0] + ": " + cols.join(",");
        } else if (text.count("(X)") == 1) {
            if (isPlainDataCurve) {
                int xErrSlot = -1;
                for (int k = 2; k < cols.size(); ++k) {
                    if (cols[k].contains("(xErr)")) {
                        xErrSlot = k;
                        break;
                    }
                }
                if (xErrSlot >= 0)
                    cols[xErrSlot] = rowItem->text() + "(xErr)";
                else
                    cols.append(rowItem->text() + "(xErr)");
                text = lst[0] + ": " + cols.join(",");
            } else if (cols.size() >= 3) {
                cols[2] = rowItem->text() + "(xErr)";
                text = lst[0] + ": " + cols.join(",");
                uncheckCol(4);
            }
        }
    } else if (col == 4) {
        if (cols.size() >= 4 && text.contains("(M)")) { // vect XYAM curve
            cols[3] = rowItem->text() + "(M)";
            text = lst[0] + ": " + cols.join(",");
        } else if (!text.contains("(M)") && text.count("(X)") == 1) {
            if (isPlainDataCurve) {
                int yErrSlot = -1;
                for (int k = 2; k < cols.size(); ++k) {
                    if (cols[k].contains("(yErr)")) {
                        yErrSlot = k;
                        break;
                    }
                }
                if (yErrSlot >= 0)
                    cols[yErrSlot] = rowItem->text() + "(yErr)";
                else
                    cols.append(rowItem->text() + "(yErr)");
                text = lst[0] + ": " + cols.join(",");
            } else if (cols.size() >= 3) {
                cols[2] = rowItem->text() + "(yErr)";
                text = lst[0] + ": " + cols.join(",");
                uncheckCol(3);
            }
        } else if (text.count("(Y)") == 2 && cols.size() >= 4) { // vect XYXY curve
            cols[3] = rowItem->text() + "(Y)";
            text = lst[0] + ": " + cols.join(",");
        }
    }

    // Propagate parent X/Y or error-column changes to dependent error-bar rows
    if (isPlainDataCurve && cols.size() >= 2 && graphGuard) {
        if (col == 1 || col == 2) {
            const QString newXyPrefix =
                    lst[0] + QStringLiteral(": ") + cols[0] + QLatin1Char(',') + cols[1];
            for (int i = 0; i < (int)plotAssociationsList.count(); i++) {
                if (i == index || i >= dataCurvesList.size())
                    continue;
                auto *depErr =
                        dynamic_cast<QwtErrorPlotCurve *>(graphGuard->curve(dataCurvesList[i]));
                if (!depErr || depErr->masterCurve() != curDc)
                    continue;
                QString as = plotAssociationsList[i];
                if (as.startsWith(oldXyPrefix + QLatin1Char(','))
                    && (as.contains("(xErr)") || as.contains("(yErr)"))) {
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
                    QStringList ls = as.split(",", Qt::SkipEmptyParts);
#else
                    QStringList ls = as.split(",", QString::SkipEmptyParts);
#endif
                    if (ls.size() >= 3) {
                        as = newXyPrefix + QLatin1Char(',') + ls[2];
                        plotAssociationsList[i] = as;
                        if (associations->item(i))
                            associations->item(i)->setText(as);
                    }
                }
            }
        } else if ((col == 3 || col == 4) && text.count("(X)") == 1 && !text.contains("(A)")
                   && !text.contains("(M)")) {
            const QString errTag =
                    (col == 3) ? QStringLiteral("(xErr)") : QStringLiteral("(yErr)");
            const QString newErrTok = rowItem->text() + errTag;
            for (int i = 0; i < (int)plotAssociationsList.count(); i++) {
                if (i == index || i >= dataCurvesList.size())
                    continue;
                auto *depErr =
                        dynamic_cast<QwtErrorPlotCurve *>(graphGuard->curve(dataCurvesList[i]));
                if (!depErr || depErr->masterCurve() != curDc)
                    continue;
                QString as = plotAssociationsList[i];
                if ((as.startsWith(oldXyPrefix + QLatin1Char(','))
                     || depErr->table() != curDc->table())
                    && as.contains(errTag)) {
                    as = oldXyPrefix + QLatin1Char(',') + newErrTok;
                    plotAssociationsList[i] = as;
                    if (associations->item(i))
                        associations->item(i)->setText(as);
                }
            }
        }
    }

    plotAssociationsList[index] = text;
    curItem->setText(text);
}

bool AssociationsDialog::findCheckboxPosition(QCheckBox *cb, int *outRow, int *outCol) const
{
    if (!cb || !table)
        return false;
    for (int j = 1; j < table->columnCount(); j++) {
        for (int i = 0; i < table->rowCount(); i++) {
            if (qobject_cast<QCheckBox *>(table->cellWidget(i, j)) == cb) {
                if (outRow)
                    *outRow = i;
                if (outCol)
                    *outCol = j;
                return true;
            }
        }
    }
    return false;
}

void AssociationsDialog::selectCheckboxAt(int row, int col)
{
    if (row < 0 || row >= table->rowCount() || col < 1 || col >= table->columnCount())
        return;
    QScopedValueRollback<bool> guard(d_updatingCheckboxes, true);
    uncheckCol(col);
    if (auto *cb = qobject_cast<QCheckBox *>(table->cellWidget(row, col))) {
        QSignalBlocker b(cb);
        cb->setChecked(true);
    }
    updatePlotAssociation(row, col);
}

bool AssociationsDialog::eventFilter(QObject *object, QEvent *e)
{
    QCheckBox *cb = qobject_cast<QCheckBox *>(object);
    if (!cb || !e)
        return QDialog::eventFilter(object, e);

    if (e->type() == QEvent::MouseButtonPress) {
        if (cb->isChecked())
            return true;
        int row = -1, col = -1;
        if (findCheckboxPosition(cb, &row, &col))
            selectCheckboxAt(row, col);
        return true;
    }
    if (e->type() == QEvent::MouseButtonDblClick)
        return true;

    if (e->type() == QEvent::KeyPress || e->type() == QEvent::KeyRelease) {
        auto *ke = static_cast<QKeyEvent *>(e);
        if (ke->key() == Qt::Key_Space || ke->key() == Qt::Key_Select) {
            if (e->type() == QEvent::KeyPress && !ke->isAutoRepeat() && !cb->isChecked()) {
                int row = -1, col = -1;
                if (findCheckboxPosition(cb, &row, &col))
                    selectCheckboxAt(row, col);
            }
            return true;
        }
    }
    return QDialog::eventFilter(object, e);
}

AssociationsDialog::~AssociationsDialog()
{
    delete tables;
}
