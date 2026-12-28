/***************************************************************************
    File                 : MuParserScript.h
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2009 Knut Franke
    Email (use @ for *)  : Knut.Franke*gmx.net
    Description          : Evaluate mathematical expressions using muParser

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

#ifndef MU_PARSER_SCRIPT_H
#define MU_PARSER_SCRIPT_H

#include "Script.h"
#include "QStringStdString.h"
#include <QtCore/QHash>
#include <QtCore/QMap>
#include <QtCore/QSet>
#include <QtCore/QVector>
#include <muParser.h>
#include <functional>

class QByteArray;
class QDateTime;
class Column;

//! The parser's message in the language of the user interface.
QString formatMuParserError(const mu::ParserError &e);

//! True for a name that stands for a constant or the row / column number when written alone in a
//! formula, also when a column has that name (which then needs the form col("e")).
bool isReservedFormulaName(const QString &ident);

class MuParserScript : public Script
{
    Q_OBJECT

    struct MuException : public mu::Parser::exception_type
    {
        MuException(const QString &x) : mu::Parser::exception_type(toString<mu::string_type>(x)) { }
    };

public:
    MuParserScript(ScriptingEnv *environment, const QString &code, QObject *context = 0,
                   const QString &name = "<input>");

    //! While an object of this class exists, formulas read the cells of `column` through `read`
    //! (false = empty cell). The calculation of a column writes its results after the last row
    //! only, so a formula that refers to the rows above it must get them from there.
    class OwnColumnReader
    {
    public:
        using Read = std::function<bool(int row, double &value)>;
        OwnColumnReader(const Column *column, const Read &read);
        ~OwnColumnReader();

    private:
        friend class MuParserScript;
        Q_DISABLE_COPY(OwnColumnReader)
        const Column *d_column;
        Read d_read;
        const OwnColumnReader *d_previous;
    };

    //! A cell as the number col(), cell() and their variants hand to a formula; false if the cell
    //! is empty or a text that is not a number.
    static bool cellNumber(const Column *column, int row, double &value);
    //! The same for a date/time, month or day that is not in the column yet, and for a text.
    static bool dateTimeNumber(const Column *column, const QDateTime &cell, double &value);
    static bool textNumber(const QString &cell, double &value);

public slots:
    bool compile(bool asFunction = true) override;
    QVariant eval() override;
    bool exec() override { return eval().isValid(); }
    bool setQObject(QObject *value, const char *name) override
    {
        Q_UNUSED(value);
        Q_UNUSED(name);
        return false;
    }
    bool setDouble(double value, const char *name) override;
    bool setInt(int value, const char *name) override
    {
        return setDouble(static_cast<double>(value), name);
    }
    QStringList unsetVariables() const override;

private:
    //! A variable of this name takes the place of the constant (e, E, pi, ...).
    void removeConstant(const QString &name);
    static double formulaCellValue(const Column *column, int row);
    static double *variableFactory(const mu::string_type::value_type *name, void *self);
    static double tableColumnFunction(const mu::string_type::value_type *columnPath);
    static double tableColumn_Function(double columnIndex);
    static double tableColumn__Function(const mu::string_type::value_type *tableName,
                                        double columnIndex);
    static double tableCellFunction(const mu::string_type::value_type *columnPath, double rowIndex);
    static double tableCell_Function(double columnIndex, double rowIndex);
    static double matrixCellFunction(double rowIndex, double columnIndex);
    static double tableColAggPathFunction(const mu::string_type::value_type *columnPath, int kind);
    static double tableColAggIdxFunction(double columnIndex, int kind);
    static double tableColAggCrossFunction(const mu::string_type::value_type *tableName,
                                           double columnIndex, int kind);
    static double tableColMaxPath(const mu::string_type::value_type *p) { return tableColAggPathFunction(p, 0); }
    static double tableColMinPath(const mu::string_type::value_type *p) { return tableColAggPathFunction(p, 1); }
    static double tableColMeanPath(const mu::string_type::value_type *p) { return tableColAggPathFunction(p, 2); }
    static double tableColTotalPath(const mu::string_type::value_type *p) { return tableColAggPathFunction(p, 3); }
    static double tableColStddevPath(const mu::string_type::value_type *p) { return tableColAggPathFunction(p, 4); }
    static double tableColCumsumPath(const mu::string_type::value_type *p) { return tableColAggPathFunction(p, 5); }
    static double tableColDiffPath(const mu::string_type::value_type *p) { return tableColAggPathFunction(p, 6); }
    static double tableColMaxIdx(double idx) { return tableColAggIdxFunction(idx, 0); }
    static double tableColMinIdx(double idx) { return tableColAggIdxFunction(idx, 1); }
    static double tableColMeanIdx(double idx) { return tableColAggIdxFunction(idx, 2); }
    static double tableColTotalIdx(double idx) { return tableColAggIdxFunction(idx, 3); }
    static double tableColStddevIdx(double idx) { return tableColAggIdxFunction(idx, 4); }
    static double tableColCumsumIdx(double idx) { return tableColAggIdxFunction(idx, 5); }
    static double tableColDiffIdx(double idx) { return tableColAggIdxFunction(idx, 6); }
    static double tableColMaxCross(const mu::string_type::value_type *t, double idx) { return tableColAggCrossFunction(t, idx, 0); }
    static double tableColMinCross(const mu::string_type::value_type *t, double idx) { return tableColAggCrossFunction(t, idx, 1); }
    static double tableColMeanCross(const mu::string_type::value_type *t, double idx) { return tableColAggCrossFunction(t, idx, 2); }
    static double tableColTotalCross(const mu::string_type::value_type *t, double idx) { return tableColAggCrossFunction(t, idx, 3); }
    static double tableColStddevCross(const mu::string_type::value_type *t, double idx) { return tableColAggCrossFunction(t, idx, 4); }
    static double tableColCumsumCross(const mu::string_type::value_type *t, double idx) { return tableColAggCrossFunction(t, idx, 5); }
    static double tableColDiffCross(const mu::string_type::value_type *t, double idx) { return tableColAggCrossFunction(t, idx, 6); }

    struct CachedColumnStats
    {
        double maxVal = 0.0;
        double minVal = 0.0;
        double meanVal = 0.0;
        double totalVal = 0.0;
        double stddevVal = 0.0;
        int validCount = 0;
        QVector<double> prefixSum;
        QVector<int> prefixValidCount;
    };
    const CachedColumnStats &cachedColumnStats(const Column *col);
    double evalColumnStat(const Column *col, int kind);

protected:
    Column *resolveColumnPath(const QString &path);
    bool translateLegacyFunctions(QString &input);

private:
    mu::Parser m_parser;
    QMap<QString, double> m_variables;
    double *m_lastSet = nullptr; // the variable setDouble() was last called for
    QByteArray m_lastSetName;
    QSet<QString> m_foundVariables; // made by variableFactory() and not set since
    QHash<const Column *, CachedColumnStats> m_columnStatsCache;

    static MuParserScript *s_currentInstance;
    static const OwnColumnReader *s_ownColumn;
};

#endif // ifndef MU_PARSER_SCRIPT_H
