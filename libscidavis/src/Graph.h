/***************************************************************************
    File                 : Graph.h
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Graph widget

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
#ifndef GRAPH_H
#define GRAPH_H

#include <QList>
#include <QPointer>
#include <QPrinter>
#include <QVector>
#include <QEvent>
#include <QMap>
#include <QPixmap>
#include <functional>
#include <limits>

#include <qwt_plot.h>
#include <qwt_plot_marker.h>
#include <qwt_plot_curve.h>
#include <qwt_scale_map.h>

#include "Plot.h"
#include "Table.h"
#include "PlotToolInterface.h"
#include "core/column/Column.h"

class QwtPlotCurve;
class QwtPlotZoomer;
class QwtPieCurve;
class Table;
class Legend;
class ArrowMarker;
class ImageMarker;
class TitlePicker;
class ScalePicker;
class CanvasPicker;
class ApplicationWindow;
class Matrix;
class SelectionMoveResizer;
class RangeSelectorTool;
class DataCurve;
class PlotCurve;
class QwtErrorPlotCurve;
class MultiLayer;

//! Structure containing curve layout parameters
typedef struct CurveLayout_struct
{
    unsigned int lCol = 0; //!< line color
    double lWidth = 1.0; //!< line width
    int lStyle = 0; //!< line style
    int lCapStyle = 0; //!< line CapStyle
    int lJoinStyle = 0x40; //!< line JoinStyle
    QString lCustomDash;
    int filledArea = 0; //!< flag: toggles area filling under curve
    unsigned int aCol = 0; //!< curve area color
    int aStyle = 0; //!< area filling style
    unsigned int symCol = 0; //!< symbol outline color
    bool symbolFill = true; //!< flag: toggles symbol filling
    unsigned int fillCol = 0; //!< symbol fill color
    double penWidth = 1.0; //!< symbol outline width
    int sSize = 7; //!< symbol size
    int sType = 0; //!< symbol type (shape)
    int connectType = 1; //!< symbol connection type
} CurveLayout;

/**
 * \brief A 2D-plotting widget.
 *
 * Graphs are managed by a MultiLayer, where they are sometimes referred to as "graphs" and
 * sometimes as "layers". Other parts of the code also call them "plots", regardless of the fact
 * that there's also a class Plot. Within the user interface, they are quite consistently called
 * "layers".
 *
 * Each graph owns a Plot called #d_plot, which handles parts of the curve, axis and marker
 * management (similarly to QwtPlot), as well as the pickers #d_zoomer (a QwtPlotZoomer),
 * #titlePicker (a TitlePicker), #scalePicker (a ScalePicker) and #cp (a CanvasPicker), which handle
 * various parts of the user interaction.
 *
 * Graph contains support for various curve types (see #CurveType),
 * some of them relying on SciDAVis-specific QwtPlotCurve subclasses for parts of the functionality.
 *
 * %Note that some of Graph's methods are implemented in analysis.cpp.
 *
 * \section future_plans Future Plans
 * Merge with Plot and CanvasPicker.
 * Think about merging in TitlePicker and ScalePicker.
 * On the other hand, things like range selection, peak selection or (re)moving data points could be
 * split out into tool classes like QwtPlotZoomer or SelectionMoveResizer.
 *
 * What definitely should be split out are plot types like histograms and pie charts (TODO: which
 * others?). We need a generic framework for this in any case so that new plot types can be
 * implemented in plugins, and Graph could do with a little diet. Especially after merging in Plot
 * and CanvasPicker. [ Framework needs to support plug-ins; assigned to knut ]
 *
 * Add support for floating-point line widths of curves and axes (request 2300).
 * [ assigned to thzs ]
 */

class Graph : public QWidget
{
    Q_OBJECT
    Q_PROPERTY(bool isExporting READ isExporting)

public:
    Graph(QWidget *parent = 0, QString name = QString(), Qt::WindowFlags f = Qt::Widget);
    ~Graph();

    bool isExporting() const { return d_is_exporting; }

    enum Axis { Left, Right, Bottom, Top };
    enum class AxisType : int {
        Numeric = 0,
        Txt = 1,
        Day = 2,
        Month = 3,
        Time = 4,
        Date = 5,
        ColHeader = 6,
        DateTime = 22
    };
    //! Who chose the angle of the tick labels. The values are saved in projects.
    enum class LabelAngle : int {
        Unknown = 0, //!< read from a project that did not save it: kept, but not as a wish
        User = 1,    //!< by the user or for custom ticks: kept
        Level = 2,   //!< fitCategoryLabels(), starting at 0 degrees
        Tilted = 3   //!< fitCategoryLabels(), starting at -35 degrees
    };
    enum MarkerType { None = -1, Text = 0, Arrow = 1, Image = 2 };

    struct GraphSelection {
        enum Kind {
            None = 0,
            Page,
            Layer,
            Axis,
            AxisTitle,
            PlotTitle,
            Curve,
            ErrorBars,
            Spectrogram,
            LegendBox,
            TextAnnotation,
            ArrowAnnotation,
            ImageAnnotation,
            ReferenceLine
        };
        Kind kind = None;
        int primaryId = -1;
        int secondaryId = -1;
        bool operator==(const GraphSelection &o) const
        {
            return kind == o.kind && primaryId == o.primaryId && secondaryId == o.secondaryId;
        }
        bool operator!=(const GraphSelection &o) const { return !(*this == o); }
    };

    enum LegendAnchor {
        LegendTopRight = 0,
        LegendTopLeft = 1,
        LegendBottomRight = 2,
        LegendBottomLeft = 3,
        LegendTopCenter = 4,
        LegendBottomCenter = 5,
        LegendOutsideRight = 6,
        LegendAutoAvoidData = 7
    };

    enum SeriesStyleScheme {
        SchemeBW2to3Group = 0,
        SchemeBlueFilledRedHollow = 1,
        SchemeMutedCategorical = 2,
        SchemeCoolToWarmStep = 3,
        SchemeViridisSequential = 4,
        SchemeOriginClassic = 5
    };
    enum CurveType {
        Line,
        Scatter,
        LineSymbols,
        VerticalBars,
        Area,
        Pie,
        VerticalDropLines,
        Spline,
        HorizontalSteps,
        Histogram,
        HorizontalBars,
        VectXYXY,
        ErrorBars,
        Box,
        VectXYAM,
        VerticalSteps,
        ColorMap,
        GrayMap,
        ContourMap,
        Function
    };

    Plot *d_plot = nullptr;
    QwtPlotZoomer *d_zoomer[2];
    TitlePicker *titlePicker;
    ScalePicker *scalePicker;
    CanvasPicker *cp;

    static int mapToQwtAxis(int axis);

    //! Returns the name of the parent MultiLayer object.
    QString parentPlotName();

    //! Change the active tool, deleting the old one if it exists.
    void setActiveTool(PlotToolInterface *tool);
    //! Return the active tool, or NULL if none is active.
    PlotToolInterface *activeTool() const { return d_active_tool; }

    Grid *grid() { return d_plot->grid(); };

    void exportPainter(QPaintDevice &paintDevice, bool keepAspect = false, QRect rect = QRect());
    void exportPainter(QPainter &painter, bool keepAspect = false, QRect rect = QRect(),
                       QSize size = QSize());
public slots:
    //! Accessor method for #d_plot.
    Plot *plotWidget() const { return d_plot; };
    void copy(ApplicationWindow *parent, Graph *g);

    //! \name Pie Curves
    //@{
    //! Returns true if this Graph is a pie plot, false otherwise.
    bool isPiePlot() const { return (c_type.count() == 1 && c_type[0] == Pie); };
    void plotPie(Table *w, const QString &name, int startRow = 0, int endRow = -1);
    //! Used when restoring a pie plot from a project file
    void plotPie(Table *w, const QString &name, const QPen &pen, int brush, int size,
                 int firstColor, int startRow = 0, int endRow = -1, bool visible = true);
    void removePie();
    QString pieLegendText();
    //! Brings names, percentages and slice numbers in the legend of a pie up to its data; text
    //! the user wrote stays. Returns true if the legend changed.
    bool updatePieLegend(QwtPieCurve *pie);
    QString savePieCurveLayout();
    //@}

    //! xColName が空でなければ、各 Y 列の X をその列に固定する（空なら表の X 指定列から探す）。
    //! numbersInText は DataCurve::setNumbersInText()。
    bool insertCurvesList(Table *w, const QStringList &names, int style, int lWidth, int sSize,
                          int startRow = 0, int endRow = -1,
                          const QString &xColName = QString(), bool numbersInText = false);
    //! Those of the columns \a names (X and error columns excepted) that no curve
    //! shows: insertCurvesList() leaves out a column without a valid point.
    QStringList columnsWithoutCurve(Table *w, const QStringList &names) const;
    bool insertCurve(Table *w, const QString &name, int style, int startRow = 0, int endRow = -1);
    bool insertCurve(Table *w, int xcol, const QString &name, int style);
    //! A curve whose columns hold no valid point is not added (false), unless keepEmpty is set:
    //! reading a project keeps such a curve as an empty curve, as it was saved (the column was
    //! empty for a while), so that it shows again when the column gets data.
    //! numbersInText: see DataCurve::setNumbersInText(); only set for text columns.
    bool insertCurve(Table *w, const QString &xColName, const QString &yColName, int style,
                     int startRow = 0, int endRow = -1, bool keepEmpty = false,
                     bool numbersInText = false);
    void insertPlotItem(QwtPlotItem *i, int type);

    //! Shows/Hides a curve defined by its index.
    void showCurve(int index, bool visible = true);
    int visibleCurves();

