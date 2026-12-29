/***************************************************************************
    File                 : Plot.h
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Plot window class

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
#ifndef PLOT_H
#define PLOT_H

#include <QObject>
#include <QHash>
#include <QMap>
#include <QPoint>
#include <QPointer>
#include <QColor>
#include <QPair>
#include <QVector>

#include <qwt_plot.h>
#include <qwt_plot_curve.h>
#include <qwt_plot_grid.h>
#include <qwt_plot_marker.h>

class Grid;
class QImageWriter;
class QTimer;

//! Plot window class
class Plot : public QwtPlot
{
    Q_OBJECT

public:
    Plot(QWidget *parent = 0, QString name = QString());

    //! Gap (px) between an axis backbone and its labels / title set for every axis on creation.
    static constexpr int kDefaultAxisSpacing = 8;

    enum LabelFormat { Automatic, Decimal, Scientific, Superscripts };

    Grid *grid() { return (Grid *)d_grid; };
    QList<int> curveKeys() { return d_curves.keys(); };
    QList<QwtPlotItem *> curvesList() { return d_curves.values(); };

    //! Adds \a c under a new key, or under \a key if this plot gave that key out before and no
    //! item holds it now (a curve taken out with takeCurve() coming back under its own key).
    int insertCurve(QwtPlotItem *c, int key = -1);
    void removeCurve(int index);
    //! Detaches the item with this key and hands it to the caller (removeCurve() deletes it).
    QwtPlotItem *takeCurve(int index);
    //! The last curve key this plot gave out (keys are never given out twice).
    int lastCurveKey() const { return curve_key; }
    //! Gives the curves new keys: those in \a keys get theirs, the others new ones, all above
    //! \a reserved and the keys given out so far (see Graph::adoptCurveKeys()).
    void rekeyCurves(const QHash<QwtPlotItem *, int> &keys, int reserved);

    int closestCurve(int xpos, int ypos, int &dist, int &point);
    int closestCurveInteractive(const QPoint &pos, int &distOut, int &nearestVertexOut) const;
    int closestDataPoint(const QPoint &pos, int &distOut, int &vertexOut,
                         bool includeMasked = false, bool maskedOnly = false) const;
    //! Every curve passing within tolPx of pos as (curve key, nearest vertex), nearest first.
    //! Error bars count for their curve. Clicking the same place again steps through these.
    QVector<QPair<int, int>> curvesNearInteractive(const QPoint &pos, int tolPx) const;
    //! Key of the error bar curve under pos (off the data marker itself), or -1.
    int errorBarCurveAt(const QPoint &pos, int tolPx, int *distOut = nullptr) const;
    //! Fixed emphasis colour of the selected curve's halo (independent of the curve colour).
    static QColor selectionAccentColor();
    QwtPlotCurve *curve(int index);
    QwtPlotItem *plotItem(int index) { return d_curves.value(index); };
    QMap<int, QwtPlotItem *> curves() { return d_curves; };

    QwtPlotMarker *marker(int index) { return d_markers.value(index); };
    QList<int> markerKeys() { return d_markers.keys(); };
    int insertMarker(QwtPlotMarker *m);
    void removeMarker(int index);

    QList<int> getMajorTicksType();
    void setMajorTicksType(int axis, int type);

    QList<int> getMinorTicksType();
    void setMinorTicksType(int axis, int type);

    int minorTickLength() const;
    int majorTickLength() const;
    void setTickLength(int minLength, int majLength);

    int axesLinewidth() const;
    void setAxesLinewidth(int width);

    //! 目盛線の太さ (px)。独自の値が無いときは枠線 (axesLinewidth) と同じ。
    int ticksLinewidth() const;
    //! 独自の目盛線の太さが設定されているか (0 = 枠線に従う)。
    bool hasOwnTicksLinewidth() const { return d_ticks_linewidth > 0; }
    //! width <= 0 で「枠線と同じ」に戻す。
    void setTicksLinewidth(int width);
    void syncTickPenWidths() const;

    void setAxisLabelFormat(int axis, char f, int prec);
    void axisLabelFormat(int axis, char &f, int &prec) const;

    int axisLabelFormat(int axis);
    int axisLabelPrecision(int axis);

    void printFrame(QPainter *painter, const QRect &rect) const;

    QColor frameColor();
    //! Sets the line (WindowText) or number (Text) colour of the plot frame or an axis. The colour
    //! is also remembered on the widget: a style sheet set on any parent (theme change, page
    //! backdrop when the zoom changes for an export) polishes the widget again and resets its
    //! palette, and eventFilter() then puts the remembered colours back.
    static void setInkColor(QWidget *w, QPalette::ColorRole role, const QColor &c);
    //! Remembered in the same way: the fill (Window) of a layer or its canvas.
    static void setFillColor(QWidget *w, const QColor &c);
    void setCanvasBackground(const QColor &c);
    //! True if \a text has markup anywhere. Qt::mightBeRichText() looks at the first "<" only,
    //! which can be a character of the text ("0.1 < <i>x</i>").
    static bool hasRichText(const QString &text);
    //! \a text with its line breaks as "<br>", as the titles are drawn.
    static QString richTextHtml(const QString &text);
    const QColor &paletteBackgroundColor() const;

    void print(QPainter *, const QRect &rect,
               const QwtPlotPrintFilter & = QwtPlotPrintFilter()) const override;
    //! QwtPlot::setAxisScaleEngine(), which leaves the tick numbers at their old places when a scale
    //! with an axis break or a formula is replaced by another one with the same ticks.
    void setAxisScaleEngine(int axis, QwtScaleEngine *engine);
    //! QwtPlot::updateAxes(), repeated until automatic scales fit the symbols of the curves too.
    void updateAxes();
    void updateLayout() override;
    //! Where the title of \a axis is drawn on screen (plot coordinates); a title longer than its
    //! axis runs past the ends of the axis. \a beyond: the scale widget cannot show it all, or
    //! the user moved it, so PlotAxisTitleOverlay draws it.
    QRect axisTitleScreenRect(int axis, bool *beyond) const;
    void printTitle(QPainter *painter, const QRect &rect) const override;
    void printScale(QPainter *painter, int axisId, int startDist, int endDist, int baseDist,
                    const QRect &rect) const override;
    void replot() override;

    bool eventFilter(QObject *object, QEvent *e) override;
    void zoomAxisAroundPos(int axis, int pixelPos, double factor);
    void panAxisByPixels(int axis, int startPixel, int endPixel);
    void syncMirrorAxisIfNeeded(int changedAxis);
    //! Re-sync the axis' ScaleDraw break indicator with Graph::axisBreak(axis) and the current
    //! axisScaleDiv(axis) bounds, passing all 5 args (straddles, breakFrom, breakTo, log10Before,
    //! log10After) so the log-side label flags are never reset. No-op when the axis has no
    //! enabled break (or the Plot has no Graph parent / ScaleDraw).
    void applyBreakIndicator(int axis);
    bool isMirrorOppositeAxis(int primaryAxis, int secondaryAxis) const;
    bool hasVisibleItemOnAxis(int axis) const;
    bool hasAnyItemOnAxis(int axis) const;
    //! Whether zooming or moving the canvas changes the scale of this top / right axis too: it has
    //! curves or a scale of its own (the others follow the opposite axis).
    bool movesWithCanvas(int secondaryAxis) const;
    void setHighlightedCurveKey(int key);
    int highlightedCurveKey() const { return d_highlighted_curve_key; }
    void setHoverPoint(int curveKey, int pointIndex);
    void clearHoverPoint();
    int hoverCurveKey() const { return d_hover_curve_key; }
    int hoverPointIndex() const { return d_hover_point_index; }
    bool isZKeyPressed() const { return d_z_pressed; }
    bool isSpaceKeyPressed() const { return d_space_pressed; }
    void flushPendingWheelUndo();
    static int scaleAlignmentToAxis(int alignment);
    static bool isLog10ScaleEngine(const QwtScaleEngine *se);
    static double printDeviceScale();

    // Display-only font zoom used by the page zoom (Ctrl+wheel). Fonts handed to the setters
    // below are the stored fonts (the pt values that are saved, exported and shown in dialogs);
    // the Qwt widgets draw them multiplied by the zoom. The getters give the stored fonts back
    // unchanged, so the zoom never leaks into project files, exports or the inspector, and
    // zooming back to 100 % restores the exact original pt (no rounding drift).
    void setDisplayFontScale(double scale);
    double displayFontScale() const { return d_display_font_scale; }
    //! By how many pixels the left axis is wider when the labels of the bottom axis are turned by
    //! \a rotation, so that the first ones stay inside the layer.
    int tiltedLabelExtra(double rotation) const;
    //! Stored font -> the font to draw on screen at the current display zoom.
    QFont displayFont(const QFont &stored) const;

    // These hide the QwtPlot members of the same name (which are not virtual); every ToriGraph
    // caller goes through Plot *, Qwt itself keeps seeing the zoomed widget fonts.
    void setAxisFont(int axisId, const QFont &f);
    QFont axisFont(int axisId) const;
    void setAxisTitle(int axisId, const QString &t) { QwtPlot::setAxisTitle(axisId, t); }
    void setAxisTitle(int axisId, const QwtText &t);
    QwtText axisTitle(int axisId) const;
    void setTitle(const QString &t) { QwtPlot::setTitle(t); }
    void setTitle(const QwtText &t);
    QwtText title() const;
    //! Pen/tick scale for the axis frame & inward ticks drawn by drawItems/drawInwardTicks:
    //! printDeviceScale() on print/export, times displayFontScale() on on-screen widget paint, so
    //! a 160 % page-zoom preview is geometrically similar to the 100 % export.
    double axisDecorationScale(const QPainter *painter) const;

    //! データ点を軸より手前に描く: 枠線・軸線・内向き目盛りに重なるシンボルを、欠けずに
    //! それらの上に描く (オフなら従来どおり枠線と目盛りが上、画面ではキャンバスの縁で切れる)。
    void setDataInFront(bool on);
    bool dataInFront() const { return d_data_in_front; }
    //! The option is on and the layer has a rectangular frame (not ternary / polar / pie).
    bool dataInFrontApplies() const;
    //! Inner part of the canvas rectangle  rect that the frame line and the inward ticks do
    //! not reach; symbols sticking out of it are drawn after the frame (PlotCurve::EdgeSymbolPass).
    QRectF edgeSymbolInnerRect(const QPainter *painter, const QRect &rect) const;
    //! Second pass of drawItems: draws only the symbols sticking out of  inner. On screen an
    //! overlay widget also draws their parts outside the canvas widget, which cuts at its border.
    //! The items in front of these symbols are drawn once more where the symbols covered them.
    void drawEdgeDataSymbols(QPainter *painter, const QRect &rect,
                             const QwtScaleMap map[axisCnt], const QRectF &inner,
                             bool keepPainterClip = false) const;
    bool hasAnyAxisBreak() const;
    void drawAxisBreakSlashes(QPainter *painter, const QRect &rect,
                              const QwtScaleMap map[axisCnt], bool forceFrame = false) const;

    //! Post-process QSvgGenerator XML to inject standard SVG <clipPath> wrappers around each
    //! plot's clipped canvas items (sentinels emitted by Plot::drawItems) and upgrade to SVG 1.1.
    static void injectSvgClipPaths(QByteArray &svg);
    //! Post-process Qt5 QPdfEngine PDF output: the embedded TrueType outlines of every font are
    //! scaled by 1000/ascent (e.g. Arial 1.10, BIZ UDPGothic 1.14, Yu Gothic UI 0.93), so give
    //! the text a matching Tf size. /ToUnicode maps stay intact.
    static bool postProcessPdfCjkFonts(const QString &pdfPath, QString *errOut = nullptr);
    //! False if a part of \a pdf is missing. Qt does not report that a PDF file could not be
    //! written to its end.
    static bool isCompletePdf(const QByteArray &pdf);
    //! Write \a image in the format of the suffix of \a fileName with the options of \a writer.
    //! QImageWriter itself does not report every failed write to a file.
    static bool writeImage(QImageWriter &writer, const QImage &image, const QString &fileName,
                           QString *errOut);

protected:
    void drawItems(QPainter *painter, const QRect &rect, const QwtScaleMap map[axisCnt],
                   const QwtPlotPrintFilter &pfilter) const override;

    void drawInwardTicks(QPainter *painter, const QRect &rect, const QwtScaleMap &map, int axis,
                         bool min, bool maj) const;
    void drawSelectionHalo(QPainter *painter, const QRect &rect, const QwtScaleMap map[axisCnt],
                           QwtPlotCurve *hc, bool specialty) const;
    Grid *d_grid;
    QMap<int, QwtPlotItem *> d_curves;
    QMap<int, QwtPlotMarker *> d_markers;

    int minTickLength, majTickLength;
    int d_ticks_linewidth = 0; // 0 = 枠線 (axesLinewidth) と同じ
    int marker_key;
    int curve_key;
    bool d_is_panning;
    bool d_space_pressed;
    bool d_z_pressed;
    bool d_x_pressed;
    bool d_y_pressed;
    int d_highlighted_curve_key;
    int d_hover_curve_key;
    int d_hover_point_index;
    QTimer *d_wheel_undo_timer;
    QString d_pending_wheel_undo_snap;
    QPoint d_pan_last_pos;

private:
    struct ZoomFontSlot
    {
        bool active = false; // the widget currently shows a zoomed copy of the stored font
        bool pixel = false; // the stored font is sized in pixels, not points
        double storedSize = 0.0;
        double shownSize = 0.0;
    };
    QFont zoomFont(ZoomFontSlot &slot, const QFont &stored);
    QFont unzoomFont(const ZoomFontSlot &slot, const QFont &shown) const;
    //! True when \a painter paints the on-screen widget (not an export / print device).
    bool isScreenWidgetPainter(const QPainter *painter) const;
    //! Shows / places the screen overlay that draws the edge symbols over the canvas border.
    void updateDataEdgeOverlay();

    double d_display_font_scale = 1.0;
    //! Room that the labels of the bottom axis need at its left end, in pixels.
    struct TiltedLabelRoom
    {
        int border = 0; //!< from the end of the axis to the end of the outermost tilted label
        int extra = 0; //!< by which the left axis has to be wider than its own texts
        int minimumExtent = 0; //!< of the left axis for it (0: no extra room)
    };
    TiltedLabelRoom tiltedLabelRoom() const;
    int d_tilted_border = 0; //!< TiltedLabelRoom::border of the present layout
    QRect d_layout_frame; //!< canvas rectangle of the last updateLayout() ...
    QSize d_layout_size; //!< ... and the size of the plot then
    ZoomFontSlot d_zoom_axis_font[axisCnt];
    ZoomFontSlot d_zoom_axis_title_font[axisCnt];
    ZoomFontSlot d_zoom_title_font;
    QPointer<QWidget> d_axis_title_overlay;
    mutable QRect d_print_rect; //!< the device rect of the plot while print() runs
    bool d_data_in_front = false;
    QPointer<QWidget> d_data_edge_overlay;
};

//! Placing a box tries many positions and axis ranges, and every replot() of the search would paint
//! the whole canvas at once. While this object lives the layout is computed as always, but nothing
//! is painted; at the end the canvas is painted once.
class CanvasPaintPause
{
public:
    explicit CanvasPaintPause(Plot *plot);
    ~CanvasPaintPause();
    CanvasPaintPause(const CanvasPaintPause &) = delete;
    CanvasPaintPause &operator=(const CanvasPaintPause &) = delete;

private:
    QPointer<QWidget> d_canvas;
};

#endif
