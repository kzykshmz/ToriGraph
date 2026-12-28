/***************************************************************************
    File                 : Column.h
    Project              : SciDAVis
    Description          : Aspect that manages a column
    --------------------------------------------------------------------
    Copyright            : (C) 2007-2009 Tilman Benkert (thzs*gmx.net)
                           (replace * with @ in the email addresses)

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

#ifndef COLUMN_H
#define COLUMN_H

#include "core/AbstractAspect.h"
#include "core/AbstractSimpleFilter.h"
#include "lib/IntervalAttribute.h"
#include "lib/XmlStreamReader.h"
#include "core/datatypes/NumericDateTimeBaseFilter.h"
#include <QPointer>
#include <memory>

class QString;

class ColumnStringIO;

//! Aspect that manages a column
/**
  This class represents a column, i.e., (mathematically) a 1D vector of
  values with a header. It provides a public reading and (undo aware) writing
  interface as defined in AbstractColumn. It manages special attributes
  of column rows such as masking and a validity flag. A column
  can have one of currently three data types: double, QString, or
  QDateTime. The string representation of the values can differ depending
  on the mode of the column.

  Column inherits from AbstractAspect and is intended to be a child
  of the corresponding Table in the aspect hierarchy. Columns don't
  have a view as they are intended to be displayed inside a table.
 */
class Column : public AbstractColumn
{
    Q_OBJECT

public:
    class Private;
    friend class Private;
    //! Ctor
    /**
     * \param name the column name (= aspect name)
     * \param mode initial column mode
     */
    Column(const QString &name, SciDAVis::ColumnMode mode);
    //! Ctor
    /** @{
     * \param name the column name (= aspect name)
     * \param data initial data vector
     * \param validity a list of invalid intervals (optional)
     */
    template<class D>
    Column(const QString &name, const D &data,
           IntervalAttribute<bool> validity = IntervalAttribute<bool>())
        : AbstractColumn(name)
    {
        initPrivate(std::unique_ptr<D>(new D(data)), validity);
        init();
    }

    template<class D>
    Column(const QString &name, std::unique_ptr<D> data,
           IntervalAttribute<bool> validity = IntervalAttribute<bool>())
        : AbstractColumn(name)
    {
        initPrivate(std::move(data), validity);
        init();
    }
    /// @}

    ~Column();

    //! \name aspect related functions
    //@{
    //! Return an icon to be used for decorating the views and table column headers
    virtual QIcon icon() const override;
    //@}

    //! Return the data type of the column
    SciDAVis::ColumnDataType dataType() const override;
    //! Return whether the object is read-only
    bool isReadOnly() const override { return false; };
    //! Return the column mode
    /**
     * This function is most used by tables but can also be used
     * by plots. The column mode specifies how to interpret
     * the values in the column additional to the data type.
     */
    SciDAVis::ColumnMode columnMode() const override;
    //! Set the column mode
    /**
     * This sets the column mode and, if
     * necessary, converts it to another datatype.
     */
    void setColumnMode(SciDAVis::ColumnMode mode, AbstractFilter *conversion_filter = 0) override;
    //! Copy another column of the same type
    /**
     * This function will return false if the data type
     * of 'other' is not the same as the type of 'this'.
     * The validity information for the rows is also copied.
     * Use a filter to convert a column to another type.
     */
    bool copy(const AbstractColumn *other) override;
    //! Copies a part of another column of the same type
    /**
     * This function will return false if the data type
     * of 'other' is not the same as the type of 'this'.
     * The validity information for the rows is also copied.
     * \param other pointer to the column to copy
     * \param src_start first row to copy in the column to copy
     * \param dest_start first row to copy in
     * \param num_rows the number of rows to copy
     */
    bool copy(const AbstractColumn *source, int source_start, int dest_start,
              int num_rows) override;
    //! Return the data vector size
    /**
     * This returns the number of rows that actually contain data.
     * Rows beyond this can be masked etc. but should be ignored by filters,
     * plots etc.
     */
    int rowCount() const override;
    //! Insert some empty (or initialized with zero) rows
    void insertRows(int before, int count) override;
    //! Remove 'count' rows starting from row 'first'
    void removeRows(int first, int count) override;
    //! Return the column plot designation
    SciDAVis::PlotDesignation plotDesignation() const override;
    //! Set the column plot designation
    void setPlotDesignation(SciDAVis::PlotDesignation pd);
    //! Marks the column as a label column (true) or not (false), with Undo. An invalid value
    //! leaves it open: a text column without plot designation is a label column then.
    void setLabelRole(const QVariant &role);