    //! Removes a curve defined by its index.
    void removeCurve(int index);
    /**
     * \brief Removes a curve defined by its title string s.
     */
    void removeCurve(const QString &s);
    /**
     * \brief Removes all curves defined by the title/plot association string s.
     */
    void removeCurves(const QString &s);

public:
    //! Curves taken out of a layer (not deleted) by takeCurvesUsingColumns(), so that an undo
    //! command can put them back with restoreTakenCurves() and take them again with
    //! retakeCurves(). While they are out (\c out) the holder owns them and deletes them with
    //! discardTakenCurves().
    struct TakenCurve
    {
        QwtPlotItem *item = nullptr;
        //! Its curve key in the layer: the one it had when taken, which it gets back when put
        //! back. Keys are never given to another item, so key and address together identify it
        //! even after it was deleted and a new curve got the same address.
        int key = -1;
        //! For error bars, the key of the curve they hang on (-1 if none).
        int masterKey = -1;
        int type = 0;
        int index = -1; //!< its index when it was taken
        QString legendLine; //!< its legend line (with \c{index+1}), empty if none
        bool fitCurve = false;
        //! For a spectrogram, whether its colour bar was shown (taking it out hides the bar).
        bool colorBar = false;
    };
    struct TakenCurves
    {
        QList<TakenCurve> curves; //!< in the layer's order
        //! The curve keys of the layer just before the take, in order, to put each curve back
        //! after the item that preceded it.
        QList<int> order;
        //! The legend text just before and just after the take, and the number of curves left:
        //! if the layer still has that legend and that many curves when they come back, the
        //! legend gets its text from before the take back as it was (removing a legend line also
        //! drops its empty lines, which putting the line back cannot know about).
        QString legendBefore;
        QString legendAfter;
        int curvesAfter = -1;
        bool out = false;
    };
    //! Takes out the curves removeCurves() would remove for any of \a names, with the error
    //! bars of those curves, keeping them whole (style, error bar links, legend line).
    TakenCurves takeCurvesUsingColumns(const QStringList &names);
    //! Takes out the spectrograms (heat map, contour, image) of matrix \a m, as
    //! takeCurvesUsingColumns() does for the curves of columns.
    TakenCurves takeSpectrogramsOfMatrix(const Matrix *m);
    //! Puts the taken curves back, each after the item that preceded it (if still here) and
    //! with its legend line; the rest of the layer stays as it is now.
    void restoreTakenCurves(TakenCurves &tc);
    //! Takes the restored curves out again (those the user has removed since are skipped).
    void retakeCurves(TakenCurves &tc);
    static void discardTakenCurves(TakenCurves &tc);

    //! Identifies the layer within its window across the graph's Undo / Redo, which rebuilds
    //! every layer from a snapshot (MultiLayer::restoreSnapshotInPlace()): a rebuilt layer takes
    //! the id of the layer it stands for, and its curves the keys they had there, so that curves
    //! taken out (TakenCurves) find their layer, their neighbours and their error bars' curve
    //! again. A new layer gets a new id.
    int layerId() const { return d_layer_id; }
    void setLayerId(int id) { d_layer_id = id; }
    //! The type and data of curve \a index ("type|plot association", or its title), which tells
    //! the curves of a rebuilt layer apart when they are matched with the old ones.
    QString curveIdentity(int index);
    //! The last curve key this layer gave out.
    int lastCurveKey() const;
    //! Gives curve \a i the key \a keys[i] (-1 or a key given twice: a new key); new keys are
    //! above \a reserved and every key given out so far, so none is given out twice.
    void adoptCurveKeys(const QVector<int> &keys, int reserved);

public slots:

    void updateCurvesData(Table *w, const QString &yColName);

    int curves() const { return n_curves; };
    bool validCurvesDataSize() const;
    double selectedXStartValue();
    double selectedXEndValue();

    long curveKey(int curve) { return c_keys[curve]; }
    int curveIndex(long key) const { return c_keys.indexOf(key); }
    //! Map curve pointer to index.
    int curveIndex(QwtPlotCurve *c) const;
    //! Map a curve title or a curveName() to its index. A title that several curves have gives
    //! the first of them.
    int curveIndex(const QString &title) const;
    //! The title of the curve (its Y column), or "title [X column]" when an earlier curve has the
    //! same title: two curves of one Y column against different X columns are told apart by it in
    //! the curve lists. curveIndex() accepts both.
    QString curveName(int index) const;
    //! get curve by index
    QwtPlotCurve *curve(int index) const;
    //! get curve by name
    QwtPlotCurve *curve(const QString &title) const { return curve(curveIndex(title)); }

    //! Returns the names of all the curves suitable for data analysis, as a string list. The list excludes error bars and spectrograms.
    QStringList analysableCurvesList();
    //! The curves an operation on "all curves" takes when none are named: analysableCurvesList()
    //! without the fit curves and plotted functions, which are not measurements. A graph that
    //! has nothing else gives its functions, or everything.
    QStringList dataCurvesList();
    //! Returns the names of all the QwtPlotCurve items on the plot, as a string list
    QStringList curvesList();
    //! Returns the names of all plot items, including spectrograms, as a string list
    QStringList plotItemsList() const;
    //! "title [X column]", with a number for a later curve of the same two columns
    QString curveNameWithX(int index) const;
    //! get plotted item by index
    QwtPlotItem *plotItem(int index);
    //! get plot item by index
    int plotItemIndex(QwtPlotItem *it) const;

    void updateCurveNames(const QString &oldName, const QString &newName,
                          bool updateTableName = true);

    int curveType(int curveIndex);
    //! Test whether curve can be converted to type using setCurveType().
    static bool canConvertTo(QwtPlotCurve *curve, CurveType type);
    //! Change the type of the given curve.
    /**
     * The option to disable updating is provided so as not to break the project opening code
     * (ApplicationWindow::openGraph()).
     */
    void setCurveType(int curve, CurveType type, bool update = true);
    void setCurveFullRange(int curveIndex);
    void setCurveAxes(int curveIndex, int xAxis, int yAxis);
    //! The legend label of a curve: the user's own label (curveCustomLabel()) when set,
    //! otherwise the label built from the table column (columnCurveLabel()).
    QString resolvedAutoCurveLabel(int curveIndex) const;
    //! The label built from the curve's table column (long name / comment / short name),
    //! ignoring any user label.
    QString columnCurveLabel(int curveIndex) const;
    //! User label of a table curve (DataCurve); empty when none is set.
    QString curveCustomLabel(int curveIndex) const;
    //! Sets (or, with an empty string, clears) the user label of a table curve. The curve
    //! title, i.e. its Y column binding, is left alone. Returns false for curves that are not
    //! bound to a table.
    bool setCurveCustomLabel(int curveIndex, const QString &label);
    //! Index of the first table curve whose user label is  label (exact match first, then
    //! case-insensitive), or -1.
    int curveIndexByCustomLabel(const QString &label) const;

    //! \name Output: Copy/Export/Print
    //@{
    void print();
    void setScaleOnPrint(bool on) { d_scale_on_print = on; };
    void printCropmarks(bool on) { d_print_cropmarks = on; };

    void copyImage();
    //! Provided for convenience in scripts
    void exportToFile(const QString &fileName);
    void exportSVG(const QString &fname);
    void exportVector(const QString &fileName, int res = 0, bool color = true,
                      bool keepAspect = true, QPageSize pageSize = QPageSize(QPageSize::Custom),
                      QPageLayout::Orientation orientation = QPageLayout::Portrait);
    void exportImage(const QString &fileName, int quality = -1, bool transparent = false,
                     int dpi = 0);

    //! Checked export variants returning write status and optional error string (C2-#11).
    bool exportToFileChecked(const QString &fileName, QString *errOut = nullptr);
    bool exportSVGChecked(const QString &fname, QString *errOut = nullptr);
    bool exportVectorChecked(const QString &fileName, int res = 0, bool color = true,
                             bool keepAspect = true,
                             QPageSize pageSize = QPageSize(QPageSize::Custom),
                             QPageLayout::Orientation orientation = QPageLayout::Portrait,
                             QString *errOut = nullptr);
    bool exportImageChecked(const QString &fileName, int quality = -1, bool transparent = false,
                            int dpi = 0, QString *errOut = nullptr);
    //@}

    void replot() { d_plot->replot(); };
    void updatePlot();

    //! \name Error Bars
    //@{
    bool addErrorBars(const QString &xColName, const QString &yColName, Table *errTable,
                      const QString &errColName, int type = 1, int width = 1, int cap = 8,
                      const QColor &color = QColor(Qt::black), bool through = true,
                      bool minus = true, bool plus = true);

    //! The direction (type of addErrorBars()) of the errors in an X or Y error column of the
    //! curve: horizontal bars show the values of their Y column along the X axis.
    int errorBarsDirection(const QString &yColName, bool xErrorColumn);
    bool addErrorBars(const QString &yColName, Table *errTable, const QString &errColName,
                      int type = 1, int width = 1, int cap = 8,
                      const QColor &color = QColor(Qt::black), bool through = true,
                      bool minus = true, bool plus = true);

    void updateErrorBars(QwtErrorPlotCurve *er, bool xErr, int width, int cap, const QColor &c,
                         bool plus, bool minus, bool through);

    //! Returns a valid master curve for the error bars curve.
    DataCurve *masterCurve(QwtErrorPlotCurve *er);
    //! Returns a valid master curve for a plot association.
    DataCurve *masterCurve(const QString &xColName, const QString &yColName);
    //@}

    //! \name Event Handlers
    //@{
    void contextMenuEvent(QContextMenuEvent *);
    void closeEvent(QCloseEvent *e);
    bool focusNextPrevChild(bool next);
    bool eventFilter(QObject *watched, QEvent *e) override;
    //@}

    //! Set axis scale
    void setScale(int axis, double start, double end, double step = 0.0, int majorTicks = 5,
                  int minorTicks = 5, int type = 0, bool inverted = false);
    double axisStep(int axis) { return d_user_step[axis]; };
    //! How much automatic layout may still widen a linear axis to make room for the legend and
    //! result boxes, as a share of its range: up to `limit` times the range that the data ask
    //! for, however many boxes there are and however often the layout runs.
    double headroomLeft(int axis, double limit = 3.25) const;
    //! The major ticks follow from the range and the max-major count (no step set, no ticks of
    //! their own).
    bool hasAutomaticTicks(int axis) const;
    //! A date/time axis with automatic ticks whose labels hide the time: ticks of one day or
    //! longer belong on local midnight (see SafeLinearScaleEngine::setLocalDays()).
    bool ticksOnLocalDays(int axis) const;
    //! The step that re-divides the axis to its current major ticks when saving (the
    //! <ToriAxisTickStep> tag) or cloning: the user step if re-dividing the range with it and
    //! the max-major count gives them back, otherwise the spacing of those ticks when that
    //! does (ticks set directly with a scale division by a style preset or the legend
    //! headroom). The user step itself is not changed.
    double effectiveMajorStep(int axis) const;

    //! \name Curves Layout
    //@{
    CurveLayout initCurveLayout(int style, int curves = 0);
    static CurveLayout initCurveLayout();
    //! Set layout parameters of the curve given by index.
    void updateCurveLayout(int index, const CurveLayout *cL);
    //! Tries to guess not already used curve color and symbol style
    void guessUniqueCurveLayout(int &colorIndex, int &symbolIndex);
    //@}

    //! \name Zoom
    //@{
    void zoomed(const QwtDoubleRect &);
    void zoom(bool on);
    void zoomOut();
    bool zoomOn();
    //@}

    void setAutoScale();
    void updateScale();

    //! \name Saving to File
    //@{
    QString saveToString(bool saveAsTemplate = false);
    QString saveScale();
    QString saveScaleTitles();
    QString saveFonts();
    QString saveMarkers();
    QString saveCurveLayout(int index);
    QString saveAxesTitleColors();
    QString saveAxesColors();
    QString saveEnabledAxes();
    QString saveCanvas();
    QString saveTitle();
    QString saveAxesTitleAlignement();
    QString saveEnabledTickLabels();
    QString saveTicksType();
    QString saveCurves();
    QString saveLabelsFormat();
    QString saveLabelsRotation();
    QString saveAxesLabelsType();
    QString saveAxesBaseline();
    QString saveAxesFormulas();
    //@}

