/***************************************************************************
        File                 : ApplicationWindow_Plots.cpp
        Project              : SciDAVis
        Description          : SciDAVis's main window (2D/3D plots, curves, layers, graph dialogs, interactions & column MIME drop)
    --------------------------------------------------------------------
    Copyright            : (C) 2006-2009 Knut Franke (knut.franke*gmx.de)
    Copyright            : (C) 2006-2009 Tilman Benkert (thzs*gmx.net)
    Copyright            : (C) 2004-2007 by Ion Vasilief (ion_vasilief*yahoo.fr)
                           (replace * with @ in the email address)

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

#include "globals.h"
#include "ApplicationWindow.h"
#include "CurvesDialog.h"
#include "PlotDialog.h"
#include "AxesDialog.h"
#include "LineDialog.h"
#include "TextDialog.h"
#include "ExportDialog.h"
#include "ErrDialog.h"
#include "Legend.h"
#include "ArrowMarker.h"
#include "ImageMarker.h"
#include "Graph.h"
#include "Plot.h"
#include "Grid.h"
#include "PlotWizard.h"
#include "PolynomFitDialog.h"
#include "ExpDecayDialog.h"
#include "FunctionDialog.h"
#include "FitDialog.h"
#include "SurfaceDialog.h"
#include "Graph3D.h"
#include "Plot3DDialog.h"
#include "ImageDialog.h"
#include "MultiLayer.h"
#include "LayerDialog.h"
#include "DataSetDialog.h"
#include "IntDialog.h"
#include "ConfigDialog.h"
#ifdef ORIGIN_IMPORT
#include "importOPJ.h"
#include "ImportOPJU.h"
#endif
#include "AssociationsDialog.h"
#include "UxNavigation.h"
#include "RenameWindowDialog.h"
#include "QwtErrorPlotCurve.h"
#include "InterpolationDialog.h"
#include "ImportASCIIDialog.h"
#include "XlsxImport.h"
#include "PptxExport.h"
#include "Workbook.h"
#include "ImageExportDialog.h"
#include "SmoothCurveDialog.h"
#include "FilterDialog.h"
#include "FFTDialog.h"
#include "Note.h"
#include "Folder.h"
#include "FindDialog.h"
#include "ScaleDraw.h"
#include "ScalePicker.h"
#include "ScriptingLangDialog.h"
#include "TableStatistics.h"
#include "Fit.h"
#include "MultiPeakFit.h"
#include "PolynomialFit.h"
#include "NonLinearFit.h"
#include "SigmoidalFit.h"
#include "FunctionCurve.h"
#include "PlotCurve.h"
#include "QwtPieCurve.h"
#include "Spectrogram.h"
#include "Differentiation.h"
#include "SmoothFilter.h"
#include "FFTFilter.h"
#include "Convolution.h"
#include "Correlation.h"
#include "CurveRangeDialog.h"
#include "ColorButton.h"
#include "QwtHistogram.h"
#include <qwt_scale_widget.h>
#include "BoxCurve.h"
#include "QwtBarCurve.h"
#include "OpenProjectDialog.h"
#include "IconLoader.h"
#include "core/Project.h"
#include "core/column/Column.h"
#include "core/datatypes/Double2StringFilter.h"
#include "lib/XmlStreamReader.h"
#include "table/future_Table.h"
#include "matrix/future_Matrix.h"
#include "table/AsciiTableImportFilter.h"

// TODO: move tool-specific code to an extension manager
#include "ScreenPickerTool.h"
#include "DataPickerTool.h"
#include "TranslateCurveTool.h"
#include "MultiPeakFitTool.h"
#include "LineProfileTool.h"
#include "OriginGadgets.h"
#include "CurveMathTools.h"
#include "AdvancedSignalProc.h"
#include "GraphStatsAndSurfaceFit.h"
#include "ExtraPlotTypes.h"
#include "SettingsTransfer.h"
#include "RecalcEngine.h"
#include "I18nJapanese.h"
#include "GraphMiniToolbar.h"
#include "GraphInspectorDock.h"
#include "ModernUiTheme.h"
#include "ModernRibbonAndHud.h"
#include "ModernRibbonAndHud_Internal.h"
#include "UxNavigation.h"
#include "AutoUpdater.h"
#include "PythonAutomationServer.h"
#include "PiecewiseAndRobustFit.h"
#include "GraphDigitizer.h"
#include "SafeModalDialog.h"

#include <stdio.h>
#include <stdlib.h>
#include <cmath>
#include <algorithm>
#include <gsl/gsl_errno.h>

#include <QFileDialog>
#include <QScopedPointer>
#include <QInputDialog>
#include <QProgressDialog>
#include <QPrintDialog>
#include <QPixmapCache>
#include <QMenuBar>
#include <QClipboard>
#include <QMdiArea>
#include <QMdiSubWindow>
#include <QTranslator>
#include <QSplitter>
#include <QApplication>
#include <QMessageBox>
#include <QPrinter>
#include <QActionGroup>
#include <QAction>
#include <QToolBar>
#include <QKeySequence>
#include <QImageReader>
#include <QImageWriter>
#include <QDateTime>
#include <QShortcut>
#include <QDockWidget>
#include <QTextStream>
#include <QVarLengthArray>
#include <QList>
#include <QUrl>
#include <QDesktopServices>
#include <QStatusBar>
#include <QToolButton>
#include <QSignalMapper>
#include <QUndoStack>
#include <QtDebug>
#include <QDialogButtonBox>
#include <QUndoView>
#include <QUndoStack>
#include <QTemporaryFile>
#include <QDebug>
#include <QTextCodec>
#include <QScrollBar>
#include <QMimeData>
#include <QBuffer>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QFontDatabase>
#include <QFormLayout>
#include <QSignalBlocker>
#include <QGroupBox>
#include <QComboBox>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QRadioButton>
#include <QPushButton>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QListWidget>
#include <QHeaderView>
#include <QHash>
#include <QSlider>
#include <QMouseEvent>
#include <QKeyEvent>
#include <qwt_symbol.h>
#include <qwt_plot_canvas.h>
#include <qwt_scale_div.h>
#include <qwt_scale_engine.h>
#include <gsl/gsl_spline.h>
#include <gsl/gsl_errno.h>
#include "OleServer.h"
#include "PlotCurve.h"
#include <QElapsedTimer>
#include <QProcess>
#include <QRegularExpression>

#include <zlib.h>

#include <iostream>
#include <memory>
using namespace std;

#include <QDir>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>
#include <QLockFile>
#include <QFileSystemWatcher>
#include <QCryptographicHash>
#include <QScreen>
#include <QFrame>
#include <QScopedValueRollback>

#ifdef Q_OS_WIN
#include <io.h> // for _commit()
#include <qt_windows.h> // ReplaceFileW / MoveFileExW
#else
#include <unistd.h> // for fsync()
#include <signal.h> // for kill()
#endif

#include "ApplicationWindow_Internal.h"

using namespace std;
using namespace Qwt3D;
using namespace ApplicationWindowInternal;

namespace {

// Reads the raw QObject* stored in a dialog's "targetMultiLayerPtr" property WITHOUT touching the
// object. QVariant::value<QObject *>() runs qobject_cast on the stored pointer, which dereferences
// it - a use-after-free when the target window has already been deleted (the dialog outlives it).
const QObject *storedTargetPointer(const QVariant &v)
{
    if (!v.isValid() || v.userType() != QMetaType::QObjectStar)
        return nullptr;
    return *static_cast<QObject *const *>(v.constData());
}

// Acklam's rational approximation for the standard normal inverse CDF \Phi^{-1}(p)
double inverseStandardNormalCDF(double p)
{
    if (p <= 0.0)
        return -8.0;
    if (p >= 1.0)
        return 8.0;

    static const double a[] = { -3.969683028665376e+01, 2.209460984245205e+02,
                                -2.759285104469687e+02, 1.383577518672690e+02,
                                -3.066479806614716e+01, 2.506628277459239e+00 };
    static const double b[] = { -5.447609879822406e+01, 1.615858368580409e+02,
                                -1.556989798598866e+02, 6.680131188771972e+01,
                                -1.328068155288572e+01 };
    static const double c[] = { -7.784894002430293e-03, -3.223964580411365e-01,
                                -2.400758277161838e+00, -2.549732539343734e+00,
                                 4.374664141464968e+00,  2.938163982698783e+00 };
    static const double d[] = { 7.784695709041462e-03, 3.224671290700398e-01,
                                2.445134137142996e+00, 3.754408661907416e+00 };

    const double pLow = 0.02425;
    const double pHigh = 1.0 - pLow;

    if (p < pLow) {
        double q = std::sqrt(-2.0 * std::log(p));
        return (((((c[0] * q + c[1]) * q + c[2]) * q + c[3]) * q + c[4]) * q + c[5])
                / ((((d[0] * q + d[1]) * q + d[2]) * q + d[3]) * q + 1.0);
    } else if (p <= pHigh) {
        double q = p - 0.5;
        double r = q * q;
        return (((((a[0] * r + a[1]) * r + a[2]) * r + a[3]) * r + a[4]) * r + a[5]) * q
                / (((((b[0] * r + b[1]) * r + b[2]) * r + b[3]) * r + b[4]) * r + 1.0);
    } else {
        double q = std::sqrt(-2.0 * std::log(1.0 - p));
        return -(((((c[0] * q + c[1]) * q + c[2]) * q + c[3]) * q + c[4]) * q + c[5])
                / ((((d[0] * q + d[1]) * q + d[2]) * q + d[3]) * q + 1.0);
    }
}

} // anonymous namespace

void ApplicationWindow::warnIfEmpty3DPlot(Graph3D *plot)
{
    if (!plot || plot->hasData() || isNonInteractiveContext(this))
        return;
    int xCol = -1, yCol = -1, zCol = -1;
    QString reason;
    if (plot->matrix())
        reason = tr("The plot is empty: a 3D plot needs a matrix with at least 2 rows and 2 columns.");
    else if (plot->plottedColumns(xCol, yCol, zCol) && yCol < 0)
        reason = tr("The plot is empty: a ribbon needs at least 2 rows with numbers in both columns.");
    else
        reason = tr("The plot is empty: no row has numbers in all of the columns X, Y and Z.");
    SafeModal::warning(this, tr("Plot error"), reason);
}

void ApplicationWindow::plot3DRibbon()
{
    if (!activeWindow() || !activeWindow()->inherits("Table")) {
        showUxHint(tr("Please open or select a worksheet before creating a plot."));
        return;
    }

    Table *table = static_cast<Table *>(activeWindow());
    if (table->selectedColumns().count() == 1) {
        if (!validFor3DPlot(table))
            return;
        warnIfEmpty3DPlot(dataPlot3D(table, table->colName(table->firstSelectedColumn())));
    } else if (!isNonInteractiveContext(this))
        SafeModal::warning(this, tr("Plot error"),
                             tr("You must select exactly one column for plotting!"));
}

void ApplicationWindow::plot3DWireframe()
{
    plot3DMatrix(Qwt3D::WIREFRAME);
}

void ApplicationWindow::plot3DHiddenLine()
{
    plot3DMatrix(Qwt3D::HIDDENLINE);
}

void ApplicationWindow::plot3DPolygons()
{
    plot3DMatrix(Qwt3D::FILLED);
}

void ApplicationWindow::plot3DWireSurface()
{
    plot3DMatrix(Qwt3D::FILLEDMESH);
}

void ApplicationWindow::plot3DBars()
{
    MyWidget *w = (MyWidget *)activeWindow();
    if (!w) {
        showUxHint(tr("Please open or select a worksheet before creating a plot."));
        return;
    }

    if (w->inherits("Table")) {
        Table *table = static_cast<Table *>(w);

        if (table->selectedColumns().count() == 1) {
            if (!validFor3DPlot(table))
                return;
            warnIfEmpty3DPlot(dataPlotXYZ(table, table->colName(table->firstSelectedColumn()),
                                          Graph3D::Bars));
        } else if (!isNonInteractiveContext(this))
            SafeModal::warning(this, tr("Plot error"),
                                 tr("You must select exactly one column for plotting!"));
    } else if (w->inherits("Matrix"))
        plot3DMatrix(Qwt3D::USER);
    else
        showUxHint(tr("Please open or select a worksheet before creating a plot."));
}

void ApplicationWindow::plot3DScatter()
{
    MyWidget *w = (MyWidget *)activeWindow();
    if (!w) {
        showUxHint(tr("Please open or select a worksheet before creating a plot."));
        return;
    }

    if (w->inherits("Table")) {
        Table *table = static_cast<Table *>(w);

        if (table->selectedColumns().count() == 1) {
            if (!validFor3DPlot(table))
                return;
            warnIfEmpty3DPlot(dataPlotXYZ(table, table->colName(table->firstSelectedColumn()),
                                          Graph3D::Scatter));
        } else if (!isNonInteractiveContext(this))
            SafeModal::warning(this, tr("Plot error"),
                                 tr("You must select exactly one column for plotting!"));
    } else if (w->inherits("Matrix"))
        plot3DMatrix(Qwt3D::POINTS);
    else
        showUxHint(tr("Please open or select a worksheet before creating a plot."));
}

void ApplicationWindow::plot3DTrajectory()
{
    MyWidget *w = (MyWidget *)activeWindow();
    if (!w) {
        showUxHint(tr("Please open or select a worksheet before creating a plot."));
        return;
    }

    if (w->inherits("Table")) {
        Table *table = static_cast<Table *>(w);

        if (table->selectedColumns().count() == 1) {
            if (!validFor3DPlot(table))
                return;
            warnIfEmpty3DPlot(dataPlotXYZ(table, table->colName(table->firstSelectedColumn()),
                                          Graph3D::Trajectory));
        } else if (!isNonInteractiveContext(this))
            SafeModal::warning(this, tr("Plot error"),
                                 tr("You must select exactly one column for plotting!"));
    } else
        showUxHint(tr("Please open or select a worksheet before creating a plot."));
}

void ApplicationWindow::plotPie()
{
    if (!activeWindow() || !activeWindow()->inherits("Table")) {
        showUxHint(tr("Please open or select a worksheet before creating a plot."));
        return;
    }

    Table *table = static_cast<Table *>(activeWindow());

    QStringList s = table->selectedColumns();
    if (s.isEmpty() && !table->YColumns().isEmpty())
        s << table->YColumns().first();

    if (s.count() != 1) {
        if (!isNonInteractiveContext(this)) {
            SafeModal::warning(this, tr("Plot error"),
                                 tr("You must select exactly one column for plotting!"));
        }
        return;
    }
    if (table->noXColumn()) {
        if (!isNonInteractiveContext(this)) {
            SafeModal::critical(nullptr, tr("Error"),
                                tr("Please set a default X column for this table, first!"));
        }
        return;
    }

    const int startRow = (table->selectedRowCount(false) >= 2) ? table->firstSelectedRow(false) : 0;
    const int endRow = (table->selectedRowCount(false) >= 2) ? table->lastSelectedRow(false) : -1;
    multilayerPlot(table, s, Graph::Pie, startRow, endRow);
}

void ApplicationWindow::plotVectXYXY()
{
    if (!activeWindow() || !activeWindow()->inherits("Table")) {
        showUxHint(tr("Please open or select a worksheet before creating a plot."));
        return;
    }

    Table *table = static_cast<Table *>(activeWindow());

    if (!validFor2DPlot(table, Graph::VectXYXY))
        return;

    QStringList s = table->selectedColumns();
    if (s.count() == 4) {
        multilayerPlot(table, s, Graph::VectXYXY, table->firstSelectedRow(),
                       table->lastSelectedRow());
    } else if (!isNonInteractiveContext(this))
        SafeModal::warning(this, tr("Error"),
                             tr("Please select four columns for this operation!"));
}

void ApplicationWindow::plotVectXYAM()
{
    if (!activeWindow() || !activeWindow()->inherits("Table")) {
        showUxHint(tr("Please open or select a worksheet before creating a plot."));
        return;
    }

    Table *table = static_cast<Table *>(activeWindow());

    if (!validFor2DPlot(table, Graph::VectXYAM))
        return;

    QStringList s = table->selectedColumns();
    if (s.count() == 4) {
        multilayerPlot(table, s, Graph::VectXYAM, table->firstSelectedRow(),
                       table->lastSelectedRow());
    } else if (!isNonInteractiveContext(this))
        SafeModal::warning(this, tr("Error"),
                             tr("Please select four columns for this operation!"));
}

void ApplicationWindow::plotDoubleY()
{
    MyWidget *w = qobject_cast<MyWidget *>(activeWindow());
    if (!w) {
        showUxHint(tr("Double-Y plot requires at least two Y columns or a graph with two or more curves."));
        return;
    }

    MultiLayer *ml = nullptr;
    bool createdNewMl = false;
    QString rightTitle;
    if (w->inherits("Table")) {
        Table *t = static_cast<Table *>(w);
        if (t->noXColumn()) {
            if (!isNonInteractiveContext(this)) {
                SafeModal::critical(this, tr("Error"),
                                      tr("You need at least one X column for this operation!"));
            }
            return;
        }
        QStringList cols = t->selectedYColumns();
        if (cols.count() < 2) {
            // Try all Y columns if fewer than 2 selected
            cols.clear();
            for (int i = 0; i < t->numCols(); ++i) {
                if (t->colPlotDesignation(i) == SciDAVis::Y)
                    cols << t->colName(i);
            }
        }
        if (cols.count() < 2) {
            if (!isNonInteractiveContext(this)) {
                SafeModal::warning(this, tr("Plot error"),
                                     tr("Please select at least two Y columns for a Double-Y plot!"));
            } else {
                showUxHint(tr("Please select at least two Y columns for a Double-Y plot!"));
            }
            return;
        }
        int startRow = (t->selectedRowCount(false) >= 2) ? t->firstSelectedRow(false) : 0;
        int endRow = (t->selectedRowCount(false) >= 2) ? t->lastSelectedRow(false)
                                                       : (t->numRows() - 1);
        if (startRow < 0 || endRow < startRow) {
            startRow = 0;
            endRow = t->numRows() - 1;
        }
        const int rightColIdx = t->colIndex(cols[1]);
        if (Column *rightCol = t->column(rightColIdx)) {
            rightTitle = rightCol->formattedAxisTitle().trimmed();
        }
        if (rightTitle.isEmpty())
            rightTitle = t->colLabel(rightColIdx);
        ml = multilayerPlot(t, cols, Graph::LineSymbols, startRow, endRow);
        createdNewMl = (ml != nullptr);
    } else if (w->inherits("MultiLayer")) {
        ml = static_cast<MultiLayer *>(w);
    } else {
        showUxHint(tr("Click a worksheet or a graph window first."));
    }

    if (!ml)
        return;
    Graph *g = ml->activeGraph();
    QList<int> nonErrorIndices;
    if (g) {
        for (int i = 0; i < g->curves(); ++i) {
            if (g->curveType(i) != Graph::ErrorBars && g->curve(i) != nullptr)
                nonErrorIndices.append(i);
        }
    }
    if (!g || nonErrorIndices.size() < 2) {
        showUxHint(tr("Double-Y plot needs at least two curves on the graph. Add another Y "
                      "column to this graph first, or select two Y columns in a worksheet."));
        return;
    }

    for (Graph *child : ml->layersList()) {
        if (child && child->linkedParentLayer() == g) {
            showUxHint(tr("This graph layer already uses a linked top/right overlay layer."));
            return;
        }
    }

    // Bind selected non-error curve (if not the first data curve) or the second non-error curve to Right Y axis
    int rightCurveIdx = nonErrorIndices[1];
    const QString selCurveTitle = g->selectedCurveTitle();
    if (!selCurveTitle.isNull()) {
        const int selIdx = g->curveIndex(selCurveTitle);
        if (selIdx >= 0 && selIdx != nonErrorIndices[0] && g->curveType(selIdx) != Graph::ErrorBars)
            rightCurveIdx = selIdx;
    }
    QwtPlotCurve *rightCurve = g->curve(rightCurveIdx);
    if (!rightCurve || g->refuseCurveOnColorBarAxis(QwtPlot::yRight))
        return;

    const QString beforeSnap = createdNewMl ? QString() : ml->captureUndoSnapshot();
    // 凡例はデータ座標で位置を持つので、左軸の尺度が変わる前の画面上の位置を覚えておく。
    const QPoint legendPxBefore = g->legend() ? g->legend()->rect().topLeft() : QPoint();

    rightCurve->setYAxis(QwtPlot::yRight);
    if (auto *rightDc = dynamic_cast<DataCurve *>(rightCurve)) {
        for (DataCurve *eb : rightDc->errorBarsList()) {
            if (eb)
                eb->setYAxis(QwtPlot::yRight);
        }
    }
    g->enableAxis(QwtPlot::yRight, true);
    g->setAxisBackboneVisible(QwtPlot::yRight, true);
    {
        QStringList tickLbls = g->enabledTickLabels();
        if (tickLbls.size() > QwtPlot::yRight) {
            tickLbls[QwtPlot::yRight] = QStringLiteral("1");
            g->setEnabledTickLabels(tickLbls);
        } else if (QwtScaleDraw *sd = g->plotWidget()->axisScaleDraw(QwtPlot::yRight)) {
            sd->enableComponent(QwtAbstractScaleDraw::Labels, true);
        }
        int rMajType = ScaleDraw::In;
        int rMinType = ScaleDraw::In;
        if (Plot *pw = g->plotWidget()) {
            const QList<int> majTypes = pw->getMajorTicksType();
            const QList<int> minTypes = pw->getMinorTicksType();
            if (majTypes.size() > QwtPlot::yLeft)
                rMajType = majTypes[QwtPlot::yLeft];
            if (minTypes.size() > QwtPlot::yLeft)
                rMinType = minTypes[QwtPlot::yLeft];
        }
        g->setAxisTicksLength(QwtPlot::yRight, rMajType, rMinType, g->minorTickLength(),
                              g->majorTickLength());
    }
    if (rightTitle.isEmpty()) {
        if (DataCurve *rdc = dynamic_cast<DataCurve *>(rightCurve)) {
            if (Table *rt = rdc->table()) {
                if (Column *rc = rt->column(rt->colIndex(rdc->yColumnName())))
                    rightTitle = rc->formattedAxisTitle().trimmed();
            }
        }
    }
    if (rightTitle.isEmpty())
        rightTitle = rightCurve->title().text();
    {
        const QFont rf = g->axisTitleFont(QwtPlot::yRight);
        g->setRightAxisTitle(rightTitle);
        g->setAxisTitleFont(QwtPlot::yRight, rf);
    }
    // Also refresh Left Y axis title now that curve 1 moved to Right Y axis
    {
        QList<Column *> leftCols;
        for (int ci = 0; ci < g->curves(); ++ci) {
            QwtPlotCurve *pc = g->curve(ci);
            DataCurve *dc = dynamic_cast<DataCurve *>(pc);
            if (dc && dc->type() != Graph::ErrorBars && pc->yAxis() == QwtPlot::yLeft && dc->table()) {
                if (Column *yc = dc->table()->column(dc->table()->colIndex(dc->yColumnName())))
                    leftCols << yc;
            }
        }
        if (leftCols.size() == 1) {
            QString lt = leftCols.first()->formattedAxisTitle().trimmed();
            if (lt.isEmpty())
                lt = leftCols.first()->name();
            if (!lt.isEmpty()) {
                const QFont lf = g->axisTitleFont(QwtPlot::yLeft);
                g->setYAxisTitle(lt);
                g->setAxisTitleFont(QwtPlot::yLeft, lf);
            }
        }
    }

    g->setAutoScale();

    // Compute padded scale for Right Y axis from curves attached to yRight
    double yMin = DBL_MAX, yMax = -DBL_MAX;
    for (int i = 0; i < g->curves(); ++i) {
        QwtPlotCurve *c = g->curve(i);
        if (c && c->yAxis() == QwtPlot::yRight && c->dataSize() > 0) {
            for (int j = 0; j < (int)c->dataSize(); ++j) {
                const double yv = c->y(j);
                if (std::isfinite(yv)) {
                    if (yv < yMin)
                        yMin = yv;
                    if (yv > yMax)
                        yMax = yv;
                }
            }
        }
    }
    if (yMin <= yMax) {
        double span = yMax - yMin;
        if (span <= 0.0)
            span = (std::abs(yMax) > 0.0) ? std::abs(yMax) * 0.1 : 1.0;
        g->setScale(QwtPlot::yRight, yMin - 0.05 * span, yMax + 0.05 * span);
    }
    if (createdNewMl)
        g->fitTickLabelsToPlot();
    g->setAxisColorAuto(QwtPlot::yRight, true);
    g->syncAxisColorToCurve(QwtPlot::yRight, rightCurveIdx);
    g->replot();
    // 凡例は 2 本とも左軸に載った広い範囲のデータ座標で置かれている。右の曲線を移して
    // 左軸の範囲が縮むと、同じ座標がページの外へ押し出される。新しく作ったグラフでは
    // 尺度が決まった後に自動配置で置き直し、既存のグラフでは利用者が置いた画面上の
    // 位置を保つ。
    if (Legend *leg = g->legend()) {
        if (createdNewMl)
            g->placeLegendAnchor(Graph::LegendAutoAvoidData, nullptr, 12);
        else
            leg->setOrigin(legendPxBefore);
        g->replot();
    }
    if (createdNewMl)
        ml->finishNewGraphStylePreset();
    if (!createdNewMl && !beforeSnap.isEmpty())
        ml->pushUndoSnapshot(tr("Convert to Double-Y Plot"), beforeSnap);
    else if (createdNewMl && ml->undoStack())
        ml->undoStack()->clear();
    emit ml->modifiedPlot();
    if (d_graph_inspector_dock && d_graph_inspector_dock->targetMultiLayer() == ml)
        d_graph_inspector_dock->refreshAll();
    updateUndoRedoActionsForActiveWindow();
    emit modified();
}

void ApplicationWindow::plotYOffsetStack()
{
    MyWidget *w = qobject_cast<MyWidget *>(activeWindow());
    if (!w) {
        showUxHint(tr("Click a worksheet or a graph window first."));
        return;
    }

    if (w->inherits("Table")) {
        Table *t = static_cast<Table *>(w);
        if (!validFor2DPlot(t, Graph::Line))
            return;
        QStringList cols = (t->selectedColumnCount(SciDAVis::Y) >= 1)
                ? t->drawableColumnSelection()
                : QStringList();
        if (cols.isEmpty()) {
            for (int ci = 0; ci < t->numCols(); ++ci) {
                const SciDAVis::PlotDesignation pd = t->colPlotDesignation(ci);
                if (pd == SciDAVis::Y || pd == SciDAVis::yErr || pd == SciDAVis::xErr)
                    cols << t->colName(ci);
            }
        }
        if (cols.isEmpty()) {
            if (!isNonInteractiveContext(this)) {
                SafeModal::warning(this, tr("Plot error"),
                                     tr("Please select one or more Y columns to stack!"));
            }
            return;
        }
        const int sr = (t->selectedRowCount(false) >= 2) ? t->firstSelectedRow(false) : 0;
        const int er = (t->selectedRowCount(false) >= 2) ? t->lastSelectedRow(false) : -1;
        MultiLayer *ml = multilayerPlot(t, cols, Graph::Line, sr, er);
        if (!ml)
            return;
        Graph *g = ml->activeGraph();
        if (!g || g->curves() < 1)
            return;
        // Apply non-destructive display-time stack offset (never mutate source Table cells!)
        g->setStackOffsets(1, 15.0, 0.0, false);
        g->setProperty("stackOffsetMode", 1);
        g->setProperty("yStackOffsetPercent", 15.0);
        g->setProperty("xStackOffsetPercent", 0.0);
        g->setProperty("normalizeStackZeroOne", false);
        g->setProperty("stackAutoscale", true);
        g->setProperty("stackReverseOrder", false);
        ml->finishNewGraphStylePreset();
        emit modified();
        if (!isNonInteractiveContext(this)) {
            const QPointer<MultiLayer> guard(ml);
            const QString before = ml->captureUndoSnapshot();
            showStackOffsetsDialog();
            if (guard && guard->undoStack()) {
                // The preview has scaled the axes again, also if it was cancelled: the legend needs
                // its room back. New offsets stay one undo step.
                const bool changed = guard->undoStack()->count() > 0;
                guard->finishNewGraphStylePreset();
                guard->undoStack()->clear();
                if (changed)
                    guard->pushUndoSnapshot(tr("Waterfall / Y-Offset Stack"), before);
            }
        }
        return;
    }

    if (w->inherits("MultiLayer")) {
        showStackOffsetsDialog();
    } else {
        showUxHint(tr("Click a worksheet or a graph window first."));
    }
}

void ApplicationWindow::plotViolin()
{
    MyWidget *w = qobject_cast<MyWidget *>(activeWindow());
    if (!w) {
        showUxHint(tr("Please open or select a worksheet before creating a plot."));
        return;
    }

    MultiLayer *ml = nullptr;
    if (w->inherits("Table")) {
        Table *t = static_cast<Table *>(w);
        QStringList cols = t->selectedYColumns();
        if (cols.isEmpty())
            cols = t->selectedColumns();
        if (cols.isEmpty())
            cols = t->YColumns();
        if (cols.isEmpty() && t->numCols() > 0)
            cols << t->colName(t->numCols() - 1);
        if (cols.isEmpty()) {
            if (!isNonInteractiveContext(this)) {
                SafeModal::warning(this, tr("Plot error"),
                                     tr("Please select at least one column for a Violin plot!"));
            }
            return;
        }
        int startRow = (t->selectedRowCount(false) >= 2) ? t->firstSelectedRow(false) : 0;
        int endRow = (t->selectedRowCount(false) >= 2) ? t->lastSelectedRow(false)
                                                       : (t->numRows() - 1);
        if (startRow < 0 || endRow < startRow) {
            startRow = 0;
            endRow = t->numRows() - 1;
        }
        ml = multilayerPlot(t, cols, Graph::Box, startRow, endRow);
    } else if (w->inherits("MultiLayer")) {
        ml = static_cast<MultiLayer *>(w);
    } else {
        showUxHint(tr("Please open or select a worksheet before creating a plot."));
    }

    if (!ml)
        return;
    Graph *g = ml->activeGraph();
    if (!g)
        return;

    // (a graph made here from a worksheet needs no undo step)
    ModalMultiLayerUndoHelper undo(w == ml ? ml : nullptr, tr("Violin Plot"));
    bool found = false;
    for (int i = 0; i < g->curves(); ++i) {
        BoxCurve *bc = dynamic_cast<BoxCurve *>(g->curve(i));
        if (bc) {
            bc->setViolinMode(true);
            bc->setShowDataPoints(true);
            found = true;
        }
    }
    if (!found) {
        showUxHint(tr("A violin plot is made from worksheet columns or an existing box plot. "
                      "Click a worksheet or a box plot first."));
        return;
    }
    g->replot();
    undo.commitIfChanged();
    emit modified();
}

//! The exact value of a cell that a plot shows; NaN for a masked cell or one without a number.
static double plotCellValue(Table *t, int row, int col)
{
    const Column *c = t->column(col);
    return c && !c->isMasked(row) ? t->exactCellValue(row, col)
                                  : std::numeric_limits<double>::quiet_NaN();
}

//! The text of a cell as a category name. A number that is shown rounded is written in full, so
//! that two different numbers do not get the same name.
static QString plotCellLabel(Table *t, int row, int col)
{
    const QString shown = t->text(row, col).trimmed();
    const Column *c = t->column(col);
    if (!c || c->isInvalid(row) || c->columnMode() != SciDAVis::ColumnMode::Numeric)
        return shown;
    bool ok = false;
    const double v = c->valueAt(row);
    return QLocale().toDouble(shown, &ok) == v && ok ? shown : QString::number(v, 'g', 15);
}

//! The selected rows if there are two or more, otherwise all rows.
static QVector<int> plotRows(Table *t)
{
    QVector<int> rows;
    const bool selected = t->selectedRowCount(false) >= 2;
    for (int r = 0; r < t->numRows(); ++r) {
        if (!selected || t->isRowSelected(r, false))
            rows.append(r);
    }
    return rows;
}

namespace {

//! Points that fill a rectangular grid: its lines, and the value of each grid point (the mean of
//! repeated points, NaN where there is none).
struct XyzGrid
{
    std::vector<double> x, y;
    std::vector<double> z; // z[row * x.size() + column]; empty if the points form no grid

    double at(size_t row, size_t col) const { return z[row * x.size() + col]; }
};

//! The different positions, in order. Positions that differ by rounding only are one line.
std::vector<double> gridLines(const QVector<double> &positions)
{
    std::vector<double> sorted(positions.constBegin(), positions.constEnd());
    std::sort(sorted.begin(), sorted.end());
    const double tolerance = 1e-6 * (sorted.back() - sorted.front());
    std::vector<double> lines;
    for (double v : sorted) {
        if (lines.empty() || v - lines.back() > tolerance)
            lines.push_back(v);
    }
    return lines;
}

//! The interval of \a lines that holds \a v, and the relative position in it.
std::pair<size_t, double> gridInterval(const std::vector<double> &lines, double v)
{
    const size_t next = std::upper_bound(lines.begin(), lines.end(), v) - lines.begin();
    const size_t i = std::min(std::max<size_t>(next, 1), lines.size() - 1) - 1;
    const double f = (v - lines[i]) / (lines[i + 1] - lines[i]);
    return { i, f < 1e-9 ? 0.0 : f > 1.0 - 1e-9 ? 1.0 : f };
}

XyzGrid xyzGrid(const QVector<double> &xs, const QVector<double> &ys, const QVector<double> &zs)
{
    XyzGrid g;
    g.x = gridLines(xs);
    g.y = gridLines(ys);
    const size_t nx = g.x.size(), ny = g.y.size();
    // A few points may be missing or masked; scattered points have a line for nearly every point.
    auto enough = [&](size_t points) {
        return 3.0 * double(points) >= 2.0 * double(nx) * double(ny);
    };
    if (nx < 2 || ny < 2 || !enough(size_t(xs.size())))
        return g;

    std::vector<double> sum(nx * ny, 0.0);
    std::vector<int> count(nx * ny, 0);
    for (int i = 0; i < xs.size(); ++i) {
        const size_t c = std::upper_bound(g.x.begin(), g.x.end(), xs.at(i)) - g.x.begin() - 1;
        const size_t r = std::upper_bound(g.y.begin(), g.y.end(), ys.at(i)) - g.y.begin() - 1;
        sum[r * nx + c] += zs.at(i);
        ++count[r * nx + c];
    }
    if (!enough(size_t(nx * ny - std::count(count.begin(), count.end(), 0))))
        return g;
    // Contour lines and surfaces need at least one mesh with all four corners.
    bool mesh = false;
    for (size_t r = 0; r + 1 < ny && !mesh; ++r) {
        for (size_t c = 0; c + 1 < nx && !mesh; ++c)
            mesh = count[r * nx + c] && count[r * nx + c + 1] && count[(r + 1) * nx + c]
                    && count[(r + 1) * nx + c + 1];
    }
    if (!mesh)
        return g;
    g.z.resize(nx * ny);
    for (size_t i = 0; i < g.z.size(); ++i)
        g.z[i] = count[i] ? sum[i] / count[i] : std::numeric_limits<double>::quiet_NaN();
    return g;
}

//! The positions of the matrix rows or columns: the grid lines themselves if they are evenly
//! spaced (up to positions rounded in the file) and the grid is kept, otherwise n even steps.
std::vector<double> matrixPositions(const std::vector<double> &lines, int n, bool keepDataGrid)
{
    const double first = lines.front(), span = lines.back() - first;
    if (keepDataGrid) {
        const double step = span / double(lines.size() - 1);
        bool even = true;
        for (size_t i = 0; i < lines.size() && even; ++i)
            even = std::fabs(lines[i] - (first + double(i) * step)) <= 0.02 * step;
        if (even)
            return lines;
        n = std::max(n, int(lines.size()));
    }
    std::vector<double> out(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i)
        out[size_t(i)] = first + i * span / (n - 1);
    return out;
}

} // namespace

Matrix *ApplicationWindow::gridXyzColumns(Table *t, int xCol, int yCol, int zCol, int gridN,
                                          int minPoints, const QString &name, bool keepDataGrid)
{
    const ScopedProjectUndoStep oneStep(project());
    if (!t || !t->column(xCol) || !t->column(yCol) || !t->column(zCol))
        return nullptr;
    QVector<double> xs, ys, zs;
    for (int r : plotRows(t)) {
        const double x = plotCellValue(t, r, xCol);
        const double y = plotCellValue(t, r, yCol);
        const double z = plotCellValue(t, r, zCol);
        if (std::isfinite(x) && std::isfinite(y) && std::isfinite(z)) {
            xs.append(x);
            ys.append(y);
            zs.append(z);
        }
    }
    if (xs.size() < qMax(1, minPoints))
        return nullptr;
    const auto xRange = std::minmax_element(xs.constBegin(), xs.constEnd());
    const auto yRange = std::minmax_element(ys.constBegin(), ys.constEnd());
    double xMin = *xRange.first, xMax = *xRange.second;
    double yMin = *yRange.first, yMax = *yRange.second;
    auto widen = [](double &lo, double &hi) {
        const double pad = qMax(0.5, 1e-9 * qAbs(lo));
        if (qFuzzyCompare(lo, hi)) {
            lo -= pad;
            hi += pad;
        }
    };
    widen(xMin, xMax);
    widen(yMin, yMax);

    const XyzGrid grid = xyzGrid(xs, ys, zs);
    if (!grid.z.empty()) {
        const std::vector<double> cols = matrixPositions(grid.x, gridN, keepDataGrid);
        const std::vector<double> rows = matrixPositions(grid.y, gridN, keepDataGrid);
        std::vector<double> cells;
        cells.reserve(rows.size() * cols.size());
        for (double gy : rows) {
            const auto v = gridInterval(grid.y, gy);
            for (double gx : cols) {
                const auto u = gridInterval(grid.x, gx);
                double z = 0.0;
                for (size_t k = 0; k < 4; ++k) {
                    const double w = (k & 1 ? u.second : 1.0 - u.second)
                            * (k & 2 ? v.second : 1.0 - v.second);
                    if (w > 0.0) // a missing corner that does not count is no gap
                        z += w * grid.at(v.first + (k >> 1), u.first + (k & 1));
                }
                cells.push_back(z);
            }
        }
        Matrix *m = newMatrix(name, int(rows.size()), int(cols.size()));
        if (!m)
            return nullptr;
        m->setCoordinates(xMin, xMax, yMin, yMax);
        m->replaceCells(cells);
        m->notifyChanges();
        return m;
    }

    Matrix *m = newMatrix(name, gridN, gridN);
    if (!m)
        return nullptr;
    m->setCoordinates(xMin, xMax, yMin, yMax);
    // Scattered points: the mean of all points, weighted by 1 / distance^2. Distances are relative
    // to the range of each axis, so that the map does not depend on the units of X and Y.
    const double xSpan = xMax - xMin, ySpan = yMax - yMin;
    std::vector<double> cells(size_t(gridN) * size_t(gridN));
    for (int r = 0; r < gridN; ++r) {
        const double gy = yMin + r * ySpan / (gridN - 1);
        for (int c = 0; c < gridN; ++c) {
            const double gx = xMin + c * xSpan / (gridN - 1);
            double wSum = 0.0, wzSum = 0.0;
            int exact = -1;
            for (int i = 0; i < xs.size(); ++i) {
                const double ux = (gx - xs.at(i)) / xSpan;
                const double uy = (gy - ys.at(i)) / ySpan;
                const double d2 = ux * ux + uy * uy;
                if (d2 < 1e-18) {
                    exact = i;
                    break;
                }
                wSum += 1.0 / d2;
                wzSum += zs.at(i) / d2;
            }
            cells[size_t(r) * size_t(gridN) + size_t(c)] = exact >= 0 ? zs.at(exact) : wzSum / wSum;
        }
    }
    m->replaceCells(cells);
    m->notifyChanges();
    return m;
}

void ApplicationWindow::plotPareto()
{
    const ScopedProjectUndoStep oneStep(project());
    if (!activeWindow() || !activeWindow()->inherits("Table")) {
        if (!isNonInteractiveContext(this)) {
            SafeModal::warning(this, tr("Plot error"),
                                 tr("Please activate a Table and select a column for a Pareto chart!"));
        }
        return;
    }

    Table *srcTable = static_cast<Table *>(activeWindow());
    QStringList selCols = srcTable->selectedYColumns();
    if (selCols.isEmpty())
        selCols = srcTable->selectedColumns();
    if (selCols.isEmpty())
        selCols = srcTable->YColumns();
    if (selCols.isEmpty()) {
        if (!isNonInteractiveContext(this)) {
            SafeModal::warning(this, tr("Plot error"),
                                 tr("Please select a column containing values for the Pareto chart!"));
        }
        return;
    }

    int yCol = srcTable->colIndex(selCols.first());
    if (yCol < 0)
        return;

    // The bars are named after the X column if it holds text, then after the first text column,
    // then after the values of X.
    const int xCol = srcTable->colX(yCol);
    auto isText = [srcTable](int c) {
        return c >= 0 && srcTable->column(c)
                && srcTable->column(c)->columnMode() == SciDAVis::ColumnMode::Text;
    };
    int nameCol = xCol;
    for (int c = 0; c < srcTable->numCols() && !isText(nameCol); ++c) {
        if (c != yCol && isText(c))
            nameCol = c;
    }

    struct ParetoItem {
        double value;
        QString name;
    };
    QVector<ParetoItem> items;
    double totalSum = 0.0;
    bool named = false;
    int negative = 0;
    for (int r : plotRows(srcTable)) {
        const double v = plotCellValue(srcTable, r, yCol);
        negative += v < 0.0 ? 1 : 0;
        if (std::isfinite(v) && v >= 0.0) {
            QString name = nameCol >= 0 ? plotCellLabel(srcTable, r, nameCol) : QString();
            named = named || !name.isEmpty();
            if (name.isEmpty())
                name = QString::number(r + 1);
            items.append({ v, name });
            totalSum += v;
        }
    }

    if (items.size() < 2 || totalSum <= 0.0) {
        if (!isNonInteractiveContext(this)) {
            SafeModal::warning(
                    this, tr("Plot error"),
                    tr("At least two non-negative numeric values are required for a Pareto chart!"));
        }
        return;
    }

    std::stable_sort(items.begin(), items.end(),
                     [](const ParetoItem &a, const ParetoItem &b) { return a.value > b.value; });

    QString paretoTableName = generateUniqueName(srcTable->name() + "Pareto");
    Table *paretoTable = newTable(paretoTableName, items.size(), 4);
    paretoTable->setColName(0, "Rank");
    paretoTable->setColPlotDesignation(0, SciDAVis::X);
    paretoTable->setColName(1, srcTable->colLabel(yCol) + "_Sorted");
    paretoTable->setColPlotDesignation(1, SciDAVis::Y);
    paretoTable->setColName(2, "Cumulative_Pct");
    paretoTable->setColPlotDesignation(2, SciDAVis::Y);
    paretoTable->setColName(3, "Category");
    paretoTable->column(3)->setColumnMode(SciDAVis::ColumnMode::Text);
    paretoTable->setColPlotDesignation(3, SciDAVis::noDesignation);

    QStringList names;
    double runningSum = 0.0;
    ScopedColumnFill fill(paretoTable->columns());
    for (int i = 0; i < items.size(); ++i) {
        runningSum += items[i].value;
        double cumPct = (runningSum / totalSum) * 100.0;
        paretoTable->setCell(i, 0, i + 1);
        paretoTable->setCell(i, 1, items[i].value);
        paretoTable->setCell(i, 2, cumPct);
        paretoTable->column(3)->setTextAt(i, items[i].name);
        names << items[i].name;
    }
    fill.finish();

    QStringList barCols;
    barCols << paretoTable->colName(1);
    MultiLayer *ml = multilayerPlot(paretoTable, barCols, Graph::VerticalBars, 0, items.size() - 1);
    if (!ml)
        return;

    Graph *g = ml->activeGraph();
    if (g) {
        g->insertCurve(paretoTable, paretoTable->colName(0), paretoTable->colName(2),
                       Graph::LineSymbols, 0, items.size() - 1);
        if (g->curves() >= 2) {
            QwtPlotCurve *cumCurve = g->curve(g->curves() - 1);
            if (cumCurve) {
                cumCurve->setYAxis(QwtPlot::yRight);
                QPen pen(QColor(213, 94, 0), 2.0);
                cumCurve->setPen(pen);
            }
        }
        g->enableAxis(QwtPlot::yRight, true);
        if (QwtScaleDraw *sd = g->plotWidget()->axisScaleDraw(QwtPlot::yRight)) {
            sd->enableComponent(QwtAbstractScaleDraw::Labels, true);
            sd->enableComponent(QwtAbstractScaleDraw::Ticks, true);
        }
        g->setCategoryLabels(QwtPlot::xBottom, names);
        const QFontMetrics fm(g->axisFont(QwtPlot::xBottom));
        int widest = 0;
        for (const QString &name : names)
            widest = qMax(widest, fm.horizontalAdvance(name + QLatin1Char(' ')));
        if (widest * names.size() > g->plotWidget()->canvas()->width())
            g->tiltCategoryLabels(QwtPlot::xBottom);
        g->setXAxisTitle(named ? srcTable->column(nameCol)->formattedAxisTitle() : tr("Row"));
        g->setYAxisTitle(srcTable->colLabel(yCol));
        g->setRightAxisTitle(tr("Cumulative percentage / %"));
        g->setScale(QwtPlot::yLeft, 0.0, totalSum * 1.05);
        g->setScale(QwtPlot::yRight, 0.0, 105.0, 20.0);
        if (g->hasLegend()) { // made by multilayerPlot(), before the second curve was there
            g->reconstructLegend();
            g->placeLegendAnchor(Graph::LegendAutoAvoidData, nullptr, 12);
        } else {
            g->newLegend();
        }
        g->replot();
    }
    QStringList hints;
    if (negative > 0)
        hints << tr("Negative values cannot be shown in a Pareto chart and were left out: %1")
                         .arg(negative);
    if (selCols.size() > 1)
        hints << tr("Only the column '%1' is plotted. Plot the other columns one at a time.")
                         .arg(srcTable->colLabel(yCol));
    if (!hints.isEmpty())
        showUxHint(hints.join(QLatin1Char('\n')));
    emit modified();
}

void ApplicationWindow::plotQQ()
{
    const ScopedProjectUndoStep oneStep(project());
    if (!activeWindow() || !activeWindow()->inherits("Table")) {
        if (!isNonInteractiveContext(this)) {
            SafeModal::warning(
                    this, tr("Plot error"),
                    tr("Please activate a Table and select a column for a Normal Q-Q plot!"));
        }
        return;
    }

    Table *srcTable = static_cast<Table *>(activeWindow());
    QStringList selCols = srcTable->selectedYColumns();
    if (selCols.isEmpty())
        selCols = srcTable->selectedColumns();
    if (selCols.isEmpty())
        selCols = srcTable->YColumns();
    if (selCols.isEmpty()) {
        if (!isNonInteractiveContext(this)) {
            SafeModal::warning(this, tr("Plot error"),
                                 tr("Please select a numeric column for the Normal Q-Q plot!"));
        }
        return;
    }

    int yCol = srcTable->colIndex(selCols.first());
    if (yCol < 0)
        return;

    QVector<double> vals;
    for (int r : plotRows(srcTable)) {
        const double v = plotCellValue(srcTable, r, yCol);
        if (std::isfinite(v))
            vals.append(v);
    }

    const int n = vals.size();
    if (n < 3) {
        if (!isNonInteractiveContext(this)) {
            SafeModal::warning(
                    this, tr("Plot error"),
                    tr("At least 3 numeric data points are required for a Normal Q-Q plot!"));
        }
        return;
    }

    std::sort(vals.begin(), vals.end());

    double sum = 0.0;
    for (double v : vals)
        sum += v;
    const double mean = sum / n;
    double varSum = 0.0;
    for (double v : vals)
        varSum += (v - mean) * (v - mean);
    const double sd = (n > 1) ? std::sqrt(varSum / (n - 1)) : 1.0;

    QString qqTableName = generateUniqueName(srcTable->name() + "QQ");
    Table *qqTable = newTable(qqTableName, n, 3);
    qqTable->setColName(0, "Theoretical_Quantile");
    qqTable->setColPlotDesignation(0, SciDAVis::X);
    qqTable->setColName(1, "Sample_Quantile");
    qqTable->setColPlotDesignation(1, SciDAVis::Y);
    qqTable->setColName(2, "Normal_Ref_Line");
    qqTable->setColPlotDesignation(2, SciDAVis::Y);

    ScopedColumnFill fill(qqTable->columns());
    for (int i = 0; i < n; ++i) {
        const double p = (i + 1.0 - 0.375) / (n + 0.25);
        const double z = inverseStandardNormalCDF(p);
        const double refY = mean + sd * z;
        qqTable->setCell(i, 0, z);
        qqTable->setCell(i, 1, vals[i]);
        qqTable->setCell(i, 2, refY);
    }
    fill.finish();

    QStringList plotCols;
    plotCols << qqTable->colName(1);
    MultiLayer *ml = multilayerPlot(qqTable, plotCols, Graph::Scatter, 0, n - 1);
    if (!ml)
        return;

    Graph *g = ml->activeGraph();
    if (g) {
        g->insertCurve(qqTable, qqTable->colName(0), qqTable->colName(2), Graph::Line, 0, n - 1);
        if (g->curves() >= 2) {
            QwtPlotCurve *refCurve = g->curve(g->curves() - 1);
            if (refCurve)
                refCurve->setPen(QPen(QColor(213, 94, 0), 2.0, Qt::DashLine));
        }
        g->setTitle(tr("Normal Q-Q Plot (%1)").arg(srcTable->colLabel(yCol)));
        g->setXAxisTitle(tr("Theoretical normal quantiles, z"));
        g->setYAxisTitle(tr("Sample quantiles, %1").arg(srcTable->colLabel(yCol)));
        g->fitTitlesToPlot();
        g->setAutoScale();
        if (g->hasLegend()) { // made by multilayerPlot(), before the second curve was there
            g->reconstructLegend();
            g->placeLegendAnchor(Graph::LegendAutoAvoidData, nullptr, 12);
        } else {
            g->newLegend();
        }
        g->replot();
    }
    if (selCols.size() > 1)
        showUxHint(tr("Only the column '%1' is plotted. Plot the other columns one at a time.")
                           .arg(srcTable->colLabel(yCol)));
    emit modified();
}

void ApplicationWindow::plotTernary()
{
    const ScopedProjectUndoStep oneStep(project());
    if (!activeWindow() || !activeWindow()->inherits("Table")) {
        if (!isNonInteractiveContext(this)) {
            SafeModal::warning(
                    this, tr("Plot error"),
                    tr("Please activate a Table and select 3 columns (A, B, C) for a Ternary plot!"));
        }
        return;
    }

    Table *srcTable = static_cast<Table *>(activeWindow());
    QStringList selCols = srcTable->selectedColumns();
    if (selCols.count() < 3 && srcTable->numCols() >= 3) {
        selCols.clear();
        selCols << srcTable->colName(0) << srcTable->colName(1) << srcTable->colName(2);
    }
    if (selCols.count() < 3) {
        if (!isNonInteractiveContext(this)) {
            SafeModal::warning(this, tr("Plot error"),
                                 tr("Please select three columns (A, B, C) for a Ternary plot!"));
        }
        return;
    }

    const int colA = srcTable->colIndex(selCols[0]);
    const int colB = srcTable->colIndex(selCols[1]);
    const int colC = srcTable->colIndex(selCols[2]);
    if (colA < 0 || colB < 0 || colC < 0)
        return;

    QVector<QPointF> ternaryPts;
    for (int r : plotRows(srcTable)) {
        const double a = plotCellValue(srcTable, r, colA);
        const double b = plotCellValue(srcTable, r, colB);
        const double c = plotCellValue(srcTable, r, colC);
        if (std::isfinite(a) && std::isfinite(b) && std::isfinite(c) && (a + b + c) != 0.0) {
            ternaryPts.append(Graph::ternaryToCartesian(a, b, c));
        }
    }

    if (ternaryPts.isEmpty()) {
        if (!isNonInteractiveContext(this)) {
            SafeModal::warning(this, tr("Plot error"),
                                 tr("No valid ternary data rows (A + B + C != 0) found!"));
        }
        return;
    }

    QString ternTableName = generateUniqueName(srcTable->name() + "Ternary");
    Table *ternTable = newTable(ternTableName, ternaryPts.size(), 2);
    ternTable->setColName(0, "Ternary_X");
    ternTable->setColPlotDesignation(0, SciDAVis::X);
    ternTable->setColName(1, "Ternary_Y");
    ternTable->setColPlotDesignation(1, SciDAVis::Y);

    ScopedColumnFill fill(ternTable->columns());
    for (int i = 0; i < ternaryPts.size(); ++i) {
        ternTable->setCell(i, 0, ternaryPts[i].x());
        ternTable->setCell(i, 1, ternaryPts[i].y());
    }
    fill.finish();

    QStringList plotCols;
    plotCols << ternTable->colName(1);
    MultiLayer *ml = multilayerPlot(ternTable, plotCols, Graph::Scatter, 0, ternaryPts.size() - 1);
    if (!ml)
        return;

    Graph *g = ml->activeGraph();
    if (g) {
        g->setupTernaryPlot(srcTable->colLabel(colA), srcTable->colLabel(colB),
                            srcTable->colLabel(colC));
    }
    emit modified();
}

void ApplicationWindow::remove3DMatrixPlots(Matrix *m)
{
    if (!m)
        return;

    const bool nonInteractive = isNonInteractiveContext(this);
    if (!nonInteractive)
        QApplication::setOverrideCursor(QCursor(Qt::WaitCursor));

    QList<MyWidget *> windows = windowsList();
    for (MyWidget *hw : hiddenWindows) {
        if (hw && !windows.contains(hw))
            windows.append(hw);
    }
    for (MyWidget *ow : outWindows) {
        if (ow && !windows.contains(ow))
            windows.append(ow);
    }
    for (QMdiSubWindow *sw : d_workspace.subWindowList()) {
        if (MyWidget *mw = qobject_cast<MyWidget *>(sw)) {
            if (!windows.contains(mw))
                windows.append(mw);
        }
    }

    // the heat maps, contours and images of the matrix are kept with it (not deleted), so that
    // the matrix's return (Undo) puts them back in place with their look
    takeSpectrogramsOfRemovedMatrix(m, windows);

    for (MyWidget *w : windows) {
        if (!w)
            continue;
        if (w->inherits("Graph3D") && static_cast<Graph3D *>(w)->matrix() == m) {
            static_cast<Graph3D *>(w)->clearData();
        } else if (w->inherits("MultiLayer")) {
            QWidgetList graphsList = static_cast<MultiLayer *>(w)->graphPtrs();
            for (int j = 0; j < graphsList.count(); j++) {
                Graph *g = static_cast<Graph *>(graphsList.at(j));
                if (!g)
                    continue;
                bool removedAny = false;
                // a spectrogram on the plot that is not one of the layer's curves
                if (Plot *pw = g->plotWidget()) {
                    const QwtPlotItemList directItems = pw->itemList();
                    for (QwtPlotItem *it : directItems) {
                        if (Spectrogram *sp = dynamic_cast<Spectrogram *>(it)) {
                            if (sp->matrix() == m) {
                                sp->detach();
                                delete sp;
                                removedAny = true;
                            }
                        }
                    }
                }
                if (removedAny)
                    g->replot();
            }
        }
    }
    if (!nonInteractive)
        QApplication::restoreOverrideCursor();
}

void ApplicationWindow::updateMatrixPlots(MyWidget *window)
{
    Matrix *m = (Matrix *)window;
    if (!m)
        return;

    QApplication::setOverrideCursor(QCursor(Qt::WaitCursor));

    QList<MyWidget *> windows = windowsList();
    foreach (MyWidget *w, windows) {
        if (w->inherits("Graph3D") && ((Graph3D *)w)->matrix() == m)
            ((Graph3D *)w)->updateMatrixData(m);
        else if (w->inherits("MultiLayer")) {
            QWidgetList graphsList = ((MultiLayer *)w)->graphPtrs();
            for (int j = 0; j < (int)graphsList.count(); j++) {
                Graph *g = (Graph *)graphsList.at(j);
                for (int i = 0; i < g->curves(); i++) {
                    if (auto *sp = dynamic_cast<Spectrogram *>(g->plotItem(i))) {
                        if (sp->matrix() == m)
                            sp->updateData(m);
                    }
                }
            }
        }
    }

    QApplication::restoreOverrideCursor();
}

void ApplicationWindow::add3DData()
{
    if (isNonInteractiveContext(this))
        return;
    if (tableWindows().count() <= 0) {
        SafeModal::warning(this, tr("Warning"),
                             tr("<h4>There are no tables available in this project.</h4>"
                                "<p><h4>Please create a table and try again!</h4>"));
        return;
    }

    // TODO: string list -> Column * list
    QStringList zColumns = columnsList(SciDAVis::Z);
    if ((int)zColumns.count() <= 0) {
        SafeModal::critical(this, tr("Warning"),
                              tr("There are no available columns with plot designation set to Z!"));
        return;
    }

    DataSetDialog *ad = new DataSetDialog(tr("Column") + " : ", this);
    ad->setAttribute(Qt::WA_DeleteOnClose);
    connect(ad, SIGNAL(options(const QString &)), this, SLOT(insertNew3DData(const QString &)));
    ad->setWindowTitle(tr("Choose data set"));
    ad->setCurveNames(zColumns);
    ad->exec();
}

void ApplicationWindow::change3DData()
{
    if (isNonInteractiveContext(this))
        return;
    DataSetDialog *ad = new DataSetDialog(tr("Column") + " : ", this);
    ad->setAttribute(Qt::WA_DeleteOnClose);
    connect(ad, SIGNAL(options(const QString &)), this, SLOT(change3DData(const QString &)));

    ad->setWindowTitle(tr("Choose data set"));
    // TODO: string list -> Column * list
    ad->setCurveNames(columnsList(SciDAVis::Z));
    ad->exec();
}

void ApplicationWindow::change3DMatrix()
{
    if (isNonInteractiveContext(this))
        return;
    DataSetDialog *ad = new DataSetDialog(tr("Matrix") + " : ", this);
    ad->setAttribute(Qt::WA_DeleteOnClose);
    connect(ad, SIGNAL(options(const QString &)), this, SLOT(change3DMatrix(const QString &)));

    ad->setWindowTitle(tr("Choose matrix to plot"));
    ad->setCurveNames(matrixNames());

    Graph3D *g = qobject_cast<Graph3D *>(d_workspace.activeSubWindow());
    if (g && g->matrix())
        ad->setCurentDataSet(g->matrix()->name());
    ad->exec();
}

void ApplicationWindow::change3DMatrix(const QString &matrix_name)
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D")) {
        Graph3D *g = (Graph3D *)d_workspace.activeSubWindow();
        Matrix *m = matrix(matrix_name);
        if (m && g)
            g->changeMatrix(m);

        emit modified();
    }
}

void ApplicationWindow::add3DMatrixPlot()
{
    if (isNonInteractiveContext(this))
        return;
    QStringList matrices = matrixNames();
    if ((int)matrices.count() <= 0) {
        SafeModal::warning(this, tr("Warning"),
                             tr("<h4>There are no matrices available in this project.</h4>"
                                "<p><h4>Please create a matrix and try again!</h4>"));
        return;
    }

    DataSetDialog *ad = new DataSetDialog(tr("Matrix") + " :", this);
    ad->setAttribute(Qt::WA_DeleteOnClose);
    connect(ad, SIGNAL(options(const QString &)), this, SLOT(insert3DMatrixPlot(const QString &)));

    ad->setWindowTitle(tr("Choose matrix to plot"));
    ad->setCurveNames(matrices);
    ad->exec();
}

void ApplicationWindow::insert3DMatrixPlot(const QString &matrix_name)
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D")) {
        ((Graph3D *)d_workspace.activeSubWindow())->addMatrixData(matrix(matrix_name));
        emit modified();
    }
}

void ApplicationWindow::insertNew3DData(const QString &colName)
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D")) {
        ((Graph3D *)d_workspace.activeSubWindow())->insertNewData(table(colName), colName);
        emit modified();
    }
}

void ApplicationWindow::change3DData(const QString &colName)
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D")) {
        ((Graph3D *)d_workspace.activeSubWindow())->changeDataColumn(table(colName), colName);
        emit modified();
    }
}

void ApplicationWindow::editSurfacePlot()
{
    if (isNonInteractiveContext(this))
        return;
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D")) {
        Graph3D *g = (Graph3D *)d_workspace.activeSubWindow();

        SurfaceDialog *sd = new SurfaceDialog(this);
        sd->setAttribute(Qt::WA_DeleteOnClose);
        connect(sd,
                SIGNAL(options(const QString &, double, double, double, double, double, double)), g,
                SLOT(insertFunction(const QString &, double, double, double, double, double,
                                    double)));
        connect(sd, SIGNAL(clearFunctionsList()), this, SLOT(clearSurfaceFunctionsList()));

        sd->insertFunctionsList(surfaceFunc);
        if (g->hasData()) {
            sd->setFunction(g->formula());
            sd->setLimits(g->xStart(), g->xStop(), g->yStart(), g->yStop(), g->zStart(),
                          g->zStop());
        }
        sd->exec();
    }
}

void ApplicationWindow::newSurfacePlot()
{
    if (isNonInteractiveContext(this))
        return;
    SurfaceDialog *sd = new SurfaceDialog(this);
    sd->setAttribute(Qt::WA_DeleteOnClose);
    connect(sd, SIGNAL(options(const QString &, double, double, double, double, double, double)),
            this, SLOT(newPlot3D(const QString &, double, double, double, double, double, double)));
    connect(sd, SIGNAL(clearFunctionsList()), this, SLOT(clearSurfaceFunctionsList()));

    sd->insertFunctionsList(surfaceFunc);
    sd->exec();
}

Graph3D *ApplicationWindow::newPlot3D(const QString &formula, double xl, double xr, double yl,
                                      double yr, double zl, double zr)
{
    QString label = generateUniqueName(defaultGraphBaseName());

    Graph3D *plot = new Graph3D("", &d_workspace, 0);
    plot->setAttribute(Qt::WA_DeleteOnClose);
    plot->addFunction(formula, xl, xr, yl, yr, zl, zr);
    plot->resize(500, 400);
    plot->setWindowTitle(label);
    plot->setName(label);
    customPlot3D(plot);
    plot->update();

    initPlot3D(plot);

    emit modified();
    return plot;
}

void ApplicationWindow::updateSurfaceFuncList(const QString &s)
{
    surfaceFunc.removeAll(s);
    surfaceFunc.push_front(s);
    while ((int)surfaceFunc.size() > 10)
        surfaceFunc.pop_back();
}

Graph3D *ApplicationWindow::newPlot3D(const QString &caption, const QString &formula, double xl,
                                      double xr, double yl, double yr, double zl, double zr)
{
    Graph3D *plot = new Graph3D("", &d_workspace, 0);
    plot->setAttribute(Qt::WA_DeleteOnClose);
    plot->addFunction(formula, xl, xr, yl, yr, zl, zr);
    plot->update();

    QString label = caption;
    while (alreadyUsedName(label))
        label = generateUniqueName(defaultGraphBaseName());

    plot->setWindowTitle(label);
    plot->setName(label);
    initPlot3D(plot);
    return plot;
}

Graph3D *ApplicationWindow::dataPlot3D(Table *table, const QString &colName)
{
    QApplication::setOverrideCursor(QCursor(Qt::WaitCursor));

    QString label = generateUniqueName(defaultGraphBaseName());
    Graph3D *plot = new Graph3D("", &d_workspace, 0);
    plot->setAttribute(Qt::WA_DeleteOnClose);
    plot->addData(table, colName);
    plot->resize(500, 400);
    plot->setWindowTitle(label);
    plot->setName(label);

    customPlot3D(plot);
    plot->update();
    initPlot3D(plot);

    emit modified();
    QApplication::restoreOverrideCursor();
    return plot;
}

namespace {
static int resolvePlot3DColIndex(Table *w, const QString &token)
{
    if (!w || token.isEmpty())
        return -1;
    if (!w->name().isEmpty() && token.startsWith(w->name() + QLatin1Char('_'))) {
        const int idx = w->colIndex(token.mid(w->name().length() + 1));
        if (idx >= 0 && idx < w->numCols())
            return idx;
    }
    const int idx = w->colIndex(token);
    return (idx >= 0 && idx < w->numCols()) ? idx : -1;
}
} // namespace

Graph3D *ApplicationWindow::dataPlot3D(const QString &caption, const QString &formula, double xl,
                                       double xr, double yl, double yr, double zl, double zr)
{
    const int sepXY = formula.indexOf(QLatin1String("(X),"));
    if (sepXY <= 0)
        return 0;

    const QString xToken = formula.left(sepXY).trimmed();
    QString yToken = formula.mid(sepXY + 4).trimmed();
    if (yToken.endsWith(QLatin1String("(Y)")))
        yToken.chop(3);
    yToken = yToken.trimmed();

    Table *w = table(xToken);
    if (!w && !yToken.isEmpty())
        w = table(yToken);
    if (!w)
        return 0;

    const int xIdx = resolvePlot3DColIndex(w, xToken);
    const int yIdx = resolvePlot3DColIndex(w, yToken);
    if (xIdx < 0 || yIdx < 0)
        return 0;

    Graph3D *plot = new Graph3D("", &d_workspace, 0);
    plot->setAttribute(Qt::WA_DeleteOnClose);
    plot->addData(w, w->colName(xIdx), w->colName(yIdx), xl, xr, yl, yr, zl, zr);
    plot->update();

    QString label = caption;
    while (alreadyUsedName(label))
        label = generateUniqueName(defaultGraphBaseName());

    plot->setWindowTitle(label);
    plot->setName(label);
    initPlot3D(plot);

    return plot;
}

Graph3D *ApplicationWindow::newPlot3D()
{
    QApplication::setOverrideCursor(QCursor(Qt::WaitCursor));

    QString label = generateUniqueName(defaultGraphBaseName());

    Graph3D *plot = new Graph3D("", &d_workspace, 0);
    plot->setAttribute(Qt::WA_DeleteOnClose);
    plot->resize(500, 400);
    plot->setWindowTitle(label);
    plot->setName(label);

    customPlot3D(plot);
    initPlot3D(plot);

    emit modified();
    QApplication::restoreOverrideCursor();
    return plot;
}

Graph3D *ApplicationWindow::dataPlotXYZ(Table *table, const QString &zColName, int type)
{
    if (!table)
        return 0;
    int zCol = table->colIndex(zColName);
    if (zCol < 0 || zCol >= table->numCols())
        return 0;
    int yCol = table->colY(zCol);
    int xCol = table->colX(zCol);
    return dataPlotXYZ(table, xCol, yCol, zCol, type);
}

Graph3D *ApplicationWindow::dataPlotXYZ(Table *table, int xCol, int yCol, int zCol, int type)
{
    if (!table)
        return 0;
    if (xCol < 0 || xCol >= table->numCols() || yCol < 0 || yCol >= table->numCols()
        || zCol < 0 || zCol >= table->numCols())
        return 0;

    QApplication::setOverrideCursor(QCursor(Qt::WaitCursor));

    QString label = generateUniqueName(defaultGraphBaseName());

    Graph3D *plot = new Graph3D("", &d_workspace, 0);
    plot->setAttribute(Qt::WA_DeleteOnClose);
    plot->addData(table, xCol, yCol, zCol, type);
    plot->resize(500, 400);
    plot->setWindowTitle(label);
    plot->setName(label);

    customPlot3D(plot);
    if (type == Graph3D::Trajectory)
        plot->showColorLegend(false);
    plot->update();
    initPlot3D(plot);

    emit modified();
    QApplication::restoreOverrideCursor();
    return plot;
}

Graph3D *ApplicationWindow::dataPlotXYZ(const QString &caption, const QString &formula, double xl,
                                        double xr, double yl, double yr, double zl, double zr)
{
    const int sepXY = formula.indexOf(QLatin1String("(X),"));
    const int sepYZ = (sepXY >= 0) ? formula.indexOf(QLatin1String("(Y),"), sepXY + 4) : -1;
    if (sepXY <= 0 || sepYZ <= sepXY + 4)
        return 0;

    const QString xToken = formula.left(sepXY).trimmed();
    const QString yToken = formula.mid(sepXY + 4, sepYZ - (sepXY + 4)).trimmed();
    QString zToken = formula.mid(sepYZ + 4).trimmed();
    if (zToken.endsWith(QLatin1String("(Z)")))
        zToken.chop(3);
    zToken = zToken.trimmed();

    Table *w = table(xToken);
    if (!w && !yToken.isEmpty())
        w = table(yToken);
    if (!w && !zToken.isEmpty())
        w = table(zToken);
    if (!w)
        return 0;

    const int xCol = resolvePlot3DColIndex(w, xToken);
    const int yCol = resolvePlot3DColIndex(w, yToken);
    const int zCol = resolvePlot3DColIndex(w, zToken);
    if (xCol < 0 || yCol < 0 || zCol < 0)
        return 0;

    Graph3D *plot = new Graph3D("", &d_workspace, 0);
    plot->setAttribute(Qt::WA_DeleteOnClose);
    plot->addData(w, xCol, yCol, zCol, xl, xr, yl, yr, zl, zr);
    plot->update();

    QString label = caption;
    while (alreadyUsedName(label))
        label = generateUniqueName(defaultGraphBaseName());

    plot->setWindowTitle(label);
    plot->setName(label);
    initPlot3D(plot);
    return plot;
}

void ApplicationWindow::customPlot3D(Graph3D *plot)
{
    plot->setDataColors(QColor(COLORVALUE(plot3DColors[4])), QColor(COLORVALUE(plot3DColors[0])));
    plot->updateColors(QColor(COLORVALUE(plot3DColors[2])), QColor(COLORVALUE(plot3DColors[6])),
                       QColor(COLORVALUE(plot3DColors[5])), QColor(COLORVALUE(plot3DColors[1])),
                       QColor(COLORVALUE(plot3DColors[7])), QColor(COLORVALUE(plot3DColors[3])));

    plot->setResolution(plot3DResolution);
    plot->showColorLegend(showPlot3DLegend);
    plot->setSmoothMesh(smooth3DMesh);
    plot->setOrtho(orthogonal3DPlots);
    if (showPlot3DProjection)
        plot->setFloorData();

    plot->setNumbersFont(plot3DNumbersFont);
    plot->setXAxisLabelFont(plot3DAxesFont);
    plot->setYAxisLabelFont(plot3DAxesFont);
    plot->setZAxisLabelFont(plot3DAxesFont);
    plot->setTitleFont(plot3DTitleFont);
}

void ApplicationWindow::initPlot3D(Graph3D *plot)
{
    d_workspace.addSubWindow(plot);
    current_folder->addWindow(plot);
    plot->setFolder(current_folder);
    plot->setAutoscale(autoscale3DPlots);
    connectSurfacePlot(plot);

    plot->setWindowIcon(IconLoader::load("plot-3d-ribbon"));
    if (isOriginProUiStyle()) {
        arrangeOriginProSubWindow(plot, true, true);
        plot->setProperty("_tg_origin_framed", true);
    } else if (isTabbedWorkspaceView())
        plot->showMaximized();
    else
        plot->show();
    plot->setFocus();

    addListViewItem(plot);

    if (!graph_3D_tools->isEnabled())
        graph_3D_tools->setEnabled(true);

    customMenu(plot);
    customToolBars(plot);
}

void ApplicationWindow::polishGraph(Graph *g, int style)
{
    // E1: bar charts and histograms keep the configured (inward) tick direction like every
    // other plot type; they are no longer forced to outward ticks.
    if (style == Graph::HorizontalBars) {
        // 横棒では下軸に Y の値、左軸に X（分類）が来る。旧 SciDAVis の setAxisTitle は
        // 0=下・1=左の番号付けだったが、今の Graph::setAxisTitle は QwtPlot の軸番号
        // （0=yLeft・1=yRight）を取るので、名前で指定する。数字のままだと右軸に仮の題
        // 「X Axis Title」が付き、開き直すと消えていた。
        g->setAxisTitle(QwtPlot::xBottom, tr("Y Axis Title"));
        g->setAxisTitle(QwtPlot::yLeft, tr("X Axis Title"));
    }
    // E1: apply the "preset for new graphs" (default ISIJ 85 mm) once the graph window has been
    // fully built. Pie, ternary and polar plots are skipped inside the request.
    if (g)
        MultiLayer::requestNewGraphStylePreset(g);
}

MultiLayer *ApplicationWindow::multilayerPlot(const QString &caption)
{
    MultiLayer *ml = new MultiLayer("", &d_workspace, 0);
    ml->setAttribute(Qt::WA_DeleteOnClose);
    QString label = caption;
    initMultilayerPlot(ml, label.replace(QRegExp("_"), "-"));
    return ml;
}

MultiLayer *ApplicationWindow::newGraph(const QString &caption)
{
    const QString baseCap =
            (caption.isEmpty() || (isOriginProUiStyle() && caption == tr("Graph")))
            ? defaultGraphBaseName()
            : caption;
    MultiLayer *ml = multilayerPlot(generateUniqueName(baseCap));
    if (ml) {
        Graph *g = ml->addLayer();
        setPreferences(g);
        g->newLegend();
        g->setAutoscaleFonts(false);
        g->setIgnoreResizeEvents(false);
        ml->arrangeLayers(false, false);
        g->setAutoscaleFonts(autoScaleFonts); // restore user defined fonts behaviour
        g->setIgnoreResizeEvents(!autoResizeLayers);
        finalizeLastGraphSettings(ml);
        if (isOriginProUiStyle()) {
            arrangeOriginProSubWindow(ml, true, true);
            ml->setProperty("_tg_origin_framed", true);
        }
        customMenu(ml);
    }
    return ml;
}

static void disambiguateMultiTableLegendLabels(Graph *ag)
{
    if (!ag || ag->isPiePlot() || ag->isTernaryPlot() || !ag->legend())
        return;

    ApplicationWindow *ownerApp = nullptr;
    for (QWidget *p = ag; p != nullptr; p = p->parentWidget()) {
        if (ApplicationWindow *aw = qobject_cast<ApplicationWindow *>(p)) {
            ownerApp = aw;
            break;
        }
        if (ApplicationWindow *aw = qobject_cast<ApplicationWindow *>(p->window())) {
            ownerApp = aw;
            break;
        }
    }
    WorkbookManager *wm = ownerApp ? WorkbookManager::existing(ownerApp) : nullptr;

    auto tableDisplayLabel = [wm](Table *t) -> QString {
        if (!t)
            return QString();
        if (wm) {
            const QString shLbl = wm->sheetDisplayLabel(t).trimmed();
            if (!shLbl.isEmpty())
                return shLbl;
        }
        const QString wl = t->windowLabel().trimmed();
        if (!wl.isEmpty() && wl.length() <= 28 && !wl.contains(QLatin1Char('/'))
            && !wl.contains(QLatin1Char('\\')) && !wl.contains(QLatin1Char(';'))
            && !wl.contains(QLatin1Char('['))) {
            return wl;
        }
        return t->name();
    };

    QSet<Table *> distinctTables;
    for (int ci = 0; ci < ag->curves(); ++ci) {
        if (ag->curveType(ci) == Graph::ErrorBars)
            continue;
        DataCurve *dc = dynamic_cast<DataCurve *>(ag->curve(ci));
        if (dc && dc->table() && dc->testItemAttribute(QwtPlotItem::Legend))
            distinctTables.insert(dc->table());
    }
    if (distinctTables.size() < 2)
        return;

    Legend *leg = ag->legend();
    QStringList lines = leg->text().split(QLatin1Char('\n'));
    struct EntryRef {
        int lineIdx = -1;
        int curveIdx = -1;
        Table *table = nullptr;
        QString label;
    };
    QVector<EntryRef> entries;
    for (int li = 0; li < lines.size(); ++li) {
        const QString &ln = lines.at(li);
        if (!ln.startsWith(QLatin1String("\\c{")))
            continue;
        const int closeBrace = ln.indexOf(QLatin1Char('}'), 3);
        if (closeBrace < 4)
            continue;
        bool ok = false;
        const int oneBased = ln.mid(3, closeBrace - 3).toInt(&ok);
        const int ci = oneBased - 1;
        if (!ok || ci < 0 || ci >= ag->curves() || ag->curveType(ci) == Graph::ErrorBars)
            continue;
        DataCurve *dc = dynamic_cast<DataCurve *>(ag->curve(ci));
        if (!dc || !dc->table())
            continue;
        const QString curLbl = ln.mid(closeBrace + 1).trimmed();
        if (curLbl.isEmpty())
            continue;
        // Only disambiguate automatic column-based labels (leave user-typed custom text intact)
        if (!ag->curveCustomLabel(ci).isEmpty())
            continue;
        const QString autoLbl = ag->columnCurveLabel(ci).trimmed();
        Column *yc = dc->table()->column(dc->table()->colIndex(dc->yColumnName()));
        const QString shortLbl = yc ? yc->name().trimmed() : QString();
        const QString longLbl = yc ? yc->longName().trimmed() : QString();
        if (curLbl != autoLbl && curLbl != shortLbl && curLbl != longLbl
            && curLbl != dc->yColumnName().trimmed()) {
            continue;
        }
        entries.append(EntryRef{ li, ci, dc->table(), curLbl });
    }
    if (entries.size() < 2)
        return;

    QHash<QString, QVector<int>> groups;
    for (int idx = 0; idx < entries.size(); ++idx)
        groups[entries.at(idx).label.toLower()].append(idx);

    bool changed = false;
    for (auto it = groups.constBegin(); it != groups.constEnd(); ++it) {
        const QVector<int> &idxs = it.value();
        if (idxs.size() < 2)
            continue;
        QSet<Table *> grpTables;
        for (int idx : idxs)
            grpTables.insert(entries.at(idx).table);
        if (grpTables.size() < 2)
            continue;

        // Check if display labels themselves collide (e.g. Sheet1 in Book1 vs Sheet1 in Book2)
        QSet<QString> dispSet;
        bool dispCollision = false;
        for (int idx : idxs) {
            const QString d = tableDisplayLabel(entries.at(idx).table).toLower();
            if (dispSet.contains(d))
                dispCollision = true;
            dispSet.insert(d);
        }

        for (int idx : idxs) {
            const EntryRef &er = entries.at(idx);
            const QString tblDisp =
                    dispCollision ? er.table->name() : tableDisplayLabel(er.table);
            if (tblDisp.isEmpty() || er.label.contains(tblDisp, Qt::CaseInsensitive))
                continue;
            const QString updated =
                    QStringLiteral("\\c{%1}%2 (%3)").arg(er.curveIdx + 1).arg(tblDisp, er.label);
            if (lines[er.lineIdx] != updated) {
                lines[er.lineIdx] = updated;
                changed = true;
            }
        }
    }
    if (changed) {
        leg->setText(lines.join(QLatin1Char('\n')));
        ag->replot();
    }
}

namespace ApplicationWindowInternal {
void applyWorksheetMetadataToGraph(Graph *ag, Table *fallbackTable,
                                   const QStringList &fallbackCols, int style)
{
    Q_UNUSED(fallbackTable);
    Q_UNUSED(fallbackCols);
    Q_UNUSED(style);
    if (!ag || ag->isPiePlot() || ag->isTernaryPlot())
        return;

    ag->refreshAutoAxisTitlesFromColumns();
    if (ag->legend())
        ag->reconstructLegend();
    disambiguateMultiTableLegendLabels(ag);
    ag->updatePlot();

    // Auto-apply categorical X tick labels ONLY when the plotted X column itself is
    // ColumnMode::Text (never override a resolved numeric/date X column with an unrelated
    // firstXCol() text column on the same worksheet).
    if (style != Graph::Box && style != Graph::Histogram) {
        bool hasResolvedCurveX = false;
        Column *textXCol = nullptr;
        Table *textXTbl = nullptr;
        for (int i = 0; i < ag->curves(); ++i) {
            if (ag->curveType(i) == Graph::ErrorBars)
                continue;
            if (DataCurve *dc = dynamic_cast<DataCurve *>(ag->curve(i))) {
                Table *ct = dc->table();
                if (!ct)
                    continue;
                int xIdx = ct->colIndex(dc->xColumnName());
                if (xIdx < 0 && !ct->name().isEmpty()) {
                    const QString prefix = ct->name() + QLatin1Char('_');
                    if (dc->xColumnName().startsWith(prefix))
                        xIdx = ct->colIndex(dc->xColumnName().mid(prefix.size()));
                }
                if (xIdx >= 0) {
                    if (Column *xc = ct->column(xIdx)) {
                        hasResolvedCurveX = true;
                        if (xc->columnMode() == SciDAVis::ColumnMode::Text
                            && !dc->numbersInText()) {
                            textXCol = xc;
                            textXTbl = ct;
                            break;
                        }
                    }
                }
            }
        }
        if (!hasResolvedCurveX && !textXCol && fallbackTable) {
            const int fxIdx = fallbackTable->firstXCol();
            if (fxIdx >= 0) {
                Column *xc = fallbackTable->column(fxIdx);
                if (xc && xc->columnMode() == SciDAVis::ColumnMode::Text) {
                    textXCol = xc;
                    textXTbl = fallbackTable;
                }
            }
        }
        if (textXCol && textXTbl) {
            int lastValid = -1;
            const int nRows = textXCol->rowCount();
            for (int r = 0; r < nRows; ++r) {
                if (!textXCol->isInvalid(r) && !textXCol->textAt(r).trimmed().isEmpty())
                    lastValid = r;
            }
            if (lastValid >= 0) {
                QStringList catLabels;
                catLabels.reserve(lastValid + 1);
                for (int r = 0; r <= lastValid; ++r)
                    catLabels.append(textXCol->textAt(r).trimmed());
                const int catAxis =
                        (style == Graph::HorizontalBars) ? QwtPlot::yLeft : QwtPlot::xBottom;
                ag->setLabelsTextFormat(catAxis, textXCol, 0, lastValid);
                ag->setCategoryLabels(catAxis, catLabels);
                ag->replot();
            }
        }
    }

    if ((style == Graph::VerticalBars || style == Graph::HorizontalBars
         || style == Graph::Histogram)
        && ag->legend()) {
        ag->placeLegendAnchor(Graph::LegendAutoAvoidData);
    }
}

QString columnsLeftOutMessage(const Graph *g, Table *t, const QStringList &cols)
{
    const QStringList left = g ? g->columnsWithoutCurve(t, cols) : QStringList();
    return left.isEmpty() ? QString()
                          : ApplicationWindow::tr("Left out, because the column has no points to draw: %1")
                                    .arg(left.join(QStringLiteral(", ")));
}
} // namespace ApplicationWindowInternal

static void finalizePieGraphLegendAndLayout(Graph *ag, Table *w, const QStringList &colList,
                                            int startRow = 0, int endRow = -1)
{
    if (!ag || !ag->isPiePlot() || !ag->legend())
        return;

    const QString existingLeg = ag->legend()->text();
    if (!existingLeg.contains(QLatin1Char('%')) && w && !colList.isEmpty()) {
        const int ycol = w->colIndex(colList.first());
        Column *yColPtr = (ycol >= 0) ? w->column(ycol) : nullptr;
        if (yColPtr) {
            const int rStart = qMax(0, startRow);
            const int rEnd = (endRow < 0 || endRow >= yColPtr->rowCount())
                    ? (yColPtr->rowCount() - 1)
                    : endRow;
            int labelCol = -1;
            for (int c = 0; c < w->numCols(); ++c) {
                if (c == ycol || !w->column(c))
                    continue;
                if (w->column(c)->columnMode() == SciDAVis::ColumnMode::Text
                    || w->colPlotDesignation(c) == SciDAVis::X) {
                    labelCol = c;
                    break;
                }
            }
            Column *lblColPtr = (labelCol >= 0) ? w->column(labelCol) : nullptr;
            const auto yColType = yColPtr->columnMode();

            QVector<double> vals;
            QStringList names;
            double sum = 0.0;
            for (int r = rStart; r <= rEnd && r < yColPtr->rowCount(); ++r) {
                if (yColPtr->isInvalid(r) || yColPtr->isMasked(r))
                    continue;
                double val = 0.0;
                if (yColType == SciDAVis::ColumnMode::Text) {
                    if (!Table::numberInText(yColPtr->textAt(r), val))
                        continue;
                } else {
                    val = yColPtr->valueAt(r);
                }
                if (!std::isfinite(val) || val <= 0.0)
                    continue;
                vals.append(val);
                sum += val;
                QString sLbl;
                if (lblColPtr && r < lblColPtr->rowCount() && !lblColPtr->isInvalid(r)) {
                    sLbl = (lblColPtr->columnMode() == SciDAVis::ColumnMode::Text)
                            ? lblColPtr->textAt(r).trimmed()
                            : QLocale::c().toString(lblColPtr->valueAt(r), 'g', 6);
                }
                if (sLbl.isEmpty())
                    sLbl = QString::number(vals.size());
                names.append(sLbl);
            }
            if (!vals.isEmpty() && sum > 0.0 && std::isfinite(sum)) {
                QStringList lines;
                lines.reserve(vals.size());
                for (int i = 0; i < vals.size(); ++i) {
                    const double pct = (vals[i] / sum) * 100.0;
                    lines.append(QStringLiteral("\\p{%1} %2 (%3%)")
                                         .arg(i + 1)
                                         .arg(names[i], QLocale::c().toString(pct, 'f', 1)));
                }
                ag->legend()->setText(lines.join(QLatin1Char('\n')));
            }
        }
    }

    ag->placeLegendAnchor(Graph::LegendTopCenter, nullptr, 6);
    ag->replot();
}

MultiLayer *ApplicationWindow::multilayerPlot(Table *w, const QStringList &colList, int style,
                                              int startRow, int endRow,
                                              const QString &xColName, bool numbersInText)
{ // used when plotting selected columns
    QApplication::setOverrideCursor(QCursor(Qt::WaitCursor));

    MultiLayer *g = new MultiLayer("", &d_workspace, 0);
    g->setAttribute(Qt::WA_DeleteOnClose);

    initMultilayerPlot(g, generateUniqueName(defaultGraphBaseName()));

    Graph *ag = g->addLayer();
    if (!ag)
        return 0;

    setPreferences(ag);
    ag->insertCurvesList(w, colList, style, defaultCurveLineWidth, defaultSymbolSize, startRow,
                         endRow, xColName, numbersInText);

    polishGraph(ag, style);
    ag->newLegend();
    applyWorksheetMetadataToGraph(ag, w, colList, style);
    g->arrangeLayers(false, false);
    if (style == Graph::Pie || ag->isPiePlot())
        finalizePieGraphLegendAndLayout(ag, w, colList, startRow, endRow);
    else if (!ag->isTernaryPlot() && !ag->isPolarPlot())
        finalizeLastGraphSettings(g);
    g->applyPendingNewGraphStylePreset(); // E1: apply the new-graph preset now
    if ((style == Graph::VerticalBars || style == Graph::HorizontalBars) && ag->curves() > 1
        && ag->isBarLegendTooLarge()) {
        ag->setAutoScale(); // without the room the legend was given
        if (!ag->placeBarLegendOutside())
            ag->placeLegendAnchor(Graph::LegendAutoAvoidData);
    }
    if (isOriginProUiStyle()) {
        arrangeOriginProSubWindow(g, true, true);
        g->setProperty("_tg_origin_framed", true);
    }
    if (w)
        ToriUx::dismissPlotThisDataBar(w);
    customMenu(g);

    const bool pointsPerColumn = style != Graph::Pie && style != Graph::Histogram
            && style != Graph::VectXYXY && style != Graph::VectXYAM;
    const QString leftOut =
            pointsPerColumn ? columnsLeftOutMessage(ag, w, colList) : QString();
    if (!leftOut.isEmpty())
        showUxHint(leftOut);

    emit modified();
    QApplication::restoreOverrideCursor();
    if (w && startRow == w->firstSelectedRow(false) && endRow == w->lastSelectedRow(false))
        hintUnselectedRowsInPlot(w, leftOut);
    return g;
}

static void resolveSelectedRowRange(Table *t, int &startRow, int &endRow);

MultiLayer *ApplicationWindow::multilayerPlot(int c, int r, int style)
{ // used when plotting from the panel menu
    Table *w = qobject_cast<Table *>(activeWindow());
    if (!w)
        w = qobject_cast<Table *>(d_workspace.activeSubWindow());
    if (!w) {
        showUxHint(tr("Please open or select a worksheet before creating a plot."));
        return 0;
    }
    if (!validFor2DPlot(w, style))
        return 0;

    QStringList list;
    switch (style) {
    case Graph::Histogram:
    case Graph::Pie:
    case Graph::Box:
        list = w->selectedColumns();
        if (list.isEmpty())
            list = w->YColumns();
        if (list.isEmpty() && w->numCols() > 0)
            list << w->colName(w->numCols() - 1);
        break;
    default:
        list = w->selectedYColumns();
        if (list.isEmpty())
            list = w->YColumns();
        break;
    }

    int startRow = 0, endRow = 0;
    resolveSelectedRowRange(w, startRow, endRow);

    int curves = (int)list.count();
    if (r < 0)
        r = curves;

    MultiLayer *g = new MultiLayer("", &d_workspace, 0);
    g->setAttribute(Qt::WA_DeleteOnClose);

    initMultilayerPlot(g, generateUniqueName(defaultGraphBaseName()));

    int layers = c * r;
    if (curves < layers) {
        for (int i = 0; i < curves; i++) {
            Graph *ag = g->addLayer();
            if (ag) {
                setPreferences(ag);
                ag->insertCurvesList(w, QStringList(list[i]), style, defaultCurveLineWidth,
                                     defaultSymbolSize, startRow, endRow);
                ag->newLegend();
                ag->setAutoscaleFonts(false); // in order to avoid to small fonts
                ag->setIgnoreResizeEvents(false);
                polishGraph(ag, style);
                applyWorksheetMetadataToGraph(ag, w, QStringList(list[i]), style);
            }
        }
    } else {
        for (int i = 0; i < layers; i++) {
            Graph *ag = g->addLayer();
            if (ag) {
                QStringList lst;
                lst << list[i];
                setPreferences(ag);
                ag->insertCurvesList(w, lst, style, defaultCurveLineWidth, defaultSymbolSize,
                                     startRow, endRow);
                ag->newLegend();
                ag->setAutoscaleFonts(false); // in order to avoid to small fonts
                ag->setIgnoreResizeEvents(false);
                polishGraph(ag, style);
                applyWorksheetMetadataToGraph(ag, w, lst, style);
            }
        }
    }
    g->setRows(r);
    g->setCols(c);
    g->arrangeLayers(false, false);
    QWidgetList lst = g->graphPtrs();
    for (int li = 0; li < lst.size(); ++li) {
        Graph *ag = static_cast<Graph *>(lst.at(li));
        ag->setAutoscaleFonts(autoScaleFonts); // restore user defined fonts behaviour
        ag->setIgnoreResizeEvents(!autoResizeLayers);
        if (style == Graph::Pie || ag->isPiePlot()) {
            const QStringList pieCol =
                    (li < list.size()) ? (QStringList() << list.at(li)) : QStringList();
            finalizePieGraphLegendAndLayout(ag, w, pieCol, startRow, endRow);
        }
    }
    // E1: apply the new-graph preset now. It gives the page its size and lays out the panels; a
    // page without a preset must be large enough to read on the screen.
    if (!g->applyPendingNewGraphStylePreset() && g->layers() >= 2) {
        const int effCols = qMax(1, c);
        const int effRows = qMax(1, qMax(r, (g->layers() + effCols - 1) / effCols));
        const int targetW = (effCols >= 2) ? qBound(960, effCols * 500 + 80, 1440) : 700;
        const int targetH = (effRows >= 2) ? qBound(760, effRows * 360 + 90, 1500) : 540;
        double curW = g->pageWidthPhysical();
        double curH = g->pageHeightPhysical();
        switch (g->pageUnit()) {
        case MultiLayer::UnitMm:
            curW *= 96.0 / 25.4;
            curH *= 96.0 / 25.4;
            break;
        case MultiLayer::UnitCm:
            curW *= 96.0 / 2.54;
            curH *= 96.0 / 2.54;
            break;
        case MultiLayer::UnitInch:
            curW *= 96.0;
            curH *= 96.0;
            break;
        case MultiLayer::UnitPx:
        default:
            break;
        }
        if (curW < targetW || curH < targetH) {
            const double nextW = qMax(curW, double(targetW));
            const double nextH = qMax(curH, double(targetH));
            if (g->pageUnit() == MultiLayer::UnitMm) {
                g->setPageSizePhysical(nextW * 25.4 / 96.0, nextH * 25.4 / 96.0,
                                       MultiLayer::UnitMm, g->pageDpi());
            } else {
                g->setPageSizePhysical(nextW, nextH, MultiLayer::UnitPx, 96);
            }
        }

        const double maxTickPt = (effRows >= 3) ? 10.0 : 12.0;
        const QWidgetList panelGraphs = g->graphPtrs();
        QVector<bool> savedAutoScale(panelGraphs.size(), false);
        for (int li = 0; li < panelGraphs.size(); ++li) {
            Graph *ag = static_cast<Graph *>(panelGraphs.at(li));
            if (!ag)
                continue;
            savedAutoScale[li] = ag->autoscaleFonts();
            ag->setAutoscaleFonts(false);
        }
        {
            LayoutPageGrowthScope growthGuard(g);
            g->arrangeLayers(false, false);
        }
        for (int li = 0; li < panelGraphs.size(); ++li) {
            Graph *ag = static_cast<Graph *>(panelGraphs.at(li));
            if (!ag)
                continue;
            const QFont tickF = ag->axisFont(QwtPlot::xBottom);
            double tickPt = tickF.pointSizeF();
            if (tickPt <= 0.0)
                tickPt = (tickF.pointSize() > 0) ? double(tickF.pointSize()) : 10.0;
            if (tickPt > maxTickPt)
                ag->scaleFonts(qBound(0.42, maxTickPt / tickPt, 0.90));
            ag->setAutoscaleFonts(savedAutoScale[li]);
            if (ag->legend())
                ag->placeLegendAnchor(Graph::LegendAutoAvoidData, nullptr, 10);
        }
    }
    if (isOriginProUiStyle()) {
        arrangeOriginProSubWindow(g, true, true);
        g->setProperty("_tg_origin_framed", true);
    }
    if (g->layers() >= 2 && g->fitPageZoomFactor() < 1.0)
        g->fitPageZoomToViewport();
    if (w)
        ToriUx::dismissPlotThisDataBar(w);
    customMenu(g);
    activateSubWindow(g);
    emit modified();
    hintUnselectedRowsInPlot(w);
    return g;
}

MultiLayer *ApplicationWindow::multilayerPlot(const QStringList &colList)
{ // used when plotting from wizard
    QApplication::setOverrideCursor(QCursor(Qt::WaitCursor));
    MultiLayer *g = new MultiLayer("", &d_workspace, 0);
    g->setAttribute(Qt::WA_DeleteOnClose);

    initMultilayerPlot(g, generateUniqueName(defaultGraphBaseName()));

    Graph *ag = g->addLayer();
    setPreferences(ag);
    polishGraph(ag, defaultCurveStyle);
    int curves = (int)colList.count();
    int errorBars = 0;
    for (int i = 0; i < curves; i++) {
        if (colList[i].contains("(yErr)") || colList[i].contains("(xErr)"))
            errorBars++;
    }

    for (int i = 0; i < curves; i++) {
        QString s = colList[i];
        int pos = s.indexOf(":", 0);
        QString caption = s.left(pos) + "_";
        Table *w = (Table *)table(caption);
        if (!w)
            continue;
        ToriUx::dismissPlotThisDataBar(w);

        int posX = s.indexOf("(X)", pos);
        QString xColName = caption + s.mid(pos + 2, posX - pos - 2);
        int xCol = w->colIndex(xColName);

        posX = s.indexOf(",", posX);
        int posY = s.indexOf("(Y)", posX);
        QString yColName = caption + s.mid(posX + 2, posY - posX - 2);

        const int prevCurves = ag->curves();
        if (s.contains("(yErr)") || s.contains("(xErr)")) {
            posY = s.indexOf(",", posY);
            int posErr, errType;
            if (s.contains("(yErr)")) {
                errType = QwtErrorPlotCurve::Vertical;
                posErr = s.indexOf("(yErr)", posY);
            } else {
                errType = QwtErrorPlotCurve::Horizontal;
                posErr = s.indexOf("(xErr)", posY);
            }

            QString errColName = caption + s.mid(posY + 2, posErr - posY - 2);
            ag->addErrorBars(xColName, yColName, w, errColName, errType);
        } else
            ag->insertCurve(w, xCol, yColName, defaultCurveStyle);

        if (ag->curves() > prevCurves) {
            CurveLayout cl = ag->initCurveLayout(defaultCurveStyle, curves - errorBars);
            cl.lWidth = defaultCurveLineWidth;
            cl.sSize = defaultSymbolSize;
            ag->updateCurveLayout(ag->curves() - 1, &cl);
        }
    }
    ag->newLegend();
    applyWorksheetMetadataToGraph(ag, nullptr, QStringList(), defaultCurveStyle);
    ag->updatePlot();
    g->arrangeLayers(true, false);
    finalizeLastGraphSettings(g);
    g->applyPendingNewGraphStylePreset(); // E1: apply the new-graph preset now
    if (isOriginProUiStyle()) {
        arrangeOriginProSubWindow(g, true, true);
        g->setProperty("_tg_origin_framed", true);
    }
    customMenu(g);
    emit modified();
    QApplication::restoreOverrideCursor();
    return g;
}

void ApplicationWindow::initBareMultilayerPlot(MultiLayer *g, const QString &name)
{ // FIXME: workaround, init without unnecessary g->show()
    QString label = name;
    while (alreadyUsedName(label))
        label = generateUniqueName(defaultGraphBaseName());

    connectMultilayerPlot(g);

    g->setWindowTitle(label);
    g->setName(label);
    g->setWindowIcon(IconLoader::load("new-graph"));
    g->setScaleLayersOnPrint(d_scale_plots_on_print);
    g->printCropmarks(d_print_cropmarks);
    if (g->undoStack())
        g->undoStack()->setUndoLimit(qMax(1, undoLimit));

    d_workspace.addSubWindow(g);
    current_folder->addWindow(g);
    g->setFolder(current_folder);
    addListViewItem(g);
}

void ApplicationWindow::initMultilayerPlot(MultiLayer *g, const QString &name)
{
    Table *srcTbl = qobject_cast<Table *>(d_workspace.activeSubWindow());
    // While a dialog is in front (the sample gallery, an analysis dialog) no subwindow is
    // active; the current one is still the worksheet the graph is made from.
    if (!srcTbl)
        srcTbl = qobject_cast<Table *>(d_workspace.currentSubWindow());
    if (g && srcTbl) {
        g->setProperty("_tg_initial_source_table",
                       QVariant::fromValue(static_cast<QObject *>(srcTbl)));
    }
    initBareMultilayerPlot(g, name);
    applyLastGraphSettings(g);
    const bool isSplitLayout = d_modern_ribbon
            && (d_modern_ribbon->workspaceLayoutMode() == ModernRibbonBar::LayoutSplitTableGraph);
    if (isTabbedWorkspaceView()) {
        g->showMaximized();
    } else if (isSplitLayout) {
        g->show();
    } else if (isOriginProUiStyle()) {
        arrangeOriginProSubWindow(g, true, true);
    } else {
        applyLastGraphWindowGeometry(g);
    }
    g->setFocus();
}

void ApplicationWindow::setPreferences(Graph *g)
{
    if (!g->isPiePlot()) {
        if (allAxesOn) {
            QVector<bool> axesOn(QwtPlot::axisCnt);
            axesOn.fill(true);
            g->enableAxes(axesOn);
            if (g->plotWidget() && g->plotWidget()->axisScaleDraw(QwtPlot::xTop))
                g->plotWidget()->axisScaleDraw(QwtPlot::xTop)->enableComponent(QwtAbstractScaleDraw::Labels, false);
            if (g->plotWidget() && g->plotWidget()->axisScaleDraw(QwtPlot::yRight))
                g->plotWidget()->axisScaleDraw(QwtPlot::yRight)->enableComponent(QwtAbstractScaleDraw::Labels, false);
            g->setTopAxisTitle("");
            g->setRightAxisTitle("");
            g->updateSecondaryAxis(QwtPlot::xTop);
            g->updateSecondaryAxis(QwtPlot::yRight);
        }

        QList<int> ticksList;
        ticksList << majTicksStyle << majTicksStyle << majTicksStyle << majTicksStyle;
        g->setMajorTicksType(ticksList);
        ticksList.clear();
        ticksList << minTicksStyle << minTicksStyle << minTicksStyle << minTicksStyle;
        g->setMinorTicksType(ticksList);

        g->setTicksLength(minTicksLength, majTicksLength);
        g->setAxesLinewidth(axesLineWidth);
        g->setTicksLinewidth(ticksLineWidth);
        g->drawAxesBackbones(drawBackbones);
    }

    g->initFonts(plotAxesFont, plotNumbersFont);
    g->setTextMarkerDefaults(legendFrameStyle, plotLegendFont, legendTextColor, legendBackground);
    g->setArrowDefaults(defaultArrowLineWidth, defaultArrowColor, defaultArrowLineStyle,
                        defaultArrowHeadLength, defaultArrowHeadAngle, defaultArrowHeadFill);
    g->initTitle(titleOn, plotTitleFont);
    g->drawCanvasFrame(canvasFrameOn, canvasFrameWidth);
    g->plotWidget()->setMargin(defaultPlotMargin);
    g->enableAutoscaling(autoscale2DPlots);
    g->setAutoscaleFonts(autoScaleFonts);
    g->setIgnoreResizeEvents(!autoResizeLayers);
    g->setAntialiasing(antialiasing2DPlots);
    g->setDataInFront(dataInFront2DPlots);

    if (d_restored_graph_settings.valid && !g->isPiePlot() && !g->isTernaryPlot()
        && !g->isPolarPlot()) {
        const SavedGraphSettings &s = d_restored_graph_settings;
        if (s.unitFormat == 1) {
            g->setProperty("_toriBracketUnitFmt", false);
            g->setAxisUnitFormat(Column::UnitFormat::ISIJSlash);
        } else if (s.unitFormat == 2) {
            g->setProperty("_toriBracketUnitFmt", true);
            g->setAxisUnitFormat(Column::UnitFormat::Bracket);
        } else {
            g->setProperty("_toriBracketUnitFmt", false);
            g->setAxisUnitFormat(Column::UnitFormat::Paren);
        }
        if (Grid *gr = g->grid()) {
            gr->enableX(s.gridMajorX);
            gr->enableY(s.gridMajorY);
            gr->enableXMin(s.gridMinorX);
            gr->enableYMin(s.gridMinorY);
        }
    }
}

void ApplicationWindow::addErrorBars()
{
    if (isNonInteractiveContext(this))
        return;
    if (!d_workspace.activeSubWindow() || !d_workspace.activeSubWindow()->inherits("MultiLayer")) {
        showUxHint(tr("Click or activate a 2D graph window first."));
        return;
    }

    MultiLayer *plot = (MultiLayer *)d_workspace.activeSubWindow();
    if (plot->isEmpty()) {
        SafeModal::warning(this, tr("Warning"),
                             tr("<h4>There are no plot layers available in this window.</h4>"
                                "<p><h4>Please add a layer and try again!</h4>"));
        return;
    }

    Graph *g = (Graph *)plot->activeGraph();
    if (!g)
        return;

    if (!g->curves()) {
        SafeModal::warning(this, tr("Warning"),
                             tr("There are no curves available on this plot!"));
        return;
    }

    if (g->isPiePlot()) {
        SafeModal::warning(this, tr("Warning"),
                             tr("This functionality is not available for pie plots!"));
        return;
    }

    ErrDialog *ed = new ErrDialog(this);
    ed->setAttribute(Qt::WA_DeleteOnClose);
    connect(ed, SIGNAL(options(const QString &, int, const QString &, int)), this,
            SLOT(defineErrorBars(const QString &, int, const QString &, int)));
    connect(ed, SIGNAL(options(const QString &, const QString &, int)), this,
            SLOT(defineErrorBars(const QString &, const QString &, int)));

    ed->setCurveNames(g->analysableCurvesList());
    ed->setSrcTables(tableList());
    ed->exec();
}

void ApplicationWindow::defineErrorBars(const QString &name, int type, const QString &percent,
                                        int direction)
{
    if (!d_workspace.activeSubWindow() || !d_workspace.activeSubWindow()->inherits("MultiLayer"))
        return;

    MultiLayer *ml = static_cast<MultiLayer *>(d_workspace.activeSubWindow());
    Graph *g = ml->activeGraph();
    if (!g)
        return;

    Table *w = table(name);
    if (!w || !w->d_future_table) { // user defined function
        if (!isNonInteractiveContext(this)) {
            SafeModal::critical(
                    this, tr("Error bars error"),
                    tr("This feature is not available for user defined function curves!"));
        }
        return;
    }

    DataCurve *master_curve = dynamic_cast<DataCurve *>(g->curve(name));
    if (!master_curve)
        return;
    QString xColName = master_curve->xColumnName();
    if (xColName.isEmpty())
        return;

    const QString yColName = master_curve->title().text();
    const QString srcColName = (direction == QwtErrorPlotCurve::Horizontal) ? xColName : yColName;
    const int srcColIdx = w->colIndex(srcColName);
    Column *data = (srcColIdx >= 0) ? w->column(srcColIdx) : nullptr;
    if (!data)
        return;

    const QString baseLabel = w->colLabel(srcColIdx)
            + (direction == QwtErrorPlotCurve::Horizontal ? QStringLiteral("_xErr")
                                                          : QStringLiteral("_yErr"));
    QString uniqueColName = baseLabel;
    int suffix = 2;
    const QStringList existingCols = w->colNames();
    while (existingCols.contains(uniqueColName)
           || w->colIndex(QString(w->name()) + QStringLiteral("_") + uniqueColName) >= 0) {
        uniqueColName = baseLabel + QStringLiteral("_") + QString::number(suffix++);
    }

    Column *errors = new Column(uniqueColName, SciDAVis::ColumnMode::Numeric);
    errors->setPlotDesignation(direction == QwtErrorPlotCurve::Horizontal ? SciDAVis::xErr
                                                                          : SciDAVis::yErr);

    const int rows = data->rowCount();
    if (type == 0) {
        const double fraction = percent.toDouble() / 100.0;
        for (int i = 0; i < rows; i++) {
            if (data->isInvalid(i) || data->isMasked(i)) {
                errors->setInvalid(i, true);
                continue;
            }
            const double v = data->valueAt(i);
            if (!std::isfinite(v)) {
                errors->setInvalid(i, true);
                continue;
            }
            errors->setValueAt(i, std::abs(v * fraction));
        }
    } else if (type == 1 && rows > 0) {
        double average = 0.0;
        int validCount = 0;
        for (int i = 0; i < rows; i++) {
            if (data->isInvalid(i) || data->isMasked(i))
                continue;
            const double v = data->valueAt(i);
            if (!std::isfinite(v))
                continue;
            average += v;
            ++validCount;
        }
        if (validCount > 0) {
            average /= validCount;
            double dev = 0.0;
            for (int i = 0; i < rows; i++) {
                if (data->isInvalid(i) || data->isMasked(i))
                    continue;
                const double v = data->valueAt(i);
                if (!std::isfinite(v))
                    continue;
                const double diff = v - average;
                dev += diff * diff;
            }
            dev = (validCount >= 2) ? std::sqrt(dev / double(validCount - 1)) : 0.0;
            for (int i = 0; i < rows; i++) {
                if (data->isInvalid(i) || data->isMasked(i) || !std::isfinite(data->valueAt(i)))
                    errors->setInvalid(i, true);
                else
                    errors->setValueAt(i, dev);
            }
        } else {
            errors->setInvalid(Interval<int>(0, rows - 1), true);
        }
    }

    const QString beforeSnap = ml->captureUndoSnapshot();
    w->d_future_table->addChild(errors);
    const QString fullErrColName = QString(w->name()) + QStringLiteral("_") + errors->name();
    g->addErrorBars(xColName, yColName, w, fullErrColName, direction);
    g->updatePlot();
    ml->pushUndoSnapshot(tr("Add Error Bars"), beforeSnap);
    if (d_graph_inspector_dock && d_graph_inspector_dock->targetMultiLayer() == ml)
        d_graph_inspector_dock->setTargetMultiLayer(ml, true);
    emit modified();
}

void ApplicationWindow::defineErrorBars(const QString &curveName, const QString &errColumnName,
                                        int direction)
{
    Table *w = table(curveName);
    if (!w) { // user defined function --> no worksheet available
        if (!isNonInteractiveContext(this)) {
            SafeModal::critical(
                    this, tr("Error"),
                    tr("This feature is not available for user defined function curves!"));
        }
        return;
    }

    Table *errTable = table(errColumnName);
    if (!errTable) {
        if (!isNonInteractiveContext(this)) {
            QPointer<ApplicationWindow> self(this);
            SafeModal::critical(this, tr("Error"),
                                tr("The selected error column could not be found!"));
            if (self)
                self->addErrorBars();
        }
        return;
    }

    int errCol = errTable->colIndex(errColumnName);
    Column *errColPtr = (errCol >= 0 && errTable->d_future_table)
            ? errTable->d_future_table->column(errCol)
            : nullptr;
    if (!errColPtr || errColPtr->dataType() != SciDAVis::TypeDouble) {
        if (!isNonInteractiveContext(this)) {
            QPointer<ApplicationWindow> self(this);
            SafeModal::critical(this, tr("Error"),
                                tr("You can only define error bars for numeric columns."));
            if (self)
                self->addErrorBars();
        }
        return;
    }

    if (!d_workspace.activeSubWindow() || !d_workspace.activeSubWindow()->inherits("MultiLayer"))
        return;

    MultiLayer *ml = static_cast<MultiLayer *>(d_workspace.activeSubWindow());
    Graph *g = ml->activeGraph();
    if (!g)
        return;

    auto countValidNumeric = [](Column *col) -> int {
        if (!col || col->dataType() != SciDAVis::TypeDouble)
            return 0;
        int cnt = 0;
        const int n = col->rowCount();
        for (int r = 0; r < n; ++r) {
            if (!col->isInvalid(r) && std::isfinite(col->valueAt(r)))
                ++cnt;
        }
        return cnt;
    };

    const int validErrRows = countValidNumeric(errColPtr);
    int validDataRows = 0;
    DataCurve *mc = dynamic_cast<DataCurve *>(g->curve(curveName));
    if (mc) {
        const QString dataColName = (direction == QwtErrorPlotCurve::Horizontal)
                ? mc->xColumnName()
                : mc->title().text();
        const int dataColIdx = w->colIndex(dataColName);
        Column *dataColPtr = (dataColIdx >= 0 && w->d_future_table)
                ? w->d_future_table->column(dataColIdx)
                : nullptr;
        validDataRows = countValidNumeric(dataColPtr);
    }
    if (validErrRows == 0 || (validDataRows > 0 && validDataRows != validErrRows)) {
        if (!isNonInteractiveContext(this)) {
            QPointer<ApplicationWindow> self(this);
            SafeModal::critical(this, tr("Error"),
                                tr("The selected columns have different numbers of valid rows!"));
            if (self)
                self->addErrorBars();
        }
        return;
    }

    const QString beforeSnap = ml->captureUndoSnapshot();
    if (mc)
        g->addErrorBars(mc->xColumnName(), mc->title().text(), errTable, errColumnName, direction);
    else
        g->addErrorBars(curveName, errTable, errColumnName, direction);
    g->updatePlot();
    ml->pushUndoSnapshot(tr("Add Error Bars"), beforeSnap);
    if (d_graph_inspector_dock && d_graph_inspector_dock->targetMultiLayer() == ml)
        d_graph_inspector_dock->setTargetMultiLayer(ml, true);
    emit modified();
}

void ApplicationWindow::removeCurves(const QString &name)
{
    QApplication::setOverrideCursor(QCursor(Qt::WaitCursor));

    QList<MyWidget *> windows = windowsList();
    foreach (MyWidget *w, windows) {
        if (!w)
            continue;
        if (w->inherits("MultiLayer")) {
            QWidgetList lst = ((MultiLayer *)w)->graphPtrs();
            foreach (QWidget *widget, lst) {
                if (widget)
                    ((Graph *)widget)->removeCurves(name);
            }
        } else if (w->inherits("Graph3D")) {
            Graph3D *g3 = static_cast<Graph3D *>(w);
            if (graph3DUsesColumnExact(g3, name))
                g3->clearData();
        }
    }
    QApplication::restoreOverrideCursor();
}

namespace {

//! Dynamic property that marks a graph window for the curves held out of it: a graph the user
//! deletes and gets back by Undo is a new window (ApplicationWindow::restoreDeletedWindow()),
//! which takes the deleted one's mark, and the held curves find it by that mark. The same name
//! is used in ApplicationWindow.cpp.
constexpr const char *kHeldCurvesWindowProperty = "_tg_held_curves_window";

//! The mark of \a window (given on first use).
qulonglong heldCurvesWindowMark(MultiLayer *window)
{
    static qulonglong lastMark = 0;
    if (!window)
        return 0;
    const QVariant v = window->property(kHeldCurvesWindowProperty);
    if (v.isValid() && v.toULongLong() != 0)
        return v.toULongLong();
    const qulonglong mark = ++lastMark;
    window->setProperty(kHeldCurvesWindowProperty, mark);
    return mark;
}

//! The window curves were taken from (\a window) while it is in the project (\a windows), or
//! else the window that took its place: the same graph deleted by the user and restored by
//! Undo, which has its mark (\a mark). \a window is updated to it. Null if neither is there.
MultiLayer *heldCurvesWindow(QPointer<MultiLayer> &window, qulonglong mark,
                             const QList<MyWidget *> &windows)
{
    if (window && windows.contains(window.data()))
        return window.data();
    if (mark == 0)
        return nullptr;
    for (MyWidget *w : windows) {
        auto *ml = qobject_cast<MultiLayer *>(w);
        if (ml && ml->property(kHeldCurvesWindowProperty).toULongLong() == mark) {
            window = ml;
            return ml;
        }
    }
    return nullptr;
}

//! The layer of \a window with the id \a layerId (Graph::layerId()): the layer curves were taken
//! from, or the layer the graph's Undo / Redo rebuilt for it (any number of times), or the one
//! the Undo of the graph's deletion rebuilt for it, which have their keys too. Null if the layer
//! is gone (deleted by the user, or by the graph's Undo of the step that added it): its curves
//! do not go into another layer.
Graph *layerWithId(MultiLayer *window, int layerId)
{
    if (!window)
        return nullptr;
    for (QWidget *w : window->graphPtrs()) {
        auto *g = qobject_cast<Graph *>(w);
        if (g && g->layerId() == layerId)
            return g;
    }
    return nullptr;
}

//! Undo step for the curves that used removed columns. It holds the curve objects themselves
//! while they are out of their layers: Undo (run after the columns are back) puts them back into
//! the layers as they are now, so edits made to the graph in between stay; Redo takes them out
//! again. A layer deleted in between is skipped.
class TakenCurvesUndoCommand : public QUndoCommand
{
public:
    TakenCurvesUndoCommand(ApplicationWindow *app, const QString &text)
        : QUndoCommand(text), d_app(app)
    {
    }
    ~TakenCurvesUndoCommand() override
    {
        for (Layer &l : d_layers)
            Graph::discardTakenCurves(l.taken);
    }

    void add(MultiLayer *window, Graph *g, const Graph::TakenCurves &taken)
    {
        d_layers.append({ window, heldCurvesWindowMark(window), g->layerId(), taken });
    }
    bool isEmpty() const { return d_layers.isEmpty(); }

    void undo() override
    {
        const QList<MyWidget *> windows = d_app ? d_app->windowsList() : QList<MyWidget *>();
        for (Layer &l : d_layers) {
            if (Graph *g = layerWithId(window(l, windows), l.layerId))
                g->restoreTakenCurves(l.taken);
        }
    }

    void redo() override
    {
        if (!d_initial_redo_done) {
            d_initial_redo_done = true; // taken when the command was made
            return;
        }
        const QList<MyWidget *> windows = d_app ? d_app->windowsList() : QList<MyWidget *>();
        for (Layer &l : d_layers) {
            if (Graph *g = layerWithId(window(l, windows), l.layerId))
                g->retakeCurves(l.taken);
        }
    }

private:
    struct Layer
    {
        QPointer<MultiLayer> window;
        //! its mark (heldCurvesWindowMark()): the graph deleted and restored by Undo is found
        //! again by it
        qulonglong windowMark = 0;
        int layerId = 0;
        Graph::TakenCurves taken;
    };
    MultiLayer *window(Layer &l, const QList<MyWidget *> &windows)
    {
        if (!d_app) // no project to look in: the window itself, if still there
            return l.window.data();
        return heldCurvesWindow(l.window, l.windowMark, windows);
    }
    QPointer<ApplicationWindow> d_app;
    QList<Layer> d_layers;
    bool d_initial_redo_done = false;
};

//! Curves taken out of their layers because a table or a column left the project, kept as a
//! child of that table (its future::Table) or column: the undo stack keeps those objects while
//! the step can be undone or redone, so the curves come back with them, and are deleted with them.
class HeldRemovedCurves : public QObject
{
public:
    static constexpr const char *kName = "_tg_held_removed_curves";
    explicit HeldRemovedCurves(QObject *owner) : QObject(owner) { setObjectName(QLatin1String(kName)); }
    ~HeldRemovedCurves() override
    {
        for (Layer &l : layers)
            Graph::discardTakenCurves(l.taken);
    }
    static HeldRemovedCurves *of(QObject *owner)
    {
        if (!owner)
            return nullptr;
        return dynamic_cast<HeldRemovedCurves *>(owner->findChild<QObject *>(
                QLatin1String(kName), Qt::FindDirectChildrenOnly));
    }

    struct Layer
    {
        //! the layer they were taken from
        QPointer<Graph> graph;
        //! its window and id: an Undo / Redo of the graph replaces all its layers (snapshot
        //! restore), and the curves then go to the layer rebuilt for it (layerWithId()). A layer
        //! the user deleted is not rebuilt: its curves are deleted, not put into another layer.
        QPointer<MultiLayer> window;
        //! the window's mark (heldCurvesWindowMark()): a graph the user deleted and got back by
        //! Undo is a new window, found by it (heldCurvesWindow())
        qulonglong windowMark = 0;
        int layerId = 0;
        Graph::TakenCurves taken;
        //! the table each curve reads (error bars: their error column's), which may be deleted
        //! for good while the curves are held (its step dropped off the Undo stack)
        QHash<QwtPlotItem *, QPointer<Table>> tables;
        //! the matrix each spectrogram (heat map, contour, image) shows, likewise
        QHash<QwtPlotItem *, QPointer<future::Matrix>> matrices;
    };
    QList<Layer> layers;

    //! what a 3D plot showed when it was cleared
    struct Plot3D
    {
        QPointer<Graph3D> graph;
        QPointer<Table> table;
        QPointer<future::Matrix> matrix;
        QString association;
    };
    QList<Plot3D> plots3D;
};

QObject *heldCurvesOwner(Table *t)
{
    if (!t)
        return nullptr;
    return t->d_future_table ? static_cast<QObject *>(t->d_future_table) : static_cast<QObject *>(t);
}

QObject *heldCurvesOwner(Matrix *m)
{
    if (!m)
        return nullptr;
    return m->d_future_matrix ? static_cast<QObject *>(m->d_future_matrix.data())
                              : static_cast<QObject *>(m);
}

//! The tables and columns that hold curves (few, usually none): a re-added table or column
//! checks them all, since a curve comes back only when all its columns are back.
QList<QPointer<QObject>> &heldCurvesOwners()
{
    static QList<QPointer<QObject>> owners;
    return owners;
}

//! Takes the curves that use any of \a names out of every 2D layer into the holder of \a owner.
void takeCurvesInto(const QList<MyWidget *> &windows, QObject *owner, const QStringList &names)
{
    if (!owner || names.isEmpty())
        return;
    HeldRemovedCurves *held = HeldRemovedCurves::of(owner);
    for (MyWidget *w : windows) {
        if (!w || !w->inherits("MultiLayer"))
            continue;
        auto *ml = static_cast<MultiLayer *>(w);
        const QWidgetList layers = ml->graphPtrs();
        for (int li = 0; li < layers.size(); ++li) {
            auto *g = static_cast<Graph *>(layers.at(li));
            if (!g)
                continue;
            Graph::TakenCurves taken = g->takeCurvesUsingColumns(names);
            if (!taken.out)
                continue;
            if (!held) {
                held = new HeldRemovedCurves(owner);
                heldCurvesOwners().append(QPointer<QObject>(owner));
            }
            HeldRemovedCurves::Layer l;
            l.graph = g;
            l.window = ml;
            l.windowMark = heldCurvesWindowMark(ml);
            l.layerId = g->layerId();
            l.taken = taken;
            for (const Graph::TakenCurve &tc : taken.curves) {
                if (auto *dc = dynamic_cast<DataCurve *>(tc.item))
                    l.tables.insert(tc.item, QPointer<Table>(dc->table()));
            }
            held->layers.append(l);
        }
    }
}

//! Takes the spectrograms of matrix \a m out of every 2D layer into the holder of \a owner.
void takeSpectrogramsInto(const QList<MyWidget *> &windows, QObject *owner, Matrix *m)
{
    if (!owner || !m)
        return;
    HeldRemovedCurves *held = HeldRemovedCurves::of(owner);
    for (MyWidget *w : windows) {
        if (!w || !w->inherits("MultiLayer"))
            continue;
        auto *ml = static_cast<MultiLayer *>(w);
        const QWidgetList layers = ml->graphPtrs();
        for (QWidget *lw : layers) {
            auto *g = static_cast<Graph *>(lw);
            if (!g)
                continue;
            Graph::TakenCurves taken = g->takeSpectrogramsOfMatrix(m);
            if (!taken.out)
                continue;
            if (!held) {
                held = new HeldRemovedCurves(owner);
                heldCurvesOwners().append(QPointer<QObject>(owner));
            }
            HeldRemovedCurves::Layer l;
            l.graph = g;
            l.window = ml;
            l.windowMark = heldCurvesWindowMark(ml);
            l.layerId = g->layerId();
            l.taken = taken;
            for (const Graph::TakenCurve &tc : taken.curves)
                l.matrices.insert(tc.item, QPointer<future::Matrix>(m->d_future_matrix.data()));
            held->layers.append(l);
        }
    }
}

//! Notes in the holder of \a owner what the 3D plots for which \a uses is true show; the caller
//! clears them then.
template<typename Fn>
void hold3DPlots(const QList<MyWidget *> &windows, QObject *owner, Fn &&uses)
{
    if (!owner)
        return;
    HeldRemovedCurves *held = HeldRemovedCurves::of(owner);
    for (MyWidget *w : windows) {
        auto *g = qobject_cast<Graph3D *>(w);
        if (!g || !uses(g))
            continue;
        if (!held) {
            held = new HeldRemovedCurves(owner);
            heldCurvesOwners().append(QPointer<QObject>(owner));
        }
        HeldRemovedCurves::Plot3D p;
        p.graph = g;
        p.table = g->getTable();
        if (g->matrix())
            p.matrix = g->matrix()->d_future_matrix.data();
        p.association = g->formula();
        held->plots3D.append(p);
    }
}

//! Fills the 3D plots of \a held whose table or matrix is back, and forgets those that cannot
//! come back (their window or data deleted for good) or show something else by now.
void restoreHeld3DPlots(HeldRemovedCurves *held)
{
    for (int i = held->plots3D.size() - 1; i >= 0; --i) {
        const HeldRemovedCurves::Plot3D &p = held->plots3D.at(i);
        Graph3D *g = p.graph.data();
        if (g && !g->getTable() && !g->matrix() && !g->userFunction() && (p.table || p.matrix)) {
            if (p.matrix) {
                auto *view = static_cast<Matrix *>(p.matrix->view());
                if (!p.matrix->parentAspect() || !view)
                    continue;
                g->restoreData(nullptr, view, p.association);
            } else if (!p.table->d_future_table || !p.table->d_future_table->parentAspect()
                       || !g->restoreData(p.table.data(), nullptr, p.association)) {
                continue;
            }
        }
        held->plots3D.removeAt(i);
    }
}

//! Deletes the held curves in \a items, with the error bars of those curves (first, unlinked
//! from a held curve that stays; a curve not held may be gone with a rebuilt layer, and it was
//! unlinked from them when they were taken).
void deleteHeldCurves(HeldRemovedCurves::Layer &l, QSet<QwtPlotItem *> items)
{
    QSet<QwtPlotItem *> held;
    for (const Graph::TakenCurve &tc : l.taken.curves) {
        if (tc.item)
            held.insert(tc.item);
    }
    for (const Graph::TakenCurve &tc : l.taken.curves) {
        auto *er = dynamic_cast<QwtErrorPlotCurve *>(tc.item);
        if (er && items.contains(er->masterCurve()))
            items.insert(er);
    }
    for (int pass = 0; pass < 2; ++pass) {
        for (Graph::TakenCurve &tc : l.taken.curves) {
            if (!tc.item || !items.contains(tc.item))
                continue;
            auto *er = dynamic_cast<QwtErrorPlotCurve *>(tc.item);
            if ((pass == 0) != (er != nullptr))
                continue;
            if (er && er->masterCurve() && held.contains(er->masterCurve())
                && !items.contains(er->masterCurve()))
                er->masterCurve()->removeErrorBars(er);
            l.tables.remove(tc.item);
            l.matrices.remove(tc.item);
            delete tc.item;
            tc.item = nullptr;
        }
    }
}

//! Deletes the held curves whose table no longer exists (it cannot come back).
void dropCurvesOfDeletedTables(HeldRemovedCurves *held)
{
    for (HeldRemovedCurves::Layer &l : held->layers) {
        QSet<QwtPlotItem *> dead;
        for (const Graph::TakenCurve &tc : l.taken.curves) {
            if (tc.item && l.tables.contains(tc.item) && l.tables.value(tc.item).isNull())
                dead.insert(tc.item);
            if (tc.item && l.matrices.contains(tc.item) && l.matrices.value(tc.item).isNull())
                dead.insert(tc.item);
        }
        if (!dead.isEmpty())
            deleteHeldCurves(l, dead);
    }
}

//! true when every column the held curves read is in the project again (a curve put back
//! without one of them would be deleted by its loadData()). Call dropCurvesOfDeletedTables()
//! first: only curves whose table still exists are looked at.
bool heldCurvesColumnsBack(const HeldRemovedCurves *held)
{
    auto has = [](Table *t, const QString &name) {
        return name.isEmpty() || (t && t->column(name) != nullptr);
    };
    for (const HeldRemovedCurves::Layer &l : held->layers) {
        for (const Graph::TakenCurve &tc : l.taken.curves) {
            if (tc.item && l.matrices.contains(tc.item)) {
                // a spectrogram: its matrix back in the project, with its window
                future::Matrix *fm = l.matrices.value(tc.item).data();
                if (!fm || !fm->parentAspect() || !fm->view())
                    return false;
                continue;
            }
            auto *dc = dynamic_cast<DataCurve *>(tc.item);
            if (!dc)
                continue;
            Table *t = l.tables.value(tc.item).data();
            if (!t || !t->d_future_table || !t->d_future_table->parentAspect())
                return false;
            if (!has(t, dc->title().text()))
                return false;
            // a histogram has no x column, only a placeholder for its name
            if (!dynamic_cast<QwtErrorPlotCurve *>(dc) && !dynamic_cast<QwtHistogram *>(dc)
                && !has(t, dc->xColumnName()))
                return false;
        }
    }
    return true;
}

//! Puts the curves of the holder of \a owner back into their layers among \a windows (the
//! project's), once all their columns are back.
void restoreHeldCurves(QObject *owner, const QList<MyWidget *> &windows)
{
    HeldRemovedCurves *held = HeldRemovedCurves::of(owner);
    if (!held)
        return;
    dropCurvesOfDeletedTables(held);
    restoreHeld3DPlots(held);
    bool any = !held->plots3D.isEmpty();
    for (const HeldRemovedCurves::Layer &l : held->layers) {
        for (const Graph::TakenCurve &tc : l.taken.curves)
            any = any || tc.item;
    }
    if (!any) {
        delete held; // nothing left that could come back
        return;
    }
    if (!heldCurvesColumnsBack(held))
        return;
    for (HeldRemovedCurves::Layer &l : held->layers) {
        // its layer, or the one the graph's Undo / Redo (or the Undo of the graph's deletion)
        // rebuilt for it; not a layer taken out of the window (deleted by the user or replaced,
        // and not yet destroyed)
        Graph *g = layerWithId(heldCurvesWindow(l.window, l.windowMark, windows), l.layerId);
        if (g && g != l.graph.data()) {
            // a rebuilt layer: without the curves it already has again (those it has under
            // their own keys are left out by restoreTakenCurves(); these are the same curves
            // under other keys)
            QSet<QwtPlotItem *> dup;
            for (const Graph::TakenCurve &tc : l.taken.curves) {
                auto *dc = dynamic_cast<DataCurve *>(tc.item);
                if (!g || !dc)
                    continue;
                for (int i = 0; i < g->curves(); ++i) {
                    auto *have = dynamic_cast<DataCurve *>(g->curve(i));
                    if (have && have->table() == dc->table() && have->type() == dc->type()
                        && have->title().text() == dc->title().text()
                        && have->xColumnName() == dc->xColumnName()
                        && int(g->curveKey(i)) != tc.key) {
                        dup.insert(tc.item);
                        break;
                    }
                }
            }
            if (!dup.isEmpty())
                deleteHeldCurves(l, dup);
        }
        // a spectrogram shows the matrix's window as it is now
        for (const Graph::TakenCurve &tc : l.taken.curves) {
            auto *sp = dynamic_cast<Spectrogram *>(tc.item);
            future::Matrix *fm = l.matrices.value(tc.item).data();
            auto *view = fm ? static_cast<Matrix *>(fm->view()) : nullptr;
            if (g && sp && view && sp->matrix() != view)
                sp->updateData(view);
        }
        // a layer deleted meanwhile (by the user, or not found again) is skipped: its curves
        // are deleted with the holder
        if (g)
            g->restoreTakenCurves(l.taken);
    }
    if (held->plots3D.isEmpty()) {
        delete held;
        return;
    }
    for (HeldRemovedCurves::Layer &l : held->layers)
        Graph::discardTakenCurves(l.taken);
    held->layers.clear();
}

} // namespace

void ApplicationWindow::takeCurvesOfRemovedTable(Table *t)
{
    if (!t)
        return;
    QStringList names;
    for (int i = 0; i < t->numCols(); ++i)
        names << t->colName(i);
    takeCurvesInto(windowsList(), heldCurvesOwner(t), names);
    hold3DPlots(windowsList(), heldCurvesOwner(t), [t](Graph3D *g) { return g->getTable() == t; });
}

void ApplicationWindow::takeSpectrogramsOfRemovedMatrix(Matrix *m, const QList<MyWidget *> &windows)
{
    takeSpectrogramsInto(windows, heldCurvesOwner(m), m);
    hold3DPlots(windows, heldCurvesOwner(m), [m](Graph3D *g) { return m && g->matrix() == m; });
}

void ApplicationWindow::takeCurvesOfRemovedColumn(Table *t, const QString &name)
{
    if (!t)
        return;
    const int ci = t->colIndex(name);
    Column *col = (ci >= 0) ? t->column(ci) : nullptr;
    // held with the column (kept by the undo step that removes it); without it, with the table
    QObject *owner = col ? static_cast<QObject *>(col) : heldCurvesOwner(t);
    takeCurvesInto(windowsList(), owner, QStringList() << name);
    hold3DPlots(windowsList(), owner,
                [&name](Graph3D *g) { return graph3DUsesColumnExact(g, name); });
    removeCurves(name); // clears the 3D plots of the column
}

void ApplicationWindow::restoreCurvesOfReaddedTable(Table *t)
{
    Q_UNUSED(t);
    QList<QPointer<QObject>> &owners = heldCurvesOwners();
    if (owners.isEmpty())
        return;
    const QList<QPointer<QObject>> pending = owners;
    owners.clear();
    const QList<MyWidget *> windows = windowsList();
    for (const QPointer<QObject> &o : pending) {
        if (!o)
            continue;
        restoreHeldCurves(o.data(), windows);
        if (HeldRemovedCurves::of(o.data()) && !owners.contains(o))
            owners.append(o); // still waiting for a column
    }
}

void ApplicationWindow::removeCurvesOfColumnsWithUndo(Table *t, int first, int count)
{
    if (!t || !t->d_future_table || count < 1 || Table::isUndoRedoReplaying())
        return;
    QStringList names;
    for (int i = first; i < first + count && i < t->numCols(); ++i)
        names << t->colName(i);
    if (names.isEmpty())
        return;

    // Take the curves that use these columns out of every 2D layer now (the aboutToRemoveCol
    // pass then finds nothing left) and put the command that holds them in the removal's undo
    // macro ahead of the column commands: Undo runs it after the columns are back, Redo before
    // they go.
    auto *cmd = new TakenCurvesUndoCommand(this, tr("Remove Curves"));
    const QList<MyWidget *> windows = windowsList();
    for (MyWidget *w : windows) {
        if (!w || !w->inherits("MultiLayer"))
            continue;
        const QWidgetList layers = static_cast<MultiLayer *>(w)->graphPtrs();
        for (QWidget *lw : layers) {
            auto *g = static_cast<Graph *>(lw);
            if (!g)
                continue;
            Graph::TakenCurves taken = g->takeCurvesUsingColumns(names);
            if (taken.out)
                cmd->add(static_cast<MultiLayer *>(w), g, taken);
        }
    }
    if (cmd->isEmpty()) {
        delete cmd;
        return;
    }
    t->d_future_table->exec(cmd); // without an undo stack it is run and deleted at once
}

void ApplicationWindow::updateCurves(Table *t, const QString &name)
{
    QList<MyWidget *> windows = windowsList();
    foreach (MyWidget *w, windows) {
        if (!w)
            continue;
        if (w->inherits("MultiLayer")) {
            QWidgetList graphsList = ((MultiLayer *)w)->graphPtrs();
            for (int k = 0; k < (int)graphsList.count(); k++) {
                Graph *g = (Graph *)graphsList.at(k);
                if (g)
                    g->updateCurvesData(t, name);
            }
        } else if (w->inherits("Graph3D")) {
            Graph3D *g3 = static_cast<Graph3D *>(w);
            if (graph3DUsesColumnExact(g3, name, t))
                g3->updateData(t);
        }
    }
    // R6T-01: Graph::updateCurvesData() does not report the change as modifiedGraph.
    emit graphSourceTableChanged(t);
}

void ApplicationWindow::showCurvesDialog()
{
    if (isNonInteractiveContext(this))
        return;
    MultiLayer *ml = qobject_cast<MultiLayer *>(activeWindow());
    if (!ml) {
        showUxHint(tr("Click or activate a 2D graph window first."));
        return;
    }

    if (ml->isEmpty()) {
        SafeModal::warning(this, tr("Error"),
                             tr("<h4>There are no plot layers available in this window.</h4>"
                                "<p><h4>Please add a layer and try again!</h4>"));
        return;
    }

    Graph *g = ml->activeGraph();
    if (!g)
        return;

    if (g->isPiePlot()) {
        SafeModal::warning(this, tr("Error"),
                             tr("This functionality is not available for pie plots!"));
    } else {
        if (d_active_curves_dialog) {
            if (d_active_curves_dialog->property("targetMultiLayerPtr").value<QObject *>() == ml) {
                d_active_curves_dialog->setGraph(g);
                if (isOriginProUiStyle() || ml->isOriginProStyle())
                    d_active_curves_dialog->setWindowTitle(tr("Layer Contents"));
                d_active_curves_dialog->show();
                d_active_curves_dialog->raise();
                d_active_curves_dialog->activateWindow();
                return;
            }
            d_active_curves_dialog->close();
        }
        CurvesDialog *crvDialog = new CurvesDialog(this);
        d_active_curves_dialog = crvDialog;
        crvDialog->setAttribute(Qt::WA_DeleteOnClose);
        crvDialog->setProperty("targetMultiLayerPtr",
                               QVariant::fromValue(static_cast<QObject *>(ml)));
        if (isOriginProUiStyle() || ml->isOriginProStyle())
            crvDialog->setWindowTitle(tr("Layer Contents"));
        crvDialog->setGraph(g);
        crvDialog->resize(d_add_curves_dialog_size);
        ToriUx::positionDialogBesideGraph(crvDialog, ml, this);
        crvDialog->show();
    }
}

void ApplicationWindow::showPlotAssociations(int curve)
{
    if (isNonInteractiveContext(this))
        return;
    QWidget *w = d_workspace.activeSubWindow();
    if (!w || !w->inherits("MultiLayer"))
        return;

    Graph *g = ((MultiLayer *)w)->activeGraph();
    if (!g)
        return;

    AssociationsDialog *ad = new AssociationsDialog(this, Qt::WindowStaysOnTopHint);
    ad->setAttribute(Qt::WA_DeleteOnClose);
    ad->setProperty("targetMultiLayerPtr",
                    QVariant::fromValue(static_cast<QObject *>(static_cast<MultiLayer *>(w))));
    ad->setGraph(g);
    ad->initTablesList(tableList(), curve);
    ad->exec();
}

void ApplicationWindow::showTitleDialog()
{
    if (isNonInteractiveContext(this))
        return;
    QWidget *w = d_workspace.activeSubWindow();
    if (!w)
        return;

    if (w->inherits("MultiLayer")) {
        MultiLayer *ml = static_cast<MultiLayer *>(w);
        Graph *g = ml->activeGraph();
        if (g) {
            ModalMultiLayerUndoHelper undoHelper(ml, tr("Edit Title"));
            TextDialog *td = new TextDialog(TextDialog::AxisTitle, this, Qt::Widget);
            td->setAttribute(Qt::WA_DeleteOnClose);
            td->setProperty("targetMultiLayerPtr", QVariant::fromValue(static_cast<QObject *>(ml)));
            connect(td, SIGNAL(changeFont(const QFont &)), g, SLOT(setTitleFont(const QFont &)));
            connect(td, SIGNAL(changeText(const QString &)), g, SLOT(setTitle(const QString &)));
            connect(td, SIGNAL(changeColor(const QColor &)), g,
                    SLOT(setTitleColor(const QColor &)));
            connect(td, SIGNAL(changeAlignment(int)), g, SLOT(setTitleAlignment(int)));

            QwtText t = g->plotWidget()->title();
            td->setText(t.text());
            td->setFont(t.font());
            td->setTextColor(t.color());
            td->setAlignment(t.renderFlags());
            ToriUx::positionDialogBesideGraph(td, ml, this);
            td->exec();
            undoHelper.commitIfChanged();
        }
    } else if (w->inherits("Graph3D")) {
        openPlot3dDialogConfigured([](Plot3DDialog *pd) { pd->showTitleTab(); });
    }
}

AxesDialog *ApplicationWindow::showAxisTitleDetailsDialog(Graph *g, int qwtAxis)
{
    // 軸題の「詳細」はどの入口(ミニツールバー、その場編集の「詳細...」、右クリックの
    // 「プロパティ」)からも AxesDialog の軸タブをその軸を選んで開く(監査 順位 27)。
    // 以前は入口によって 1 つの軸題だけを相手にする TextDialog が開き、全4軸にそろえられなかった。
    if (isNonInteractiveContext(this) || !g)
        return nullptr;
    MultiLayer *ml = g->multiLayerParent();

    auto &ad = addChild<AxesDialog>();
    ad.setAttribute(Qt::WA_DeleteOnClose, true);
    connect(&ad, &QDialog::finished, &ad, &QObject::deleteLater);
    if (ml)
        ad.setProperty("targetMultiLayerPtr", QVariant::fromValue(static_cast<QObject *>(ml)));
    ad.setGraph(g);
    if (isOriginProUiStyle())
        ad.showTitlePage();
    else
        ad.showAxesPage();
    // C2-1: select the exact QwtPlot::Axis (not a QwtScaleDraw alignment) in every axis list.
    ad.setCurrentQwtAxis(qBound(0, qwtAxis, QwtPlot::axisCnt - 1));
    QPointer<AxesDialog> guard(&ad);
    ad.exec();
    return guard.data();
}

namespace {
Graph *activeLayerForAxisTitle(QMdiSubWindow *w)
{
    if (!w || !w->inherits("MultiLayer"))
        return nullptr;
    return static_cast<MultiLayer *>(w)->activeGraph();
}
} // namespace

void ApplicationWindow::showXAxisTitleDialog()
{
    showAxisTitleDetailsDialog(activeLayerForAxisTitle(d_workspace.activeSubWindow()),
                               QwtPlot::xBottom);
}

void ApplicationWindow::showYAxisTitleDialog()
{
    showAxisTitleDetailsDialog(activeLayerForAxisTitle(d_workspace.activeSubWindow()),
                               QwtPlot::yLeft);
}

void ApplicationWindow::showRightAxisTitleDialog()
{
    showAxisTitleDetailsDialog(activeLayerForAxisTitle(d_workspace.activeSubWindow()),
                               QwtPlot::yRight);
}

void ApplicationWindow::showTopAxisTitleDialog()
{
    showAxisTitleDetailsDialog(activeLayerForAxisTitle(d_workspace.activeSubWindow()),
                               QwtPlot::xTop);
}

void ApplicationWindow::plot2VerticalLayers()
{
    multilayerPlot(1, 2, defaultCurveStyle);
}

void ApplicationWindow::plot2HorizontalLayers()
{
    multilayerPlot(2, 1, defaultCurveStyle);
}

void ApplicationWindow::plot4Layers()
{
    multilayerPlot(2, 2, defaultCurveStyle);
}

void ApplicationWindow::plotStackedLayers()
{
    multilayerPlot(1, -1, defaultCurveStyle);
}

void ApplicationWindow::plotStackedHistograms()
{
    multilayerPlot(1, -1, Graph::Histogram);
}

void ApplicationWindow::showGeneralPlotDialog()
{
    MyWidget *plot = (MyWidget *)d_workspace.activeSubWindow();
    if (!plot)
        return;

    if (plot->inherits("MultiLayer") && ((MultiLayer *)plot)->layers())
        showPlotDialog();
    else if (plot->inherits("Graph3D")) {
        openPlot3dDialogConfigured([](Plot3DDialog *gd) { gd->showGeneralTab(); });
    }
}

AxesDialog *ApplicationWindow::openAxesDialogConfigured(
        const std::function<void(AxesDialog *)> &configure)
{
    if (isNonInteractiveContext(this))
        return nullptr;
    QWidget *w = d_workspace.activeSubWindow();
    if (!w || !w->inherits("MultiLayer"))
        return nullptr;
    MultiLayer *ml = static_cast<MultiLayer *>(w);
    if (ml->isEmpty())
        return nullptr;
    Graph *g = ml->activeGraph();
    if (!g)
        return nullptr;

    auto &ad = addChild<AxesDialog>();
    ad.setAttribute(Qt::WA_DeleteOnClose, true);
    connect(&ad, &QDialog::finished, &ad, &QObject::deleteLater);
    ad.setProperty("targetMultiLayerPtr", QVariant::fromValue(static_cast<QObject *>(ml)));
    ad.setGraph(g);
    ad.setCurrentScale(QwtScaleDraw::BottomScale);
    if (configure)
        configure(&ad);
    QPointer<AxesDialog> guard(&ad);
    ad.exec();
    if (guard && guard->isVisible() && configure)
        configure(guard.data());
    return guard.data();
}

void ApplicationWindow::showAxisDialog()
{
    QWidget *plot = (QWidget *)d_workspace.activeSubWindow();
    if (!plot)
        return;

    if (plot->inherits("MultiLayer") && ((MultiLayer *)plot)->layers()) {
        openAxesDialogConfigured([](AxesDialog *gd) { gd->showAxesPage(); });
    } else if (plot->inherits("Graph3D")) {
        openPlot3dDialogConfigured([](Plot3DDialog *gd) { gd->showAxisTab(); });
    }
}

void ApplicationWindow::showGridDialog()
{
    openAxesDialogConfigured([](AxesDialog *gd) { gd->showGridPage(); });
}

QDialog *ApplicationWindow::showScaleDialog()
{
    if (isNonInteractiveContext(this))
        return 0;
    QWidget *w = d_workspace.activeSubWindow();
    if (!w)
        return 0;

    if (w->inherits("MultiLayer")) {
        return openAxesDialogConfigured(nullptr);
    } else if (w->inherits("Graph3D"))
        return showPlot3dDialog();

    return 0;
}

AxesDialog *ApplicationWindow::showScalePageFromAxisDialog(int axisPos)
{
    MultiLayer *ml = qobject_cast<MultiLayer *>(d_workspace.activeSubWindow());
    Graph *g = ml ? ml->activeGraph() : nullptr;
    const Graph::AxisDblClickRegion region =
            g ? g->lastAxisDblClickRegion() : Graph::AxisDblClickRegion::DefaultScale;
    if (g)
        g->clearLastAxisDblClickRegion();
    return openAxesDialogConfigured([axisPos, region, g](AxesDialog *gd) {
        gd->setCurrentScale(axisPos);
        if (region == Graph::AxisDblClickRegion::LineAndTicks)
            gd->showLineTicksPage();
        else if (region == Graph::AxisDblClickRegion::TickLabels
                 || (g && g->scalePicker && g->scalePicker->labelsSelected()))
            gd->showAxesPage();
    });
}

AxesDialog *ApplicationWindow::showAxisPageFromAxisDialog(int axisPos)
{
    return openAxesDialogConfigured([axisPos](AxesDialog *gd) {
        gd->showAxesPage();
        gd->setCurrentScale(axisPos);
    });
}

Plot3DDialog *ApplicationWindow::openPlot3dDialogConfigured(
        const std::function<void(Plot3DDialog *)> &configure)
{
    if (isNonInteractiveContext(this))
        return nullptr;
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D")) {
        Graph3D *g = (Graph3D *)d_workspace.activeSubWindow();
        if (!g->hasData()) {
            QApplication::restoreOverrideCursor();
            SafeModal::warning(this, tr("Warning"),
                                 tr("Not available for empty 3D surface plots!"));
            return nullptr;
        }

        Plot3DDialog *pd = new Plot3DDialog(this);
        pd->setAttribute(Qt::WA_DeleteOnClose, true);
        connect(pd, &QDialog::finished, pd, &QObject::deleteLater);
        pd->setPlot(g);

        connect(pd,
                SIGNAL(updateColors(const QColor &, const QColor &, const QColor &, const QColor &,
                                    const QColor &, const QColor &)),
                g,
                SLOT(updateColors(const QColor &, const QColor &, const QColor &, const QColor &,
                                  const QColor &, const QColor &)));
        connect(pd, SIGNAL(setDataColorMap(const QString &)), g,
                SLOT(setDataColorMap(const QString &)));
        connect(pd, SIGNAL(updateDataColors(const QColor &, const QColor &)), g,
                SLOT(setDataColors(const QColor &, const QColor &)));
        connect(pd, SIGNAL(updateTransparency(double)), g, SLOT(changeTransparency(double)));
        connect(pd, SIGNAL(updateTitle(const QString &, const QColor &, const QFont &)), g,
                SLOT(updateTitle(const QString &, const QColor &, const QFont &)));
        connect(pd, SIGNAL(updateResolution(int)), g, SLOT(setResolution(int)));
        connect(pd, SIGNAL(showColorLegend(bool)), g, SLOT(showColorLegend(bool)));
        connect(pd, SIGNAL(setOrtho(bool)), g, SLOT(setOrtho(bool)));
        connect(pd, SIGNAL(updateLabel(int, const QString &, const QFont &)), g,
                SLOT(updateLabel(int, const QString &, const QFont &)));
        connect(pd, SIGNAL(updateScale(int, const QStringList &)), g,
                SLOT(updateScale(int, const QStringList &)));
        connect(pd, SIGNAL(adjustLabels(int)), g, SLOT(adjustLabels(int)));
        connect(pd, SIGNAL(updateTickLength(int, double, double)), g,
                SLOT(updateTickLength(int, double, double)));
        connect(pd, SIGNAL(setNumbersFont(const QFont &)), g, SLOT(setNumbersFont(const QFont &)));
        connect(pd, SIGNAL(updateMeshLineWidth(int)), g, SLOT(setMeshLineWidth(int)));
        connect(pd, SIGNAL(updateBars(double)), g, SLOT(updateBars(double)));
        connect(pd, SIGNAL(updatePoints(double, bool)), g, SLOT(updatePoints(double, bool)));
        connect(pd, SIGNAL(showWorksheet()), g, SLOT(showWorksheet()));
        connect(pd, SIGNAL(updateZoom(double)), g, SLOT(updateZoom(double)));
        connect(pd, SIGNAL(updateScaling(double, double, double)), g,
                SLOT(updateScaling(double, double, double)));
        connect(pd, SIGNAL(updateCones(double, int)), g, SLOT(updateCones(double, int)));
        connect(pd, SIGNAL(updateCross(double, double, bool, bool)), g,
                SLOT(updateCross(double, double, bool, bool)));

        pd->setMeshLineWidth(g->meshLineWidth());
        pd->setDataColors(g->minDataColor(), g->maxDataColor());
        pd->setTransparency(g->transparency());
        pd->setColors(g->titleColor(), g->meshColor(), g->axesColor(), g->numColor(),
                      g->labelColor(), g->bgColor(), g->gridColor());

        pd->setTitle(g->plotTitle());
        pd->setTitleFont(g->titleFont());

        pd->setZoom(g->zoom());
        pd->setScaling(g->xScale(), g->yScale(), g->zScale());
        pd->setResolution(g->resolution());
        pd->showLegend(g->isLegendOn());
        pd->setOrthogonal(g->isOrthogonal());
        pd->setAxesLabels(g->axesLabels());
        pd->setAxesTickLengths(g->axisTickLengths());
        pd->setAxesFonts(g->xAxisLabelFont(), g->yAxisLabelFont(), g->zAxisLabelFont());
        pd->setScales(g->scaleLimits());
        pd->setLabelsDistance(g->labelsDistance());
        pd->setNumbersFonts(g->numbersFont());

        if (g->coordStyle() == Qwt3D::NOCOORD)
            pd->disableAxesOptions();

        Qwt3D::PLOTSTYLE style = g->plotStyle();
        Graph3D::PointStyle pt = g->pointType();

        if (style == Qwt3D::USER) {
            switch (pt) {
            case Graph3D::None:
                break;

            case Graph3D::Dots:
                pd->disableMeshOptions();
                pd->initPointsOptionsStack();
                pd->showPointsTab(g->pointsSize(), g->smoothPoints());
                break;

            case Graph3D::VerticalBars:
                pd->showBarsTab(g->barsRadius());
                break;

            case Graph3D::HairCross:
                pd->disableMeshOptions();
                pd->initPointsOptionsStack();
                pd->showCrossHairTab(g->crossHairRadius(), g->crossHairLinewidth(),
                                     g->smoothCrossHair(), g->boxedCrossHair());
                break;

            case Graph3D::Cones:
                pd->disableMeshOptions();
                pd->initPointsOptionsStack();
                pd->showConesTab(g->coneRadius(), g->coneQuality());
                break;
            }
        } else if (style == Qwt3D::FILLED)
            pd->disableMeshOptions();
        else if (style == Qwt3D::HIDDENLINE || style == Qwt3D::WIREFRAME)
            pd->disableLegend();

        if (g->grids() == 0)
            pd->disableGridOptions();

        if (g->userFunction())
            pd->customWorksheetBtn(QString());
        else if (g->getTable())
            pd->customWorksheetBtn(tr("&Worksheet"));
        else if (g->matrix())
            pd->customWorksheetBtn(tr("&Matrix"));

        if (configure)
            configure(pd);
        QPointer<Plot3DDialog> guard(pd);
        pd->exec();
        return guard.data();
    }
    return nullptr;
}

QDialog *ApplicationWindow::showPlot3dDialog()
{
    return openPlot3dDialogConfigured(nullptr);
}

void ApplicationWindow::showPlotDialog(int curveKey)
{
    if (isNonInteractiveContext(this))
        return;
    MultiLayer *ml = qobject_cast<MultiLayer *>(activeWindow());
    if (!ml)
        return;

    auto selectTargetCurve = [&](PlotDialog *pd) {
        if (!pd || curveKey < 0)
            return;
        Graph *g = ml->activeGraph();
        if (g) {
            const int idx = g->curveIndex(curveKey);
            // Error bars open on their own page (double-click on error bars).
            if (idx < 0 || !dynamic_cast<QwtErrorPlotCurve *>(g->plotItem(idx))
                || !pd->selectErrorBars(idx))
                pd->selectCurve(idx);
        }
    };

    if (isOriginProUiStyle()) {
        if (d_active_plot_dialog) {
            QPointer<PlotDialog> oldDlg = d_active_plot_dialog;
            d_active_plot_dialog.clear();
            oldDlg->close();
            if (oldDlg)
                oldDlg->deleteLater();
        }
        PlotDialog *pd = new PlotDialog(d_extended_plot_dialog, this);
        pd->setAttribute(Qt::WA_DeleteOnClose, false);
        pd->setModal(true);
        pd->setProperty("targetMultiLayerPtr", QVariant::fromValue(static_cast<QObject *>(ml)));
        pd->setMultiLayer(ml);
        pd->insertColumnsList(columnsList());
        selectTargetCurve(pd);
        pd->showAll(d_extended_plot_dialog);
        QPointer<ApplicationWindow> selfGuard(this);
        QPointer<PlotDialog> guard(pd);
        d_active_plot_dialog = pd;
        pd->exec();
        if (!selfGuard)
            return;
        if (d_active_plot_dialog == pd)
            d_active_plot_dialog.clear();
        if (guard)
            guard->deleteLater();
        return;
    }

    if (d_active_plot_dialog) {
        if (d_active_plot_dialog->property("targetMultiLayerPtr").value<QObject *>() == ml) {
            selectTargetCurve(d_active_plot_dialog.data());
            d_active_plot_dialog->show();
            d_active_plot_dialog->raise();
            d_active_plot_dialog->activateWindow();
            return;
        }
        d_active_plot_dialog->close();
    }

    PlotDialog *pd = new PlotDialog(d_extended_plot_dialog, this);
    d_active_plot_dialog = pd;
    pd->setAttribute(Qt::WA_DeleteOnClose);
    pd->setProperty("targetMultiLayerPtr", QVariant::fromValue(static_cast<QObject *>(ml)));
    // setMultiLayer() also fills the Fonts page from this graph (not the defaults).
    pd->setMultiLayer(ml);
    pd->insertColumnsList(columnsList());
    selectTargetCurve(pd);
    pd->showAll(d_extended_plot_dialog);
    pd->show();
}

void ApplicationWindow::showCurvePlotDialog()
{
    MultiLayer *ml = qobject_cast<MultiLayer *>(d_workspace.activeSubWindow());
    showPlotDialog(curveActionKey(ml ? ml->activeGraph() : nullptr, actionShowCurvePlotDialog));
}

void ApplicationWindow::showAllCurves()
{
    if (!activeWindow() || !activeWindow()->inherits("MultiLayer"))
        return;

    MultiLayer *ml = static_cast<MultiLayer *>(activeWindow());
    Graph *g = ml->activeGraph();
    if (!g)
        return;

    const QString before = ml->captureUndoSnapshot();
    for (int i = 0; i < g->curves(); i++)
        g->showCurve(i);
    g->replot();
    ml->pushUndoSnapshot(tr("Show All Curves"), before);
    emit modified();
}

int ApplicationWindow::curveActionKey(Graph *g, const QAction *action) const
{
    if (action && action->data().isValid())
        return action->data().toInt();
    return g ? g->selectedCurveID() : -1;
}

void ApplicationWindow::clearCurveActionTargets()
{
    for (QAction *a : { actionHideCurve, actionHideOtherCurves, actionRemoveCurve,
                        actionCurveFullRange, actionEditCurveRange, actionEditFunction,
                        actionShowCurveWorksheet, actionShowCurvePlotDialog })
        a->setData(QVariant());
}

void ApplicationWindow::syncDataMenuCurveActions()
{
    clearCurveActionTargets();
    MultiLayer *ml = qobject_cast<MultiLayer *>(d_workspace.activeSubWindow());
    Graph *g = ml ? ml->activeGraph() : nullptr;
    const int idx = g ? g->selectedCurveIndex() : -1;
    QwtPlotItem *it = idx >= 0 ? g->plotItem(idx) : nullptr;
    auto *dc = dynamic_cast<DataCurve *>(it);
    const bool hasRange = dc && dc->type() != Graph::Function && dc->type() != Graph::ErrorBars;
    actionHideCurve->setEnabled(it && it->isVisible());
    actionHideOtherCurves->setEnabled(it != nullptr);
    actionEditCurveRange->setEnabled(hasRange);
    actionCurveFullRange->setEnabled(hasRange && !dc->isFullRange());
}

void ApplicationWindow::hideOtherCurves()
{
    if (!d_workspace.activeSubWindow() || !d_workspace.activeSubWindow()->inherits("MultiLayer"))
        return;

    MultiLayer *ml = static_cast<MultiLayer *>(d_workspace.activeSubWindow());
    Graph *g = ml->activeGraph();
    if (!g)
        return;

    const int keep = g->curveIndex(curveActionKey(g, actionHideOtherCurves));
    if (keep < 0)
        return;

    const QString before = ml->captureUndoSnapshot();
    for (int i = 0; i < g->curves(); i++)
        g->showCurve(i, false);

    g->showCurve(keep);
    g->replot();
    ml->pushUndoSnapshot(tr("Hide Other Curves"), before);
    emit modified();
}

void ApplicationWindow::hideCurve()
{
    if (!d_workspace.activeSubWindow() || !d_workspace.activeSubWindow()->inherits("MultiLayer"))
        return;

    MultiLayer *ml = static_cast<MultiLayer *>(d_workspace.activeSubWindow());
    Graph *g = ml->activeGraph();
    if (!g)
        return;

    const int curve = g->curveIndex(curveActionKey(g, actionHideCurve));
    if (curve < 0)
        return;

    const QString before = ml->captureUndoSnapshot();
    g->showCurve(curve, false);
    ml->pushUndoSnapshot(tr("Hide Curve"), before);
    emit modified();
}

void ApplicationWindow::removeCurve()
{
    if (!d_workspace.activeSubWindow() || !d_workspace.activeSubWindow()->inherits("MultiLayer"))
        return;

    MultiLayer *ml = static_cast<MultiLayer *>(d_workspace.activeSubWindow());
    Graph *g = ml->activeGraph();
    if (!g)
        return;

    const int curve = g->curveIndex(curveActionKey(g, actionRemoveCurve));
    if (curve < 0)
        return;

    const QString before = ml->captureUndoSnapshot();
    g->removeCurve(curve);
    g->updatePlot();
    for (QDialog *dlg : findChildren<QDialog *>()) {
        if (!dlg || dlg->isModal())
            continue;
        if (qobject_cast<PlotDialog *>(dlg) || qobject_cast<CurveRangeDialog *>(dlg)
            || qobject_cast<CurvesDialog *>(dlg) || qobject_cast<FunctionDialog *>(dlg)) {
            const QVariant tp = dlg->property("targetMultiLayerPtr");
            if (!tp.isValid() || storedTargetPointer(tp) == static_cast<QObject *>(ml)) {
                invalidateModelessGraphDialogs(ml);
                break;
            }
        }
    }
    ml->pushUndoSnapshot(tr("Remove Curve"), before);
    emit modified();
}

void ApplicationWindow::showCurveWorksheet(Graph *g, int curveIndex)
{
    if (!g)
        return;

    QwtPlotItem *it = g->plotItem(curveIndex);
    if (!it)
        return;

    if (auto sp = dynamic_cast<Spectrogram *>(it)) {
        if (sp->matrix()) {
            Matrix *m = sp->matrix();
            if (m->isMinimized() || m->isHidden())
                m->showNormal();
            activateSubWindow(m);
            m->raise();
            m->setFocus();
        }
    } else if (PlotCurve *pc = dynamic_cast<PlotCurve *>(it)) {
        int clickedRow = -1;
        if (actionShowCurveWorksheet) {
            const QVariant prop = actionShowCurveWorksheet->property("_targetRow");
            if (prop.isValid())
                clickedRow = prop.toInt();
            actionShowCurveWorksheet->setProperty("_targetRow", -1);
        }
        if (pc->type() == Graph::Function) {
            g->createTable(pc);
        } else {
            const QString colTitle = it->title().text();
            DataCurve *dc = dynamic_cast<DataCurve *>(pc);
            Table *t = dc ? dc->table() : table(colTitle);
            if (t) {
                // Table/column names can contain underscores: resolve the owner from the
                // curve before showing it, rather than guessing from a display string.
                showTable(t->name());
                const int colIdx = t->colIndex(colTitle);
                if (colIdx >= 0) {
                    if (t->numRows() > 0)
                        t->setCellsSelected(0, colIdx, t->numRows() - 1, colIdx);
                    if (clickedRow >= 0 && clickedRow < t->numRows()) {
                        t->deselectAll();
                        t->setCellSelected(clickedRow, colIdx, true);
                        t->goToCell(clickedRow, colIdx);
                    } else if (dc && dc->startRow() > 0 && dc->startRow() < t->numRows()) {
                        // goToCell makes the cell current with ClearAndSelect, which drops the
                        // column selection made above: select the column again afterwards.
                        t->goToCell(dc->startRow(), colIdx);
                        t->setCellsSelected(0, colIdx, t->numRows() - 1, colIdx);
                    }
                }
            }
        }
    }
}

void ApplicationWindow::showCurveWorksheet()
{
    MultiLayer *ml = qobject_cast<MultiLayer *>(d_workspace.activeSubWindow());
    if (!ml)
        return;

    Graph *g = ml->activeGraph();
    if (!g)
        return;

    showCurveWorksheet(g, g->curveIndex(curveActionKey(g, actionShowCurveWorksheet)));
}

void ApplicationWindow::zoomIn()
{
    MultiLayer *plot = qobject_cast<MultiLayer *>(activeWindow());
    if (!plot || plot->isHidden())
        return;
    QPointer<ApplicationWindow> self(this);
    if (plot->isEmpty()) {
        if (!isNonInteractiveContext(this)) {
            SafeModal::warning(this, tr("Warning"),
                               tr("<h4>There are no plot layers available in this window.</h4>"
                                  "<p><h4>Please add a layer and try again!</h4>"));
        }
        if (self && self->btnPointer)
            self->btnPointer->setChecked(true);
        return;
    }

    if ((Graph *)plot->activeGraph()->isPiePlot()) {
        if (btnZoomIn->isChecked() && !isNonInteractiveContext(this))
            SafeModal::warning(this, tr("Warning"),
                               tr("This functionality is not available for pie plots!"));
        if (self && self->btnPointer)
            self->btnPointer->setChecked(true);
        return;
    }

    QWidgetList graphsList = plot->graphPtrs();
    foreach (QWidget *widget, graphsList) {
        Graph *g = (Graph *)widget;
        if (!g->isPiePlot())
            g->zoom(true);
    }
}

void ApplicationWindow::zoomOut()
{
    MultiLayer *plot = qobject_cast<MultiLayer *>(activeWindow());
    if (!plot || plot->isHidden())
        return;
    if (plot->isEmpty() || (Graph *)plot->activeGraph()->isPiePlot())
        return;

    ((Graph *)plot->activeGraph())->zoomOut();
    btnPointer->setChecked(true);
}

void ApplicationWindow::setAutoScale()
{
    MultiLayer *plot = qobject_cast<MultiLayer *>(activeWindow());
    if (!plot || plot->isHidden())
        return;
    if (plot->isEmpty()) {
        if (!isNonInteractiveContext(this)) {
            SafeModal::warning(this, tr("Warning"),
                                 tr("<h4>There are no plot layers available in this window.</h4>"));
        }
        return;
    }

    Graph *g = (Graph *)plot->activeGraph();
    if (g) {
        const QString before = plot->captureUndoSnapshot();
        g->setAutoScale();
        plot->pushUndoSnapshot(tr("Autoscale Axes"), before);
        emit modified();
    }
}

void ApplicationWindow::removePoints()
{
    if (isNonInteractiveContext(this))
        return;
    MultiLayer *plot = qobject_cast<MultiLayer *>(activeWindow());
    if (!plot || plot->isHidden())
        return;
    QPointer<ApplicationWindow> self(this);
    if (plot->isEmpty()) {
        SafeModal::warning(this, tr("Warning"),
                           tr("<h4>There are no plot layers available in this window.</h4>"
                              "<p><h4>Please add a layer and try again!</h4>"));
        if (self && self->btnPointer)
            self->btnPointer->setChecked(true);
        return;
    }

    Graph *g = (Graph *)plot->activeGraph();
    if (!g || !g->validCurvesDataSize()) {
        btnPointer->setChecked(true);
        return;
    }

    if (g->isPiePlot()) {
        SafeModal::warning(this, tr("Warning"),
                           tr("This functionality is not available for pie plots!"));
        if (self && self->btnPointer)
            self->btnPointer->setChecked(true);
        return;
    } else {
        QPointer<Graph> safeG(g);
        int choice = 1;
        {
            SafeWidgetGuard<QMessageBox> box{ QPointer<QMessageBox>(new QMessageBox(
                    QMessageBox::Warning, tr("ToriGraph"),
                    tr("This will modify the data in the worksheets!\nAre you "
                       "sure you want to continue?"),
                    QMessageBox::NoButton, this)) };
            if (box.ptr) {
                QPushButton *contBtn =
                        box.ptr->addButton(tr("Continue"), QMessageBox::AcceptRole);
                QPushButton *cancelBtn =
                        box.ptr->addButton(tr("Cancel"), QMessageBox::RejectRole);
                box.ptr->setDefaultButton(contBtn);
                box.ptr->setEscapeButton(cancelBtn);
                box.ptr->exec();
                if (box.ptr && box.ptr->clickedButton() == contBtn)
                    choice = 0;
            }
        }
        if (!self)
            return;
        switch (choice) {
        case 0:
            if (safeG) {
                safeG->setActiveTool(new DataPickerTool(safeG.data(), this, DataPickerTool::Remove,
                                                        this,
                                                        SLOT(onPlotToolStatusText(const QString &))));
            }
            break;

        case 1:
            if (self->btnPointer)
                self->btnPointer->setChecked(true);
            break;
        }
    }
}

void ApplicationWindow::movePoints()
{
    if (isNonInteractiveContext(this))
        return;
    MultiLayer *plot = qobject_cast<MultiLayer *>(activeWindow());
    if (!plot || plot->isHidden())
        return;
    QPointer<ApplicationWindow> self(this);
    if (plot->isEmpty()) {
        SafeModal::warning(this, tr("Warning"),
                           tr("<h4>There are no plot layers available in this window.</h4>"
                              "<p><h4>Please add a layer and try again!</h4>"));
        if (self && self->btnPointer)
            self->btnPointer->setChecked(true);
        return;
    }

    Graph *g = (Graph *)plot->activeGraph();
    if (!g || !g->validCurvesDataSize()) {
        btnPointer->setChecked(true);
        return;
    }

    if (g->isPiePlot()) {
        SafeModal::warning(this, tr("Warning"),
                           tr("This functionality is not available for pie plots!"));
        if (self && self->btnPointer)
            self->btnPointer->setChecked(true);
        return;
    } else {
        QPointer<Graph> safeG(g);
        int choice = 1;
        {
            SafeWidgetGuard<QMessageBox> box{ QPointer<QMessageBox>(new QMessageBox(
                    QMessageBox::Warning, tr("ToriGraph"),
                    tr("This will modify the data in the worksheets!\nAre you "
                       "sure you want to continue?"),
                    QMessageBox::NoButton, this)) };
            if (box.ptr) {
                QPushButton *contBtn =
                        box.ptr->addButton(tr("Continue"), QMessageBox::AcceptRole);
                QPushButton *cancelBtn =
                        box.ptr->addButton(tr("Cancel"), QMessageBox::RejectRole);
                box.ptr->setDefaultButton(contBtn);
                box.ptr->setEscapeButton(cancelBtn);
                box.ptr->exec();
                if (box.ptr && box.ptr->clickedButton() == contBtn)
                    choice = 0;
            }
        }
        if (!self)
            return;
        switch (choice) {
        case 0:
            if (safeG) {
                safeG->setActiveTool(new DataPickerTool(safeG.data(), this, DataPickerTool::Move,
                                                        this,
                                                        SLOT(onPlotToolStatusText(const QString &))));
            }
            break;

        case 1:
            if (self->btnPointer)
                self->btnPointer->setChecked(true);
            break;
        }
    }
}

void ApplicationWindow::showScreenReader()
{
    MultiLayer *plot = qobject_cast<MultiLayer *>(activeWindow());
    if (!plot || plot->isHidden())
        return;
    if (plot->isEmpty()) {
        if (!isNonInteractiveContext(this)) {
            QPointer<ApplicationWindow> self(this);
            SafeModal::warning(this, tr("Warning"),
                               tr("<h4>There are no plot layers available in this window.</h4>"
                                  "<p><h4>Please add a layer and try again!</h4>"));
            if (!self)
                return;
        }
        if (btnPointer)
            btnPointer->setChecked(true);
        return;
    }

    QWidgetList graphsList = plot->graphPtrs();
    foreach (QWidget *w, graphsList)
        ((Graph *)w)
                ->setActiveTool(new ScreenPickerTool((Graph *)w, this,
                                                     SLOT(onPlotToolStatusText(const QString &))));
}

void ApplicationWindow::showRangeSelectors()
{
    MultiLayer *plot = qobject_cast<MultiLayer *>(activeWindow());
    if (!plot || plot->isHidden())
        return;
    QPointer<ApplicationWindow> self(this);
    if (plot->isEmpty()) {
        if (!isNonInteractiveContext(this)) {
            SafeModal::warning(this, tr("Warning"),
                               tr("There are no plot layers available in this window!"));
        }
        if (self && self->btnPointer)
            self->btnPointer->setChecked(true);
        return;
    }

    Graph *g = (Graph *)plot->activeGraph();
    if (!g)
        return;

    if (!g->curves()) {
        if (!isNonInteractiveContext(this)) {
            SafeModal::warning(this, tr("Warning"),
                               tr("There are no curves available on this plot!"));
        }
        if (self && self->btnPointer)
            self->btnPointer->setChecked(true);
        return;
    } else if (g->isPiePlot()) {
        if (!isNonInteractiveContext(this)) {
            SafeModal::warning(this, tr("Warning"),
                               tr("This functionality is not available for pie plots!"));
        }
        if (self && self->btnPointer)
            self->btnPointer->setChecked(true);
        return;
    }

    g->enableRangeSelectors(this, SLOT(onPlotToolStatusText(const QString &)));
}

void ApplicationWindow::showCursor()
{
    MultiLayer *plot = qobject_cast<MultiLayer *>(activeWindow());
    if (!plot || plot->isHidden())
        return;
    QPointer<ApplicationWindow> self(this);
    if (plot->isEmpty()) {
        if (!isNonInteractiveContext(this)) {
            SafeModal::warning(this, tr("Warning"),
                               tr("<h4>There are no plot layers available in this window.</h4>"
                                  "<p><h4>Please add a layer and try again!</h4>"));
        }
        if (self && self->btnPointer)
            self->btnPointer->setChecked(true);
        return;
    }

    if ((Graph *)plot->activeGraph()->isPiePlot()) {
        if (!isNonInteractiveContext(this)) {
            SafeModal::warning(this, tr("Warning"),
                               tr("This functionality is not available for pie plots!"));
        }
        if (self && self->btnPointer)
            self->btnPointer->setChecked(true);
        return;
    }

    QWidgetList graphsList = plot->graphPtrs();
    foreach (QWidget *w, graphsList)
        if (!((Graph *)w)->isPiePlot() && ((Graph *)w)->validCurvesDataSize())
            ((Graph *)w)
                    ->setActiveTool(new DataPickerTool((Graph *)w, this, DataPickerTool::Display,
                                                       this,
                                                       SLOT(onPlotToolStatusText(const QString &))));
}

void ApplicationWindow::newLegend()
{
    if (!d_workspace.activeSubWindow() || !d_workspace.activeSubWindow()->inherits("MultiLayer")) {
        showUxHint(tr("Click or activate a 2D graph window first."));
        return;
    }

    MultiLayer *plot = (MultiLayer *)d_workspace.activeSubWindow();
    if (plot->isEmpty()) {
        if (!isNonInteractiveContext(this)) {
            SafeModal::warning(this, tr("Warning"),
                                 tr("<h4>There are no plot layers available in this window.</h4>"
                                    "<p><h4>Please add a layer and try again!</h4>"));
        }
        return;
    }

    Graph *g = (Graph *)plot->activeGraph();
    if (g) {
        const QString before = plot->captureUndoSnapshot();
        if (g->legend())
            g->reconstructLegend();
        else
            g->newLegend();
        plot->pushUndoSnapshot(tr("New Legend"), before);
        emit modified();
    }
}

void ApplicationWindow::addTimeStamp()
{
    // activeWindow(), not d_workspace.activeSubWindow(): the latter is null while the main
    // window is not active (never shown, or driven from a script / OLE / the Python SDK while
    // another program has the focus), and while hidden this legacy action is only run from code.
    MultiLayer *plot = qobject_cast<MultiLayer *>(activeWindow());
    if (!plot)
        return;
    if (plot->isEmpty()) {
        if (!isNonInteractiveContext(this)) {
            SafeModal::warning(this, tr("Warning"),
                                 tr("<h4>There are no plot layers available in this window.</h4>"
                                    "<p><h4>Please add a layer and try again!</h4>"));
        }
        return;
    }

    Graph *g = (Graph *)plot->activeGraph();
    if (g) {
        const QString before = plot->captureUndoSnapshot();
        g->addTimeStamp();
        plot->pushUndoSnapshot(tr("Add Time Stamp"), before);
        emit modified();
    }
}

void ApplicationWindow::disableAddText()
{
    if (actionAddText && actionAddText->isChecked() && btnPointer && dataTools) {
        QSignalBlocker blockTools(dataTools);
        btnPointer->setChecked(true);
    } else if (actionAddText) {
        actionAddText->setChecked(false);
    }
    refreshToolModeIndicator();
}

void ApplicationWindow::addText()
{
    MultiLayer *plot = qobject_cast<MultiLayer *>(activeWindow());
    if (!plot || plot->isHidden()) {
        disableAddText();
        return;
    }

    // C9: no "new layer or active layer?" question. Text goes on the active layer at the
    // clicked position and is typed in place (CanvasPicker::drawTextMarker opens the inline
    // editor). A page without layers gets a text layer, which was the only sensible answer there.
    if (plot->isEmpty()) {
        if (!isNonInteractiveContext(this))
            plot->addTextLayer(legendFrameStyle, plotLegendFont, legendTextColor, legendBackground);
        disableAddText();
        return;
    }

    Graph *g = plot->activeGraph();
    if (!g) {
        disableAddText();
        return;
    }
    plot->disableTools(g);
    if (actionAddText && !actionAddText->isChecked() && dataTools) {
        QSignalBlocker blockTools(dataTools);
        actionAddText->setChecked(true);
    }
    g->drawText(true);
    statusBar()->showMessage(
            tr("Click on the graph where the text should go, then type it (Esc to cancel)."),
            8000);
    refreshToolModeIndicator();
}

void ApplicationWindow::addImage()
{
    if (isNonInteractiveContext(this))
        return;
    if (!d_workspace.activeSubWindow() || !d_workspace.activeSubWindow()->inherits("MultiLayer")) {
        showUxHint(tr("Click or activate a 2D graph window first."));
        return;
    }

    MultiLayer *plot = (MultiLayer *)d_workspace.activeSubWindow();
    if (plot->isEmpty()) {
        SafeModal::warning(this, tr("Warning"),
                             tr("<h4>There are no plot layers available in this window.</h4>"
                                "<p><h4>Please add a layer and try again!</h4>"));
        return;
    }

    Graph *g = (Graph *)plot->activeGraph();
    if (!g)
        return;

    QPointer<MultiLayer> safePlot(plot);
    QPointer<Graph> safeG(g);
    QList<QByteArray> list = QImageReader::supportedImageFormats();
    QString filter = tr("Images") + " (", aux1, aux2;
    for (int i = 0; i < (int)list.count(); i++) {
        aux1 = " *." + list[i] + " ";
        aux2 += " *." + list[i] + ";;";
        filter += aux1;
    }
    filter += ");;" + aux2;

    QPointer<ApplicationWindow> self(this);
    QString fn = SafeModal::getOpenFileName(this, tr("Insert image from file"), imagesDirPath, filter);
    if (!self)
        return;
    if (!fn.isEmpty() && safePlot && safeG) {
        QFileInfo fi(fn);
        imagesDirPath = fi.absolutePath();

        QApplication::setOverrideCursor(QCursor(Qt::WaitCursor));
        const QString before = safePlot->captureUndoSnapshot();
        safeG->addImage(fn);
        safePlot->pushUndoSnapshot(tr("Add Image"), before);
        QApplication::restoreOverrideCursor();
        emit modified();
    }
}

void ApplicationWindow::drawLine()
{
    MultiLayer *plot = qobject_cast<MultiLayer *>(activeWindow());
    if (!plot || plot->isHidden())
        return;
    if (plot->isEmpty()) {
        if (!isNonInteractiveContext(this)) {
            QPointer<ApplicationWindow> self(this);
            SafeModal::warning(this, tr("Warning"),
                               tr("<h4>There are no plot layers available in this window.</h4>"
                                  "<p><h4>Please add a layer and try again!</h4>"));
            if (!self)
                return;
        }
        if (btnPointer)
            btnPointer->setChecked(true);
        return;
    }

    Graph *g = (Graph *)plot->activeGraph();
    if (g) {
        g->drawLine(true);
        emit modified();
    }
}

void ApplicationWindow::drawArrow()
{
    MultiLayer *plot = qobject_cast<MultiLayer *>(activeWindow());
    if (!plot || plot->isHidden())
        return;
    if (plot->isEmpty()) {
        if (!isNonInteractiveContext(this)) {
            QPointer<ApplicationWindow> self(this);
            SafeModal::warning(this, tr("Warning"),
                               tr("<h4>There are no plot layers available in this window.</h4>"
                                  "<p><h4>Please add a layer and try again!</h4>"));
            if (!self)
                return;
        }
        if (btnPointer)
            btnPointer->setChecked(true);
        return;
    }

    Graph *g = (Graph *)plot->activeGraph();
    if (g) {
        g->drawLine(true, 1);
        emit modified();
    }
}

void ApplicationWindow::showImageDialog()
{
    if (isNonInteractiveContext(this))
        return;
    if (!d_workspace.activeSubWindow() || !d_workspace.activeSubWindow()->inherits("MultiLayer"))
        return;

    MultiLayer *ml = static_cast<MultiLayer *>(d_workspace.activeSubWindow());
    Graph *g = ml->activeGraph();
    if (g) {
        ImageMarker *im = dynamic_cast<ImageMarker *>(g->selectedMarkerPtr());
        if (!im)
            return;

        ModalMultiLayerUndoHelper undoHelper(ml, tr("Edit Annotation"));
        ImageDialog *id = new ImageDialog(this);
        id->setAttribute(Qt::WA_DeleteOnClose);
        connect(id, SIGNAL(setGeometry(int, int, int, int)), g,
                SLOT(updateImageMarker(int, int, int, int)));
        id->setWindowIcon(QApplication::windowIcon().isNull() ? QIcon(QStringLiteral(":/appicon")) : QApplication::windowIcon());
        id->setOrigin(im->origin());
        id->setSize(im->size());
        id->exec();
        undoHelper.commitIfChanged();
    }
}

void ApplicationWindow::showLayerDialog()
{
    if (isNonInteractiveContext(this))
        return;
    if (!d_workspace.activeSubWindow() || !d_workspace.activeSubWindow()->inherits("MultiLayer"))
        return;

    MultiLayer *plot = (MultiLayer *)d_workspace.activeSubWindow();
    if (plot->isEmpty()) {
        SafeModal::warning(this, tr("Warning"),
                             tr("There are no plot layers available in this window."));
        return;
    }

    LayerDialog *id = new LayerDialog(this);
    id->setAttribute(Qt::WA_DeleteOnClose);
    id->setProperty("targetMultiLayerPtr", QVariant::fromValue(static_cast<QObject *>(plot)));
    id->setMultiLayer(plot);
    id->exec();
}

void ApplicationWindow::showPlotGeometryDialog()
{
    if (isNonInteractiveContext(this))
        return;
    if (!d_workspace.activeSubWindow() || !d_workspace.activeSubWindow()->inherits("MultiLayer"))
        return;

    MultiLayer *plot = (MultiLayer *)d_workspace.activeSubWindow();
    Graph *g = plot->activeGraph();
    if (g) {
        ModalMultiLayerUndoHelper undoHelper(plot, tr("Layer Geometry"));
        ImageDialog *id = new ImageDialog(this);
        id->setAttribute(Qt::WA_DeleteOnClose);
        connect(id, SIGNAL(setGeometry(int, int, int, int)), plot,
                SLOT(setGraphGeometry(int, int, int, int)));
        id->setWindowIcon(QApplication::windowIcon().isNull() ? QIcon(QStringLiteral(":/appicon")) : QApplication::windowIcon());
        id->setWindowTitle(tr("Layer Geometry"));
        id->setOrigin(g->pos());
        id->setSize(g->plotWidget()->size());
        id->exec();
        undoHelper.commitIfChanged();
    }
}

void ApplicationWindow::showTextDialog()
{
    if (isNonInteractiveContext(this))
        return;
    if (!d_workspace.activeSubWindow() || !d_workspace.activeSubWindow()->inherits("MultiLayer"))
        return;

    MultiLayer *ml = static_cast<MultiLayer *>(d_workspace.activeSubWindow());
    Graph *g = ml->activeGraph();
    if (g) {
        Legend *m = dynamic_cast<Legend *>(g->selectedMarkerPtr());
        if (!m)
            return;

        const QString undoLbl = (m == g->legend()) ? tr("Modify Legend") : tr("Edit Annotation");
        ModalMultiLayerUndoHelper undoHelper(ml, undoLbl);
        TextDialog *td = new TextDialog(TextDialog::TextMarker, this, Qt::Widget);
        td->setAttribute(Qt::WA_DeleteOnClose);
        td->setProperty("targetMultiLayerPtr", QVariant::fromValue(static_cast<QObject *>(ml)));
        connect(td,
                SIGNAL(values(const QString &, int, int, const QFont &, const QColor &,
                              const QColor &)),
                g,
                SLOT(updateTextMarker(const QString &, int, int, const QFont &, const QColor &,
                                      const QColor &)));

        td->setWindowIcon(QApplication::windowIcon().isNull() ? QIcon(QStringLiteral(":/appicon")) : QApplication::windowIcon());
        td->setText(m->text());
        td->setFont(m->font());
        td->setTextColor(m->textColor());
        td->setBackgroundColor(m->backgroundColor());
        td->setBackgroundType(m->frameStyle());
        td->setAngle(m->angle());
        ToriUx::positionDialogBesideGraph(td, ml, this);
        td->exec();
        undoHelper.commitIfChanged();
    }
}

void ApplicationWindow::showLineDialog()
{
    if (isNonInteractiveContext(this))
        return;
    if (!d_workspace.activeSubWindow() || !d_workspace.activeSubWindow()->inherits("MultiLayer"))
        return;

    MultiLayer *ml = static_cast<MultiLayer *>(d_workspace.activeSubWindow());
    Graph *g = ml->activeGraph();
    if (g) {
        ArrowMarker *lm = dynamic_cast<ArrowMarker *>(g->selectedMarkerPtr());
        if (!lm)
            return;

        ModalMultiLayerUndoHelper undoHelper(ml, tr("Edit Annotation"));
        LineDialog *ld = new LineDialog(lm, this);
        ld->setAttribute(Qt::WA_DeleteOnClose);
        ld->setProperty("targetMultiLayerPtr", QVariant::fromValue(static_cast<QObject *>(ml)));
        ToriUx::positionDialogBesideGraph(ld, ml, this);
        ld->exec();
        undoHelper.commitIfChanged();
    }
}

void ApplicationWindow::showPlotWizard()
{
    if (isNonInteractiveContext(this))
        return;

    if (tableWindows().count() > 0) {
        PlotWizard *pw = new PlotWizard(this, Qt::Widget);
        pw->setAttribute(Qt::WA_DeleteOnClose);
        connect(pw, SIGNAL(plot(const QStringList &)), this,
                SLOT(multilayerPlot(const QStringList &)));

        pw->insertTablesList(tableWindows());
        // TODO: string list -> Column * list
        pw->setColumnsList(columnsList());
        pw->changeColumnsList(tableWindows()[0]);
        pw->exec();
    } else
        SafeModal::warning(this, tr("Warning"),
                             tr("<h4>There are no tables available in this project.</h4>"
                                "<p><h4>Please create a table and try again!</h4>"));
}

void ApplicationWindow::setCurveFullRange()
{
    if (!d_workspace.activeSubWindow() || !d_workspace.activeSubWindow()->inherits("MultiLayer"))
        return;

    MultiLayer *ml = static_cast<MultiLayer *>(d_workspace.activeSubWindow());
    Graph *g = ml->activeGraph();
    if (!g)
        return;

    const int curve = g->curveIndex(curveActionKey(g, actionCurveFullRange));
    if (curve < 0)
        return;

    const QString before = ml->captureUndoSnapshot();
    g->setCurveFullRange(curve);
    ml->pushUndoSnapshot(tr("Change Curve Range"), before);
    emit modified();
}

void ApplicationWindow::showCurveRangeDialog()
{
    if (isNonInteractiveContext(this))
        return;

    MultiLayer *ml = qobject_cast<MultiLayer *>(d_workspace.activeSubWindow());
    if (!ml)
        return;

    Graph *g = ml->activeGraph();
    if (!g)
        return;

    const int curve = g->curveIndex(curveActionKey(g, actionEditCurveRange));
    if (curve >= 0)
        showCurveRangeDialog(g, curve);
}

CurveRangeDialog *ApplicationWindow::showCurveRangeDialog(Graph *g, int curve)
{
    if (!g || isNonInteractiveContext(this))
        return 0;

    CurveRangeDialog *crd = new CurveRangeDialog(this);
    crd->setAttribute(Qt::WA_DeleteOnClose);
    if (MultiLayer *ml = g->multiLayerParent())
        crd->setProperty("targetMultiLayerPtr", QVariant::fromValue(static_cast<QObject *>(ml)));
    crd->setCurveToModify(g, curve);
    crd->show();
    return crd;
}

void ApplicationWindow::showFunctionDialog()
{
    if (isNonInteractiveContext(this))
        return;

    MultiLayer *ml = qobject_cast<MultiLayer *>(d_workspace.activeSubWindow());
    if (!ml) {
        showUxHint(tr("Click or activate a 2D graph window first."));
        return;
    }

    Graph *g = ml->activeGraph();
    if (!g)
        return;

    showFunctionDialog(g, g->curveIndex(curveActionKey(g, actionEditFunction)));
}

void ApplicationWindow::showFunctionDialog(Graph *g, int curve)
{
    if (!g || isNonInteractiveContext(this))
        return;

    FunctionDialog *fd = functionDialog();
    if (!fd)
        return;
    if (MultiLayer *ml = g->multiLayerParent())
        fd->setProperty("targetMultiLayerPtr", QVariant::fromValue(static_cast<QObject *>(ml)));
    fd->setWindowTitle(tr("Edit function"));
    fd->setCurveToModify(g, curve);
}

FunctionDialog *ApplicationWindow::functionDialog()
{
    if (isNonInteractiveContext(this))
        return 0;

    FunctionDialog *fd = new FunctionDialog(this);
    fd->setAttribute(Qt::WA_DeleteOnClose);
    connect(fd, SIGNAL(clearParamFunctionsList()), this, SLOT(clearParamFunctionsList()));
    connect(fd, SIGNAL(clearPolarFunctionsList()), this, SLOT(clearPolarFunctionsList()));

    fd->insertParamFunctionsList(xFunctions, yFunctions);
    fd->insertPolarFunctionsList(rFunctions, thetaFunctions);
    fd->show();
    fd->activateWindow();
    return fd;
}

void ApplicationWindow::addFunctionCurve()
{
    if (isNonInteractiveContext(this))
        return;

    QWidget *w = d_workspace.activeSubWindow();
    if (!w || !w->inherits("MultiLayer"))
        return;

    if (((MultiLayer *)w)->isEmpty()) {
        SafeModal::warning(this, tr("Warning"),
                             tr("<h4>There are no plot layers available in this window.</h4>"
                                "<p><h4>Please add a layer and try again!</h4>"));
        return;
    }

    Graph *g = ((MultiLayer *)w)->activeGraph();
    if (g) {
        FunctionDialog *fd = functionDialog();
        if (fd) {
            fd->setProperty("targetMultiLayerPtr",
                            QVariant::fromValue(static_cast<QObject *>(static_cast<MultiLayer *>(w))));
            fd->setGraph(g);
        }
    }
}

void ApplicationWindow::updateFunctionLists(int type, QStringList &formulas)
{
    int maxListSize = 10;
    if (type == 2) {
        rFunctions.removeAll(formulas[0]);
        rFunctions.push_front(formulas[0]);

        thetaFunctions.removeAll(formulas[1]);
        thetaFunctions.push_front(formulas[1]);

        while ((int)rFunctions.size() > maxListSize)
            rFunctions.pop_back();
        while ((int)thetaFunctions.size() > maxListSize)
            thetaFunctions.pop_back();
    } else if (type == 1) {
        xFunctions.removeAll(formulas[0]);
        xFunctions.push_front(formulas[0]);

        yFunctions.removeAll(formulas[1]);
        yFunctions.push_front(formulas[1]);

        while ((int)xFunctions.size() > maxListSize)
            xFunctions.pop_back();
        while ((int)yFunctions.size() > maxListSize)
            yFunctions.pop_back();
    }
}

bool ApplicationWindow::newFunctionPlot(int type, QStringList &formulas, const QString &var,
                                        QList<double> &ranges, int points)
{
    MultiLayer *ml = newGraph();
    if (!ml)
        return false;

    if (!ml->activeGraph()->addFunctionCurve(this, type, formulas, var, ranges, points))
        return false;

    updateFunctionLists(type, formulas);
    return true;
}

void ApplicationWindow::setFramed3DPlot()
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D")) {
        ((Graph3D *)d_workspace.activeSubWindow())->setFramed();
        actionShowAxisDialog->setEnabled(true);
    }
}

void ApplicationWindow::setBoxed3DPlot()
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D")) {
        ((Graph3D *)d_workspace.activeSubWindow())->setBoxed();
        actionShowAxisDialog->setEnabled(true);
    }
}

void ApplicationWindow::removeAxes3DPlot()
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D")) {
        ((Graph3D *)d_workspace.activeSubWindow())->setNoAxes();
        actionShowAxisDialog->setEnabled(false);
    }
}

void ApplicationWindow::removeGrid3DPlot()
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D"))
        ((Graph3D *)d_workspace.activeSubWindow())->setNoGrid();
}

void ApplicationWindow::setHiddenLineGrid3DPlot()
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D"))
        ((Graph3D *)d_workspace.activeSubWindow())->setHiddenLineGrid();
}

void ApplicationWindow::setPoints3DPlot()
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D"))
        ((Graph3D *)d_workspace.activeSubWindow())->setPointsMesh();
}

void ApplicationWindow::setCones3DPlot()
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D"))
        ((Graph3D *)d_workspace.activeSubWindow())->setConesMesh();
}

void ApplicationWindow::setCrosses3DPlot()
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D"))
        ((Graph3D *)d_workspace.activeSubWindow())->setCrossMesh();
}

void ApplicationWindow::setBars3DPlot()
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D"))
        ((Graph3D *)d_workspace.activeSubWindow())->setBarsPlot();
}

void ApplicationWindow::setLineGrid3DPlot()
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D"))
        ((Graph3D *)d_workspace.activeSubWindow())->setLineGrid();
}

void ApplicationWindow::setFilledMesh3DPlot()
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D"))
        ((Graph3D *)d_workspace.activeSubWindow())->setFilledMesh();
}

void ApplicationWindow::setFloorData3DPlot()
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D"))
        ((Graph3D *)d_workspace.activeSubWindow())->setFloorData();
}

void ApplicationWindow::setFloorIso3DPlot()
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D"))
        ((Graph3D *)d_workspace.activeSubWindow())->setFloorIsolines();
}

void ApplicationWindow::setEmptyFloor3DPlot()
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D"))
        ((Graph3D *)d_workspace.activeSubWindow())->setEmptyFloor();
}

void ApplicationWindow::setFrontGrid3DPlot(bool on)
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D"))
        ((Graph3D *)d_workspace.activeSubWindow())->setFrontGrid(on);
}

void ApplicationWindow::setBackGrid3DPlot(bool on)
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D"))
        ((Graph3D *)d_workspace.activeSubWindow())->setBackGrid(on);
}

void ApplicationWindow::setFloorGrid3DPlot(bool on)
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D"))
        ((Graph3D *)d_workspace.activeSubWindow())->setFloorGrid(on);
}

void ApplicationWindow::setCeilGrid3DPlot(bool on)
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D"))
        ((Graph3D *)d_workspace.activeSubWindow())->setCeilGrid(on);
}

void ApplicationWindow::setRightGrid3DPlot(bool on)
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D"))
        ((Graph3D *)d_workspace.activeSubWindow())->setRightGrid(on);
}

void ApplicationWindow::setLeftGrid3DPlot(bool on)
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D"))
        ((Graph3D *)d_workspace.activeSubWindow())->setLeftGrid(on);
}

void ApplicationWindow::pickPlotStyle(QAction *action)
{
    if (!action)
        return;

    if (action == polygon) {
        removeGrid3DPlot();
    } else if (action == filledmesh) {
        setFilledMesh3DPlot();
    } else if (action == wireframe) {
        setLineGrid3DPlot();
    } else if (action == hiddenline) {
        setHiddenLineGrid3DPlot();
    } else if (action == pointstyle) {
        setPoints3DPlot();
    } else if (action == conestyle) {
        setCones3DPlot();
    } else if (action == crossHairStyle) {
        setCrosses3DPlot();
    } else if (action == barstyle) {
        setBars3DPlot();
    }
    emit modified();
}

void ApplicationWindow::pickCoordSystem(QAction *action)
{
    if (!action)
        return;

    if (action == Box || action == Frame) {
        if (action == Box)
            setBoxed3DPlot();
        if (action == Frame)
            setFramed3DPlot();
        grids->setEnabled(true);
    } else if (action == None) {
        removeAxes3DPlot();
        grids->setEnabled(false);
    }

    emit modified();
}

void ApplicationWindow::pickFloorStyle(QAction *action)
{
    if (!action)
        return;

    if (action == floordata) {
        setFloorData3DPlot();
    } else if (action == flooriso) {
        setFloorIso3DPlot();
    } else {
        setEmptyFloor3DPlot();
    }

    emit modified();
}

void ApplicationWindow::pixelLineProfile()
{
    if (isNonInteractiveContext(this))
        return;

    MultiLayer *ml = qobject_cast<MultiLayer *>(d_workspace.activeSubWindow());
    if (!ml)
        return;

    Graph *g = ml->activeGraph();
    if (!g)
        return;

    if (!dynamic_cast<ImageMarker *>(g->selectedMarkerPtr())) {
        SafeModal::warning(this, tr("Pixel selection warning"),
                             tr("Please select an image marker first."));
        return;
    }

    QPointer<ApplicationWindow> self(this);
    QPointer<Graph> gGuard(g);
    bool ok = false;
    int res = SafeModal::getInt(this, tr("Set the number of pixels to average"),
                                tr("Number of averaged pixels"), 1, 1, 2000, 2, &ok);
    if (!ok || !self || !gGuard)
        return;

    if (!dynamic_cast<ImageMarker *>(gGuard->selectedMarkerPtr())) {
        SafeModal::warning(this, tr("Pixel selection warning"),
                             tr("Please select an image marker first."));
        return;
    }

    LineProfileTool *lpt = new LineProfileTool(gGuard, res);
    connect(lpt, SIGNAL(createTablePlot(const QString &, const QString &, QList<Column *>)), this,
            SLOT(newWrksheetPlot(const QString &, const QString &, QList<Column *>)));
    gGuard->setActiveTool(lpt);
}

void ApplicationWindow::intensityTable()
{
    MultiLayer *ml = qobject_cast<MultiLayer *>(d_workspace.activeSubWindow());
    if (!ml)
        return;

    Graph *g = ml->activeGraph();
    if (g)
        g->showIntensityTable();
}

void ApplicationWindow::autoArrangeLayers()
{
    MultiLayer *plot = qobject_cast<MultiLayer *>(d_workspace.activeSubWindow());
    if (!plot)
        return;

    const QString before = plot->captureUndoSnapshot();
    plot->setMargins(5, 5, 5, 5);
    plot->setSpacing(5, 5);
    // Panels that fill their grid keep its rows and columns (stacked panels, shared axes).
    int panels = 0;
    for (Graph *g : plot->layersList()) {
        if (g && !g->linkedParentLayer() && !plot->isInsetLayer(g))
            ++panels;
    }
    const int rows = plot->getRows(), cols = plot->getCols();
    const bool inGrid = panels >= cols && panels > (rows - 1) * cols && panels <= rows * cols;
    plot->arrangeLayers(!inGrid, false);
    plot->pushUndoSnapshot(tr("Automatic Layout"), before);
    emit modified();
}

namespace {

bool addAxisLayerToActiveGraph(ApplicationWindow *app, MultiLayer::AxisLayerPreset preset,
                               const QString &undoLabel, const QString &statusMsg)
{
    if (!app)
        return false;
    QWidget *w = app->activeWindow();
    MultiLayer *ml = (w && w->inherits("MultiLayer")) ? static_cast<MultiLayer *>(w) : nullptr;
    if (!ml)
        return false;

    const QString before = ml->captureUndoSnapshot();
    Graph *child = ml->addAxisLayer(preset, ml->activeGraph());
    if (!child)
        return false;

    if (preset == MultiLayer::AxisStandardBottomLeft) {
        app->setPreferences(child);
        child->enableAxis(QwtPlot::xBottom, true);
        child->enableAxis(QwtPlot::yLeft, true);
        child->setAxisBackboneVisible(QwtPlot::xBottom, true);
        child->setAxisBackboneVisible(QwtPlot::yLeft, true);
    }
    ml->setActiveGraph(child);
    ml->pushUndoSnapshot(undoLabel, before);
    if (GraphInspectorDock *dock = app->graphInspectorDock()) {
        if (dock->targetMultiLayer() == ml)
            dock->setTargetMultiLayer(ml, true);
    }
    if (app->statusBar() && !statusMsg.isEmpty())
        app->statusBar()->showMessage(statusMsg.arg(ml->name()), 3500);
    return true;
}

bool cloneCurveBetweenGraphs(ApplicationWindow *app, Graph *src, int curveIdx, Graph *dst)
{
    if (!src || !dst || curveIdx < 0 || curveIdx >= src->curves())
        return false;
    QwtPlotCurve *srcCurve = src->curve(curveIdx);
    if (!srcCurve)
        return false;
    const int cType = src->curveType(curveIdx);
    if (cType == Graph::ErrorBars || cType == Graph::Pie || cType == Graph::Box)
        return false;

    QwtPlotCurve *dstCurve = nullptr;
    if (DataCurve *dc = dynamic_cast<DataCurve *>(srcCurve)) {
        if (!dc->table())
            return false;
        if (!dst->insertCurve(dc->table(), dc->xColumnName(), dc->yColumnName(), cType,
                              dc->startRow(), dc->endRow(), false, dc->numbersInText()))
            return false;
        dstCurve = dst->curve(dst->curves() - 1);
    } else if (FunctionCurve *srcFc = dynamic_cast<FunctionCurve *>(srcCurve)) {
        const int n = srcFc->dataSize();
        if (n <= 0)
            return false;
        auto *dstFc = new FunctionCurve(app, srcFc->functionType(), srcFc->title().text());
        dstFc->copy(srcFc);
        QVector<double> xv(n), yv(n);
        for (int j = 0; j < n; ++j) {
            xv[j] = srcFc->x(j);
            yv[j] = srcFc->y(j);
        }
        dstFc->setData(xv.constData(), yv.constData(), n);
        dst->insertPlotItem(dstFc, Graph::Function);
        dstCurve = dstFc;
    } else {
        const int n = srcCurve->dataSize();
        if (n <= 0)
            return false;
        const int safeType = (cType == Graph::Function) ? Graph::Line : cType;
        PlotCurve *pc = new PlotCurve(srcCurve->title().text());
        pc->setType(safeType);
        QVector<double> xv(n), yv(n);
        for (int j = 0; j < n; ++j) {
            xv[j] = srcCurve->x(j);
            yv[j] = srcCurve->y(j);
        }
        pc->setData(xv.constData(), yv.constData(), n);
        dst->insertPlotItem(pc, safeType);
        dstCurve = pc;
    }

    if (!dstCurve)
        return false;
    dstCurve->setAxis(srcCurve->xAxis(), srcCurve->yAxis());
    dstCurve->setPen(srcCurve->pen());
    dstCurve->setSymbol(srcCurve->symbol());
    dstCurve->setBrush(srcCurve->brush());
    dstCurve->setStyle(srcCurve->style());
    if (PlotCurve *srcPc = dynamic_cast<PlotCurve *>(srcCurve)) {
        if (PlotCurve *dstPc = dynamic_cast<PlotCurve *>(dstCurve)) {
            dstPc->setSymbolSkip(srcPc->symbolSkip());
            if (dynamic_cast<DataCurve *>(dstCurve))
                dstPc->applyStackTransformOf(srcPc); // read from the table, not shifted yet
            else
                dstPc->copyStackTransform(srcPc);
        }
    }
    return true;
}

} // namespace

void ApplicationWindow::addLayer()
{
    if (!d_workspace.activeSubWindow() || !d_workspace.activeSubWindow()->inherits("MultiLayer"))
        return;

    QPointer<MultiLayer> plot = static_cast<MultiLayer *>(d_workspace.activeSubWindow());
    if (!plot)
        return;
    if (addAxisLayerToActiveGraph(this, MultiLayer::AxisStandardBottomLeft, tr("Add Layer"),
                                  tr("Added standard layer to %1."))) {
        emit modified();
    }
}

void ApplicationWindow::addLinkedTopXLayer()
{
    if (addAxisLayerToActiveGraph(this, MultiLayer::AxisLinkedTopX, tr("Add Linked Layer"),
                                  tr("Added linked top-X axis layer to %1."))) {
        emit modified();
    }
}

void ApplicationWindow::addLinkedRightYLayer()
{
    if (addAxisLayerToActiveGraph(this, MultiLayer::AxisLinkedRightY, tr("Add Linked Layer"),
                                  tr("Added linked right-Y axis layer to %1."))) {
        emit modified();
    }
}

void ApplicationWindow::addIndependentRightYLayer()
{
    if (addAxisLayerToActiveGraph(this, MultiLayer::AxisIndependentRightY, tr("Add Layer"),
                                  tr("Added independent right-Y axis layer to %1."))) {
        emit modified();
    }
}

void ApplicationWindow::addIndependentTopXLayer()
{
    if (addAxisLayerToActiveGraph(this, MultiLayer::AxisIndependentTopX, tr("Add Layer"),
                                  tr("Added independent top-X axis layer to %1."))) {
        emit modified();
    }
}

void ApplicationWindow::addIndependentTopRightLayer()
{
    if (addAxisLayerToActiveGraph(this, MultiLayer::AxisIndependentTopRight, tr("Add Layer"),
                                  tr("Added independent top-X / right-Y axis layer to %1."))) {
        emit modified();
    }
}

void ApplicationWindow::extractToGraph()
{
    QWidget *w = d_workspace.activeSubWindow();
    MultiLayer *ml = (w && w->inherits("MultiLayer")) ? static_cast<MultiLayer *>(w) : nullptr;
    if (!ml)
        return;
    Graph *srcG = ml->activeGraph() ? ml->activeGraph() : ml->layer(1);
    if (!srcG)
        return;

    MultiLayer *dstMl = new MultiLayer(QString(), &d_workspace, nullptr);
    dstMl->setAttribute(Qt::WA_DeleteOnClose);
    initMultilayerPlot(dstMl, generateUniqueName(defaultGraphBaseName()));
    if (ml->canvasWidget() && dstMl->canvasWidget())
        dstMl->canvasWidget()->resize(ml->canvasWidget()->size());
    Graph *dstG = dstMl->addLayer(srcG->pos().x(), srcG->pos().y(), srcG->width(), srcG->height());
    if (!dstG) {
        dstMl->deleteLater();
        return;
    }
    setPreferences(dstG);
    dstG->copy(this, srcG);
    if (srcG->plotWidget() && dstG->plotWidget()) {
        for (int a = 0; a < QwtPlot::axisCnt; ++a) {
            if (const QwtScaleWidget *ssw = srcG->plotWidget()->axisWidget(a)) {
                if (QwtScaleWidget *dsw = dstG->plotWidget()->axisWidget(a))
                    dsw->setSpacing(ssw->spacing());
            }
        }
    }
    if (RecalcManager *rm = RecalcManager::instance(this))
        rm->copyLinksToGraph(this, dstG, rm->saveLinksXmlForGraph(srcG));
    dstMl->resize(ml->size());
    dstG->replot();
    dstMl->refreshLayerButtonBadges();
    dstMl->show();
    d_workspace.setActiveSubWindow(dstMl);
    if (statusBar())
        statusBar()->showMessage(tr("Extracted active layer to new graph %1.").arg(dstMl->name()),
                                 3500);
    emit modified();
}

void ApplicationWindow::extractToLayers()
{
    QWidget *w = d_workspace.activeSubWindow();
    MultiLayer *ml = (w && w->inherits("MultiLayer")) ? static_cast<MultiLayer *>(w) : nullptr;
    if (!ml)
        return;
    Graph *srcG = ml->activeGraph() ? ml->activeGraph() : ml->layer(1);
    if (!srcG)
        return;

    QList<int> curveIndices;
    for (int i = 0; i < srcG->curves(); ++i) {
        const int ct = srcG->curveType(i);
        if (ct != Graph::ErrorBars && ct != Graph::Pie && ct != Graph::Box && srcG->curve(i))
            curveIndices.append(i);
    }
    if (curveIndices.size() < 2) {
        showUxHint(tr("At least two curves are required to extract to layers."));
        return;
    }

    const QString before = ml->captureUndoSnapshot();
    const QRect srcGeo = srcG->geometry();
    QList<Graph *> createdLayers;
    QList<QwtPlotCurve *> clonedCurves;
    for (int k = 1; k < curveIndices.size(); ++k) {
        const int srcIdx = curveIndices[k];
        QwtPlotCurve *srcCv = srcG->curve(srcIdx);
        if (!srcCv)
            continue;
        Graph *dstG = ml->addLayer(srcGeo.x(), srcGeo.y(), srcGeo.width(), srcGeo.height());
        if (!dstG)
            continue;
        setPreferences(dstG);
        if (cloneCurveBetweenGraphs(this, srcG, srcIdx, dstG)) {
            dstG->setAutoScale();
            dstG->refreshAutoAxisTitlesFromColumns();
            dstG->trackRightAxisCurveColor();
            dstG->replot();
            createdLayers.append(dstG);
            clonedCurves.append(srcCv);
        } else {
            ml->setActiveGraph(dstG);
            ml->removeLayer();
        }
    }
    if (createdLayers.isEmpty()) {
        ml->setActiveGraph(srcG);
        return;
    }
    for (QwtPlotCurve *cv : clonedCurves) {
        for (int ci = srcG->curves() - 1; ci >= 0; --ci) {
            if (srcG->curve(ci) == cv) {
                srcG->removeCurve(ci);
                break;
            }
        }
    }
    srcG->setAutoScale();
    srcG->refreshAutoAxisTitlesFromColumns();
    srcG->replot();

    ml->arrangeLayers(true, false);
    ml->setActiveGraph(createdLayers.first());
    ml->refreshLayerButtonBadges();
    ml->pushUndoSnapshot(tr("Extract to Layers"), before);
    if (d_graph_inspector_dock && d_graph_inspector_dock->targetMultiLayer() == ml)
        d_graph_inspector_dock->setTargetMultiLayer(ml, true);
    if (statusBar())
        statusBar()->showMessage(tr("Extracted %1 curves to separate layers in %2.")
                                         .arg(clonedCurves.size() + 1)
                                         .arg(ml->name()),
                                 3500);
    emit modified();
}

void ApplicationWindow::deleteLayer()
{
    QPointer<MultiLayer> ml = qobject_cast<MultiLayer *>(d_workspace.activeSubWindow());
    if (!ml)
        return;

    const int beforeLayers = ml->layers();
    const QString before = ml->captureUndoSnapshot();
    if (isNonInteractiveContext(this)) {
        ml->removeLayer();
    } else {
        ml->confirmRemoveLayer();
    }
    if (ml && ml->layers() != beforeLayers) {
        ml->pushUndoSnapshot(tr("Remove Layer"), before);
        emit modified();
    }
}

void ApplicationWindow::pickPointerCursor()
{
    btnPointer->setChecked(true);
    if (MultiLayer *m = qobject_cast<MultiLayer *>(activeWindow())) {
        m->disableTools(m->activeGraph());
    }
    refreshToolModeIndicator();
}

void ApplicationWindow::pickDataTool(QAction *action)
{
    if (!action)
        return;

    MultiLayer *m = qobject_cast<MultiLayer *>(activeWindow());
    if (!m || m->isHidden()) {
        showUxHint(tr("Click or activate a 2D graph window first."));
        return;
    }

    Graph *g = m->activeGraph();
    if (!g)
        return;

    m->disableTools(g);

    if (action == btnCursor)
        showCursor();
    else if (action == btnSelect)
        showRangeSelectors();
    else if (action == btnPicker)
        showScreenReader();
    else if (action == btnMovePoints)
        movePoints();
    else if (action == btnRemovePoints)
        removePoints();
    else if (action == btnMaskPoints)
        maskDataPointsTool();
    else if (action == btnUnmaskPoints)
        unmaskDataPointsTool();
    else if (action == btnZoomIn)
        zoomIn();
    else if (action == btnZoomOut)
        zoomOut();
    else if (action == btnArrow)
        drawArrow();
    else if (action == btnLine)
        drawLine();
    else if (action == actionAddText)
        addText();
    refreshToolModeIndicator();
}

void ApplicationWindow::connectSurfacePlot(Graph3D *plot)
{
    connect(plot, SIGNAL(showTitleBarMenu()), this, SLOT(showWindowTitleBarMenu()));
    connect(plot, SIGNAL(showContextMenu()), this, SLOT(showWindowContextMenu()));
    connect(plot, SIGNAL(showOptionsDialog()), this, SLOT(showPlot3dDialog()));
    connect(plot, SIGNAL(closedWindow(MyWidget *)), this, SLOT(closeWindow(MyWidget *)));
    connect(plot, SIGNAL(hiddenWindow(MyWidget *)), this, SLOT(hideWindow(MyWidget *)));
    connect(plot, SIGNAL(statusChanged(MyWidget *)), this, SLOT(updateWindowStatus(MyWidget *)));
    connect(plot, SIGNAL(modified()), this, SIGNAL(modified()));
    connect(plot, SIGNAL(custom3DActions(MyWidget *)), this, SLOT(custom3DActions(MyWidget *)));

    plot->askOnCloseEvent(confirmClosePlot3D);
}

void ApplicationWindow::connectMultilayerPlot(MultiLayer *g)
{
    connect(g, SIGNAL(showTitleBarMenu()), this, SLOT(showWindowTitleBarMenu()));
    connect(g, SIGNAL(showTextDialog()), this, SLOT(showTextDialog()));
    connect(g, SIGNAL(showPlotDialog(int)), this, SLOT(showPlotDialog(int)));
    connect(g, SIGNAL(showScaleDialog(int)), this, SLOT(showScalePageFromAxisDialog(int)));
    connect(g, SIGNAL(showAxisDialog(int)), this, SLOT(showAxisPageFromAxisDialog(int)));
    connect(g, SIGNAL(showCurveContextMenu(int)), this, SLOT(showCurveContextMenu(int)));
    connect(g, SIGNAL(showWindowContextMenu()), this, SLOT(showWindowContextMenu()));
    connect(g, SIGNAL(showCurvesDialog()), this, SLOT(showCurvesDialog()));
    connect(g, SIGNAL(drawLineEnded(bool)), btnPointer, SLOT(setChecked(bool)));
    connect(g, SIGNAL(drawTextOff()), this, SLOT(disableAddText()));
    connect(g, SIGNAL(showXAxisTitleDialog()), this, SLOT(showXAxisTitleDialog()));
    connect(g, SIGNAL(showYAxisTitleDialog()), this, SLOT(showYAxisTitleDialog()));
    connect(g, SIGNAL(showRightAxisTitleDialog()), this, SLOT(showRightAxisTitleDialog()));
    connect(g, SIGNAL(showTopAxisTitleDialog()), this, SLOT(showTopAxisTitleDialog()));
    connect(g, SIGNAL(showMarkerPopupMenu()), this, SLOT(showMarkerPopupMenu()));
    connect(g, SIGNAL(closedWindow(MyWidget *)), this, SLOT(closeWindow(MyWidget *)));
    connect(g, SIGNAL(hiddenWindow(MyWidget *)), this, SLOT(hideWindow(MyWidget *)));
    connect(g, SIGNAL(statusChanged(MyWidget *)), this, SLOT(updateWindowStatus(MyWidget *)));
    connect(g, SIGNAL(cursorInfo(const QString &)), d_status_info, SLOT(setText(const QString &)));
    connect(g, SIGNAL(showImageDialog()), this, SLOT(showImageDialog()));
    connect(g, SIGNAL(createTable(const QString &, const QString &, QList<Column *>)), this,
            SLOT(newTable(const QString &, const QString &, QList<Column *>)));
    connect(g, SIGNAL(viewTitleDialog()), this, SLOT(showTitleDialog()));
    connect(g, SIGNAL(modifiedWindow(MyWidget *)), this, SLOT(modifiedProject(MyWidget *)));
    connect(g, SIGNAL(modifiedPlot()), this, SLOT(modifiedProject()));
    connect(g, SIGNAL(showLineDialog()), this, SLOT(showLineDialog()));
    connect(g, SIGNAL(showGeometryDialog()), this, SLOT(showPlotGeometryDialog()));
    connect(g, SIGNAL(pasteMarker()), this, SLOT(pasteSelection()));
    connect(g, SIGNAL(showGraphContextMenu()), this, SLOT(showGraphContextMenu()));
    connect(g, SIGNAL(showLayerButtonContextMenu()), this, SLOT(showLayerButtonContextMenu()));
    connect(g, SIGNAL(createIntensityTable(const QImage &, const QString &)), this,
            SLOT(importImage(const QImage &, const QString &)));
    connect(g, SIGNAL(setPointerCursor()), this, SLOT(pickPointerCursor()));

    if (QUndoStack *us = g->undoStack()) {
        connect(us, &QUndoStack::canUndoChanged, this,
                [this](bool) { updateUndoRedoActionsForActiveWindow(); });
        connect(us, &QUndoStack::canRedoChanged, this,
                [this](bool) { updateUndoRedoActionsForActiveWindow(); });
        connect(us, &QUndoStack::indexChanged, this, [this](int) {
            undoHistoryChangedElsewhere(); // an edit of this graph is newer than a deletion
            updateUndoRedoActionsForActiveWindow();
        });
    }

    g->askOnCloseEvent(confirmClosePlot2D);
    g->removeEventFilter(this);
    g->installEventFilter(this);
}

Graph3D *ApplicationWindow::openMatrixPlot3D(const QString &caption, const QString &matrix_name,
                                             double xl, double xr, double yl, double yr, double zl,
                                             double zr)
{
    QString name = matrix_name;
    name.remove("matrix<", Qt::CaseSensitive);
    name.remove(">");
    Matrix *m = matrix(name);
    if (!m)
        return 0;

    QString label = caption;
    while (alreadyUsedName(label))
        label = generateUniqueName(defaultGraphBaseName());

    Graph3D *plot = new Graph3D("", &d_workspace, 0, Qt::Widget);
    plot->setAttribute(Qt::WA_DeleteOnClose);
    plot->setWindowTitle(label);
    plot->setName(label);
    plot->addMatrixData(m, xl, xr, yl, yr, zl, zr);
    plot->update();

    initPlot3D(plot);
    return plot;
}

void ApplicationWindow::plot3DMatrix(int style)
{
    Matrix *mat = qobject_cast<Matrix *>(activeWindow());
    if (!mat)
        mat = qobject_cast<Matrix *>(d_workspace.activeSubWindow());
    if (!mat) {
        showUxHint(tr("This plot is made from a matrix. Click a matrix window first."));
        return;
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    QString label = generateUniqueName(defaultGraphBaseName());

    Graph3D *plot = new Graph3D("", &d_workspace, 0);
    plot->setAttribute(Qt::WA_DeleteOnClose);
    plot->addMatrixData(mat);
    plot->customPlotStyle(style);
    customPlot3D(plot);
    plot->update();

    plot->resize(500, 400);
    plot->setWindowTitle(label);
    plot->setName(label);
    initPlot3D(plot);

    emit modified();
    QApplication::restoreOverrideCursor();
    warnIfEmpty3DPlot(plot);
}

//! A graph the user makes from a matrix gets the new-graph preset like one from a worksheet. (The
//! analyses that call plotSpectrogram() lay out their graphs themselves.)
static MultiLayer *withNewGraphPreset(MultiLayer *ml)
{
    if (ml)
        MultiLayer::requestNewGraphStylePreset(ml->activeGraph());
    return ml;
}

void ApplicationWindow::plotGrayScale()
{
    if (Matrix *mat = qobject_cast<Matrix *>(activeWindow()); mat && !mat->isHidden())
        plotGrayScale(mat);
    else
        showUxHint(tr("This plot is made from a matrix. Click a matrix window first."));
}

MultiLayer *ApplicationWindow::plotGrayScale(Matrix *m)
{
    if (!m)
        return 0;

    return withNewGraphPreset(plotSpectrogram(m, Graph::GrayMap));
}

void ApplicationWindow::plotContour()
{
    if (Matrix *mat = qobject_cast<Matrix *>(activeWindow()); mat && !mat->isHidden())
        plotContour(mat);
    else
        showUxHint(tr("This plot is made from a matrix. Click a matrix window first."));
}

MultiLayer *ApplicationWindow::plotContour(Matrix *m)
{
    if (!m)
        return 0;

    return withNewGraphPreset(plotSpectrogram(m, Graph::ContourMap));
}

void ApplicationWindow::plotColorMap()
{
    if (Matrix *mat = qobject_cast<Matrix *>(activeWindow()); mat && !mat->isHidden())
        plotColorMap(mat);
    else
        showUxHint(tr("This plot is made from a matrix. Click a matrix window first."));
}

MultiLayer *ApplicationWindow::plotColorMap(Matrix *m)
{
    if (!m)
        return 0;

    return withNewGraphPreset(plotSpectrogram(m, Graph::ColorMap));
}

MultiLayer *ApplicationWindow::plotSpectrogram(Matrix *m, Graph::CurveType type)
{
    const bool nonInteractive = isNonInteractiveContext(this);
    if (!nonInteractive)
        QApplication::setOverrideCursor(QCursor(Qt::WaitCursor));

    MultiLayer *g = multilayerPlot(generateUniqueName(defaultGraphBaseName()));
    Graph *plot = g->addLayer();
    setPreferences(plot);

    plot->plotSpectrogram(m, type);
    if (isTabbedWorkspaceView())
        g->showMaximized();
    else
        g->showNormal();

    emit modified();
    if (!nonInteractive)
        QApplication::restoreOverrideCursor();
    return g;
}

/*!
  Turns 3D animation on or off
  */
