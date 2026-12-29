/***************************************************************************
    File                 : MuParserScript.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2009 Knut Franke
    Email (use @ for *)  : Knut.Franke*gmx.net
    Description          : Evaluate mathematical expression using muParser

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

// for NAN macro
#define _ISOC99_SOURCE

#include "MuParserScript.h"
#include "MuParserScripting.h"
#include "MyParser.h"
#include "QStringStdString.h"
#include "future/core/column/Column.h"
#include "future/core/datatypes/NumericDateTimeBaseFilter.h"
#include "future/core/datatypes/String2DoubleFilter.h"
#include "Table.h"
#include "Matrix.h"
#include "Folder.h"
#include <cmath>
#include <limits>
#include <math.h>
#include <QtCore/QByteArray>
#include <QtCore/QCoreApplication>
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>
#include <QtCore/QRegExp>

/**
 * \class MuParserScript
 * \brief Evaluate mathematical expressions using muParser
 *
 * Basically, this is an adapter between the standard mu::Parser and the scripting abstraction
 * layer. However, some additional functionality is also provided.
 *
 * The constants pi, Pi and PI as well as e and E are recognized in addition to _pi and _e,
 * respectively. This makes it possible to easily access them without referring to the
 * documentation. For functions, exploratory expression building is supported by interactive
 * lists of available mathematical functions; so redundant names are not needed for them.
 *
 * In addition to basic mathematical functions provided by mu::Parser, several special functions
 * implemented in the GSL are exported. For a complete list, see #muParserScripting::math_functions.
 *
 * Functionality for user-defined variables in expressions optionally supported by muParser is
 * enabled by providing a variable factory (see variableFactory()).
 *
 * Multiple statements separated by semicolon or newline are supported. Because muParser takes
 * newlines to mean "end of expression", they are translated to semicolons before handing the code
 * to muParser. Also, adjacent newlines/semicolons are simplified to a single semicolon, since
 * empty statements are not possible with muParser. Technically speaking, muParser doesn't have
 * statements at all; here, "statement" is referring to expressions which are only evaluated for
 * side effects (namely, assigning values to user-define variables) and whose results are discarded.
 * This is done by defining the semicolon as a low-precedence operator which always returns its
 * right-hand argument. Also, comments are implemented by throwing away any text between a hash
 * mark '#' and a newline during pre-processing in compile().
 *
 * For backwards-compatibility purposes, we need to support table column/cell access functions with
 * variable numbers of (string) arguments as well as overloaded functions accepting either a number
 * or a string; plus (from old QtiPlot versions) the ambiguous syntax col(name) (where name is an
 * unquoted column name, not a muParser expression as one would expect). All of this isn't supported
 * by muParser and has always required more or less extensive hacks on top of it. The approach taken
 * in this implementation is as follows:
 *
 *  - We define the new, muParser-compatible, functions column(), column_(), column__(), cell() and
 *  cell_(). Implemented in tableColumnFunction(), tableColumn_Function(), tableColumn__Function(),
 *  tableCellFunction() and tableCell_Function(), respectively.
 *
 *  - Backwards-compatible functions are implemented as a pre-processing step in compile(), where
 *  anything that looks like a call to a col(), tablecol() or cell() function is scanned for
 *  argument number and types and translated to an equivalent call of a new-style function. In the
 *  case of col(name), name is simply looked up in the current table; if a column of that name
 *  exists, the call is translated to column("name"); else, it's translated to column_(name)
 *  (so name can be a column number or an expression evaluating to a column number).
 *
 * %Note that contrary to previous versions, the internal cell() function takes a column name
 * instead of a column number argument (with legacy calls being translated to cell_() during
 * pre-processing). The idea here is that most of the time, column() and cell() (accepting column
 * names) should be used; usage of column_() and cell_() (accepting a column number) is generally
 * discouraged, since moving columns is now so easy that formulas with column numbers easily break
 * or, worse, silently produce wrong results. Finally, column__() (accepting a table name and a
 * column number) is provided for backwards-compatibility only and highly discouraged, since it
 * means moving columns in one table can mess up formulas in other tables all over the project.
 * While the difference between user-visible and internal signature of cell() may lead to confusion
 * for people reading the source code, this is deemed the lesser evil compared with inconsistent or
 * unclear naming conventions at the user interface.
 */

/**
 * \var MuParserScript::m_parser
 * \brief muParser object doing most of the expression evaluation work
 */

/**
 * \var MuParserScript::m_variables
 * \brief Stores user-visible muParser variables.
 *
 * Variables can be defined either from the C++ side by calling setDouble() or setInt(), or from the
 * muParser side by simply using the variable within an expression (causing muParser to call
 * variableFactory()). In the latter case, variables will evaluate to NaN until assigned a different
 * value within the user-specified expression.
 *
 * While using QHash would provide slightly faster lookups, re-hashing potentially invalidates
 * pointers to values in a hash; so we'd probably have to re-export all variables to muParser with
 * the new memory locations after inserting a new variable. But it's not clear a priori whether it's
 * safe to call mu::Parser::DefineVar() from within variableFactory() (which gets called from
 * muParser's variable handling code), and whether this may lead to muParser re-generating its
 * bytecode (potentially degrading performance). Or maybe a QHash<QByteArray,double*> with explicit
 * memory allocation would be the best solution. Until someone finds the time to do a benchmark and
 * think these issues through, we stick with QMap.
 */

/**
 * \brief MuParserScript instance currently executing eval()
 *
 * All functions exported to muParser need to be static. However, table and matrix access functions
 * need access to the current project and table/matrix (via #Context), so eval() sets this variable
 * before actually evaluating code for the benefit of column(), cell() etc. implementations.
 *
 * \sa tableColumnFunction(), tableColumn_Function(), tableColumn__Function(), tableCellFunction()
 * \sa tableCell_Function(), matrixCellFunction()
 */
MuParserScript *MuParserScript::s_currentInstance = 0;

MuParserScript::MuParserScript(ScriptingEnv *environment, const QString &code, QObject *context,
                               const QString &name)
    : Script(environment, code, context, name)
{
    m_parser.SetVarFactory(variableFactory, this);

    static const auto opChars =
            // standard operator chars as defined in mu::Parser::InitCharSets()
            _T("abcdefghijklmnopqrstuvwxyz")
            "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
            "+-*^/?<>=#!$%&|~'_";

    m_parser.DefineOprtChars(opChars);
    m_parser.DefineInfixOprtChars(opChars);

    // aliases for _pi and _e
    m_parser.DefineConst(_T("pi"), M_PI);
    m_parser.DefineConst(_T("Pi"), M_PI);
    m_parser.DefineConst(_T("PI"), M_PI);
    m_parser.DefineConst(_T("e"), M_E);
    m_parser.DefineConst(_T("E"), M_E);

    // tell parser about mathematical functions
    for (const MuParserScripting::mathFunction *i = MuParserScripting::math_functions; i->name; i++)
        if (i->numargs == 1 && i->fun1 != NULL)
            m_parser.DefineFun(i->name, i->fun1);
        else if (i->numargs == 2 && i->fun2 != NULL)
            m_parser.DefineFun(i->name, i->fun2);
        else if (i->numargs == 3 && i->fun3 != NULL)
            m_parser.DefineFun(i->name, i->fun3);
    m_parser.DefineFun(_T("round"), MuParserScripting::round_var_fn);

    // tell parser about table/matrix access functions
    if (Context && Context->inherits("Table")) {
        m_parser.DefineFun(_T("column"), tableColumnFunction, false);
        m_parser.DefineFun(_T("column_"), tableColumn_Function, false);
        m_parser.DefineFun(_T("column__"), tableColumn__Function, false);
        m_parser.DefineFun(_T("cell"), tableCellFunction);
        m_parser.DefineFun(_T("cell_"), tableCell_Function);
        m_parser.DefineFun(_T("_tg_col_max"), tableColMaxPath, false);
        m_parser.DefineFun(_T("_tg_col_min"), tableColMinPath, false);
        m_parser.DefineFun(_T("_tg_col_mean"), tableColMeanPath, false);
        m_parser.DefineFun(_T("_tg_col_total"), tableColTotalPath, false);
        m_parser.DefineFun(_T("_tg_col_stddev"), tableColStddevPath, false);
        m_parser.DefineFun(_T("_tg_col_cumsum"), tableColCumsumPath, false);
        m_parser.DefineFun(_T("_tg_col_diff"), tableColDiffPath, false);
        m_parser.DefineFun(_T("_tg_col_max_"), tableColMaxIdx, false);
        m_parser.DefineFun(_T("_tg_col_min_"), tableColMinIdx, false);
        m_parser.DefineFun(_T("_tg_col_mean_"), tableColMeanIdx, false);
        m_parser.DefineFun(_T("_tg_col_total_"), tableColTotalIdx, false);
        m_parser.DefineFun(_T("_tg_col_stddev_"), tableColStddevIdx, false);
        m_parser.DefineFun(_T("_tg_col_cumsum_"), tableColCumsumIdx, false);
        m_parser.DefineFun(_T("_tg_col_diff_"), tableColDiffIdx, false);
        m_parser.DefineFun(_T("_tg_col_max__"), tableColMaxCross, false);
        m_parser.DefineFun(_T("_tg_col_min__"), tableColMinCross, false);
        m_parser.DefineFun(_T("_tg_col_mean__"), tableColMeanCross, false);
        m_parser.DefineFun(_T("_tg_col_total__"), tableColTotalCross, false);
        m_parser.DefineFun(_T("_tg_col_stddev__"), tableColStddevCross, false);
        m_parser.DefineFun(_T("_tg_col_cumsum__"), tableColCumsumCross, false);
        m_parser.DefineFun(_T("_tg_col_diff__"), tableColDiffCross, false);
    } else if (Context && Context->inherits("Matrix"))
        m_parser.DefineFun(_T("cell"), matrixCellFunction);
}

