/***************************************************************************
    File                 : Legend.h
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Legend marker (extension to QwtPlotMarker)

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
#ifndef LEGENDMARKER_H
#define LEGENDMARKER_H

#include <qfont.h>
#include <qpen.h>
#include <QTransform>

#include <qwt_plot.h>
#include <qwt_array.h>
#include <qwt_text.h>

#include "Graph.h"
#include "Plot.h"
#include "PlotEnrichement.h"

/**
 * \brief A piece of text to be drawn on a Plot.
 *
 * Contrary to its name, Legend is not just used for the plot legend,
 * but for any kind of text; particularly also for the "Add Text" tool.
 * Accordingly, it is also referred to as "TextMarker" by other classes.
 *
 * \section future_plans Future Plans
 * Rename to TextMarker (or maybe TextEnrichment; see documentation of ImageMarker for details).
 *
 * \sa ImageMarker, ArrowMarker
 */
class Legend : public PlotEnrichement
{
public:
    Legend(Plot *);
    ~Legend();

    //! The kinds of frame a Legend can draw around the Text.
    enum FrameStyle { None = 0, Line = 1, Shadow = 2 };

    QString text() { return d_text->text(); };
    void setText(const QString &s);

    //! Bounding rectangle in paint coordinates.
    QRect rect() const;
    //! The box that draw() fills with these arguments.
    QRect paintedRect(const QPainter *p, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                      const QRect &canvasRect) const;
    //! rect(), or for a plain text without frame and background only its letters.
    QRect filledRect() const;
    //! Bounding rectangle in plot coordinates.
    virtual QwtDoubleRect boundingRect() const;

    void setOrigin(const QPoint &p);

    //! Sets the position of the top left corner in axis coordinates
    void setOriginCoord(double x, double y);

    //! Keep the markers on screen each time the scales are modified by adding/removing curves
    void updateOrigin();
    /*! Recompute the cached pixel origin used by updateOrigin() from the axis coordinates, with
     * the given scale maps (default: the current canvas maps). */
    void refreshPixelOrigin(const QwtScaleMap *xMap = nullptr, const QwtScaleMap *yMap = nullptr);

    QColor textColor() { return d_text->color(); };
    void setTextColor(const QColor &c);

    //! Transparent white when there is no background.
    QColor backgroundColor() const;
    void setBackgroundColor(const QColor &c);

    int frameStyle() { return d_frame; };
    void setFrameStyle(int style);

    QFont font() { return d_text->font(); };
    void setFont(const QFont &font);

    int angle() { return d_angle; };
    void setAngle(int ang) { d_angle = ang; };

    void setNumColumns(int cols);
    int numColumns() const { return d_num_columns; }

    int itemIndexAt(const QPoint &canvasPos) const;

    //! True for a callout the program placed itself (fit / stats / gadget results, see
    //! CurveMathTools::placeCalloutAutoAvoid). Style presets re-place only these; boxes the user
    //! wrote or moved stay where they are. Moving the box by hand clears the mark.
    bool isAutoCallout() const { return d_auto_callout == AutoCalloutMark::Auto; }
    void setAutoCallout(bool on)
    {
        if (!on && d_auto_callout == AutoCalloutMark::Cell)
            return; // a cell number moved by hand is still drawn around its point
        if (!on && isAnchored())
            releaseFromObject();
        d_auto_callout = on ? AutoCalloutMark::Auto : AutoCalloutMark::User;
    }

    //! Whether the box was placed by the program, by the user, or is not known: a box read from
    //! a project written before the mark was saved. Only an unknown box may be judged by its
    //! text (fit / stats results) when a style preset decides what to re-place.
    //! Cell: the number of one heat-map cell (1 x 1 axis units, e.g. a correlation matrix). Its
    //! origin is the cell centre; the text is centred there and drawn no larger than the cell.
    //! Anchored: names one object of the graph (a line, an arrow, a peak, a bracket). Its origin
    //! is the point of that object and the text is drawn beside it, see ObjectAnchor.
    enum class AutoCalloutMark { User = 0, Auto = 1, Unknown = 2, Cell = 3, Anchored = 4 };
    AutoCalloutMark autoCalloutMark() const { return d_auto_callout; }
    //! Dragged, nudged or aligned by the user: automatic placement leaves it where it is.
    bool isPlacedByUser() const { return d_auto_callout == AutoCalloutMark::User; }
    void setAutoCalloutMark(AutoCalloutMark m) { d_auto_callout = m; }
    bool isCellLabel() const { return d_auto_callout == AutoCalloutMark::Cell; }