void ApplicationWindow::toggle3DAnimation(bool on)
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D"))
        ((Graph3D *)d_workspace.activeSubWindow())->animate(on);
}

/*!
  Turns perspective mode on or off
  */
void ApplicationWindow::togglePerspective(bool on)
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D")) {
        Graph3D *g = (Graph3D *)d_workspace.activeSubWindow();
        if (g->isOrthogonal() == !on)
            return;
        g->setOrtho(!on);
        emit modified();
    }
}

/*!
  Resets rotation of 3D plots to default values
  */
void ApplicationWindow::resetRotation()
{
    if (d_workspace.activeSubWindow() && d_workspace.activeSubWindow()->inherits("Graph3D")) {
        ((Graph3D *)d_workspace.activeSubWindow())->setRotation(30, 0, 15);
    }
}

/*!
  Finds best layout for the 3D plot
  */
void ApplicationWindow::fitFrameToLayer()
{
    if (!d_workspace.activeSubWindow() || !d_workspace.activeSubWindow()->inherits("Graph3D"))
        return;

    ((Graph3D *)d_workspace.activeSubWindow())->findBestLayout();
}

bool ApplicationWindow::validFor3DPlot(Table *table)
{
    if (!table)
        return false;
    if (table->numCols() < 2) {
        if (!isNonInteractiveContext(this)) {
            SafeModal::critical(this, tr("Error"),
                                  tr("You need at least two columns (X, Y, and Z) for a 3D plot!")
                                          + QStringLiteral("<p>")
                                          + (isOriginProUiStyle()
                                                     ? tr("Add columns via Column -> Add Column or "
                                                          "paste data from Excel.")
                                                     : tr("Add columns via Table -> Add Column or "
                                                          "paste data from Excel.")));
        }
        return false;
    }
    if (table->firstSelectedColumn() < 0
        || table->colPlotDesignation(table->firstSelectedColumn()) != SciDAVis::Z) {
        if (!isNonInteractiveContext(this)) {
            SafeModal::critical(
                    this, tr("Error"),
                    tr("Please select a Z column for this operation!") + QStringLiteral("<p>")
                            + tr("Right-click a column header -> \"Set Column(s) As\" -> \"Z\", "
                                 "select it, and try again."));
        }
        return false;
    }
    if (table->noXColumn()) {
        if (!isNonInteractiveContext(this)) {
            SafeModal::critical(this, tr("Error"),
                                  tr("You need to define an X column first!") + QStringLiteral("<p>")
                                          + tr("Right-click the X column header -> \"Set Column(s) "
                                               "As\" -> \"X\"."));
        }
        return false;
    }
    if (table->noYColumn()) {
        if (!isNonInteractiveContext(this)) {
            SafeModal::critical(this, tr("Error"),
                                  tr("You need to define a Y column first!") + QStringLiteral("<p>")
                                          + tr("Right-click the Y column header -> \"Set Column(s) "
                                               "As\" -> \"Y\"."));
        }
        return false;
    }
    return true;
}