/**
 * \brief muParser callback for registering user-defined variables
 *
 * When encountering an unknown variable within an expression, this function gets called.
 * Memory for the variable is allocated in m_variables and a pointer to the memory location
 * is returned to muParser. New variables are initialized with NaN.
 */
double *MuParserScript::variableFactory(const mu::string_type::value_type *name, void *self)
{
    MuParserScript *me = static_cast<MuParserScript *>(self);
    me->m_foundVariables.insert(QStringFromString(name));
    return me->m_variables.insert(QStringFromString(name), NAN).operator->();
}

QStringList MuParserScript::unsetVariables() const
{
    QStringList names;
    for (const QString &name : m_foundVariables) {
        const QRegularExpression assigned(QStringLiteral("\\b") + QRegularExpression::escape(name)
                                          + QStringLiteral("\\s*=(?!=)"));
        if (!Code.contains(assigned))
            names << name;
    }
    names.sort();
    return names;
}

void MuParserScript::removeConstant(const QString &name)
{
    mu::valmap_type constants = m_parser.GetConst();
    if (!constants.erase(toString<mu::string_type>(name)))
        return;
    m_parser.ClearConst();
    for (const auto &constant : constants)
        m_parser.DefineConst(constant.first, constant.second);
}

/**
 * \brief Set a (local, double-valued) variable.
 *
 * Other kinds of variables are not supported (integers are converted to doubles).
 *
 * \sa m_variables
 */
bool MuParserScript::setDouble(double value, const char *name)
{
    // A fit sets the same variable for every point: skip the search by name. (The values of a
    // QMap stay where they are when others are added.)
    if (m_lastSet && m_lastSetName == name) {
        *m_lastSet = value;
        return true;
    }
    QString baName(name);
    auto entry = m_variables.find(baName);
    if (entry == m_variables.end()) {
        // variable is not known yet
        entry = m_variables.insert(baName, value);
        try {
            removeConstant(baName);
            m_parser.DefineVar(toString<mu::string_type>(baName).c_str(), entry.operator->());
        } catch (mu::ParserError &e) {
            m_variables.erase(entry);
            emit_error(QStringFromString(e.GetMsg()), 0);
            return false;
        }
    } else
        // variable is known and only needs to be updated
        *entry = value;
    m_foundVariables.remove(baName);
    m_lastSet = entry.operator->();
    m_lastSetName = name;
    return true;
}

const MuParserScript::OwnColumnReader *MuParserScript::s_ownColumn = nullptr;

MuParserScript::OwnColumnReader::OwnColumnReader(const Column *column, const Read &read)
    : d_column(column), d_read(read), d_previous(s_ownColumn)
{
    s_ownColumn = this;
}

MuParserScript::OwnColumnReader::~OwnColumnReader()
{
    s_ownColumn = d_previous;
}

bool MuParserScript::dateTimeNumber(const Column *column, const QDateTime &cell, double &value)
{
    if (!cell.isValid())
        return false;
    switch (column->columnMode()) {
    case SciDAVis::ColumnMode::Month:
        value = cell.date().month();
        return true;
    case SciDAVis::ColumnMode::Day:
        value = cell.date().dayOfWeek();
        return true;
    default:
        break;
    }
    const NumericDateTimeBaseFilter *base = column->numericDateTimeBaseFilter();
    if (!base)
        return false;
    value = base->offsetToDouble(cell);
    return true;
}

bool MuParserScript::textNumber(const QString &cell, double &value)
{
    return String2DoubleFilter().toDouble(cell.trimmed(), value);
}

//! The number is converted like the column type conversion to Numeric: a date/time as its offset
//! from the column's numeric base (days since 1970-01-01 00:00 by default), a month as its number
//! (January = 1), a day of the week as its number (Monday = 1), a text as the number it spells.
bool MuParserScript::cellNumber(const Column *column, int row, double &value)
{
    if (column->isInvalid(row))
        return false;
    switch (column->columnMode()) {
    case SciDAVis::ColumnMode::DateTime:
    case SciDAVis::ColumnMode::Month:
    case SciDAVis::ColumnMode::Day:
        return dateTimeNumber(column, column->dateTimeAt(row), value);
    case SciDAVis::ColumnMode::Text:
        return textNumber(column->textAt(row), value);
    case SciDAVis::ColumnMode::Numeric:
        break;
    }
    value = column->valueAt(row);
    return true;
}

//! cellNumber() for the formula functions: a cell without a number makes the formula's result empty
//! (EmptySourceError) instead of 0.
double MuParserScript::formulaCellValue(const Column *column, int row)
{
    double value = 0.0;
    const bool filled = (s_ownColumn && s_ownColumn->d_column == column)
            ? s_ownColumn->d_read(row, value)
            : cellNumber(column, row, value);
    if (!filled)
        throw new EmptySourceError();
    return value;
}

/**
 * \brief Implements column() function for tables.
 *
 * \arg \c columnPath Path to the column to read data from. See resolveColumnPath().
 *
 * The row to read from is determined by the muParser variable "i" set during iteration of a column
 * formula. For explicitly specifying the row, use cell() instead.
 *
 * \sa tableCellFunction()
 */
namespace {
bool safeMuOneBasedIndex(double v, int &zeroBasedOut)
{
    if (!std::isfinite(v) || v < 0.5 || v > double(std::numeric_limits<int>::max() - 1))
        return false;
    zeroBasedOut = qRound(v) - 1;
    return zeroBasedOut >= 0;
}
} // namespace

double MuParserScript::tableColumnFunction(const mu::string_type::value_type *columnPath)
{
    Column *column = s_currentInstance->resolveColumnPath(QStringFromString(columnPath));
    if (!column)
        return NAN; // failsafe, shouldn't happen
    int row = -1;
    if (!safeMuOneBasedIndex(s_currentInstance->m_variables["i"], row))
        throw new EmptySourceError();
    return formulaCellValue(column, row);
}

/**
 * \brief Implements column_() function for tables.
 *
 * \arg \c columnIndex 1-based index of the column to read data from.
 *
 * It is preferable to use column() instead of this function where possible, because referring to
 * columns via index silently breaks when moving columns.
 *
 * The row to read from is determined by the muParser variable "i" set during iteration of a column
 * formula. For explicitly specifying the row, use cell_() instead.
 *
 * \sa tableCell_Function()
 */