    //! \name Text Markers
    //@{
    void drawText(bool on);
    bool drawTextActive() { return drawTextOn; };
    long insertTextMarker(Legend *mrk);

    //! Used when opening a project file
    long insertTextMarker(const QStringList &list, int fileVersion);
    void updateTextMarker(const QString &text, int angle, int bkg, const QFont &fnt,
                          const QColor &textColor, const QColor &backgroundColor);

    QFont defaultTextMarkerFont() { return defaultMarkerFont; };
    QColor textMarkerDefaultColor() { return defaultTextMarkerColor; };
    QColor textMarkerDefaultBackground() { return defaultTextMarkerBackground; };
    int textMarkerDefaultFrame() { return defaultMarkerFrame; };
    void setTextMarkerDefaults(int f, const QFont &font, const QColor &textCol,
                               const QColor &backgroundCol);

    void setCopiedMarkerType(Graph::MarkerType type) { selectedMarkerType = type; };
    void setCopiedMarkerEnds(const QPoint &start, const QPoint &end);
    void setCopiedTextOptions(int bkg, const QString &text, const QFont &font, const QColor &color,
                              const QColor &bkgColor);
    void setCopiedArrowOptions(int width, Qt::PenStyle style, const QColor &color, bool start,
                               bool end, int headLength, int headAngle, bool filledHead);
    //! Name of the image copied from another graph. An embedded image (no file name) keeps
    //! the pixmap copied by copyMarker(); a different name drops it so pasteMarker() reloads
    //! the file.
    void setCopiedImageName(const QString &fn)
    {
        if (fn != auxMrkFileName)
            auxMrkPixmap = QPixmap();
        auxMrkFileName = fn;
    };
    //! Pixmap of an embedded image copied from another graph (pasteMarker() draws it).
    void setCopiedImage(const QString &fn, const QPixmap &pix)
    {
        auxMrkFileName = fn;
        auxMrkPixmap = pix;
    };
    QRect copiedMarkerRect() { return QRect(auxMrkStart, auxMrkEnd); };
    QVector<int> textMarkerKeys() { return d_texts; };
    Legend *textMarker(long id);

    void addTimeStamp();

    void removeLegend();
    void removeLegendItem(int index);
    //! Removes the legend line of item \a index (the line with \c{index+1}), if there is one,
    //! and moves the item numbers after it down by one. The layer's items are not touched: for
    //! an item that is (being) removed, or one a rebuilt layer could not read.
    void removeLegendCurveNumber(int index);
    void addLegendItem(const QString &colName);
    void insertLegend(const QStringList &lst, int fileVersion);
    Legend *legend();
    Legend *newLegend();
    Legend *newLegend(const QString &text);
    void reconstructLegend();
    bool hasLegend() { return legendMarkerID >= 0; };
    void setLegendFramePinned(bool pinned);
    bool isLegendFramePinned() const { return d_legend_frame_pinned; }
    QPointF legendRelativePos() const { return d_legend_rel_pos; }
    bool hasValidLegendRelativePos() const { return d_legend_rel_pos_valid; }
    void setLegendRelativePos(const QPointF &relPos);
    void captureLegendRelativePos();
    void syncLegendRelativePosBeforeScaleChange();
    bool repositionPinnedLegend();
    void syncPinnedLegendOnReplot();

    //! Creates a new legend text using the curves titles
    QString legendText();
    //@}

    //! \name Line Markers
    //@{
    ArrowMarker *arrow(long id);
    void addArrow(ArrowMarker *mrk);

    //! Used when opening a project file
    void addArrow(QStringList list, int fileVersion);
    QVector<int> lineMarkerKeys() { return d_lines; };

    //!Draws a line/arrow depending on the value of "arrow"
    void drawLine(bool on, bool arrow = false);
    bool drawArrow() { return drawArrowOn; };
    bool drawLineActive() { return drawLineOn; };

    Qt::PenStyle arrowLineDefaultStyle() { return defaultArrowLineStyle; };
    bool arrowHeadDefaultFill() { return defaultArrowHeadFill; };
    int arrowDefaultWidth() { return defaultArrowLineWidth; };
    int arrowHeadDefaultLength() { return defaultArrowHeadLength; };
    int arrowHeadDefaultAngle() { return defaultArrowHeadAngle; };
    QColor arrowDefaultColor() { return defaultArrowColor; };

    void setArrowDefaults(int lineWidth, const QColor &c, Qt::PenStyle style, int headLength,
                          int headAngle, bool fillHead);
    bool arrowMarkerSelected();
    //@}

    //! \name Image Markers
    //@{
    ImageMarker *imageMarker(long id);
    QVector<int> imageMarkerKeys() { return d_images; };
    ImageMarker *addImage(ImageMarker *mrk);
    ImageMarker *addImage(const QString &fileName);
    ImageMarker *addImage(const QImage &image, const QString &label = QString());

    void insertImageMarker(const QStringList &lst, int fileVersion);
    bool imageMarkerSelected();
    void updateImageMarker(int x, int y, int width, int height);
    //@}

    //! \name Common to all Markers
    //@{
    bool removeMarkerByKey(long key);
    void removeMarker();
    void removeSelectedMarkers();
    void cutMarker();
    void copyMarker();
    void pasteMarker();
    //! Keep the markers on screen each time the scales are modified by adding/removing curves
    void updateMarkersBoundingRect();

public:
    struct MarkerCopySpec
    {
        MarkerType type = None;
        QPoint start;
        QPoint end;
        //! Page zoom of the source: start and end are pixels of the zoomed page.
        double zoom = 1.0;
        QString text;
        QFont font;
        QColor color;
        QColor bkgColor;
        int bkgFrame = 0;
        int angle = 0;
        int numColumns = 1;
        QPen pen; //!< line of an arrow
        bool startArrow = false;
        bool endArrow = true;
        int headLength = 4;
        int headAngle = 45;
        bool filledHead = true;
        QString fileName;
        //! Pixmap of an image marker. Clipboard images are embedded (no file name), so
        //! pasting must rebuild the marker from these pixels, not from fileName.
        QPixmap pixmap;
    };
    QVector<MarkerCopySpec> captureSelectedMarkers() const;
    QList<long> pasteCopiedMarkers(const QVector<MarkerCopySpec> &specs,
                                   const QPoint &offset = QPoint(15, 15));
    //! The axis scales as the markers see them, taken before a scale change.
    struct MarkerAxisState {
        //! False while the scale division is invalid (Qwt's setAxisScale() until the replot).
        bool valid[QwtPlot::axisCnt] = { false, false, false, false };
        //! Canvas map (range, transformation incl. axis breaks / formula, pixel interval).
        QwtScaleMap map[QwtPlot::axisCnt];
    };
    MarkerAxisState markerAxisState() const;
    /*! Same as updateMarkersBoundingRect(), but against the scales in \a before (taken with
     * markerAxisState() before the change):
     * - a marker whose axes map every value as before keeps its axis coordinates, so refreshes
     *   such as updatePlot() before a copy or export cannot move it;
     * - otherwise text markers and pictures keep their place on the canvas, computed with the
     *   previous scales on the current canvas (not with the pixel cache of their placement,
     *   which is out of date after a view zoom or a window resize); arrows follow the data.
     * Afterwards every marker's pixel cache matches where it is drawn. */
    void updateMarkersBoundingRect(const MarkerAxisState &before);
    //! updateScale() against scales taken before the change (see above).
    void updateScale(const MarkerAxisState &before);
    //! Bring the pixel caches of all markers up to date with the current canvas (no data change).
    void refreshMarkerPixelCaches();

public slots:

    long selectedMarkerKey();
    QList<long> selectedMarkerKeys() const;
    /*!\brief Set the selected marker.
     * \param mrk key of the marker to be selected.
     * \param add whether the marker is to be added to an existing selection.
     * If <i>add</i> is false (the default) or there is no existing selection, a new
     * SelectionMoveResizer is created and stored in #d_markers_selector.
     */
    void setSelectedMarker(long mrk, bool add = false);
    QwtPlotMarker *selectedMarkerPtr();
    bool markerSelected();
    //! Reset any selection states on markers.
    void deselectMarker();
    MarkerType copiedMarkerType() { return selectedMarkerType; };
    //@}

    //! \name Axes
    //@{
    QList<AxisType> axesType();

    QStringList scalesTitles();
    void setXAxisTitle(const QString &text);
    void setYAxisTitle(const QString &text);
    void setRightAxisTitle(const QString &text);
    void setTopAxisTitle(const QString &text);
    void setAxisTitle(int axis, const QString &text);
    QString axisTitle(int axis) const;
    void refreshAutoAxisTitlesFromColumns();
    void setAxisTitleAuto(int axis, bool autoSync);
    bool isAxisTitleAuto(int axis) const;
    //! Title the axis would get from its data columns ("列名から自動"), empty if none.
    QString columnAxisTitle(int axis) const { return resolvedAutoAxisTitle(axis, d_axis_unit_format); }
    //! Whether the axis shows columnAxisTitle(), also where the title is not automatic.
    bool axisTitleNamesColumn(int axis) const;
    //! Empties an automatic title that names none of the columns the axis shows now: it was made for
    //! the columns of another table. refreshAutoAxisTitlesFromColumns() then writes the new one.
    void dropForeignAxisTitle(int axis);
    void setAxisUnitFormat(Column::UnitFormat fmt);
    Column::UnitFormat axisUnitFormat() const { return d_axis_unit_format; }
    //! Whether the automatic titles also write a unit that is part of the column name as "Name / Unit"
    //! ("Strain (%)" -> "Strain / %") in the ISIJSlash format. A style preset with that format sets it.
    void setSlashUnitsInNames(bool on) { d_slash_units_in_names = on; }
    bool slashUnitsInNames() const { return d_slash_units_in_names; }
    //! "Name (Unit)" as "Name / Unit" if the parentheses hold a unit; other text comes back unchanged.
    static QString slashUnitInTitle(const QString &title);
    //! A typed title "Name (Unit)", "Name / Unit" or "Name [Unit]" written in the unit format
    //! fmt; any other text comes back unchanged. Shared by the inspector and the axis dialog.
    static QString rewriteTitleUnitFormat(const QString &title, Column::UnitFormat fmt);
    //! The shorthand "m^2", "T_m", "x^{-1}" turned into <sup>/<sub> markup, as axis titles do.
    //! Used where a typed text is confirmed (legend, graph title, text annotation).
    static QString convertTypedScriptShorthand(const QString &text);