// Where to fix a missing X / Y column (B7: error messages must name the place to act).
static QString xColumnHowToHint()
{
    return ApplicationWindow::tr("Right-click the header of the column to use as X and choose "
                                 "\"Set Column(s) As\" > \"X\", then plot again.");
}

static QString yColumnHowToHint()
{
    return ApplicationWindow::tr("Click the header of the Y column(s) to plot (Ctrl+click for "
                                 "several). A column becomes Y via right-click > \"Set Column(s) "
                                 "As\" > \"Y\".");
}

bool ApplicationWindow::validFor2DPlot(Table *table, int type)
{
    if (!table)
        return false;

    switch (type) {
    case Graph::Histogram:
    case Graph::Pie:
    case Graph::Box:
        if (table->selectedColumnCount() < 1 && table->YColumns().isEmpty()
            && table->numCols() < 1) {
            if (!isNonInteractiveContext(this))
                SafeModal::warning(this, tr("Error"),
                                     tr("Please select a column to plot!") + QStringLiteral("<p>")
                                             + tr("Click a column header in the worksheet to "
                                                  "select it, then press the plot button again."));
            return false;
        }
        break;
    case Graph::VectXYXY:
    case Graph::VectXYAM:
        if (table->numCols() < 4) {
            if (!isNonInteractiveContext(this)) {
                SafeModal::critical(this, tr("Error"),
                                      tr("You need at least four columns for this operation!"));
            }
            return false;
        } else if (table->noXColumn()) {
            if (!isNonInteractiveContext(this)) {
                SafeModal::critical(this, tr("Error"),
                                      tr("Please set a default X column for this table, first!")
                                              + QStringLiteral("<p>") + xColumnHowToHint());
            }
            return false;
        } else if (table->selectedColumnCount(SciDAVis::Y) < 2 && table->YColumns().size() < 2) {
            if (!isNonInteractiveContext(this)) {
                SafeModal::warning(this, tr("Error"),
                                     tr("Please select a Y column to plot!") + QStringLiteral("<p>")
                                             + yColumnHowToHint());
            }
            return false;
        }
        break;
    default:
        if (table->numCols() < 2) {
            if (!isNonInteractiveContext(this)) {
                SafeModal::critical(this, tr("Error"),
                                      tr("You need at least two columns for this operation!")
                                              + QStringLiteral("<p>")
                                              + (isOriginProUiStyle()
                                                         ? tr("Paste X and Y data from Excel (Ctrl+V) or "
                                                              "add a column (Column > Add Column).")
                                                         : tr("Paste X and Y data from Excel (Ctrl+V) or add "
                                                              "a column (Home > More New > Add Column).")));
            }
            return false;
        } else if (table->noXColumn()) {
            if (!isNonInteractiveContext(this)) {
                SafeModal::critical(this, tr("Error"),
                                      tr("Please set a default X column for this table, first!")
                                              + QStringLiteral("<p>") + xColumnHowToHint());
            }
            return false;
        } else if (table->selectedColumnCount(SciDAVis::Y) < 1 && table->YColumns().isEmpty()) {
            if (!isNonInteractiveContext(this))
                SafeModal::warning(this, tr("Error"),
                                     tr("Please select a Y column to plot!") + QStringLiteral("<p>")
                                             + yColumnHowToHint());
            return false;
        }
        break;
    }

    return true;
}