double MuParserScript::tableColumn_Function(double columnIndex)
{
    Table *thisTable = qobject_cast<Table *>(s_currentInstance->Context);
    if (!thisTable)
        // improving the error message would break translations
        // TODO: change col() to column() for next minor release
        throw MuException(tr("col() works only on tables!"));
    int colIdx = -1;
    Column *column = safeMuOneBasedIndex(columnIndex, colIdx)
            ? thisTable->d_future_table->column(colIdx)
            : nullptr;
    if (!column)
        throw MuException(tr("There's no column %1 in table %2!")
                                  .arg(columnIndex)
                                  .arg(thisTable->objectName()));
    int row = -1;
    if (!safeMuOneBasedIndex(s_currentInstance->m_variables["i"], row))
        throw new EmptySourceError();
    return formulaCellValue(column, row);
}

/**
 * \brief Implements column__() function for tables.
 *
 * \arg \c tableName Name of table to read data from, which can be anywhere in the project.
 * \arg \c columnIndex 1-based index of column to read data from.
 *
 * This function exists so that we can implement a fully backwards-compatible tablecol() function
 * in compile(). Using it in new projects is highly discouraged, because there's a high risk of
 * messing up column formulas all over the project by simply moving a column.
 *
 * The row to read from is determined by the muParser variable "i" set during iteration of a column
 * formula. It was never possible to explicitly specify the row when referencing external tables,
 * so this is not implemented for the discouraged version. However, see tableCellFunction() for how
 * to get a specific cell with the column specified by name.
 */
static QString unescapeLegacyTableArg(const QString &s)
{
    QString out;
    out.reserve(s.size());
    for (int i = 0; i < s.size(); ++i) {
        const QChar ch = s.at(i);
        if (ch == QLatin1Char('\\') && i + 1 < s.size()) {
            const QChar next = s.at(i + 1);
            if (next == QLatin1Char('\\') || next == QLatin1Char('/')
                || next == QLatin1Char('"')) {
                out.append(next);
                ++i;
                continue;
            }
        }
        out.append(ch);
    }
    return out;
}

double MuParserScript::tableColumn__Function(const mu::string_type::value_type *tableName,
                                             double columnIndex)
{
    Table *thisTable = qobject_cast<Table *>(s_currentInstance->Context);
    if (!thisTable)
        // improving the error message would break translations
        // TODO: change tablecol() to column() for next minor release
        throw MuException(tr("tablecol() works only on tables!"));
    Table *targetTable = nullptr;
    if (thisTable->folder() && thisTable->folder()->rootFolder()) {
        Folder *root = thisTable->folder()->rootFolder();
        const QString rawTbl = QStringFromString(tableName);
        targetTable = root->table(rawTbl, true);
        if (!targetTable) {
            const QString decoded = unescapeLegacyTableArg(rawTbl);
            if (decoded != rawTbl)
                targetTable = root->table(decoded, true);
        }
    }
    if (!targetTable)
        throw MuException(tr("Couldn't find a table named %1.").arg(tableName));
    int colIdx = -1;
    Column *column = safeMuOneBasedIndex(columnIndex, colIdx)
            ? targetTable->d_future_table->column(colIdx)
            : nullptr;
    if (!column)
        throw MuException(
                tr("There's no column %1 in table %2!").arg(columnIndex).arg(tableName));
    int row = -1;
    if (!safeMuOneBasedIndex(s_currentInstance->m_variables["i"], row))
        throw new EmptySourceError();
    return formulaCellValue(column, row);
}

/**
 * \brief Implements cell() function for tables.
 *
 * \arg \c columnPath Path to the column to read data from. See resolveColumnPath().
 * \arg \c rowIndex 1-based index of the row to read data from.
 *
 * \sa tableColumnFunction()
 */
double MuParserScript::tableCellFunction(const mu::string_type::value_type *columnPath,
                                         double rowIndex)
{
    Column *column = s_currentInstance->resolveColumnPath(QStringFromString(columnPath));
    if (!column)
        return NAN; // failsafe, shouldn't happen
    int row = -1;
    if (!safeMuOneBasedIndex(rowIndex, row))
        throw new EmptySourceError();
    return formulaCellValue(column, row);
}

/**
 * \brief Implements cell_() function for tables.
 *
 * \arg \c columnIndex 1-based index of column to read data from.
 * \arg \c rowIndex 1-based index of row to read data from.
 *
 * It is preferable to use cell() instead of this function where possible, because referring to
 * columns via index silently breaks when moving columns.
 *
 * \sa tableColumn_Function()
 */
double MuParserScript::tableCell_Function(double columnIndex, double rowIndex)
{
    Table *thisTable = qobject_cast<Table *>(s_currentInstance->Context);
    if (!thisTable)
        throw MuException(tr("cell() works only on tables and matrices!"));
    int colIdx = -1;
    Column *column = safeMuOneBasedIndex(columnIndex, colIdx)
            ? thisTable->d_future_table->column(colIdx)
            : nullptr;
    if (!column)
        throw MuException(tr("There's no column %1 in table %2!")
                                  .arg(columnIndex)
                                  .arg(thisTable->objectName()));
    int row = -1;
    if (!safeMuOneBasedIndex(rowIndex, row))
        throw new EmptySourceError();
    return formulaCellValue(column, row);
}

/**
 * \brief Implements cell() function for matrices.
 *
 * \arg \c rowIndex 1-based index of row to read data from.
 * \arg \c columnIndex 1-based index of column to read data from.
 */
double MuParserScript::matrixCellFunction(double rowIndex, double columnIndex)
{
    Matrix *thisMatrix = qobject_cast<Matrix *>(s_currentInstance->Context);
    if (!thisMatrix)
        throw MuException(tr("cell() works only on tables and matrices!"));
    int row = -1;
    int column = -1;
    if (!safeMuOneBasedIndex(rowIndex, row) || row >= thisMatrix->numRows())
        throw MuException(tr("There's no row %1 in matrix %2!")
                                  .arg(rowIndex)
                                  .arg(thisMatrix->objectName()));
    if (!safeMuOneBasedIndex(columnIndex, column) || column >= thisMatrix->numCols())
        throw MuException(tr("There's no column %1 in matrix %2!")
                                  .arg(columnIndex)
                                  .arg(thisMatrix->objectName()));
    return thisMatrix->cell(row, column);
}

const MuParserScript::CachedColumnStats &MuParserScript::cachedColumnStats(const Column *col)
{
    auto it = m_columnStatsCache.find(col);
    if (it != m_columnStatsCache.end())
        return it.value();

    CachedColumnStats st;
    const int nRows = col ? col->rowCount() : 0;
    st.prefixSum.resize(nRows);
    st.prefixValidCount.resize(nRows);

    double sum = 0.0;
    double mean = 0.0;
    double m2 = 0.0;
    double mn = std::numeric_limits<double>::infinity();
    double mx = -std::numeric_limits<double>::infinity();
    int valid = 0;

    for (int r = 0; r < nRows; ++r) {
        bool okVal = false;
        double v = 0.0;
        try {
            v = formulaCellValue(col, r);
            okVal = std::isfinite(v);
        } catch (EmptySourceError *e) {
            delete e;
            okVal = false;
        }
        if (okVal) {
            ++valid;
            sum += v;
            if (v < mn)
                mn = v;
            if (v > mx)
                mx = v;
            const double delta = v - mean;
            mean += delta / double(valid);
            m2 += delta * (v - mean);
        }
        st.prefixSum[r] = sum;
        st.prefixValidCount[r] = valid;
    }

    st.validCount = valid;
    st.totalVal = sum;
    st.meanVal = valid > 0 ? mean : NAN;
    st.minVal = valid > 0 ? mn : NAN;
    st.maxVal = valid > 0 ? mx : NAN;
    st.stddevVal = valid >= 2 ? std::sqrt(m2 / double(valid - 1)) : NAN;

    return m_columnStatsCache.insert(col, st).value();
}

double MuParserScript::evalColumnStat(const Column *col, int kind)
{
    if (!col)
        throw new EmptySourceError();
    if (kind == 6) { // diff
        int row = -1;
        if (!safeMuOneBasedIndex(m_variables.value(QStringLiteral("i"), 1.0), row))
            throw new EmptySourceError();
        if (row <= 0 || row >= col->rowCount())
            throw new EmptySourceError();
        return formulaCellValue(col, row) - formulaCellValue(col, row - 1);
    }

    const CachedColumnStats &st = cachedColumnStats(col);
    if (kind == 5) { // cumsum
        int row = -1;
        if (!safeMuOneBasedIndex(m_variables.value(QStringLiteral("i"), 1.0), row))
            throw new EmptySourceError();
        if (row < 0 || st.prefixSum.isEmpty())
            throw new EmptySourceError();
        const int clamped = qMin(row, st.prefixSum.size() - 1);
        if (st.prefixValidCount.at(clamped) == 0)
            throw new EmptySourceError();
        return st.prefixSum.at(clamped);
    }

    if (st.validCount == 0)
        throw new EmptySourceError();
    switch (kind) {
    case 0:
        return st.maxVal;
    case 1:
        return st.minVal;
    case 2:
        return st.meanVal;
    case 3:
        return st.totalVal;
    case 4:
        if (st.validCount < 2)
            throw new EmptySourceError();
        return st.stddevVal;
    default:
        return NAN;
    }
}