    //! OriginPro-style Worksheet Column Metadata (Long Name & Units) -> Auto Axis Title
    enum class UnitFormat { Paren = 0, ISIJSlash = 1, Bracket = 2 };
    QString longName() const;
    void setLongName(const QString &s);
    QString units() const;
    void setUnits(const QString &s);
    QString formattedAxisTitle(UnitFormat fmt = UnitFormat::ISIJSlash) const;

    //! Clear the whole column
    void clear() override;
    //! This must be called before the column is replaced by another
    void notifyReplacement(const AbstractColumn *replacement) override;
    //! Return the converter filter (for double <-> datetime  conversion)
    NumericDateTimeBaseFilter *numericDateTimeBaseFilter() const;
    //! Return the output filter (for data type -> string  conversion)
    /**
     * This method is mainly used to get a filter that can convert
     * the column's data type to strings (usualy to display in a view).
     */
    AbstractSimpleFilter *outputFilter() const;

    //! Return the input filter (for string -> data type conversion)
    /**
     * This method is mainly used to get a filter that can convert
     * the column's strings to a data-type (usually to check the input).
     */
    AbstractSimpleFilter *inputFilter() const;

    //! Return a wrapper column object used for String I/O.
    ColumnStringIO *asStringColumn() const { return d_string_io; }

    //! \name IntervalAttribute related functions
    //@{
    //! Return whether a certain row contains an invalid value
    bool isInvalid(int row) const override;
    //! Return whether a certain interval of rows contains only invalid values
    bool isInvalid(Interval<int> i) const override;
    //! Return all intervals of invalid rows
    QList<Interval<int>> invalidIntervals() const override;
    //! Return whether a certain row is masked
    bool isMasked(int row) const override;
    //! Return whether a certain interval of rows rows is fully masked
    bool isMasked(Interval<int> i) const override;
    //! Return all intervals of masked rows
    QList<Interval<int>> maskedIntervals() const override;
    //! Clear all validity information
    void clearValidity() override;
    //! Clear all masking information
    void clearMasks() override;
    //! Set an interval invalid or valid
    /**
     * \param i the interval
     * \param invalid true: set invalid, false: set valid
     */
    void setInvalid(Interval<int> i, bool invalid = true);
    //! Overloaded function for convenience
    void setInvalid(int row, bool invalid = true);
    //! Mark all rows of the given intervals invalid with one command
    /**
     * For scattered empty cells: setInvalid() per run copies the list of invalid intervals for
     * each command, a time growing with the square of the rows.
     */
    void setInvalid(const QList<Interval<int>> &intervals);
    //! Set an interval masked
    /**
     * \param i the interval
     * \param mask true: mask, false: unmask
     */
    void setMasked(Interval<int> i, bool mask = true);
    //! Overloaded function for convenience
    void setMasked(int row, bool mask = true);
    //! Replace all invalid intervals by the given ones in one Undo step
    /**
     * One command for any number of intervals: setInvalid() per interval copies the whole
     * validity attribute for each command, which grows with the square of the intervals.
     */
    void replaceInvalidIntervals(const QList<Interval<int>> &intervals);
    //! Replace all masked intervals by the given ones in one Undo step (see replaceInvalidIntervals)
    void replaceMaskedIntervals(const QList<Interval<int>> &intervals);
    //! Mask (or unmask) all the given intervals in one Undo step
    /**
     * The intervals may be in any order, overlap or touch. One command for any number of
     * intervals (setMasked() per interval copies all the masks for each command, which grows
     * with the square of the intervals). Nothing is done when the masks do not change.
     * \return true if the masks changed
     */
    bool setMaskedIntervals(const QList<Interval<int>> &intervals, bool mask = true);
    //@}