    QFont axisTitleFont(int axis);
    void setXAxisTitleFont(const QFont &fnt);
    void setYAxisTitleFont(const QFont &fnt);
    void setRightAxisTitleFont(const QFont &fnt);
    void setTopAxisTitleFont(const QFont &fnt);
    void setAxisTitleFont(int axis, const QFont &fnt);

    void setAxisFont(int axis, const QFont &fnt);
    QFont axisFont(int axis);
    QFont axisNumbersFont(int axis) const;
    QFont legendFont() const;
    //! \param userChoice the user picked the curve: keep its colour also when the axis follows
    //! the colour of its first curve and this is another one.
    void syncAxisColorToCurve(int qwtAxis, int curveIndex, bool userChoice = false);
    void initFonts(const QFont &scaleTitleFnt, const QFont &numbersFnt);

    QColor axisTitleColor(int axis);
    void setXAxisTitleColor(const QColor &c);
    void setYAxisTitleColor(const QColor &c);
    void setRightAxisTitleColor(const QColor &c);
    void setTopAxisTitleColor(const QColor &c);
    void setAxesTitleColor(QStringList l);

    int axisTitleAlignment(int axis);
    void setXAxisTitleAlignment(int align);
    void setYAxisTitleAlignment(int align);
    void setTopAxisTitleAlignment(int align);
    void setRightAxisTitleAlignment(int align);
    void setAxesTitlesAlignment(const QStringList &align);

    QColor axisColor(int axis);
    QStringList axesColors();
    void setAxesColors(const QStringList &colors);

    QColor axisNumbersColor(int axis);
    QStringList axesNumColors();
    void setAxesNumColors(const QStringList &colors);

    void showAxis(int axis, AxisType type, const QString &formatInfo, Table *table, bool axisOn,
                  int majTicksType, int minTicksType, bool labelsOn, const QColor &c, int format,
                  int prec, int rotation, int baselineDist, const QString &formula,
                  const QColor &labelsColor);

    void enableAxis(int axis, bool on = true);
    QVector<bool> enabledAxes();
    void enableAxes(QVector<bool> axesOn);
    void enableAxes(const QStringList &list);

    int labelsRotation(int axis);
    void setAxisLabelRotation(int axis, int rotation);
    LabelAngle labelAngle(int axis) const { return d_label_angle[axis]; }
    void setLabelAngle(int axis, LabelAngle angle) { d_label_angle[axis] = angle; }
    //! Whether each tick label of \a axis is wanted: a category name, or a number at a step the
    //! user has set. The layout check reports those that are left out for lack of room.
    bool wantsEveryTickLabel(int axis) const;
    //! Tilts the tick labels of \a axis by 35 degrees; fitCategoryLabels() may turn category
    //! names further. For the program: an angle the user gives goes to setAxisLabelRotation().
    void tiltCategoryLabels(int axis);
    //! Turns the category names of the x axes to the first of 0, -35 and -90 degrees at which
    //! they do not overlap, unless their angle was set. Returns true if an angle changed.
    bool fitCategoryLabels();

    QStringList enabledTickLabels();
    void setEnabledTickLabels(const QStringList &list);
    void setTickLabelsOnAxis(int axis, bool on);
    //! Keeps the legend inside the frame, or in the room beside it, after an entry was renamed.
    void fitLegendAfterRename();
    //! Keep the title of the colour bar on \a axis in step with a title typed on the axis.
    void storeColorBarTitle(int axis, const QString &title);
    bool hasTickLabelsOnAxis(int axis) const;

    void setAxesLinewidth(int width);
    //! used when opening a project file
    void loadAxesLinewidth(int width);
    //! 目盛線の太さ (px)。独自の値が無ければ枠線 (軸線) の太さを返す。
    int ticksLinewidth() const;
    //! 独自の目盛線の太さを持つか (false なら枠線の太さに従う)。
    bool hasOwnTicksLinewidth() const;
    //! width <= 0 で「枠線と同じ」に戻す。replot と modifiedGraph まで行う。
    void setTicksLinewidth(int width);
    //! used when opening a project file
    void loadTicksLinewidth(int width);

    void drawAxesBackbones(bool yes);
    bool axesBackbones() { return drawAxesBackbone; };
    //! used when opening a project file
    void loadAxesOptions(const QString &s);

    QList<int> axesBaseline();
    void setAxesBaseline(const QList<int> &lst);
    void setAxesBaseline(QStringList &lst);

    void setMajorTicksType(const QList<int> &lst);
    void setMajorTicksType(const QStringList &lst);

    void setMinorTicksType(const QList<int> &lst);
    void setMinorTicksType(const QStringList &lst);

    int minorTickLength();
    int majorTickLength();
    void setAxisTicksLength(int axis, int majTicksType, int minTicksType, int minLength,
                            int majLength);
    void setTicksLength(int minLength, int majLength);
    void changeTicksLength(int minLength, int majLength);

    void setLabelsNumericFormat(const QStringList &l);
    void setLabelsNumericFormat(int axis, const QStringList &l);
    //! The digits (Plot::axisLabelPrecision()) with which \a format shows the present major ticks
    //! of \a axis exactly enough: for a new format without a precision of its own.
    int precisionForTicks(int axis, int format) const;
    //! The least number of digits of the tick labels of \a axis when the program chooses them to
    //! suit the ticks (see ScaleDraw::setAutoDigits()); -1 when they are the user's.
    int autoLabelDigits(int axis) const;
    void setAutoLabelDigits(int axis, int least);
    void setLabelsNumericFormat(int axis, int format, int prec = 6,
                                const QString &formula = QString());
    void setLabelsDateTimeFormat(int axis, AxisType type, const QString &formatInfo);
    void setLabelsDayFormat(int axis, int format);
    void setLabelsMonthFormat(int axis, int format);

    QString axisFormatInfo(int axis);
    QStringList axesLabelsFormatInfo() { return axesFormatInfo; };

    void setLabelsTextFormat(int axis, const Column *column, int startRow, int endRow);
    void setLabelsTextFormat(int axis, Table *table, const QString &columnName);
    void setLabelsColHeaderFormat(int axis, Table *table);

    QStringList getAxesFormulas() { return axesFormulas; };
    void setAxesFormulas(const QStringList &l) { axesFormulas = l; };
    void setAxisFormula(int pos, const QString &f) { axesFormulas[pos] = f; };
    //@}

    //! \name Canvas Frame
    //@{
    void drawCanvasFrame(bool frameOn, int width);
    void drawCanvasFrame(const QStringList &frame);
    void drawCanvasFrame(bool frameOn, int width, const QColor &color);
    QColor canvasFrameColor();
    int canvasFrameWidth();
    bool framed();
    //@}

    //! \name Plot Title
    //@{
    void setTitle(const QString &t);
    void setTitleFont(const QFont &fnt);
    //! For graphs the program makes with its own titles: reduces the title fonts until the graph
    //! title takes two lines and the axis titles fit the layer beside the other titles.
    void fitTitlesToPlot();
    //! For a new graph: reduces the tick label fonts while wide labels (1.6e+07) leave the canvas
    //! too small a part of the layer. Returns true if a font changed.
    bool fitTickLabelsToPlot();
    void setTitleColor(const QColor &c);
    void setTitleAlignment(int align);

    bool titleSelected();
    void selectTitle();

    void removeTitle();
    void initTitle(bool on, const QFont &fnt);
    //@}

    //! \name Modifing insertCurve Data
    //@{
    int selectedCurveID();
    int selectedCurveIndex() { return curveIndex(selectedCurveID()); }
    QString selectedCurveTitle();
    //@}

    /*! Ends the tool, zoom, range selection or drawing mode of this layer; false when none was on.
     *  keepGadget leaves a gadget (ROI, cursors, image profile) on the layer.
     */
    bool disableTools(bool keepGadget = false);

    /*! Enables the data range selector tool.
     *
     * This one is a bit special, because other tools can depend upon an existing selection.
     * Therefore, range selection (like zooming) has to be provided in addition to the generic
     * tool interface.
     */
    bool enableRangeSelectors(const QObject *status_target = NULL, const char *status_slot = "");

    //! Check wether range selectors are currently enabled.
    bool rangeSelectorsEnabled() const { return !d_range_selector.isNull(); }

    //! \name Border and Margin
    //@{
    void setMargin(int d);
    void setFrame(int width = 1, const QColor &color = QColor(Qt::black));
    void setBackgroundColor(const QColor &color);
    void setCanvasBackground(const QColor &color);
    //@}

    void addFitCurve(QwtPlotCurve *c);
    //! A fit or another curve the program calculated from the data of this graph. \a resultSheets:
    //! curves of the sheets that hold the result of an analysis count too.
    bool isAnalysisCurve(int index, bool resultSheets) const;
    void deleteFitCurves();
    QList<QwtPlotCurve *> fitCurvesList() { return d_fit_curves; };
    /*! Set start and end to to the curve's minimum and maximum.
     *
     * \return the number of total points
     */
    int range(const int index, double& start, double& end) const;



    //!  Used for VerticalBars, HorizontalBars and Histograms
    //! \a gapOfGroup: a gap that lets bars side by side overlap is the gap of the whole group (as
    //! project files have it); otherwise it stops at the value where the bars would touch.
    void setBarsGap(int curve, int gapPercent, int offset, bool gapOfGroup = false);

    //! \name Image Analysis Tools
    //@{
    void showIntensityTable();
    //@}

    //! \name User-defined Functions
    //@{
    bool modifyFunctionCurve(ApplicationWindow *parent, int curve, int type,
                             const QStringList &formulas, const QString &var, QList<double> &ranges,
                             int points);
    bool addFunctionCurve(ApplicationWindow *parent, int type, const QStringList &formulas,
                          const QString &var, QList<double> &ranges, int points,
                          const QString &title = {});
    //! Used when reading from a project file.
    bool insertFunctionCurve(ApplicationWindow *parent, const QStringList &func_spec, int points,
                             int fileVersion);
    //! Returns an unique function name
    QString generateFunctionName(const QString &name = tr("F"));
    //@}

    //! Provided for convenience in scripts.
    void createTable(const QString &curveName);
    void createTable(const QwtPlotCurve *curve);
    void activateGraph();

    //! \name Vector Curves
    //@{
    void plotVectorCurve(Table *w, const QStringList &colList, int style, int startRow = 0,
                         int endRow = -1);
    void updateVectorsLayout(int curve, const QColor &color, int width, int arrowLength,
                             int arrowAngle, bool filled, int position,
                             const QString &xEndColName = QString(),
                             const QString &yEndColName = QString());
    //@}

    //! \name Box Plots
    //@{
    void openBoxDiagram(Table *w, const QStringList &l, int fileVersion);
    void plotBoxDiagram(Table *w, const QStringList &names, int startRow = 0, int endRow = -1);
    //@}

    bool plotHistogram(Table *w, QStringList names, int startRow = 0, int endRow = -1);

