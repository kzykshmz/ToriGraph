/***************************************************************************
    File                 : QwtErrorPlotCurve.h
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Error bars curve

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
#ifndef ERRORBARS_H
#define ERRORBARS_H

#include "PlotCurve.h"
#include <qwt_plot.h>

//! Error bars curve
class QwtErrorPlotCurve : public DataCurve
{
public:
    enum Orientation { Horizontal = 0, Vertical = 1 };

    QwtErrorPlotCurve(int orientation, Table *t, const QString &name);
    QwtErrorPlotCurve(Table *t, const QString &name);

    void copy(const QwtErrorPlotCurve *e);

    QwtDoubleRect boundingRect() const;

    double errorValue(int i) const;
    const QwtArray<double> &errors() const { return err; };
    void setErrors(const QwtArray<double> &data) { err = data; };

    int capLength() const { return cap; };
    void setCapLength(int t) { cap = t; };

    int width() { return pen().width(); };
    void setWidth(int w);
    double widthF() const { return pen().widthF(); }
    void setWidthF(double w);

    QColor color() { return pen().color(); };
    void setColor(const QColor &c);

    int direction() const { return type; };
    void setDirection(int o) { type = o; };

    bool xErrors();
    void setXErrors(bool yes);

    bool throughSymbol() { return through; };
    void drawThroughSymbol(bool yes) { through = yes; };

    bool plusSide() const { return plus; };
    void drawPlusSide(bool yes) { plus = yes; };

    bool minusSide() const { return minus; };
    void drawMinusSide(bool yes) { minus = yes; };

    //! E11: draw the errors as a translucent band around the master curve instead of bars.
    //! The band fill is color() with bandAlpha() (0-255). A plus-only and a minus-only error
    //! curve on the same master together give an asymmetric band.
    bool isBand() const { return d_band; }
    void setBand(bool on) { d_band = on; }
    int bandAlpha() const { return d_band_alpha; }
    void setBandAlpha(int a) { d_band_alpha = qBound(0, a, 255); }
    QColor bandFillColor() const;

    //! Returns the master curve to which this error bars curve is attached.
    DataCurve *masterCurve() { return d_master_curve; };
    void setMasterCurve(DataCurve *c);

    //! Causes the master curve to delete this curve from its managed error bars list.
    void detachFromMasterCurve()
    {
        if (d_master_curve)
            d_master_curve->removeErrorBars(this);
    };

    QString plotAssociation();

    bool updateData(Table *t, const QString &colName);
    virtual bool loadData();

    //! On a stacked bar master (cumulative / 100 %) the bar tops and the 100 % scale depend on
    //! the other bars of the stack: their values, visibility, axes and removal. loadData()
    //! caches them, so after a change to another series the bars would stay at the old tops.
    //! Re-reads the tops (and the 100 % error scale) from the live stack without touching the
    //! tables; Plot::replot() calls it before the autoscale. Returns true if anything moved.
    bool syncStackedTops();

private:
    virtual void draw(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap, int from,
                      int to) const;

    void drawErrorBars(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                       int from, int to) const;
    void drawErrorBand(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                       int from, int to) const;

    bool d_band = false;
    int d_band_alpha = 64;

    //! Stores the error bar values
    QwtArray<double> err;
    //! Error values before the per-category 100 % stack scale (see syncStackedTops()).
    QwtArray<double> d_raw_err;

    //! Orientation of the bars: Horizontal or Vertical
    int type;

    //! Length of the bar cap decoration
    int cap;

    bool plus, minus, through;

    //! Reference to the master curve to which this error bars curve is attached.
    DataCurve *d_master_curve;
};

#endif
