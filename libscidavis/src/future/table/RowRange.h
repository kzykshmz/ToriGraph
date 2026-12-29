#ifndef ROWRANGE_H
#define ROWRANGE_H

#include <QObject>
#include <QPointer>
#include <QVector>

namespace future {
class Table;

//! A row insertion or removal of a Table, as its row ranges (RowRange) follow it.
struct RowShift
{
    int id; //!< the same for a step, its Undo and its Redo
    bool undone; //!< this entry is the Undo of the step
    int first; //!< the first row inserted or removed by the step
    int count; //!< rows inserted; negative: removed
};

/**
 * \brief Rows first..last (0-based) of a worksheet that stay with their data when rows are
 * inserted or removed.
 *
 * Rows inserted between the first and the last row belong to the range. A range all of whose rows
 * were removed is empty (last() < first()) and comes back with the Undo of the removal. A negative
 * last() stands for the end of the worksheet. A default constructed range is the whole worksheet.
 * Changing the number of rows at the end of the worksheet and sorting do not move a range.
 */
class RowRange
{
public:
    RowRange() = default;
    RowRange(const Table *table, int first, int last);

    int first() const { return d_first; }
    int last() const { return d_last; }
    //! False for a range up to the end that starts at row 0 since the rows above it were removed:
    //! their Undo and later insertions move it.
    bool isWhole() const { return d_first == 0 && d_last < 0 && d_steps.isEmpty(); }
    bool isOf(const Table *table) const;
    //! Takes in the insertions and removals since the last call; true if the rows changed.
    bool follow();

private:
    struct Step
    {
        int id;
        bool undone;
        int first; //!< the range before the step
        int last;
    };
    QPointer<QObject> d_table;
    int d_first = 0;
    int d_last = -1;
    int d_seen = 0; //!< entries of Table::rowShifts() taken in
    QVector<Step> d_steps;
};

} // namespace future

#endif
