/***************************************************************************
    File                 : Graph3D.h
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : 3D graph widget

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
#ifndef GRAPH3D_H
#define GRAPH3D_H

#include <qwt3d_surfaceplot.h>
#include <qwt3d_function.h>

#include <QTimer>
#include <QVector>
#include <QEvent>
#include <QPoint>
#include <QPointer>

#include "Table.h"
#include "Matrix.h"

using namespace Qwt3D;

class QLabel;
class UserFunction;

/*!\brief 3D graph widget.
 *
 * This provides 3D plotting using Qwt3D.
 *
 * \section future_plans Future Plans
 * If MultiLayer is extended to accept any QWidget, Graph3D wouldn't have to inherit from MyWidget
 * any more. It could also make sense to unify the interface with other plot types; see
 * documentation of Graph. Big problem here: export to vector formats. Qwt3D's export filters write
 * directly to a file, so they can't be combined with output generated via QPrinter.
 */
class Graph3D : public MyWidget
{
    Q_OBJECT

public:
    Graph3D(const QString &label, QWidget *parent = 0, const char *name = 0,
            Qt::WindowFlags f = Qt::Widget);
    ~Graph3D();

    enum PlotType { Scatter = 0, Trajectory = 1, Bars = 2 };
    enum PointStyle { None = 0, Dots = 1, VerticalBars = 2, HairCross = 3, Cones = 4 };

    Qwt3D::SurfacePlot *sp;
    UserFunction *func;

public slots:
    void copy(Graph3D *g);
    void initPlot();
    void initCoord();
    void addFunction(const QString &s, double xl, double xr, double yl, double yr, double zl,
                     double zr);
    void insertFunction(const QString &s, double xl, double xr, double yl, double yr, double zl,
                        double zr);
    void insertNewData(Table *table, const QString &colName);

    Matrix *matrix() { return d_matrix.data(); };
    void addMatrixData(Matrix *m); // used to plot matrixes
    void addMatrixData(Matrix *m, double xl, double xr, double yl, double yr, double zl, double zr);
    void updateMatrixData(Matrix *m);

    void addData(Table *table, const QString &colName);
    /*!
     * used when creating a ribbon plot from the plot wizard
     */
    void addData(Table *table, int xcol, int ycol);
    void addData(Table *table, const QString &xColName, const QString &yColName);
    void addData(Table *table, const QString &xColName, const QString &yColName, double xl,
                 double xr, double yl, double yr, double zl, double zr);
    void addData(Table *table, int xCol, int yCol, int zCol, int type);
    void addData(Table *table, int xCol, int yCol, int zCol, double xl, double xr, double yl,
                 double yr, double zl, double zr);

    void clearData();
    //! Shows the data again that clearData() took out: the worksheet columns \a association of
    //! \a table, or \a matrix. False when a column of it is missing.
    bool restoreData(Table *table, Matrix *matrix, const QString &association);
    bool hasData() { return sp->hasData(); };

    void updateData(Table *table);
    void updateDataXY(Table *table, int xCol, int yCol);
    void updateDataXYZ(Table *table, int xCol, int yCol, int zCol);

    void changeMatrix(Matrix *m);
    void changeDataColumn(Table *table, const QString &colName);

    //! \name User Functions
    //@{
    UserFunction *userFunction();
    QString formula();
    //@}

    //! \name Event Handlers
    //@{
    bool eventFilter(QObject *object, QEvent *e);
    void resizeEvent(QResizeEvent *);
    void contextMenuEvent(QContextMenuEvent *e);
    void scaleFonts(double factor);
    void setIgnoreFonts(bool ok) { ignoreFonts = ok; };
    //@}

    //! \name Axes
    //@{
    void setFramed();
    void setBoxed();
    void setNoAxes();
    bool isOrthogonal() { return sp->ortho(); };
    void setOrtho(bool on = true) { sp->setOrtho(on); };

    QStringList axesLabels() { return labels; };
    void updateLabel(int axis, const QString &label, const QFont &f);
    void setAxesLabels(const QStringList &lst);
    void resetAxesLabels();

    QFont xAxisLabelFont();
    QFont yAxisLabelFont();
    QFont zAxisLabelFont();

    void setXAxisLabelFont(const QFont &fnt);
    void setYAxisLabelFont(const QFont &fnt);
    void setZAxisLabelFont(const QFont &fnt);

    void setXAxisLabelFont(const QStringList &lst);
    void setYAxisLabelFont(const QStringList &lst);
    void setZAxisLabelFont(const QStringList &lst);

