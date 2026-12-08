/***************************************************************************
    File                 : CurveStyleOps.h
    Project              : ToriGraph
    Description          : Curve style operations shared by the curve context menu, the
                           Graph Inspector, the mini toolbar and the format painter
 ***************************************************************************/

/***************************************************************************
 *                                                                         *
 *  This program is free software; you can redistribute it and/or modify   *
 *  it under the terms of the GNU General Public License as published by   *
 *  the Free Software Foundation; either version 2 of the License, or      *
 *  (at your option) any later version.                                    *
 *                                                                         *
 ***************************************************************************/
#ifndef CURVESTYLEOPS_H
#define CURVESTYLEOPS_H

#include "Graph.h"

#include <QColor>
#include <QList>
#include <QString>
#include <QVector>

class QwtPlotCurve;

//! The same edit gives the same result from every entry point (right-click menu, inspector,
//! mini toolbar, format painter).
namespace CurveStyleOps {

//! Changes the plot type of curve \a ci to \a target and keeps its colour, line width, dash and
//! symbol (Graph::setCurveType() alone puts the default layout back). A symbol that appears
//! (line -> scatter) takes the series colour; \a hollowNewSymbol makes it white-filled.
//! Returns the curve's index afterwards (bars <-> other types move it past its error bars), or
//! -1 when the curve cannot take that type. Does not replot and records no Undo step.
int convertCurveTypeKeepingStyle(Graph *g, int ci, Graph::CurveType target,
                                 bool hollowNewSymbol = false);

//! Gives the curve one series colour: the line, and (with \a linkSymbol) the symbol edge and
//! fill and the error bars. A white-filled (hollow) symbol stays white inside; an area fill keeps
//! its transparency.
void applySeriesColor(QwtPlotCurve *cv, const QColor &color, bool linkSymbol = true);

//! A curve that draws neither a line nor a symbol cannot be seen or clicked any more. When curve
//! \a ci is in that state, turns the line (\a showLine) or a symbol back on and adjusts the plot
//! type to match. Returns true when something was changed. Bars, areas and other types that draw
//! a fill are left alone. A line turned on takes the symbol's colour unless
//! \a keepLineColor (the pen was just set on purpose, e.g. by the format painter).
bool ensureCurveVisible(Graph *g, int ci, bool showLine, bool keepLineColor = false);

//! One row of the series colour chooser.
struct ColorGroup
{
    QString title;
    QList<QColor> colors;
};

//! The colour rows the mini toolbar and the curve context menu offer: recent colours, the default
//! curve palette, the other built-in palette (ToriGraph Standard / Okabe-Ito colour-blind safe),
//! and grayscale & basic colours. Empty rows are left out.
QVector<ColorGroup> seriesColorGroups(int recentMax = 8);

} // namespace CurveStyleOps

#endif