namespace {
static QStringList collectAllDrawableColumnsInOrder(Table *table)
{
    QStringList cols;
    if (!table)
        return cols;
    for (int i = 0; i < table->numCols(); ++i) {
        const SciDAVis::PlotDesignation pd = table->colPlotDesignation(i);
        if (pd == SciDAVis::Y || pd == SciDAVis::yErr || pd == SciDAVis::xErr)
            cols << table->colName(i);
    }
    return cols;
}

static QString resolveErrorMasterCurveName(Graph *g, Table *tbl, int errColIdx,
                                           const QStringList &candidateMasters,
                                           const QString &fallbackMaster)
{
    if (tbl && errColIdx >= 0 && errColIdx < tbl->numCols()) {
        const int yIdx = tbl->colY(errColIdx);
        if (yIdx >= 0 && yIdx < tbl->numCols()) {
            const QString cand = QString(tbl->name()) + QLatin1Char('_') + tbl->colLabel(yIdx);
            if (candidateMasters.contains(cand))
                return cand;
            if (g) {
                if (auto *dc = dynamic_cast<DataCurve *>(g->curve(cand))) {
                    if (!dynamic_cast<QwtErrorPlotCurve *>(dc))
                        return cand;
                }
            }
        }
    }
    return fallbackMaster;
}

static void inheritGraphCurveAppearance(Graph *g, bool hasExplicitStyle, int &styleInOut,
                                        int &lineWidthInOut, int &symSizeInOut)
{
    if (!g)
        return;
    for (int ci = 0; ci < g->curves(); ++ci) {
        const int ct = g->curveType(ci);
        if (ct == Graph::Line || ct == Graph::Scatter || ct == Graph::LineSymbols
            || ct == Graph::Spline || ct == Graph::VerticalSteps
            || ct == Graph::HorizontalSteps) {
            if (!hasExplicitStyle)
                styleInOut = ct;
            if (const QwtPlotCurve *ec = g->curve(ci)) {
                if (ec->pen().width() > 0)
                    lineWidthInOut = ec->pen().width();
                if (ec->symbol().size().width() > 0)
                    symSizeInOut = ec->symbol().size().width();
            }
            break;
        }
    }
}

static void configureRightYAxisSetup(Graph *g)
{
    if (!g || !g->plotWidget())
        return;
    g->enableAxis(QwtPlot::yRight, true);
    QStringList tickLbls = g->enabledTickLabels();
    if (tickLbls.size() > QwtPlot::yRight) {
        tickLbls[QwtPlot::yRight] = QStringLiteral("1");
        g->setEnabledTickLabels(tickLbls);
    }
    g->setAxisTicksLength(QwtPlot::yRight, ScaleDraw::In, ScaleDraw::In, g->minorTickLength(),
                          g->majorTickLength());
}

static void syncSingleRightAxisColor(Graph *g)
{
    if (!g)
        return;
    g->trackRightAxisCurveColor();
    int rightCurveCount = 0;
    int rightCurveIdx = -1;
    for (int ci = 0; ci < g->curves(); ++ci) {
        if (g->curveType(ci) == Graph::ErrorBars)
            continue;
        if (const QwtPlotCurve *cv = g->curve(ci)) {
            if (cv->yAxis() == QwtPlot::yRight) {
                ++rightCurveCount;
                rightCurveIdx = ci;
            }
        }
    }
    if (rightCurveCount == 1 && rightCurveIdx >= 0) {
        g->setAxisColorAuto(QwtPlot::yRight, true);
        g->syncAxisColorToCurve(QwtPlot::yRight, rightCurveIdx);
    }
}
} // namespace