double MuParserScript::tableColAggPathFunction(const mu::string_type::value_type *columnPath,
                                               int kind)
{
    Column *column = s_currentInstance->resolveColumnPath(QStringFromString(columnPath));
    if (!column)
        throw new EmptySourceError();
    return s_currentInstance->evalColumnStat(column, kind);
}

double MuParserScript::tableColAggIdxFunction(double columnIndex, int kind)
{
    Table *thisTable = qobject_cast<Table *>(s_currentInstance->Context);
    if (!thisTable)
        throw MuException(tr("col() works only on tables!"));
    int colIdx = -1;
    Column *column = safeMuOneBasedIndex(columnIndex, colIdx)
            ? thisTable->d_future_table->column(colIdx)
            : nullptr;
    if (!column)
        throw MuException(tr("There's no column %1 in table %2!")
                                  .arg(columnIndex)
                                  .arg(thisTable->objectName()));
    return s_currentInstance->evalColumnStat(column, kind);
}

double MuParserScript::tableColAggCrossFunction(const mu::string_type::value_type *tableName,
                                                double columnIndex, int kind)
{
    Table *thisTable = qobject_cast<Table *>(s_currentInstance->Context);
    if (!thisTable)
        throw MuException(tr("tablecol() works only on tables!"));
    Table *targetTable = nullptr;
    if (thisTable->folder() && thisTable->folder()->rootFolder()) {
        Folder *root = thisTable->folder()->rootFolder();
        const QString rawTbl = QStringFromString(tableName);
        targetTable = root->table(rawTbl, true);
        if (!targetTable) {
            const QString decoded = unescapeLegacyTableArg(rawTbl);
            if (decoded != rawTbl)
                targetTable = root->table(decoded, true);
        }
    }
    if (!targetTable)
        throw MuException(tr("Couldn't find a table named %1.").arg(tableName));
    int colIdx = -1;
    Column *column = safeMuOneBasedIndex(columnIndex, colIdx)
            ? targetTable->d_future_table->column(colIdx)
            : nullptr;
    if (!column)
        throw MuException(tr("There's no column %1 in table %2!")
                                  .arg(columnIndex)
                                  .arg(tableName));
    return s_currentInstance->evalColumnStat(column, kind);
}

/**
 * \brief Look up the column specified by path.
 *
 * Path can be either relative to the current context (e.g., simply the name of a column in the
 * current table) or absolute (relative to the project root). For backwards compatibility, also
 * "table/column" is supported, where "table" is searched for anywhere in the project. This
 * shouldn't be used in new projects though, since it will be problematic once we drop the
 * requirement of project-wide unique table names.
 *
 * Also, it's possible to escape /'s in the path using \\. Column and folder names can already
 * contain slashes and table names will follow in a future release.
 */
Column *MuParserScript::resolveColumnPath(const QString &path)
{
    Column *result = 0;

    // Split path into components.
    // While escape handling would be possible using a regular expression, it would require
    // lookbehind assertions, which are currently not supported by QRegExp. Thus, we can't simply
    // use QString::split() and have to explicitly loop over the characters in path.
    QStringList pathComponents;
    QString current;
    for (int i = 0; i < path.size(); ++i)
        switch (path.at(i).toLatin1()) {
        case '/':
            pathComponents << current;
            current.clear();
            break;
        case '\\':
            if (i + 1 < path.size())
                current.append(path.at(++i));
            break;
        default:
            current.append(path.at(i));
            break;
        }
    QString columnName = current;

    Table *table = 0;
    if (pathComponents.isEmpty()) {
        // only column name specified, read from this table
        table = qobject_cast<Table *>(Context);
        if (!table)
            throw MuException(tr("Accessing table values is not (yet) supported in this context."));
    } else {
        // look up the table containing the column
        MyWidget *myContext = qobject_cast<MyWidget *>(Context);
        if (!myContext)
            throw MuException(tr("Accessing table values is not (yet) supported in this context."));
        QString tableName = pathComponents.takeLast();
        Folder *ctxFolder = myContext->folder();
        if (!ctxFolder)
            throw MuException(tr("Couldn't find a table named %1.")
                                      .arg(pathComponents.isEmpty()
                                                   ? tableName
                                                   : (pathComponents.join("/") + "/" + tableName)));
        if (pathComponents.isEmpty())
            // needed for backwards compatibility, but will be problematic once we drop the
            // requirement of project-wide unique object names
            table = ctxFolder->rootFolder() ? ctxFolder->rootFolder()->table(tableName, true)
                                            : nullptr;
        else {
            Folder *folder = nullptr;
            if (pathComponents.at(0).isEmpty())
                // absolute path
                folder = ctxFolder->rootFolder();
            else if (pathComponents.at(0) == "..")
                // relative path
                folder = ctxFolder;
            else
                // invalid path
                throw MuException(tr("Couldn't find a table named %1.")
                                          .arg(pathComponents.join("/") + "/" + tableName));
            if (!folder)
                throw MuException(tr("Couldn't find a table named %1.")
                                          .arg(pathComponents.join("/") + "/" + tableName));
            pathComponents.removeFirst();
            foreach (QString f, pathComponents) {
                if (f == "..")
                    folder = qobject_cast<Folder *>(folder->parent());
                else
                    folder = folder->findSubfolder(f);
                if (!folder)
                    throw MuException(tr("Couldn't find a table named %1.")
                                              .arg(pathComponents.join("/") + "/" + tableName));
            }
            table = folder->table(tableName);
        }
        if (!table)
            throw MuException(tr("Couldn't find a table named %1.")
                                      .arg(pathComponents.join("/") + "/" + tableName));
    }

    // finally, look up the column in the table
    result = table->d_future_table->column(columnName, false);
    if (!result)
        throw MuException(tr("There's no column named %1 in table %2!")
                                  .arg(columnName)
                                  .arg(table->d_future_table->path()));

    return result;
}

/**
 * \brief Do in-place translation of overloaded functions.
 *
 * Recursively replaces:
 * - col("name") with column("name")
 * - col(arg) with column("arg") if the current table contains a column named "arg" and
 *   with column_(arg) otherwise
 * - col("name", row) with cell("name", row)
 * - col(arg, row) with cell("arg", row) if the current table contains a column named "arg" and
 *   with cell_(arg, row) otherwise
 * - tablecol("tableName", "columnName") with column("tableName/columnName")
 * - tablecol("tableName", columnIndex) with column__("tableName", columnIndex)
 * - cell(columnIndex, rowIndex) with cell_(columnIndex, rowIndex)
 *
 * Also escapes occurences of / in table/column names, so that legacy formulas work with the path
 * argument of the new column() and cell() functions (see resolveColumnPath()).
 */
