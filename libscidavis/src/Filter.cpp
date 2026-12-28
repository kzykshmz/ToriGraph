/***************************************************************************
    File                 : Fit.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2007 by Ion Vasilief
    Email (use @ for *)  : ion_vasilief*yahoo.fr
    Description          : Abstract base class for data analysis operations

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
#include "Filter.h"
#include "core/Project.h"
#include "Legend.h"
#include "ColorButton.h"
#include "Table.h"
#include "FunctionCurve.h"
#include "PlotCurve.h"
#include "QwtHistogram.h"
#include "CurveMathTools.h"
#include "future/core/column/Column.h"
#include "future/table/AsciiTableImportFilter.h"

#include <QApplication>
#include "SafeModalDialog.h"
#include <QMessageBox>
#include <QLocale>
#include <QRegularExpression>

#include <gsl/gsl_sort.h>

#include <algorithm>
using namespace std;

Filter::Filter(ApplicationWindow *parent, Graph *g, QString name) : QObject(parent)
{
    QObject::setObjectName(name);
    init();
    d_graph = g;
}

Filter::Filter(ApplicationWindow *parent, Table *t, QString name) : QObject(parent)
{
    QObject::setObjectName(name);
    init();
    d_table = t;
}

Filter::~Filter() = default;

void Filter::init()
{
    d_curveColor = ColorButton::color(1);
    d_tolerance = 1e-4;
    d_points = 100;
    d_max_iterations = 1000;
    d_curve = nullptr;
    ApplicationWindow *app = qobject_cast<ApplicationWindow *>(parent());
    d_prec = app ? app->fit_output_precision : 13;
    d_init_err = false;
    d_sort_data = false;
    d_min_points = 2;
    d_explanation = objectName();
    d_graph = nullptr;
    d_table = nullptr;
    d_silent = false;
}

bool Filter::isSilentOrNonInteractive() const
{
    if (d_silent || (qApp && qApp->property("torigraph_noninteractive").toBool()))
        return true;
    if (ApplicationWindow::isNonInteractiveContext(parent()))
        return true;
    if (const ApplicationWindow *app = qobject_cast<const ApplicationWindow *>(parent()))
        return app->isNonInteractive();
    return false;
}

double Filter::tableSample(Table *t, int row, int col)
{
    const double missing = std::numeric_limits<double>::quiet_NaN();
    Column *c = t ? t->column(col) : nullptr;
    if (!c || row < 0 || row >= c->rowCount() || c->isInvalid(row) || c->isMasked(row))
        return missing;
    if (c->columnMode() == SciDAVis::ColumnMode::Text) {
        double v = 0.0;
        return AsciiTableImportFilter::parseCellNumber(c->textAt(row).trimmed(), v) ? v : missing;
    }
    return c->valueAt(row);
}

std::vector<double> Filter::tableSignal(Table *t, int col)
{
    const int rows = t ? t->numRows() : 0;
    std::vector<double> y(size_t(std::max(0, rows)), 0.0);
    int prev = -1; // last row with a sample
    for (int r = 0; r < rows; ++r) {
        const double v = tableSample(t, r, col);
        if (!std::isfinite(v))
            continue;
        y[size_t(r)] = v;
        if (prev >= 0) {
            for (int k = prev + 1; k < r; ++k) {
                const double f = double(k - prev) / double(r - prev);
                y[size_t(k)] = (1.0 - f) * y[size_t(prev)] + f * v;
            }
        }
        prev = r;
    }
    return y;
}

void Filter::setInterval(double from, double to)
{
    if (!d_curve || (d_graph && d_graph->curveIndex(d_curve) < 0)) {
        d_curve = nullptr;
        if (!isSilentOrNonInteractive())
            SafeModal::critical((ApplicationWindow *)parent(),
                                tr("ToriGraph") + " - " + tr("Error"),
                                tr("Please assign a curve first!"));
        return;
    }
    setDataCurve(d_graph ? d_graph->curveIndex(d_curve) : -1, from, to);
}

void Filter::setDataCurve(int curve, double start, double end)
{
    if (start > end)
        qSwap(start, end);

    d_init_err = false;
    if (!d_graph) {
        d_init_err = true;
        return;
    }
    d_curve = d_graph->curve(curve);
    if ((nullptr == d_curve)|| (d_curve->rtti() != QwtPlotItem::Rtti_PlotCurve)) {
        d_init_err = true;
        return;
    }
    QList<Graph::AxisType> axType = d_graph->axesType();
    for (const auto &type : axType)
        if (Graph::AxisType::Numeric != type) {
            if (isSilentOrNonInteractive())
                break;
            QPointer<Filter> self(this);
            auto ret = SafeModal::warning((ApplicationWindow *)parent(),
                                          tr("ToriGraph") + " - " + tr("Warning"),
                                          tr("At least one of the axis is not numerical!"),
                                          QMessageBox::Abort | QMessageBox::Ignore);
            if (!self)
                return;
            if (QMessageBox::Abort == ret) {
                d_init_err = true;
                return;
            } else {
                if (!d_graph || !d_curve || d_graph->curveIndex(d_curve) < 0) {
                    d_curve = nullptr;
                    d_init_err = true;
                    return;
                }
                break;
            }
        }

    std::vector<double> temp(d_curve->dataSize());
    for (auto ii=0; d_curve->dataSize() > ii; ++ii )
        temp[ii]=PlotCurve::dataPoint(d_curve, ii).x();

    d_indices = getIndices(temp, start, end, d_sort_data);

    // Mask-aware filtering: skip points whose X or Y cell is masked in the source table.
    // Histogram points are bins, not table rows (masked cells are already left out of the
    // counts), so they are never matched to rows here.
    DataCurve *maskDc = dynamic_cast<QwtHistogram *>(d_curve)
            ? nullptr
            : dynamic_cast<DataCurve *>(d_curve);
    if (DataCurve *dc = maskDc) {
        if (Table *tbl = dc->table()) {
            int xi = tbl->colIndex(dc->xColumnName());
            Column *xCol = (xi >= 0) ? tbl->column(xi) : tbl->column(dc->xColumnName());
            int yi = tbl->colIndex(dc->yColumnName());
            Column *yCol = (yi >= 0) ? tbl->column(yi) : tbl->column(dc->yColumnName());
            if (xCol || yCol) {
                std::vector<size_t> unmasked;
                unmasked.reserve(d_indices.size());
                for (size_t idx : d_indices) {
                    int row = dc->tableRow(int(idx));
                    if (row < 0)
                        row = dc->startRow() + int(idx);
                    if (row >= 0 && ((xCol && xCol->isMasked(row)) || (yCol && yCol->isMasked(row))))
                        continue;
                    unmasked.push_back(idx);
                }
                d_indices.swap(unmasked);
            }
        }
    }

    // Filter out non-finite X/Y values so GSL routines never see NaN/Inf
    {
        std::vector<size_t> finiteIndices;
        finiteIndices.reserve(d_indices.size());
        for (size_t idx : d_indices) {
            const QPointF p = PlotCurve::dataPoint(d_curve, int(idx));
            if (std::isfinite(p.x()) && std::isfinite(p.y()))
                finiteIndices.push_back(idx);
        }
        d_indices.swap(finiteIndices);
    }

    try
    {
        d_x.resize(d_indices.size());
        d_y.resize(d_indices.size());
    }
    catch (const std::bad_alloc &e) {
        if (!isSilentOrNonInteractive()) {
            QPointer<Filter> self(this);
            SafeModal::critical((ApplicationWindow *)parent(),
                                tr("ToriGraph") + " - " + tr("Error"),
                                tr("Could not allocate memory, operation aborted!\n")
                                        + tr("Allocator returned: ") + e.what());
            if (!self)
                return;
        }
        d_init_err = true;
        return;
    }

    for (size_t ii = 0; d_indices.size() > ii; ++ii)
    {
        const QPointF p = PlotCurve::dataPoint(d_curve, static_cast<int>(d_indices[ii]));
        d_x[ii] = p.x();
        d_y[ii] = p.y();
    }

    {
        QPointer<Filter> self(this);
        if (!isDataAcceptable()) {
            if (self)
                d_init_err = true;
            return;
        }
        if (!self)
            return;
    }

    // ensure range is within data range
    if (!d_x.empty()) {
        auto minMax = std::minmax_element(d_x.cbegin(), d_x.cend());
        d_from = *(minMax.first);
        d_to = *(minMax.second);
    }
    else
    {
        d_init_err = true;
        return;
    }
}

bool Filter::isDataAcceptable() const
{

    if (d_x.size() < unsigned(d_min_points)) {
        if (!isSilentOrNonInteractive()) {
            QPointer<const Filter> self(this);
            SafeModal::critical((ApplicationWindow *)parent(),
                                tr("ToriGraph") + " - " + tr("Error"),
                                tr("You need at least %1 points in order to perform this operation!")
                                        .arg(d_min_points));
            if (!self)
                return false;
        }
        return false;
    }
    return true;
}

int Filter::curveIndex(const QString &curveTitle, Graph *const g)
{
    if (curveTitle.isEmpty()) {
        if (!isSilentOrNonInteractive()) {
            QPointer<Filter> self(this);
            SafeModal::critical((ApplicationWindow *)parent(), tr("Filter Error"),
                                tr("Please enter a valid curve name!"));
            if (!self)
                return -1;
        }
        d_init_err = true;
        return -1;
    }

    if (g)
        d_graph = g;

    if (!d_graph) {
        d_init_err = true;
        return -1;
    }

    return d_graph->curveIndex(curveTitle);
}

bool Filter::setDataFromCurve(const QString &curveTitle, Graph *const g)
{
    int index = curveIndex(curveTitle, g);
    if (index < 0) {
        d_init_err = true;
        return false;
    }

    d_graph->range(index, d_from, d_to);
    setDataCurve(index, d_from, d_to);
    return !d_init_err;
}

bool Filter::setDataFromCurve(const QString &curveTitle, const double from, const double to,
                              Graph *const g)
{
    int index = curveIndex(curveTitle, g);
    if (index < 0) {
        d_init_err = true;
        return false;
    }

    setDataCurve(index, from, to);
    return !d_init_err;
}

void Filter::setColor(const QString &colorName)
{
    QColor c = QColor(COLORVALUE(colorName));
    if (colorName == "green")
        c = QColor(Qt::green);
    else if (colorName == "darkYellow")
        c = QColor(Qt::darkYellow);
    if (!ColorButton::isValidColor(c)) {
        if (!isSilentOrNonInteractive()) {
            QPointer<Filter> self(this);
            SafeModal::critical(
                    (ApplicationWindow *)parent(), tr("Color Name Error"),
                    tr("The color name '%1' is not valid, a default color (red) will be used instead!")
                            .arg(colorName));
            if (!self)
                return;
        }
        d_curveColor = ColorButton::color(1);
        return;
    }

    d_curveColor = c;
}

void Filter::showLegend()
{
    if (!d_graph)
        return;
    Legend *mrk = d_graph->newLegend(legendInfo());
    if (mrk)
        CurveMathTools::placeCalloutAutoAvoid(d_graph, mrk, 14, false, true);
    d_graph->replot();
}

bool Filter::run()
{
    if (d_init_err || d_points <= 0 || d_x.size() < unsigned(qMax(1, d_min_points)))
        return false;

    const bool nonInteractive = isSilentOrNonInteractive();
    if (!nonInteractive)
        QApplication::setOverrideCursor(Qt::WaitCursor);

    QPointer<Filter> self(this);
    output(); // data analysis and output
    if (!self) {
        if (!nonInteractive)
            QApplication::restoreOverrideCursor();
        return false;
    }
    if (ApplicationWindow *app = qobject_cast<ApplicationWindow *>(parent()))
        app->updateLog(logInfo());

    if (!nonInteractive)
        QApplication::restoreOverrideCursor();
    if (!self)
        return false;
    return !d_init_err;
}

void Filter::output()
{
    std::vector<double> X(d_points);
    std::vector<double> Y(d_points);

    // do the data analysis
    calculateOutputData(X, Y);
    if (d_init_err)
        return;

    addResultCurve(X, Y);
}


void Filter::attachToSourceAxes(QwtPlotItem *item, const QwtPlotCurve *source) const
{
    if (!source)
        source = d_curve;
    if (!item || !source || !d_graph)
        return;
    // d_curve は別の層の曲線や消えた曲線のこともあるので、この層にあるときだけ合わせる。
    if (d_graph->curveIndex(const_cast<QwtPlotCurve *>(source)) < 0)
        return;
    if (PlotCurve *result = dynamic_cast<PlotCurve *>(item))
        result->followStackTransform(source, resultHasSourceUnits());
    if (item->xAxis() == source->xAxis() && item->yAxis() == source->yAxis())
        return;
    item->setAxis(source->xAxis(), source->yAxis());
    // 挿入した直後は左軸の曲線だったので、左軸の自動の題が消えている。
    d_graph->refreshAutoAxisTitlesFromColumns();
}

QwtPlotCurve *Filter::addResultCurve(const std::vector<double> &x, const std::vector<double> &y)
{
    ApplicationWindow *app = qobject_cast<ApplicationWindow *>(parent());
    const ScopedProjectUndoStep oneStep(app ? app->project() : nullptr);
    if (!app || !d_graph)
        return nullptr;
    const int nPts = qMin(d_points, qMin(int(x.size()), int(y.size())));
    if (nPts <= 0)
        return nullptr;

    // A window name has no white space: the project reader turns it into "_" (with the Japanese
    // UI "3次スプライン (Cubic)補間1" became "3次スプライン_(Cubic)補間1" on reopen), so make the
    // result table's name that way from the start.
    QString baseName = this->objectName().trimmed();
    baseName.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral("_"));
    const QString tableName = app->generateUniqueName(baseName);
    Column *xCol = new Column(tr("1", "filter table x column name"), SciDAVis::ColumnMode::Numeric);
    Column *yCol = new Column(tr("2", "filter table y column name"), SciDAVis::ColumnMode::Numeric);
    xCol->setPlotDesignation(SciDAVis::X);
    yCol->setPlotDesignation(SciDAVis::Y);
    for (int i = 0; i < nPts; i++) {
        xCol->setValueAt(i, x[size_t(i)]);
        yCol->setValueAt(i, y[size_t(i)]);
    }
    const QString srcTitle =
            (d_curve && d_graph->curveIndex(d_curve) >= 0) ? d_curve->title().text() : objectName();
    // first set the values, then add the columns to the table, otherwise, we generate too many undo
    // commands
    Table *t = app->newHiddenTable(tableName,
                                   d_explanation + " " + tr("of") + " " + srcTitle,
                                   QList<Column *>() << xCol << yCol);

    DataCurve *c = new DataCurve(t, tableName + "_" + xCol->name(), tableName + "_" + yCol->name());
    c->setData(x.data(), y.data(), nPts);
    c->setPen(QPen(d_curveColor, 1));
    // 結果の曲線は元の曲線と同じ軸に付ける。右軸の曲線の積分などが左軸に付くと、左軸の範囲が
    // 広がって左の曲線が潰れていた。
    attachToSourceAxes(c);
    d_graph->insertPlotItem(c, Graph::Line);
    d_graph->updatePlot();

    return (QwtPlotCurve *)c;
}