void ApplicationWindow::selectPlotType(int type)
{
    MyWidget *aw = activeWindow();
    if (!aw || aw->isHidden()) {
        showUxHint(tr("Please open or select a worksheet before creating a plot."));
        return;
    }

    Table *table = qobject_cast<Table *>(aw);
    if (table) {
        // Validation, empty-table guidance and column collection live in plotColumnsFromTable()
        // so that the ribbon (which may resolve the source table of a graph) behaves the same.
        plotColumnsFromTable(table, type);
        return;
    }

    MultiLayer *ml = qobject_cast<MultiLayer *>(aw);
    if (ml) {
        Graph *g = ml->activeGraph();
        if (g && g->curves() > 0) {
            const QString before = ml->captureUndoSnapshot();
            g->setCurveType(g->curves() - 1, (Graph::CurveType)type);
            ml->pushUndoSnapshot(tr("Change Curve Plot Type"), before);
            return;
        }
    }
    showUxHint(tr("Please open or select a worksheet before creating a plot."));
}

MultiLayer *ApplicationWindow::addTableSelectionToActiveOrRecentGraph(Table *srcTable, int style)
{
    Table *table = srcTable ? srcTable : qobject_cast<Table *>(d_workspace.activeSubWindow());
    if (!table)
        return nullptr;

    // Consume dynamic routing properties set by caller (e.g. worksheet quick bar).
    QObject *propTargetObj = table->property("_tg_add_target_ml").value<QObject *>();
    const bool useRightY = table->property("_tg_add_use_right_y").toBool();
    table->setProperty("_tg_add_target_ml", QVariant());
    table->setProperty("_tg_add_use_right_y", QVariant());

    MultiLayer *explicitTargetMl = nullptr;
    if (propTargetObj) {
        for (MyWidget *mw : windowsList()) {
            if (static_cast<QObject *>(mw) == propTargetObj) {
                explicitTargetMl = qobject_cast<MultiLayer *>(mw);
                break;
            }
        }
    }

    const bool hasExplicitStyle = (style >= 0);
    int plotStyle = hasExplicitStyle ? style : defaultCurveStyle;

    // Resolve target MultiLayer early so error-only selections can attach to existing curves.
    MultiLayer *targetMl = explicitTargetMl;
    if (!targetMl || targetMl->isEmpty()) {
        targetMl = nullptr;
        const QList<MyWidget *> folderWins =
                current_folder ? current_folder->windowsList() : windowsList();
        const QList<QMdiSubWindow *> hist =
                d_workspace.subWindowList(QMdiArea::ActivationHistoryOrder);
        for (int i = hist.size() - 1; i >= 0; --i) {
            MultiLayer *cand = qobject_cast<MultiLayer *>(hist.at(i));
            if (cand && !cand->isEmpty() && folderWins.contains(cand)) {
                targetMl = cand;
                break;
            }
        }
        if (!targetMl) {
            for (int i = folderWins.size() - 1; i >= 0; --i) {
                MyWidget *mw = folderWins.at(i);
                if (mw && mw->inherits("MultiLayer")) {
                    MultiLayer *cand = static_cast<MultiLayer *>(mw);
                    if (!cand->isEmpty()) {
                        targetMl = cand;
                        break;
                    }
                }
            }
        }
    }

    const QList<int> selIdx = table->selectedColumnIndices();
    QVector<int> selXCols, selYCols, selErrCols;
    for (int ci : selIdx) {
        if (ci < 0 || ci >= table->numCols())
            continue;
        const SciDAVis::PlotDesignation pd = table->colPlotDesignation(ci);
        if (pd == SciDAVis::X)
            selXCols.append(ci);
        else if (pd == SciDAVis::xErr || pd == SciDAVis::yErr)
            selErrCols.append(ci);
        else
            selYCols.append(ci);
    }

    const bool pureErrToExisting = selYCols.isEmpty() && !selErrCols.isEmpty() && targetMl
            && targetMl->activeGraph() && !targetMl->activeGraph()->isPiePlot()
            && targetMl->activeGraph()->curves() > 0 && plotStyle != Graph::Histogram
            && plotStyle != Graph::Pie && plotStyle != Graph::Box;

    if (!pureErrToExisting) {
        const QString blocker = plotBlockerForTable(table, plotStyle);
        if (!blocker.isEmpty()) {
            if (!isNonInteractiveContext(this))
                SafeModal::information(this, tr("Nothing to plot yet"), blocker);
            else if (statusBar())
                statusBar()->showMessage(
                        QString(blocker).replace(QStringLiteral("<p>"), QStringLiteral(" ")),
                        8000);
            return nullptr;
        }
        if (!validFor2DPlot(table, plotStyle))
            return nullptr;
    }

    const int startRow = (table->selectedRowCount(false) >= 2) ? table->firstSelectedRow(false) : 0;
    const int endRow = (table->selectedRowCount(false) >= 2) ? table->lastSelectedRow(false) : -1;

    if (pureErrToExisting) {
        Graph *ag = targetMl->activeGraph();
        if (ag->linkedParentLayer())
            ag = ag->linkedParentLayer();
        QString fallbackMaster;
        for (int k = ag->curves() - 1; k >= 0; --k) {
            if (auto *dc = dynamic_cast<DataCurve *>(ag->curve(k))) {
                if (!dynamic_cast<QwtErrorPlotCurve *>(dc) && dc->table() == table) {
                    fallbackMaster = dc->title().text();
                    break;
                }
            }
        }
        if (fallbackMaster.isEmpty()) {
            for (int k = ag->curves() - 1; k >= 0; --k) {
                if (auto *dc = dynamic_cast<DataCurve *>(ag->curve(k))) {
                    if (!dynamic_cast<QwtErrorPlotCurve *>(dc)) {
                        fallbackMaster = dc->title().text();
                        break;
                    }
                }
            }
        }
        if (!fallbackMaster.isEmpty()) {
            const QString before = targetMl->captureUndoSnapshot();
            invalidateModelessGraphDialogs(targetMl);
            bool anyAdded = false;
            for (int eIdx : selErrCols) {
                const QString errFull =
                        QString(table->name()) + QLatin1Char('_') + table->colLabel(eIdx);
                const QString masterCol = resolveErrorMasterCurveName(
                        ag, table, eIdx, QStringList(), fallbackMaster);
                const int dir = (table->colPlotDesignation(eIdx) == SciDAVis::xErr)
                        ? QwtErrorPlotCurve::Horizontal
                        : QwtErrorPlotCurve::Vertical;
                if (ag->addErrorBars(masterCol, table, errFull, dir))
                    anyAdded = true;
            }
            if (anyAdded) {
                ag->updatePlot();
                ag->replot();
                targetMl->pushUndoSnapshot(tr("Add Error Bars from Worksheet"), before);
                if (d_graph_inspector_dock && d_graph_inspector_dock->targetMultiLayer() == targetMl)
                    d_graph_inspector_dock->setTargetMultiLayer(targetMl, true);
                activateSubWindow(targetMl);
                emit modified();
                if (statusBar()) {
                    statusBar()->showMessage(tr("Added %1 error bar column(s) from %2 to %3.")
                                                     .arg(selErrCols.size())
                                                     .arg(table->name(), targetMl->name()),
                                             3000);
                }
                return targetMl;
            }
        }
    }

    QStringList cols;
    if (plotStyle == Graph::Histogram || plotStyle == Graph::Pie || plotStyle == Graph::Box) {
        cols = table->selectedColumns();
        if (cols.isEmpty())
            cols = table->YColumns();
        if (cols.isEmpty() && table->numCols() > 0)
            cols << table->colName(table->numCols() - 1);
    } else {
        cols = (table->selectedColumnCount(SciDAVis::Y) >= 1)
                ? table->drawableColumnSelection()
                : collectAllDrawableColumnsInOrder(table);
    }
    if (cols.isEmpty())
        return nullptr;

    if (!targetMl || !targetMl->activeGraph() || targetMl->activeGraph()->isPiePlot()
        || plotStyle == Graph::Pie)
        return multilayerPlot(table, cols, plotStyle, startRow, endRow);

    Graph *ag = targetMl->activeGraph();
    if (ag->linkedParentLayer())
        ag = ag->linkedParentLayer();
    if (useRightY && ag->refuseCurveOnColorBarAxis(QwtPlot::yRight))
        return nullptr;

    const QString before = targetMl->captureUndoSnapshot();
    invalidateModelessGraphDialogs(targetMl);

    if (plotStyle == Graph::Histogram || plotStyle == Graph::Box) {
        ag->insertCurvesList(table, cols, plotStyle, defaultCurveLineWidth, defaultSymbolSize,
                             startRow, endRow);
        if (ag->hasLegend())
            ag->reconstructLegend();
        else
            ag->newLegend();
        applyWorksheetMetadataToGraph(ag, table, cols, plotStyle);
        ag->refreshAutoAxisTitlesFromColumns();
        ag->setAutoScale();
        ag->updatePlot();
        targetMl->pushUndoSnapshot(tr("Add Curves from Worksheet"), before);
        if (d_graph_inspector_dock && d_graph_inspector_dock->targetMultiLayer() == targetMl)
            d_graph_inspector_dock->setTargetMultiLayer(targetMl, true);
        activateSubWindow(targetMl);
        emit modified();
        if (statusBar()) {
            statusBar()->showMessage(tr("Added %1 column(s) from %2 to %3.")
                                             .arg(cols.size())
                                             .arg(table->name(), targetMl->name()),
                                     3000);
        }
        hintUnselectedRowsInPlot(table);
        return targetMl;
    }

    // 2D curves: align behavior with handleColumnMimeDrop (style inheritance, right Y axis,
    // per-error-column master pairing).
    QVector<int> yColIndices;
    QVector<int> errColIndices;
    if (!selYCols.isEmpty()) {
        yColIndices = selYCols;
        errColIndices = selErrCols;
    } else {
        for (int ci = 0; ci < table->numCols(); ++ci) {
            const SciDAVis::PlotDesignation pd = table->colPlotDesignation(ci);
            if (pd == SciDAVis::Y)
                yColIndices.append(ci);
            else if (pd == SciDAVis::xErr || pd == SciDAVis::yErr)
                errColIndices.append(ci);
        }
    }

    if (yColIndices.isEmpty())
        return multilayerPlot(table, cols, plotStyle, startRow, endRow);

    int inheritedLineWidth = defaultCurveLineWidth;
    int inheritedSymSize = defaultSymbolSize;
    inheritGraphCurveAppearance(ag, hasExplicitStyle, plotStyle, inheritedLineWidth,
                                inheritedSymSize);

    const int explicitSingleX = (selXCols.size() == 1) ? selXCols.first() : -1;
    QStringList insertedFullCols, askedCols;
    for (int yIdx : yColIndices) {
        if (yIdx < 0 || yIdx >= table->numCols())
            continue;
        askedCols << table->colName(yIdx);
        int curXIdx = (explicitSingleX >= 0) ? explicitSingleX : table->colX(yIdx);
        if (curXIdx < 0 || curXIdx >= table->numCols())
            curXIdx = table->firstXCol();
        if (curXIdx < 0 || curXIdx >= table->numCols())
            curXIdx = (yColIndices.size() == 1 && yIdx == 0 && table->numCols() > 1) ? 1 : 0;

        const QString xFullCol =
                QString(table->name()) + QLatin1Char('_') + table->colLabel(curXIdx);
        const QString yFullCol = QString(table->name()) + QLatin1Char('_') + table->colLabel(yIdx);
        if (!ag->insertCurve(table, xFullCol, yFullCol, plotStyle, startRow, endRow))
            continue;

        const int newCurveIdx = ag->curves() - 1;
        int dataCurveOrder = 0;
        for (int ci = 0; ci < newCurveIdx; ++ci) {
            if (ag->curveType(ci) != Graph::ErrorBars)
                ++dataCurveOrder;
        }
        CurveLayout cl = ag->initCurveLayout(plotStyle, dataCurveOrder);
        cl.sSize = inheritedSymSize;
        cl.lWidth = inheritedLineWidth;
        ag->updateCurveLayout(newCurveIdx, &cl);

        if (useRightY) {
            if (QwtPlotCurve *cv = ag->curve(newCurveIdx))
                cv->setAxis(cv->xAxis(), QwtPlot::yRight);
        }
        insertedFullCols.append(yFullCol);
    }

    if (insertedFullCols.isEmpty())
        return nullptr;

    if (useRightY)
        configureRightYAxisSetup(ag);

    if (!errColIndices.isEmpty()) {
        const QString fallbackMaster = insertedFullCols.last();
        for (int eIdx : errColIndices) {
            if (eIdx < 0 || eIdx >= table->numCols())
                continue;
            const QString errFull =
                    QString(table->name()) + QLatin1Char('_') + table->colLabel(eIdx);
            const QString masterCol = resolveErrorMasterCurveName(
                    ag, table, eIdx, insertedFullCols, fallbackMaster);
            const int dir = (table->colPlotDesignation(eIdx) == SciDAVis::xErr)
                    ? QwtErrorPlotCurve::Horizontal
                    : QwtErrorPlotCurve::Vertical;
            ag->addErrorBars(masterCol, table, errFull, dir);
        }
    }

    if (useRightY) {
        applyWorksheetMetadataToGraph(ag, table, insertedFullCols, plotStyle);
        syncSingleRightAxisColor(ag);
    } else {
        ag->refreshAutoAxisTitlesFromColumns();
    }

    if (ag->hasLegend())
        ag->reconstructLegend();
    else
        ag->newLegend();
    disambiguateMultiTableLegendLabels(ag);

    if (useRightY) {
        if (!ag->isAxisUserLocked(QwtPlot::yRight))
            ag->setAutoScaleAxis(QwtPlot::yRight);
    } else {
        if (!ag->isAxisUserLocked(QwtPlot::yLeft))
            ag->setAutoScaleAxis(QwtPlot::yLeft);
    }
    if (!ag->isAxisUserLocked(QwtPlot::xBottom))
        ag->setAutoScaleAxis(QwtPlot::xBottom);
    ag->updatePlot();
    ag->replot();
    targetMl->pushUndoSnapshot(tr("Add Curves from Worksheet"), before);
    if (d_graph_inspector_dock && d_graph_inspector_dock->targetMultiLayer() == targetMl)
        d_graph_inspector_dock->setTargetMultiLayer(targetMl, true);
    activateSubWindow(targetMl);
    emit modified();
    const QString leftOut = columnsLeftOutMessage(ag, table, askedCols);
    if (!leftOut.isEmpty()) {
        showUxHint(leftOut);
    } else if (statusBar()) {
        statusBar()->showMessage(tr("Added %1 column(s) from %2 to %3.")
                                         .arg(insertedFullCols.size())
                                         .arg(table->name(), targetMl->name()),
                                 3000);
    }
    hintUnselectedRowsInPlot(table, leftOut);
    return targetMl;
}