namespace {

constexpr int kMaxFormulaRewriteDepth = 64;
thread_local int g_formulaRewriteDepth = 0;

struct FormulaRewriteDepthGuard
{
    bool ok = false;
    FormulaRewriteDepthGuard()
    {
        if (g_formulaRewriteDepth < kMaxFormulaRewriteDepth) {
            ++g_formulaRewriteDepth;
            ok = true;
        }
    }
    ~FormulaRewriteDepthGuard()
    {
        if (ok)
            --g_formulaRewriteDepth;
    }
};

int skipQuotedString(const QString &s, int quotePos)
{
    int i = quotePos + 1;
    while (i < s.size()) {
        if (s.at(i) == QLatin1Char('\\') && i + 1 < s.size()) {
            i += 2;
            continue;
        }
        if (s.at(i++) == QLatin1Char('"'))
            break;
    }
    return i;
}

int findMatchingBracket(const QString &s, int openPos, QChar openCh, QChar closeCh)
{
    int depth = 1;
    int i = openPos + 1;
    while (i < s.size() && depth > 0) {
        const QChar c = s.at(i);
        if (c == QLatin1Char('"')) {
            i = skipQuotedString(s, i);
            continue;
        }
        if (c == openCh)
            ++depth;
        else if (c == closeCh) {
            if (--depth == 0)
                return i;
        }
        ++i;
    }
    return -1;
}

QStringList splitTopLevelArgs(const QString &inner)
{
    QStringList out;
    int depthParen = 0;
    int depthBracket = 0;
    int start = 0;
    int i = 0;
    while (i < inner.size()) {
        const QChar c = inner.at(i);
        if (c == QLatin1Char('"')) {
            i = skipQuotedString(inner, i);
            continue;
        }
        if (c == QLatin1Char('('))
            ++depthParen;
        else if (c == QLatin1Char(')') && depthParen > 0)
            --depthParen;
        else if (c == QLatin1Char('['))
            ++depthBracket;
        else if (c == QLatin1Char(']') && depthBracket > 0)
            --depthBracket;
        else if (c == QLatin1Char(',') && depthParen == 0 && depthBracket == 0) {
            out << inner.mid(start, i - start).trimmed();
            start = i + 1;
        }
        ++i;
    }
    out << inner.mid(start).trimmed();
    return out;
}

//! Whether `expr` ends where an operand must follow: after an operator, a comma or a bracket.
bool endsWithinExpression(const QString &expr)
{
    int end = expr.size();
    while (end > 0 && expr.at(end - 1).isSpace())
        --end;
    return end > 0 && QStringLiteral("+-*/^=<>&|?:!,([").contains(expr.at(end - 1));
}

QString stripCommentsAndSimplify(const QString &raw)
{
    QString out;
    out.reserve(raw.size());
    const int n = raw.size();
    int i = 0;
    // Set by a line end or ';' and written before the next expression only: a comment after it
    // ("A*2\n# note") must not leave a separator with nothing behind it.
    bool separatorPending = false;
    bool semicolonPending = false;
    int openBrackets = 0;
    auto writeSeparator = [&]() {
        if (!separatorPending)
            return;
        // A line end inside an expression, "if(A>1,\n A,\n B\n)", "A +\n B" or "(A\n + B)",
        // continues it.
        const bool continued = !semicolonPending
                && (endsWithinExpression(out) || QStringLiteral("),]").contains(raw.at(i))
                    || (openBrackets > 0
                        && QStringLiteral("+-*/^=<>&|?:").contains(raw.at(i))));
        out.append(continued ? QStringLiteral(" ") : QStringLiteral(", "));
        separatorPending = semicolonPending = false;
    };
    while (i < n) {
        const QChar c = raw.at(i);
        if (c == QLatin1Char('"')) {
            writeSeparator();
            const int end = skipQuotedString(raw, i);
            out.append(raw.midRef(i, end - i));
            i = end;
            continue;
        }
        if (c == QLatin1Char('#')) {
            while (i < n && raw.at(i) != QLatin1Char('\n'))
                ++i;
            continue;
        }
        if (c == QLatin1Char(';') || c == QLatin1Char('\n')) {
            while (i < n && (raw.at(i) == QLatin1Char(';') || raw.at(i) == QLatin1Char('\n')
                             || raw.at(i).isSpace())) {
                semicolonPending = semicolonPending || raw.at(i) == QLatin1Char(';');
                ++i;
            }
            separatorPending = !out.isEmpty();
            continue;
        }
        writeSeparator();
        if (c == QLatin1Char('*') && i + 1 < n && raw.at(i + 1) == QLatin1Char('*')) {
            out.append(QLatin1Char('^'));
            i += 2;
            continue;
        }
        if (c == QLatin1Char('('))
            ++openBrackets;
        else if (c == QLatin1Char(')'))
            --openBrackets;
        out.append(c);
        ++i;
    }
    return out.trimmed();
}

bool rewriteIfCalls(QString &expr)
{
    FormulaRewriteDepthGuard depthGuard;
    if (!depthGuard.ok)
        throw mu::Parser::exception_type(toString<mu::string_type>(
                MuParserScript::tr("Formula nesting depth limit exceeded.")));
    const int n = expr.size();
    Q_UNUSED(n);
    int i = 0;
    while (i < expr.size()) {
        const QChar c = expr.at(i);
        if (c == QLatin1Char('"')) {
            i = skipQuotedString(expr, i);
            continue;
        }
        if (c.isLetter() || c == QLatin1Char('_')) {
            const int start = i++;
            while (i < expr.size()
                   && (expr.at(i).isLetterOrNumber() || expr.at(i) == QLatin1Char('_')))
                ++i;
            if (expr.midRef(start, i - start) == QLatin1String("if")) {
                int open = i;
                while (open < expr.size() && expr.at(open).isSpace())
                    ++open;
                if (open < expr.size() && expr.at(open) == QLatin1Char('(')) {
                    const int close = findMatchingBracket(expr, open, QLatin1Char('('),
                                                          QLatin1Char(')'));
                    if (close < 0)
                        return false;
                    QString inner = expr.mid(open + 1, close - open - 1);
                    if (!rewriteIfCalls(inner))
                        return false;
                    const QStringList args = splitTopLevelArgs(inner);
                    if (args.size() == 3) {
                        const QString rep = QStringLiteral("((%1)?(%2):(%3))")
                                                    .arg(args.at(0), args.at(1), args.at(2));
                        expr.replace(start, close - start + 1, rep);
                        i = start + rep.size();
                        continue;
                    }
                }
            }
            continue;
        }
        ++i;
    }
    return true;
}

bool rewriteOriginSubscriptsAndWcol(QString &expr, Table *table)
{
    FormulaRewriteDepthGuard depthGuard;
    if (!depthGuard.ok)
        throw mu::Parser::exception_type(toString<mu::string_type>(
                MuParserScript::tr("Formula nesting depth limit exceeded.")));
    int i = 0;
    while (i < expr.size()) {
        const QChar c = expr.at(i);
        if (c == QLatin1Char('"')) {
            i = skipQuotedString(expr, i);
            continue;
        }
        if (c.isLetter() || c == QLatin1Char('_')) {
            const int start = i++;
            while (i < expr.size()
                   && (expr.at(i).isLetterOrNumber() || expr.at(i) == QLatin1Char('_')))
                ++i;
            const QString ident = expr.mid(start, i - start);
            int look = i;
            while (look < expr.size() && expr.at(look).isSpace())
                ++look;
            if (look < expr.size() && expr.at(look) == QLatin1Char('(')) {
                if (ident == QLatin1String("col") || ident == QLatin1String("column")
                    || ident == QLatin1String("wcol")) {
                    const int closeP =
                            findMatchingBracket(expr, look, QLatin1Char('('), QLatin1Char(')'));
                    if (closeP < 0)
                        return false;
                    int afterP = closeP + 1;
                    while (afterP < expr.size() && expr.at(afterP).isSpace())
                        ++afterP;
                    if (afterP < expr.size() && expr.at(afterP) == QLatin1Char('[')) {
                        const int closeB = findMatchingBracket(expr, afterP, QLatin1Char('['),
                                                               QLatin1Char(']'));
                        if (closeB < 0)
                            return false;
                        QString innerArg = expr.mid(look + 1, closeP - look - 1).trimmed();
                        QString rowArg = expr.mid(afterP + 1, closeB - afterP - 1).trimmed();
                        if (!rewriteOriginSubscriptsAndWcol(rowArg, table))
                            return false;
                        QString rep;
                        if (ident == QLatin1String("col"))
                            rep = QStringLiteral("col(%1, %2)").arg(innerArg, rowArg);
                        else if (ident == QLatin1String("column"))
                            rep = QStringLiteral("cell(%1, %2)").arg(innerArg, rowArg);
                        else
                            rep = QStringLiteral("cell_(%1, %2)").arg(innerArg, rowArg);
                        expr.replace(start, closeB - start + 1, rep);
                        i = start + rep.size();
                        continue;
                    }
                    if (ident == QLatin1String("wcol")) {
                        QString innerArg = expr.mid(look + 1, closeP - look - 1).trimmed();
                        if (!rewriteOriginSubscriptsAndWcol(innerArg, table))
                            return false;
                        const QString rep = QStringLiteral("column_(%1)").arg(innerArg);
                        expr.replace(start, closeP - start + 1, rep);
                        i = start + rep.size();
                        continue;
                    }
                }
            } else if (look < expr.size() && expr.at(look) == QLatin1Char('[')
                       && ident != QLatin1String("i") && ident != QLatin1String("j")
                       && table && table->d_future_table
                       && table->d_future_table->column(ident, false)) {
                const int closeB =
                        findMatchingBracket(expr, look, QLatin1Char('['), QLatin1Char(']'));
                if (closeB < 0)
                    return false;
                QString rowArg = expr.mid(look + 1, closeB - look - 1).trimmed();
                if (!rewriteOriginSubscriptsAndWcol(rowArg, table))
                    return false;
                QString colLit = ident;
                colLit.replace(QLatin1String("\\"), QLatin1String("\\\\"));
                colLit.replace(QLatin1String("\""), QLatin1String("\\\""));
                const QString rep = QStringLiteral("col(\"%1\", %2)").arg(colLit, rowArg);
                expr.replace(start, closeB - start + 1, rep);
                i = start + rep.size();
                continue;
            }
            continue;
        }
        ++i;
    }
    return true;
}

QString escapeColumnPathSegment(const QString &raw)
{
    QString esc = raw;
    esc.replace(QLatin1Char('\\'), QLatin1String("\\\\"));
    esc.replace(QLatin1Char('/'), QLatin1String("\\/"));
    esc.replace(QLatin1Char('"'), QLatin1String("\\\""));
    return esc;
}

QString unescapeQuotedInner(const QString &inner)
{
    QString out;
    out.reserve(inner.size());
    for (int k = 0; k < inner.size(); ++k) {
        if (inner.at(k) == QLatin1Char('\\') && k + 1 < inner.size()) {
            const QChar next = inner.at(k + 1);
            if (next == QLatin1Char('"') || next == QLatin1Char('\\')
                || next == QLatin1Char('/')) {
                out.append(next);
                ++k;
                continue;
            }
        }
        out.append(inner.at(k));
    }
    return out;
}

QString escapeQuotedInner(const QString &inner, bool escapeSlash)
{
    QString out;
    out.reserve(inner.size() + 4);
    for (int k = 0; k < inner.size(); ++k) {
        const QChar ch = inner.at(k);
        if (ch == QLatin1Char('\\')) {
            if (k + 1 < inner.size()) {
                const QChar next = inner.at(k + 1);
                if (next == QLatin1Char('"') || next == QLatin1Char('\\')
                    || next == QLatin1Char('/')) {
                    out.append(QLatin1Char('\\'));
                    out.append(next);
                    ++k;
                    continue;
                }
            }
            out.append(QLatin1String("\\\\"));
            continue;
        }
        if (ch == QLatin1Char('/') && escapeSlash) {
            out.append(QLatin1String("\\/"));
            continue;
        }
        if (ch == QLatin1Char('"')) {
            out.append(QLatin1String("\\\""));
            continue;
        }
        out.append(ch);
    }
    return out;
}

QString normalizeQuotedColumnArg(const QString &rawArg, Table *table)
{
    if (rawArg.size() < 2 || !rawArg.startsWith(QLatin1Char('"'))
        || !rawArg.endsWith(QLatin1Char('"'))) {
        return rawArg;
    }
    const QString inner = rawArg.mid(1, rawArg.size() - 2);
    const QString unquoted = unescapeQuotedInner(inner);
    const bool isCurrentCol = !unquoted.contains(QLatin1Char('/'))
            || (table && table->d_future_table && table->d_future_table->column(unquoted, false));
    if (!isCurrentCol)
        return rawArg;
    return QLatin1Char('"') + escapeQuotedInner(inner, true) + QLatin1Char('"');
}

bool rewriteOneArgAggregates(QString &expr, Table *table)
{
    FormulaRewriteDepthGuard depthGuard;
    if (!depthGuard.ok)
        throw mu::Parser::exception_type(toString<mu::string_type>(
                MuParserScript::tr("Formula nesting depth limit exceeded.")));
    static const QHash<QString, QString> kAggMap = {
        { QStringLiteral("max"), QStringLiteral("_tg_col_max") },
        { QStringLiteral("min"), QStringLiteral("_tg_col_min") },
        { QStringLiteral("mean"), QStringLiteral("_tg_col_mean") },
        { QStringLiteral("avg"), QStringLiteral("_tg_col_mean") },
        { QStringLiteral("total"), QStringLiteral("_tg_col_total") },
        { QStringLiteral("stddev"), QStringLiteral("_tg_col_stddev") },
        { QStringLiteral("sum"), QStringLiteral("_tg_col_cumsum") },
        { QStringLiteral("cumsum"), QStringLiteral("_tg_col_cumsum") },
        { QStringLiteral("diff"), QStringLiteral("_tg_col_diff") }
    };

    auto unwrapCall = [](const QString &s, const QLatin1String &fn, QString &outInner) -> bool {
        if (!s.startsWith(fn))
            return false;
        const int openPos = fn.size();
        if (openPos >= s.size() || s.at(openPos) != QLatin1Char('('))
            return false;
        if (findMatchingBracket(s, openPos, QLatin1Char('('), QLatin1Char(')')) != s.size() - 1)
            return false;
        outInner = s.mid(openPos + 1, s.size() - openPos - 2);
        return true;
    };

    int i = 0;
    while (i < expr.size()) {
        const QChar c = expr.at(i);
        if (c == QLatin1Char('"')) {
            i = skipQuotedString(expr, i);
            continue;
        }
        if (c.isLetter() || c == QLatin1Char('_')) {
            const int start = i++;
            while (i < expr.size()
                   && (expr.at(i).isLetterOrNumber() || expr.at(i) == QLatin1Char('_')))
                ++i;
            const QString ident = expr.mid(start, i - start);
            const auto aggIt = kAggMap.constFind(ident);
            if (aggIt == kAggMap.constEnd())
                continue;
            int open = i;
            while (open < expr.size() && expr.at(open).isSpace())
                ++open;
            if (open >= expr.size() || expr.at(open) != QLatin1Char('('))
                continue;
            const int close =
                    findMatchingBracket(expr, open, QLatin1Char('('), QLatin1Char(')'));
            if (close < 0)
                return false;
            QString inner = expr.mid(open + 1, close - open - 1);
            if (!rewriteOneArgAggregates(inner, table))
                return false;
            const QStringList args = splitTopLevelArgs(inner);
            if (args.size() != 1) {
                if (inner != expr.mid(open + 1, close - open - 1)) {
                    expr.replace(open + 1, close - open - 1, inner);
                    i = open + 1 + inner.size() + 1;
                }
                continue;
            }
            const QString singleArg = args.at(0);
            const QString prefix = aggIt.value();
            QString rep;
            QString callInner;
            if (unwrapCall(singleArg, QLatin1String("column"), callInner)) {
                rep = QStringLiteral("%1(%2)").arg(prefix, callInner);
            } else if (unwrapCall(singleArg, QLatin1String("column_"), callInner)) {
                rep = QStringLiteral("%1_(%2)").arg(prefix, callInner);
            } else if (unwrapCall(singleArg, QLatin1String("column__"), callInner)) {
                rep = QStringLiteral("%1__(%2)").arg(prefix, callInner);
            } else if (table && table->d_future_table
                       && table->d_future_table->column(singleArg, false)) {
                rep = QStringLiteral("%1(\"%2\")")
                              .arg(prefix, escapeColumnPathSegment(singleArg));
            }
            if (!rep.isEmpty()) {
                expr.replace(start, close - start + 1, rep);
                i = start + rep.size();
            } else if (inner != expr.mid(open + 1, close - open - 1)) {
                expr.replace(open + 1, close - open - 1, inner);
                i = open + 1 + inner.size() + 1;
            }
            continue;
        }
        ++i;
    }
    return true;
}

void rewriteBareColumnShorthand(QString &expr, Table *table, QSet<QString> &assignedVars)
{
    if (!table || !table->d_future_table)
        return;

    int i = 0;
    while (i < expr.size()) {
        const QChar c = expr.at(i);
        if (c == QLatin1Char('"')) {
            i = skipQuotedString(expr, i);
            continue;
        }
        if (c.isDigit() || (c == QLatin1Char('.') && i + 1 < expr.size() && expr.at(i + 1).isDigit())) {
            while (i < expr.size()
                   && (expr.at(i).isDigit() || expr.at(i) == QLatin1Char('.')))
                ++i;
            if (i < expr.size()
                && (expr.at(i) == QLatin1Char('e') || expr.at(i) == QLatin1Char('E'))) {
                int j = i + 1;
                if (j < expr.size()
                    && (expr.at(j) == QLatin1Char('+') || expr.at(j) == QLatin1Char('-')))
                    ++j;
                if (j < expr.size() && expr.at(j).isDigit()) {
                    i = j;
                    while (i < expr.size() && expr.at(i).isDigit())
                        ++i;
                }
            }
            continue;
        }
        if (c.isLetter() || c == QLatin1Char('_')) {
            const int start = i++;
            while (i < expr.size()
                   && (expr.at(i).isLetterOrNumber() || expr.at(i) == QLatin1Char('_')))
                ++i;
            const QString ident = expr.mid(start, i - start);
            int nextNonWs = i;
            while (nextNonWs < expr.size() && expr.at(nextNonWs).isSpace())
                ++nextNonWs;
            if (nextNonWs < expr.size() && expr.at(nextNonWs) == QLatin1Char('('))
                continue; // function call
            if (nextNonWs < expr.size() && expr.at(nextNonWs) == QLatin1Char('=')
                && (nextNonWs + 1 >= expr.size()
                    || expr.at(nextNonWs + 1) != QLatin1Char('='))) {
                assignedVars.insert(ident);
                continue;
            }
            if (assignedVars.contains(ident) || isReservedFormulaName(ident))
                continue;
            Column *col = table->d_future_table->column(ident, false);
            if (col) {
                const QString rep = QStringLiteral("column(\"%1\")")
                                            .arg(escapeColumnPathSegment(col->name()));
                expr.replace(start, ident.size(), rep);
                i = start + rep.size();
            }
            continue;
        }
        ++i;
    }
}

bool validateCompiledFormulaTokens(const QString &expr, const mu::Parser &parser,
                                 bool tableContext, const QMap<QString, double> &vars,
                                 const QSet<QString> &assignedVars, QString &errOut)
{
    const mu::funmap_type &funMap = parser.GetFunDef();
    const mu::valmap_type &constMap = parser.GetConst();

    int i = 0;
    while (i < expr.size()) {
        const QChar c = expr.at(i);
        if (c == QLatin1Char('"')) {
            i = skipQuotedString(expr, i);
            continue;
        }
        if (c.isDigit() || (c == QLatin1Char('.') && i + 1 < expr.size() && expr.at(i + 1).isDigit())) {
            while (i < expr.size()
                   && (expr.at(i).isDigit() || expr.at(i) == QLatin1Char('.')))
                ++i;
            if (i < expr.size()
                && (expr.at(i) == QLatin1Char('e') || expr.at(i) == QLatin1Char('E'))) {
                int j = i + 1;
                if (j < expr.size()
                    && (expr.at(j) == QLatin1Char('+') || expr.at(j) == QLatin1Char('-')))
                    ++j;
                if (j < expr.size() && expr.at(j).isDigit()) {
                    i = j;
                    while (i < expr.size() && expr.at(i).isDigit())
                        ++i;
                }
            }
            continue;
        }
        if (c.isLetter() || c == QLatin1Char('_')) {
            const int start = i++;
            while (i < expr.size()
                   && (expr.at(i).isLetterOrNumber() || expr.at(i) == QLatin1Char('_')))
                ++i;
            const QString ident = expr.mid(start, i - start);
            int nextNonWs = i;
            while (nextNonWs < expr.size() && expr.at(nextNonWs).isSpace())
                ++nextNonWs;
            if (nextNonWs < expr.size() && expr.at(nextNonWs) == QLatin1Char('(')) {
                const mu::string_type key = toString<mu::string_type>(ident);
                if (funMap.find(key) == funMap.end()) {
                    errOut = MuParserScript::tr("Unknown function '%1'.").arg(ident);
                    return false;
                }
                continue;
            }
            if (tableContext) {
                if (nextNonWs < expr.size() && expr.at(nextNonWs) == QLatin1Char('=')
                    && (nextNonWs + 1 >= expr.size()
                        || expr.at(nextNonWs + 1) != QLatin1Char('='))) {
                    continue;
                }
                const mu::string_type key = toString<mu::string_type>(ident);
                if (ident != QLatin1String("i") && ident != QLatin1String("j")
                    && !assignedVars.contains(ident) && !vars.contains(ident)
                    && constMap.find(key) == constMap.end()) {
                    errOut = MuParserScript::tr("Unknown column or variable '%1'.").arg(ident);
                    return false;
                }
            }
            continue;
        }
        ++i;
    }
    return true;
}

} // namespace

