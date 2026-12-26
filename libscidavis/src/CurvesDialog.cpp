/***************************************************************************
    File                 : CurvesDialog.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Add/remove curves dialog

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
#include "CurvesDialog.h"
#include "AssociationsDialog.h"
#include "Graph.h"
#include "ScaleDraw.h"
#include "I18nJapanese.h"
#include "MultiLayer.h"
#include "Table.h"
#include "Matrix.h"
#include "FunctionCurve.h"
#include "PlotCurve.h"
#include "ApplicationWindow.h"
#include "Folder.h"
#include "IconLoader.h"
#include "SafeModalDialog.h"

#include <QPushButton>
#include <QLabel>
#include <QComboBox>
#include <QCheckBox>
#include <QLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QGroupBox>
#include <QPixmap>
#include <QRegularExpression>
#include <QShortcut>
#include <QKeySequence>
#include <QMenu>
#include <QPointer>
#include <QSignalBlocker>

namespace {

void registerCurvesDialogTranslations()
{
    static bool s_registered = false;
    if (s_registered)
        return;
    s_registered = true;
    auto regCtx = [](const char *en, const char *ja) {
        ToriGraphFullJapaneseTranslator::registerContextTranslation(
                QStringLiteral("CurvesDialog"), QString::fromUtf8(en), QString::fromUtf8(ja));
    };
    regCtx("Add selected column(s) to graph (>>)", "選択した列をグラフに追加 (>>)");
    regCtx("Add selected column(s) to graph", "選択した列をグラフに追加");
    regCtx("Remove selected curve(s) from graph (<<)", "選択した曲線をグラフから削除 (<<)");
    regCtx("Remove selected curve(s) from graph", "選択した曲線をグラフから削除");
    regCtx("Target axis", "追加先軸");
    regCtx("Left Y Axis", "左 Y 軸");
    regCtx("Right Y Axis", "右 Y 軸");
    regCtx("Worksheet:", "ワークシート:");
    regCtx("All worksheets", "すべてのワークシート");
}

QString formatAvailableColumnDisplay(Table *t, int colIdx, const QString &rawColName,
                                     QString *outTooltip = nullptr)
{
    if (!t || colIdx < 0 || colIdx >= t->numCols()) {
        if (outTooltip)
            *outTooltip = rawColName;
        return rawColName;
    }
    const QString shortCol = t->colLabel(colIdx);
    const QString longName = t->colLongName(colIdx).trimmed();
    const QString units = t->colUnits(colIdx).trimmed();
    QString meta;
    if (!longName.isEmpty() && longName != shortCol && !units.isEmpty())
        meta = QStringLiteral(" [%1 (%2)]").arg(longName, units);
    else if (!longName.isEmpty() && longName != shortCol)
        meta = QStringLiteral(" [%1]").arg(longName);
    else if (!units.isEmpty())
        meta = QStringLiteral(" [(%1)]").arg(units);

    const QString display = rawColName + meta;
    if (outTooltip) {
        QStringList tipLines;
        tipLines << rawColName;
        if (!longName.isEmpty())
            tipLines << CurvesDialog::tr("Long Name: %1").arg(longName);
        if (!units.isEmpty())
            tipLines << CurvesDialog::tr("Units: %1").arg(units);
        *outTooltip = tipLines.join(QLatin1Char('\n'));
    }
    return display;
}

} // namespace

CurvesDialog::CurvesDialog(QWidget *parent, Qt::WindowFlags fl) : QDialog(parent, fl)
{
    registerCurvesDialogTranslations();
    setWindowTitle(tr("Add/Remove curves"));
    setSizeGripEnabled(true);
    setFocus();

    QHBoxLayout *hl = new QHBoxLayout();

    hl->addWidget(new QLabel(tr("New curves style")));
    boxStyle = new QComboBox();
    boxStyle->addItem(IconLoader::duotoneIcon("plot-line"), tr("Line"));
    boxStyle->addItem(IconLoader::duotoneIcon("plot-scatter"), tr("Scatter"));
    boxStyle->addItem(IconLoader::duotoneIcon("plot-line-symbol"), tr("Line + Symbol"));
    boxStyle->addItem(IconLoader::duotoneIcon("plot-droplines"), tr("Vertical drop lines"));
    boxStyle->addItem(IconLoader::duotoneIcon("plot-spline"), tr("Spline"));
    boxStyle->addItem(IconLoader::duotoneIcon("plot-steps"), tr("Vertical steps"));
    boxStyle->addItem(IconLoader::duotoneIcon("plot-steps"), tr("Horizontal steps"));
    boxStyle->addItem(IconLoader::duotoneIcon("plot-area"), tr("Area"));
    boxStyle->addItem(IconLoader::duotoneIcon("plot-bars"), tr("Vertical Bars"));
    boxStyle->addItem(IconLoader::duotoneIcon("plot-hbar"), tr("Horizontal Bars"));
    hl->addWidget(boxStyle);

    boxMatrixStyle = new QComboBox();
    boxMatrixStyle->addItem(IconLoader::duotoneIcon("plot-heatmap"), tr("Contour - Color Fill"));
    boxMatrixStyle->addItem(IconLoader::duotoneIcon("plot-contour"), tr("Contour Lines"));
    boxMatrixStyle->addItem(IconLoader::duotoneIcon("plot-heatmap"), tr("Gray Scale Map"));
    boxMatrixStyle->hide();
    hl->addWidget(boxMatrixStyle);
    hl->addSpacing(8);
    hl->addWidget(new QLabel(tr("Target axis")));
    boxTargetAxis = new QComboBox();
    boxTargetAxis->setObjectName(QStringLiteral("CurvesDialogTargetAxisCombo"));
    boxTargetAxis->addItem(tr("Left Y Axis"), int(QwtPlot::yLeft));
    boxTargetAxis->addItem(tr("Right Y Axis"), int(QwtPlot::yRight));
    hl->addWidget(boxTargetAxis);
    hl->addStretch();

    QGridLayout *gl = new QGridLayout();
    gl->addWidget(new QLabel(tr("Available data")), 0, 0);
    gl->addWidget(new QLabel(tr("Graph contents")), 0, 2);

    QVBoxLayout *availCol = new QVBoxLayout();
    availCol->setContentsMargins(0, 0, 0, 0);
    availCol->setSpacing(4);
    QHBoxLayout *wsRow = new QHBoxLayout();
    wsRow->setContentsMargins(0, 0, 0, 0);
    wsRow->addWidget(new QLabel(tr("Worksheet:")));
    boxWorksheet = new QComboBox(this);
    boxWorksheet->setObjectName(QStringLiteral("CurvesDialogWorksheetCombo"));
    boxWorksheet->addItem(tr("All worksheets"), QString());
    wsRow->addWidget(boxWorksheet, 1);
    availCol->addLayout(wsRow);

    boxFilter = new QLineEdit(this);
    boxFilter->setObjectName(QStringLiteral("CurvesDialogFilterEdit"));
    boxFilter->setClearButtonEnabled(true);
    boxFilter->setPlaceholderText(tr("Filter columns..."));
    availCol->addWidget(boxFilter);

    available = new QListWidget();
    available->setSelectionMode(QAbstractItemView::ExtendedSelection);
    availCol->addWidget(available, 1);
    gl->addLayout(availCol, 1, 0);

    QVBoxLayout *vl1 = new QVBoxLayout();
    btnAdd = new QPushButton();
    btnAdd->setIcon(IconLoader::duotoneIcon("curve-add"));
    btnAdd->setIconSize(QSize(18, 18));
    btnAdd->setFixedSize(40, 32);
    btnAdd->setToolTip(tr("Add selected column(s) to graph (>>)"));
    btnAdd->setAccessibleName(tr("Add selected column(s) to graph"));
    vl1->addWidget(btnAdd);

    btnRemove = new QPushButton();
    btnRemove->setIcon(IconLoader::duotoneIcon("curve-remove"));
    btnRemove->setIconSize(QSize(18, 18));
    btnRemove->setFixedSize(40, 32);
    btnRemove->setToolTip(tr("Remove selected curve(s) from graph (<<)"));
    btnRemove->setAccessibleName(tr("Remove selected curve(s) from graph"));
    vl1->addWidget(btnRemove);
    vl1->addStretch();

    gl->addLayout(vl1, 1, 1);
    contents = new QListWidget();
    contents->setSelectionMode(QAbstractItemView::ExtendedSelection);
    gl->addWidget(contents, 1, 2);

    QVBoxLayout *vl2 = new QVBoxLayout();
    btnAssociations = new QPushButton(tr("&Plot Associations..."));
    btnAssociations->setEnabled(false);
    vl2->addWidget(btnAssociations);

    btnRange = new QPushButton(tr("Edit &Range..."));
    btnRange->setEnabled(false);
    vl2->addWidget(btnRange);

    btnEditFunction = new QPushButton(tr("&Edit Function..."));
    btnEditFunction->setEnabled(false);
    vl2->addWidget(btnEditFunction);

    btnMoveUp = new QPushButton(tr("Move Up"));
    btnMoveUp->setEnabled(false);
    vl2->addWidget(btnMoveUp);

    btnMoveDown = new QPushButton(tr("Move Down"));
    btnMoveDown->setEnabled(false);
    vl2->addWidget(btnMoveDown);

    btnOK = new QPushButton(tr("OK"));
    btnOK->setDefault(true);
    vl2->addWidget(btnOK);

    btnCancel = new QPushButton(tr("Close"));
    vl2->addWidget(btnCancel);

    boxShowRange = new QCheckBox(tr("&Show Range"));
    vl2->addWidget(boxShowRange);

    vl2->addStretch();
    gl->addLayout(vl2, 1, 3);

    QVBoxLayout *vl3 = new QVBoxLayout(this);
    vl3->addLayout(hl);
    vl3->addLayout(gl);

    QHBoxLayout *bottomChecks = new QHBoxLayout();
    boxShowAllColumns = new QCheckBox(tr("Show all worksheet columns"));
    boxShowAllColumns->setChecked(false);
    bottomChecks->addWidget(boxShowAllColumns);
    boxShowCurrentFolder = new QCheckBox(tr("Show current &folder only"));
    bottomChecks->addWidget(boxShowCurrentFolder);
    bottomChecks->addStretch();
    vl3->addLayout(bottomChecks);

    init();

    connect(boxShowCurrentFolder, SIGNAL(toggled(bool)), this, SLOT(showCurrentFolder(bool)));
    connect(boxShowAllColumns, SIGNAL(toggled(bool)), this, SLOT(refreshAvailableColumns()));
    connect(boxShowRange, SIGNAL(toggled(bool)), this, SLOT(showCurveRange(bool)));
    connect(btnRange, SIGNAL(clicked()), this, SLOT(showCurveRangeDialog()));
    connect(btnAssociations, SIGNAL(clicked()), this, SLOT(showPlotAssociations()));
    connect(btnEditFunction, SIGNAL(clicked()), this, SLOT(showFunctionDialog()));
    connect(btnMoveUp, SIGNAL(clicked()), this, SLOT(moveCurveUp()));
    connect(btnMoveDown, SIGNAL(clicked()), this, SLOT(moveCurveDown()));
    connect(btnAdd, SIGNAL(clicked()), this, SLOT(addCurves()));
    connect(btnRemove, SIGNAL(clicked()), this, SLOT(removeCurves()));
    connect(btnOK, SIGNAL(clicked()), this, SLOT(accept()));
    connect(btnCancel, SIGNAL(clicked()), this, SLOT(reject()));
    connect(contents, SIGNAL(currentRowChanged(int)), this, SLOT(showCurveBtn(int)));
    connect(contents, SIGNAL(itemSelectionChanged()), this, SLOT(enableRemoveBtn()));
    connect(available, SIGNAL(itemSelectionChanged()), this, SLOT(enableAddBtn()));
    connect(available, &QListWidget::itemDoubleClicked, this,
            [this](QListWidgetItem *) { addCurves(); });
    connect(boxFilter, &QLineEdit::textChanged, this,
            [this](const QString &) { applyAvailableFilter(); });
    connect(boxWorksheet, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { applyAvailableFilter(); });

    QShortcut *shortcut = new QShortcut(QKeySequence(Qt::Key_Delete), this);
    connect(shortcut, SIGNAL(activated()), this, SLOT(removeCurves()));
    shortcut = new QShortcut(QKeySequence("-"), this);
    connect(shortcut, SIGNAL(activated()), this, SLOT(removeCurves()));
    shortcut = new QShortcut(QKeySequence("+"), this);
    connect(shortcut, SIGNAL(activated()), this, SLOT(addCurves()));
}

void CurvesDialog::showCurveBtn(int)
{
    if (!d_graphGuard) {
        btnEditFunction->setEnabled(false);
        btnAssociations->setEnabled(false);
        btnRange->setEnabled(false);
        btnMoveUp->setEnabled(false);
        btnMoveDown->setEnabled(false);
        return;
    }

    const int row = contents->currentRow();
    btnMoveUp->setEnabled(row > 0);
    btnMoveDown->setEnabled(row >= 0 && row < contents->count() - 1);

    QwtPlotItem *it = d_graphGuard->plotItem(row);
    if (!it) {
        btnEditFunction->setEnabled(false);
        btnAssociations->setEnabled(false);
        btnRange->setEnabled(false);
        return;
    }

    bool function = false;
    bool associations = false;
    bool range = false;

    if (it->rtti() != QwtPlotItem::Rtti_PlotSpectrogram) {
        PlotCurve *c = (PlotCurve *)it;
        if (c->type() == Graph::Function)
            function = true;
        else {
            associations = true;
            if (c->type() != Graph::ErrorBars)
                range = true;
        }
    }

    btnEditFunction->setEnabled(function);
    btnAssociations->setEnabled(associations);
    btnRange->setEnabled(range);
}

ApplicationWindow *CurvesDialog::appWindow() const
{
    if (auto *app = qobject_cast<ApplicationWindow *>(this->parent()))
        return app;
    return qobject_cast<ApplicationWindow *>(this->window());
}

void CurvesDialog::applyAvailableFilter()
{
    if (!available)
        return;
    const QString needle = boxFilter ? boxFilter->text().trimmed() : QString();
    const QString selectedWs = boxWorksheet ? boxWorksheet->currentData().toString() : QString();
    static const QRegularExpression kWsRx(QStringLiteral("\\s+"));
    const QStringList tokens =
            needle.isEmpty() ? QStringList() : needle.split(kWsRx, Qt::SkipEmptyParts);
    for (int i = 0; i < available->count(); ++i) {
        QListWidgetItem *item = available->item(i);
        if (!item)
            continue;
        bool visible = true;
        if (!selectedWs.isEmpty()) {
            const QString itemWs = item->data(Qt::UserRole + 1).toString();
            if (itemWs != selectedWs)
                visible = false;
        }
        if (visible && !tokens.isEmpty()) {
            const QString haystack = item->text() + QLatin1Char('\n')
                    + item->data(Qt::UserRole).toString() + QLatin1Char('\n')
                    + item->toolTip();
            for (const QString &tok : tokens) {
                if (!haystack.contains(tok, Qt::CaseInsensitive)) {
                    visible = false;
                    break;
                }
            }
        }
        item->setHidden(!visible);
        if (!visible && item->isSelected())
            item->setSelected(false);
    }
    enableAddBtn();
}

void CurvesDialog::showCurveRangeDialog()
{
    if (!d_graphGuard)
        return;
    int curve = contents->currentRow();
    if (curve < 0)
        curve = 0;

    ApplicationWindow *app = appWindow();
    if (app) {
        QPointer<CurvesDialog> self(this);
        app->showCurveRangeDialog(d_graphGuard.data(), curve);
        if (!self)
            return;
        if (d_graphGuard)
            updateCurveRange();
    }
}

void CurvesDialog::showPlotAssociations()
{
    if (!d_graphGuard)
        return;
    int curve = contents->currentRow();
    if (curve < 0)
        curve = 0;

    ApplicationWindow *app = appWindow();
    if (app) {
        QPointer<CurvesDialog> self(this);
        SafeWidgetGuard<AssociationsDialog> ad{ QPointer<AssociationsDialog>(
                new AssociationsDialog(app, Qt::WindowStaysOnTopHint)) };
        if (!ad.ptr)
            return;
        if (MultiLayer *ml = d_graphGuard->multiLayerParent())
            ad.ptr->setProperty("targetMultiLayerPtr",
                                QVariant::fromValue(static_cast<QObject *>(ml)));
        ad.ptr->setGraph(d_graphGuard.data());
        ad.ptr->initTablesList(app->tableList(), curve);
        ad.ptr->exec();
        if (!self)
            return;
        if (d_graphGuard) {
            setGraph(d_graphGuard.data());
            updateCurveRange();
            if (contents->count() > 0)
                contents->setCurrentRow(qBound(0, curve, contents->count() - 1));
            showCurveBtn(contents->currentRow());
        }
    }
}

void CurvesDialog::showFunctionDialog()
{
    if (!d_graphGuard)
        return;
    ApplicationWindow *app = appWindow();
    int currentRow = contents->currentRow();
    Graph *g = d_graphGuard.data();
    accept();

    if (app && g)
        app->showFunctionDialog(g, currentRow);
}

QSize CurvesDialog::sizeHint() const
{
    return QSize(700, 400);
}

void CurvesDialog::contextMenuEvent(QContextMenuEvent *e)
{
    e->accept();
    QPointer<CurvesDialog> self(this);
    QPointer<QListWidget> availGuard(available);
    QPointer<QListWidget> contentsGuard(contents);
    if (availGuard) {
        QPoint pos = availGuard->viewport()->mapFromGlobal(QCursor::pos());
        QRect rect = availGuard->visualItemRect(availGuard->currentItem());
        if (rect.contains(pos)) {
            SafeWidgetGuard<QMenu> contextMenu{ QPointer<QMenu>(new QMenu(this)) };
            if (!contextMenu.ptr)
                return;
            QList<QListWidgetItem *> lst = availGuard->selectedItems();
            if (lst.size() > 1)
                contextMenu.ptr->addAction(tr("&Plot Selection"), this, SLOT(addCurves()));
            else if (lst.size() == 1)
                contextMenu.ptr->addAction(tr("&Plot"), this, SLOT(addCurves()));
            contextMenu.ptr->exec(QCursor::pos());
            if (!self)
                return;
        }
    }

    if (contentsGuard) {
        QPoint pos = contentsGuard->viewport()->mapFromGlobal(QCursor::pos());
        QRect rect = contentsGuard->visualItemRect(contentsGuard->currentItem());
        if (rect.contains(pos)) {
            SafeWidgetGuard<QMenu> contextMenu{ QPointer<QMenu>(new QMenu(this)) };
            if (!contextMenu.ptr)
                return;
            QList<QListWidgetItem *> lst = contentsGuard->selectedItems();
            if (lst.size() > 1)
                contextMenu.ptr->addAction(tr("&Delete Selection"), this, SLOT(removeCurves()));
            else if (lst.size() == 1)
                contextMenu.ptr->addAction(tr("&Delete Curve"), this, SLOT(removeCurves()));
            contextMenu.ptr->exec(QCursor::pos());
            if (!self)
                return;
        }
    }
}

void CurvesDialog::init()
{
    ApplicationWindow *app = appWindow();
    if (app) {
        bool currentFolderOnly = app->d_show_current_folder;
        QSignalBlocker blocker(boxShowCurrentFolder);
        boxShowCurrentFolder->setChecked(currentFolderOnly);
        showCurrentFolder(currentFolderOnly);

        int style = app->defaultCurveStyle;
        if (style == Graph::Line)
            boxStyle->setCurrentIndex(0);
        else if (style == Graph::Scatter)
            boxStyle->setCurrentIndex(1);
        else if (style == Graph::LineSymbols)
            boxStyle->setCurrentIndex(2);
        else if (style == Graph::VerticalDropLines)
            boxStyle->setCurrentIndex(3);
        else if (style == Graph::Spline)
            boxStyle->setCurrentIndex(4);
        else if (style == Graph::VerticalSteps)
            boxStyle->setCurrentIndex(5);
        else if (style == Graph::HorizontalSteps)
            boxStyle->setCurrentIndex(6);
        else if (style == Graph::Area)
            boxStyle->setCurrentIndex(7);
        else if (style == Graph::VerticalBars)
            boxStyle->setCurrentIndex(8);
        else if (style == Graph::HorizontalBars)
            boxStyle->setCurrentIndex(9);
    }

    if (!available->count())
        btnAdd->setDisabled(true);
}

void CurvesDialog::setGraph(Graph *graph)
{
    d_graphGuard = graph;
    contents->clear();
    if (d_graphGuard)
        contents->addItems(d_graphGuard->plotItemsList());
    enableRemoveBtn();
    enableAddBtn();
    showCurveBtn(contents->currentRow());
}

void CurvesDialog::addCurves()
{
    if (!d_graphGuard)
        return;

    MultiLayer *ml = d_graphGuard->multiLayerParent();
    const QString beforeSnap = ml ? ml->captureUndoSnapshot() : QString();

    ApplicationWindow *app = appWindow();
    const bool useRightY =
            (boxTargetAxis && boxTargetAxis->currentData().toInt() == QwtPlot::yRight);
    if (useRightY && d_graphGuard && d_graphGuard->refuseCurveOnColorBarAxis(QwtPlot::yRight))
        return;

    QStringList emptyColumns;
    QStringList missingXColumns;
    QStringList selfXColumns;
    bool addedAny = false;
    QList<QListWidgetItem *> lst = available->selectedItems();

    // If X and Y columns from the same worksheet are selected together, pair the Y
    // columns against the selected X column instead of failing on the X column itself.
    QHash<Table *, QString> selectedXByTable;
    QHash<Table *, int> selectedNonXCountByTable;
    if (app) {
        for (QListWidgetItem *item : lst) {
            if (!item || item->isHidden())
                continue;
            const QString userCol = item->data(Qt::UserRole).toString();
            const QString colFull = userCol.isEmpty() ? item->text() : userCol;
            Table *t = app->table(colFull);
            if (!t)
                continue;
            const QString prefix = t->name() + QLatin1Char('_');
            const QString shortCol =
                    colFull.startsWith(prefix) ? colFull.mid(prefix.length()) : colFull;
            int ci = t->colIndex(shortCol);
            if (ci < 0)
                ci = t->colIndex(colFull);
            if (ci < 0)
                continue;
            if (t->colPlotDesignation(ci) == SciDAVis::X) {
                if (!selectedXByTable.contains(t))
                    selectedXByTable.insert(t, t->colName(ci));
            } else {
                selectedNonXCountByTable[t] += 1;
            }
        }
    }

    for (int i = 0; i < lst.size(); ++i) {
        if (!lst.at(i) || lst.at(i)->isHidden())
            continue;
        const QString userCol = lst.at(i)->data(Qt::UserRole).toString();
        const QString text = userCol.isEmpty() ? lst.at(i)->text() : userCol;

        QString overrideX;
        if (app) {
            if (Table *t = app->table(text)) {
                const QString prefix = t->name() + QLatin1Char('_');
                const QString shortCol =
                        text.startsWith(prefix) ? text.mid(prefix.length()) : text;
                int ci = t->colIndex(shortCol);
                if (ci < 0)
                    ci = t->colIndex(text);
                if (ci >= 0 && t->colPlotDesignation(ci) == SciDAVis::X
                    && selectedNonXCountByTable.value(t, 0) > 0) {
                    continue;
                }
                overrideX = selectedXByTable.value(t);
            }
        }

        bool alreadyPlotted = !contents->findItems(text, Qt::MatchExactly).isEmpty();
        if (!alreadyPlotted && boxShowRange && boxShowRange->isChecked()) {
            const QString rangePrefix = text + QStringLiteral("[");
            for (int row = 0; row < contents->count(); ++row) {
                if (contents->item(row) && contents->item(row)->text().startsWith(rangePrefix)) {
                    alreadyPlotted = true;
                    break;
                }
            }
        }
        if (!alreadyPlotted) {
            bool missingX = false;
            bool selfX = false;
            if (!addCurve(text, overrideX, useRightY, &missingX, &selfX)) {
                if (missingX)
                    missingXColumns << text;
                else if (selfX)
                    selfXColumns << text;
                else
                    emptyColumns << text;
            } else {
                addedAny = true;
            }
        }
    }
    if (addedAny && useRightY && d_graphGuard && d_graphGuard->plotWidget()) {
        d_graphGuard->enableAxis(QwtPlot::yRight, true);
        QStringList tickLbls = d_graphGuard->enabledTickLabels();
        if (tickLbls.size() > QwtPlot::yRight) {
            tickLbls[QwtPlot::yRight] = QStringLiteral("1");
            d_graphGuard->setEnabledTickLabels(tickLbls);
        }
        d_graphGuard->setAxisTicksLength(QwtPlot::yRight, ScaleDraw::In, ScaleDraw::In,
                                         d_graphGuard->minorTickLength(),
                                         d_graphGuard->majorTickLength());
        int rightCount = 0;
        int rightIdx = -1;
        for (int ci = 0; ci < d_graphGuard->curves(); ++ci) {
            if (d_graphGuard->curveType(ci) == Graph::ErrorBars)
                continue;
            if (const QwtPlotCurve *cv = d_graphGuard->curve(ci)) {
                if (cv->yAxis() == QwtPlot::yRight) {
                    ++rightCount;
                    rightIdx = ci;
                }
            }
        }
        d_graphGuard->trackRightAxisCurveColor();
        if (rightCount == 1 && rightIdx >= 0)
            d_graphGuard->syncAxisColorToCurve(QwtPlot::yRight, rightIdx);
    }
    if (d_graphGuard)
        d_graphGuard->updatePlot();
    if (addedAny && ml)
        ml->pushUndoSnapshot(tr("Add Curves"), beforeSnap);
    QPointer<CurvesDialog> self(this);
    Graph::showPlotErrorMessage(this, emptyColumns);
    if (!self)
        return;
    if (!missingXColumns.isEmpty() && !ApplicationWindow::isNonInteractiveContext(self.data())) {
        SafeModal::warning(
                self.data(), tr("Error"),
                tr("Please set a default X column for this table, first!")
                        + QStringLiteral("<p>")
                        + tr("Right-click the header of the column to use as X and choose "
                             "\"Set Column(s) As\" > \"X\", then plot again."));
    } else if (!selfXColumns.isEmpty() && !ApplicationWindow::isNonInteractiveContext(self.data())) {
        SafeModal::warning(
                self.data(), tr("Error"),
                tr("Please select a Y column to plot!")
                        + QStringLiteral("<p>")
                        + tr("Click the header of the Y column(s) to plot (Ctrl+click for "
                             "several). A column becomes Y via right-click > \"Set Column(s) "
                             "As\" > \"Y\"."));
    }
    if (!self)
        return;

    showCurveRange(boxShowRange->isChecked());
    showCurveBtn(contents->currentRow());
}

bool CurvesDialog::addCurve(const QString &name, const QString &overrideXColName, bool useRightY,
                            bool *outMissingX, bool *outSelfX)
{
    if (outMissingX)
        *outMissingX = false;
    if (outSelfX)
        *outSelfX = false;
    if (!d_graphGuard)
        return false;

    ApplicationWindow *app = appWindow();
    if (!app)
        return false;

    QStringList matrices = app->matrixNames();
    if (matrices.contains(name)) {
        Matrix *m = app->matrix(name);
        if (!m)
            return false;

        switch (boxMatrixStyle->currentIndex()) {
        case 0:
            d_graphGuard->plotSpectrogram(m, Graph::ColorMap);
            break;
        case 1:
            d_graphGuard->plotSpectrogram(m, Graph::ContourMap);
            break;
        case 2:
            d_graphGuard->plotSpectrogram(m, Graph::GrayMap);
            break;
        }

        contents->addItem(name);
        return true;
    }

    int style = curveStyle();
    Table *t = app->table(name);
    if (!t || t->numCols() <= 0)
        return false;

    const QString prefix = t->name() + "_";
    const QString shortColName = name.startsWith(prefix) ? name.mid(prefix.length()) : name;
    int ycol = t->colIndex(shortColName);
    if (ycol < 0)
        ycol = t->colIndex(name);
    if (ycol < 0 || ycol >= t->numCols())
        return false;

    QString xFullCol;
    if (!overrideXColName.isEmpty()) {
        xFullCol = overrideXColName;
    } else {
        if (t->noXColumn()) {
            if (outMissingX)
                *outMissingX = true;
            return false;
        }
        int xcol = t->colX(ycol);
        if (xcol < 0 || xcol >= t->numCols()) {
            if (outSelfX)
                *outSelfX = true;
            return false;
        }
        xFullCol = t->colName(xcol);
    }

    if (d_graphGuard->insertCurve(t, xFullCol, t->colName(ycol), style)) {
        if (useRightY) {
            if (QwtPlotCurve *cv = d_graphGuard->curve(d_graphGuard->curves() - 1))
                cv->setAxis(cv->xAxis(), QwtPlot::yRight);
        }
        CurveLayout cl = Graph::initCurveLayout();
        int color, symbol;
        d_graphGuard->guessUniqueCurveLayout(color, symbol);

        cl.lCol = color;
        cl.symCol = color;
        cl.fillCol = color;
        cl.lWidth = app->defaultCurveLineWidth;
        cl.sSize = app->defaultSymbolSize;
        cl.sType = symbol;

        if (style == Graph::Line)
            cl.sType = 0;
        else if (style == Graph::VerticalBars || style == Graph::HorizontalBars) {
            cl.filledArea = 1;
            cl.lCol = 0;
            cl.aCol = color;
            cl.sType = 0;
        } else if (style == Graph::Area) {
            cl.filledArea = 1;
            cl.aCol = color;
            cl.sType = 0;
        } else if (style == Graph::VerticalDropLines)
            cl.connectType = 2;
        else if (style == Graph::VerticalSteps || style == Graph::HorizontalSteps) {
            cl.connectType = 3;
            cl.sType = 0;
        } else if (style == Graph::Spline)
            cl.connectType = 5;

        d_graphGuard->updateCurveLayout(d_graphGuard->curves() - 1, &cl);

        contents->addItem(name);
        return true;
    }
    return false;
}

void CurvesDialog::removeCurves()
{
    if (!d_graphGuard)
        return;

    QList<QListWidgetItem *> lst = contents->selectedItems();
    if (lst.isEmpty())
        return;

    MultiLayer *ml = d_graphGuard->multiLayerParent();
    const QString beforeSnap = ml ? ml->captureUndoSnapshot() : QString();
    ApplicationWindow *app = qobject_cast<ApplicationWindow *>(parentWidget());
    if (!app)
        app = qobject_cast<ApplicationWindow *>(window());
    if (app && ml)
        app->invalidateModelessGraphDialogs(ml, this);

    for (int i = 0; i < lst.size(); ++i) {
        QListWidgetItem *it = lst.at(i);
        QString s = it->text();
        if (boxShowRange->isChecked()) {
            QStringList rangeParts = s.split("[");
            s = rangeParts[0];
        }
        d_graphGuard->removeCurve(s);
    }

    showCurveRange(boxShowRange->isChecked());
    d_graphGuard->updatePlot();
    if (ml)
        ml->pushUndoSnapshot(tr("Remove Curves"), beforeSnap);
    showCurveBtn(contents->currentRow());
}

void CurvesDialog::moveCurveUp()
{
    moveSelectedCurveBy(-1);
}

void CurvesDialog::moveCurveDown()
{
    moveSelectedCurveBy(1);
}

void CurvesDialog::moveSelectedCurveBy(int delta)
{
    if (delta == 0 || !d_graphGuard)
        return;

    const int nCurves = d_graphGuard->curves();
    const int fromIdx = contents->currentRow();
    if (fromIdx < 0 || fromIdx >= nCurves)
        return;

    int toIdx = fromIdx + delta;
    if (d_graphGuard->curveType(fromIdx) != Graph::ErrorBars) {
        if (delta < 0) {
            toIdx = fromIdx - 1;
            while (toIdx > 0 && d_graphGuard->curveType(toIdx) == Graph::ErrorBars)
                --toIdx;
        } else {
            toIdx = fromIdx + 1;
            while (toIdx < nCurves && d_graphGuard->curveType(toIdx) == Graph::ErrorBars)
                ++toIdx;
            while (toIdx + 1 < nCurves && d_graphGuard->curveType(toIdx + 1) == Graph::ErrorBars)
                ++toIdx;
        }
    }
    if (toIdx < 0 || toIdx >= nCurves || toIdx == fromIdx)
        return;

    QwtPlotItem *movedItem = d_graphGuard->plotItem(fromIdx);
    MultiLayer *ml = d_graphGuard->multiLayerParent();
    const QString beforeSnap = ml ? ml->captureUndoSnapshot() : QString();
    if (!d_graphGuard->moveCurve(fromIdx, toIdx))
        return;

    d_graphGuard->updatePlot();
    showCurveRange(boxShowRange->isChecked());
    int newRow = movedItem ? d_graphGuard->plotItemIndex(movedItem) : toIdx;
    if (newRow < 0 || newRow >= contents->count())
        newRow = qBound(0, toIdx, qMax(0, contents->count() - 1));
    contents->setCurrentRow(newRow);
    if (ml && !beforeSnap.isEmpty())
        ml->pushUndoSnapshot(tr("Reorder Curve"), beforeSnap);
    showCurveBtn(newRow);
}

void CurvesDialog::enableAddBtn()
{
    bool hasVisibleSelection = false;
    const QList<QListWidgetItem *> sel = available->selectedItems();
    for (QListWidgetItem *item : sel) {
        if (item && !item->isHidden()) {
            hasVisibleSelection = true;
            break;
        }
    }
    btnAdd->setEnabled(available->count() > 0 && hasVisibleSelection);
}

void CurvesDialog::enableRemoveBtn()
{
    btnRemove->setEnabled(contents->count() > 0 && !contents->selectedItems().isEmpty());
    showCurveBtn(contents->currentRow());
}

int CurvesDialog::curveStyle()
{
    int style = 0;
    switch (boxStyle->currentIndex()) {
    case 0:
        style = Graph::Line;
        break;
    case 1:
        style = Graph::Scatter;
        break;
    case 2:
        style = Graph::LineSymbols;
        break;
    case 3:
        style = Graph::VerticalDropLines;
        break;
    case 4:
        style = Graph::Spline;
        break;
    case 5:
        style = Graph::VerticalSteps;
        break;
    case 6:
        style = Graph::HorizontalSteps;
        break;
    case 7:
        style = Graph::Area;
        break;
    case 8:
        style = Graph::VerticalBars;
        break;
    case 9:
        style = Graph::HorizontalBars;
        break;
    }
    return style;
}

void CurvesDialog::showCurveRange(bool on)
{
    if (!d_graphGuard)
        return;

    int row = contents->currentRow();
    contents->clear();
    if (on) {
        QStringList lst = QStringList();
        for (int i = 0; i < d_graphGuard->curves(); i++) {
            QwtPlotItem *it = d_graphGuard->plotItem(i);
            if (!it)
                continue;

            if (it->rtti() == QwtPlotItem::Rtti_PlotCurve
                && ((PlotCurve *)it)->type() != Graph::Function) {
                DataCurve *c = (DataCurve *)it;
                lst << c->title().text() + "[" + QString::number(c->startRow() + 1) + ":"
                                + QString::number(c->endRow() + 1) + "]";
            } else
                lst << it->title().text();
        }
        contents->addItems(lst);
    } else
        contents->addItems(d_graphGuard->plotItemsList());

    contents->setCurrentRow(row);
    enableRemoveBtn();
}

void CurvesDialog::updateCurveRange()
{
    showCurveRange(boxShowRange->isChecked());
}

void CurvesDialog::refreshAvailableColumns()
{
    showCurrentFolder(boxShowCurrentFolder ? boxShowCurrentFolder->isChecked() : false);
}

void CurvesDialog::showCurrentFolder(bool currentFolder)
{
    ApplicationWindow *app = appWindow();
    if (!app)
        return;

    app->d_show_current_folder = currentFolder;
    available->clear();

    const bool showAll = boxShowAllColumns ? boxShowAllColumns->isChecked() : false;
    QStringList seenTables;

    auto appendFormattedColItem = [this, &seenTables](Table *t, int colIdx,
                                                       const QString &rawColName) {
        QString tip;
        const QString disp = formatAvailableColumnDisplay(t, colIdx, rawColName, &tip);
        auto *item = new QListWidgetItem(disp, available);
        item->setData(Qt::UserRole, rawColName);
        if (t) {
            item->setData(Qt::UserRole + 1, t->name());
            if (!seenTables.contains(t->name()))
                seenTables.append(t->name());
        }
        item->setToolTip(tip);
    };

    auto isHiddenOrBackingTable = [app](Table *t) -> bool {
        if (!t)
            return true;
        if (t->status() == MyWidget::Hidden || app->hiddenWindows.contains(t))
            return true;
        if (t->name().startsWith(QLatin1String("RpcFitCurve")))
            return true;
        return false;
    };

    if (currentFolder) {
        Folder *f = app->currentFolder();
        if (f) {
            foreach (QWidget *w, f->windowsList()) {
                if (!w->inherits("Table"))
                    continue;

                Table *t = (Table *)w;
                if (isHiddenOrBackingTable(t))
                    continue;
                for (int i = 0; i < t->numCols(); i++) {
                    if (showAll || t->colPlotDesignation(i) == SciDAVis::Y) {
                        const QString rawColName =
                                QString(t->name()) + QStringLiteral("_") + t->colLabel(i);
                        appendFormattedColItem(t, i, rawColName);
                    }
                }
            }
        }
    } else {
        const QStringList rawColumns =
                showAll ? app->columnsList() : app->columnsList(SciDAVis::Y);
        for (const QString &rawColName : rawColumns) {
            Table *t = app->table(rawColName);
            if (isHiddenOrBackingTable(t))
                continue;
            int colIdx = -1;
            if (t) {
                const QString prefix = QString(t->name()) + QStringLiteral("_");
                const QString shortCol =
                        rawColName.startsWith(prefix) ? rawColName.mid(prefix.length()) : rawColName;
                colIdx = t->colIndex(shortCol);
                if (colIdx < 0)
                    colIdx = t->colIndex(rawColName);
            }
            appendFormattedColItem(t, colIdx, rawColName);
        }
    }

    QStringList matrices = app->matrixNames();
    if (!matrices.isEmpty()) {
        boxMatrixStyle->show();
        for (const QString &matName : matrices) {
            auto *item = new QListWidgetItem(matName, available);
            item->setData(Qt::UserRole, matName);
            item->setToolTip(matName);
        }
    }
    if (boxWorksheet) {
        const QString prevWs = boxWorksheet->currentData().toString();
        QSignalBlocker b(boxWorksheet);
        boxWorksheet->clear();
        boxWorksheet->addItem(tr("All worksheets"), QString());
        for (const QString &wsName : seenTables)
            boxWorksheet->addItem(wsName, wsName);
        const int idx = prevWs.isEmpty() ? 0 : boxWorksheet->findData(prevWs);
        boxWorksheet->setCurrentIndex(idx >= 0 ? idx : 0);
    }
    applyAvailableFilter();
}

void CurvesDialog::done(int result)
{
    ApplicationWindow *app = appWindow();
    if (app)
        app->d_add_curves_dialog_size = this->size();

    QDialog::done(result);
    if (testAttribute(Qt::WA_DeleteOnClose))
        deleteLater();
}

void CurvesDialog::closeEvent(QCloseEvent *e)
{
    ApplicationWindow *app = appWindow();
    if (app)
        app->d_add_curves_dialog_size = this->size();

    QDialog::closeEvent(e);
}
