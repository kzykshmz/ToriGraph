/***************************************************************************
    File                 : importOPJ.h
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2010 Miquel Garriga (gbmiquel*gmail.com)
    Copyright            : (C) 2006-2007 by Ion Vasilief (ion_vasilief*yahoo.fr)
    Copyright            : (C) 2006-2007 by Alex Kargovsky (kargovsky*yumr.phys.msu.su)
    Copyright            : (C) 2006-2007 by Tilman Benkert (thzs*gmx.net)
    Description          : Origin project import class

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
#ifndef IMPORTOPJ_H
#define IMPORTOPJ_H

#include "ApplicationWindow.h"
#include "ImportOPJU.h"
#include <OriginFile.h>
#include <QSet>
#include <QTextCodec>

#include <functional>
#include <utility>
#include <vector>

class Column;

//! Origin project import class
class ImportOPJ
{
public:
    ImportOPJ(ApplicationWindow *app, const QString &filename, const QString &codec);

    bool createProjectTree(const OriginFile &opj);
    bool importTables(const OriginFile &opj);
    bool importGraphs(const OriginFile &opj);
    bool importNotes(const OriginFile &opj);
    bool importSpreadsheet(const OriginFile &opj, const Origin::SpreadSheet &spread);
    int error() { return parse_error; };

    //! What the from / to of an Origin graph axis stand for, from its tick labels alone: Origin
    //! date values (Origin::Date), time values (Origin::Time, a fraction of a day) or plain
    //! numbers. Only for an axis no worksheet column is known for (layerAxisKind).
    static ImportOPJU::OriginAxisValueKind originAxisKind(const Origin::GraphAxis &ax);
    //! The values importSpreadsheet writes for a worksheet column: an Origin::Date column as
    //! value - 2440587 (Date), an Origin::Time column as it is (Time, that time on 1970-01-01),
    //! any other column the plain value. imported: the ToriGraph column it became, if known; one
    //! that is not a DateTime column holds plain values. Without the Origin column, a DateTime
    //! column whose display format has no day, month or year is a Time column.
    static ImportOPJU::OriginAxisValueKind originColumnKind(const Origin::SpreadColumn *column,
                                                            const Column *imported);
    //! The ToriGraph column a curve plots on its X (xAxis) or Y axis, or nullptr.
    using ImportedColumnLookup = std::function<const Column *(const Origin::GraphCurve &, bool)>;
    //! What the from / to of the layer's X (xAxis) or Y axis stand for. The column the layer's
    //! first worksheet curve plots on that axis decides, as for .opju (the curves sit where its
    //! cells are, whatever the tick labels show); the tick label type (originAxisKind) only when
    //! no curve has such a column (function curves, a layer without curves). sheets: the Origin
    //! worksheets under the names curves use without "T_" / "E_" ("Book1", "Book2@2").
    static ImportOPJU::OriginAxisValueKind
    layerAxisKind(const Origin::GraphLayer &layer, bool xAxis,
                  const std::vector<Origin::SpreadSheet> &sheets,
                  const ImportedColumnLookup &importedColumn = ImportedColumnLookup());
    //! The axis's from / to as plot coordinates for values of the given kind, where the curves
    //! put the cells importSpreadsheet writes (ImportOPJU::originAxisValueToPlotCoordinate).
    static std::pair<double, double> axisPlotRange(const Origin::GraphAxis &ax,
                                                   ImportOPJU::OriginAxisValueKind kind);
    //! axisPlotRange for the kind of the tick labels (originAxisKind).
    static std::pair<double, double> axisPlotRange(const Origin::GraphAxis &ax);

private:
    bool setCodec(const QString &codecName);
    QString decodeMbcs(char const *const input) const;
    int translateOrigin2ScidavisLineStyle(int linestyle);
    QString parseOriginText(const QString &str) const;
    QString parseOriginTags(const QString &str) const;
    QString resolveOriginLegendPlaceholders(const QString &str,
                                            const Origin::GraphLayer &layer,
                                            const QVector<int> &curveIdxMap) const;
    int parse_error;
    int xoffset;
    int d_table_visible_count = 0;
    ApplicationWindow *mw;
    QSet<const MyWidget *> d_windows_before; //!< the windows the project had before the import
    QTextCodec *d_codec; // the codec object is owned by Qt, this is actually a weak pointer.
};

#endif // IMPORTOPJ_H
