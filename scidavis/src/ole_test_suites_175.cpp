/***************************************************************************
    File                 : ole_test_suites_175.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 175: Set Column Values on a
                           date/time, month or day column writes the dates
                           the formula's numbers stand for (R5E-03).
 ***************************************************************************/

// R5E-03: col() hands a date/time cell to a formula as days since 1970-01-01 (a month as its
// number, a day of the week as its number). Writing the result back into a date/time column
// turned the number into the text "19844", which the column could not read as a date, so every
// row became empty without an error (and recalculate() returned true).
//
// 175a col(A) into a date/time column gives the same dates, col(A)+1 the next day; one Undo goes
//      back, Redo forward again.
// 175b A NaN or out-of-range result empties only its own cell; an empty source cell gives an
//      empty cell.
// 175c A formula on rows 2..3 only (and a recalculation of the selected rows) leaves the other
//      rows as they were.
// 175d Month and day-of-week columns: col() of a month / day column round-trips, +1 is the next
//      month / day, a plain number is the month / day with that number.
// 175e A numeric column given col(A) of a date/time column still gets the day numbers.

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Table.h"
#include "core/column/Column.h"
#include "future/table/future_Table.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDateTime>
#include <QUndoStack>
#include <cmath>
#include <iostream>

namespace {

int g175Failures = 0;

#define CHECK175(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 175" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g175Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct AppWinGuard175
{
    ApplicationWindow *app = nullptr;
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    explicit AppWinGuard175(ApplicationWindow *w)
        : app(w),
          prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        if (app) {
            app->setHeadlessMode(true);
            app->applyUserSettings();
            app->confirmCloseTable = false;
            app->confirmCloseMatrix = false;
            app->confirmClosePlot2D = false;
            app->confirmClosePlot3D = false;
            app->confirmCloseFolder = false;
            app->confirmCloseNotes = false;
        }
    }
    ~AppWinGuard175()
    {
        if (app) {
            app->savedProject();
            app->setOleEmbeddedMode(true);
            delete app;
            app = nullptr;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

void pump175(int ms = 25)
{
    QCoreApplication::processEvents(QEventLoop::AllEvents, ms);
}

QDateTime day175(int offset)
{
    return QDateTime(QDate(2024, 3, 1).addDays(offset), QTime(0, 0, 0, 0));
}

std::string str175(const QDateTime &dt)
{
    return dt.isValid() ? dt.toString(Qt::ISODate).toStdString() : std::string("<invalid>");
}

//! B[r] holds dt(r) (and is valid) for every row.
template<typename F>
bool columnIs175(Column *c, int rows, F dt, std::string *why)
{
    for (int r = 0; r < rows; ++r) {
        const QDateTime want = dt(r);
        if (c->isInvalid(r) || c->dateTimeAt(r).date() != want.date()
            || c->dateTimeAt(r).time() != want.time()) {
            *why = "row " + std::to_string(r + 1) + ": got "
                    + (c->isInvalid(r) ? std::string("<empty>") : str175(c->dateTimeAt(r)))
                    + ", want " + str175(want);
            return false;
        }
    }
    return true;
}

//! A date/time column A (2024-03-01 + r days) and a date/time column B (2000-01-01 + r days).
Table *makeDateTable175(ApplicationWindow *w, const QString &name, int rows)
{
    Table *t = w->newTable(name, rows, 2);
    t->setColumnType(0, SciDAVis::ColumnMode::DateTime);
    t->setColumnType(1, SciDAVis::ColumnMode::DateTime);
    for (int r = 0; r < rows; ++r) {
        t->column(0)->setDateTimeAt(r, day175(r));
        t->column(1)->setDateTimeAt(r, QDateTime(QDate(2000, 1, 1).addDays(r), QTime(0, 0)));
    }
    pump175();
    return t;
}

} // namespace

int runSuite175FormulaIntoDateColumns(ApplicationWindow *)
{
    std::cout << "Running Suite 175: Set Column Values on date/time, month and day columns "
                 "(R5E-03)..."
              << std::endl;
    g175Failures = 0;

    AppWinGuard175 guard(new ApplicationWindow());
    ApplicationWindow *w = guard.app;
    pump175();
    const int rows = 4;

    // ---- 175a: col(A) round-trips, col(A)+1 is the next day, Undo / Redo ----
    {
        Table *t = makeDateTable175(w, QStringLiteral("R5E03a"), rows);
        Column *b = t->column(1);
        QUndoStack *us = t->d_future_table->undoStack();
        std::string why;

        t->setCommand(1, QStringLiteral("col(A)"));
        CHECK175(t->recalculate(1, false), "a: recalculate of col(A) failed");
        pump175();
        CHECK175(columnIs175(b, rows, [](int r) { return day175(r); }, &why),
                 "a: col(A) into a date/time column must give the same dates (" << why << ")");

        const int before = us->index();
        t->setCommand(1, QStringLiteral("col(A)+1"));
        CHECK175(t->recalculate(1, false), "a: recalculate of col(A)+1 failed");
        pump175();
        CHECK175(columnIs175(b, rows, [](int r) { return day175(r + 1); }, &why),
                 "a: col(A)+1 must give the next day (" << why << ")");
        CHECK175(us->index() - before >= 1, "a: the change must be on the Undo stack");

        // Undo until the formula change is gone: the column holds the dates of col(A) again
        while (us->index() > before)
            us->undo();
        pump175();
        CHECK175(columnIs175(b, rows, [](int r) { return day175(r); }, &why),
                 "a: Undo must bring back the dates of col(A) (" << why << ")");
        us->redo();
        while (us->canRedo())
            us->redo();
        pump175();
        CHECK175(columnIs175(b, rows, [](int r) { return day175(r + 1); }, &why),
                 "a: Redo must give the next day again (" << why << ")");

        // the value step alone is one Undo step: recalculate col(A)+2 over the formula
        b->setFormula(Interval<int>(0, rows - 1), QStringLiteral("col(A)+2"));
        const int beforeValues = us->index();
        CHECK175(t->recalculate(1, false), "a: recalculate of col(A)+2 failed");
        pump175();
        CHECK175(columnIs175(b, rows, [](int r) { return day175(r + 2); }, &why),
                 "a: col(A)+2 must give two days later (" << why << ")");
        CHECK175(us->index() == beforeValues + 1,
                 "a: writing the dates must be one Undo step (got "
                         << (us->index() - beforeValues) << ")");
        us->undo();
        pump175();
        CHECK175(columnIs175(b, rows, [](int r) { return day175(r + 1); }, &why),
                 "a: one Undo must bring back the dates before (" << why << ")");

        // a plain number: 19783 is 2024-03-01
        t->setCommand(1, QStringLiteral("19783+i"));
        CHECK175(t->recalculate(1, false), "a: recalculate of 19783+i failed");
        pump175();
        CHECK175(columnIs175(b, rows, [](int r) { return day175(r + 1); }, &why),
                 "a: the number 19783+i must be the date 2024-03-01 + i days (" << why << ")");
    }

    // ---- 175b: NaN / out of range empties only that cell; empty source -> empty cell ----
    {
        Table *t = makeDateTable175(w, QStringLiteral("R5E03b"), rows);
        Column *a = t->column(0);
        Column *b = t->column(1);
        t->setCommand(1, QStringLiteral("col(A) + 1/(i-2) - 1/(i-2) + (i==3)*1e300"));
        CHECK175(t->recalculate(1, false), "b: recalculate failed");
        pump175();
        CHECK175(!b->isInvalid(0) && b->dateTimeAt(0).date() == day175(0).date(),
                 "b: row 1 must keep the date of col(A) (got "
                         << (b->isInvalid(0) ? "<empty>" : str175(b->dateTimeAt(0))) << ")");
        CHECK175(b->isInvalid(1), "b: a NaN result must leave row 2 empty");
        CHECK175(b->isInvalid(2), "b: an out-of-range result must leave row 3 empty");
        CHECK175(!b->isInvalid(3) && b->dateTimeAt(3).date() == day175(3).date(),
                 "b: row 4 must keep the date of col(A)");

        a->setInvalid(2, true);
        t->setCommand(1, QStringLiteral("col(A)"));
        CHECK175(t->recalculate(1, false), "b: recalculate of col(A) failed");
        pump175();
        CHECK175(b->isInvalid(2), "b: an empty source cell must give an empty cell");
        CHECK175(!b->isInvalid(1) && b->dateTimeAt(1).date() == day175(1).date()
                         && !b->isInvalid(3) && b->dateTimeAt(3).date() == day175(3).date(),
                 "b: the other rows must get the dates of col(A)");
    }

    // ---- 175c: a row range leaves the other rows unchanged ----
    {
        Table *t = makeDateTable175(w, QStringLiteral("R5E03c"), rows);
        Column *b = t->column(1);
        const QDateTime old0 = b->dateTimeAt(0);
        const QDateTime old3 = b->dateTimeAt(3);
        b->clearFormulas();
        b->setFormula(Interval<int>(1, 2), QStringLiteral("col(A)+10"));
        CHECK175(t->recalculate(1, false), "c: recalculate of rows 2..3 failed");
        pump175();
        CHECK175(!b->isInvalid(0) && b->dateTimeAt(0) == old0 && !b->isInvalid(3)
                         && b->dateTimeAt(3) == old3,
                 "c: rows 1 and 4 outside the formula must not change");
        CHECK175(!b->isInvalid(1) && b->dateTimeAt(1).date() == day175(11).date()
                         && !b->isInvalid(2) && b->dateTimeAt(2).date() == day175(12).date(),
                 "c: rows 2..3 must get col(A)+10");

        // the selected rows only
        Table *t2 = makeDateTable175(w, QStringLiteral("R5E03c2"), rows);
        Column *b2 = t2->column(1);
        const QDateTime s0 = b2->dateTimeAt(0);
        const QDateTime s3 = b2->dateTimeAt(3);
        b2->setFormula(Interval<int>(0, rows - 1), QStringLiteral("col(A)+20"));
        t2->setCellsSelected(1, 1, 2, 1);
        pump175();
        CHECK175(t2->recalculate(1, true), "c: recalculate of the selected rows failed");
        pump175();
        CHECK175(!b2->isInvalid(0) && b2->dateTimeAt(0) == s0 && !b2->isInvalid(3)
                         && b2->dateTimeAt(3) == s3,
                 "c: rows outside the selection must not change");
        CHECK175(!b2->isInvalid(1) && b2->dateTimeAt(1).date() == day175(21).date()
                         && !b2->isInvalid(2) && b2->dateTimeAt(2).date() == day175(22).date(),
                 "c: the selected rows must get col(A)+20");
    }

    // ---- 175d: month and day-of-week columns ----
    {
        Table *t = w->newTable(QStringLiteral("R5E03d"), rows, 4);
        t->setColumnType(0, SciDAVis::ColumnMode::Month);
        t->setColumnType(1, SciDAVis::ColumnMode::Month);
        t->setColumnType(2, SciDAVis::ColumnMode::Day);
        t->setColumnType(3, SciDAVis::ColumnMode::Day);
        Column *ma = t->column(0);
        Column *mb = t->column(1);
        Column *da = t->column(2);
        Column *db = t->column(3);
        const int months[rows] = { 1, 5, 11, 12 };
        const int days[rows] = { 1, 3, 6, 7 }; // Monday, Wednesday, Saturday, Sunday
        for (int r = 0; r < rows; ++r) {
            ma->setDateTimeAt(r, QDateTime(QDate(1900, months[r], 1), QTime(0, 0)));
            da->setDateTimeAt(r, QDateTime(QDate(1900, 1, days[r]), QTime(0, 0)));
        }
        pump175();

        t->setCommand(1, QStringLiteral("col(A)"));
        CHECK175(t->recalculate(1, false), "d: recalculate of month col(A) failed");
        t->setCommand(3, QStringLiteral("col(C)"));
        CHECK175(t->recalculate(3, false), "d: recalculate of day col(C) failed");
        pump175();
        for (int r = 0; r < rows; ++r) {
            CHECK175(!mb->isInvalid(r) && mb->dateAt(r).month() == months[r],
                     "d: month col(A) row " << r + 1 << " must be month " << months[r] << " (got "
                                            << (mb->isInvalid(r) ? -1 : mb->dateAt(r).month())
                                            << ")");
            CHECK175(!db->isInvalid(r) && db->dateAt(r).dayOfWeek() == days[r],
                     "d: day col(C) row " << r + 1 << " must be day " << days[r] << " (got "
                                          << (db->isInvalid(r) ? -1 : db->dateAt(r).dayOfWeek())
                                          << ")");
        }

        t->setCommand(1, QStringLiteral("col(A)+1"));
        CHECK175(t->recalculate(1, false), "d: recalculate of month col(A)+1 failed");
        t->setCommand(3, QStringLiteral("col(C)+1"));
        CHECK175(t->recalculate(3, false), "d: recalculate of day col(C)+1 failed");
        pump175();
        for (int r = 0; r < rows; ++r) {
            const int wantM = months[r] % 12 + 1;
            const int wantD = days[r] % 7 + 1;
            CHECK175(!mb->isInvalid(r) && mb->dateAt(r).month() == wantM,
                     "d: month col(A)+1 row " << r + 1 << " must be month " << wantM);
            CHECK175(!db->isInvalid(r) && db->dateAt(r).dayOfWeek() == wantD,
                     "d: day col(C)+1 row " << r + 1 << " must be day " << wantD);
        }

        t->setCommand(1, QStringLiteral("i+2"));
        CHECK175(t->recalculate(1, false), "d: recalculate of month i+2 failed");
        t->setCommand(3, QStringLiteral("i"));
        CHECK175(t->recalculate(3, false), "d: recalculate of day i failed");
        pump175();
        for (int r = 0; r < rows; ++r) {
            CHECK175(!mb->isInvalid(r) && mb->dateAt(r).month() == r + 3,
                     "d: month number i+2 row " << r + 1 << " must be month " << r + 3);
            CHECK175(!db->isInvalid(r) && db->dateAt(r).dayOfWeek() == r + 1,
                     "d: day number i row " << r + 1 << " must be day " << r + 1);
        }
    }

    // ---- 175e: a numeric column still gets the day numbers ----
    {
        Table *t = makeDateTable175(w, QStringLiteral("R5E03e"), rows);
        t->setColumnType(1, SciDAVis::ColumnMode::Numeric);
        Column *b = t->column(1);
        t->setCommand(1, QStringLiteral("col(A)"));
        CHECK175(t->recalculate(1, false), "e: recalculate of col(A) into numbers failed");
        pump175();
        for (int r = 0; r < rows; ++r)
            CHECK175(!b->isInvalid(r) && std::fabs(b->valueAt(r) - (19783.0 + r)) < 1e-9,
                     "e: numeric col(A) row " << r + 1 << " must be " << 19783 + r << " (got "
                                              << b->valueAt(r) << ")");
    }

    if (g175Failures > 0) {
        std::cerr << "Suite 175 FAILED (" << g175Failures << " checks)" << std::endl;
        return 1;
    }
    std::cout << "Suite 175 PASS" << std::endl;
    return 0;
}