    QFont numbersFont();
    void setNumbersFont(const QFont &font);
    void setNumbersFont(const QStringList &lst);

    double xStart();
    double xStop();
    double yStart();
    double yStop();
    double zStart();
    double zStop();
    QStringList scaleLimits();
    //! Range, ticks and type of an axis as in scaleLimits(); empty limits: automatic range
    void updateScale(int axis, const QStringList &options);
    void updateScales(double xl, double xr, double yl, double yr, double zl, double zr);
    void updateScales(double xl, double xr, double yl, double yr, double zl, double zr, int xcol,
                      int ycol);
    void updateScales(double xl, double xr, double yl, double yr, double zl, double zr, int xCol,
                      int yCol, int zCol);
    void updateScalesFromMatrix(double xl, double xr, double yl, double yr, double zl, double zr);

    QStringList scaleTicks();
    void setTicks(const QStringList &options);
    void setScaleTypes(const QStringList &types);

    //! The present range of the axis (0 = X, 1 = Y, 2 = Z) was set by the user: it stays when the
    //! data change. Other ranges follow the data.
    void setUserRange(int axis);
    //! Gives the axis the range of the data again (not for functions, which have none)
    void setAutoRange(int axis);
    //! Saved line "UserRanges": which of the present ranges were set by the user
    void setUserRanges(const QStringList &flags);

    void updateTickLength(int, double majorLength, double minorLength);
    void adjustLabels(int val);
    int labelsDistance() { return labelsDist; };

    QStringList axisTickLengths();
    void setTickLengths(const QStringList &lst);
    //@}

    //! \name Mesh
    //@{
    void setNoGrid();
    void setHiddenLineGrid();
    void setLineGrid();
    void setFilledMesh();
    void setPointsMesh();
    void setBarsPlot();
    void setFloorData();
    void setFloorIsolines();
    void setEmptyFloor();

    void setMeshLineWidth(int lw);
    double meshLineWidth() { return sp->meshLineWidth(); };
    //@}

    //! \name Grid
    //@{
    int grids();
    void setGrid(Qwt3D::SIDE s, bool b);
    void setGrid(int grids);

    void setLeftGrid(bool b);
    void setRightGrid(bool b);
    void setCeilGrid(bool b);
    void setFloorGrid(bool b);
    void setFrontGrid(bool b);
    void setBackGrid(bool b);
    //@}

    void setStyle(Qwt3D::COORDSTYLE coord, Qwt3D::FLOORSTYLE floor, Qwt3D::PLOTSTYLE plot,
                  Graph3D::PointStyle point);
    void setStyle(const QStringList &st);
    void customPlotStyle(int style);
    void resetNonEmptyStyle();

    void setRotation(double xVal, double yVal, double zVal);
    void setScale(double xVal, double yVal, double zVal);
    void setShift(double xVal, double yVal, double zVal);
    void updateScaling(double xVal, double yVal, double zVal);

    double xRotation() { return sp->xRotation(); };
    double yRotation() { return sp->yRotation(); };
    double zRotation() { return sp->zRotation(); };

    double xScale() { return sp->xScale(); };
    double yScale() { return sp->yScale(); };
    double zScale() { return sp->zScale(); };

    double xShift() { return sp->xShift(); };
    double yShift() { return sp->yShift(); };
    double zShift() { return sp->zShift(); };

    double zoom() { return (d_base_zoom > 0.0) ? (sp->zoom() / d_base_zoom) : sp->zoom(); };
    void setZoom(double val);
    //! Sets the zoom relative to the base zoom, as zoom() returns it and a ToriGraph project
    //! stores it. Unlike setZoom(), a large value (above 0.35 x a base zoom above 10) is not read
    //! as the absolute zoom of an old SciDAVis project.
    void setRelativeZoom(double val);
    void updateZoom(double val);

    Qwt3D::PLOTSTYLE plotStyle();
    Qwt3D::FLOORSTYLE floorStyle();
    Qwt3D::COORDSTYLE coordStyle();

    void print();
    void copyImage();
    void exportImage(const QString &fileName, int quality = 100, bool transparent = false,
                     int dpi = 0);

    void exportPDF(const QString &fileName);
    void exportVector(const QString &fileName, const QString &fileType = "pdf");
    //! Dispatch by file suffix (pdf/eps/ps/svg -> vector, emf -> EMF (Windows), else raster).
    void exportToFile(const QString &fileName);