bool isReservedFormulaName(const QString &ident)
{
    return ident == QLatin1String("i") || ident == QLatin1String("j")
            || ident == QLatin1String("pi") || ident == QLatin1String("Pi")
            || ident == QLatin1String("PI") || ident == QLatin1String("e");
}

QString formatMuParserError(const mu::ParserError &e)
{
    const QString tok = QStringFromString(e.GetToken());
    switch (e.GetCode()) {
    case mu::ecMISSING_PARENS:
        return MuParserScript::tr("Missing parenthesis in formula.");
    case mu::ecUNEXPECTED_PARENS:
        return MuParserScript::tr("Unexpected parenthesis \"%1\".").arg(tok);
    case mu::ecUNEXPECTED_EOF:
        return MuParserScript::tr("Unexpected end of expression.");
    case mu::ecTOO_MANY_PARAMS:
        return MuParserScript::tr("Too many arguments for function \"%1\".").arg(tok);
    case mu::ecTOO_FEW_PARAMS:
        return MuParserScript::tr("Too few arguments for function \"%1\".").arg(tok);
    case mu::ecUNEXPECTED_OPERATOR:
        return MuParserScript::tr("Unexpected operator \"%1\".").arg(tok);
    case mu::ecUNASSIGNABLE_TOKEN:
        return MuParserScript::tr("Unknown token or syntax error \"%1\".").arg(tok);
    case mu::ecUNTERMINATED_STRING:
        return MuParserScript::tr("Unterminated string literal.");
    case mu::ecEMPTY_EXPRESSION:
        return MuParserScript::tr("Formula is empty.");
    case mu::ecUNEXPECTED_ARG_SEP:
        return MuParserScript::tr("Unexpected comma in formula.");
    default:
        return QStringFromString(e.GetMsg());
    }
}