void ApplicationWindow::refreshAllGraphsAutoAxisTitles()
{
    const QList<MyWidget *> windows = windowsList();
    for (MyWidget *w : windows) {
        if (w && w->inherits("MultiLayer")) {
            MultiLayer *ml = static_cast<MultiLayer *>(w);
            const QWidgetList graphs = ml->graphPtrs();
            bool titlesChanged = false;
            for (QWidget *gw : graphs) {
                Graph *g = static_cast<Graph *>(gw);
                if (!g)
                    continue;
                QString before[QwtPlot::axisCnt];
                for (int a = 0; a < QwtPlot::axisCnt; ++a)
                    before[a] = g->axisTitle(a);
                g->refreshAutoAxisTitlesFromColumns();
                for (int a = 0; a < QwtPlot::axisCnt; ++a)
                    titlesChanged = titlesChanged || before[a] != g->axisTitle(a);
            }
            if (titlesChanged)
                ml->settleFrames();
        }
    }
}

void ApplicationWindow::showFillBetweenCurvesDialog()
{
    if (isNonInteractiveContext(this))
        return;
    Graph *g = activeGraphForAnalysis(this, d_workspace, btnPointer, true);
    if (g)
        CurveMathTools::showFillBetweenDialog(this, g);
}

void ApplicationWindow::showStackOffsetsDialog()
{
    if (isNonInteractiveContext(this))
        return;
    QPointer<Graph> safeG = activeGraphForAnalysis(this, d_workspace, btnPointer, true);
    if (!safeG || !safeG->plotWidget())
        return;
    QPointer<MultiLayer> safeMl = safeG->multiLayerParent();
    const QString beforeUndoSnap = safeMl ? safeMl->captureUndoSnapshot() : QString();

    QList<PlotCurve *> targetCurves;
    for (int i = 0; i < safeG->curves(); ++i) {
        const int ct = safeG->curveType(i);
        if (ct == Graph::ErrorBars || ct == Graph::Pie || ct == Graph::Box
            || ct == Graph::ColorMap || ct == Graph::GrayMap || ct == Graph::ContourMap)
            continue;
        PlotCurve *pc = dynamic_cast<PlotCurve *>(safeG->curve(i));
        if (pc && pc->isVisible() && pc->dataSize() > 0)
            targetCurves.append(pc);
    }
    if (targetCurves.isEmpty())
        return;

    struct CurveStackSnapshot
    {
        PlotCurve *pc = nullptr;
        double dx = 0.0;
        double dy = 0.0;
        bool norm01 = false;
    };

    QVector<CurveStackSnapshot> initialCurves;
    initialCurves.reserve(targetCurves.size());
    bool anyCurrentlyStacked = false;
    for (PlotCurve *pc : targetCurves) {
        CurveStackSnapshot snap;
        snap.pc = pc;
        snap.dx = pc->stackOffsetX();
        snap.dy = pc->stackOffsetY();
        snap.norm01 = pc->stackNormalize01();
        if (qAbs(snap.dx) > 1e-12 || qAbs(snap.dy) > 1e-12 || snap.norm01)
            anyCurrentlyStacked = true;
        initialCurves.push_back(snap);
    }

    Plot *initPlt = safeG->plotWidget();
    struct AxisScaleSnapshot
    {
        bool autoScale = true;
        QwtScaleDiv div;
    };
    AxisScaleSnapshot initialAxes[QwtPlot::axisCnt];
    for (int a = 0; a < QwtPlot::axisCnt; ++a) {
        initialAxes[a].autoScale = initPlt->axisAutoScale(a);
        const QwtScaleDiv *sd = initPlt->axisScaleDiv(a);
        if (sd)
            initialAxes[a].div = *sd;
    }

    const QVariant origPropMode = safeG->property("stackOffsetMode");
    const QVariant origPropYPct = safeG->property("yStackOffsetPercent");
    const QVariant origPropXPct = safeG->property("xStackOffsetPercent");
    const QVariant origPropNorm = safeG->property("normalizeStackZeroOne");
    const QVariant origPropAuto = safeG->property("stackAutoscale");
    const QVariant origPropRev = safeG->property("stackReverseOrder");

    // Reconstruct active Graph's current stack state on open
    int initMode = 0;
    double initYPct = 0.0;
    double initXPct = 0.0;
    bool initNorm = false;
    bool initAutoScale = origPropAuto.isValid() ? origPropAuto.toBool() : true;
    bool initRevOrder = false;

    if (anyCurrentlyStacked && origPropYPct.isValid()) {
        initMode = origPropMode.isValid() ? qBound(0, origPropMode.toInt(), 1) : 0;
        initYPct = qBound(-100.0, origPropYPct.toDouble(), 200.0);
        initXPct = origPropXPct.isValid() ? qBound(-100.0, origPropXPct.toDouble(), 200.0) : 0.0;
        initNorm = origPropNorm.isValid() ? origPropNorm.toBool() : targetCurves.first()->stackNormalize01();
        initRevOrder = origPropRev.isValid() ? origPropRev.toBool() : false;
    } else if (anyCurrentlyStacked) {
        initNorm = targetCurves.first()->stackNormalize01();
        const int m = targetCurves.size();
        if (m >= 2) {
            initRevOrder = (qAbs(targetCurves.first()->stackOffsetY()) > 1e-9
                            && qAbs(targetCurves.last()->stackOffsetY()) <= 1e-9);
            PlotCurve *baseCurve = initRevOrder ? targetCurves.last() : targetCurves.first();
            PlotCurve *secondCurve = initRevOrder ? targetCurves[m - 2] : targetCurves[1];

            double sumSpanY = 0.0;
            int validSpans = 0;
            double maxSpanX = 0.0;
            for (PlotCurve *pc : targetCurves) {
                DataCurve *dc = dynamic_cast<DataCurve *>(pc);
                bool first = true;
                double loX = 0.0, hiX = 0.0, loY = 0.0, hiY = 0.0;
                for (int j = 0; j < pc->dataSize(); ++j) {
                    if (dc && dc->isPointMasked(j))
                        continue;
                    const double xv = pc->x(j) - pc->stackOffsetX();
                    const double yv = pc->y(j) - pc->stackOffsetY();
                    if (!std::isfinite(xv) || !std::isfinite(yv))
                        continue;
                    if (first) {
                        loX = hiX = xv;
                        loY = hiY = yv;
                        first = false;
                    } else {
                        loX = qMin(loX, xv);
                        hiX = qMax(hiX, xv);
                        loY = qMin(loY, yv);
                        hiY = qMax(hiY, yv);
                    }
                }
                if (!first) {
                    sumSpanY += qMax(0.0, hiY - loY);
                    ++validSpans;
                    maxSpanX = qMax(maxSpanX, hiX - loX);
                }
            }
            const double avgSpanY =
                    (validSpans > 0 && sumSpanY > 1e-12) ? (sumSpanY / double(validSpans)) : 1.0;
            const double refSpanX = (maxSpanX > 1e-12) ? maxSpanX : 1.0;
            const double dxStep = secondCurve->stackOffsetX() - baseCurve->stackOffsetX();
            const double dyStep = secondCurve->stackOffsetY() - baseCurve->stackOffsetY();
            initXPct = qBound(-100.0, (dxStep / refSpanX) * 100.0, 200.0);
            initYPct = qBound(-100.0, (dyStep / avgSpanY) * 100.0, 200.0);
            initMode = 0;
        }
    }

    auto syncCurveErrorBars = [](PlotCurve *pc) {
        if (DataCurve *dc = dynamic_cast<DataCurve *>(pc)) {
            for (DataCurve *eb : dc->errorBarsList()) {
                if (eb)
                    eb->loadData(); // master's transformed points, errors per table row
            }
        }
    };

    auto liveCurvesSet = [&]() {
        QSet<PlotCurve *> live;
        if (!safeG)
            return live;
        for (int i = 0; i < safeG->curves(); ++i) {
            if (PlotCurve *pc = dynamic_cast<PlotCurve *>(safeG->curve(i)))
                live.insert(pc);
        }
        return live;
    };

    auto restoreInitialSnapshot = [&]() {
        if (!safeG || !safeG->plotWidget())
            return;
        Plot *plt = safeG->plotWidget();
        const QSet<PlotCurve *> live = liveCurvesSet();
        for (const CurveStackSnapshot &snap : initialCurves) {
            if (!live.contains(snap.pc))
                continue;
            snap.pc->setStackNormalize01(snap.norm01);
            snap.pc->setStackOffset(snap.dx, snap.dy);
            syncCurveErrorBars(snap.pc);
        }
        for (int a = 0; a < QwtPlot::axisCnt; ++a) {
            if (initialAxes[a].autoScale)
                plt->setAxisAutoScale(a);
            else
                plt->setAxisScaleDiv(a, initialAxes[a].div);
        }
        safeG->setProperty("stackOffsetMode", origPropMode);
        safeG->setProperty("yStackOffsetPercent", origPropYPct);
        safeG->setProperty("xStackOffsetPercent", origPropXPct);
        safeG->setProperty("normalizeStackZeroOne", origPropNorm);
        safeG->setProperty("stackAutoscale", origPropAuto);
        safeG->setProperty("stackReverseOrder", origPropRev);
        safeG->updatePlot();
    };

    auto applyStackToGraph = [&](int mode, double yPct, double xPct, bool norm01,
                                 bool autoRescale, bool revOrder) {
        if (!safeG || !safeG->plotWidget())
            return;
        Plot *plt = safeG->plotWidget();
        const QSet<PlotCurve *> live = liveCurvesSet();
        QList<PlotCurve *> ordered;
        for (PlotCurve *pc : targetCurves) {
            if (live.contains(pc))
                ordered.append(pc);
        }
        if (ordered.isEmpty())
            return;
        if (revOrder)
            std::reverse(ordered.begin(), ordered.end());

        for (PlotCurve *pc : ordered) {
            pc->setStackOffset(0.0, 0.0);
            pc->setStackNormalize01(norm01);
        }

        const int m = ordered.size();
        if (m >= 2) {
            QVector<double> minY(m, 0.0), maxY(m, 0.0);
            double sumSpanY = 0.0;
            int validSpansY = 0;
            double maxSpanX = 0.0;

            for (int k = 0; k < m; ++k) {
                PlotCurve *pc = ordered[k];
                DataCurve *dc = dynamic_cast<DataCurve *>(pc);
                const int n = pc->dataSize();
                bool first = true;
                double loX = 0.0, hiX = 0.0, loY = 0.0, hiY = 0.0;
                for (int j = 0; j < n; ++j) {
                    if (dc && dc->isPointMasked(j))
                        continue;
                    const double xv = pc->x(j);
                    const double yv = pc->y(j);
                    if (!std::isfinite(xv) || !std::isfinite(yv))
                        continue;
                    if (first) {
                        loX = hiX = xv;
                        loY = hiY = yv;
                        first = false;
                    } else {
                        loX = qMin(loX, xv);
                        hiX = qMax(hiX, xv);
                        loY = qMin(loY, yv);
                        hiY = qMax(hiY, yv);
                    }
                }
                minY[k] = loY;
                maxY[k] = hiY;
                if (!first) {
                    sumSpanY += qMax(0.0, hiY - loY);
                    ++validSpansY;
                    maxSpanX = qMax(maxSpanX, hiX - loX);
                }
            }

            const double avgSpanY =
                    (validSpansY > 0 && sumSpanY > 1e-12) ? (sumSpanY / double(validSpansY)) : 1.0;
            const double refSpanX = (maxSpanX > 1e-12) ? maxSpanX : 1.0;
            const double stepX = (qAbs(xPct) > 1e-12) ? (refSpanX * (xPct / 100.0)) : 0.0;

            double prevTop = maxY[0];
            for (int k = 1; k < m; ++k) {
                const double dx = double(k) * stepX;
                double dy = 0.0;
                if (mode == 1) {
                    dy = (prevTop - minY[k]) + (yPct / 100.0) * avgSpanY;
                    prevTop = maxY[k] + dy;
                } else {
                    dy = double(k) * avgSpanY * (yPct / 100.0);
                }
                ordered[k]->setStackOffset(dx, dy);
            }
        }

        for (PlotCurve *pc : ordered)
            syncCurveErrorBars(pc);

        if (autoRescale) {
            for (int a = 0; a < QwtPlot::axisCnt; ++a)
                plt->setAxisAutoScale(a);
        } else {
            for (int a = 0; a < QwtPlot::axisCnt; ++a) {
                if (!initialAxes[a].autoScale)
                    plt->setAxisScaleDiv(a, initialAxes[a].div);
            }
        }
        safeG->updatePlot();
    };

    QPointer<ApplicationWindow> safeSelf(this);
    SafeWidgetGuard<QDialog> dlgGuard{ QPointer<QDialog>(new QDialog(this)) };
    if (!dlgGuard.ptr)
        return;
    QDialog *dlg = dlgGuard.ptr.data();
    dlg->setWindowTitle(tr("Interactive Waterfall / Spectra Stacker"));
    dlg->setMinimumWidth(480);
    QVBoxLayout *vbox = new QVBoxLayout(dlg);
    QFormLayout *form = new QFormLayout();

    QComboBox *modeCombo = new QComboBox(dlg);
    modeCombo->addItem(tr("Uniform Step (% of Span)"), 0);
    modeCombo->addItem(tr("Auto Gap (% above Previous Curve Peak)"), 1);
    modeCombo->setCurrentIndex(initMode);
    form->addRow(tr("Offset Mode:"), modeCombo);

    QHBoxLayout *yRow = new QHBoxLayout();
    QSlider *ySlider = new QSlider(Qt::Horizontal, dlg);
    ySlider->setRange(-1000, 2000);
    ySlider->setSingleStep(10);
    ySlider->setPageStep(100);
    ySlider->setValue(qRound(initYPct * 10.0));
    QDoubleSpinBox *ySpin = new QDoubleSpinBox(dlg);
    ySpin->setRange(-100.0, 200.0);
    ySpin->setSingleStep(1.0);
    ySpin->setDecimals(1);
    ySpin->setSuffix(" %");
    ySpin->setValue(initYPct);
    yRow->addWidget(ySlider, 1);
    yRow->addWidget(ySpin);
    form->addRow(tr("Y Offset (%):"), yRow);

    QHBoxLayout *xRow = new QHBoxLayout();
    QSlider *xSlider = new QSlider(Qt::Horizontal, dlg);
    xSlider->setRange(-1000, 2000);
    xSlider->setSingleStep(10);
    xSlider->setPageStep(100);
    xSlider->setValue(qRound(initXPct * 10.0));
    QDoubleSpinBox *xSpin = new QDoubleSpinBox(dlg);
    xSpin->setRange(-100.0, 200.0);
    xSpin->setSingleStep(1.0);
    xSpin->setDecimals(1);
    xSpin->setSuffix(" %");
    xSpin->setValue(initXPct);
    xRow->addWidget(xSlider, 1);
    xRow->addWidget(xSpin);
    form->addRow(tr("X Offset (%):"), xRow);

    vbox->addLayout(form);

    QCheckBox *normCheck =
            new QCheckBox(tr("Normalize [0, 1] (Scale Each Curve to Unit Span)"), dlg);
    normCheck->setChecked(initNorm);
    vbox->addWidget(normCheck);

    QCheckBox *autoScaleCheck =
            new QCheckBox(tr("Auto-Rescale Axes (Individual Autoscale)"), dlg);
    autoScaleCheck->setChecked(initAutoScale);
    vbox->addWidget(autoScaleCheck);

    QCheckBox *revOrderCheck =
            new QCheckBox(tr("Reverse Curve Order (Top-to-Bottom)"), dlg);
    revOrderCheck->setChecked(initRevOrder);
    vbox->addWidget(revOrderCheck);

    QCheckBox *livePreviewCheck = new QCheckBox(tr("Live Preview on Canvas"), dlg);
    livePreviewCheck->setChecked(true);
    vbox->addWidget(livePreviewCheck);

    QHBoxLayout *btnRow = new QHBoxLayout();
    QPushButton *resetBtn = new QPushButton(tr("Reset (0%, 0%)"), dlg);
    btnRow->addWidget(resetBtn);
    btnRow->addStretch();
    QDialogButtonBox *btns =
            new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, dlg);
    btnRow->addWidget(btns);
    vbox->addLayout(btnRow);

    auto refreshLivePreview = [&]() {
        if (!livePreviewCheck->isChecked())
            return;
        applyStackToGraph(modeCombo->currentData().toInt(), ySpin->value(), xSpin->value(),
                          normCheck->isChecked(), autoScaleCheck->isChecked(),
                          revOrderCheck->isChecked());
    };

    QObject::connect(ySlider, &QSlider::valueChanged, dlg, [&](int val) {
        ySpin->blockSignals(true);
        ySpin->setValue(double(val) / 10.0);
        ySpin->blockSignals(false);
        refreshLivePreview();
    });
    QObject::connect(ySpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), dlg,
                     [&](double val) {
                         ySlider->blockSignals(true);
                         ySlider->setValue(qRound(val * 10.0));
                         ySlider->blockSignals(false);
                         refreshLivePreview();
                     });
    QObject::connect(xSlider, &QSlider::valueChanged, dlg, [&](int val) {
        xSpin->blockSignals(true);
        xSpin->setValue(double(val) / 10.0);
        xSpin->blockSignals(false);
        refreshLivePreview();
    });
    QObject::connect(xSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), dlg,
                     [&](double val) {
                         xSlider->blockSignals(true);
                         xSlider->setValue(qRound(val * 10.0));
                         xSlider->blockSignals(false);
                         refreshLivePreview();
                     });
    QObject::connect(modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), dlg,
                     [&](int) { refreshLivePreview(); });
    QObject::connect(normCheck, &QCheckBox::toggled, dlg, [&](bool) { refreshLivePreview(); });
    QObject::connect(autoScaleCheck, &QCheckBox::toggled, dlg,
                     [&](bool) { refreshLivePreview(); });
    QObject::connect(revOrderCheck, &QCheckBox::toggled, dlg,
                     [&](bool) { refreshLivePreview(); });
    QObject::connect(livePreviewCheck, &QCheckBox::toggled, dlg, [&](bool checked) {
        if (checked)
            refreshLivePreview();
        else
            restoreInitialSnapshot();
    });

    QObject::connect(resetBtn, &QPushButton::clicked, dlg, [&]() {
        modeCombo->blockSignals(true);
        modeCombo->setCurrentIndex(0);
        modeCombo->blockSignals(false);
        ySpin->blockSignals(true);
        ySpin->setValue(0.0);
        ySpin->blockSignals(false);
        ySlider->blockSignals(true);
        ySlider->setValue(0);
        ySlider->blockSignals(false);
        xSpin->blockSignals(true);
        xSpin->setValue(0.0);
        xSpin->blockSignals(false);
        xSlider->blockSignals(true);
        xSlider->setValue(0);
        xSlider->blockSignals(false);
        normCheck->blockSignals(true);
        normCheck->setChecked(false);
        normCheck->blockSignals(false);
        revOrderCheck->blockSignals(true);
        revOrderCheck->setChecked(false);
        revOrderCheck->blockSignals(false);
        refreshLivePreview();
    });

    QObject::connect(btns, &QDialogButtonBox::accepted, dlg, &QDialog::accept);
    QObject::connect(btns, &QDialogButtonBox::rejected, dlg, &QDialog::reject);

    if (dlgGuard.ptr->exec() == QDialog::Accepted) {
        if (!safeSelf || !safeG || !safeG->plotWidget() || !dlgGuard.ptr)
            return;
        const int finalMode = modeCombo->currentData().toInt();
        const double finalY = ySpin->value();
        const double finalX = xSpin->value();
        const bool finalNorm = normCheck->isChecked();
        const bool finalAuto = autoScaleCheck->isChecked();
        const bool finalRev = revOrderCheck->isChecked();

        applyStackToGraph(finalMode, finalY, finalX, finalNorm, finalAuto, finalRev);
        safeG->setProperty("stackOffsetMode", finalMode);
        safeG->setProperty("yStackOffsetPercent", finalY);
        safeG->setProperty("xStackOffsetPercent", finalX);
        safeG->setProperty("normalizeStackZeroOne", finalNorm);
        safeG->setProperty("stackAutoscale", finalAuto);
        safeG->setProperty("stackReverseOrder", finalRev);
        emit safeG->modifiedGraph();
        if (safeMl)
            safeMl->pushUndoSnapshot(tr("Waterfall / Y-Offset Stack"), beforeUndoSnap);
        emit modified();
    } else if (safeSelf && dlgGuard.ptr) {
        restoreInitialSnapshot();
    }
}