    //! Checked export variants: never throw; return false and set *errOut on failure.
    bool exportImageChecked(const QString &fileName, int quality = 100, bool transparent = false,
                            QString *errOut = nullptr, int dpi = 0);
    //! Format inferred from the file suffix.
    bool exportVectorChecked(const QString &fileName, QString *errOut = nullptr);
    bool exportVectorChecked(const QString &fileName, const QString &fileType,
                             QString *errOut = nullptr);
    bool exportToFileChecked(const QString &fileName, QString *errOut = nullptr);
    //! Resolution a picture really gets when \a dpi is asked for (0 = the default of the graph):
    //! 72 to 600 dpi, and at most 3200 pixels on the longer side.
    double exportDpi(int dpi = 0) const;
    //! Tells the user that a picture cannot have \a dpi; empty if it can.
    QString exportDpiNotice(int dpi) const;
    //! The plot rendered offscreen at exportDpi(\a dpi), which the image carries.
    QImage renderExportImage(int dpi = 0);

    QString saveToString(const QString &geometry);
    QString saveAsTemplate(const QString &geometryInfo);

    void zoomChanged(double);
    void rotationChanged(double, double, double);
    void scaleChanged(double, double, double);
    void shiftChanged(double, double, double);

    //! \name Colors
    //@{
    void setDataColors(const QColor &cMax, const QColor &cMin);

    void updateColors(const QColor &meshColor, const QColor &axesColor, const QColor &numColor,
                      const QColor &labelColor, const QColor &bgColor, const QColor &gridColor);
    void changeTransparency(double t);
    void setTransparency(double t);
    double transparency() { return alpha; };

    QColor minDataColor();
    QColor maxDataColor();
    QColor meshColor() { return meshCol; };
    QColor axesColor() { return axesCol; };
    QColor labelColor() { return labelsCol; };
    QColor numColor() { return numCol; };
    QColor bgColor() { return bgCol; };
    QColor gridColor() { return gridCol; };

    QString colorMap() { return color_map; };
    void setDataColorMap(const QString &fileName);
    void setDataColorMapPreset(const QString &presetName, bool reverse = false);
    bool openColorMap(ColorVector &cv, QString fname);

    void setColors(const QStringList &colors);
    void setColors(const QColor &meshColor, const QColor &axesColor, const QColor &numColor,
                   const QColor &labelColor, const QColor &bgColor, const QColor &gridColor);
    //@}

    //! \name Title
    //@{
    void updateTitle(const QString &s, const QColor &color, const QFont &font);
    QFont titleFont() { return titleFnt; };
    void setTitleFont(const QFont &font);
    QString plotTitle() { return title; };
    QColor titleColor() { return titleCol; };
    void setTitle(const QStringList &lst);
    void setTitle(const QString &s, const QColor &color, const QFont &font);
    //@}

    //! \name Resolution
    //@{
    void setResolution(int r);
    int resolution() { return sp->resolution(); };
    //@}

    //! \name Legend
    //@{
    void showColorLegend(bool show);
    bool isLegendOn() { return legendOn; };
    //@}

    void setOptions(bool legend, int r, int dist);
    void setOptions(const QStringList &lst);
    void update();

    //! \name Bars
    //@{
    double barsRadius();
    void setBarsRadius(double rad);
    void updateBars(double rad);
    //@}

    //! \name Scatter Plots
    //@{
    double pointsSize() { return pointSize; };
    bool smoothPoints() { return smooth; };
    void updatePoints(double size, bool sm);

    bool smoothCrossHair() { return crossHairSmooth; };
    bool boxedCrossHair() { return crossHairBoxed; };
    double crossHairRadius() { return crossHairRad; };
    double crossHairLinewidth() { return crossHairLineWidth; };
    void updateCross(double rad, double linewidth, bool smooth, bool boxed);
    void setCrossOptions(double rad, double linewidth, bool smooth, bool boxed);
    void setCrossMesh();

    double coneRadius() { return conesRad; };
    int coneQuality() { return conesQuality; };
    void updateCones(double rad, int quality);
    void setConesOptions(double rad, int quality);
    void setConesMesh();

    PointStyle pointType() { return pointStyle; };
    void setPointOptions(double size, bool s);
    //@}

    Table *getTable() { return worksheet.data(); };
    void showWorksheet();
    void setPlotAssociation(const QString &s) { plotAssociation = s; };
    //! The worksheet columns of the plot; \a yCol is -1 for a ribbon, which has no Y data.
    //! False when the plot does not show worksheet columns.
    bool plottedColumns(int &xCol, int &yCol, int &zCol);
    void setSmoothMesh(bool smooth);

    //! Used for the animation: rotates the scene with 1/360 degrees
    void rotate();
    void animate(bool on = true);
    bool isAnimated() { return d_timer->isActive(); };