    //! \name Formula related functions
    //@{
    //! Return the formula associated with row 'row'
    QString formula(int row) const override;
    //! Return the intervals that have associated formulas
    /**
     * This can be used to make a list of formulas with their intervals.
     * Here is some example code:
     *
     * \code
     * QStringList list;
     * QList< Interval<int> > intervals = my_column.formulaIntervals();
     * foreach(Interval<int> interval, intervals)
     * 	list << QString(interval.toString() + ": " + my_column.formula(interval.start()));
     * \endcode
     */
    QList<Interval<int>> formulaIntervals() const override;
    //! Counter that changes whenever a formula of any column changes or columns are added to,
    //! removed from or moved within a table; a key for caching scans for formula columns
    static quint64 formulaEpoch();
    //! Mark every cached scan for formula columns as stale
    static void touchFormulaEpoch();
    //! Set a formula string for an interval of rows
    void setFormula(Interval<int> i, QString formula);
    //! Overloaded function for convenience
    void setFormula(int row, QString formula);
    //! Clear all formulas
    void clearFormulas() override;
    //! Replace all formulas in one Undo step: formulas.at(k) for the rows intervals.at(k)
    /**
     * The intervals must not overlap. One command for any number of them (see
     * replaceInvalidIntervals).
     */
    void replaceFormulas(const QList<Interval<int>> &intervals, const QStringList &formulas);
    //@}

    //! \name type specific functions
    //@{
    //! Return the content of row 'row'.
    /**
     * Use this only when dataType() is QString
     */
    QString textAt(int row) const override;
    //! Set the content of row 'row'
    /**
     * Use this only when dataType() is QString
     */
    void setTextAt(int row, const QString &new_value);
    //! Replace a range of values
    /**
     * Use this only when dataType() is QString
     */
    void replaceTexts(int first, const QStringList &new_values) override;
    //! Return the date part of row 'row'
    /**
     * Use this only when dataType() is QDateTime
     */
    QDate dateAt(int row) const override;
    //! Set the content of row 'row'
    /**
     * Use this only when dataType() is QDateTime
     */
    void setDateAt(int row, const QDate &new_value);
    //! Return the time part of row 'row'
    /**
     * Use this only when dataType() is QDateTime
     */
    QTime timeAt(int row) const override;
    //! Set the content of row 'row'
    /**
     * Use this only when dataType() is QDateTime
     */
    void setTimeAt(int row, const QTime &new_value);
    //! Return the QDateTime in row 'row'
    /**
     * Use this only when dataType() is QDateTime
     */
    QDateTime dateTimeAt(int row) const override;
    //! Set the content of row 'row'
    /**
     * Use this only when dataType() is QDateTime
     */
    void setDateTimeAt(int row, const QDateTime &new_value);
    //! Replace a range of values
    /**
     * Use this only when dataType() is QDateTime
     */
    void replaceDateTimes(int first, const QList<QDateTime> &new_values) override;
    //! Return the double value in row 'row'
    double valueAt(int row) const override;
    //! Set the content of row 'row'
    /**
     * Use this only when dataType() is double
     */
    void setValueAt(int row, double new_value);
    //! Replace a range of values
    /**
     * Use this only when dataType() is double
     */
    virtual void replaceValues(int first, const QVector<qreal> &new_values) override;
    //! Write values (row, value) given by the user; they replace the formulas of their cells
    /**
     * Use this only when dataType() is double
     */
    void enterValues(const QVector<QPair<int, double>> &cells);
    //@}

    //! \name Writing many cells one by one (see ScopedColumnFill)
    //@{
    //! Collect the cells written from now on; false if they are being collected already
    bool beginFill();
    //! Write the collected cells in one Undo command with one dataChanged()
    void endFill();
    bool isFilling() const { return d_filling; }
    //@}

    //! \name XML related functions
    //@{
    //! Save the column as XML
    void save(QXmlStreamWriter *writer) const override;
    //! Load the column from XML
    bool load(XmlStreamReader *reader) override;