bool MuParserScript::translateLegacyFunctions(QString &input)
{
    FormulaRewriteDepthGuard depthGuard;
    if (!depthGuard.ok) {
        emit_error(tr("Formula nesting depth limit exceeded."), 0);
        compiled = Script::compileErr;
        return false;
    }
    QRegExp legacyFunction("(\\W|^)(col|tablecol|cell|Cell)\\s*\\(");

    int searchFrom = 0;
    while (searchFrom < input.size()) {
        const int functionStart = legacyFunction.indexIn(input, searchFrom);
        if (functionStart == -1)
            break;
        const bool hasPrefix = !legacyFunction.cap(1).isEmpty();
        const int identStart = legacyFunction.pos(2);
        const int scanLimit = (identStart >= 0) ? identStart : functionStart;
        // Skip matches inside string literals (scan to group 2 so a leading '"' counts as open).
        bool inStr = false;
        for (int s = 0; s < scanLimit; ++s) {
            if (input.at(s) == QLatin1Char('\\') && inStr) {
                ++s;
                continue;
            }
            if (input.at(s) == QLatin1Char('"'))
                inStr = !inStr;
        }
        if (inStr) {
            searchFrom = functionStart + legacyFunction.matchedLength();
            continue;
        }

        QStringList arguments;
        int functionEnd = functionStart;
        QString replacement;

        QString currentArgument;
        int parenthesisLevel = 1;
        for (int i = functionStart + legacyFunction.matchedLength();
             parenthesisLevel > 0 && i < input.size(); i++) {
            switch (input.at(i).toLatin1()) {
            case '"':
                currentArgument += '"';
                for (i++; i < input.size() && input.at(i) != QChar('"'); i++)
                    if (input.at(i) == QChar('\\')) {
                        currentArgument += '\\';
                        if (i + 1 < input.size())
                            currentArgument += input.at(++i);
                    } else
                        currentArgument += input.at(i);
                currentArgument += '"';
                break;
            case '\\':
                currentArgument += '\\';
                if (i + 1 < input.size())
                    currentArgument += input.at(++i);
                break;
            case '(':
                parenthesisLevel++;
                currentArgument += '(';
                break;
            case ')':
                parenthesisLevel--;
                if (parenthesisLevel > 0)
                    currentArgument += ')';
                else
                    functionEnd = i;
                break;
            case ',':
                if (parenthesisLevel == 1) {
                    arguments << currentArgument;
                    currentArgument.clear();
                } else
                    currentArgument += ',';
                break;
            default:
                currentArgument += input.at(i);
                break;
            }
        }
        if (parenthesisLevel > 0) {
            emit_error(tr("%1: missing closing parenthesis").arg(legacyFunction.cap(2)), 0);
            compiled = Script::compileErr;
            return false;
        }
        arguments << currentArgument;
        for (int argIdx = 0; argIdx < arguments.size(); ++argIdx)
            arguments[argIdx] = arguments[argIdx].trimmed();

        Table *table = qobject_cast<Table *>(Context);
        const QString fnName = legacyFunction.cap(2);
        if (fnName == "col") {
            QString columnArgument;
            bool numericColumn = false;
            const QString colArg0 = arguments.at(0);
            if (colArg0.size() >= 2 && colArg0.startsWith(QLatin1Char('"'))
                && colArg0.endsWith(QLatin1Char('"'))) {
                columnArgument = normalizeQuotedColumnArg(colArg0, table);
            } else if (table && table->d_future_table
                       && table->d_future_table->column(colArg0, false)) {
                columnArgument = QLatin1Char('"') + escapeColumnPathSegment(colArg0)
                        + QLatin1Char('"');
            } else {
                columnArgument = colArg0;
                if (!translateLegacyFunctions(columnArgument))
                    return false;
                numericColumn = true;
            }
            if (arguments.size() > 1) {
                QString rowArgument = arguments.at(1);
                if (!translateLegacyFunctions(rowArgument))
                    return false;
                replacement = QString("cell") + (numericColumn ? "_" : "") + "(" + columnArgument
                        + "," + rowArgument + ")";
            } else
                replacement =
                        QString("column") + (numericColumn ? "_" : "") + "(" + columnArgument + ")";
        } else if (fnName == "tablecol") {
            if (arguments.size() != 2) {
                emit_error(tr("tablecol: wrong number of arguments (need 2, got %1)")
                                   .arg(arguments.size()),
                           0);
                compiled = Script::compileErr;
                return false;
            }
            const QString tblArg = arguments.at(0);
            const QString colArg = arguments.at(1);
            if (tblArg.size() >= 2 && tblArg.startsWith(QLatin1Char('"'))
                && tblArg.endsWith(QLatin1Char('"')) && colArg.size() >= 2
                && colArg.startsWith(QLatin1Char('"')) && colArg.endsWith(QLatin1Char('"'))) {
                const QString tableInner = tblArg.mid(1, tblArg.size() - 2);
                const QString colInner = colArg.mid(1, colArg.size() - 2);
                replacement = QStringLiteral("column(\"") + escapeQuotedInner(tableInner, true)
                        + QLatin1Char('/') + escapeQuotedInner(colInner, true)
                        + QStringLiteral("\")");
            } else {
                QString rowArgument = colArg;
                if (!translateLegacyFunctions(rowArgument))
                    return false;
                replacement = QString("column__(") + tblArg + "," + rowArgument + ")";
            }
        } else { // "cell" or "Cell"
            if (arguments.size() != 2) {
                emit_error(tr("cell: wrong number of arguments (need 2, got %1)")
                                   .arg(arguments.size()),
                           0);
                compiled = Script::compileErr;
                return false;
            }
            const bool isCapitalCell = (fnName == QLatin1String("Cell"));
            const QString arg0 = arguments.at(0);
            if (!isCapitalCell && arg0.size() >= 2 && arg0.startsWith(QLatin1Char('"'))
                && arg0.endsWith(QLatin1Char('"'))) {
                // cell("column", row)
                QString rowArgument = arguments.at(1);
                if (!translateLegacyFunctions(rowArgument))
                    return false;
                replacement = QString("cell(") + normalizeQuotedColumnArg(arg0, table) + ","
                        + rowArgument + ")";
            } else {
                // Unified Origin-compatible Cell(row, col) / cell(row, col) across all modes (A-43)
                QString rowArgument = arg0;
                if (!translateLegacyFunctions(rowArgument))
                    return false;
                const QString colRaw = arguments.at(1);
                if (colRaw.size() >= 2 && colRaw.startsWith(QLatin1Char('"'))
                    && colRaw.endsWith(QLatin1Char('"'))) {
                    replacement = QString("cell(") + normalizeQuotedColumnArg(colRaw, table) + ","
                            + rowArgument + ")";
                } else if (table && table->d_future_table
                           && table->d_future_table->column(colRaw, false)) {
                    replacement = QString("cell(\"") + escapeColumnPathSegment(colRaw) + "\","
                            + rowArgument + ")";
                } else {
                    QString colArgument = colRaw;
                    if (!translateLegacyFunctions(colArgument))
                        return false;
                    replacement = QString("cell_(") + colArgument + "," + rowArgument + ")";
                }
            }
        }

        if (!hasPrefix)
            input.replace(functionStart, functionEnd - functionStart + 1, replacement);
        else
            input.replace(functionStart + 1, functionEnd - functionStart, replacement);
        searchFrom = functionStart + replacement.length();
    }
    return true;
}