    void setCurveSymbol(int index, const QwtSymbol &s);
    void setCurvePen(int index, const QPen &p);
    void setCurveBrush(int index, const QBrush &b);
    void setCurveStyle(int index, int s);

    //! \name Resizing
    //@{
    bool ignoresResizeEvents() { return ignoreResize; };
    void setIgnoreResizeEvents(bool ok) { ignoreResize = ok; };
    void resizeEvent(QResizeEvent *e);
    void hideEvent(QHideEvent *e);
    void scaleFonts(double factor);
    //@}

    void notifyChanges();

    void updateSecondaryAxis(int axis);
    void enableAutoscaling(bool yes) { m_autoscale = yes; };
    bool autoscalingEnabled() const { return m_autoscale; }

    bool autoscaleFonts() { return autoScaleFonts; };
    void setAutoscaleFonts(bool yes) { autoScaleFonts = yes; };

    static int obsoleteSymbolStyle(int type);
    static QString penStyleName(Qt::PenStyle style);
    static Qt::PenStyle getPenStyle(const QString &s);
    static Qt::PenStyle getPenStyle(int style);
    static Qt::BrushStyle getBrushStyle(int style);
    static void showPlotErrorMessage(QWidget *parent, const QStringList &emptyColumns);
    static QPrinter::PageSize minPageSize(const QPrinter &printer, const QRect &r);

    void showTitleContextMenu();
    void copyTitle();
    void cutTitle();

    void removeAxisTitle();
    void cutAxisTitle();
    bool copyAxisTitle(); //!< false when it is not on the clipboard
    void showAxisTitleMenu(int axis);
    void showAxisContextMenu(int axis);
    void hideSelectedAxis();
    void showGrids();

    //! Convenience function enabling the grid for QwtScaleDraw::Left and Bottom Scales
    void showGrid();
    //! Convenience function enabling the grid for a user defined axis
    void showGrid(int axis);

    void showAxisDialog();
    void showScaleDialog();

    //! Add a spectrogram to the graph
    void plotSpectrogram(Matrix *m, CurveType type);
    //! Restores a spectrogram. Used when opening a project file.
    void restoreSpectrogram(ApplicationWindow *app, const QStringList &lst);

    bool antialiasing() { return d_antialiasing; };
    //! Enables/Disables antialiasing of plot items.
    void setAntialiasing(bool on = true, bool update = true);
    //! データ点を軸より手前に表示: 枠線・軸線・内向き目盛りに重なるシンボルを、欠けずに
    //! それらの上に描く (Plot::setDataInFront)。新規レイヤーは既定でオン、保存値のない古い
    //! プロジェクトはオフ (従来の描き方) で開く。保存キーは <ToriDataInFront val="0|1"/>。
    void setDataInFront(bool on, bool update = true);
    bool dataInFront() const;

    void deselect();
    void print(QPainter *, const QRect &rect,
               const QwtPlotPrintFilter &pfilter = QwtPlotPrintFilter());

    // OriginPro Color Palette System & Interactive Palette Editor
    static QStringList builtInPaletteNames();
    static QStringList customPaletteNames();
    static QStringList allPaletteNames();
    static QList<QColor> paletteColors(const QString &paletteName);
    //! Canonical palette definitions (single source of truth; E5).
    static const QList<QColor> &okabeItoColors();
    static const QList<QColor> &tab10Colors();
    static const QList<QColor> &originClassicColors();
    //! ToriGraph's own default for new curves: black first, then Okabe-Ito hues (no yellow).
    static const QList<QColor> &toriGraphStandardColors();
    //! Canonical palette names. The tab10 list used to be called "ISIJ / Origin Default";
    //! that name is still accepted as an alias by paletteColors().
    static QString tab10PaletteName() { return QStringLiteral("Matplotlib (tab10)"); }
    static QString originClassicPaletteName() { return QStringLiteral("Origin Classic"); }
    static QString okabeItoPaletteName() { return QStringLiteral("Okabe-Ito (Colorblind Safe)"); }
    static QString toriGraphStandardPaletteName() { return QStringLiteral("ToriGraph Standard"); }
    //! Palette for new curves when the user has not chosen one (ToriGraph Standard).
    static QString builtInDefaultCurvePaletteName() { return toriGraphStandardPaletteName(); }
    //! Maps legacy/alias palette names (e.g. "ISIJ / Origin Default", "Okabe-Ito",
    //! "Cool-Warm") to the canonical registered name. Unknown names are returned trimmed.
    static QString canonicalPaletteName(const QString &name);
    //! Palette used for new curves (setting "/Curves/DefaultPalette"; when the setting is
    //! absent, builtInDefaultCurvePaletteName()). An empty name removes the setting.
    static QString defaultCurvePaletteName();
    static void setDefaultCurvePaletteName(const QString &name);
    //! Forgets the cached default so the next defaultCurvePaletteName() re-reads the setting
    //! (as at start-up).
    static void reloadDefaultCurvePaletteName();
    //! Registers the Japanese names of the built-in palettes (idempotent).
    static void registerPaletteTranslations();
    //! Origin-style symbol increment (SymbolBox indices): square, circle, up/down triangle, ...
    static int defaultCurveSymbolIndex(int seriesIndex);
    //! True for built-in palette names and their aliases (case-insensitive).
    static bool isBuiltInPaletteName(const QString &name);
    //! Saves a user palette. Names of built-in palettes (and aliases) are refused, since the
    //! built-in palette would always win; \a error then gets a message for the user.
    static bool saveCustomPalette(const QString &name, const QList<QColor> &colors,
                                  QString *error = nullptr);
    static void removeCustomPalette(const QString &name);
    static QList<QColor> interpolatePalette(const QList<QColor> &anchors, int count);
    void applyColorPalette(const QList<QColor> &colors, bool gradientMode = false,
                           bool applyToSymbols = true);
    void applyColorPaletteByName(const QString &paletteName, bool gradientMode = false);
    static bool showColorPaletteEditor(QWidget *parent, Graph *targetGraph = nullptr);

    // OriginPro Plot Types Support
    void applyYOffsetStack(double offsetStep = 0.0, bool autoOffset = true);
    void setupTernaryPlot(const QString &labelA = "A", const QString &labelB = "B",
                          const QString &labelC = "C");
    static QPointF ternaryToCartesian(double a, double b, double c);
    bool isTernaryPlot() const { return d_is_ternary; }

public:
    enum FramePreset {
        FrameBoxInwardTicks = 0,
        FrameBoxPlainOpposite = 1,
        FrameOpenL = 2,
        FrameZeroCrossed = 3
    };

    struct UserFramePresetAxis {
        bool showAxis = true;
        bool showBackbone = true;
        bool showLabels = true;
        int majTicksType = 3; // ScaleDraw::In
        int minTicksType = 3; // ScaleDraw::In
    };

    struct UserFramePreset {
        QString id;
        QString name;
        bool canvasFrameOn = false;
        QColor canvasFrameColor = Qt::black;
        int canvasFrameWidth = 0;
        bool drawBackbones = true;
        int axesLineWidth = 1;
        int majorTicksLength = 4;
        int minorTicksLength = 2;
        int ticksLineWidth = 0; // 0 = Same as frame line
        UserFramePresetAxis axes[4]; // Indexed by QwtPlot::Axis (0=yLeft, 1=yRight, 2=xBottom, 3=xTop)
        bool zeroLineX = false;
        bool zeroLineY = false;
    };

    struct ReferenceLineSpec {
        int orientation = 0; // 0 = Horizontal (Y), 1 = Vertical (X)
        double value = 0.0;
        QString statMode;
        QColor color = QColor(30, 102, 184);
        Qt::PenStyle style = Qt::DashLine;
        double width = 1.5;
        QString label;
        bool fillToAxis = false;
        QColor fillColor = QColor(30, 102, 184, 32);
        bool visible = true;
    };

    void applyFramePreset(FramePreset preset);
    static QString userFramePresetsFilePath();
    static QVector<UserFramePreset> listUserFramePresets();
    static bool findUserFramePreset(const QString &idOrName, UserFramePreset *out);
    static bool saveUserFramePreset(const UserFramePreset &preset, QString *errOut = nullptr);
    static bool deleteUserFramePreset(const QString &id, QString *errOut = nullptr);
    static UserFramePreset captureFramePresetFromGraph(Graph *g, const QString &name);
    void applyUserFramePreset(const UserFramePreset &preset);
    void setAxisBackboneVisible(int axis, bool visible);
    bool isAxisBackboneVisible(int axis) const;
    bool hasColorScaleOnAxis(int axis) const;
    //! Showing a colour bar shows its axis and its labels and sets them in Arial. Puts back what
    //! the user had chosen for the axis after a project or a copy has built the colour bar.
    void restoreColorBarAxis(int axis, bool axisOn, bool labelsOn, int majorTicks, int minorTicks,
                             const QFont &numbersFont, const QFont &titleFont);
    //! The same for a range or step set by hand.
    void restoreColorBarScale(int axis, const QwtScaleDiv &div, double step, bool log10,
                              bool inverted);
    //! A curve, shown or hidden, is drawn against \a axis.
    bool hasCurveOnAxis(int axis) const;
    //! The axis under a colour bar has the Z scale, so it cannot also be the axis of a curve.
    //! Both return true, with a note in the status bar, when the request has to be refused.
    bool refuseCurveOnColorBarAxis(int axis);
    bool refuseColorBarOnCurveAxis(int axis);
    //! Switch off again the axes whose colour bar was hidden (false in \a axesOn) but which
    //! restoring the colour scale has switched on.
    void hideColorBarAxes(const QVector<bool> &axesOn);
    void addReferenceLine(const ReferenceLineSpec &spec);
    void setReferenceLines(const QVector<ReferenceLineSpec> &specs);
    QVector<ReferenceLineSpec> referenceLines() const;
    void clearReferenceLines();
    void updateStatReferenceLines();
    int referenceLineAtCanvasPos(const QPoint &pos, int tolPx = 6) const;
    void updateReferenceLine(int index, const ReferenceLineSpec &spec);
    void removeReferenceLine(int index);
    bool editReferenceLineDialog(int index);

    struct AxisViewportState {
        bool axisEnabled[4] = { false, false, false, false };
        double lower[4] = { 0.0, 0.0, 0.0, 0.0 };
        double upper[4] = { 0.0, 0.0, 0.0, 0.0 };
        double userStep[4] = { 0.0, 0.0, 0.0, 0.0 };
        int maxMajor[4] = { 5, 5, 5, 5 };
        int maxMinor[4] = { 5, 5, 5, 5 };
        bool isLog[4] = { false, false, false, false };
        bool inverted[4] = { false, false, false, false };
        bool userLocked[4] = { false, false, false, false };
        //! isAxisRangeUserFixed() at the time: back / forward restore it with the range.
        bool userRangeFixed[4] = { false, false, false, false };
        bool autoscale = true;
    };
    void recordZoomHistorySnapshot();
    bool stepZoomHistory(int delta);
    bool handleEscapeKey();
    bool nudgeSelectedElement(int dx, int dy);
    bool cycleSelectableCurve(int step);