    //! Message of the last failed automatic formula recalculation (error or circular
    //! reference). Runtime only: not saved, not part of Undo. Empty when the formula is fine.
    void setFormulaError(const QString &message) { d_formula_error = message; }
    QString formulaError() const { return d_formula_error; }

private:
    QString d_formula_error;
    //! Read XML numerical <-> date time filter element
    bool XmlReadNumericDateTimeFilter(XmlStreamReader *reader);
    //! Read XML input filter element
    bool XmlReadInputFilter(XmlStreamReader *reader);
    //! Read XML output filter element
    bool XmlReadOutputFilter(XmlStreamReader *reader);
    //! Read XML mask element (collected in \c masks, set in one step at the end of the column)
    bool XmlReadMask(XmlStreamReader *reader, QList<Interval<int>> *masks);
    //! Read XML formula element
    bool XmlReadFormula(XmlStreamReader *reader);
    //! The rows read by XmlReadRow(), stored in one step by XmlApplyRows()
    struct RowBuffer;
    //! Read XML row element into \c rows
    bool XmlReadRow(XmlStreamReader *reader, RowBuffer *rows);
    //! Store the rows read so far (values and empty cells) and clear \c rows
    void XmlApplyRows(RowBuffer &rows);
    //@}

private slots:
    void notifyDisplayChange();

private:
    //! Pointer to the private data object
    Private *d_column_private;
    ColumnStringIO *d_string_io;

    bool d_filling = false;
    //! The content of the column with the cells written since beginFill(); null before the first one
    std::unique_ptr<Column> d_fill;
    //! The private data that takes the cells while the column is filled, otherwise null
    Private *fillTarget();

    void init();
    template<class D>
    void initPrivate(std::unique_ptr<D>, IntervalAttribute<bool>);

    friend class ColumnStringIO;
};

//! String-IO interface of Column.
class ColumnStringIO : public AbstractColumn
{
    Q_OBJECT

public:
    ColumnStringIO(Column *owner)
        : AbstractColumn(tr("as string")), d_owner(owner), d_setting(false)
    {
    }
    virtual SciDAVis::ColumnMode columnMode() const { return SciDAVis::ColumnMode::Text; }
    virtual SciDAVis::ColumnDataType dataType() const { return SciDAVis::TypeQString; }
    virtual SciDAVis::PlotDesignation plotDesignation() const { return d_owner->plotDesignation(); }
    virtual int rowCount() const { return d_owner->rowCount(); }
    virtual QString textAt(int row) const;
    virtual void setTextAt(int row, const QString &value);
    virtual bool isInvalid(int row) const
    {
        if (d_setting)
            return false;
        else
            return d_owner->isInvalid(row);
    }
    virtual bool copy(const AbstractColumn *other);
    virtual bool copy(const AbstractColumn *source, int source_start, int dest_start, int num_rows);
    virtual void replaceTexts(int start_row, const QStringList &texts);

private:
    Column *d_owner;
    bool d_setting;
    QString d_to_set;
};

//! Writes the cells set one by one in a scope in one step per column
/**
 * Each setValueAt(), setTextAt(), setDateTimeAt() or setInvalid() is an Undo command and a
 * dataChanged(), which visits every open graph: 100,000 rows took up to a minute. While the
 * columns are filled these calls (also through asStringColumn() and Table::setCell()/setText())
 * only collect the cells. The columns still show their old content; finish() writes the new one.
 * Do not change the mode or the number of rows of the columns in between.
 */
class ScopedColumnFill
{
public:
    explicit ScopedColumnFill(const QList<Column *> &columns)
    {
        for (Column *col : columns) {
            if (col && col->beginFill())
                d_columns.append(col);
        }
    }
    ~ScopedColumnFill() { finish(); }
    //! Write the cells now, before the columns are read or plotted
    void finish()
    {
        const QList<QPointer<Column>> columns = d_columns;
        d_columns.clear();
        for (const QPointer<Column> &col : columns) {
            if (col)
                col->endFill();
        }
    }
    ScopedColumnFill(const ScopedColumnFill &) = delete;
    ScopedColumnFill &operator=(const ScopedColumnFill &) = delete;

private:
    QList<QPointer<Column>> d_columns;
};

#endif