void ApplicationWindow::showWaterfallStackOffsetDialog()
{
    showStackOffsetsDialog();
}

void ApplicationWindow::resetActiveGraphStackOffsets()
{
    Graph *g = activeGraphForAnalysis(this, d_workspace, btnPointer, false);
    if (!g)
        return;
    MultiLayer *ml = g->multiLayerParent();
    const QString before = ml ? ml->captureUndoSnapshot() : QString();
    g->resetStackOffsets();
    g->setProperty("stackOffsetMode", 0);
    g->setProperty("yStackOffsetPercent", 0.0);
    g->setProperty("xStackOffsetPercent", 0.0);
    g->setProperty("normalizeStackZeroOne", false);
    g->setProperty("stackReverseOrder", false);
    if (ml)
        ml->pushUndoSnapshot(tr("Reset Stack Offsets"), before);
    emit modified();
}

void ApplicationWindow::invalidateModelessGraphDialogs(MultiLayer *ml)
{
    invalidateModelessGraphDialogs(ml, nullptr);
}

void ApplicationWindow::invalidateModelessGraphDialogs(MultiLayer *ml, QDialog *excludeDlg)
{
    if (!ml)
        return;

    clearLastCopiedLayerIfReferencing(ml);

    if (d_active_peak_analyzer_dlg && d_active_peak_analyzer_dlg.data() != excludeDlg) {
        const QVariant peakTargetVar = d_active_peak_analyzer_dlg->property("targetMultiLayerPtr");
        const QObject *peakTargetObj =
                storedTargetPointer(peakTargetVar);
        if (!peakTargetVar.isValid() || peakTargetObj == static_cast<QObject *>(ml)) {
            // Never blockSignals(true) / 0-arg disconnect() before deleteLater() (keeps Qt 5's
            // QObject::destroyed() hook into QStyleSheetStyleCaches intact).
            disconnect(d_active_peak_analyzer_dlg, nullptr, this, nullptr);
            d_active_peak_analyzer_dlg->hide();
            d_active_peak_analyzer_dlg->deleteLater();
            d_active_peak_analyzer_dlg = nullptr;
        }
    }

    QWidget *activeModal = QApplication::activeModalWidget();
    const QList<QDialog *> childDialogs = findChildren<QDialog *>();
    for (QDialog *dlg : childDialogs) {
        if (!dlg || dlg == excludeDlg || dlg->isModal())
            continue;
        if (activeModal && (activeModal == dlg || dlg->isAncestorOf(activeModal)))
            continue;
        bool hasActiveModalChild = false;
        for (QDialog *sub : dlg->findChildren<QDialog *>()) {
            if (sub && sub != dlg && sub->isVisible() && sub->isModal()) {
                hasActiveModalChild = true;
                break;
            }
        }
        if (hasActiveModalChild)
            continue;
        const QVariant targetVar = dlg->property("targetMultiLayerPtr");
        bool shouldInvalidate = false;
        if (targetVar.isValid()) {
            shouldInvalidate = (storedTargetPointer(targetVar) == static_cast<QObject *>(ml));
        } else if (dlg->testAttribute(Qt::WA_DeleteOnClose)) {
            shouldInvalidate = (qobject_cast<PlotDialog *>(dlg) != nullptr
                                || qobject_cast<CurvesDialog *>(dlg) != nullptr
                                || qobject_cast<CurveRangeDialog *>(dlg) != nullptr
                                || qobject_cast<LayerDialog *>(dlg) != nullptr
                                || qobject_cast<FitDialog *>(dlg) != nullptr
                                || qobject_cast<FunctionDialog *>(dlg) != nullptr
                                || qobject_cast<ExpDecayDialog *>(dlg) != nullptr
                                || qobject_cast<InterpolationDialog *>(dlg) != nullptr
                                || qobject_cast<PolynomFitDialog *>(dlg) != nullptr
                                || qobject_cast<IntDialog *>(dlg) != nullptr
                                || qobject_cast<SmoothCurveDialog *>(dlg) != nullptr
                                || qobject_cast<FilterDialog *>(dlg) != nullptr
                                || qobject_cast<FFTDialog *>(dlg) != nullptr);
        }
        if (shouldInvalidate) {
            disconnect(dlg, nullptr, this, nullptr);
            dlg->hide();
            dlg->deleteLater();
        }
    }
}