    void setLinkedParentLayer(Graph *parentLayer, int xLinkMode, const QString &xExpr,
                              int yLinkMode, const QString &yExpr);
    Graph *linkedParentLayer() const;
    int xLinkMode() const { return d_x_link_mode; }
    int yLinkMode() const { return d_y_link_mode; }
    QString xLinkExpr() const { return d_x_link_expr; }
    QString yLinkExpr() const { return d_y_link_expr; }
    void syncLinkedAxesFromParent();
    void syncChildLinkedLayers();
    MultiLayer *multiLayerParent() const;

    struct AxisBreakSpec {
        bool enabled = false;
        double breakFrom = 0.0;
        double breakTo = 0.0;
        double positionPct = 0.50; // 0.10 .. 0.90 of axis length
        double stepBefore = 0.0;
        double stepAfter = 0.0;
        bool log10Before = false;
        bool log10After = false;
    };

    void setAxisBreak(int axis, const AxisBreakSpec &spec);
    //! The places of the names of a category axis; empty when the user has set another step.
    QwtValueList categoryTicks(int axis) const;
    //! Gives a category axis the range from \a lo to \a hi with one tick at each of \a ticks. A
    //! break of the axis stays: the ticks between its limits are left out.
    void setCategoryScale(int axis, const QwtValueList &ticks, double lo, double hi);
    //! Most major ticks of an axis with a break: few beside large numbers.
    int breakAxisMaxMajor(int axis);
    AxisBreakSpec axisBreak(int axis) const;
    void clearAxisBreak(int axis);
    //! The break offered for an axis that has none: the middle of its range, on its own scale.
    AxisBreakSpec defaultAxisBreak(int axis) const;
    //! Break spec kept while the current axis range cannot show it (drawing suspended).
    //! enabled==true means a suspended break exists and will be restored once valid again.
    AxisBreakSpec suspendedAxisBreak(int axis) const;
    bool axisBreakSuspended(int axis) const;
    //! Re-applies the full 5-argument break indicator (from/to/log flags) of axis
    //! (or of its primary mirror axis) to the axis' ScaleDraw.
    void refreshAxisBreakIndicator(int axis);

    void setTickLabelTransform(int axis, double divideByFactor,
                               const QString &prefix = QString(),
                               const QString &suffix = QString());
    double tickDivideFactor(int axis) const;
    QString tickPrefix(int axis) const;
    QString tickSuffix(int axis) const;

    QwtPlotItem *addShadedBand(const QVector<double> &x, const QVector<double> &yLow,
                               const QVector<double> &yHigh,
                               const QColor &fillColor = QColor(30, 102, 184, 55),
                               const QString &title = QString(), bool horizontal = false);
    void removeShadedBandByTitle(const QString &title);
    //! The band fills the space between two curves of this graph and follows them.
    void setShadedBandSources(QwtPlotItem *band, QwtPlotCurve *curveA, QwtPlotCurve *curveB);

    //! A curve computed from another curve of this graph and shown together with it. Its helper
    //! table is filled again whenever the data of that curve change.
    struct DerivedCurve
    {
        enum Kind {
            HistogramNormalPdf,
            HistogramLognormalPdf,
            HistogramCumulative,
            NormalityPdf,
            CurveDifference // source - source2
        };
        int kind = HistogramNormalPdf;
        int curve = -1; // keys of the curves
        int source = -1;
        int source2 = -1;
        int callout = -1; // key of the text box with the results
        QString calloutText; // as computed; a text the user changed is left alone
    };
    void addDerivedCurve(DerivedCurve::Kind kind, QwtPlotCurve *curve, QwtPlotCurve *source,
                         QwtPlotCurve *source2 = nullptr, Legend *callout = nullptr);
    //! Computes the derived curves and bands again, all or those of column \a colName of \a t.
    void updateDerivedCurves(Table *t = nullptr, const QString &colName = QString());
    //! The curve of this kind over \a source (null: none) and its text box, if it still has one.
    QwtPlotCurve *derivedCurve(DerivedCurve::Kind kind, QwtPlotCurve *source, Legend **callout) const;
    //! Recognises the distribution curves over the histograms of a project written before
    //! derived curves were saved (ToriGraph 1.1.0). True if there are any.
    bool linkHistogramCurvesOfOldFile();
    //! One bin width for the histograms with automatic bins, and the curves over them again.
    void shareHistogramBins();
    void setStackOffsets(int mode /*0=Uniform,1=AutoGap*/, double yGapPct = 15.0,
                         double xGapPct = 0.0, bool normalize01 = false);
    void resetStackOffsets();

    GraphSelection currentSelection() const { return d_selection; }
    void setCurrentSelection(const GraphSelection &sel, bool notify = true);
    void updateSelectionOverlayGeometry();
    void setHoverHighlightRect(const QRect &graphRect, bool dashed = true);
    void clearHoverHighlight();
    QWidget *selectionOverlayWidget() const { return d_selection_overlay; }
    QWidget *hoverOverlayWidget() const { return d_hover_overlay; }
    bool isCurveVisible(int index) const;
    bool moveCurve(int fromIndex, int toIndex);
    void syncCurveZOrder();
    void setAutoScaleAxis(int qwtAxisId);
    bool isAxisUserLocked(int axis) const;
    void setAxisUserLocked(int axis, bool locked);
    //! True when the user chose this axis' range (axis dialog, inspector, axis zoom / pan, API
    //! limits). isAxisUserLocked() is set by every setScale(), the program's own included, so it
    //! cannot tell such a range apart; automatic layout (style presets) must keep this one.
    //! Unlocking the axis clears it.
    bool isAxisRangeUserFixed(int axis) const;
    void setAxisRangeUserFixed(int axis, bool fixed);
    //! True for a top / right axis without curves whose scale the user made different from the
    //! bottom / left one (e.g. T in K beside T in °C). Any other such axis is a frame line that
    //! follows the opposite axis, see updateSecondaryAxis().
    bool hasOwnSecondaryScale(int axis) const;
    //! The user chose the step, type or direction of this axis: a top / right axis without curves
    //! then keeps its scale.
    void keepSecondaryScale(int axis);
    void cancelInlineScaleEditor();

    enum class AxisDblClickRegion {
        DefaultScale = 0,
        LineAndTicks = 1,
        TickLabels = 2
    };
    AxisDblClickRegion lastAxisDblClickRegion() const { return d_last_axis_dblclick_region; }
    void clearLastAxisDblClickRegion()
    {
        d_last_axis_dblclick_region = AxisDblClickRegion::DefaultScale;
    }
    void reinstallAxisEventFilters();
    //! The look of one set of error bars, without its data.
    struct ErrorBarStyle {
        bool horizontal = false;
        double width = 1.0;
        int cap = 8;
        QColor color = Qt::black;
        bool through = true;
        bool plus = true;
        bool minus = true;
        bool band = false;
        int bandAlpha = 255;
        QString column; //!< name of the error column, without that of the worksheet
    };
    QVector<ErrorBarStyle> errorBarStyles(int curveIndex) const;
    //! Gives the curve error bars from error columns of its worksheet, one for each of \a styles:
    //! from the column of the same name, otherwise from the next one of that direction that
    //! follows the Y column. A column that other error bars show already is not used again.
    void addErrorBarsLike(int curveIndex, const QVector<ErrorBarStyle> &styles);

    //! Data-independent curve series styling persisted in .qpt templates (B1-4).
    struct TemplateCurveStyle {
        int curveType = LineSymbols;
        int penStyle = int(Qt::SolidLine);
        double lineWidth = 1.5;
        QColor lineColor = Qt::black;
        int brushStyle = int(Qt::NoBrush);
        QColor brushColor = Qt::black;
        int symbolStyle = -1; // QwtSymbol::NoSymbol
        int symbolSize = 7;
        double symbolPenWidth = 1.0;
        QColor symbolEdgeColor = Qt::black;
        QColor symbolFillColor = Qt::black;
        bool symbolHollow = false;
        int symbolSkip = 0;
        int barGap = 0;
        int barOffset = 0;
        int xAxis = QwtPlot::xBottom;
        int yAxis = QwtPlot::yLeft;
        QVector<ErrorBarStyle> errorBars;
    };

    QVector<TemplateCurveStyle> templateCurveStyles() const { return d_template_curve_styles; }
    void setTemplateCurveStyles(const QVector<TemplateCurveStyle> &styles)
    {
        d_template_curve_styles = styles;
    }
    bool applyTemplateCurveStyle(int curveIndex, int styleIndex = -1);
    void applyTemplateCurveStylesToAll();
    //! On while the curves of a table are drawn on a template: they start on the default axes and
    //! get those of the template from applyTemplateCurveStylesToAll().
    void setDrawingOnTemplate(bool on) { d_drawing_on_template = on; }

    bool isAxisColorAuto(int axis) const
    {
        return (axis >= 0 && axis < 4) ? d_axis_color_auto[axis] : false;
    }
    void setAxisColorAuto(int axis, bool on);
    bool isAxisColorManual(int axis) const
    {
        return (axis >= 0 && axis < 4) ? d_axis_color_manual[axis] : false;
    }
    //! The user chose a colour for this axis: it no longer follows the colour of its curve.
    void setAxisColorManual(int axis, bool on)
    {
        if (axis >= 0 && axis < 4) {
            d_axis_color_manual[axis] = on;
            if (on)
                d_axis_color_auto[axis] = false;
        }
    }
    //! Let the right axis follow the colour of its curve (for commands that move a curve there),
    //! unless the user chose a colour for the axis or it shows a colour bar.
    void trackRightAxisCurveColor();
    void syncAutoAxisColors();

    struct GroupPlotSpec {
        bool dependent = true;
        int colorMode = 0; // 0: Auto (Palette), 1: Single, 2: ByPointsIndex, 3: ByPointsColormap
        QString paletteName;
        int lineIncrement = 0;   // 0: None, 1: Cycle styles, 2: All solid
        int symbolIncrement = 0; // 0: None, 1: Cycle shapes, 2: Hollow/Filled, 3: Shapes+Hollow
        int fillIncrement = 0;   // 0: None, 1: Auto fill match, 2: Cycle pattern
        int pointCmapPreset = 2; // Viridis
        QString pointZColumn;
    };
    const GroupPlotSpec &groupPlotSpec() const { return d_group_spec; }
    void setGroupPlotSpec(const GroupPlotSpec &spec) { d_group_spec = spec; }