    void findBestLayout();
    //! Sets the base zoom (the zoom findBestLayout() gives the data that is now loaded) without
    //! changing what is drawn. zoom() and setZoom() are relative to it, so a reopened or cloned
    //! plot must recompute it before the saved relative zoom is applied.
    void updateBaseZoom();
    bool autoscale() { return d_autoscale; };
    //! Enables/Disables autoscaling using findBestLayout().
    void setAutoscale(bool on = true) { d_autoscale = on; };

signals:
    void showContextMenu();
    void showOptionsDialog();
    void modified();
    void custom3DActions(MyWidget *);

private:
    Qwt3D::Triple **allocateData(int columns, int rows);
    void deleteData(Qwt3D::Triple **data, int columns);
    //! Gives all valid rows of the table to the plot: as points in space or, with \a yCol < 0, as a
    //! ribbon of the values \a zCol from \a yl to \a yr. The plot cuts them at the box of the axes.
    void loadTableRows(Table *table, int xCol, int yCol, int zCol, double yl = 0.0,
                       double yr = 0.0);

    //! How the box looks, without the units of the axes: length of its sides, tick lengths, zoom
    struct BoxLayout
    {
        Qwt3D::Triple side;
        double major[3], minor[3];
        double zoom;
    };
    BoxLayout boxLayout() const;
    //! Gives the box of the present axis ranges this look
    void setBoxLayout(const BoxLayout &l);
    //! Shows the data in a box of these ranges (updateScales() without the look of the box)
    void loadInRanges(double xl, double xr, double yl, double yr, double zl, double zr);
    //! The Z range the plot has by itself: that of the data; bars on a linear axis need 0 as well
    void autoZRange(double &from, double &to) const;
    //! Gives the Z axis autoZRange() if it has the range \a from .. \a to and the user has not set it
    bool followAutoZRange(double from, double to);
    //! Changes pointStyle for the plot that is shown, with the Z range that belongs to it
    void setPointStyle(PointStyle style);
    //! Ends a reload of the changed data: ranges and tick lengths set by the user, best layout
    void finishDataUpdate(const QVector<double> &ticksBefore);
    //! Major and minor tick lengths of X, Y and Z in parts of the axis they point along
    QVector<double> relativeTickLengths() const;
    //! Render the plot offscreen at export DPI (never shown on screen).
    QImage renderExportImage(int *effDpiOut, int dpiOverride = 0);
    bool exportVectorImpl(const QString &fileName, const QString &fileType, QString *errOut);
    void scheduleLiveFallbackRefresh();
    void refreshLiveFallbackOverlay();

    //! Wait this many msecs before redraw 3D plot (used for animations)
    int animation_redraw_wait;
    //! File name of the color map used for the data (if any)
    QString color_map;

    QTimer *d_timer;
    QString title, plotAssociation;
    QStringList labels;
    QFont titleFnt;
    bool legendOn, smoothMesh, d_autoscale;
    QVector<int> scaleType;
    //! Ranges set by the user. The limits are kept here: loading data resets those of the axes.
    struct UserRange
    {
        bool set = false;
        double from = 0.0, to = 0.0;
    };
    UserRange d_userRange[3];
    QColor axesCol, labelsCol, titleCol, meshCol, bgCol, numCol, gridCol;
    //! Custom data colors.
    QColor fromColor, toColor;
    int labelsDist, legendMajorTicks;
    bool ignoreFonts;
    Qwt3D::StandardColor *col_;
    double barsRad, alpha, pointSize, crossHairRad, crossHairLineWidth, conesRad;
    //! Draw 3D points with smoothed angles.
    bool smooth;
    bool crossHairSmooth, crossHairBoxed;
    int conesQuality;
    PointStyle pointStyle;
    QPointer<Table> worksheet;
    QPointer<Matrix> d_matrix;
    Qwt3D::PLOTSTYLE style_;
    double d_base_zoom = 1.0;
    double d_applied_alpha = 1.0;
    bool d_right_dragging = false;
    bool d_right_drag_moved = false;
    bool d_suppress_next_context_menu = false;
    QPoint d_right_drag_start_pos;
    QPoint d_right_drag_last_pos;
    QLabel *d_fallback_overlay = nullptr;
    bool d_gl_data_synced = false;
    bool d_fallback_refresh_pending = false;
};

//! Class for user defined functions
class UserFunction : public Function
{
public:
    UserFunction(const QString &s, SurfacePlot &pw);
    ~UserFunction();
    double operator()(double x, double y);
    QString function() { return formula; };

private:
    QString formula;
};

#endif // Plot3D_H