    //! Where the text of a label stands beside the object it names (AutoCalloutMark::Anchored).
    struct ObjectAnchor {
        enum Kind {
            Point = 0, //!< a peak, an arrow head: any side of the point
            HorizontalLine = 1, //!< above or below a line across the frame, at one end of it
            Bracket = 2 //!< centred above the point
        };
        Kind kind = Point;
        //! Direction from the object to the text, each -1, 0 or 1 (x to the right, y down).
        QPoint home; //!< the side to prefer
        QPoint side; //!< the side in use, chosen by Graph::placeAnchoredLabels()
        int lift = 0; //!< lines of text between the object and the text (crowded peaks)
    };
    bool isAnchored() const { return d_auto_callout == AutoCalloutMark::Anchored; }
    //! Ties the text to the point (\a x, \a y) of the object it names, on the side \a home.
    void anchorToObject(double x, double y, ObjectAnchor::Kind kind, const QPoint &home);
    //! The object moved to (\a x, \a y); its label follows.
    void moveObjectAnchor(double x, double y);
    const ObjectAnchor &objectAnchor() const { return d_anchor; }
    void setObjectAnchor(const ObjectAnchor &a) { d_anchor = a; }
    //! The font a cell label is drawn with at 100 % page zoom.
    QFont cellLabelFont() const;

    void draw(QPainter *p, const QwtScaleMap &xMap, const QwtScaleMap &yMap, const QRect &r) const;

private:
    struct DrawGeometry {
        QRect layoutRect; //!< box around the text as drawn (turned by angle())
        QRect textRect; //!< the text box before it is turned around the centre of layoutRect
        QwtArray<long> heights;
        int symbolLineLength = 0;
        bool intentionallyOutside = false;
        bool valid = false;
    };

    DrawGeometry drawGeometry(const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                              const QRect &canvasRect) const;
    //! Turns coordinates of the text box into those of the drawn text.
    QTransform rotation(const QPointF &centre) const;
    QRect screenCanvasRect() const;
    //! The text of a cell label (isCellLabel()) with the font that fits its cell.
    QwtText cellLabelText(const QwtScaleMap &xMap, const QwtScaleMap &yMap) const;
    //! Width of the text alone, without the margins of the box (layout units).
    int textOnlyWidth() const;
    //! Top left corner (layout units) of the box of a label beside its object.
    QPoint anchoredTopLeft(const QPoint &object, const QRect &canvas, int height) const;
    //! The user moved the label: from now on its origin is the top left corner it has now.
    void releaseFromObject();

    void computeCellsLayout(int baseX, int baseY, int symbolLineLength, QVector<int> &cellX,
                            QVector<int> &cellCenterY, int &totalWidth, int &totalHeight) const;

    void drawFrame(QPainter *p, int type, const QRect &rect) const;
    void drawSymbols(QPainter *p, const QRect &rect, QwtArray<long> height,
                     int symbolLineLength) const;
    void drawLegends(QPainter *p, const QRect &rect, QwtArray<long> height,
                     int symbolLineLength) const;
    void drawVector(QPainter *p, int x, int y, int l, int curveIndex) const;

    QwtArray<long> itemsHeight(int y, int symbolLineLength, int &width, int &height) const;
    int symbolsMaxLineLength() const;
    bool isScatterOnly() const;
    QString parse(const QString &str) const;
    //! The stored font enlarged by the page zoom of the parent plot (screen drawing only).
    QFont displayFont() const;

protected:
    //! Parent plot
    Plot *d_plot;

    //! Frame type
    int d_frame;

    //! Rotation in degrees, counterclockwise. The box around the turned text (rect()) keeps its
    //! top left corner at the origin of the marker.
    int d_angle;

    //! Pointer to the QwtText object
    QwtText *d_text;

    //! TopLeft position in pixels
    QPoint d_pos;

    //!Distance between symbols and legend text
    int hspace;

    //!Distance between frame and content
    int left_margin, top_margin;

    int d_shadow_size_x, d_shadow_size_y;
    int d_num_columns;

    //! See isAutoCallout().
    AutoCalloutMark d_auto_callout = AutoCalloutMark::User;
    ObjectAnchor d_anchor;
};

#endif