    struct CurveLabelSpec {
        enum LabelPosition {
            PosAutoAbove = 0,
            PosAbove = 1,
            PosBelow = 2,
            PosLeft = 3,
            PosRight = 4,
            PosCenter = 5
        };
        bool enabled = false;
        int format = 0; // 0: Y Value, 1: (X, Y), 2: Row Index, 3: Label Column
        int fontSize = 9;
        QColor color = Qt::black;
        QString fontFamily;
        bool bold = false;
        bool italic = false;
        int position = PosAutoAbove;
        int offsetX = 0;
        int offsetY = 0;
        QString labelColumn;
    };
    bool hasCurveLabelSpec(int curveIndex) const
    {
        const long key = (curveIndex >= 0 && curveIndex < c_keys.size())
                ? long(c_keys[curveIndex])
                : -1L;
        return key >= 0 && d_curve_label_specs.contains(key);
    }
    CurveLabelSpec curveLabelSpec(int curveIndex) const
    {
        const long key = (curveIndex >= 0 && curveIndex < c_keys.size())
                ? long(c_keys[curveIndex])
                : -1L;
        return (key >= 0) ? d_curve_label_specs.value(key) : CurveLabelSpec();
    }
    CurveLabelSpec curveLabelSpecByKey(long key) const
    {
        return (key >= 0) ? d_curve_label_specs.value(key) : CurveLabelSpec();
    }
    const QMap<long, CurveLabelSpec> &curveLabelSpecs() const
    {
        return d_curve_label_specs;
    }
    void setCurveLabelSpec(int curveIndex, const CurveLabelSpec &spec)
    {
        const long key = (curveIndex >= 0 && curveIndex < c_keys.size())
                ? long(c_keys[curveIndex])
                : -1L;
        if (key >= 0)
            d_curve_label_specs.insert(key, spec);
    }
    void setCurveLabelSpecByKey(long key, const CurveLabelSpec &spec)
    {
        if (key >= 0)
            d_curve_label_specs.insert(key, spec);
    }

    QString placeLegendAnchor(LegendAnchor anchor, double *outOverlapScore = nullptr,
                              int marginPx = 12);
    //! placeLegendAnchor() for a command of the user. A legend outside the frame can leave next to
    //! nothing of the plot on a narrow page: when the plot would lose more than half of its width,
    //! the page of a single graph is widened by the space of the legend instead.
    QString placeLegendAnchorWidenPage(LegendAnchor anchor, double *outOverlapScore = nullptr,
                                       int marginPx = 12);
    int countRectCurveOverlapSamples(const QRect &rectLocal, int padPx = 0);
    //! Chooses the side of its object for every label that names one (Legend::isAnchored()): the
    //! labels never leave their object, stay clear of each other and, where they can, of the
    //! data. All of them keep one common reduction of the font: \a mayShrink reduces it when
    //! that helps. Returns whether a label changed.
    bool placeAnchoredLabels(bool mayShrink = false);
    //! After new data rescaled yLeft: makes the room above the data for a legend at the top again.
    //! \a before: the ticks the program had set for it, invalid if the axis was automatic.
    void restoreLegendHeadroom(const QwtScaleDiv &before);
    //! The range plot.xy gives the value axis of horizontal bars (with their errors), which has
    //! different room for negative values if the categories are a text column. False if there is
    //! nothing to go by.
    bool horizontalBarRange(bool textCategories, double *lo, double *hi) const;
    //! For a new graph with a fixed range: raises the top of yLeft until the legend, placed with
    //! \a overlapScore, fits above the data. A legend that is already clear changes nothing.
    void raiseTopForLegend(double overlapScore);
    //! True if the legend of a bar graph would take more than 40 % of the height of the plot from
    //! the bars, or is wider than the plot.
    bool isBarLegendTooLarge();
    //! For a new bar graph whose value axis leaves no room for the legend yet: puts a legend that
    //! is too large and has no free corner outside the frame, on the right. \a always: also one
    //! that would fit (100 % stacks fill the frame). False if the legend belongs inside.
    bool placeBarLegendOutside(bool always = false);
    //! Re-anchors an OutsideRight legend relative to the right canvas edge (D1-2).
    bool repositionAnchoredOutsideRightLegend();
    void applySeriesStyleScheme(SeriesStyleScheme scheme);
    static bool isSymbolWhiteHollow(const QwtSymbol &sym);
    //! Format pasted from a curve that is drawn in another way (bars, box, line and symbols, ...):
    //! only the colour (if \a withColor) and the sizes are taken over, so that the curve keeps its
    //! line, symbols or fill. Returns false, and does nothing, if both are drawn the same way.
    bool applyFormatOfOtherCurveType(int curveIndex, int sourceType, const QPen &pen,
                                     const QBrush &brush, const QwtSymbol &symbol, bool withColor);
    void setCurveSymbolHollow(int curveIndex, bool hollowWhite);
    bool isLegendVisible() const;
    void setLegendVisible(bool visible);
    long activeMarkerID() const { return selectedMarker; }

    bool restorePhase5Tag(const QString &line);
    int pendingLinkedParentIndex() const { return d_pending_linked_parent_idx; }
    void clearPendingLinkedParentIndex() { d_pending_linked_parent_idx = -1; }
    //! The divisions of the autoscaled axes as read from the project (see
    //! MultiLayer::restoreSavedFrames()).
    void setSavedAutoDivs(const QVector<QwtScaleDiv> &divs) { d_saved_auto_divs = divs; }
    QVector<QwtScaleDiv> savedAutoDivs() const { return d_saved_auto_divs; }

    //! \param keepUserRange keep the range the user chose for this axis as it is; otherwise the
    //! axis shows all the categories.
    void setCategoryLabels(int axis, const QStringList &labels, bool keepUserRange = false);
    QStringList categoryLabels(int axis) const;
    void setCustomTickLabels(int axis, const QVector<double> &positions,
                             const QStringList &labels, double rotationDeg = 0.0);
    void setWeibullProbabilityAxis(int axis, bool enabled = true);
    bool hasWeibullProbabilityAxis(int axis) const;
    void syncCustomAndWeibullAxes();
    bool hasCustomTickLabels(int axis) const
    {
        return (axis >= 0 && axis < 4) && !d_custom_tick_positions[axis].isEmpty();
    }
    QVector<double> customTickPositions(int axis) const
    {
        return (axis >= 0 && axis < 4) ? d_custom_tick_positions[axis] : QVector<double>();
    }
    QStringList customTickLabels(int axis) const
    {
        return (axis >= 0 && axis < 4) ? d_custom_tick_labels[axis] : QStringList();
    }
    double customTickRotation(int axis) const
    {
        return (axis >= 0 && axis < 4) ? d_custom_tick_rotation[axis] : 0.0;
    }
    void setupPolarPlot(const QVector<double> &thetaDeg, const QVector<double> &radius,
                        const QString &seriesLabel = QString(), bool thetaInRadians = false);
    bool isPolarPlot() const { return d_is_polar; }
    bool isPoleFigurePlot() const;
    double polarRadiusMax() const
    {
        return (d_polar_rmax > 0.0 && std::isfinite(d_polar_rmax)) ? d_polar_rmax : 1.0;
    }
    // View range of a polar plot that differs from the one derived from the radius (set by a
    // style preset that makes room for the legend, or restored from a project). updatePlot()
    // keeps it; adding a series (setupPolarPlot) drops it.
    void setPolarViewRange(double xMin, double xMax, double yMin, double yMax);
    bool hasPolarViewRange() const { return d_polar_view_set; }
    // Range derived from the radius and the number of series (the default view).
    void polarDefaultViewRange(double *xMin, double *xMax, double *yMin, double *yMax) const;
    QString ternaryLabel(int idx) const
    {
        return (idx >= 0 && idx < 3) ? d_ternary_labels[idx] : QString();
    }
    int shadedBandCount() const { return d_shaded_bands.size(); }
    void clearShadedBands();
    //! E11: show (or hide) the right-axis colour bar of the first colour-mapped scatter curve.
    void syncPointColorBar();
    //! Takes the colour bar and its axis off a graph that was read without the colours of its curve.
    void removePointColorBar()
    {
        d_point_colorbar_active = true;
        syncPointColorBar();
    }
    //! E11: first visible curve whose symbols are coloured from a Z column (nullptr if none).
    DataCurve *pointColorMapCurve() const;
    //! E11: number of error-bar curves drawn as translucent bands.
    int errorBandCount() const;
    struct ColumnMaskSnapshot {
        QPointer<Table> table;
        QPointer<Column> column;
        QString colName;
        IntervalAttribute<bool> addedMasks;
        IntervalAttribute<bool> removedMasks;
    };
    bool runWithColumnMaskUndo(const QString &undoLabel, const QList<DataCurve *> &curves,
                               const std::function<void()> &editFn);
    int clearAllCurveMasksWithUndo();
    QString autoPlaceLegend() { return placeLegendAnchor(LegendAutoAvoidData); }
    void setAxisTitleColor(int axis, const QColor &c)
    {
        switch (axis) {
        case QwtPlot::xBottom:
            setXAxisTitleColor(c);
            break;
        case QwtPlot::yLeft:
            setYAxisTitleColor(c);
            break;
        case QwtPlot::yRight:
            setRightAxisTitleColor(c);
            break;
        case QwtPlot::xTop:
            setTopAxisTitleColor(c);
            break;
        default:
            break;
        }
    }

signals:
    void selectedGraph(Graph *);
    void selectionChanged(Graph *layer, const Graph::GraphSelection &sel);
    void curveOrderChanged();
    void curveVisibilityChanged(int index, bool visible);
    void closedGraph();
    void drawTextOff();
    void drawLineEnded(bool);
    void cursorInfo(const QString &);
    void showPlotDialog(int);
    void createTable(const QString &, const QString &, QList<Column *>);

    void viewImageDialog();
    void viewTextDialog();
    void viewLineDialog();
    void viewTitleDialog();
    void modifiedGraph();
    void hiddenPlot(QWidget *);

    void showLayerButtonContextMenu();
    void showContextMenu();
    void showCurveContextMenu(int);
    void showMarkerPopupMenu();

    void showAxisDialog(int);
    void axisDblClicked(int);
    void xAxisTitleDblClicked();
    void yAxisTitleDblClicked();
    void rightAxisTitleDblClicked();
    void topAxisTitleDblClicked();

    void createIntensityTable(const QImage &, const QString &);
    void dataRangeChanged();
    void showFitResults(const QString &);

private:
    //! Whether curve \a index reads the column with the full name \a s ("Table_col"): its title,
    //! X column, an error bar's master X / Y, a vector curve's end columns; exact names only.
    bool curveUsesColumn(int index, const QString &s);
    //! The index of the curve with this key if it is \a item, else -1.
    int curveIndexOfKey(int key, const QwtPlotItem *item) const;
    //! removeCurve(index), or with \a deleteItem false takes the item out and returns it.
    QwtPlotItem *removeCurveAt(int index, bool deleteItem);
    //! Takes \a items out of the layer into \a tc (see takeCurvesUsingColumns()).
    void takeCurveItems(const QList<QwtPlotItem *> &items, TakenCurves &tc);
    //! List storing pointers to the curves resulting after a fit session, in case the user wants to delete them later on.
    QList<QwtPlotCurve *> d_fit_curves;
    //! Render hint for plot items.
    bool d_antialiasing;
    bool autoScaleFonts;
    QSize hidden_size;
    bool d_scale_on_print, d_print_cropmarks;
    int selectedAxis;
    QStringList axesFormulas;
    //! Stores columns used for axes with text labels or time/date format info
    QStringList axesFormatInfo;
    QList<AxisType> axisType;
    MarkerType selectedMarkerType;
    QwtPlotMarker::LineStyle mrklStyle;