bool ApplicationWindow::handleColumnMimeDrop(const QMimeData *mimeData, MultiLayer *targetMl,
                                             Graph *targetGraph, int targetAxisId,
                                             bool replaceExisting)
{
    if (!mimeData || !mimeData->hasFormat(QLatin1String(MultiLayer::kColumnMimeType)))
        return false;

    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(
            mimeData->data(QLatin1String(MultiLayer::kColumnMimeType)), &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject())
        return false;

    const QJsonObject obj = doc.object();
    const QString tblName = obj.value(QStringLiteral("table")).toString().trimmed();

    Table *tbl = nullptr;
    if (!tblName.isEmpty()) {
        for (MyWidget *mw : windowsList()) {
            if (Table *cand = qobject_cast<Table *>(mw)) {
                if (cand->name() == tblName) {
                    tbl = cand;
                    break;
                }
            }
        }
        if (!tbl) {
            for (MyWidget *hw : hiddenWindows) {
                if (Table *cand = qobject_cast<Table *>(hw)) {
                    if (cand->name() == tblName) {
                        tbl = cand;
                        break;
                    }
                }
            }
        }
    }
    if (!tbl) {
        const QJsonArray fullArr = obj.value(QStringLiteral("full_columns")).toArray();
        if (!fullArr.isEmpty())
            tbl = table(fullArr.first().toString());
        if (!tbl) {
            const QJsonArray colArr = obj.value(QStringLiteral("columns")).toArray();
            if (!colArr.isEmpty())
                tbl = table(colArr.first().toString());
        }
    }
    if (!tbl || tbl->numCols() <= 0 || tbl->numRows() <= 0)
        return false;

    replaceExisting = replaceExisting || obj.value(QStringLiteral("replace")).toBool(false);
    const bool useRightY = (targetAxisId == QwtPlot::yRight)
            || obj.value(QStringLiteral("right_y")).toBool(false);

    auto resolveColIdx = [tbl](const QString &rawRef) -> int {
        const QString ref = rawRef.trimmed();
        if (ref.isEmpty())
            return -1;
        for (int c = 0; c < tbl->numCols(); ++c) {
            if (tbl->colLabel(c) == ref)
                return c;
        }
        int idx = tbl->colIndex(ref);
        if (idx >= 0 && idx < tbl->numCols())
            return idx;
        idx = tbl->colIndex(QString(tbl->name()) + QStringLiteral("_") + ref);
        if (idx >= 0 && idx < tbl->numCols())
            return idx;
        return -1;
    };

    int xColIdx = -1;
    if (obj.contains(QStringLiteral("x_index"))) {
        const int xi = obj.value(QStringLiteral("x_index")).toInt(-1);
        if (xi >= 0 && xi < tbl->numCols())
            xColIdx = xi;
    }
    if (xColIdx < 0)
        xColIdx = resolveColIdx(obj.value(QStringLiteral("x_full_column")).toString());
    if (xColIdx < 0)
        xColIdx = resolveColIdx(obj.value(QStringLiteral("x_column")).toString());
    if (xColIdx < 0)
        xColIdx = resolveColIdx(obj.value(QStringLiteral("x_col")).toString());

    QVector<int> rawColIndices;
    auto appendUniqueIdx = [](QVector<int> &vec, int idx) {
        if (idx >= 0 && !vec.contains(idx))
            vec.append(idx);
    };

    const QJsonArray colsArr = obj.value(QStringLiteral("columns")).toArray();
    for (const QJsonValue &v : colsArr) {
        if (v.isDouble())
            appendUniqueIdx(rawColIndices, v.toInt(-1));
        else
            appendUniqueIdx(rawColIndices, resolveColIdx(v.toString()));
    }
    if (rawColIndices.isEmpty()) {
        const QJsonArray fullArr = obj.value(QStringLiteral("full_columns")).toArray();
        for (const QJsonValue &v : fullArr)
            appendUniqueIdx(rawColIndices, resolveColIdx(v.toString()));
    }
    if (rawColIndices.isEmpty()) {
        const QJsonArray namesArr = obj.value(QStringLiteral("column_names")).toArray();
        for (const QJsonValue &v : namesArr)
            appendUniqueIdx(rawColIndices, resolveColIdx(v.toString()));
    }
    if (rawColIndices.isEmpty()) {
        const QJsonArray idxArr = obj.value(QStringLiteral("column_indices")).toArray();
        for (const QJsonValue &v : idxArr) {
            const int ci = v.toInt(-1);
            if (ci >= 0 && ci < tbl->numCols())
                appendUniqueIdx(rawColIndices, ci);
        }
    }

    QVector<int> errColIndices;
    const QJsonArray errArr = obj.value(QStringLiteral("err_columns")).toArray();
    for (const QJsonValue &v : errArr)
        appendUniqueIdx(errColIndices, resolveColIdx(v.toString()));

    bool hasNonXPlotCol = false;
    for (int ci : rawColIndices) {
        const int desig = tbl->colPlotDesignation(ci);
        if (desig != SciDAVis::X && desig != SciDAVis::xErr && desig != SciDAVis::yErr) {
            hasNonXPlotCol = true;
            break;
        }
    }

    QVector<int> yColIndices;
    for (int ci : rawColIndices) {
        const int desig = tbl->colPlotDesignation(ci);
        if ((desig == SciDAVis::xErr || desig == SciDAVis::yErr) && rawColIndices.size() > 1)
            appendUniqueIdx(errColIndices, ci);
        else if (desig == SciDAVis::X && hasNonXPlotCol && xColIdx < 0)
            continue;
        else
            appendUniqueIdx(yColIndices, ci);
    }

    if (yColIndices.isEmpty() && errColIndices.isEmpty())
        return false;

    // Pure error-bar drop onto an existing graph layer
    if (yColIndices.isEmpty() && !errColIndices.isEmpty() && targetMl && !replaceExisting) {
        Graph *ag = targetGraph ? targetGraph : targetMl->activeGraph();
        if (!ag)
            ag = targetMl->layer(1);
        if (ag && ag->curves() > 0) {
            QString targetMaster;
            for (int k = ag->curves() - 1; k >= 0; --k) {
                if (auto *dc = dynamic_cast<DataCurve *>(ag->curve(k))) {
                    if (!dynamic_cast<QwtErrorPlotCurve *>(dc) && dc->table() == tbl) {
                        targetMaster = dc->title().text();
                        break;
                    }
                }
            }
            if (targetMaster.isEmpty()) {
                for (int k = ag->curves() - 1; k >= 0; --k) {
                    if (auto *dc = dynamic_cast<DataCurve *>(ag->curve(k))) {
                        if (!dynamic_cast<QwtErrorPlotCurve *>(dc)) {
                            targetMaster = dc->title().text();
                            break;
                        }
                    }
                }
            }
            if (!targetMaster.isEmpty()) {
                const QString before = targetMl->captureUndoSnapshot();
                bool anyAdded = false;
                for (int eIdx : errColIndices) {
                    const QString errFull =
                            QString(tbl->name()) + QStringLiteral("_") + tbl->colLabel(eIdx);
                    const QString masterCol = resolveErrorMasterCurveName(
                            ag, tbl, eIdx, QStringList(), targetMaster);
                    const int dir = (tbl->colPlotDesignation(eIdx) == SciDAVis::xErr)
                            ? QwtErrorPlotCurve::Horizontal
                            : QwtErrorPlotCurve::Vertical;
                    if (ag->addErrorBars(masterCol, tbl, errFull, dir))
                        anyAdded = true;
                }
                if (anyAdded) {
                    ag->updatePlot();
                    targetMl->pushUndoSnapshot(tr("Drop Error Bars"), before);
                    if (d_graph_inspector_dock)
                        d_graph_inspector_dock->setTargetMultiLayer(targetMl, true);
                    emit modified();
                    return true;
                }
            }
        }
        // Fallback: plot error columns as Y if no master curve exists
        yColIndices = errColIndices;
        errColIndices.clear();
    }

    if (yColIndices.isEmpty())
        return false;

    const QJsonArray xColsArr = obj.value(QStringLiteral("x_columns")).toArray();
    const bool hasExplicitStyle = obj.contains(QStringLiteral("style"));
    int style = hasExplicitStyle ? obj.value(QStringLiteral("style")).toInt(defaultCurveStyle)
                                 : defaultCurveStyle;

    bool createdNewGraph = false;
    if (!targetMl) {
        targetMl = new MultiLayer("", &d_workspace, nullptr);
        targetMl->setAttribute(Qt::WA_DeleteOnClose);
        initMultilayerPlot(targetMl, generateUniqueName(defaultGraphBaseName()));
        targetGraph = targetMl->addLayer();
        if (!targetGraph)
            return false;
        setPreferences(targetGraph);
        polishGraph(targetGraph, style);
        createdNewGraph = true;
    } else {
        if (!targetGraph)
            targetGraph = targetMl->activeGraph() ? targetMl->activeGraph() : targetMl->layer(1);
        if (!targetGraph) {
            targetGraph = targetMl->addLayer();
            if (!targetGraph)
                return false;
            setPreferences(targetGraph);
        }
    }

    if (targetGraph->linkedParentLayer())
        targetGraph = targetGraph->linkedParentLayer();
    if (useRightY && !replaceExisting && targetGraph->refuseCurveOnColorBarAxis(QwtPlot::yRight))
        return false;

    const QString beforeSnap = createdNewGraph ? QString() : targetMl->captureUndoSnapshot();

    if (replaceExisting && !createdNewGraph) {
        invalidateModelessGraphDialogs(targetMl);
        for (int k = targetGraph->curves() - 1; k >= 0; --k)
            targetGraph->removeCurve(k);
    }

    int inheritedLineWidth = defaultCurveLineWidth;
    int inheritedSymSize = defaultSymbolSize;
    if (!createdNewGraph && !replaceExisting && targetGraph)
        inheritGraphCurveAppearance(targetGraph, hasExplicitStyle, style, inheritedLineWidth,
                                    inheritedSymSize);

    QStringList insertedFullCols, askedCols;
    for (int pos = 0; pos < yColIndices.size(); ++pos) {
        const int yIdx = yColIndices[pos];
        if (yIdx < 0 || yIdx >= tbl->numCols())
            continue;
        askedCols << tbl->colName(yIdx);
        int curXIdx = xColIdx;
        if (curXIdx < 0 && pos < xColsArr.size()) {
            const QJsonValue &xv = xColsArr.at(pos);
            curXIdx = xv.isDouble() ? xv.toInt(-1) : resolveColIdx(xv.toString());
        }
        if (curXIdx < 0 || curXIdx >= tbl->numCols())
            curXIdx = tbl->colX(yIdx);
        if (curXIdx < 0 || curXIdx >= tbl->numCols())
            curXIdx = tbl->firstXCol();
        if (curXIdx < 0 || curXIdx >= tbl->numCols()) {
            curXIdx = (yColIndices.size() == 1 && yIdx == 0 && tbl->numCols() > 1) ? 1 : 0;
        }
        const QString curXFullCol =
                QString(tbl->name()) + QStringLiteral("_") + tbl->colLabel(curXIdx);
        const QString yFullCol = QString(tbl->name()) + QStringLiteral("_") + tbl->colLabel(yIdx);
        if (!targetGraph->insertCurve(tbl, curXFullCol, yFullCol, style))
            continue;

        const int newCurveIdx = targetGraph->curves() - 1;
        int dataCurveOrder = 0;
        for (int ci = 0; ci < newCurveIdx; ++ci) {
            if (targetGraph->curveType(ci) != Graph::ErrorBars)
                ++dataCurveOrder;
        }
        CurveLayout cl = targetGraph->initCurveLayout(style, dataCurveOrder);
        cl.sSize = inheritedSymSize;
        cl.lWidth = inheritedLineWidth;
        targetGraph->updateCurveLayout(newCurveIdx, &cl);

        if (useRightY) {
            if (QwtPlotCurve *cv = targetGraph->curve(newCurveIdx))
                cv->setAxis(cv->xAxis(), QwtPlot::yRight);
        }
        insertedFullCols.append(yFullCol);
    }

    if (insertedFullCols.isEmpty()) {
        if (createdNewGraph && targetMl) {
            targetMl->askOnCloseEvent(false);
            closeWindow(targetMl);
        } else if (replaceExisting && targetMl && !beforeSnap.isEmpty()) {
            targetMl->restoreSnapshotInPlace(this, beforeSnap);
        }
        return false;
    }

    if (useRightY)
        configureRightYAxisSetup(targetGraph);

    if (!errColIndices.isEmpty()) {
        const QString fallbackMaster = insertedFullCols.last();
        for (int eIdx : errColIndices) {
            if (eIdx < 0 || eIdx >= tbl->numCols())
                continue;
            const QString errFull =
                    QString(tbl->name()) + QStringLiteral("_") + tbl->colLabel(eIdx);
            const QString masterCol = resolveErrorMasterCurveName(
                    targetGraph, tbl, eIdx, insertedFullCols, fallbackMaster);
            const int dir = (tbl->colPlotDesignation(eIdx) == SciDAVis::xErr)
                    ? QwtErrorPlotCurve::Horizontal
                    : QwtErrorPlotCurve::Vertical;
            targetGraph->addErrorBars(masterCol, tbl, errFull, dir);
        }
    }

    if (createdNewGraph) {
        targetGraph->newLegend();
        applyWorksheetMetadataToGraph(targetGraph, tbl, insertedFullCols, style);
        if (useRightY)
            syncSingleRightAxisColor(targetGraph);
        targetGraph->setAutoScale();
        targetMl->arrangeLayers(false, false);
        if (targetMl->undoStack())
            targetMl->undoStack()->clear();
        customMenu(targetMl);
    } else {
        if (replaceExisting || useRightY)
            applyWorksheetMetadataToGraph(targetGraph, tbl, insertedFullCols, style);
        else
            targetGraph->refreshAutoAxisTitlesFromColumns();

        if (useRightY)
            syncSingleRightAxisColor(targetGraph);

        if (targetGraph->legend())
            targetGraph->reconstructLegend();
        else
            targetGraph->newLegend();
        disambiguateMultiTableLegendLabels(targetGraph);

        if (replaceExisting) {
            targetGraph->setAutoScale();
        } else {
            if (useRightY) {
                if (!targetGraph->isAxisUserLocked(QwtPlot::yRight))
                    targetGraph->setAutoScaleAxis(QwtPlot::yRight);
            } else {
                if (!targetGraph->isAxisUserLocked(QwtPlot::yLeft))
                    targetGraph->setAutoScaleAxis(QwtPlot::yLeft);
            }
            if (!targetGraph->isAxisUserLocked(QwtPlot::xBottom))
                targetGraph->setAutoScaleAxis(QwtPlot::xBottom);
        }
        targetGraph->updatePlot();
        targetGraph->replot();
        targetMl->pushUndoSnapshot(
                replaceExisting ? tr("Replace Plotted Columns") : tr("Drop Columns onto Graph"),
                beforeSnap);
    }

    targetMl->setActiveGraph(targetGraph);
    d_workspace.setActiveSubWindow(targetMl);
    if (d_modern_ribbon
        && d_modern_ribbon->workspaceLayoutMode() == ModernRibbonBar::LayoutSplitTableGraph) {
        d_modern_ribbon->applySplitWorkspaceGeometry();
    }
    if (d_graph_inspector_dock)
        d_graph_inspector_dock->setTargetMultiLayer(targetMl, true);
    updateGraphInspectorResponsiveness();
    updateUndoRedoActionsForActiveWindow();
    const QString leftOut = columnsLeftOutMessage(targetGraph, tbl, askedCols);
    if (!leftOut.isEmpty())
        showUxHint(leftOut);
    emit modified();
    return true;
}

//! The active worksheet, or the one behind the active graph. A matrix, a note or a 3D graph has
//! none: nullptr, never the data of some other window (as for the Line button of the ribbon).
static Table *resolvePlotSourceTable(ApplicationWindow *app, QMdiArea &workspace)
{
    MyWidget *active = app ? app->activeWindow() : nullptr;
    if (!active)
        active = qobject_cast<MyWidget *>(workspace.activeSubWindow());
    Table *t = qobject_cast<Table *>(active);
    if (MultiLayer *ml = qobject_cast<MultiLayer *>(active)) {
        t = ModernRibbonHudInternal::sourceTableFromMultiLayer(ml);
        if (!ModernRibbonHudInternal::isUsableRibbonWorksheet(app, t))
            t = nullptr;
    }
    if (!active && app) {
        for (MyWidget *w : app->windowsList()) {
            Table *cand = qobject_cast<Table *>(w);
            if (cand && !cand->isHidden()) {
                t = cand;
                break;
            }
        }
    }
    return t;
}

static QStringList resolvePlotYColumns(Table *t)
{
    if (!t)
        return {};
    QStringList yCols = t->selectedYColumns();
    if (yCols.isEmpty())
        yCols = t->YColumns();
    if (yCols.isEmpty()) {
        for (int c = 0; c < t->numCols(); ++c) {
            if (t->colPlotDesignation(c) != SciDAVis::X)
                yCols << t->colName(c);
        }
    }
    return yCols;
}

static void resolveSelectedRowRange(Table *t, int &startRow, int &endRow)
{
    startRow = (t && t->selectedRowCount(false) >= 2) ? t->firstSelectedRow(false) : 0;
    endRow = (t && t->selectedRowCount(false) >= 2) ? t->lastSelectedRow(false)
                                                   : (t ? qMax(0, t->numRows() - 1) : 0);
    if (startRow < 0 || endRow < startRow) {
        startRow = 0;
        endRow = t ? qMax(0, t->numRows() - 1) : 0;
    }
}

static void runPlotStackedBars(ApplicationWindow *app, QMdiArea &workspace,
                               GraphInspectorDock *dock, bool horizontal, bool percent100)
{
    if (!app)
        return;
    Table *t = resolvePlotSourceTable(app, workspace);
    if (!t) {
        app->showUxHint(ApplicationWindow::tr(
                "Please open or select a worksheet before creating a stacked bar chart."));
        return;
    }

    const QStringList yCols = resolvePlotYColumns(t);
    if (yCols.isEmpty()) {
        app->showUxHint(
                ApplicationWindow::tr("The worksheet '%1' has no Y columns to plot.").arg(t->name()));
        return;
    }

    int startRow = 0, endRow = 0;
    resolveSelectedRowRange(t, startRow, endRow);

    const int style = horizontal ? Graph::HorizontalBars : Graph::VerticalBars;
    MultiLayer *ml = app->multilayerPlot(t, yCols, style, startRow, endRow);
    if (!ml)
        return;
    if (Graph *ag = ml->activeGraph()) {
        bool allNonNeg = true;
        for (int ci = 0; ci < ag->curves(); ++ci) {
            if (QwtBarCurve *bc = dynamic_cast<QwtBarCurve *>(ag->curve(ci))) {
                bc->setStackMode(percent100 ? QwtBarCurve::StackPercent100
                                            : QwtBarCurve::StackCumulative);
                ag->setBarsGap(ci, 30, 0);
                for (int pi = 0; pi < bc->dataSize(); ++pi) {
                    const double v = horizontal ? bc->x(pi) : bc->y(pi);
                    if (std::isfinite(v) && v < 0.0)
                        allNonNeg = false;
                }
            }
        }
        ag->setAutoScale();
        if (percent100 && allNonNeg) {
            const int valAxis = horizontal ? QwtPlot::xBottom : QwtPlot::yLeft;
            ag->setScale(valAxis, 0.0, 100.0);
        }
        const bool outside = !percent100
                && ag->plotWidget()->property("_toriBarLegendOutside").toBool();
        if (ag->legend() && !outside && !ag->placeBarLegendOutside(percent100))
            ag->placeLegendAnchor(Graph::LegendAutoAvoidData, nullptr, 12);
        ag->replot();
        emit ml->modifiedPlot();
    }
    if (ml->undoStack())
        ml->undoStack()->clear();
    app->activateSubWindow(ml);
    if (dock && dock->targetMultiLayer() == ml)
        dock->setTargetMultiLayer(ml, true);
    app->updateUndoRedoActionsForActiveWindow();
    emit app->modified();
}

void ApplicationWindow::plotStackedBars()
{
    runPlotStackedBars(this, d_workspace, d_graph_inspector_dock, false, false);
}

void ApplicationWindow::plotStackedBars100()
{
    runPlotStackedBars(this, d_workspace, d_graph_inspector_dock, false, true);
}

void ApplicationWindow::plotStackedHorizontalBars()
{
    runPlotStackedBars(this, d_workspace, d_graph_inspector_dock, true, false);
}

void ApplicationWindow::plotStackedHorizontalBars100()
{
    runPlotStackedBars(this, d_workspace, d_graph_inspector_dock, true, true);
}

void ApplicationWindow::plotStackedArea()
{
    const ScopedProjectUndoStep oneStep(project());
    Table *t = resolvePlotSourceTable(this, d_workspace);
    if (!t) {
        showUxHint(tr("Please open or select a worksheet before creating a plot."));
        return;
    }

    const QStringList yCols = resolvePlotYColumns(t);
    if (yCols.isEmpty()) {
        showUxHint(tr("The worksheet '%1' has no Y columns to plot.").arg(t->name()));
        return;
    }

    int startRow = 0, endRow = 0;
    resolveSelectedRowRange(t, startRow, endRow);

    if (yCols.size() == 1) {
        MultiLayer *ml = multilayerPlot(t, yCols, Graph::Area, startRow, endRow);
        if (ml && ml->undoStack())
            ml->undoStack()->clear();
        updateUndoRedoActionsForActiveWindow();
        return;
    }

    const int nRows = qMax(0, endRow - startRow + 1);
    const int xIdx = t->colX(t->colIndex(yCols.first()));
    Column *srcX = (xIdx >= 0) ? t->column(xIdx) : nullptr;
    const bool isTextX = srcX && srcX->columnMode() == SciDAVis::ColumnMode::Text;
    const bool isTypedNonNumX = srcX && !isTextX
            && srcX->columnMode() != SciDAVis::ColumnMode::Numeric;

    QList<Column *> stCols;
    Column *colX = new Column(QStringLiteral("X"),
                              isTypedNonNumX ? srcX->columnMode()
                                             : SciDAVis::ColumnMode::Numeric);
    colX->setPlotDesignation(SciDAVis::X);
    QStringList catLabels;
    // The row number is the X value only without an X column and for text. As in a plain area plot,
    // a row without X, or without any Y, is left out.
    QVector<bool> hasPoint(nRows, true);
    if (isTypedNonNumX) {
        colX->copy(srcX, startRow, 0, nRows);
    } else {
        for (int r = 0; r < nRows; ++r) {
            const int srcRow = startRow + r;
            double xv = double(r + 1);
            if (srcX && !isTextX) {
                xv = t->cell(srcRow, xIdx);
                hasPoint[r] = !srcX->isInvalid(srcRow) && !srcX->isMasked(srcRow)
                        && std::isfinite(xv);
            } else if (isTextX) {
                const QString txt = srcX->isInvalid(srcRow) ? QString()
                                                            : srcX->textAt(srcRow).trimmed();
                catLabels.append(txt);
            }
            if (hasPoint[r])
                colX->setValueAt(r, xv);
            else
                colX->setInvalid(r);
        }
    }
    stCols << colX;

    const int K = yCols.size();
    QVector<Column *> cumCols(K, nullptr);
    for (int k = 0; k < K; ++k) {
        const int yi = t->colIndex(yCols[k]);
        QString lbl = (yi >= 0) ? t->colLabel(yi) : yCols[k];
        if (lbl.isEmpty())
            lbl = yCols[k];
        cumCols[k] = new Column(lbl, SciDAVis::ColumnMode::Numeric);
        cumCols[k]->setPlotDesignation(SciDAVis::Y);
        cumCols[k]->setComment(lbl);
        stCols << cumCols[k];
    }

    for (int r = 0; r < nRows; ++r) {
        const int srcRow = startRow + r;
        double running = 0.0;
        bool anyY = false;
        for (int k = 0; k < K; ++k) {
            const int yi = t->colIndex(yCols[k]);
            double val = 0.0;
            if (yi >= 0 && t->column(yi) && !t->column(yi)->isInvalid(srcRow)
                && !t->column(yi)->isMasked(srcRow)) {
                const double cand = t->cell(srcRow, yi);
                if (std::isfinite(cand)) {
                    val = cand;
                    anyY = true;
                }
            }
            running += val;
            cumCols[k]->setValueAt(r, running);
        }
        if (!anyY || !hasPoint[r]) {
            for (int k = 0; k < K; ++k)
                cumCols[k]->setInvalid(r);
        }
    }

    Table *stTbl = newHiddenTable(generateUniqueName(QStringLiteral("StackedArea")),
                                  QStringLiteral("StackedArea"), stCols);
    if (!stTbl) {
        qDeleteAll(stCols);
        return;
    }

    QStringList orderedCols;
    for (int k = K - 1; k >= 0; --k)
        orderedCols << stTbl->colName(k + 1);

    MultiLayer *ml = multilayerPlot(stTbl, orderedCols, Graph::Area, 0, qMax(0, nRows - 1));
    if (!ml)
        return;
    if (Graph *ag = ml->activeGraph()) {
        const QList<QColor> &okabe = Graph::okabeItoColors();
        for (int ci = 0; ci < ag->curves(); ++ci) {
            if (QwtPlotCurve *pc = ag->curve(ci)) {
                const int origIdx = K - 1 - ci;
                QColor fillCol = okabe.at((origIdx >= 0 ? origIdx : ci) % okabe.size());
                QColor fillAlpha = fillCol;
                fillAlpha.setAlpha(220);
                QPen linePen(fillCol.darker(135), 1.5, Qt::SolidLine);
                pc->setPen(linePen);
                pc->setBrush(QBrush(fillAlpha, Qt::SolidPattern));
                if (origIdx >= 0 && origIdx < yCols.size()) {
                    const int yi = t->colIndex(yCols[origIdx]);
                    if (yi >= 0 && t->column(yi)) {
                        const QString ln = t->column(yi)->longName().trimmed();
                        if (!ln.isEmpty())
                            pc->setTitle(ln);
                    }
                }
            }
        }
        if (isTextX && !catLabels.isEmpty())
            ag->setCategoryLabels(QwtPlot::xBottom, catLabels);
        if (srcX)
            ag->setXAxisTitle(srcX->formattedAxisTitle());
        ag->setAutoScale();
        // The height of a band is its value only if the axis starts at 0.
        if (const QwtScaleDiv *y = ag->plotWidget()->axisScaleDiv(QwtPlot::yLeft)) {
            if (y->lowerBound() > 0.0)
                ag->setScale(QwtPlot::yLeft, 0.0, y->upperBound());
            else if (y->upperBound() < 0.0)
                ag->setScale(QwtPlot::yLeft, y->lowerBound(), 0.0);
        }
        if (ag->legend()) {
            ag->reconstructLegend();
            ag->placeLegendAnchor(Graph::LegendAutoAvoidData, nullptr, 12);
        }
        ag->replot();
        emit ml->modifiedPlot();
    }
    ToriUx::dismissPlotThisDataBar(t);
    if (ml->undoStack())
        ml->undoStack()->clear();
    activateSubWindow(ml);
    if (d_graph_inspector_dock && d_graph_inspector_dock->targetMultiLayer() == ml)
        d_graph_inspector_dock->setTargetMultiLayer(ml, true);
    updateUndoRedoActionsForActiveWindow();
    emit modified();
    hintUnselectedRowsInPlot(t); // multilayerPlot() above has only seen the sheet with the sums
}

void ApplicationWindow::plotBubble()
{
    Table *t = resolvePlotSourceTable(this, d_workspace);
    if (!t) {
        showUxHint(tr("Please open or select a worksheet before creating a plot."));
        return;
    }

    QStringList numNonX;
    for (const QString &cn : t->selectedColumns()) {
        const int idx = t->colIndex(cn);
        if (idx >= 0 && t->colPlotDesignation(idx) != SciDAVis::X && t->column(idx)
            && t->column(idx)->columnMode() == SciDAVis::ColumnMode::Numeric) {
            numNonX << cn;
        }
    }
    if (numNonX.size() < 2) {
        numNonX.clear();
        for (int c = 0; c < t->numCols(); ++c) {
            if (t->colPlotDesignation(c) != SciDAVis::X && t->column(c)
                && t->column(c)->columnMode() == SciDAVis::ColumnMode::Numeric) {
                numNonX << t->colName(c);
            }
        }
    }
    if (numNonX.size() < 2) {
        showUxHint(tr("The worksheet '%1' has no Y columns to plot.").arg(t->name()));
        return;
    }

    const int yIdx = t->colIndex(numNonX.first());
    const int xIdx = (yIdx >= 0) ? t->colX(yIdx) : t->firstXCol();
    const QString xCol = (xIdx >= 0) ? t->colName(xIdx) : QString();
    const QString yCol = numNonX.at(0);
    const QString sizeCol = numNonX.at(1);
    const QString zCol = (numNonX.size() >= 3) ? numNonX.at(2) : sizeCol;

    int startRow = 0, endRow = 0;
    resolveSelectedRowRange(t, startRow, endRow);
    MultiLayer *ml = ExtraPlotTypes::plotColorMappedScatter(
            this, t, xCol, yCol, zCol, sizeCol, Spectrogram::PresetViridis, false, startRow, endRow);
    if (!ml)
        return;
    if (Graph *ag = ml->activeGraph()) {
        if (ag->curves() > 0) {
            if (DataCurve *dc = dynamic_cast<DataCurve *>(ag->curve(0))) {
                DataCurve::PointColorMap pm = dc->pointColorMap();
                pm.sizeMinPx = 6.0;
                pm.sizeMaxPx = 28.0;
                dc->setPointColorMap(pm);
            }
        }
        ag->setAutoScale();
        if (ag->legend())
            ag->placeLegendAnchor(Graph::LegendAutoAvoidData, nullptr, 12);
        ag->replot();
        emit ml->modifiedPlot();
    }
    if (ml->undoStack())
        ml->undoStack()->clear();
    activateSubWindow(ml);
    if (d_graph_inspector_dock && d_graph_inspector_dock->targetMultiLayer() == ml)
        d_graph_inspector_dock->setTargetMultiLayer(ml, true);
    updateUndoRedoActionsForActiveWindow();
    emit modified();
    hintUnselectedRowsInPlot(t);
}

void ApplicationWindow::plotScatterMatrix()
{
    Table *t = resolvePlotSourceTable(this, d_workspace);
    if (!t) {
        showUxHint(tr("Please open or select a worksheet before creating a plot."));
        return;
    }

    QStringList cols;
    for (const QString &cn : t->selectedColumns()) {
        const int idx = t->colIndex(cn);
        if (idx >= 0 && t->column(idx)
            && t->column(idx)->columnMode() == SciDAVis::ColumnMode::Numeric) {
            cols << cn;
        }
    }
    if (cols.size() < 2) {
        cols.clear();
        for (int c = 0; c < t->numCols(); ++c) {
            if (t->column(c) && t->column(c)->columnMode() == SciDAVis::ColumnMode::Numeric)
                cols << t->colName(c);
        }
    }
    if (cols.size() < 2) {
        showUxHint(tr("The worksheet '%1' has no Y columns to plot.").arg(t->name()));
        return;
    }
    QStringList leftOut;
    while (cols.size() > 6)
        leftOut.prepend(t->colLabel(t->colIndex(cols.takeLast())));

    int startRow = 0, endRow = 0;
    resolveSelectedRowRange(t, startRow, endRow);
    const int K = cols.size();

    MultiLayer *ml = new MultiLayer("", &d_workspace, 0);
    ml->setAttribute(Qt::WA_DeleteOnClose);
    initMultilayerPlot(ml, generateUniqueName(defaultGraphBaseName()));

    for (int r = 0; r < K; ++r) {
        for (int c = 0; c < K; ++c) {
            Graph *ag = ml->addLayer();
            if (!ag)
                continue;
            setPreferences(ag);
            if (r == c) {
                ag->insertCurvesList(t, QStringList() << cols[r], Graph::Histogram, 1, 3,
                                     startRow, endRow);
            } else {
                ag->insertCurvesList(t, QStringList() << cols[r], Graph::Scatter,
                                     defaultCurveLineWidth, defaultSymbolSize, startRow, endRow,
                                     cols[c]);
            }
            polishGraph(ag, (r == c) ? Graph::Histogram : Graph::Scatter);
            ag->scaleFonts(qBound(0.60, 1.0 - 0.08 * double(K - 2), 0.90));
            const int xIdx = t->colIndex(cols[c]);
            const int yIdx = t->colIndex(cols[r]);
            const QString xLbl = (xIdx >= 0) ? t->column(xIdx)->formattedAxisTitle() : cols[c];
            const QString yLbl = (yIdx >= 0) ? t->column(yIdx)->formattedAxisTitle() : cols[r];
            ag->setXAxisTitle((r == K - 1) ? xLbl : QString());
            ag->setYAxisTitle((c == 0) ? yLbl : QString());
            ag->setAutoScale();
            ag->replot();
        }
    }

    ml->setRows(K);
    ml->setCols(K);
    const int sidePx = qBound(760, K * 230, 1440);
    ml->setPageSizePhysical(sidePx, sidePx, MultiLayer::UnitPx, 96);
    ml->applyPendingNewGraphStylePreset();
    ml->setPageSizePhysical(sidePx, sidePx, MultiLayer::UnitPx, 96);
    {
        LayoutPageGrowthScope growthGuard(ml);
        ml->arrangeLayers(false, false);
    }
    if (isOriginProUiStyle()) {
        arrangeOriginProSubWindow(ml, true, true);
        ml->setProperty("_tg_origin_framed", true);
    }
    if (ml->fitPageZoomFactor() < 1.0)
        ml->fitPageZoomToViewport();
    ToriUx::dismissPlotThisDataBar(t);
    customMenu(ml);
    if (ml->undoStack())
        ml->undoStack()->clear();
    activateSubWindow(ml);
    if (d_graph_inspector_dock)
        d_graph_inspector_dock->setTargetMultiLayer(ml, true);
    updateUndoRedoActionsForActiveWindow();
    emit modified();
    QString hint;
    if (!leftOut.isEmpty()) {
        hint = tr("A scatter matrix shows up to 6 columns. Left out: %1")
                       .arg(leftOut.join(QStringLiteral(", ")));
        showUxHint(hint);
    }
    hintUnselectedRowsInPlot(t, hint);
}

void ApplicationWindow::plotGroupedBox()
{
    const ScopedProjectUndoStep oneStep(project());
    Table *t = resolvePlotSourceTable(this, d_workspace);
    if (!t) {
        showUxHint(tr("Please open or select a worksheet before creating a plot."));
        return;
    }

    QStringList yCols = resolvePlotYColumns(t);
    if (yCols.isEmpty()) {
        showUxHint(tr("The worksheet '%1' has no Y columns to plot.").arg(t->name()));
        return;
    }

    int startRow = 0, endRow = 0;
    resolveSelectedRowRange(t, startRow, endRow);

    Table *plotTable = t;
    QStringList boxCols = yCols;
    int plotStart = startRow;
    int plotEnd = endRow;
    QString pooledHint;

    if (yCols.size() == 1) {
        const int yIdx = t->colIndex(yCols.first());
        int grpIdx = (yIdx >= 0) ? t->colX(yIdx) : t->firstXCol();
        if (grpIdx < 0 || grpIdx == yIdx) {
            for (int c = 0; c < t->numCols(); ++c) {
                if (c != yIdx && t->column(c)
                    && t->column(c)->columnMode() == SciDAVis::ColumnMode::Text) {
                    grpIdx = c;
                    break;
                }
            }
        }
        if (grpIdx >= 0 && grpIdx != yIdx && t->column(grpIdx) && t->column(yIdx)) {
            QStringList groupOrder;
            QHash<QString, QVector<double>> groupedVals;
            int valueCount = 0;
            for (int r : plotRows(t)) {
                if (t->column(grpIdx)->isInvalid(r) || t->column(yIdx)->isInvalid(r)
                    || t->column(yIdx)->isMasked(r) || t->column(grpIdx)->isMasked(r)) {
                    continue;
                }
                const QString gKey = plotCellLabel(t, r, grpIdx);
                const double val = t->cell(r, yIdx);
                if (gKey.isEmpty() || !std::isfinite(val))
                    continue;
                if (!groupedVals.contains(gKey))
                    groupOrder << gKey;
                groupedVals[gKey].append(val);
                ++valueCount;
            }
            // Many different numbers are the X values of a curve unless they repeat.
            const int groups = groupOrder.size();
            const bool isGrouping = groups <= 16
                    || t->column(grpIdx)->columnMode() == SciDAVis::ColumnMode::Text
                    || 2 * groups <= valueCount;
            if (groups > 100 || !isGrouping) {
                pooledHint = tr("The plot shows one box of all values, because the group column "
                                "'%1' has %2 different entries.")
                                     .arg(t->colLabel(grpIdx), QString::number(groups));
            } else if (groups >= 2) {
                int maxLen = 0;
                for (const QString &gk : groupOrder)
                    maxLen = qMax(maxLen, groupedVals.value(gk).size());
                QList<Column *> gCols;
                for (const QString &gk : groupOrder) {
                    auto *col = new Column(gk, SciDAVis::ColumnMode::Numeric);
                    col->setPlotDesignation(SciDAVis::Y);
                    const QVector<double> &vals = groupedVals.value(gk);
                    for (int r = 0; r < vals.size(); ++r)
                        col->setValueAt(r, vals[r]);
                    gCols << col;
                }
                if (Table *gt = newHiddenTable(generateUniqueName(QStringLiteral("GroupedBox")),
                                               QStringLiteral("GroupedBox"), gCols)) {
                    plotTable = gt;
                    boxCols.clear();
                    for (int c = 0; c < gt->numCols(); ++c)
                        boxCols << gt->colName(c);
                    plotStart = 0;
                    plotEnd = qMax(0, maxLen - 1);
                } else {
                    qDeleteAll(gCols);
                }
            }
        }
    }

    MultiLayer *ml = multilayerPlot(plotTable, boxCols, Graph::Box, plotStart, plotEnd);
    if (!ml)
        return;
    if (Graph *ag = ml->activeGraph()) {
        const QList<QColor> &okabe = Graph::okabeItoColors();
        for (int ci = 0; ci < ag->curves(); ++ci) {
            if (BoxCurve *bc = dynamic_cast<BoxCurve *>(ag->curve(ci))) {
                const QColor fillCol = okabe.at(ci % okabe.size());
                QColor fillAlpha = fillCol;
                fillAlpha.setAlpha(180);
                bc->setPen(QPen(fillCol.darker(145), 1.5, Qt::SolidLine));
                bc->setBrush(QBrush(fillAlpha, Qt::SolidPattern));
                bc->setWhiskersRange(BoxCurve::Tukey15IQR, 1.5);
                bc->setShowDataPoints(true);
            }
        }
        ag->setAutoScale();
        if (ag->legend())
            ag->placeLegendAnchor(Graph::LegendAutoAvoidData, nullptr, 12);
        ag->replot();
        emit ml->modifiedPlot();
    }
    ToriUx::dismissPlotThisDataBar(t);
    if (ml->undoStack())
        ml->undoStack()->clear();
    activateSubWindow(ml);
    if (d_graph_inspector_dock && d_graph_inspector_dock->targetMultiLayer() == ml)
        d_graph_inspector_dock->setTargetMultiLayer(ml, true);
    updateUndoRedoActionsForActiveWindow();
    emit modified();
    if (!pooledHint.isEmpty())
        showUxHint(pooledHint);
}

void ApplicationWindow::plotPolarData()
{
    QPointer<Table> safeT = resolvePlotSourceTable(this, d_workspace);
    if (!safeT || safeT->numCols() < 2 || safeT->numRows() < 1) {
        showUxHint(tr("Polar plot requires a worksheet with at least one angle column and one radius column."));
        return;
    }

    int thetaCol = safeT->firstXCol();
    if (thetaCol < 0 || thetaCol >= safeT->numCols())
        thetaCol = 0;

    QStringList selY = safeT->selectedYColumns();
    if (selY.isEmpty())
        selY = safeT->YColumns();
    if (selY.isEmpty()) {
        for (int c = 0; c < safeT->numCols(); ++c) {
            if (c != thetaCol)
                selY << safeT->colName(c);
        }
    }
    if (selY.isEmpty()) {
        showUxHint(tr("No numeric radius columns were found in '%1'.").arg(safeT->name()));
        return;
    }

    bool inRadians = false;
    QList<int> radiusCols;
    QPointer<ApplicationWindow> safeSelf(this);
    if (!isNonInteractiveContext(this) && safeT->numCols() >= 2) {
        SafeWidgetGuard<QDialog> dlgGuard{ QPointer<QDialog>(new QDialog(this)) };
        if (!dlgGuard.ptr)
            return;
        QDialog *dlg = dlgGuard.ptr.data();
        dlg->setWindowTitle(tr("Polar Plot"));
        dlg->setMinimumWidth(380);
        QVBoxLayout *vbox = new QVBoxLayout(dlg);
        QFormLayout *form = new QFormLayout();
        QComboBox *cbTheta = new QComboBox(dlg);
        for (int c = 0; c < safeT->numCols(); ++c)
            cbTheta->addItem(safeT->colLabel(c), c);
        cbTheta->setCurrentIndex(qBound(0, thetaCol, safeT->numCols() - 1));
        QComboBox *cbUnits = new QComboBox(dlg);
        cbUnits->addItem(tr("Degrees (0–360°)"), false);
        cbUnits->addItem(tr("Radians (0–2π)"), true);
        form->addRow(tr("Angle Column (θ):"), cbTheta);
        form->addRow(tr("Angle Units:"), cbUnits);
        vbox->addLayout(form);

        vbox->addWidget(new QLabel(tr("Radius Column(s) (r):"), dlg));
        QListWidget *rList = new QListWidget(dlg);
        for (int c = 0; c < safeT->numCols(); ++c) {
            QListWidgetItem *it = new QListWidgetItem(safeT->colLabel(c), rList);
            it->setData(Qt::UserRole, c);
            it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
            const bool isSelY = selY.contains(safeT->colName(c));
            it->setCheckState((isSelY && c != thetaCol) ? Qt::Checked : Qt::Unchecked);
        }
        if (rList->count() > 0) {
            bool anyChecked = false;
            for (int i = 0; i < rList->count(); ++i)
                anyChecked |= (rList->item(i)->checkState() == Qt::Checked);
            if (!anyChecked && rList->count() > 1)
                rList->item(1)->setCheckState(Qt::Checked);
        }
        vbox->addWidget(rList, 1);

        QDialogButtonBox *btns =
                new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, dlg);
        QObject::connect(btns, &QDialogButtonBox::accepted, dlg, &QDialog::accept);
        QObject::connect(btns, &QDialogButtonBox::rejected, dlg, &QDialog::reject);
        vbox->addWidget(btns);
        if (dlgGuard.ptr->exec() != QDialog::Accepted || !safeSelf || !safeT || !dlgGuard.ptr)
            return;

        thetaCol = cbTheta->currentData().toInt();
        inRadians = cbUnits->currentData().toBool();
        for (int i = 0; i < rList->count(); ++i) {
            if (rList->item(i)->checkState() == Qt::Checked)
                radiusCols << rList->item(i)->data(Qt::UserRole).toInt();
        }
    } else {
        for (const QString &yn : selY) {
            const int ci = safeT->colIndex(yn);
            if (ci >= 0)
                radiusCols << ci;
        }
    }

    if (!safeT || thetaCol < 0 || thetaCol >= safeT->numCols())
        return;

    QList<int> validRadiusCols;
    for (int rc : radiusCols) {
        if (rc >= 0 && rc < safeT->numCols())
            validRadiusCols << rc;
    }
    radiusCols = validRadiusCols;

    if (radiusCols.isEmpty()) {
        if (!isNonInteractiveContext(this)) {
            SafeModal::warning(this, tr("Polar Plot"),
                                 tr("Please select at least one radius column."));
        }
        return;
    }

    const QVector<int> rows = plotRows(safeT);

    MultiLayer *ml = multilayerPlot(generateUniqueName(tr("Polar")));
    if (!ml)
        return;
    Graph *ag = ml->addLayer();
    if (!ag)
        return;
    setPreferences(ag);
    int plottedSeries = 0;
    for (int rc : radiusCols) {
        QVector<double> thVec, rVec;
        for (int row : rows) {
            const double th = plotCellValue(safeT, row, thetaCol);
            const double rv = plotCellValue(safeT, row, rc);
            if (std::isfinite(th) && std::isfinite(rv)) {
                thVec.append(th);
                rVec.append(rv);
            }
        }
        if (thVec.isEmpty())
            continue;
        Column *rcObj = safeT->column(rc);
        const QString lbl = (rcObj && !rcObj->longName().trimmed().isEmpty())
                ? rcObj->formattedAxisTitle()
                : safeT->colLabel(rc);
        ag->setupPolarPlot(thVec, rVec, lbl, inRadians);
        ++plottedSeries;
    }

    if (plottedSeries == 0) {
        ml->askOnCloseEvent(false);
        closeWindow(ml);
        if (!isNonInteractiveContext(this)) {
            SafeModal::warning(this, tr("Polar Plot"),
                                 tr("No valid finite (theta, r) numeric pairs were found."));
        }
        return;
    }
    ToriUx::dismissPlotThisDataBar(safeT);
    if (!ag->hasLegend())
        ag->newLegend();
    ag->placeLegendAnchor(Graph::LegendTopRight);
    ag->replot();
    ml->arrangeLayers(false, false);
    if (ml->undoStack())
        ml->undoStack()->clear();
    customMenu(ml);
    activateSubWindow(ml);
    if (d_graph_inspector_dock)
        d_graph_inspector_dock->setTargetMultiLayer(ml, true);
    emit modified();
}
