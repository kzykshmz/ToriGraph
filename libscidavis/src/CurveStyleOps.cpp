/***************************************************************************
    File                 : CurveStyleOps.cpp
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
#include "CurveStyleOps.h"

#include "ColorHistory.h"
#include "PlotCurve.h"
#include "QwtErrorPlotCurve.h"

#include <QCoreApplication>

#include <qwt_plot_curve.h>
#include <qwt_symbol.h>

namespace CurveStyleOps {

namespace {
bool drawsLine(const QwtPlotCurve *c)
{
    return c && c->style() != QwtPlotCurve::NoCurve && c->pen().style() != Qt::NoPen;
}
} // namespace

int convertCurveTypeKeepingStyle(Graph *g, int ci, Graph::CurveType target, bool hollowNewSymbol)
{
    if (!g || ci < 0 || ci >= g->curves())
        return -1;
    QwtPlotCurve *cv = g->curve(ci);
    if (!cv || !Graph::canConvertTo(cv, target))
        return -1;
    const int oldType = g->curveType(ci);
    if (oldType == int(target))
        return ci;

    const QPen savedPen = cv->pen();
    const QwtSymbol savedSym = cv->symbol();
    const int savedYAxis = cv->yAxis();
    const bool hadLine = drawsLine(cv);
    const bool hadSymbol = savedSym.style() != QwtSymbol::NoSymbol;
    // The series colour: the line's, or the symbol's when no line is drawn.
    QColor seriesCol = savedPen.color();
    if ((!hadLine || !seriesCol.isValid()) && hadSymbol && savedSym.pen().color().isValid())
        seriesCol = savedSym.pen().color();
    if (!seriesCol.isValid())
        seriesCol = QColor(Qt::black);

    // Bars are a different curve class: the curve is replaced and its error bars go, which moves
    // the curve up by the error bars drawn before it.
    int ebBefore = 0;
    const bool barTransition = ((target == Graph::VerticalBars || target == Graph::HorizontalBars)
                                != (oldType == Graph::VerticalBars
                                    || oldType == Graph::HorizontalBars));
    if (barTransition) {
        if (auto *dc = dynamic_cast<DataCurve *>(cv)) {
            for (DataCurve *eb : dc->errorBarsList()) {
                const int ebi = g->curveIndex(eb);
                if (ebi >= 0 && ebi < ci)
                    ++ebBefore;
            }
        }
    }

    g->setCurveType(ci, target, true);
    const int resolved = qBound(0, ci - ebBefore, qMax(0, g->curves() - 1));
    cv = g->curve(resolved);
    if (!cv)
        return resolved;
    cv->setYAxis(savedYAxis);

    const bool usesLine = (target == Graph::Line || target == Graph::LineSymbols
                           || target == Graph::Spline || target == Graph::HorizontalSteps
                           || target == Graph::VerticalSteps || target == Graph::VerticalDropLines
                           || target == Graph::Area);
    if (usesLine || target == Graph::Scatter) {
        // A hidden line keeps its own colour (it comes back as it was); only a pen without a
        // colour takes the series colour.
        QPen p = savedPen;
        if (!p.color().isValid())
            p.setColor(seriesCol);
        if (usesLine && p.style() == Qt::NoPen)
            p.setStyle(Qt::SolidLine);
        if (p.widthF() <= 0.0)
            p.setWidthF(qMax(1.0, cv->pen().widthF()));
        cv->setPen(p);
    }

    if (target == Graph::Scatter || target == Graph::LineSymbols) {
        QwtSymbol s = savedSym;
        if (!hadSymbol) {
            s.setStyle(QwtSymbol::Ellipse);
            s.setSize(QSize(8, 8));
            s.setPen(QPen(seriesCol, qMax(1, savedPen.width())));
            s.setBrush(hollowNewSymbol ? QBrush(QColor(Qt::white)) : QBrush(seriesCol));
        }
        cv->setSymbol(s);
    } else if (target == Graph::Spline) {
        if (hadSymbol)
            cv->setSymbol(savedSym);
    } else if (target == Graph::Line || target == Graph::HorizontalSteps
               || target == Graph::VerticalSteps || target == Graph::VerticalDropLines) {
        QwtSymbol s = savedSym;
        s.setStyle(QwtSymbol::NoSymbol);
        cv->setSymbol(s);
    }
    if (target == Graph::Area) {
        QColor fillCol = cv->pen().color();
        fillCol.setAlpha(65);
        cv->setBrush(QBrush(fillCol));
    }
    return resolved;
}

void applySeriesColor(QwtPlotCurve *cv, const QColor &chosen, bool linkSym)
{
    if (!cv || !chosen.isValid())
        return;
    QPen lp = cv->pen();
    lp.setColor(chosen);
    cv->setPen(lp);

    if (linkSym) {
        QwtSymbol sym = cv->symbol();
        const bool wasHollow = Graph::isSymbolWhiteHollow(sym);
        QPen sp = sym.pen();
        sp.setColor(chosen);
        sym.setPen(sp);
        if (wasHollow)
            sym.setBrush(QBrush(QColor(Qt::white)));
        else if (sym.brush().style() != Qt::NoBrush) {
            QBrush sb = sym.brush();
            sb.setColor(chosen);
            sym.setBrush(sb);
        }
        cv->setSymbol(sym);
        // Error bars are part of the series colour too.
        if (auto *dc = dynamic_cast<DataCurve *>(cv)) {
            for (DataCurve *eb : dc->errorBarsList()) {
                if (auto *er = dynamic_cast<QwtErrorPlotCurve *>(eb)) {
                    QColor ec = chosen;
                    ec.setAlpha(255);
                    er->setColor(ec);
                }
            }
        }
    }

    if (cv->brush().style() != Qt::NoBrush) {
        // The fill keeps its pattern (hatching) and its opacity: an opaque bar stays opaque.
        QBrush areaBr = cv->brush();
        QColor areaCol = chosen;
        const int curAlpha = areaBr.color().alpha();
        areaCol.setAlpha(curAlpha > 0 ? curAlpha : 65);
        areaBr.setColor(areaCol);
        cv->setBrush(areaBr);
    }
}

bool ensureCurveVisible(Graph *g, int ci, bool showLine, bool keepLineColor)
{
    if (!g || ci < 0 || ci >= g->curves())
        return false;
    QwtPlotCurve *c = g->curve(ci);
    if (!c)
        return false;
    const int type = g->curveType(ci);
    switch (type) {
    case Graph::Line:
    case Graph::Scatter:
    case Graph::LineSymbols:
    case Graph::Spline:
    case Graph::HorizontalSteps:
    case Graph::VerticalSteps:
    case Graph::VerticalDropLines:
        break;
    default:
        return false;
    }
    QwtSymbol sym = c->symbol();
    if (drawsLine(c) || sym.style() != QwtSymbol::NoSymbol)
        return false;

    if (showLine) {
        // Symbols were taken away from a curve without a line: draw its line.
        const QColor symCol = sym.pen().color();
        if (type == Graph::Scatter) {
            g->setCurveType(ci, Graph::Line, false);
            c = g->curve(ci);
            if (!c)
                return false;
        }
        if (c->style() == QwtPlotCurve::NoCurve) {
            if (type == Graph::HorizontalSteps || type == Graph::VerticalSteps)
                c->setStyle(QwtPlotCurve::Steps);
            else if (type == Graph::VerticalDropLines)
                c->setStyle(QwtPlotCurve::Sticks);
            else
                c->setStyle(QwtPlotCurve::Lines);
        }
        QPen p = c->pen();
        if (p.style() == Qt::NoPen)
            p.setStyle(Qt::SolidLine);
        if (p.widthF() <= 0.0)
            p.setWidthF(1.0);
        // The line was not drawn, so its colour was never seen: it takes the symbol's colour.
        if ((!keepLineColor || !p.color().isValid()) && symCol.isValid())
            p.setColor(symCol);
        c->setPen(p);
    } else {
        // The line was taken away from a curve without symbols: draw symbols in the line colour.
        if (type == Graph::Line) {
            g->setCurveType(ci, Graph::LineSymbols, false);
            c = g->curve(ci);
            if (!c)
                return false;
        }
        const QColor col = c->pen().color().isValid() ? c->pen().color() : QColor(Qt::black);
        sym.setStyle(QwtSymbol::Ellipse);
        if (sym.size().width() < 1)
            sym.setSize(QSize(8, 8));
        QPen sp = sym.pen();
        sp.setColor(col);
        if (sp.widthF() <= 0.0)
            sp.setWidth(1);
        sym.setPen(sp);
        if (!Graph::isSymbolWhiteHollow(sym))
            sym.setBrush(QBrush(col));
        c->setSymbol(sym);
    }
    return true;
}

QVector<ColorGroup> seriesColorGroups(int recentMax)
{
    Graph::registerPaletteTranslations();
    const QString defName = Graph::defaultCurvePaletteName();
    const bool defIsOkabe = (Graph::canonicalPaletteName(defName) == Graph::okabeItoPaletteName());
    const QString altName =
            defIsOkabe ? Graph::toriGraphStandardPaletteName() : Graph::okabeItoPaletteName();

    QVector<ColorGroup> out;
    auto add = [&out](const QString &title, const QList<QColor> &colors) {
        if (!colors.isEmpty())
            out.append({ title, colors.mid(0, 16) });
    };
    add(QCoreApplication::translate("ColorHistory", "Recent colors"),
        ColorHistory::recent(recentMax));
    add(QCoreApplication::translate("Graph", defName.toUtf8().constData()),
        Graph::paletteColors(defName));
    add(QCoreApplication::translate("Graph", altName.toUtf8().constData()),
        defIsOkabe ? Graph::toriGraphStandardColors() : Graph::okabeItoColors());
    add(QCoreApplication::translate("GraphMiniToolbar", "Grayscale & Basic"),
        { QColor(0x00, 0x00, 0x00), QColor(0x33, 0x41, 0x55), QColor(0x64, 0x74, 0x8B),
          QColor(0x94, 0xA3, 0xB8), QColor(0xFF, 0xFF, 0xFF), QColor(0xDC, 0x26, 0x26),
          QColor(0x1D, 0x4E, 0xD8), QColor(0x15, 0x80, 0x3D) });
    return out;
}

} // namespace CurveStyleOps