    //! Stores the step the user specified for the four scale. If step = 0.0, the step will be calculated automatically by the Qwt scale engine.
    QVector<double> d_user_step;
    //! The type of scale the number format of an axis was set for: 1 = logarithmic, 0 = any other,
    //! -1 = not known. setScale() replaces the format only when the type changes.
    int d_format_scale_type[QwtPlot::axisCnt] = { -1, -1, -1, -1 };
    //! The program gave yLeft a range with room for the legend (see restoreLegendHeadroom).
    bool d_legend_headroom = false;
    //! Curve types
    QVector<int> c_type;
    //! Curves on plot keys
    QVector<int> c_keys;
    //! see layerId()
    int d_layer_id = 0;
    //! Arrows/lines on plot keys
    QVector<int> d_lines;
    //! Images on plot keys
    QVector<int> d_images;
    //! Stores the identifiers (keys) of the text objects on the plot
    QVector<int> d_texts;

    QPen mrkLinePen;
    QFont auxMrkFont, defaultMarkerFont;
    QColor auxMrkColor, auxMrkBkgColor;
    QPoint auxMrkStart, auxMrkEnd;
    Qt::PenStyle auxMrkStyle;
    QString auxMrkFileName, auxMrkText;
    //! Pixmap of the copied image marker (embedded images have no file to reload).
    QPixmap auxMrkPixmap;

    int n_curves;
    int widthLine, defaultMarkerFrame;
    QColor defaultTextMarkerColor, defaultTextMarkerBackground;
    int auxMrkAngle, auxMrkBkg, auxMrkWidth;
    int auxArrowHeadLength, auxArrowHeadAngle;
    long selectedMarker, legendMarkerID;
    bool startArrowOn, endArrowOn, drawTextOn, drawLineOn, drawArrowOn;

    bool auxFilledArrowHead, ignoreResize;
    bool drawAxesBackbone, m_autoscale;
    bool d_is_ternary;

    QColor defaultArrowColor;
    int defaultArrowLineWidth, defaultArrowHeadLength, defaultArrowHeadAngle;
    bool defaultArrowHeadFill;
    Qt::PenStyle defaultArrowLineStyle;

    //! The markers selected for move/resize operations or NULL if none are selected.
    QPointer<SelectionMoveResizer> d_markers_selector;
    //! The current curve selection, or NULL if none is active.
    QPointer<RangeSelectorTool> d_range_selector;
    //! The currently active tool, or NULL for default (pointer).
    PlotToolInterface *d_active_tool;

    bool d_axis_backbone[4];
    QVector<ReferenceLineSpec> d_ref_lines;
    QwtPlotItem *d_ref_line_item = nullptr;
    QwtPlotItem *d_ref_fill_item = nullptr;
    QPointer<Graph> d_linked_parent;
    int d_x_link_mode = 0;
    int d_y_link_mode = 0;
    QString d_x_link_expr = QString("x");
    QString d_y_link_expr = QString("y");
    bool d_syncing_link = false;

    bool d_is_exporting = false;
    AxisBreakSpec d_axis_breaks[4];
    AxisBreakSpec d_suspended_axis_breaks[4];
    QVector<TemplateCurveStyle> d_template_curve_styles;
    bool d_drawing_on_template = false;
    double d_tick_divide_factor[4] = { 1.0, 1.0, 1.0, 1.0 };
    QString d_tick_prefix[4];
    QString d_tick_suffix[4];
    QString d_ternary_labels[3] = { QString("A"), QString("B"), QString("C") };
    bool d_is_polar = false;
    double d_polar_rmax = 1.0;
    bool d_polar_view_set = false;
    double d_polar_view[4] = { 0.0, 0.0, 0.0, 0.0 }; // x min, x max, y min, y max
    QwtPlotItem *d_ternary_item = nullptr;
    QwtPlotItem *d_polar_item = nullptr;
    QStringList d_custom_category_labels[4];
    QStringList d_category_column_texts[4]; //!< of the column when the labels were set
    QVector<double> d_custom_tick_positions[4];
    QStringList d_custom_tick_labels[4];
    double d_custom_tick_rotation[4] = { 0.0, 0.0, 0.0, 0.0 };
    LabelAngle d_label_angle[4] = { LabelAngle::Level, LabelAngle::Level, LabelAngle::Level,
                                    LabelAngle::Level };
    bool d_weibull_prob_axis[4] = { false, false, false, false };
    struct PolarSeriesSpec {
        QVector<double> x;
        QVector<double> y;
        QString label;
        QColor color;
        double width = 2.0;
    };
    QVector<PolarSeriesSpec> d_polar_series;
    struct ShadedBandSpec {
        QVector<double> x;
        QVector<double> yLow;
        QVector<double> yHigh;
        QColor fillColor;
        QString title;
        bool horizontal = false;
        QwtPlotItem *item = nullptr;
        int curveA = -1; // keys of the curves the band lies between, if any
        int curveB = -1;
    };
    QVector<ShadedBandSpec> d_shaded_bands;
    QVector<DerivedCurve> d_derived_curves;
    QVector<int> d_derived_in_progress; //!< keys of the derived curves being computed
    //! Each derived curve that is drawn from \a helper gets a table of its own.
    void separateHelperTable(Table *helper);
    //! Arrows, texts and images in the order they are painted; empty for the order a project is
    //! read in (images, arrows, texts).
    QString markerStacking() const;
    void restoreMarkerStacking(const QString &order);
    bool d_legend_frame_pinned = true;
    bool d_legend_rel_pos_valid = false;
    QPointF d_legend_rel_pos = QPointF(-1.0, -1.0);
    double d_legend_last_x_val = std::numeric_limits<double>::quiet_NaN();
    double d_legend_last_y_val = std::numeric_limits<double>::quiet_NaN();
    double d_legend_scale_x1 = std::numeric_limits<double>::quiet_NaN();
    double d_legend_scale_x2 = std::numeric_limits<double>::quiet_NaN();
    double d_legend_scale_y1 = std::numeric_limits<double>::quiet_NaN();
    double d_legend_scale_y2 = std::numeric_limits<double>::quiet_NaN();
    AxisDblClickRegion d_last_axis_dblclick_region = AxisDblClickRegion::DefaultScale;
    bool d_point_colorbar_active = false;
    int d_pending_linked_parent_idx = -1;
    QVector<QwtScaleDiv> d_saved_auto_divs;
    bool d_axis_title_auto[4] = { true, true, true, true };
    //! The last title that was made from the columns alone. Unlike a title that was there before,
    //! it is not kept once the columns no longer give it (unless all their tables are hidden, as
    //! the sheets of a workbook are while another one is shown). Not saved: opening a project
    //! sets it.
    QString d_last_auto_axis_title[4];
    bool d_axis_color_auto[4] = { false, false, false, false };
    bool d_axis_color_manual[4] = { false, false, false, false };
    bool d_syncing_auto_axis_colors = false;
    GroupPlotSpec d_group_spec;
    QMap<long, CurveLabelSpec> d_curve_label_specs;
    Column::UnitFormat d_axis_unit_format = Column::UnitFormat::Paren;
    bool d_slash_units_in_names = false;
    bool d_refreshing_auto_titles = false;
    //! >0 while insertCurvesList() adds many curves: the auto axis titles and updatePlot() are
    //! worked out once at the end instead of after every curve (each refresh resolves every
    //! curve's columns by name, so plotting N columns cost O(N^3); 800 columns took minutes).
    int d_auto_title_refresh_defer = 0;
    bool d_auto_title_refresh_pending = false;
    mutable QMap<int, QString> d_last_auto_curve_labels;
    GraphSelection d_selection;
    QWidget *d_selection_overlay = nullptr;
    QWidget *d_hover_overlay = nullptr;
    bool d_in_set_selection = false;
    bool d_legend_visible = true;
    QVector<AxisViewportState> d_zoom_history;
    int d_zoom_history_pos = 0;
    bool d_applying_zoom_history = false;
    AxisViewportState captureAxisViewportState() const;
    void applyAxisViewportState(const AxisViewportState &st);
    //! \a keptCurrent is set when the columns give no title and the present one is returned.
    QString resolvedAutoAxisTitle(int axis, Column::UnitFormat fmt,
                                  bool *keptCurrent = nullptr) const;
    bool matchesAutoAxisTitleCandidate(int axis, const QString &text) const;
    enum SkippedSheets { SkipNoSheets, SkipResultSheets, SkipHiddenSheets /*!< and result sheets */ };
    bool isAuxiliaryOrFitCurve(const QwtPlotCurve *pc,
                               SkippedSheets skipped = SkipHiddenSheets) const;
    //! The sheets whose curves give no automatic axis title: those of results, once there is a
    //! curve of another sheet, and hidden ones, once there is a curve of a sheet that is shown.
    SkippedSheets sheetsWithoutAxisTitles() const;
    //! 軸題の元になるデータ曲線か（誤差棒・関数曲線・フィット曲線・スペクトログラムでなく、円・
    //! 三角・極座標の図でもない）。\a type はその曲線の c_type。
    bool isAutoAxisTitleSource(QwtPlotItem *it, int type) const;
    //! 曲線が層から抜けたあと、自動の軸題を残りの曲線から決め直す。曲線が残っていないときは、
    //! 抜けたのが軸題の元になるデータ曲線（\a removedDataCurve）なら空の層の軸題に戻す。
    void refreshAutoAxisTitlesAfterRemoval(bool removedDataCurve);
    void applyZeroSnapOnAutoAxes();
    //! Range and ticks of the axes with text categories.
    void layOutCategoryAxes();
    void showCategoryTexts(int axis, const QMap<int, QString> &texts);
    void applyAxisLabelRotation(int axis, int rotation);
    //! Texts of the text column that names the categories of \a axis (empty: there is none).
    QStringList categoryColumnTexts(int axis) const;
    //! Category names that came from a column take its present texts; names given by hand stay.
    void followCategoryColumns();
    //! Widens the range of a category axis so that it shows all points of the curves (lines,
    //! symbols, areas) that were added to a bar or box plot.
    void widenToNumericCurves(int axis, double *lo, double *hi);
    void applyLogAutoScalePositiveRange();
};
#endif // GRAPH_H