bool MuParserScript::compile(bool asFunction)
{
    Q_UNUSED(asFunction);
    m_columnStatsCache.clear();

    const QString commaError = strayCommaError(Code);
    if (!commaError.isEmpty()) {
        emit_error(commaError, 0);
        compiled = Script::compileErr;
        return false;
    }

    QString intermediate = stripCommentsAndSimplify(Code.trimmed());
    Table *table = qobject_cast<Table *>(Context);
    QSet<QString> assignedVars;
    try {
        if (!rewriteIfCalls(intermediate)) {
            emit_error(tr("Missing parenthesis in formula."), 0);
            compiled = Script::compileErr;
            return false;
        }

        if (table) {
            if (!rewriteOriginSubscriptsAndWcol(intermediate, table)) {
                emit_error(tr("Missing parenthesis in formula."), 0);
                compiled = Script::compileErr;
                return false;
            }
            if (!translateLegacyFunctions(intermediate))
                return false;
            if (!rewriteOneArgAggregates(intermediate, table)) {
                emit_error(tr("Missing parenthesis in formula."), 0);
                compiled = Script::compileErr;
                return false;
            }
            rewriteBareColumnShorthand(intermediate, table, assignedVars);
        }
    } catch (mu::ParserError &e) {
        emit_error(formatMuParserError(e), 0);
        compiled = Script::compileErr;
        return false;
    }

    QString tokErr;
    if (!validateCompiledFormulaTokens(intermediate, m_parser, table != nullptr, m_variables,
                                       assignedVars, tokErr)) {
        emit_error(tokErr, 0);
        compiled = Script::compileErr;
        return false;
    }

    try {
        // "E=70, E*x": the formula of a fit curve sets its parameters this way.
        static const QRegularExpression assignment(
                QStringLiteral("(?:^|,)\\s*(\\w+)\\s*=(?!=)"));
        for (auto it = assignment.globalMatch(intermediate); it.hasNext();)
            removeConstant(it.next().captured(1));
        m_parser.SetExpr(toString<mu::string_type>(intermediate));
    } catch (mu::ParserError &e) {
        emit_error(formatMuParserError(e), 0);
        compiled = Script::compileErr;
        return false;
    }

    compiled = isCompiled;
    return true;
}

QVariant MuParserScript::eval()
{
    if (compiled != Script::isCompiled && !compile())
        return QVariant();
    try {
        s_currentInstance = this;
        return m_parser.Eval();
    } catch (EmptySourceError *e) {
        delete e;
        return "";
    } catch (mu::ParserError &e) {
        emit_error(formatMuParserError(e), 0);
        return QVariant();
    }
}
