/***************************************************************************
    File                 : ole_test_suites_179.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 179: a paste without tab, comma
                           or ';' is split at its blanks (Unicode spaces)
                           except words without numbers and a title over
                           one column; a date and its time stay one cell,
                           so a copied date/time column pasted back keeps
                           its times and leaves the next column alone
                           (R8X-02, R9P-01, R9P-02).
 ***************************************************************************/

// R8X-02: the GUI paste (Table::pasteText) split every line without tab / comma / ';' at its
// blanks, unless the first line was a header and all data lines were one word. Copying a
// date/time column put "2026-12-11 10:20:30.000" lines on the clipboard; pasting them back
// wrote the dates into the date/time column (times lost: 00:00:00) and the clock times over the
// next column, which became a text column. table.paste_tsv did the same for several lines (one
// line was already kept as one cell). Both now use Table::pastedLinesSplitAtBlanks.
//
// 179a Table::pastedLinesSplitAtBlanks itself: numbers / missing tokens split, a date/time
//      column and words do not, '#' lines are skipped, decimal commas count as numbers; a
//      header line above the numbers splits with them ("Time Stress\n0 1.2"). (R9P-01 below
//      changed the cases that R8X-02 had kept as one cell.)
// 179b GUI: copy a date/time column (4 rows) and paste it back onto itself and into another
//      "DT + Val" worksheet: the times stay, Val stays 10..40 and numeric; one Undo restores.
// 179c RPC table.paste_tsv of the same clipboard text: the same, one Undo restores.
// 179d "hello world" as one cell and as several lines stays in one column (GUI and RPC).
// 179e Blank-separated numbers ("1 2 3\n4 5 6") still give three columns (GUI and RPC).
// 179f Numbers mixed with missing tokens (NaN, --, #N/A) still split; the missing ones are
//      empty cells (GUI and RPC).
// 179g A header line above blank-separated numbers ("Time Stress\n0 1.2\n1 2.3", as copied from
//      a text file) gives two named columns as before R8X-02 (GUI and RPC).
//
// R9P-01: the R8X-02 rule (every token a number) left whole tables as one text column: two
// header lines (name / unit), units with blanks ("Strain (%)"), a text column ("A 1.2 3.4"), one
// text cell among the numbers ("5 x") or a header with fewer words than the data ("Stress\n1 2").
// The rule is turned round: lines are split at their blanks as before R8X-02 (9db7c1e0) unless
// they hold no number at all (words, sentences) or are a title over one column; a date followed
// by a clock time stays one cell, so a date/time column next to numbers splits right.
// R9P-02: the full-width space (U+3000) and the no-break space split as the ASCII blank.
//
// 179a also the tokens of Table::splitPastedLineAtBlanks (date + time one cell, quotes, U+3000).
// 179h 309 texts give, through the GUI and table.paste_tsv (header=true and header=false),
//      into an empty worksheet and over a worksheet of numbers, the columns, types, values,
//      names and units that 9db7c1e0 gave (the strings were taken from a 9db7c1e0 build),
//      except where the paste changed on purpose (each noted with the 9db7c1e0 string).
// 179i "1<U+3000>2\n3<U+3000>4" and the no-break space give two numeric columns (GUI and RPC).
// 179j "2026-12-11 10:20:30.000 5" lines fill the date/time column and the number column next to
//      it (GUI and RPC, '-' and '/' dates); one Undo restores.
// 179k table.paste_tsv of blank-aligned lines with leading blanks ("  1.0   2.0") gives two
//      columns, not empty cells for every extra blank.
//
// R10Q-01: R9P-01 took a title over one column only when the title held no number, so
// "Sample 1\n1.2\n1.3", "Al 7075\nMPa\n1.2" or "No. 1\n..." were split at the title's blank:
// the column was named "Sample", a column "1" was added, and over existing data the column to
// the right was emptied (table.paste_tsv header=false wrote "7075" there). The 9db7c1e0 rule is
// back: one to three title lines, none of them one value, over data lines of one token each
// stay one column; table.paste_tsv keeps one line as one cell, as 9db7c1e0 did.
// R10Q-03: table.paste_tsv split the text at every line break before reading the quotes, so
// "\"a\nb\" 1\n2 3" lost its columns; it now takes the records of the GUI paste
// (Table::splitPastedRecords). And a '#' below the first line ("#1 100") was skipped as a
// comment, leaving "Sample Stress\n#1 100\n#2 200" one text column; only leading '#' lines are
// comments now. 179a checks the rule and the records, 179h the pastes.
// R11V-01: the R10Q-01 title test took any line that was not one value for a title line, so a
// table whose last line had fewer values ("Time Load\n0 1\n1 2\n2", "1 2\n3 4\n5 6\n7") became
// one text column, and "Strain Stress\n% MPa\n0.1 100\n0.2" lost "0.1 100" into the title. A
// title line now holds a word (a token that is not a number, date/time or missing value).
// R11V-02: a '"' alone at the start of a cell (the ditto mark) opened a quoted cell, so two of
// them joined the lines between them and a row was lost ("Name Value\nA 1\n\" 2\n\" 3"); it is
// a value now (Table::pastedQuoteOpensCell), in the GUI paste and in table.paste_tsv.
// 179a checks the rule, the tokens and the records, 179h the pastes.
// R12Z-01: R11V-02 took every '"' that a blank or a line break follows for the ditto mark, so
// quoted cells that start with a blank (R's write.csv, LibreOffice "quote all text cells":
// "\" a, b\",1", "\" a\"\t1", "\" a b\" 1", "A\t\" \"\nB\t1") kept their quotes or were split
// at the ',' inside, and Excel cells of several lines that start with a blank or a line break
// ("\" indented\nline2\"\t1") split into two records. Such a '"' opens a quoted cell again
// when a closing quote ends a cell after it, as in 9db7c1e0; the ditto marks of R11V-02 stay
// values. 179a checks the rule and the records, 179h the pastes.
// R13Y-01..03: the R12Z-01 rule still left separated cells that start with a blank or a line
// break broken when they hold a line break ("1,\" multi\nline\",4": the id column got
// "line\"", the columns shifted) or a tab ("1\t\" a\tb\"\t2": four columns), and a one-column
// table.paste_tsv kept the quotes of "\" a \"" (and put "\" \"" in the units). The quotes are
// now read by the rule of the separator, which is found first (Table::pastedSeparator): tab,
// ',' and ';' text as in 9db7c1e0 (RFC 4180), a '"' being the ditto mark only when the
// separator follows it or no closing quote ends a cell after it; text split at its blanks by
// the R11V-02 / R12Z-01 rule. table.paste_tsv writes the lines of a one-column paste as quoted
// cells. 179a checks the rule and the separator; 179h holds every text of the R11V, R12Z and
// R13Y comparisons with a 9db7c1e0 build.
// R14K-01: R13Y-01 took a closing quote at the start of a line, or right after a separator over
// a line break, for the start of a later cell, so a cell whose text ends with a line break
// (Excel's Alt+Enter at the end, R and LibreOffice "...\n": "1\t\"first\nsecond\n\"\t10")
// split and its row shifted into the next columns. That reading is kept for a '"' that only
// blanks follow up to the end of its line or to a separator (the ditto mark); after text the
// quote closes the cell, as in 70aa2ac7 and 9db7c1e0.
// R14K-02: an inch mark at the end of a later line ("Item\tSize\nA\t5\"\nB\t\"\nC\t6\"") closed
// the ditto mark of "B" as a quote, and the row "C" was lost into the cell. A '"' that ends its
// line is the ditto mark when a separator comes on a later line before the next '"' and none
// follows that '"'. 179a checks the rule; 179h holds the 60 texts of the R14K comparison.

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "PythonAutomationServer.h"
#include "Table.h"
#include "core/column/Column.h"
#include "future/table/future_Table.h"

#include <QApplication>
#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QJsonObject>
#include <QMimeData>
#include <QThread>
#include <QUndoStack>

#include <cmath>
#include <iostream>
#include <string>

namespace {

int g179Failures = 0;

#define CHECK179(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 179" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g179Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractive179
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractive179()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractive179()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppOwner179
{
    ApplicationWindow *win = nullptr;
    explicit AppOwner179(ApplicationWindow *w) : win(w)
    {
        win->setHeadlessMode(true);
        win->applyUserSettings();
        win->confirmCloseTable = false;
        win->confirmCloseMatrix = false;
        win->confirmClosePlot2D = false;
        win->confirmClosePlot3D = false;
        win->confirmCloseFolder = false;
        win->confirmCloseNotes = false;
    }
    ~AppOwner179()
    {
        win->savedProject();
        win->setOleEmbeddedMode(true);
        delete win;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    AppOwner179(const AppOwner179 &) = delete;
    AppOwner179 &operator=(const AppOwner179 &) = delete;
    ApplicationWindow *operator->() const { return win; }
};

//! Saves the system clipboard on entry and puts it back on exit.
struct ClipboardGuard179
{
    QMimeData *saved = nullptr;
    bool wasEmpty = true;
    ClipboardGuard179()
    {
        saved = new QMimeData;
        if (QClipboard *cb = QApplication::clipboard()) {
            if (const QMimeData *md = cb->mimeData()) {
                for (const QString &fmt : md->formats()) {
                    saved->setData(fmt, md->data(fmt));
                    wasEmpty = false;
                }
            }
        }
    }
    ~ClipboardGuard179()
    {
        QClipboard *cb = QApplication::clipboard();
        if (!cb) {
            delete saved;
            return;
        }
        if (wasEmpty) {
            delete saved;
            cb->clear();
        } else {
            cb->setMimeData(saved);
        }
        QCoreApplication::processEvents();
    }
    ClipboardGuard179(const ClipboardGuard179 &) = delete;
    ClipboardGuard179 &operator=(const ClipboardGuard179 &) = delete;
};

//! Puts text on the clipboard; retries while another process holds the clipboard open.
bool setClipboardText179(const QString &text)
{
    for (int attempt = 0; attempt < 20; ++attempt) {
        auto *md = new QMimeData;
        md->setText(text);
        QApplication::clipboard()->setMimeData(md);
        QCoreApplication::processEvents();
        if (QApplication::clipboard()->text() == text)
            return true;
        QThread::msleep(100);
    }
    return false;
}

//! Copies the selection of \a t and returns the clipboard text (retried while the clipboard
//! is held by another process).
QString copySelection179(Table *t)
{
    const QString sentinel = QStringLiteral("__sentinel179__");
    for (int attempt = 0; attempt < 20; ++attempt) {
        setClipboardText179(sentinel);
        t->copySelection();
        QCoreApplication::processEvents();
        const QString text = QApplication::clipboard()->text();
        if (!text.isEmpty() && text != sentinel)
            return text;
        QThread::msleep(100);
    }
    return QString();
}

struct Rpc179
{
    PythonAutomationServer *srv = nullptr;
    int id = 17900;
    QJsonObject call(const QString &method, const QJsonObject &params)
    {
        QJsonObject req;
        req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
        req[QStringLiteral("id")] = ++id;
        req[QStringLiteral("method")] = method;
        req[QStringLiteral("params")] = params;
        return srv ? srv->handleRpcRequest(req) : QJsonObject();
    }
    bool pasteTsv(Table *t, const QString &text, int row = 0, int col = 0)
    {
        const QJsonObject r = call(QStringLiteral("table.paste_tsv"),
                                   QJsonObject { { "table", t->name() },
                                                 { "text", text },
                                                 { "header", false },
                                                 { "start_row", row },
                                                 { "start_col", col } });
        QCoreApplication::processEvents();
        return r.contains(QStringLiteral("result"));
    }
};

QDateTime src179(int r)
{
    return QDateTime(QDate(2026, 12, 11).addDays(r), QTime(10, 20, 30, 0));
}

QDateTime old179(int r)
{
    return QDateTime(QDate(2000, 1, 1).addDays(r), QTime(0, 0, 0, 0));
}

std::string dt179(Column *c, int r)
{
    if (!c || c->isInvalid(r))
        return "<empty>";
    return c->dateTimeAt(r).toString(QStringLiteral("yyyy-MM-dd hh:mm:ss.zzz")).toStdString();
}

//! "DT + Val" worksheet: a date/time column and Val = 10, 20, 30, 40.
Table *makeDtVal179(ApplicationWindow *w, const QString &name, bool srcDates)
{
    Table *t = w->newTable(name, 4, 2);
    if (!t)
        return nullptr;
    t->setColumnType(0, SciDAVis::ColumnMode::DateTime);
    for (int r = 0; r < 4; ++r) {
        t->column(0)->setDateTimeAt(r, srcDates ? src179(r) : old179(r));
        t->setCell(r, 1, double((r + 1) * 10));
    }
    QCoreApplication::processEvents();
    return t;
}

//! The date/time column holds \a dt(r) and Val is untouched; \a why says what differs.
template<typename F>
bool dtValIntact179(Table *t, F dt, std::string *why)
{
    if (!t || t->numCols() != 2) {
        *why = "column count " + std::to_string(t ? t->numCols() : -1) + " (want 2)";
        return false;
    }
    Column *d = t->column(0);
    Column *v = t->column(1);
    if (d->columnMode() != SciDAVis::ColumnMode::DateTime
        || v->columnMode() != SciDAVis::ColumnMode::Numeric) {
        *why = "column types " + std::to_string(int(d->columnMode())) + "/"
                + std::to_string(int(v->columnMode()));
        return false;
    }
    for (int r = 0; r < 4; ++r) {
        if (d->isInvalid(r) || d->dateTimeAt(r) != dt(r)) {
            *why = "DT row " + std::to_string(r + 1) + " is " + dt179(d, r);
            return false;
        }
        if (v->isInvalid(r) || std::abs(v->valueAt(r) - double((r + 1) * 10)) > 1e-12) {
            *why = "Val row " + std::to_string(r + 1) + " is '" + t->text(r, 1).toStdString()
                    + "'";
            return false;
        }
    }
    return true;
}

QUndoStack *undoOf179(Table *t)
{
    return (t && t->d_future_table) ? t->d_future_table->undoStack() : nullptr;
}

//! One-column worksheet check: \a texts in column 0 from row 0, column 1 still 1, 2, 3.
bool textColIntact179(Table *t, const QStringList &texts, std::string *why)
{
    if (!t || t->numCols() != 2) {
        *why = "column count " + std::to_string(t ? t->numCols() : -1) + " (want 2)";
        return false;
    }
    for (int r = 0; r < texts.size(); ++r) {
        if (t->text(r, 0) != texts.at(r)) {
            *why = "row " + std::to_string(r + 1) + " is '" + t->text(r, 0).toStdString() + "'";
            return false;
        }
    }
    Column *v = t->column(1);
    if (v->columnMode() != SciDAVis::ColumnMode::Numeric) {
        *why = "column 2 is no longer numeric";
        return false;
    }
    for (int r = 0; r < 3; ++r) {
        if (v->isInvalid(r) || std::abs(v->valueAt(r) - double(r + 1)) > 1e-12) {
            *why = "column 2 row " + std::to_string(r + 1) + " is '"
                    + t->text(r, 1).toStdString() + "'";
            return false;
        }
    }
    return true;
}

Table *makeTextNum179(ApplicationWindow *w, const QString &name)
{
    Table *t = w->newTable(name, 3, 2);
    if (!t)
        return nullptr;
    t->setColumnType(0, SciDAVis::ColumnMode::Text);
    const QStringList init { QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c") };
    for (int r = 0; r < 3; ++r) {
        t->column(0)->setTextAt(r, init.at(r));
        t->setCell(r, 1, double(r + 1));
    }
    QCoreApplication::processEvents();
    return t;
}

//! Column count, then per column: type | short name | long name | unit | the cells ('-' empty).
QString describe179(Table *t)
{
    if (!t)
        return QStringLiteral("<no table>");
    QStringList parts;
    parts << QStringLiteral("%1 cols").arg(t->numCols());
    for (int c = 0; c < t->numCols(); ++c) {
        Column *col = t->column(c);
        QStringList cells;
        for (int r = 0; r < t->numRows(); ++r)
            cells << (col->isInvalid(r) ? QStringLiteral("-") : t->text(r, c));
        while (!cells.isEmpty() && cells.last() == QLatin1String("-"))
            cells.removeLast();
        parts << QStringLiteral("%1|%2|%3|%4|%5")
                         .arg(int(col->columnMode()))
                         .arg(t->colLabel(c), col->longName(), col->units(),
                              cells.join(QLatin1Char(',')));
    }
    return parts.join(QStringLiteral(" ; "));
}

bool gridIs179(Table *t, const QVector<QVector<double>> &want, std::string *why)
{
    const int rows = want.size();
    const int cols = want.isEmpty() ? 0 : want.first().size();
    if (!t || t->numCols() != cols) {
        *why = "column count " + std::to_string(t ? t->numCols() : -1) + " (want "
                + std::to_string(cols) + ")";
        return false;
    }
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            Column *col = t->column(c);
            if (col->columnMode() != SciDAVis::ColumnMode::Numeric) {
                *why = "column " + std::to_string(c + 1) + " is not numeric";
                return false;
            }
            const double w = want[r][c];
            const bool wantEmpty = std::isnan(w);
            if (wantEmpty != col->isInvalid(r)
                || (!wantEmpty && std::abs(col->valueAt(r) - w) > 1e-12)) {
                *why = "cell (" + std::to_string(r + 1) + "," + std::to_string(c + 1) + ") is '"
                        + t->text(r, c).toStdString() + "'";
                return false;
            }
        }
    }
    return true;
}

//! A 3x3 worksheet of numbers: row r, column c holds 10 * (c + 1) + r + 1 (11..33).
Table *makeNumbers179(ApplicationWindow *w, const QString &name)
{
    Table *t = w->newTable(name, 3, 3);
    if (!t)
        return nullptr;
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c)
            t->setCell(r, c, double(10 * (c + 1) + r + 1));
    QCoreApplication::processEvents();
    return t;
}

//! Ctrl+V of \a text at A1.
void guiPaste179(Table *t, const QString &text)
{
    t->deselectAll();
    t->setCellsSelected(0, 0, 0, 0, true);
    t->pasteText(text);
    QCoreApplication::processEvents();
}

} // namespace

int runSuite179PasteBlankSplitOnlyForNumbers(ApplicationWindow *mw)
{
    Q_UNUSED(mw)
    std::cout << "[INFO] Running Suite 179: a paste is split at blanks only when all tokens are "
                 "numbers / missing values; a copied date/time column pastes back intact "
                 "(R8X-02)...\n";
    g179Failures = 0;
    NonInteractive179 nonInteractive;
    ClipboardGuard179 clipGuard;

    // ---- 179a: the shared rule --------------------------------------------------------------
    {
        struct Rule179
        {
            const char *text;
            bool split;
        };
        const Rule179 rules[] = {
            { "1 2 3\n4 5 6", true },
            { "1 2 3", true },
            { "1   2\t", true },
            { "1 NaN 3\n-- 5 #N/A", true },
            { "1e3 -2.5 +4\n\n7 8 9", true },
            { "# x y\n1 2\n3 4", true },
            { "\"1\" \"2\"", true },
            { "1,5 2,5\n3,5 4,5", true }, // decimal commas, read as the paste reads them
            { "\xEF\xBC\x91 \xEF\xBC\x92", true }, // full-width digits "１ ２"
            { "1e400 2", true }, // an overflowing number is a missing value
            { "2026-12-11 10:20:30.000\n2026-12-12 10:20:30.000", false },
            { "2026-12-11 10:20:30.000", false },
            { "hello world", false },
            { "hello world\nfoo bar baz", false },
            { "x y\n1 2\n3 4", true },
            { "Time Stress\n0 1.2\n1 2.3", true },
            { "x y\n1 2", true },
            { "x y\n1 NaN\n-- 2", true },
            { "# comment\nx y\n1 2", true },
            // R9P-01: split again, as before R8X-02
            { "x y z\n1 2", true },
            { "x y\n1 2\n3 4 5", true },
            { "Stress\n1 2\n3 4", true },
            { "Stress\n1 2", true },
            { "x y\n1 2 3", true },
            { "x y\n1 2\nfoo bar", true },
            { "1 2\n3 apple", true },
            { "1 2\n3 4\n5 x", true },
            { "1 2 A", true },
            { "A 1.2 3.4\nB 5.6 7.8", true },
            { "Time Stress\ns MPa\n0 1.2", true },
            { "Strain (%) Stress (MPa)\n0.1 100", true },
            { "10:20 30", true },
            // R9P-02: full-width space, no-break space
            { "1\xE3\x80\x80"
              "2\n3\xE3\x80\x80"
              "4",
              true },
            { "1\xC2\xA0"
              "2",
              true },
            // a date/time next to a number
            { "2026-12-11 10:20:30.000 5\n2026-12-12 10:20:30.000 6", true },
            { "Time Value\n2026-12-11 10:20:30.000 5", true },
            // not split: a title over one column, words only, one token per line
            { "hello world\n1", false },
            { "Stress (MPa)\n1\n2", false },
            { "Name\nUnit\nsample A\n1\n2", false },
            { "hello world\nthis is a sentence\nend of text", false },
            { "Time Value\n2026-12-11 10:20:30.000", false },
            { "Time Value\n2026-12-11 10:20:30.000\n2026-12-12 10:20:30.000", false },
            { "2026/12/11 10:20 PM\n2026/12/12 10:20 AM", false },
            { "42", false },
            { "42\n43", false },
            { "", false },
            // R10Q-01: a title over one column, whatever it holds, as in 9db7c1e0
            { "Sample 1\n1.2\n1.3", false },
            { "Al 7075\nMPa\n1.2\n1.3", false },
            { "Day 1\n1.2\n1.3", false },
            { "No. 1\n1.2\n1.3", false },
            { "Specimen No. 3\n1.2\n1.3", false },
            { "Sample 1\nMPa\n1.2\n1.3", false },
            { "Day 1\nDay 2\n1.2\n1.3", false },
            { "Sample 1\n1.2\n\n1.3", false },
            { "Sample 1\n1.2\nNaN\n1.3", false },
            { "Sample 1\n--\n1.3", false },
            { "# note\nSample 1\n1.2\n1.3", false },
            { "Sample\xE3\x80\x80"
              "1\n1.2\n1.3",
              false },
            { "Name x\nUnit y\nComment z\n1\n2", false },
            // R11V-01: a title line holds a word; lines of values only are data and split
            { "1 2\n3\n4", true },
            { "x\n1 2\n3", true },
            { "Time Load\n0 1\n1 2\n2", true },
            { "1 2\n3 4\n5 6\n7", true },
            { "x y z\n1 2 3\n4 5 6\n7", true },
            { "x y\n1 2\n3 4\n5\n6\n7", true },
            { "Temp Res\n300 1.2\n301 1.3\n302", true },
            { "Strain Stress\n% MPa\n0.1 100\n0.2", true },
            { "0.0 1.5\n0.1 1.6\n0.2", true },
            { "x y\n1 2\n3", true },
            { "Time Load\n0 1\n1 2\nNaN", true },
            { "Sample 1\nMPa\n1.2", false },
            // ... but not when a title line is one value, nor over two tokens, as in 9db7c1e0
            { "1\n2 3\n4", true },
            { "Stress\n1\n2 3\n4", true },
            { "Sample 1\n1.2\n1.3 1.4", true },
            { "Sample 1\n1.2 1.3", true },
            { "Day 1", true },
            { "No. 1", true },
            { "Specimen No. 3", true },
            { "x 1\ny 2\nz 3", true },
            // R10Q-03: '#' below the first line is a cell; a quoted line break stays in its cell
            { "Sample Stress\n#1 100\n#2 200", true },
            { "\"a\nb\" 1\n2 3", true },
        };
        for (const Rule179 &k : rules) {
            const QStringList lines = Table::splitPastedRecords(QString::fromUtf8(k.text));
            CHECK179(Table::pastedLinesSplitAtBlanks(lines) == k.split,
                     "a: '" << k.text << "' should " << (k.split ? "" : "not ")
                            << "be split at its blanks");
        }

        struct Tokens179
        {
            const char *line;
            QStringList cells;
        };
        const Tokens179 tokens[] = {
            { "2026-12-11 10:20:30.000 5", { "2026-12-11 10:20:30.000", "5" } },
            { "5 2026-12-11 10:20:30.000", { "5", "2026-12-11 10:20:30.000" } },
            { "2026/12/11 10:20 PM 3", { "2026/12/11 10:20 PM", "3" } },
            { "2024/01/02 (Tue) 10:00 7", { "2024/01/02 (Tue) 10:00", "7" } },
            { "11.12.2026 10:20:30 1.5", { "11.12.2026 10:20:30", "1.5" } },
            { "2026-12-11 10:20:30:123 4", { "2026-12-11 10:20:30:123", "4" } },
            { "2026-12-11 5", { "2026-12-11", "5" } },
            { "10:20 30", { "10:20", "30" } },
            { "  1.0   2.0", { "1.0", "2.0" } },
            { "1\xE3\x80\x80"
              "2",
              { "1", "2" } },
            { "1\xC2\xA0\xC2\xA0"
              "2",
              { "1", "2" } },
            { "\"a b\" 1", { "\"a b\"", "1" } },
            { "\"abc 1", { "\"abc", "1" } },
            { "hello world", { "hello", "world" } },
            // R11V-02: a '"' followed by a blank is a value (the ditto mark)
            { "\" 2", { "\"", "2" } },
            { "\" 2 \"x\"", { "\"", "2", "\"x\"" } },
            { "5\" pipe", { "5\"", "pipe" } },
            // R12Z-01: a quoted cell that starts with a blank is one cell, as in 9db7c1e0
            { "\" a b\" 1", { "\" a b\"", "1" } },
            { "\" 1 \" 2", { "\"", "1", "\"", "2" } },
        };
        for (const Tokens179 &k : tokens) {
            const QStringList got = Table::splitPastedLineAtBlanks(QString::fromUtf8(k.line));
            CHECK179(got == k.cells,
                     "a: '" << k.line << "' gave the cells '"
                            << got.join(QStringLiteral("|")).toStdString() << "'");
        }

        // the records of the pasted text (R10Q-03): a quoted line break stays in its record
        struct Records179
        {
            const char *text;
            QStringList records;
        };
        const Records179 records[] = {
            { "\"a\nb\" 1\n2 3", { "\"a\nb\" 1", "2 3" } },
            { "\"a\r\nb\" 1\r\n2 3", { "\"a\nb\" 1", "2 3" } },
            { "1 2\r3 4\n", { "1 2", "3 4", "" } },
            { "\"abc 1\n2 3", { "\"abc 1", "2 3" } }, // an unclosed quote is a character
            { "x\t\"p\nq\"\n1\t2", { "x\t\"p\nq\"", "1\t2" } },
            // R11V-02: two lone '"' (ditto marks) do not join the lines between them
            { "Name Value\nA 1\n\" 2\n\" 3", { "Name Value", "A 1", "\" 2", "\" 3" } },
            { "x y\n1 2\n\" 3\n4 5\n\" 6", { "x y", "1 2", "\" 3", "4 5", "\" 6" } },
            { "Name\tValue\nA\t1\n\"\t2\n\"\t3", { "Name\tValue", "A\t1", "\"\t2", "\"\t3" } },
            { "Name\nA\n\"\n\"\nB", { "Name", "A", "\"", "\"", "B" } },
            { "a,\",\"\nb,\";\"", { "a,\",\"", "b,\";\"" } },
            { "Size\n5\"\n6\"", { "Size", "5\"", "6\"" } },
            // R12Z-01: an Excel cell of several lines that starts with a blank or a line break
            { "Name\tValue\n\" indented\nline2\"\t1\nB\t2",
              { "Name\tValue", "\" indented\nline2\"\t1", "B\t2" } },
            { "Name\tValue\n\"\nline2\"\t1\nB\t2", { "Name\tValue", "\"\nline2\"\t1", "B\t2" } },
            { "Name\tValue\nA\t\"\nline2\"\nB\t2", { "Name\tValue", "A\t\"\nline2\"", "B\t2" } },
            // ... but ditto marks in tab-separated lines are not joined
            { "x\ty\n1\t2\n\"\t3\n4\t5\n\"\t6", { "x\ty", "1\t2", "\"\t3", "4\t5", "\"\t6" } },
            { "x\ty\n1\t\"\n2\t\"\n3\t4", { "x\ty", "1\t\"", "2\t\"", "3\t4" } },
            { "\" 2\n\" 3", { "\" 2", "\" 3" } },
        };
        for (const Records179 &k : records) {
            const QStringList got = Table::splitPastedRecords(QString::fromUtf8(k.text));
            CHECK179(got == k.records,
                     "a: '" << k.text << "' gave the records '"
                            << got.join(QStringLiteral("|")).toStdString() << "'");
        }

        // R12Z-01: a '"' that a blank or a line break follows opens a quoted cell when a closing
        // quote ends a cell after it (R's write.csv, LibreOffice "quote all text cells", Excel
        // cells of several lines), as in 9db7c1e0; otherwise it is the ditto mark (R11V-02)
        struct Opens179
        {
            const char *text;
            int at;
            bool opens;
        };
        const Opens179 opens[] = {
            { "\" leading space\",1", 0, true },
            { "\" a, b\",1", 0, true },
            { "\" a; b\";1", 0, true },
            { "\" a\"\t1", 0, true },
            { "\" a b\" 1", 0, true },
            { "\" a\"", 0, true },
            { "A\t\" \"\nB\t1", 2, true },
            { "\" indented\nline2\"\t1", 0, true },
            { "\"\nline2\"\t1", 0, true },
            { "A\t\"\nline2\"\nB\t2", 2, true },
            { "\"\t2", 0, false },
            { "\" 2\n\" 3", 0, false },
            { "\" 1 \" 2", 0, false },
            { "A 1 a\n\" 2 \"", 6, false },
            { "\" 2 \"x\"", 0, false },
            { "\" \t2", 0, false },
            { "\" a b \" 1", 0, false },
            { "1\t\"\n2\t\"", 2, false },
            { "x\ty\n\"\n\"\t3", 4, false },
            { "Name\nA\n\"\n\"\nB", 7, false },
            { "A\n\"\nline2\"\nB", 2, false },
            { "\" 2", 0, false },
            { "\"", 0, false },
            // R13Y-01/02: separated cells that start with a blank or a line break are quoted
            // cells, as in 9db7c1e0, over line breaks and with a tab inside too
            { "1,\" a\nb\",2", 2, true },
            { "1;\" a\nb\";2", 2, true },
            { "1,\"\nstarts with newline\",2", 2, true },
            { "1,\" a\r\nb\"", 2, true },
            { "3,\" multi\nline\",4", 2, true },
            { "1\t\" a\tb\"\t2", 2, true },
            { "x,\",\",y", 2, true },
            { "\"a, b\" 1\n\"c, d\" 2", 0, true },
            { "\"\"\"\"\t1", 0, true },
            // ... and the ditto marks of separated text stay values
            { "x\ty\n1\t\"\n2\t3\n\"\t4", 6, false },
            { "B\t\"\nC\t6", 2, false },
            { "A,1\n\" ,2\n\" ,3", 4, false },
            { "A,1\n\",2\n\",3", 4, false },
            { "Name\tVal\nA\t1\n\" \t2\n\" \t3", 13, false },
            { "1\t\"\r\n2\t\"", 2, false },
            { "\"abc\"x\t1", 0, false },
            // R14K-01: a cell whose text ends with a line break (Excel's Alt+Enter, R and
            // LibreOffice "...\n") is a quoted cell: its closing quote at the start of a line or
            // after a separator over a line break closes it
            { "\"abc\n\"\t1", 0, true },
            { "A\tB\n\"a\n\n\"\t1", 4, true },
            { "x,y\n\"Tottori,\nJapan,\",1", 4, true },
            { "\"x\n\",1", 0, true },
            { "\"x\n\",\"1\"", 0, true },
            { "x;y\n\"a\n\";1", 4, true },
            { "id\tmemo\tv\n1\t\"first\nsecond\n\"\t10", 12, true },
            { "A\tB\r\n\"abc\n\"\t1", 5, true },
            { "\"a\tb\nc\"\t1", 0, true },
            { "\"Tottori,\nJapan\",1", 0, true },
            // R14K-02: a ditto mark at the end of its line, and a separator on a later line
            // before the next '"' (an inch mark at the end of a later line): a value
            { "Item\tSize\nA\t5\"\nB\t\"\nC\t6\"", 17, false },
            { "B,\"\nC,6\"", 2, false },
            { "B\t\"\nC\t10\", sch40", 2, false },
            // ... but a cell that starts with a line break and ends before the separator stays
            // quoted, as in 9db7c1e0
            { "x\ty\n\"\n1\t2\"\t3", 4, true },
        };
        for (const Opens179 &k : opens) {
            // the '"' read by the rule of the separator that the paste finds (R13Y-01)
            const QString s = QString::fromUtf8(k.text);
            const QChar sep = Table::pastedSeparator(s);
            CHECK179(Table::pastedQuoteOpensCell(s, k.at, sep) == k.opens,
                     "a: the '\"' at " << k.at << " of '" << k.text << "' should "
                                      << (k.opens ? "" : "not ") << "open a quoted cell");
        }
        struct Sep179
        {
            const char *text;
            char sep;
        };
        const Sep179 seps[] = {
            { "\"id\",\"note\",\"v\"\n1,\"see\n next\",2\n3,\" multi\nline\",4", ',' },
            { "id\tcomment\tv\n1\t\" a\tb\"\t2", '\t' },
            { "\"a\tb\",1", ',' },
            { "\"a, b\" 1\n\"c, d\" 2", ' ' },
            { "\"id\";\"comment\"\n1;\" a\nb\";2", ';' },
            { "Name Value\nA 1\n\" 2\n\" 3", ' ' },
            { "A,1\n\",2\n\",3", ',' },
            { "x\ty\n\"\n\"\t3", '\t' },
        };
        for (const Sep179 &k : seps) {
            const QChar got = Table::pastedSeparator(QString::fromUtf8(k.text));
            CHECK179(got == QLatin1Char(k.sep),
                     "a: the separator of '" << k.text << "' is '"
                                             << QString(got).toStdString() << "'");
        }
    }

    {
        AppOwner179 w(new ApplicationWindow());
        Rpc179 rpc;
        rpc.srv = w->pythonAutomationServer();
        CHECK179(rpc.srv != nullptr, ": automation server");
        if (!rpc.srv)
            return 1;

        // ---- 179b: GUI copy of a date/time column, pasted back -------------------------------
        Table *src = makeDtVal179(w.win, QStringLiteral("R8X179Src"), true);
        CHECK179(src != nullptr, "b: source worksheet");
        if (!src)
            return 1;
        src->deselectAll();
        src->setCellsSelected(0, 0, 3, 0, true);
        const QString clip = copySelection179(src);
        CHECK179(clip.contains(QStringLiteral("2026-12-11 10:20:30"))
                         && !clip.contains(QLatin1Char('\t')),
                 "b: copy of the date/time column gave '" << clip.toStdString() << "'");

        std::string why;
        {
            // back onto itself (Ctrl+V at the first cell of the column)
            CHECK179(setClipboardText179(clip), "b: clipboard is busy");
            src->deselectAll();
            src->setCellsSelected(0, 0, 0, 0, true);
            src->pasteSelection();
            QCoreApplication::processEvents();
            CHECK179(dtValIntact179(src, src179, &why),
                     "b: pasting the copied column back onto itself: " << why);
        }
        {
            Table *dst = makeDtVal179(w.win, QStringLiteral("R8X179Gui"), false);
            QUndoStack *us = undoOf179(dst);
            CHECK179(dst && us, "b: target worksheet");
            if (dst && us) {
                us->clear();
                CHECK179(setClipboardText179(clip), "b: clipboard is busy");
                dst->deselectAll();
                dst->setCellsSelected(0, 0, 0, 0, true);
                dst->pasteSelection();
                QCoreApplication::processEvents();
                CHECK179(dtValIntact179(dst, src179, &why),
                         "b: Ctrl+V of the copied column into DT + Val: " << why);
                CHECK179(us->index() == 1,
                         "b: the paste made " << us->index() << " Undo steps (want 1)");
                us->undo();
                QCoreApplication::processEvents();
                CHECK179(dtValIntact179(dst, old179, &why), "b: after Undo: " << why);
                us->redo();
                QCoreApplication::processEvents();
                CHECK179(dtValIntact179(dst, src179, &why), "b: after Redo: " << why);
            }
        }

        // ---- 179c: the same text through table.paste_tsv -------------------------------------
        {
            Table *dst = makeDtVal179(w.win, QStringLiteral("R8X179Rpc"), false);
            QUndoStack *us = undoOf179(dst);
            CHECK179(dst && us, "c: target worksheet");
            if (dst && us) {
                us->clear();
                CHECK179(rpc.pasteTsv(dst, clip), "c: table.paste_tsv failed");
                CHECK179(dtValIntact179(dst, src179, &why),
                         "c: table.paste_tsv of the copied column into DT + Val: " << why);
                CHECK179(us->index() == 1,
                         "c: the paste made " << us->index() << " Undo steps (want 1)");
                us->undo();
                QCoreApplication::processEvents();
                CHECK179(dtValIntact179(dst, old179, &why), "c: after Undo: " << why);
            }
            // CRLF, as the Windows clipboard hands it over
            Table *dst2 = makeDtVal179(w.win, QStringLiteral("R8X179RpcCrlf"), false);
            if (dst2) {
                QString crlf = clip;
                crlf.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
                crlf.replace(QLatin1Char('\n'), QStringLiteral("\r\n"));
                CHECK179(rpc.pasteTsv(dst2, crlf), "c: table.paste_tsv (CRLF) failed");
                CHECK179(dtValIntact179(dst2, src179, &why), "c: CRLF text: " << why);
            }
        }

        // ---- 179d: words stay one cell per line ----------------------------------------------
        {
            const QString one = QStringLiteral("hello world");
            const QString many = QStringLiteral("hello world\nfoo bar baz\nlast one");
            Table *g1 = makeTextNum179(w.win, QStringLiteral("R8X179Words1"));
            Table *g2 = makeTextNum179(w.win, QStringLiteral("R8X179Words2"));
            Table *r1 = makeTextNum179(w.win, QStringLiteral("R8X179Words3"));
            Table *r2 = makeTextNum179(w.win, QStringLiteral("R8X179Words4"));
            CHECK179(g1 && g2 && r1 && r2, "d: worksheets");
            if (g1 && g2 && r1 && r2) {
                QUndoStack *us = undoOf179(g2);
                us->clear();
                g1->deselectAll();
                g1->setCellsSelected(0, 0, 0, 0, true);
                g1->pasteText(one);
                g2->deselectAll();
                g2->setCellsSelected(0, 0, 0, 0, true);
                g2->pasteText(many);
                QCoreApplication::processEvents();
                CHECK179(textColIntact179(g1, { one, QStringLiteral("b") }, &why),
                         "d: GUI paste of 'hello world': " << why);
                const QStringList manyCells { QStringLiteral("hello world"),
                                              QStringLiteral("foo bar baz"),
                                              QStringLiteral("last one") };
                CHECK179(textColIntact179(g2, manyCells, &why),
                         "d: GUI paste of three lines of words: " << why);
                us->undo();
                QCoreApplication::processEvents();
                CHECK179(textColIntact179(g2,
                                          { QStringLiteral("a"), QStringLiteral("b"),
                                            QStringLiteral("c") },
                                          &why),
                         "d: after Undo of the GUI paste: " << why);

                CHECK179(rpc.pasteTsv(r1, one), "d: table.paste_tsv failed");
                CHECK179(rpc.pasteTsv(r2, many), "d: table.paste_tsv failed");
                CHECK179(textColIntact179(r1, { one, QStringLiteral("b") }, &why),
                         "d: table.paste_tsv of 'hello world': " << why);
                CHECK179(textColIntact179(r2, manyCells, &why),
                         "d: table.paste_tsv of three lines of words: " << why);
            }
        }

        // ---- 179e: blank-separated numbers still split ---------------------------------------
        {
            const QString text = QStringLiteral("1 2 3\n4 5 6");
            const QVector<QVector<double>> want { { 1, 2, 3 }, { 4, 5, 6 } };
            Table *g = w->newTable(QStringLiteral("R8X179NumGui"), 2, 1);
            Table *r = w->newTable(QStringLiteral("R8X179NumRpc"), 2, 1);
            CHECK179(g && r, "e: worksheets");
            if (g && r) {
                QUndoStack *us = undoOf179(g);
                us->clear();
                g->deselectAll();
                g->setCellsSelected(0, 0, 0, 0, true);
                g->pasteText(text);
                QCoreApplication::processEvents();
                CHECK179(gridIs179(g, want, &why), "e: GUI paste of '1 2 3\\n4 5 6': " << why);
                us->undo();
                QCoreApplication::processEvents();
                CHECK179(g->numCols() == 1 && g->column(0)->isInvalid(0),
                         "e: Undo did not take the pasted columns away");
                CHECK179(rpc.pasteTsv(r, text), "e: table.paste_tsv failed");
                CHECK179(gridIs179(r, want, &why),
                         "e: table.paste_tsv of '1 2 3\\n4 5 6': " << why);
            }
        }

        // ---- 179f: numbers with missing tokens still split -----------------------------------
        {
            const QString text = QStringLiteral("1 NaN 3\n-- 5 #N/A\n7 8 9");
            const double nan = std::nan("");
            const QVector<QVector<double>> want { { 1, nan, 3 }, { nan, 5, nan }, { 7, 8, 9 } };
            Table *g = w->newTable(QStringLiteral("R8X179MisGui"), 3, 1);
            Table *r = w->newTable(QStringLiteral("R8X179MisRpc"), 3, 1);
            CHECK179(g && r, "f: worksheets");
            if (g && r) {
                g->deselectAll();
                g->setCellsSelected(0, 0, 0, 0, true);
                g->pasteText(text);
                QCoreApplication::processEvents();
                CHECK179(gridIs179(g, want, &why), "f: GUI paste of numbers and NaN/--/#N/A: "
                                                           << why);
                CHECK179(rpc.pasteTsv(r, text), "f: table.paste_tsv failed");
                CHECK179(gridIs179(r, want, &why),
                         "f: table.paste_tsv of numbers and NaN/--/#N/A: " << why);
            }
        }

        // ---- 179g: a header line above blank-separated numbers -------------------------------
        {
            const QString text = QStringLiteral("Time Stress\n0 1.2\n1 2.3");
            const QVector<QVector<double>> want { { 0, 1.2 }, { 1, 2.3 } };
            // the header names the columns: short name (RPC) or long name (GUI paste, which
            // keeps the short names A, B of an existing worksheet)
            auto named = [](Table *t, int c, const QString &n) {
                return t->colLabel(c) == n || t->column(c)->longName() == n;
            };
            auto namesOk = [&named](Table *t) {
                return t && t->numCols() == 2 && named(t, 0, QStringLiteral("Time"))
                        && named(t, 1, QStringLiteral("Stress"));
            };
            Table *g = w->newTable(QStringLiteral("R8X179HdrGui"), 2, 1);
            Table *r = w->newTable(QStringLiteral("R8X179HdrRpc"), 2, 1);
            CHECK179(g && r, "g: worksheets");
            if (g && r) {
                QUndoStack *us = undoOf179(g);
                us->clear();
                g->deselectAll();
                g->setCellsSelected(0, 0, 0, 0, true);
                g->pasteText(text);
                QCoreApplication::processEvents();
                CHECK179(gridIs179(g, want, &why) && namesOk(g),
                         "g: GUI paste of 'Time Stress' over two number columns: "
                                 << why << ", columns " << g->numCols() << " named '"
                                 << g->colLabel(0).toStdString() << "'");
                us->undo();
                QCoreApplication::processEvents();
                CHECK179(g->numCols() == 1 && g->column(0)->isInvalid(0),
                         "g: Undo did not take the pasted columns away");

                // table.paste_tsv at the first cell reads the first line as the header
                const QJsonObject res = rpc.call(QStringLiteral("table.paste_tsv"),
                                                 QJsonObject { { "table", r->name() },
                                                               { "text", text } });
                QCoreApplication::processEvents();
                CHECK179(res.contains(QStringLiteral("result")), "g: table.paste_tsv failed");
                CHECK179(gridIs179(r, want, &why) && namesOk(r),
                         "g: table.paste_tsv of 'Time Stress' over two number columns: "
                                 << why << ", columns " << r->numCols() << " named '"
                                 << r->colLabel(0).toStdString() << "'");
            }
            // "x y\n1 2" without the header: two columns too
            Table *g2 = w->newTable(QStringLiteral("R8X179HdrGui2"), 2, 1);
            if (g2) {
                g2->deselectAll();
                g2->setCellsSelected(0, 0, 0, 0, true);
                g2->pasteText(QStringLiteral("x y\n1 2"));
                QCoreApplication::processEvents();
                CHECK179(g2->numCols() == 2, "g: GUI paste of 'x y\\n1 2' gave "
                                                     << g2->numCols() << " column(s)");
            }
        }

        // ---- 179h: the pastes of 9db7c1e0 ---------------------------------------------------
        // Each text is pasted at A1 of an empty one-column worksheet through the GUI, through
        // table.paste_tsv with header=true (at row 0 the default, too, unless the first line holds
        // numbers only: test_review_table.py) and through
        // table.paste_tsv with header=false, and at A1 of a 3x3 worksheet of numbers (11..33)
        // through the GUI and table.paste_tsv header=false: the columns to the right that the
        // text does not reach keep their numbers. The strings were taken from a 9db7c1e0 build
        // (R10Q-01); where the paste differs from it on purpose, the 9db7c1e0 string is noted.
        {
            struct Was179
            {
                const char *text;
                const char *gui; // describe179() after the GUI paste
                const char *rpc; // after table.paste_tsv header=true
                const char *rpcf; // after table.paste_tsv header=false
                const char *guiv; // after the GUI paste into the 3x3 numbers
                const char *rpcfv; // after table.paste_tsv header=false into the 3x3 numbers
            };
            const Was179 cases[] = {
            { "Time Stress\ns MPa\n0 1.2",
              "2 cols ; 0|A|Time|s|0 ; 0|B|Stress|MPa|1.2",
              "2 cols ; 0|Time|Time|s|0 ; 0|Stress|Stress|MPa|1.2",
              "2 cols ; 1|A|||Time,s,0 ; 1|B|||Stress,MPa,1.2",
              "3 cols ; 0|A|Time|s|0,12,13 ; 0|B|Stress|MPa|1.2,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Time,s,0 ; 1|B|||Stress,MPa,1.2 ; 0|C|||31,32,33" },
            { "Strain (%) Stress (MPa)\n0.1 100",
              "4 cols ; 0|A|Strain||0.1 ; 0|B|(%)||100 ; 0|C|Stress|| ; 0|D|(MPa)||",
              "4 cols ; 0|Strain|||0.1 ; 0|(%)|||100 ; 0|Stress||| ; 0|(MPa)|||",
              "4 cols ; 1|A|||Strain,0.1 ; 1|B|||(%),100 ; 1|C|||Stress, ; 1|D|||(MPa),",
              "4 cols ; 0|A|Strain||0.1,12,13 ; 0|B|(%)||100,22,23 ; 0|C|Stress||-,32,33 ; 0|D|(MPa)||",
              "4 cols ; 1|A|||Strain,0.1,13 ; 1|B|||(%),100,23 ; 1|C|||Stress,,33 ; 1|D|||(MPa)," },
            { "A 1.2 3.4\nB 5.6 7.8",
              "3 cols ; 1|A|||A,B ; 0|B|||1.2,5.6 ; 0|C|||3.4,7.8",
              "3 cols ; 1|A|||B ; 0|1.2|||5.6 ; 0|3.4|||7.8",
              "3 cols ; 1|A|||A,B ; 0|B|||1.2,5.6 ; 0|C|||3.4,7.8",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||1.2,5.6,23 ; 0|C|||3.4,7.8,33",
              "3 cols ; 1|A|||A,B,13 ; 0|B|||1.2,5.6,23 ; 0|C|||3.4,7.8,33" },
            { "1 2 A",
              "3 cols ; 0|A|||1 ; 0|B|||2 ; 1|C|||A",
              "1 cols ; 0|1 2 A|||",
              "1 cols ; 1|A|||1 2 A",
              "3 cols ; 0|A|||1,12,13 ; 0|B|||2,22,23 ; 0|C|||-,32,33",
              "3 cols ; 1|A|||1 2 A,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "1 2\n3 4\n5 x",
              "2 cols ; 0|A|||1,3,5 ; 1|B|||2,4,x",
              "2 cols ; 0|1|||3,5 ; 1|2|||4,x",
              "2 cols ; 0|A|||1,3,5 ; 1|B|||2,4,x",
              "3 cols ; 0|A|||1,3,5 ; 1|B|||2,4,x ; 0|C|||31,32,33",
              "3 cols ; 0|A|||1,3,5 ; 1|B|||2,4,x ; 0|C|||31,32,33" },
            { "x y\n1 2 3",
              "3 cols ; 0|A|x||1 ; 0|B|y||2 ; 0|C|||3",
              "3 cols ; 0|x|||1 ; 0|y|||2 ; 0|3|||3",
              "3 cols ; 1|A|||x,1 ; 1|B|||y,2 ; 0|C|||-,3",
              "3 cols ; 0|A|x||1,12,13 ; 0|B|y||2,22,23 ; 0|C|||3,32,33",
              "3 cols ; 1|A|||x,1,13 ; 1|B|||y,2,23 ; 0|C|||-,3,33" },
            { "Stress\n1 2",
              "2 cols ; 0|A|Stress||1 ; 0|B|||2",
              "2 cols ; 0|Stress|||1 ; 0|2|||2",
              "2 cols ; 1|A|||Stress,1 ; 0|B|||-,2",
              "3 cols ; 0|A|Stress||1,12,13 ; 0|B|||2,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Stress,1,13 ; 0|B|||-,2,23 ; 0|C|||31,32,33" },
            { "Stress\n1 2\n3 4",
              "2 cols ; 0|A|Stress||1,3 ; 0|B|||2,4",
              "2 cols ; 0|Stress|||1,3 ; 0|2|||2,4",
              "2 cols ; 1|A|||Stress,1,3 ; 0|B|||-,2,4",
              "3 cols ; 0|A|Stress||1,3,13 ; 0|B|||2,4,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Stress,1,3 ; 0|B|||-,2,4 ; 0|C|||31,32,33" },
            { "Time Stress\n0 1.2\n1 2.3",
              "2 cols ; 0|A|Time||0,1 ; 0|B|Stress||1.2,2.3",
              "2 cols ; 0|Time|||0,1 ; 0|Stress|||1.2,2.3",
              "2 cols ; 1|A|||Time,0,1 ; 1|B|||Stress,1.2,2.3",
              "3 cols ; 0|A|Time||0,1,13 ; 0|B|Stress||1.2,2.3,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Time,0,1 ; 1|B|||Stress,1.2,2.3 ; 0|C|||31,32,33" },
            { "1 2 3\n4 5 6",
              "3 cols ; 0|A|||1,4 ; 0|B|||2,5 ; 0|C|||3,6",
              "3 cols ; 0|1|||4 ; 0|2|||5 ; 0|3|||6",
              "3 cols ; 0|A|||1,4 ; 0|B|||2,5 ; 0|C|||3,6",
              "3 cols ; 0|A|||1,4,13 ; 0|B|||2,5,23 ; 0|C|||3,6,33",
              "3 cols ; 0|A|||1,4,13 ; 0|B|||2,5,23 ; 0|C|||3,6,33" },
            { "Sample 1\n1.2\n1.3",
              "1 cols ; 0|A|Sample 1||1.2,1.3",
              "1 cols ; 0|Sample 1|||1.2,1.3",
              "1 cols ; 1|A|||Sample 1,1.2,1.3",
              "3 cols ; 0|A|Sample 1||1.2,1.3,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Sample 1,1.2,1.3 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "Al 7075\nMPa\n1.2\n1.3",
              "1 cols ; 0|A|Al 7075|MPa|1.2,1.3",
              "1 cols ; 0|Al 7075|Al 7075|MPa|1.2,1.3",
              "1 cols ; 1|A|||Al 7075,MPa,1.2,1.3",
              "3 cols ; 0|A|Al 7075|MPa|1.2,1.3,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Al 7075,MPa,1.2,1.3 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "Day 1\n1.2\n1.3",
              "1 cols ; 0|A|Day 1||1.2,1.3",
              "1 cols ; 0|Day 1|||1.2,1.3",
              "1 cols ; 1|A|||Day 1,1.2,1.3",
              "3 cols ; 0|A|Day 1||1.2,1.3,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Day 1,1.2,1.3 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "No. 1\n1.2\n1.3",
              "1 cols ; 0|A|No. 1||1.2,1.3",
              "1 cols ; 0|No. 1|||1.2,1.3",
              "1 cols ; 1|A|||No. 1,1.2,1.3",
              "3 cols ; 0|A|No. 1||1.2,1.3,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||No. 1,1.2,1.3 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "Specimen No. 3\n1.2\n1.3",
              "1 cols ; 0|A|Specimen No. 3||1.2,1.3",
              "1 cols ; 0|Specimen No. 3|||1.2,1.3",
              "1 cols ; 1|A|||Specimen No. 3,1.2,1.3",
              "3 cols ; 0|A|Specimen No. 3||1.2,1.3,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Specimen No. 3,1.2,1.3 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "Day 1",
              "2 cols ; 1|A|||Day ; 0|B|||1",
              "1 cols ; 0|Day 1|||",
              "1 cols ; 1|A|||Day 1",
              "3 cols ; 0|A|||-,12,13 ; 0|B|||1,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Day 1,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "No. 1",
              "2 cols ; 1|A|||No. ; 0|B|||1",
              "1 cols ; 0|No. 1|||",
              "1 cols ; 1|A|||No. 1",
              "3 cols ; 0|A|||-,12,13 ; 0|B|||1,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||No. 1,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "Specimen No. 3",
              "3 cols ; 1|A|||Specimen ; 1|B|||No. ; 0|C|||3",
              "1 cols ; 0|Specimen No. 3|||",
              "1 cols ; 1|A|||Specimen No. 3",
              "3 cols ; 0|A|||-,12,13 ; 0|B|||-,22,23 ; 0|C|||3,32,33",
              "3 cols ; 1|A|||Specimen No. 3,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "Sample 1",
              "2 cols ; 1|A|||Sample ; 0|B|||1",
              "1 cols ; 0|Sample 1|||",
              "1 cols ; 1|A|||Sample 1",
              "3 cols ; 0|A|||-,12,13 ; 0|B|||1,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Sample 1,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: a quoted cell is one cell (as paste_tsv read it)
            //   9db7c1e0 gui: '3 cols ; 0|A|"a||2 ; 0|B|b"||3 ; 0|C|1||'
            //   9db7c1e0 guiv: '3 cols ; 0|A|"a||2,12,13 ; 0|B|b"||3,22,23 ; 0|C|1||-,32,33'
            { "\"a\nb\" 1\n2 3",
              "2 cols ; 0|A|a b||2 ; 0|B|1||3",
              "2 cols ; 0|ab|||2 ; 0|1|||3",
              "2 cols ; 1|A|||a\nb,2 ; 0|B|||1,3",
              "3 cols ; 0|A|a b||2,12,13 ; 0|B|1||3,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||a\nb,2,13 ; 0|B|||1,3,23 ; 0|C|||31,32,33" },
            { "Sample Stress\n#1 100\n#2 200",
              "2 cols ; 1|A|Sample||#1,#2 ; 0|B|Stress||100,200",
              "2 cols ; 1|Sample|||#1,#2 ; 0|Stress|||100,200",
              "2 cols ; 1|A|||Sample,#1,#2 ; 1|B|||Stress,100,200",
              "3 cols ; 0|A|Sample||-,-,13 ; 0|B|Stress||100,200,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Sample,#1,#2 ; 1|B|||Stress,100,200 ; 0|C|||31,32,33" },
            { "Stress (MPa)\n1\n2",
              "1 cols ; 0|A|Stress|MPa|1,2",
              "1 cols ; 0|Stress|Stress|MPa|1,2",
              "1 cols ; 1|A|||Stress (MPa),1,2",
              "3 cols ; 0|A|Stress|MPa|1,2,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Stress (MPa),1,2 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: a title of three lines over one column
            //   9db7c1e0 gui: '2 cols ; 1|A|||Name,Unit,sample,1,2 ; 1|B|||,,A,,'
            //   9db7c1e0 guiv: '3 cols ; 1|A|||Name,Unit,sample,1,2 ; 1|B|||,,A,, ; 0|C|||31,32,33'
            { "Name\nUnit\nsample A\n1\n2",
              "1 cols ; 1|A|||Name,Unit,sample A,1,2",
              "1 cols ; 1|Name|||Unit,sample A,1,2",
              "1 cols ; 1|A|||Name,Unit,sample A,1,2",
              "3 cols ; 1|A|||Name,Unit,sample A,1,2 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name,Unit,sample A,1,2 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: words without a number stay one cell per line
            //   9db7c1e0 gui: '2 cols ; 1|A|||hello ; 1|B|||world'
            //   9db7c1e0 guiv: '3 cols ; 0|A|||-,12,13 ; 0|B|||-,22,23 ; 0|C|||31,32,33'
            { "hello world",
              "1 cols ; 1|A|||hello world",
              "1 cols ; 0|hello world|||",
              "1 cols ; 1|A|||hello world",
              "3 cols ; 0|A|||-,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||hello world,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: words without a number stay one cell per line
            //   9db7c1e0 gui: '3 cols ; 1|A|||hello,foo,last ; 1|B|||world,bar,one ; 1|C|||,baz,'
            //   9db7c1e0 rpc: '3 cols ; 1|hello|||foo,last ; 1|world|||bar,one ; 1|3|||baz,'
            //   9db7c1e0 rpcf: '3 cols ; 1|A|||hello,foo,last ; 1|B|||world,bar,one ; 1|C|||,baz,'
            //   9db7c1e0 guiv: '3 cols ; 1|A|||hello,foo,last ; 1|B|||world,bar,one ; 1|C|||,baz,'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||hello,foo,last ; 1|B|||world,bar,one ; 1|C|||,baz,'
            { "hello world\nfoo bar baz\nlast one",
              "1 cols ; 1|A|||hello world,foo bar baz,last one",
              "1 cols ; 1|hello world|||foo bar baz,last one",
              "1 cols ; 1|A|||hello world,foo bar baz,last one",
              "3 cols ; 1|A|||hello world,foo bar baz,last one ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||hello world,foo bar baz,last one ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: paste_tsv follows the GUI rule
            //   9db7c1e0 rpc: '2 cols ; 0|hello|||1 ; 0|world|||'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||hello,1 ; 1|B|||world,'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||hello,1,13 ; 1|B|||world,,23 ; 0|C|||31,32,33'
            { "hello world\n1",
              "1 cols ; 0|A|hello world||1",
              "1 cols ; 0|hello world|||1",
              "1 cols ; 1|A|||hello world,1",
              "3 cols ; 0|A|hello world||1,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||hello world,1,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "1 NaN 3\n-- 5 #N/A\n7 8 9",
              "3 cols ; 0|A|||1,-,7 ; 0|B|||-,5,8 ; 0|C|||3,-,9",
              "3 cols ; 0|1|||-,7 ; 0|NaN|||5,8 ; 0|3|||-,9",
              "3 cols ; 0|A|||1,-,7 ; 0|B|||-,5,8 ; 0|C|||3,-,9",
              "3 cols ; 0|A|||1,-,7 ; 0|B|||-,5,8 ; 0|C|||3,-,9",
              "3 cols ; 0|A|||1,-,7 ; 0|B|||-,5,8 ; 0|C|||3,-,9" },
            { "x y\n1 2\n3 4",
              "2 cols ; 0|A|x||1,3 ; 0|B|y||2,4",
              "2 cols ; 0|x|||1,3 ; 0|y|||2,4",
              "2 cols ; 1|A|||x,1,3 ; 1|B|||y,2,4",
              "3 cols ; 0|A|x||1,3,13 ; 0|B|y||2,4,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1,3 ; 1|B|||y,2,4 ; 0|C|||31,32,33" },
            { "x y z\n1 2",
              "3 cols ; 0|A|x||1 ; 0|B|y||2 ; 0|C|z||",
              "3 cols ; 0|x|||1 ; 0|y|||2 ; 0|z|||",
              "3 cols ; 1|A|||x,1 ; 1|B|||y,2 ; 1|C|||z,",
              "3 cols ; 0|A|x||1,12,13 ; 0|B|y||2,22,23 ; 0|C|z||-,32,33",
              "3 cols ; 1|A|||x,1,13 ; 1|B|||y,2,23 ; 1|C|||z,,33" },
            { "x y\n1 2\n3 4 5",
              "3 cols ; 0|A|x||1,3 ; 0|B|y||2,4 ; 0|C|||-,5",
              "3 cols ; 0|x|||1,3 ; 0|y|||2,4 ; 0|3|||-,5",
              "3 cols ; 1|A|||x,1,3 ; 1|B|||y,2,4 ; 0|C|||-,-,5",
              "3 cols ; 0|A|x||1,3,13 ; 0|B|y||2,4,23 ; 0|C|||-,5,33",
              "3 cols ; 1|A|||x,1,3 ; 1|B|||y,2,4 ; 0|C|||-,-,5" },
            { "1 2\n3 apple",
              "2 cols ; 0|A|||1,3 ; 1|B|||2,apple",
              "2 cols ; 0|1|||3 ; 1|2|||apple",
              "2 cols ; 0|A|||1,3 ; 1|B|||2,apple",
              "3 cols ; 0|A|||1,3,13 ; 0|B|||2,-,23 ; 0|C|||31,32,33",
              "3 cols ; 0|A|||1,3,13 ; 1|B|||2,apple,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: a date and its clock time are one cell
            //   9db7c1e0 gui: '2 cols ; 1|A|||Time,2026-12-11 ; 1|B|||Value,10:20:30.000'
            //   9db7c1e0 rpc: '2 cols ; 1|Time|||2026-12-11 ; 1|Value|||10:20:30.000'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||Time,2026-12-11 ; 1|B|||Value,10:20:30.000'
            //   9db7c1e0 guiv: '3 cols ; 0|A|||-,-,13 ; 0|B|||-,-,23 ; 0|C|||31,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Time,2026-12-11,13 ; 1|B|||Value,10:20:30.000,23 ; 0|C|||31,32,33'
            { "Time Value\n2026-12-11 10:20:30.000",
              "1 cols ; 1|A|||Time Value,2026-12-11 10:20:30.000",
              "1 cols ; 1|Time Value|||2026-12-11 10:20:30.000",
              "1 cols ; 1|A|||Time Value,2026-12-11 10:20:30.000",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Time Value,2026-12-11 10:20:30.000,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: a date and its clock time are one cell
            //   9db7c1e0 gui: '2 cols ; 1|A|||2026-12-11,2026-12-12 ; 1|B|||10:20:30.000,10:20:30.000'
            //   9db7c1e0 rpc: '2 cols ; 1|2026-12-11|||2026-12-12 ; 1|10:20:30.000|||10:20:30.000'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||2026-12-11,2026-12-12 ; 1|B|||10:20:30.000,10:20:30.000'
            //   9db7c1e0 guiv: '3 cols ; 0|A|||-,-,13 ; 0|B|||-,-,23 ; 0|C|||31,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||2026-12-11,2026-12-12,13 ; 1|B|||10:20:30.000,10:20:30.000,23 ; 0|C|||31,32,33'
            { "2026-12-11 10:20:30.000\n2026-12-12 10:20:30.000",
              "1 cols ; 1|A|||2026-12-11 10:20:30.000,2026-12-12 10:20:30.000",
              "1 cols ; 1|2026-12-11 10:20:30.000|||2026-12-12 10:20:30.000",
              "1 cols ; 1|A|||2026-12-11 10:20:30.000,2026-12-12 10:20:30.000",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||2026-12-11 10:20:30.000,2026-12-12 10:20:30.000,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: a date and its clock time are one cell
            //   9db7c1e0 gui: '3 cols ; 1|A|||2026-12-11,2026-12-12 ; 1|B|||10:20:30.000,10:20:30.000 ; 0|C|||5,6'
            //   9db7c1e0 rpc: '3 cols ; 1|2026-12-11|||2026-12-12 ; 1|10:20:30.000|||10:20:30.000 ; 0|5|||6'
            //   9db7c1e0 rpcf: '3 cols ; 1|A|||2026-12-11,2026-12-12 ; 1|B|||10:20:30.000,10:20:30.000 ; 0|C|||5,6'
            //   9db7c1e0 guiv: '3 cols ; 0|A|||-,-,13 ; 0|B|||-,-,23 ; 0|C|||5,6,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||2026-12-11,2026-12-12,13 ; 1|B|||10:20:30.000,10:20:30.000,23 ; 0|C|||5,6,33'
            { "2026-12-11 10:20:30.000 5\n2026-12-12 10:20:30.000 6",
              "2 cols ; 1|A|||2026-12-11 10:20:30.000,2026-12-12 10:20:30.000 ; 0|B|||5,6",
              "2 cols ; 1|2026-12-11 10:20:30.000|||2026-12-12 10:20:30.000 ; 0|5|||6",
              "2 cols ; 1|A|||2026-12-11 10:20:30.000,2026-12-12 10:20:30.000 ; 0|B|||5,6",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||5,6,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||2026-12-11 10:20:30.000,2026-12-12 10:20:30.000,13 ; 0|B|||5,6,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: U+3000 splits (the 9db GUI did)
            //   9db7c1e0 rpc: '1 cols ; 1|1\u30002|||3\u30004'
            //   9db7c1e0 rpcf: '1 cols ; 1|A|||1\u30002,3\u30004'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||1\u30002,3\u30004,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33'
            { "1\xE3""\x80""\x80""2\n3\xE3""\x80""\x80""4",
              "2 cols ; 0|A|||1,3 ; 0|B|||2,4",
              "2 cols ; 0|1|||3 ; 0|2|||4",
              "2 cols ; 0|A|||1,3 ; 0|B|||2,4",
              "3 cols ; 0|A|||1,3,13 ; 0|B|||2,4,23 ; 0|C|||31,32,33",
              "3 cols ; 0|A|||1,3,13 ; 0|B|||2,4,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: paste_tsv follows the GUI rule (R9P)
            //   9db7c1e0 rpc: '6 cols ; 0|1||| ; 0|2||| ; 0|1.0|||3 ; 0|4||| ; 0|5||| ; 0|2.0|||4'
            //   9db7c1e0 rpcf: '6 cols ; 0|A||| ; 0|B||| ; 0|C|||1,3 ; 0|D||| ; 0|E||| ; 0|F|||2,4'
            //   9db7c1e0 rpcfv: '6 cols ; 0|A|||-,-,13 ; 0|B|||-,-,23 ; 0|C|||1,3,33 ; 0|D||| ; 0|E||| ; 0|F|||2,4'
            { "  1.0   2.0\n  3.0   4.0",
              "2 cols ; 0|A|||1,3 ; 0|B|||2,4",
              "2 cols ; 0|1.0|||3 ; 0|2.0|||4",
              "2 cols ; 0|A|||1,3 ; 0|B|||2,4",
              "3 cols ; 0|A|||1,3,13 ; 0|B|||2,4,23 ; 0|C|||31,32,33",
              "3 cols ; 0|A|||1,3,13 ; 0|B|||2,4,23 ; 0|C|||31,32,33" },
            { "# x y\n1 2\n3 4",
              "2 cols ; 0|A|||1,3 ; 0|B|||2,4",
              "2 cols ; 0|1|||3 ; 0|2|||4",
              "2 cols ; 0|A|||1,3 ; 0|B|||2,4",
              "3 cols ; 0|A|||1,3,13 ; 0|B|||2,4,23 ; 0|C|||31,32,33",
              "3 cols ; 0|A|||1,3,13 ; 0|B|||2,4,23 ; 0|C|||31,32,33" },
            { "# comment\nx y\n1 2",
              "2 cols ; 0|A|x||1 ; 0|B|y||2",
              "2 cols ; 0|x|||1 ; 0|y|||2",
              "2 cols ; 1|A|||x,1 ; 1|B|||y,2",
              "3 cols ; 0|A|x||1,12,13 ; 0|B|y||2,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1,13 ; 1|B|||y,2,23 ; 0|C|||31,32,33" },
            { "42\n43",
              "1 cols ; 0|A|||42,43",
              "1 cols ; 0|42|||43",
              "1 cols ; 0|A|||42,43",
              "3 cols ; 0|A|||42,43,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 0|A|||42,43,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0 (R11V-01): lines of values only are data, not a title
            //   9db7c1e0 gui: '1 cols ; 0|A|1 2||3,4'
            //   9db7c1e0 rpc: '1 cols ; 0|1 2|||3,4'
            //   9db7c1e0 rpcf: '1 cols ; 1|A|||1 2,3,4'
            //   9db7c1e0 guiv: '3 cols ; 0|A|1 2||3,4,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||1 2,3,4 ; 0|B|||21,22,23 ; 0|C|||31,32,33'
            { "1 2\n3\n4",
              "2 cols ; 0|A|||1,3,4 ; 0|B|||2",
              "2 cols ; 0|1|||3,4 ; 0|2|||",
              "2 cols ; 0|A|||1,3,4 ; 0|B|||2",
              "3 cols ; 0|A|||1,3,4 ; 0|B|||2 ; 0|C|||31,32,33",
              "3 cols ; 0|A|||1,3,4 ; 0|B|||2 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: paste_tsv follows the GUI rule
            //   9db7c1e0 rpc: '1 cols ; 0|1|1|2 3|4'
            //   9db7c1e0 rpcf: '1 cols ; 1|A|||1,2 3,4'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||1,2 3,4 ; 0|B|||21,22,23 ; 0|C|||31,32,33'
            { "1\n2 3\n4",
              "2 cols ; 0|A|||1,2,4 ; 0|B|||-,3",
              "2 cols ; 0|1|||2,4 ; 0|2|||3",
              "2 cols ; 0|A|||1,2,4 ; 0|B|||-,3",
              "3 cols ; 0|A|||1,2,4 ; 0|B|||-,3 ; 0|C|||31,32,33",
              "3 cols ; 0|A|||1,2,4 ; 0|B|||-,3 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0 (R11V-01): "1 2" is data, not a unit line
            //   9db7c1e0 gui: '1 cols ; 0|A|x|1 2|3'
            //   9db7c1e0 rpc: '1 cols ; 0|x|x|1 2|3'
            //   9db7c1e0 rpcf: '1 cols ; 1|A|||x,1 2,3'
            //   9db7c1e0 guiv: '3 cols ; 0|A|x|1 2|3,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||x,1 2,3 ; 0|B|||21,22,23 ; 0|C|||31,32,33'
            { "x\n1 2\n3",
              "2 cols ; 0|A|x||1,3 ; 0|B|||2",
              "2 cols ; 0|x|||1,3 ; 0|2|||2",
              "2 cols ; 1|A|||x,1,3 ; 0|B|||-,2",
              "3 cols ; 0|A|x||1,3,13 ; 0|B|||2,-,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1,3 ; 0|B|||-,2 ; 0|C|||31,32,33" },
            { "Stress\nMPa\n1\n2",
              "1 cols ; 0|A|Stress|MPa|1,2",
              "1 cols ; 0|Stress|Stress|MPa|1,2",
              "1 cols ; 1|A|||Stress,MPa,1,2",
              "3 cols ; 0|A|Stress|MPa|1,2,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Stress,MPa,1,2 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "Sample 1\nMPa\n1.2\n1.3",
              "1 cols ; 0|A|Sample 1|MPa|1.2,1.3",
              "1 cols ; 0|Sample 1|Sample 1|MPa|1.2,1.3",
              "1 cols ; 1|A|||Sample 1,MPa,1.2,1.3",
              "3 cols ; 0|A|Sample 1|MPa|1.2,1.3,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Sample 1,MPa,1.2,1.3 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "Sample 1\n1.2 1.3",
              "2 cols ; 0|A|Sample||1.2 ; 0|B|1||1.3",
              "2 cols ; 0|Sample|||1.2 ; 0|1|||1.3",
              "2 cols ; 1|A|||Sample,1.2 ; 0|B|||1,1.3",
              "3 cols ; 0|A|Sample||1.2,12,13 ; 0|B|1||1.3,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Sample,1.2,13 ; 0|B|||1,1.3,23 ; 0|C|||31,32,33" },
            { "1,5 2,5\n3,5 4,5",
              "3 cols ; 0|A|||1,3 ; 1|B|||5 2,5 4 ; 0|C|||5,5",
              "3 cols ; 0|1|||3 ; 1|5 2|||5 4 ; 0|5|||5",
              "3 cols ; 0|A|||1,3 ; 1|B|||5 2,5 4 ; 0|C|||5,5",
              "3 cols ; 0|A|||1,3,13 ; 0|B|||-,-,23 ; 0|C|||5,5,33",
              "3 cols ; 0|A|||1,3,13 ; 1|B|||5 2,5 4,23 ; 0|C|||5,5,33" },
            // on purpose not as 9db7c1e0: a quoted cell is one cell (as paste_tsv read it)
            //   9db7c1e0 gui: '3 cols ; 1|A|||"a,"c ; 1|B|||b",d" ; 0|C|||1,2'
            //   9db7c1e0 guiv: '3 cols ; 0|A|||-,-,13 ; 0|B|||-,-,23 ; 0|C|||1,2,33'
            { "\"a b\" 1\n\"c d\" 2",
              "2 cols ; 1|A|||a b,c d ; 0|B|||1,2",
              "2 cols ; 1|a b|||c d ; 0|1|||2",
              "2 cols ; 1|A|||a b,c d ; 0|B|||1,2",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||a b,c d,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33" },
            { "Sample A\n1.2\n1.3",
              "1 cols ; 0|A|Sample A||1.2,1.3",
              "1 cols ; 0|Sample A|||1.2,1.3",
              "1 cols ; 1|A|||Sample A,1.2,1.3",
              "3 cols ; 0|A|Sample A||1.2,1.3,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Sample A,1.2,1.3 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: a title of three lines over one column
            //   9db7c1e0 gui: '2 cols ; 1|A|||Name,Unit,Comment,1,2 ; 1|B|||x,y,z,,'
            //   9db7c1e0 rpc: '2 cols ; 1|Name|||Unit,Comment,1,2 ; 1|x|||y,z,,'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||Name,Unit,Comment,1,2 ; 1|B|||x,y,z,,'
            //   9db7c1e0 guiv: '3 cols ; 1|A|||Name,Unit,Comment,1,2 ; 1|B|||x,y,z,, ; 0|C|||31,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Name,Unit,Comment,1,2 ; 1|B|||x,y,z,, ; 0|C|||31,32,33'
            { "Name x\nUnit y\nComment z\n1\n2",
              "1 cols ; 1|A|||Name x,Unit y,Comment z,1,2",
              "1 cols ; 1|Name x|||Unit y,Comment z,1,2",
              "1 cols ; 1|A|||Name x,Unit y,Comment z,1,2",
              "3 cols ; 1|A|||Name x,Unit y,Comment z,1,2 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name x,Unit y,Comment z,1,2 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "Sample 1\n1.2\n\n1.3",
              "1 cols ; 0|A|Sample 1||1.2,-,1.3",
              "1 cols ; 0|Sample 1|||1.2,-,1.3",
              "1 cols ; 1|A|||Sample 1,1.2,,1.3",
              "3 cols ; 0|A|Sample 1||1.2,-,1.3 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Sample 1,1.2,,1.3 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "Sample 1\n1.2\nNaN\n1.3",
              "1 cols ; 0|A|Sample 1||1.2,-,1.3",
              "1 cols ; 0|Sample 1|||1.2,-,1.3",
              "1 cols ; 1|A|||Sample 1,1.2,NaN,1.3",
              "3 cols ; 0|A|Sample 1||1.2,-,1.3 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Sample 1,1.2,NaN,1.3 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "Sample 1\n--\n1.3",
              "1 cols ; 1|A|||Sample 1,--,1.3",
              "1 cols ; 0|Sample 1|Sample 1|--|1.3",
              "1 cols ; 1|A|||Sample 1,--,1.3",
              "3 cols ; 1|A|||Sample 1,--,1.3 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Sample 1,--,1.3 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "Al 7075-T6\n1.2\n1.3",
              "1 cols ; 0|A|Al 7075-T6||1.2,1.3",
              "1 cols ; 0|Al 7075-T6|||1.2,1.3",
              "1 cols ; 1|A|||Al 7075-T6,1.2,1.3",
              "3 cols ; 0|A|Al 7075-T6||1.2,1.3,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Al 7075-T6,1.2,1.3 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: paste_tsv follows the GUI rule
            //   9db7c1e0 rpc: '2 cols ; 1|Day|||Day,1.2,1.3 ; 0|1|||2'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||Day,Day,1.2,1.3 ; 0|B|||1,2'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Day,Day,1.2,1.3 ; 0|B|||1,2 ; 0|C|||31,32,33'
            { "Day 1\nDay 2\n1.2\n1.3",
              "1 cols ; 0|A|Day 1|Day 2|1.2,1.3",
              "1 cols ; 0|Day 1|Day 1|Day 2|1.2,1.3",
              "1 cols ; 1|A|||Day 1,Day 2,1.2,1.3",
              "3 cols ; 0|A|Day 1|Day 2|1.2,1.3,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Day 1,Day 2,1.2,1.3 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "Sample 1\n1.2\n1.3 1.4",
              "2 cols ; 0|A|Sample||1.2,1.3 ; 0|B|1||-,1.4",
              "2 cols ; 0|Sample|||1.2,1.3 ; 0|1|||-,1.4",
              "2 cols ; 1|A|||Sample,1.2,1.3 ; 0|B|||1,-,1.4",
              "3 cols ; 0|A|Sample||1.2,1.3,13 ; 0|B|1||-,1.4,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Sample,1.2,1.3 ; 0|B|||1,-,1.4 ; 0|C|||31,32,33" },
            { "Sample\xE3""\x80""\x80""1\n1.2\n1.3",
              "1 cols ; 0|A|Sample 1||1.2,1.3",
              "1 cols ; 0|Sample\xE3""\x80""\x80""1|||1.2,1.3",
              "1 cols ; 1|A|||Sample\xE3""\x80""\x80""1,1.2,1.3",
              "3 cols ; 0|A|Sample 1||1.2,1.3,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Sample\xE3""\x80""\x80""1,1.2,1.3 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "x 1\ny 2\nz 3",
              "2 cols ; 1|A|||x,y,z ; 0|B|||1,2,3",
              "2 cols ; 1|x|||y,z ; 0|1|||2,3",
              "2 cols ; 1|A|||x,y,z ; 0|B|||1,2,3",
              "3 cols ; 1|A|||x,y,z ; 0|B|||1,2,3 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,y,z ; 0|B|||1,2,3 ; 0|C|||31,32,33" },
            { "# note\nSample 1\n1.2\n1.3",
              "1 cols ; 0|A|Sample 1||1.2,1.3",
              "1 cols ; 0|Sample 1|||1.2,1.3",
              "1 cols ; 1|A|||Sample 1,1.2,1.3",
              "3 cols ; 0|A|Sample 1||1.2,1.3,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Sample 1,1.2,1.3 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            // R11V-01: a last line with fewer values than the others ("Time Load\n0 1\n1 2\n2")
            // made the lines above it a title of up to three lines, and the whole table one text
            // column (paste_tsv too). Title lines hold a word now; these give what 9db7c1e0 gave.
            // R11V-02: two lone '"' (ditto marks, "Name Value\nA 1\n\" 2\n\" 3") were read as one
            // quoted cell over the lines between them: a row was lost and its value moved to the
            // name column (9db7c1e0 also joined them). A '"' that a blank, a tab or a line break
            // follows (',' / ';' with no closing quote on the line) is now the value '"', and
            // no row is lost; unclosed quotes ("5\" pipe", "Size\n5\"\n6\"", "1 2\n\"3 4") are
            // read as before. The last three texts are not from the 9db7c1e0 build: their
            // strings are the R11V-02 rule (a quoted ',' stays one cell).
            { "Time Load\n0 1\n1 2\n2",
              "2 cols ; 0|A|Time||0,1,2 ; 0|B|Load||1,2",
              "2 cols ; 0|Time|||0,1,2 ; 0|Load|||1,2",
              "2 cols ; 1|A|||Time,0,1,2 ; 1|B|||Load,1,2,",
              "3 cols ; 0|A|Time||0,1,2 ; 0|B|Load||1,2 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Time,0,1,2 ; 1|B|||Load,1,2, ; 0|C|||31,32,33" },
            { "1 2\n3 4\n5 6\n7",
              "2 cols ; 0|A|||1,3,5,7 ; 0|B|||2,4,6",
              "2 cols ; 0|1|||3,5,7 ; 0|2|||4,6",
              "2 cols ; 0|A|||1,3,5,7 ; 0|B|||2,4,6",
              "3 cols ; 0|A|||1,3,5,7 ; 0|B|||2,4,6 ; 0|C|||31,32,33",
              "3 cols ; 0|A|||1,3,5,7 ; 0|B|||2,4,6 ; 0|C|||31,32,33" },
            { "Time Load\n0 1\n1 2\n2\n3",
              "2 cols ; 0|A|Time||0,1,2,3 ; 0|B|Load||1,2",
              "2 cols ; 0|Time|||0,1,2,3 ; 0|Load|||1,2",
              "2 cols ; 1|A|||Time,0,1,2,3 ; 1|B|||Load,1,2,,",
              "3 cols ; 0|A|Time||0,1,2,3 ; 0|B|Load||1,2 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Time,0,1,2,3 ; 1|B|||Load,1,2,, ; 0|C|||31,32,33" },
            { "Time Load\ns N\n0 1\n2",
              "2 cols ; 0|A|Time|s|0,2 ; 0|B|Load|N|1",
              "2 cols ; 0|Time|Time|s|0,2 ; 0|Load|Load|N|1",
              "2 cols ; 1|A|||Time,s,0,2 ; 1|B|||Load,N,1,",
              "3 cols ; 0|A|Time|s|0,2,13 ; 0|B|Load|N|1,-,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Time,s,0,2 ; 1|B|||Load,N,1, ; 0|C|||31,32,33" },
            { "x y z\n1 2 3\n4 5 6\n7",
              "3 cols ; 0|A|x||1,4,7 ; 0|B|y||2,5 ; 0|C|z||3,6",
              "3 cols ; 0|x|||1,4,7 ; 0|y|||2,5 ; 0|z|||3,6",
              "3 cols ; 1|A|||x,1,4,7 ; 1|B|||y,2,5, ; 1|C|||z,3,6,",
              "3 cols ; 0|A|x||1,4,7 ; 0|B|y||2,5 ; 0|C|z||3,6",
              "3 cols ; 1|A|||x,1,4,7 ; 1|B|||y,2,5, ; 1|C|||z,3,6," },
            { "Time Load\n0 1\n1 2\nNaN",
              "2 cols ; 0|A|Time||0,1 ; 0|B|Load||1,2",
              "2 cols ; 0|Time|||0,1 ; 0|Load|||1,2",
              "2 cols ; 1|A|||Time,0,1,NaN ; 1|B|||Load,1,2,",
              "3 cols ; 0|A|Time||0,1 ; 0|B|Load||1,2 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Time,0,1,NaN ; 1|B|||Load,1,2, ; 0|C|||31,32,33" },
            { "x y\n1 2\n3 4\n5\n6\n7",
              "2 cols ; 0|A|x||1,3,5,6,7 ; 0|B|y||2,4",
              "2 cols ; 0|x|||1,3,5,6,7 ; 0|y|||2,4",
              "2 cols ; 1|A|||x,1,3,5,6,7 ; 1|B|||y,2,4,,,",
              "3 cols ; 0|A|x||1,3,5,6,7 ; 0|B|y||2,4 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1,3,5,6,7 ; 1|B|||y,2,4,,, ; 0|C|||31,32,33" },
            { "Temp Res\n300 1.2\n301 1.3\n302",
              "2 cols ; 0|A|Temp||300,301,302 ; 0|B|Res||1.2,1.3",
              "2 cols ; 0|Temp|||300,301,302 ; 0|Res|||1.2,1.3",
              "2 cols ; 1|A|||Temp,300,301,302 ; 1|B|||Res,1.2,1.3,",
              "3 cols ; 0|A|Temp||300,301,302 ; 0|B|Res||1.2,1.3 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Temp,300,301,302 ; 1|B|||Res,1.2,1.3, ; 0|C|||31,32,33" },
            { "Strain Stress\n% MPa\n0.1 100\n0.2",
              "2 cols ; 0|A|Strain|%|0.1,0.2 ; 0|B|Stress|MPa|100",
              "2 cols ; 0|Strain|Strain|%|0.1,0.2 ; 0|Stress|Stress|MPa|100",
              "2 cols ; 1|A|||Strain,%,0.1,0.2 ; 1|B|||Stress,MPa,100,",
              "3 cols ; 0|A|Strain|%|0.1,0.2,13 ; 0|B|Stress|MPa|100,-,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Strain,%,0.1,0.2 ; 1|B|||Stress,MPa,100, ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-01: lines of values only are data, split as 9db7c1e0 paste_tsv did
            //   9db7c1e0 gui: '1 cols ; 0|A|x y|1 2|3'
            //   9db7c1e0 guiv: '3 cols ; 0|A|x y|1 2|3,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33'
            { "x y\n1 2\n3",
              "2 cols ; 0|A|x||1,3 ; 0|B|y||2",
              "2 cols ; 0|x|||1,3 ; 0|y|||2",
              "2 cols ; 1|A|||x,1,3 ; 1|B|||y,2,",
              "3 cols ; 0|A|x||1,3,13 ; 0|B|y||2,-,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1,3 ; 1|B|||y,2, ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-01: lines of values only are data, split as 9db7c1e0 paste_tsv did
            //   9db7c1e0 gui: '1 cols ; 0|A|1 2|3 4|5'
            //   9db7c1e0 guiv: '3 cols ; 0|A|1 2|3 4|5,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33'
            { "1 2\n3 4\n5",
              "2 cols ; 0|A|||1,3,5 ; 0|B|||2,4",
              "2 cols ; 0|1|||3,5 ; 0|2|||4",
              "2 cols ; 0|A|||1,3,5 ; 0|B|||2,4",
              "3 cols ; 0|A|||1,3,5 ; 0|B|||2,4 ; 0|C|||31,32,33",
              "3 cols ; 0|A|||1,3,5 ; 0|B|||2,4 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-01: lines of values only are data, split as 9db7c1e0 paste_tsv did
            //   9db7c1e0 gui: '1 cols ; 0|A|0.0 1.5|0.1 1.6|0.2'
            //   9db7c1e0 guiv: '3 cols ; 0|A|0.0 1.5|0.1 1.6|0.2,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33'
            { "0.0 1.5\n0.1 1.6\n0.2",
              "2 cols ; 0|A|||0,0.1,0.2 ; 0|B|||1.5,1.6",
              "2 cols ; 0|0.0|||0.1,0.2 ; 0|1.5|||1.6",
              "2 cols ; 0|A|||0,0.1,0.2 ; 0|B|||1.5,1.6",
              "3 cols ; 0|A|||0,0.1,0.2 ; 0|B|||1.5,1.6 ; 0|C|||31,32,33",
              "3 cols ; 0|A|||0,0.1,0.2 ; 0|B|||1.5,1.6 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 also joined the lines
            //   9db7c1e0 gui: '4 cols ; 1|A|Name||A," ; 0|B|Value||1,2 ; 1|C|||," ; 0|D|||-,3'
            //   9db7c1e0 rpc: '2 cols ; 1|Name|||A, 2\n ; 0|Value|||1,3'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||Name,A, 2\n ; 1|B|||Value,1,3'
            //   9db7c1e0 guiv: '4 cols ; 0|A|Name||-,-,13 ; 0|B|Value||1,2,23 ; 0|C|||-,-,33 ; 0|D|||-,3'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Name,A, 2\n ; 1|B|||Value,1,3 ; 0|C|||31,32,33'
            { "Name Value\nA 1\n\" 2\n\" 3",
              "2 cols ; 1|A|Name||A,\",\" ; 0|B|Value||1,2,3",
              "2 cols ; 1|Name|||A,\",\" ; 0|Value|||1,2,3",
              "2 cols ; 1|A|||Name,A,\",\" ; 1|B|||Value,1,2,3",
              "3 cols ; 1|A|Name||A,\",\" ; 0|B|Value||1,2,3 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name,A,\",\" ; 1|B|||Value,1,2,3 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 also joined the lines
            //   9db7c1e0 gui: '6 cols ; 1|A|x||1," ; 0|B|y||2,3 ; 0|C|||-,4 ; 0|D|||-,5 ; 1|E|||," ; 0|F|||-,6'
            //   9db7c1e0 rpc: '2 cols ; 1|x|||1, 3\n4 5\n ; 0|y|||2,6'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||x,1, 3\n4 5\n ; 1|B|||y,2,6'
            //   9db7c1e0 guiv: '6 cols ; 0|A|x||1,-,13 ; 0|B|y||2,3,23 ; 0|C|||-,4,33 ; 0|D|||-,5 ; 1|E|||," ; 0|F|||-,6'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||x,1, 3\n4 5\n ; 1|B|||y,2,6 ; 0|C|||31,32,33'
            { "x y\n1 2\n\" 3\n4 5\n\" 6",
              "2 cols ; 1|A|x||1,\",4,\" ; 0|B|y||2,3,5,6",
              "2 cols ; 1|x|||1,\",4,\" ; 0|y|||2,3,5,6",
              "2 cols ; 1|A|||x,1,\",4,\" ; 1|B|||y,2,3,5,6",
              "3 cols ; 1|A|x||1,\",4,\" ; 0|B|y||2,3,5,6 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1,\",4,\" ; 1|B|||y,2,3,5,6 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 also joined the lines
            //   9db7c1e0 gui: '2 cols ; 1|A|Name||A,2 ; 0|B|Value||1,3'
            //   9db7c1e0 rpc: '2 cols ; 1|Name|||A,\t2\n ; 0|Value|||1,3'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||Name,A,\t2\n ; 1|B|||Value,1,3'
            //   9db7c1e0 guiv: '3 cols ; 0|A|Name||-,2,13 ; 0|B|Value||1,3,23 ; 0|C|||31,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Name,A,\t2\n ; 1|B|||Value,1,3 ; 0|C|||31,32,33'
            { "Name\tValue\nA\t1\n\"\t2\n\"\t3",
              "2 cols ; 1|A|Name||A,\",\" ; 0|B|Value||1,2,3",
              "2 cols ; 1|Name|||A,\",\" ; 0|Value|||1,2,3",
              "2 cols ; 1|A|||Name,A,\",\" ; 1|B|||Value,1,2,3",
              "3 cols ; 1|A|Name||A,\",\" ; 0|B|Value||1,2,3 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name,A,\",\" ; 1|B|||Value,1,2,3 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 also joined the lines
            //   9db7c1e0 gui: '2 cols ; 1|A|||Name,A,",B ; 1|B|||,,",'
            //   9db7c1e0 rpc: '1 cols ; 1|Name|||A,\n,B'
            //   9db7c1e0 rpcf: '1 cols ; 1|A|||Name,A,\n,B'
            //   9db7c1e0 guiv: '3 cols ; 1|A|||Name,A,",B ; 1|B|||,,", ; 0|C|||31,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Name,A,\n,B ; 0|B|||21,22,23 ; 0|C|||31,32,33'
            { "Name\nA\n\"\n\"\nB",
              "1 cols ; 1|A|||Name,A,\",\",B",
              "1 cols ; 1|Name|||A,\",\",B",
              "1 cols ; 1|A|||Name,A,\",\",B",
              "3 cols ; 1|A|||Name,A,\",\",B ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name,A,\",\",B ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: paste_tsv follows the GUI rule
            //   9db7c1e0 rpc: '2 cols ; 1|Name|||A, 2\n, 4 ; 0|Value|||1,3'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||Name,A, 2\n, 4 ; 1|B|||Value,1,3,'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Name,A, 2\n, 4 ; 1|B|||Value,1,3, ; 0|C|||31,32,33'
            { "Name Value\nA 1\n\" 2\n\" 3\n\" 4",
              "2 cols ; 1|A|Name||A,\",\",\" ; 0|B|Value||1,2,3,4",
              "2 cols ; 1|Name|||A,\",\",\" ; 0|Value|||1,2,3,4",
              "2 cols ; 1|A|||Name,A,\",\",\" ; 1|B|||Value,1,2,3,4",
              "3 cols ; 1|A|Name||A,\",\",\" ; 0|B|Value||1,2,3,4 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name,A,\",\",\" ; 1|B|||Value,1,2,3,4 ; 0|C|||31,32,33" },
            { "Size\n5\"\n6\"",
              "1 cols ; 1|A|||Size,5\",6\"",
              "1 cols ; 1|Size|||5\",6\"",
              "1 cols ; 1|A|||Size,5\",6\"",
              "3 cols ; 1|A|||Size,5\",6\" ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Size,5\",6\" ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: paste_tsv follows the GUI rule
            //   9db7c1e0 rpc: '2 cols ; 1|1|||3 4 ; 0|2|||'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||1,3 4 ; 0|B|||2'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||1,3 4,13 ; 0|B|||2,-,23 ; 0|C|||31,32,33'
            { "1 2\n\"3 4",
              "2 cols ; 1|A|||1,\"3 ; 0|B|||2,4",
              "2 cols ; 1|1|||\"3 ; 0|2|||4",
              "2 cols ; 1|A|||1,\"3 ; 0|B|||2,4",
              "3 cols ; 0|A|||1,-,13 ; 0|B|||2,4,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||1,\"3,13 ; 0|B|||2,4,23 ; 0|C|||31,32,33" },
            { "5\" pipe",
              "1 cols ; 1|A|||5\" pipe",
              "1 cols ; 0|5\" pipe|||",
              "1 cols ; 1|A|||5\" pipe",
              "3 cols ; 0|A|||-,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||5\" pipe,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "Name,Value\nA,1\n\",2\n\",3",
              "2 cols ; 1|A|Name||A,\",\" ; 0|B|Value||1,2,3",
              "2 cols ; 1|Name|||A,\",\" ; 0|Value|||1,2,3",
              "2 cols ; 1|A|||Name,A,\",\" ; 1|B|||Value,1,2,3",
              "3 cols ; 1|A|Name||A,\",\" ; 0|B|Value||1,2,3 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name,A,\",\" ; 1|B|||Value,1,2,3 ; 0|C|||31,32,33" },
            { "x,y\n1,\",\"\n2,\";\"",
              "2 cols ; 0|A|x||1,2 ; 1|B|y||,,;",
              "2 cols ; 0|x|||1,2 ; 1|y|||,,;",
              "2 cols ; 1|A|||x,1,2 ; 1|B|||y,,,;",
              "3 cols ; 0|A|x||1,2,13 ; 0|B|y||-,-,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1,2 ; 1|B|||y,,,; ; 0|C|||31,32,33" },
            { "Name Value Note\nA 1 a\n\" 2 \"",
              "3 cols ; 1|A|Name||A,\" ; 0|B|Value||1,2 ; 1|C|Note||a,\"",
              "3 cols ; 1|Name|||A,\" ; 0|Value|||1,2 ; 1|Note|||a,\"",
              "3 cols ; 1|A|||Name,A,\" ; 1|B|||Value,1,2 ; 1|C|||Note,a,\"",
              "3 cols ; 0|A|Name||-,-,13 ; 0|B|Value||1,2,23 ; 0|C|Note||-,-,33",
              "3 cols ; 1|A|||Name,A,\" ; 1|B|||Value,1,2 ; 1|C|||Note,a,\"" },
            // R12Z-01: quoted cells that start with a blank (R's write.csv, LibreOffice "quote all
            // text cells") and Excel cells of several lines that start with a blank or a line break
            // kept their quotes, split at the ',' inside or split into two records; they give what
            // 9db7c1e0 gave again. The last three texts are ditto marks (R11V-02), not from the
            // 9db7c1e0 build: two of them in a tab-separated column do not join the lines between.
            { "\" leading space\",1\n\" x\",2",
              "2 cols ; 1|A|||leading space,x ; 0|B|||1,2",
              "2 cols ; 1|leading space||| x ; 0|1|||2",
              "2 cols ; 1|A||| leading space, x ; 0|B|||1,2",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A||| leading space, x,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33" },
            { "Name\tValue\n\" indented\nline2\"\t1\nB\t2",
              "2 cols ; 1|A|Name||indented\nline2,B ; 0|B|Value||1,2",
              "2 cols ; 1|Name||| indented\nline2,B ; 0|Value|||1,2",
              "2 cols ; 1|A|||Name, indented\nline2,B ; 1|B|||Value,1,2",
              "3 cols ; 0|A|Name||-,-,13 ; 0|B|Value||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name, indented\nline2,B ; 1|B|||Value,1,2 ; 0|C|||31,32,33" },
            { "Name\tValue\n\"\nline2\"\t1\nB\t2",
              "2 cols ; 1|A|Name||line2,B ; 0|B|Value||1,2",
              "2 cols ; 1|Name|||\nline2,B ; 0|Value|||1,2",
              "2 cols ; 1|A|||Name,\nline2,B ; 1|B|||Value,1,2",
              "3 cols ; 0|A|Name||-,-,13 ; 0|B|Value||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name,\nline2,B ; 1|B|||Value,1,2 ; 0|C|||31,32,33" },
            { "\" a, b\",1\n\" c, d\",2",
              "2 cols ; 1|A|||a, b,c, d ; 0|B|||1,2",
              "2 cols ; 1|a, b||| c, d ; 0|1|||2",
              "2 cols ; 1|A||| a, b, c, d ; 0|B|||1,2",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A||| a, b, c, d,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33" },
            { "\" a; b\";1\n\" c; d\";2",
              "2 cols ; 1|A|||a; b,c; d ; 0|B|||1,2",
              "2 cols ; 1|a; b||| c; d ; 0|1|||2",
              "2 cols ; 1|A||| a; b, c; d ; 0|B|||1,2",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A||| a; b, c; d,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33" },
            { "\" a\"\t1\n\" b\"\t2",
              "2 cols ; 1|A|||a,b ; 0|B|||1,2",
              "2 cols ; 1|a||| b ; 0|1|||2",
              "2 cols ; 1|A||| a, b ; 0|B|||1,2",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A||| a, b,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: the GUI reads the quoted cell as one cell, as table.paste_tsv does
            //   9db7c1e0 gui: '4 cols ; 1|A|||"," ; 1|B|||a,c ; 1|C|||b",d" ; 0|D|||1,2'
            //   9db7c1e0 guiv: '4 cols ; 0|A|||-,-,13 ; 0|B|||-,-,23 ; 0|C|||-,-,33 ; 0|D|||1,2'
            { "\" a b\" 1\n\" c d\" 2",
              "2 cols ; 1|A|||a b,c d ; 0|B|||1,2",
              "2 cols ; 1|a b||| c d ; 0|1|||2",
              "2 cols ; 1|A||| a b, c d ; 0|B|||1,2",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A||| a b, c d,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33" },
            { "A\t\" \"\nB\t1",
              "2 cols ; 1|A|A||B ; 0|B|||1",
              "2 cols ; 1|A|||B ; 0|2|||1",
              "2 cols ; 1|A|||A,B ; 0|B|||-,1",
              "3 cols ; 0|A|A||-,12,13 ; 0|B|||1,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||A,B,13 ; 0|B|||-,1,23 ; 0|C|||31,32,33" },
            { "x\ty\n1\t2\n\"\t3\n4\t5\n\"\t6",
              "2 cols ; 1|A|x||1,\",4,\" ; 0|B|y||2,3,5,6",
              "2 cols ; 1|x|||1,\",4,\" ; 0|y|||2,3,5,6",
              "2 cols ; 1|A|||x,1,\",4,\" ; 1|B|||y,2,3,5,6",
              "3 cols ; 1|A|x||1,\",4,\" ; 0|B|y||2,3,5,6 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1,\",4,\" ; 1|B|||y,2,3,5,6 ; 0|C|||31,32,33" },
            { "x\ty\n1\t\"\n2\t\"\n3\t4",
              "2 cols ; 0|A|x||1,2,3 ; 1|B|y||\",\",4",
              "2 cols ; 0|x|||1,2,3 ; 1|y|||\",\",4",
              "2 cols ; 1|A|||x,1,2,3 ; 1|B|||y,\",\",4",
              "3 cols ; 0|A|x||1,2,3 ; 1|B|y||\",\",4 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1,2,3 ; 1|B|||y,\",\",4 ; 0|C|||31,32,33" },
            { "\" 2\n\" 3",
              "2 cols ; 1|A|||\",\" ; 0|B|||2,3",
              "2 cols ; 1|\"|||\" ; 0|2|||3",
              "2 cols ; 1|A|||\",\" ; 0|B|||2,3",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||2,3,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||\",\",13 ; 0|B|||2,3,23 ; 0|C|||31,32,33" },
            // R13Y: every text of the R11V, R12Z and R13Y comparisons with a 9db7c1e0 build
            // (r11v, r12z, r13y), the strings from the build of R13Y-01..03: what 9db7c1e0
            // gave, or the changes made on purpose (noted). Separated cells that start with a
            // blank or a line break are quoted cells again (R13Y-01, R13Y-02), a one-column
            // paste_tsv drops the quotes of a quoted line (R13Y-03), ditto marks stay values.
            { "Instrument: XRD-6100\nDate: 2026/12/01\nOperator: Shimizu\n2theta Intensity\n10.00 123\n10.02 130\n10.04 128",
              "2 cols ; 1|A|||Instrument:,Date:,Operator:,2theta,10.00,10.02,10.04 ; 1|B|||XRD-6100,2026/12/01,Shimizu,Intensity,123,130,128",
              "2 cols ; 1|Instrument:|||Date:,Operator:,2theta,10.00,10.02,10.04 ; 1|XRD-6100|||2026/12/01,Shimizu,Intensity,123,130,128",
              "2 cols ; 1|A|||Instrument:,Date:,Operator:,2theta,10.00,10.02,10.04 ; 1|B|||XRD-6100,2026/12/01,Shimizu,Intensity,123,130,128",
              "3 cols ; 1|A|||Instrument:,Date:,Operator:,2theta,10.00,10.02,10.04 ; 1|B|||XRD-6100,2026/12/01,Shimizu,Intensity,123,130,128 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Instrument:,Date:,Operator:,2theta,10.00,10.02,10.04 ; 1|B|||XRD-6100,2026/12/01,Shimizu,Intensity,123,130,128 ; 0|C|||31,32,33" },
            { "Sample: Al-Zn-Mg\nScan speed 2 deg/min\n\nAngle Count\n20 100\n21 110",
              "4 cols ; 1|A|Sample:||Scan,,Angle,20,21 ; 1|B|Al-Zn-Mg||speed,,Count,100,110 ; 0|C|||2 ; 1|D|||deg/min,,,,",
              "4 cols ; 1|Sample:|||Scan,,Angle,20,21 ; 1|Al-Zn-Mg|||speed,,Count,100,110 ; 0|3|||2 ; 1|4|||deg/min,,,,",
              "4 cols ; 1|A|||Sample:,Scan,,Angle,20,21 ; 1|B|||Al-Zn-Mg,speed,,Count,100,110 ; 0|C|||-,2 ; 1|D|||,deg/min,,,,",
              "4 cols ; 1|A|Sample:||Scan,,Angle,20,21 ; 1|B|Al-Zn-Mg||speed,,Count,100,110 ; 0|C|||2 ; 1|D|||deg/min,,,,",
              "4 cols ; 1|A|||Sample:,Scan,,Angle,20,21 ; 1|B|||Al-Zn-Mg,speed,,Count,100,110 ; 0|C|||-,2 ; 1|D|||,deg/min,,,," },
            { "Time (s) Load (N)\n0 0.0\n1 12.5",
              "4 cols ; 0|A|Time||0,1 ; 0|B|(s)||0,12.5 ; 0|C|Load|| ; 0|D|(N)||",
              "4 cols ; 0|Time|||0,1 ; 0|(s)|||0,12.5 ; 0|Load||| ; 0|(N)|||",
              "4 cols ; 1|A|||Time,0,1 ; 1|B|||(s),0.0,12.5 ; 1|C|||Load,, ; 1|D|||(N),,",
              "4 cols ; 0|A|Time||0,1,13 ; 0|B|(s)||0,12.5,23 ; 0|C|Load||-,-,33 ; 0|D|(N)||",
              "4 cols ; 1|A|||Time,0,1 ; 1|B|||(s),0.0,12.5 ; 1|C|||Load,, ; 1|D|||(N),," },
            { "Time Load\ns N\n0 0\n1 12.5",
              "2 cols ; 0|A|Time|s|0,1 ; 0|B|Load|N|0,12.5",
              "2 cols ; 0|Time|Time|s|0,1 ; 0|Load|Load|N|0,12.5",
              "2 cols ; 1|A|||Time,s,0,1 ; 1|B|||Load,N,0,12.5",
              "3 cols ; 0|A|Time|s|0,1,13 ; 0|B|Load|N|0,12.5,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Time,s,0,1 ; 1|B|||Load,N,0,12.5 ; 0|C|||31,32,33" },
            { "Sample 1 Sample 2\n1.2 1.5\n1.3 1.6",
              "4 cols ; 0|A|Sample||1.2,1.3 ; 0|B|1||1.5,1.6 ; 0|C|Sample|| ; 0|D|2||",
              "4 cols ; 0|Sample|||1.2,1.3 ; 0|1|||1.5,1.6 ; 0|Sample_2||| ; 0|2|||",
              "4 cols ; 1|A|||Sample,1.2,1.3 ; 0|B|||1,1.5,1.6 ; 1|C|||Sample,, ; 0|D|||2",
              "4 cols ; 0|A|Sample||1.2,1.3,13 ; 0|B|1||1.5,1.6,23 ; 0|C|Sample||-,-,33 ; 0|D|2||",
              "4 cols ; 1|A|||Sample,1.2,1.3 ; 0|B|||1,1.5,1.6 ; 1|C|||Sample,, ; 0|D|||2" },
            { "T1 T2\n300 310\n301 311",
              "2 cols ; 0|A|T1||300,301 ; 0|B|T2||310,311",
              "2 cols ; 0|T1|||300,301 ; 0|T2|||310,311",
              "2 cols ; 1|A|||T1,300,301 ; 1|B|||T2,310,311",
              "3 cols ; 0|A|T1||300,301,13 ; 0|B|T2||310,311,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||T1,300,301 ; 1|B|||T2,310,311 ; 0|C|||31,32,33" },
            { "x y\n-1.5e-3 2.0E+05\n-2 -3",
              "2 cols ; 0|A|x||-0.0015,-2 ; 0|B|y||200000,-3",
              "2 cols ; 0|x|||-0.0015,-2 ; 0|y|||200000,-3",
              "2 cols ; 1|A|||x,-1.5e-3,-2 ; 1|B|||y,2.0E+05,-3",
              "3 cols ; 0|A|x||-0.0015,-2,13 ; 0|B|y||200000,-3,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,-1.5e-3,-2 ; 1|B|||y,2.0E+05,-3 ; 0|C|||31,32,33" },
            { "Strain\n-1e-3\n2.5E-4",
              "1 cols ; 0|A|Strain||-0.001,0.00025",
              "1 cols ; 0|Strain|||-0.001,0.00025",
              "1 cols ; 1|A|||Strain,-1e-3,2.5E-4",
              "3 cols ; 0|A|Strain||-0.001,0.00025,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Strain,-1e-3,2.5E-4 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "x y\n1 NaN\n2\n3 4",
              "2 cols ; 0|A|x||1,2,3 ; 0|B|y||-,-,4",
              "2 cols ; 0|x|||1,2,3 ; 0|y|||-,-,4",
              "2 cols ; 1|A|||x,1,2,3 ; 1|B|||y,NaN,,4",
              "3 cols ; 0|A|x||1,2,3 ; 0|B|y||-,-,4 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1,2,3 ; 1|B|||y,NaN,,4 ; 0|C|||31,32,33" },
            { "Stress\n1\nNaN\n3",
              "1 cols ; 0|A|Stress||1,-,3",
              "1 cols ; 0|Stress|||1,-,3",
              "1 cols ; 1|A|||Stress,1,NaN,3",
              "3 cols ; 0|A|Stress||1,-,3 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Stress,1,NaN,3 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "x y\n1 2\n\n3 4",
              "2 cols ; 0|A|x||1,-,3 ; 0|B|y||2,-,4",
              "2 cols ; 0|x|||1,-,3 ; 0|y|||2,-,4",
              "2 cols ; 1|A|||x,1,,3 ; 1|B|||y,2,,4",
              "3 cols ; 0|A|x||1,-,3 ; 0|B|y||2,-,4 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1,,3 ; 1|B|||y,2,,4 ; 0|C|||31,32,33" },
            { "Stress\n1\n\n2",
              "1 cols ; 0|A|Stress||1,-,2",
              "1 cols ; 0|Stress|||1,-,2",
              "1 cols ; 1|A|||Stress,1,,2",
              "3 cols ; 0|A|Stress||1,-,2 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Stress,1,,2 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: paste_tsv follows the GUI rule
            //   9db7c1e0 rpc: '4 cols ; 0|x|||1,3 ; 0|y|||2,4 ; 0|3||| ; 0|4|||'
            //   9db7c1e0 rpcf: '4 cols ; 1|A|||x,1,3 ; 1|B|||y,2,4 ; 0|C||| ; 0|D|||'
            //   9db7c1e0 rpcfv: '4 cols ; 1|A|||x,1,3 ; 1|B|||y,2,4 ; 0|C||| ; 0|D|||'
            { "x y  \n1 2  \n3 4  ",
              "2 cols ; 0|A|x||1,3 ; 0|B|y||2,4",
              "2 cols ; 0|x|||1,3 ; 0|y|||2,4",
              "2 cols ; 1|A|||x,1,3 ; 1|B|||y,2,4",
              "3 cols ; 0|A|x||1,3,13 ; 0|B|y||2,4,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1,3 ; 1|B|||y,2,4 ; 0|C|||31,32,33" },
            { "x,y\n1,2\n3,4",
              "2 cols ; 0|A|x||1,3 ; 0|B|y||2,4",
              "2 cols ; 0|x|||1,3 ; 0|y|||2,4",
              "2 cols ; 1|A|||x,1,3 ; 1|B|||y,2,4",
              "3 cols ; 0|A|x||1,3,13 ; 0|B|y||2,4,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1,3 ; 1|B|||y,2,4 ; 0|C|||31,32,33" },
            { "Time,Stress\ns,MPa\n0,1.2",
              "2 cols ; 0|A|Time|s|0 ; 0|B|Stress|MPa|1.2",
              "2 cols ; 0|Time|Time|s|0 ; 0|Stress|Stress|MPa|1.2",
              "2 cols ; 1|A|||Time,s,0 ; 1|B|||Stress,MPa,1.2",
              "3 cols ; 0|A|Time|s|0,12,13 ; 0|B|Stress|MPa|1.2,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Time,s,0 ; 1|B|||Stress,MPa,1.2 ; 0|C|||31,32,33" },
            { "x;y\n1,5;2,5\n3;4",
              "3 cols ; 1|A|x;y||1,3;4 ; 1|B|||5;2, ; 0|C|||5",
              "2 cols ; 0|x|||1.5,3 ; 0|y|||2.5,4",
              "2 cols ; 1|A|||x,1,5,3 ; 1|B|||y,2,5,4",
              "3 cols ; 0|A|x;y||1,-,13 ; 0|B|||-,-,23 ; 0|C|||5,-,33",
              "3 cols ; 1|A|||x,1,5,3 ; 1|B|||y,2,5,4 ; 0|C|||31,32,33" },
            { "x\ty\n1 2\t3\n4\t5",
              "2 cols ; 1|A|x||1 2,4 ; 0|B|y||3,5",
              "2 cols ; 1|x|||1 2,4 ; 0|y|||3,5",
              "2 cols ; 1|A|||x,1 2,4 ; 1|B|||y,3,5",
              "3 cols ; 0|A|x||-,4,13 ; 0|B|y||3,5,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1 2,4 ; 1|B|||y,3,5 ; 0|C|||31,32,33" },
            { "x\ty\t\n1\t2\t\n3\t4\t\n",
              "3 cols ; 0|A|x||1,3 ; 0|B|y||2,4 ; 0|C|||",
              "3 cols ; 0|x|||1,3 ; 0|y|||2,4 ; 0|3|||",
              "3 cols ; 1|A|||x,1,3 ; 1|B|||y,2,4 ; 0|C|||",
              "3 cols ; 0|A|x||1,3,13 ; 0|B|y||2,4,23 ; 0|C|||-,-,33",
              "3 cols ; 1|A|||x,1,3 ; 1|B|||y,2,4 ; 0|C|||" },
            { "a\tb\tc\n1\t\t3\n\t5\t6\n",
              "3 cols ; 0|A|a||1 ; 0|B|b||-,5 ; 0|C|c||3,6",
              "3 cols ; 0|a|||1 ; 0|b|||-,5 ; 0|c|||3,6",
              "3 cols ; 1|A|||a,1, ; 1|B|||b,,5 ; 1|C|||c,3,6",
              "3 cols ; 0|A|a||1,-,13 ; 0|B|b||-,5,23 ; 0|C|c||3,6,33",
              "3 cols ; 1|A|||a,1, ; 1|B|||b,,5 ; 1|C|||c,3,6" },
            { "Time\tStress\ns\tMPa\ncomment1\tcomment2\n0\t1.2\n1\t2.3",
              "2 cols ; 0|A|Time|s|0,1 ; 0|B|Stress|MPa|1.2,2.3",
              "2 cols ; 1|Time|||s,comment1,0,1 ; 1|Stress|||MPa,comment2,1.2,2.3",
              "2 cols ; 1|A|||Time,s,comment1,0,1 ; 1|B|||Stress,MPa,comment2,1.2,2.3",
              "3 cols ; 0|A|Time|s|0,1,13 ; 0|B|Stress|MPa|1.2,2.3,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Time,s,comment1,0,1 ; 1|B|||Stress,MPa,comment2,1.2,2.3 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: a title of three lines over one column
            //   9db7c1e0 gui: '2 cols ; 0|A|Stress|MPa|1.2,1.3 ; 0|B|||'
            //   9db7c1e0 guiv: '3 cols ; 0|A|Stress|MPa|1.2,1.3,13 ; 0|B|||-,-,23 ; 0|C|||31,32,33'
            { "Stress\nMPa\nspecimen A\n1.2\n1.3",
              "1 cols ; 0|A|Stress|MPa|1.2,1.3",
              "1 cols ; 1|Stress|||MPa,specimen A,1.2,1.3",
              "1 cols ; 1|A|||Stress,MPa,specimen A,1.2,1.3",
              "3 cols ; 0|A|Stress|MPa|1.2,1.3,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Stress,MPa,specimen A,1.2,1.3 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "1.5 2.5 3.5",
              "3 cols ; 0|A|||1.5 ; 0|B|||2.5 ; 0|C|||3.5",
              "1 cols ; 0|1.5 2.5 3.5|||",
              "1 cols ; 1|A|||1.5 2.5 3.5",
              "3 cols ; 0|A|||1.5,12,13 ; 0|B|||2.5,22,23 ; 0|C|||3.5,32,33",
              "3 cols ; 1|A|||1.5 2.5 3.5,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "3.14",
              "1 cols ; 0|A|||3.14",
              "1 cols ; 0|3.14|||",
              "1 cols ; 0|A|||3.14",
              "3 cols ; 0|A|||3.14,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 0|A|||3.14,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "abc",
              "1 cols ; 1|A|||abc",
              "1 cols ; 0|abc|||",
              "1 cols ; 1|A|||abc",
              "3 cols ; 0|A|||-,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||abc,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "Pipe Size\n5\" pipe 10\n6\" pipe 12",
              "3 cols ; 1|A|Pipe||5\",6\" ; 1|B|Size||pipe,pipe ; 0|C|||10,12",
              "3 cols ; 1|Pipe|||5\",6\" ; 1|Size|||pipe,pipe ; 0|3|||10,12",
              "3 cols ; 1|A|||Pipe,5\",6\" ; 1|B|||Size,pipe,pipe ; 0|C|||-,10,12",
              "3 cols ; 0|A|Pipe||-,-,13 ; 0|B|Size||-,-,23 ; 0|C|||10,12,33",
              "3 cols ; 1|A|||Pipe,5\",6\" ; 1|B|||Size,pipe,pipe ; 0|C|||-,10,12" },
            // on purpose not as 9db7c1e0: paste_tsv follows the GUI rule
            //   9db7c1e0 rpc: '2 cols ; 1|x|||a 1\nb,3 ; 0|y|||2,4'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||x,a 1\nb,3 ; 1|B|||y,2,4'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||x,a 1\nb,3 ; 1|B|||y,2,4 ; 0|C|||31,32,33'
            { "x y\n\"a 1\n\"b 2\n3 4",
              "4 cols ; 1|A|x||\"a,3 ; 0|B|y||1,4 ; 1|C|||\"b, ; 0|D|||2",
              "4 cols ; 1|x|||\"a,3 ; 0|y|||1,4 ; 1|3|||\"b, ; 0|4|||2",
              "4 cols ; 1|A|||x,\"a,3 ; 1|B|||y,1,4 ; 1|C|||,\"b, ; 0|D|||-,2",
              "4 cols ; 0|A|x||-,3,13 ; 0|B|y||1,4,23 ; 0|C|||-,-,33 ; 0|D|||2",
              "4 cols ; 1|A|||x,\"a,3 ; 1|B|||y,1,4 ; 1|C|||,\"b, ; 0|D|||-,2" },
            { "#Time Stress\n0 1\n1 2",
              "2 cols ; 0|A|||0,1 ; 0|B|||1,2",
              "2 cols ; 0|0|||1 ; 0|1|||2",
              "2 cols ; 0|A|||0,1 ; 0|B|||1,2",
              "3 cols ; 0|A|||0,1,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 0|A|||0,1,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33" },
            { "# meta\n# meta2\nNo Value\n#1 10\n#2 20",
              "2 cols ; 1|A|No||#1,#2 ; 0|B|Value||10,20",
              "2 cols ; 1|No|||#1,#2 ; 0|Value|||10,20",
              "2 cols ; 1|A|||No,#1,#2 ; 1|B|||Value,10,20",
              "3 cols ; 0|A|No||-,-,13 ; 0|B|Value||10,20,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||No,#1,#2 ; 1|B|||Value,10,20 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: paste_tsv follows the GUI rule
            //   9db7c1e0 rpc: '10 cols ; 0|1||| ; 0|2||| ; 0|3|||-,10 ; 0|x|||1 ; 0|5||| ; 0|6|||-,20 ; 0|7||| ; 0|8|||2 ; 0|9||| ; 0|y|||'
            //   9db7c1e0 rpcf: '10 cols ; 0|A||| ; 0|B||| ; 0|C|||-,-,10 ; 1|D|||x,1.0, ; 0|E||| ; 0|F|||-,-,20 ; 0|G||| ; 0|H|||-,2 ; 0|I||| ; 1|J|||y,,'
            //   9db7c1e0 rpcfv: '10 cols ; 0|A||| ; 0|B||| ; 0|C|||-,-,10 ; 1|D|||x,1.0, ; 0|E||| ; 0|F|||-,-,20 ; 0|G||| ; 0|H|||-,2 ; 0|I||| ; 1|J|||y,,'
            { "   x      y\n   1.0    2.0\n  10.0   20.0",
              "2 cols ; 0|A|x||1,10 ; 0|B|y||2,20",
              "2 cols ; 0|x|||1,10 ; 0|y|||2,20",
              "2 cols ; 1|A|||x,1.0,10.0 ; 1|B|||y,2.0,20.0",
              "3 cols ; 0|A|x||1,10,13 ; 0|B|y||2,20,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1.0,10.0 ; 1|B|||y,2.0,20.0 ; 0|C|||31,32,33" },
            { "Date Value\n2026/12/01 5\n2026/12/02 6",
              "2 cols ; 1|A|Date||2026/12/01,2026/12/02 ; 0|B|Value||5,6",
              "2 cols ; 1|Date|||2026/12/01,2026/12/02 ; 0|Value|||5,6",
              "2 cols ; 1|A|||Date,2026/12/01,2026/12/02 ; 1|B|||Value,5,6",
              "3 cols ; 0|A|Date||-,-,13 ; 0|B|Value||5,6,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Date,2026/12/01,2026/12/02 ; 1|B|||Value,5,6 ; 0|C|||31,32,33" },
            { "Comment\nok\n1\nng",
              "1 cols ; 1|A|Comment|ok|1,ng",
              "1 cols ; 1|Comment|Comment|ok|1,ng",
              "1 cols ; 1|A|||Comment,ok,1,ng",
              "3 cols ; 0|A|Comment|ok|1,-,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Comment,ok,1,ng ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "Stress (MPa)\n-\n1.2",
              "1 cols ; 0|A|Stress|-|1.2",
              "1 cols ; 0|Stress|Stress|-|1.2",
              "1 cols ; 1|A|||Stress (MPa),-,1.2",
              "3 cols ; 0|A|Stress|-|1.2,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Stress (MPa),-,1.2 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "100\n1 2\n3 4",
              "2 cols ; 0|A|||100,1,3 ; 0|B|||-,2,4",
              "2 cols ; 0|100|||1,3 ; 0|2|||2,4",
              "2 cols ; 0|A|||100,1,3 ; 0|B|||-,2,4",
              "3 cols ; 0|A|||100,1,3 ; 0|B|||-,2,4 ; 0|C|||31,32,33",
              "3 cols ; 0|A|||100,1,3 ; 0|B|||-,2,4 ; 0|C|||31,32,33" },
            { "Points 3\n1 2\n3 4\n5 6",
              "2 cols ; 0|A|Points||1,3,5 ; 0|B|3||2,4,6",
              "2 cols ; 0|Points|||1,3,5 ; 0|3|||2,4,6",
              "2 cols ; 1|A|||Points,1,3,5 ; 0|B|||3,2,4,6",
              "3 cols ; 0|A|Points||1,3,5 ; 0|B|3||2,4,6 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Points,1,3,5 ; 0|B|||3,2,4,6 ; 0|C|||31,32,33" },
            { "Strain Stress\n% MPa\n0.1 100\n0.2 200",
              "2 cols ; 0|A|Strain|%|0.1,0.2 ; 0|B|Stress|MPa|100,200",
              "2 cols ; 0|Strain|Strain|%|0.1,0.2 ; 0|Stress|Stress|MPa|100,200",
              "2 cols ; 1|A|||Strain,%,0.1,0.2 ; 1|B|||Stress,MPa,100,200",
              "3 cols ; 0|A|Strain|%|0.1,0.2,13 ; 0|B|Stress|MPa|100,200,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Strain,%,0.1,0.2 ; 1|B|||Stress,MPa,100,200 ; 0|C|||31,32,33" },
            { "Sample 1\tSample 2\n1.2\t1.5",
              "2 cols ; 0|A|Sample 1||1.2 ; 0|B|Sample 2||1.5",
              "2 cols ; 0|Sample 1|||1.2 ; 0|Sample 2|||1.5",
              "2 cols ; 1|A|||Sample 1,1.2 ; 1|B|||Sample 2,1.5",
              "3 cols ; 0|A|Sample 1||1.2,12,13 ; 0|B|Sample 2||1.5,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Sample 1,1.2,13 ; 1|B|||Sample 2,1.5,23 ; 0|C|||31,32,33" },
            { "\"a\nb\",1\n2,3",
              "2 cols ; 0|A|a b||2 ; 0|B|1||3",
              "2 cols ; 0|ab|||2 ; 0|1|||3",
              "2 cols ; 1|A|||a\nb,2 ; 0|B|||1,3",
              "3 cols ; 0|A|a b||2,12,13 ; 0|B|1||3,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||a\nb,2,13 ; 0|B|||1,3,23 ; 0|C|||31,32,33" },
            { "1,234\n2,345",
              "1 cols ; 0|A|||1234,2345",
              "2 cols ; 0|1|||2 ; 0|234|||345",
              "2 cols ; 0|A|||1,2 ; 0|B|||234,345",
              "3 cols ; 0|A|||1234,2345,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 0|A|||1,2,13 ; 0|B|||234,345,23 ; 0|C|||31,32,33" },
            { "x y\r\n1 2\r\n3 4\r\n",
              "2 cols ; 0|A|x||1,3 ; 0|B|y||2,4",
              "2 cols ; 0|x|||1,3 ; 0|y|||2,4",
              "2 cols ; 1|A|||x,1,3 ; 1|B|||y,2,4",
              "3 cols ; 0|A|x||1,3,13 ; 0|B|y||2,4,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1,3 ; 1|B|||y,2,4 ; 0|C|||31,32,33" },
            { "\n\nx y\n1 2\n",
              "2 cols ; 1|A|||,,x,1 ; 1|B|||,,y,2",
              "2 cols ; 1|1|||,x,1 ; 1|2|||,y,2",
              "2 cols ; 1|A|||,,x,1 ; 1|B|||,,y,2",
              "3 cols ; 1|A|||,,x,1 ; 1|B|||,,y,2 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||,,x,1 ; 1|B|||,,y,2 ; 0|C|||31,32,33" },
            { "  Stress\n  1\n  2",
              "1 cols ; 0|A|Stress||1,2",
              "1 cols ; 0|Stress|||1,2",
              "1 cols ; 1|A|||Stress,1,2",
              "3 cols ; 0|A|Stress||1,2,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Stress,1,2 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "Instrument A\nDate 2026-12-01\nLoad\n1\n2",
              "1 cols ; 0|A|Instrument A|Date 2026-12-01|1,2",
              "1 cols ; 1|Instrument A|||Date 2026-12-01,Load,1,2",
              "1 cols ; 1|A|||Instrument A,Date 2026-12-01,Load,1,2",
              "3 cols ; 0|A|Instrument A|Date 2026-12-01|1,2,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Instrument A,Date 2026-12-01,Load,1,2 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "Instrument A\nDate 2026-12-01\nOperator B\nRate 1 mm/min\nx y\n1 2\n3 4",
              "3 cols ; 1|A|||Instrument,Date,Operator,Rate,x,1,3 ; 1|B|||A,2026-12-01,B,1,y,2,4 ; 1|C|||,,,mm/min,,,",
              "3 cols ; 1|Instrument|||Date,Operator,Rate,x,1,3 ; 1|A|||2026-12-01,B,1,y,2,4 ; 1|3|||,,mm/min,,,",
              "3 cols ; 1|A|||Instrument,Date,Operator,Rate,x,1,3 ; 1|B|||A,2026-12-01,B,1,y,2,4 ; 1|C|||,,,mm/min,,,",
              "3 cols ; 1|A|||Instrument,Date,Operator,Rate,x,1,3 ; 1|B|||A,2026-12-01,B,1,y,2,4 ; 1|C|||,,,mm/min,,,",
              "3 cols ; 1|A|||Instrument,Date,Operator,Rate,x,1,3 ; 1|B|||A,2026-12-01,B,1,y,2,4 ; 1|C|||,,,mm/min,,," },
            // on purpose not as 9db7c1e0: paste_tsv follows the GUI rule
            //   9db7c1e0 rpc: '1 cols ; 1|Sample 1|||1.2,1.3,,Sample 2,2.2,2.3'
            //   9db7c1e0 rpcf: '1 cols ; 1|A|||Sample 1,1.2,1.3,,Sample 2,2.2,2.3'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Sample 1,1.2,1.3,,Sample 2,2.2,2.3 ; 0|B|||21,22,23 ; 0|C|||31,32,33'
            { "Sample 1\n1.2\n1.3\n\nSample 2\n2.2\n2.3",
              "2 cols ; 1|A|||Sample,1.2,1.3,,Sample,2.2,2.3 ; 0|B|||1,-,-,-,2",
              "2 cols ; 1|Sample|||1.2,1.3,,Sample,2.2,2.3 ; 0|1|||-,-,-,2",
              "2 cols ; 1|A|||Sample,1.2,1.3,,Sample,2.2,2.3 ; 0|B|||1,-,-,-,2",
              "3 cols ; 1|A|||Sample,1.2,1.3,,Sample,2.2,2.3 ; 0|B|||1,-,-,-,2 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Sample,1.2,1.3,,Sample,2.2,2.3 ; 0|B|||1,-,-,-,2 ; 0|C|||31,32,33" },
            { "a\"b 1\n2 3",
              "2 cols ; 0|A|a\"b||2 ; 0|B|1||3",
              "2 cols ; 0|a\"b|||2 ; 0|1|||3",
              "2 cols ; 1|A|||a\"b,2 ; 0|B|||1,3",
              "3 cols ; 0|A|a\"b||2,12,13 ; 0|B|1||3,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||a\"b,2,13 ; 0|B|||1,3,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: the GUI reads the quoted cell as one cell, as table.paste_tsv does
            //   9db7c1e0 gui: '3 cols ; 1|A|||"Sample,"Sample ; 1|B|||A",B" ; 0|C|||1.2,1.3'
            //   9db7c1e0 guiv: '3 cols ; 0|A|||-,-,13 ; 0|B|||-,-,23 ; 0|C|||1.2,1.3,33'
            { "\"Sample A\" 1.2\n\"Sample B\" 1.3",
              "2 cols ; 1|A|||Sample A,Sample B ; 0|B|||1.2,1.3",
              "2 cols ; 1|Sample A|||Sample B ; 0|1.2|||1.3",
              "2 cols ; 1|A|||Sample A,Sample B ; 0|B|||1.2,1.3",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||1.2,1.3,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Sample A,Sample B,13 ; 0|B|||1.2,1.3,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: an unclosed quote does not join the rows after it (9db7c1e0 lost a row)
            //   9db7c1e0 gui: '2 cols ; 1|A|Pipe||5 pipe\t10\n6pipe ; 0|B|Size||12'
            //   9db7c1e0 rpc: '2 cols ; 1|Pipe|||5 pipe\t10\n6pipe ; 0|Size|||12'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||Pipe,5 pipe\t10\n6pipe ; 1|B|||Size,12'
            //   9db7c1e0 guiv: '3 cols ; 0|A|Pipe||-,12,13 ; 0|B|Size||12,22,23 ; 0|C|||31,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Pipe,5 pipe\t10\n6pipe,13 ; 1|B|||Size,12,23 ; 0|C|||31,32,33'
            { "Pipe\tSize\n\"5 pipe\t10\n\"6 pipe\t12",
              "2 cols ; 1|A|Pipe||\"5 pipe,\"6 pipe ; 0|B|Size||10,12",
              "2 cols ; 1|Pipe|||\"5 pipe,\"6 pipe ; 0|Size|||10,12",
              "2 cols ; 1|A|||Pipe,\"5 pipe,\"6 pipe ; 1|B|||Size,10,12",
              "3 cols ; 0|A|Pipe||-,-,13 ; 0|B|Size||10,12,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Pipe,\"5 pipe,\"6 pipe ; 1|B|||Size,10,12 ; 0|C|||31,32,33" },
            { "x y\n1 2\n3 4\n# end",
              "2 cols ; 1|A|x||1,3,# ; 1|B|y||2,4,end",
              "2 cols ; 1|x|||1,3,# ; 1|y|||2,4,end",
              "2 cols ; 1|A|||x,1,3,# ; 1|B|||y,2,4,end",
              "3 cols ; 1|A|x||1,3,# ; 1|B|y||2,4,end ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1,3,# ; 1|B|||y,2,4,end ; 0|C|||31,32,33" },
            { "T (K) R (Ohm)\n300 1.2e-3\n301 1.3e-3",
              "4 cols ; 0|A|T||300,301 ; 0|B|(K)||0.0012,0.0013 ; 0|C|R|| ; 0|D|(Ohm)||",
              "4 cols ; 0|T|||300,301 ; 0|(K)|||0.0012,0.0013 ; 0|R||| ; 0|(Ohm)|||",
              "4 cols ; 1|A|||T,300,301 ; 1|B|||(K),1.2e-3,1.3e-3 ; 1|C|||R,, ; 1|D|||(Ohm),,",
              "4 cols ; 0|A|T||300,301,13 ; 0|B|(K)||0.0012,0.0013,23 ; 0|C|R||-,-,33 ; 0|D|(Ohm)||",
              "4 cols ; 1|A|||T,300,301 ; 1|B|||(K),1.2e-3,1.3e-3 ; 1|C|||R,, ; 1|D|||(Ohm),," },
            { "x\n1\n2\n3 ",
              "1 cols ; 0|A|x||1,2,3",
              "1 cols ; 0|x|||1,2,3",
              "1 cols ; 1|A|||x,1,2,3",
              "3 cols ; 0|A|x||1,2,3 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1,2,3 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "1\t2\n3\t4\n\t\n",
              "2 cols ; 0|A|||1,3 ; 0|B|||2,4",
              "2 cols ; 0|1|||3 ; 0|2|||4",
              "2 cols ; 0|A|||1,3 ; 0|B|||2,4",
              "3 cols ; 0|A|||1,3 ; 0|B|||2,4 ; 0|C|||31,32,33",
              "3 cols ; 0|A|||1,3 ; 0|B|||2,4 ; 0|C|||31,32,33" },
            { "Sample 1 1.2\nSample 2 1.3",
              "3 cols ; 1|A|||Sample,Sample ; 0|B|||1,2 ; 0|C|||1.2,1.3",
              "3 cols ; 1|Sample|||Sample ; 0|1|||2 ; 0|1.2|||1.3",
              "3 cols ; 1|A|||Sample,Sample ; 0|B|||1,2 ; 0|C|||1.2,1.3",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||1,2,23 ; 0|C|||1.2,1.3,33",
              "3 cols ; 1|A|||Sample,Sample,13 ; 0|B|||1,2,23 ; 0|C|||1.2,1.3,33" },
            { "Load\n1.0 kN\n2.0 kN",
              "2 cols ; 0|A|Load||1,2 ; 1|B|||kN,kN",
              "2 cols ; 0|Load|||1,2 ; 1|2|||kN,kN",
              "2 cols ; 1|A|||Load,1.0,2.0 ; 1|B|||,kN,kN",
              "3 cols ; 0|A|Load||1,2,13 ; 0|B|||-,-,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Load,1.0,2.0 ; 1|B|||,kN,kN ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: paste_tsv follows the GUI rule
            //   9db7c1e0 rpc: '1 cols ; 1|Stress|||1,2,3,mean 2'
            //   9db7c1e0 rpcf: '1 cols ; 1|A|||Stress,1,2,3,mean 2'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Stress,1,2,3,mean 2 ; 0|B|||21,22,23 ; 0|C|||31,32,33'
            { "Stress\n1\n2\n3\nmean 2",
              "2 cols ; 1|A|Stress||1,2,3,mean ; 0|B|||-,-,-,2",
              "2 cols ; 1|Stress|||1,2,3,mean ; 0|2|||-,-,-,2",
              "2 cols ; 1|A|||Stress,1,2,3,mean ; 0|B|||-,-,-,-,2",
              "3 cols ; 1|A|Stress||1,2,3,mean ; 0|B|||-,-,-,2 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Stress,1,2,3,mean ; 0|B|||-,-,-,-,2 ; 0|C|||31,32,33" },
            { "No.\n1\n2",
              "1 cols ; 0|A|No.||1,2",
              "1 cols ; 0|No.|||1,2",
              "1 cols ; 1|A|||No.,1,2",
              "3 cols ; 0|A|No.||1,2,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||No.,1,2 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "h1 h2\n1 2\n#3 4",
              "2 cols ; 1|A|h1||1,#3 ; 0|B|h2||2,4",
              "2 cols ; 1|h1|||1,#3 ; 0|h2|||2,4",
              "2 cols ; 1|A|||h1,1,#3 ; 1|B|||h2,2,4",
              "3 cols ; 0|A|h1||1,-,13 ; 0|B|h2||2,4,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||h1,1,#3 ; 1|B|||h2,2,4 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: paste_tsv follows the GUI rule
            //   9db7c1e0 rpc: '2 cols ; 0|Name|Name|5 pipe\n6|7 ; 0|2|2|pipe|'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||Name,5 pipe\n6,7 ; 1|B|||,pipe,'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Name,5 pipe\n6,7 ; 1|B|||,pipe, ; 0|C|||31,32,33'
            { "Name\n\"5 pipe\n\"6 pipe\n7",
              "1 cols ; 0|A|Name|\"5 pipe \"6 pipe|7",
              "1 cols ; 0|Name|Name|\"5 pipe\n\"6 pipe|7",
              "1 cols ; 1|A|||Name,\"5 pipe\n\"6 pipe,7",
              "3 cols ; 0|A|Name|\"5 pipe \"6 pipe|7,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name,\"5 pipe\n\"6 pipe,7 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "x y\n1 2\n3 4\n5 6\n7",
              "2 cols ; 0|A|x||1,3,5,7 ; 0|B|y||2,4,6",
              "2 cols ; 0|x|||1,3,5,7 ; 0|y|||2,4,6",
              "2 cols ; 1|A|||x,1,3,5,7 ; 1|B|||y,2,4,6,",
              "3 cols ; 0|A|x||1,3,5,7 ; 0|B|y||2,4,6 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1,3,5,7 ; 1|B|||y,2,4,6, ; 0|C|||31,32,33" },
            { "x y\n1 2\n# comment\n3 4",
              "2 cols ; 1|A|x||1,#,3 ; 1|B|y||2,comment,4",
              "2 cols ; 1|x|||1,#,3 ; 1|y|||2,comment,4",
              "2 cols ; 1|A|||x,1,#,3 ; 1|B|||y,2,comment,4",
              "3 cols ; 1|A|x||1,#,3 ; 1|B|y||2,comment,4 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1,#,3 ; 1|B|||y,2,comment,4 ; 0|C|||31,32,33" },
            { "Stress\n# unit MPa\n1\n2",
              "1 cols ; 0|A|Stress|# unit MPa|1,2",
              "1 cols ; 0|Stress|Stress|# unit MPa|1,2",
              "1 cols ; 1|A|||Stress,# unit MPa,1,2",
              "3 cols ; 0|A|Stress|# unit MPa|1,2,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Stress,# unit MPa,1,2 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "Time\tLoad\n0\t1\n1\t2\n2",
              "2 cols ; 0|A|Time||0,1,2 ; 0|B|Load||1,2",
              "2 cols ; 0|Time|||0,1,2 ; 0|Load|||1,2",
              "2 cols ; 1|A|||Time,0,1,2 ; 1|B|||Load,1,2,",
              "3 cols ; 0|A|Time||0,1,2 ; 0|B|Load||1,2 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Time,0,1,2 ; 1|B|||Load,1,2, ; 0|C|||31,32,33" },
            { "Pipe 5\" 10\nPipe 6\" 12",
              "3 cols ; 1|A|||Pipe,Pipe ; 1|B|||5\",6\" ; 0|C|||10,12",
              "3 cols ; 1|Pipe|||Pipe ; 1|5\"|||6\" ; 0|10|||12",
              "3 cols ; 1|A|||Pipe,Pipe ; 1|B|||5\",6\" ; 0|C|||10,12",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||-,-,23 ; 0|C|||10,12,33",
              "3 cols ; 1|A|||Pipe,Pipe,13 ; 1|B|||5\",6\",23 ; 0|C|||10,12,33" },
            // on purpose not as 9db7c1e0: paste_tsv follows the GUI rule
            //   9db7c1e0 rpc: '2 cols ; 1|Size|||5 10\n6 ; 0|Count|||12'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||Size,5 10\n6 ; 1|B|||Count,12'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Size,5 10\n6,13 ; 1|B|||Count,12,23 ; 0|C|||31,32,33'
            { "Size Count\n\"5 10\n\"6 12",
              "4 cols ; 1|A|Size||\"5 ; 0|B|Count||10 ; 1|C|||\"6 ; 0|D|||12",
              "4 cols ; 1|Size|||\"5 ; 0|Count|||10 ; 1|3|||\"6 ; 0|4|||12",
              "4 cols ; 1|A|||Size,\"5 ; 1|B|||Count,10 ; 1|C|||,\"6 ; 0|D|||-,12",
              "4 cols ; 0|A|Size||-,12,13 ; 0|B|Count||10,22,23 ; 0|C|||-,32,33 ; 0|D|||12",
              "4 cols ; 1|A|||Size,\"5,13 ; 1|B|||Count,10,23 ; 1|C|||,\"6,33 ; 0|D|||-,12" },
            { "\"a b\",1\n\"c d\",2",
              "2 cols ; 1|A|||a b,c d ; 0|B|||1,2",
              "2 cols ; 1|a b|||c d ; 0|1|||2",
              "2 cols ; 1|A|||a b,c d ; 0|B|||1,2",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||a b,c d,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33" },
            { "\"a, b\";2\n\"c, d\";3",
              "2 cols ; 1|A|||a, b,c, d ; 0|B|||2,3",
              "2 cols ; 1|a, b|||c, d ; 0|2|||3",
              "2 cols ; 1|A|||a, b,c, d ; 0|B|||2,3",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||2,3,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||a, b,c, d,13 ; 0|B|||2,3,23 ; 0|C|||31,32,33" },
            { "\"\",1\n\"\",2",
              "2 cols ; 0|A||| ; 0|B|||1,2",
              "2 cols ; 1|1||| ; 0|1_2|||2",
              "2 cols ; 1|A|||, ; 0|B|||1,2",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33" },
            { "\"a\"\"b\",1\n\"c\",2",
              "2 cols ; 1|A|||a\"b,c ; 0|B|||1,2",
              "2 cols ; 1|a\"b|||c ; 0|1|||2",
              "2 cols ; 1|A|||a\"b,c ; 0|B|||1,2",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||a\"b,c,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33" },
            { "\"x\ny\"\t1\n\"z\"\t2",
              "2 cols ; 1|A|||x\ny,z ; 0|B|||1,2",
              "2 cols ; 1|xy|||z ; 0|1|||2",
              "2 cols ; 1|A|||x\ny,z ; 0|B|||1,2",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x\ny,z,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33" },
            { "Name\tValue\n\"line1\nline2\"\t1\nB\t2",
              "2 cols ; 1|A|Name||line1\nline2,B ; 0|B|Value||1,2",
              "2 cols ; 1|Name|||line1\nline2,B ; 0|Value|||1,2",
              "2 cols ; 1|A|||Name,line1\nline2,B ; 1|B|||Value,1,2",
              "3 cols ; 0|A|Name||-,-,13 ; 0|B|Value||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name,line1\nline2,B ; 1|B|||Value,1,2 ; 0|C|||31,32,33" },
            { "Time Stress\n0 1\n1 2\n2 3",
              "2 cols ; 0|A|Time||0,1,2 ; 0|B|Stress||1,2,3",
              "2 cols ; 0|Time|||0,1,2 ; 0|Stress|||1,2,3",
              "2 cols ; 1|A|||Time,0,1,2 ; 1|B|||Stress,1,2,3",
              "3 cols ; 0|A|Time||0,1,2 ; 0|B|Stress||1,2,3 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Time,0,1,2 ; 1|B|||Stress,1,2,3 ; 0|C|||31,32,33" },
            { "Time Stress\n0 1\n1 2\n2",
              "2 cols ; 0|A|Time||0,1,2 ; 0|B|Stress||1,2",
              "2 cols ; 0|Time|||0,1,2 ; 0|Stress|||1,2",
              "2 cols ; 1|A|||Time,0,1,2 ; 1|B|||Stress,1,2,",
              "3 cols ; 0|A|Time||0,1,2 ; 0|B|Stress||1,2 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Time,0,1,2 ; 1|B|||Stress,1,2, ; 0|C|||31,32,33" },
            { "Time Stress\ns MPa\n0 1\n1 2",
              "2 cols ; 0|A|Time|s|0,1 ; 0|B|Stress|MPa|1,2",
              "2 cols ; 0|Time|Time|s|0,1 ; 0|Stress|Stress|MPa|1,2",
              "2 cols ; 1|A|||Time,s,0,1 ; 1|B|||Stress,MPa,1,2",
              "3 cols ; 0|A|Time|s|0,1,13 ; 0|B|Stress|MPa|1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Time,s,0,1 ; 1|B|||Stress,MPa,1,2 ; 0|C|||31,32,33" },
            { "Time Stress\ns MPa\n0 1\n1 2\n2",
              "2 cols ; 0|A|Time|s|0,1,2 ; 0|B|Stress|MPa|1,2",
              "2 cols ; 0|Time|Time|s|0,1,2 ; 0|Stress|Stress|MPa|1,2",
              "2 cols ; 1|A|||Time,s,0,1,2 ; 1|B|||Stress,MPa,1,2,",
              "3 cols ; 0|A|Time|s|0,1,2 ; 0|B|Stress|MPa|1,2 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Time,s,0,1,2 ; 1|B|||Stress,MPa,1,2, ; 0|C|||31,32,33" },
            { "Time Stress\ns MPa\nrun1 run2\n0 1\n1 2",
              "2 cols ; 0|A|Time|s|0,1 ; 0|B|Stress|MPa|1,2",
              "2 cols ; 1|Time|||s,run1,0,1 ; 1|Stress|||MPa,run2,1,2",
              "2 cols ; 1|A|||Time,s,run1,0,1 ; 1|B|||Stress,MPa,run2,1,2",
              "3 cols ; 0|A|Time|s|0,1,13 ; 0|B|Stress|MPa|1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Time,s,run1,0,1 ; 1|B|||Stress,MPa,run2,1,2 ; 0|C|||31,32,33" },
            { "Time Stress\ns MPa\nrun1 run2\n0 1\n1 2\n2",
              "2 cols ; 0|A|Time|s|0,1,2 ; 0|B|Stress|MPa|1,2",
              "2 cols ; 1|Time|||s,run1,0,1,2 ; 1|Stress|||MPa,run2,1,2,",
              "2 cols ; 1|A|||Time,s,run1,0,1,2 ; 1|B|||Stress,MPa,run2,1,2,",
              "3 cols ; 0|A|Time|s|0,1,2 ; 0|B|Stress|MPa|1,2 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Time,s,run1,0,1,2 ; 1|B|||Stress,MPa,run2,1,2, ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-01: lines of values only are data, split as 9db7c1e0 paste_tsv did
            //   9db7c1e0 gui: '1 cols ; 0|A|T1 T2|300 310|301'
            //   9db7c1e0 guiv: '3 cols ; 0|A|T1 T2|300 310|301,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33'
            { "T1 T2\n300 310\n301",
              "2 cols ; 0|A|T1||300,301 ; 0|B|T2||310",
              "2 cols ; 0|T1|||300,301 ; 0|T2|||310",
              "2 cols ; 1|A|||T1,300,301 ; 1|B|||T2,310,",
              "3 cols ; 0|A|T1||300,301,13 ; 0|B|T2||310,-,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||T1,300,301 ; 1|B|||T2,310, ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-01: lines of values only are data, split as 9db7c1e0 paste_tsv did
            //   9db7c1e0 gui: '1 cols ; 0|A|Sample 1 Sample 2|1.2 1.5|1.3'
            //   9db7c1e0 guiv: '3 cols ; 0|A|Sample 1 Sample 2|1.2 1.5|1.3,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33'
            { "Sample 1 Sample 2\n1.2 1.5\n1.3",
              "4 cols ; 0|A|Sample||1.2,1.3 ; 0|B|1||1.5 ; 0|C|Sample|| ; 0|D|2||",
              "4 cols ; 0|Sample|||1.2,1.3 ; 0|1|||1.5 ; 0|Sample_2||| ; 0|2|||",
              "4 cols ; 1|A|||Sample,1.2,1.3 ; 0|B|||1,1.5 ; 1|C|||Sample,, ; 0|D|||2",
              "4 cols ; 0|A|Sample||1.2,1.3,13 ; 0|B|1||1.5,-,23 ; 0|C|Sample||-,-,33 ; 0|D|2||",
              "4 cols ; 1|A|||Sample,1.2,1.3 ; 0|B|||1,1.5 ; 1|C|||Sample,, ; 0|D|||2" },
            { "Strain Rate\n% 1/s\n0.1 0.001\n0.2 0.002",
              "2 cols ; 0|A|Strain|%|0.1,0.2 ; 0|B|Rate|1/s|0.001,0.002",
              "2 cols ; 0|Strain|Strain|%|0.1,0.2 ; 0|Rate|Rate|1/s|0.001,0.002",
              "2 cols ; 1|A|||Strain,%,0.1,0.2 ; 1|B|||Rate,1/s,0.001,0.002",
              "3 cols ; 0|A|Strain|%|0.1,0.2,13 ; 0|B|Rate|1/s|0.001,0.002,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Strain,%,0.1,0.2 ; 1|B|||Rate,1/s,0.001,0.002 ; 0|C|||31,32,33" },
            { "Strain Rate\n% 1/s\n0.1 0.001\n0.2",
              "2 cols ; 0|A|Strain|%|0.1,0.2 ; 0|B|Rate|1/s|0.001",
              "2 cols ; 0|Strain|Strain|%|0.1,0.2 ; 0|Rate|Rate|1/s|0.001",
              "2 cols ; 1|A|||Strain,%,0.1,0.2 ; 1|B|||Rate,1/s,0.001,",
              "3 cols ; 0|A|Strain|%|0.1,0.2,13 ; 0|B|Rate|1/s|0.001,-,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Strain,%,0.1,0.2 ; 1|B|||Rate,1/s,0.001, ; 0|C|||31,32,33" },
            { "Rate\n1/s\n0.001\n0.002",
              "1 cols ; 0|A|Rate|1/s|0.001,0.002",
              "1 cols ; 0|Rate|Rate|1/s|0.001,0.002",
              "1 cols ; 1|A|||Rate,1/s,0.001,0.002",
              "3 cols ; 0|A|Rate|1/s|0.001,0.002,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Rate,1/s,0.001,0.002 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "Strain\n%\n0.1\n0.2",
              "1 cols ; 0|A|Strain|%|0.1,0.2",
              "1 cols ; 0|Strain|Strain|%|0.1,0.2",
              "1 cols ; 1|A|||Strain,%,0.1,0.2",
              "3 cols ; 0|A|Strain|%|0.1,0.2,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Strain,%,0.1,0.2 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "x y\n1/s %\n1 2\n3 4",
              "2 cols ; 0|A|x|1/s|1,3 ; 0|B|y|%|2,4",
              "2 cols ; 0|x|x|1/s|1,3 ; 0|y|y|%|2,4",
              "2 cols ; 1|A|||x,1/s,1,3 ; 1|B|||y,%,2,4",
              "3 cols ; 0|A|x|1/s|1,3,13 ; 0|B|y|%|2,4,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1/s,1,3 ; 1|B|||y,%,2,4 ; 0|C|||31,32,33" },
            { "x,\",\",y\n1,2,3",
              "3 cols ; 0|A|x||1 ; 0|B|,||2 ; 0|C|y||3",
              "3 cols ; 0|x|||1 ; 0|,|||2 ; 0|y|||3",
              "3 cols ; 1|A|||x,1 ; 1|B|||,,2 ; 1|C|||y,3",
              "3 cols ; 0|A|x||1,12,13 ; 0|B|,||2,22,23 ; 0|C|y||3,32,33",
              "3 cols ; 1|A|||x,1,13 ; 1|B|||,,2,23 ; 1|C|||y,3,33" },
            { "\",\",1\n\";\",2",
              "2 cols ; 1|A|||,,; ; 0|B|||1,2",
              "2 cols ; 1|,|||; ; 0|1|||2",
              "2 cols ; 1|A|||,,; ; 0|B|||1,2",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||,,;,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33" },
            { "\"a\tb\"\t1\n\"c\"\t2",
              "2 cols ; 1|A|||a\tb,c ; 0|B|||1,2",
              "2 cols ; 1|ab|||c ; 0|1|||2",
              "2 cols ; 1|A|||a\tb,c ; 0|B|||1,2",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||a\tb,c,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: the GUI reads the quoted cell as one cell, as table.paste_tsv does
            //   9db7c1e0 gui: '3 cols ; 1|A|Name||"Sample,"Sample ; 1|B|Value||A",B" ; 0|C|||1,2'
            //   9db7c1e0 guiv: '3 cols ; 0|A|Name||-,-,13 ; 0|B|Value||-,-,23 ; 0|C|||1,2,33'
            { "Name Value\n\"Sample A\" 1\n\"Sample B\" 2",
              "2 cols ; 1|A|Name||Sample A,Sample B ; 0|B|Value||1,2",
              "2 cols ; 1|Name|||Sample A,Sample B ; 0|Value|||1,2",
              "2 cols ; 1|A|||Name,Sample A,Sample B ; 1|B|||Value,1,2",
              "3 cols ; 0|A|Name||-,-,13 ; 0|B|Value||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name,Sample A,Sample B ; 1|B|||Value,1,2 ; 0|C|||31,32,33" },
            { "\"he said \"\"hi\"\"\nok\"\t1\nx\t2",
              "2 cols ; 1|A|||he said \"hi\"\nok,x ; 0|B|||1,2",
              "2 cols ; 1|he said \"hi\"ok|||x ; 0|1|||2",
              "2 cols ; 1|A|||he said \"hi\"\nok,x ; 0|B|||1,2",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||he said \"hi\"\nok,x,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33" },
            { "Time\tStress\ns\tMPa\n0\t1\n1",
              "2 cols ; 0|A|Time|s|0,1 ; 0|B|Stress|MPa|1",
              "2 cols ; 0|Time|Time|s|0,1 ; 0|Stress|Stress|MPa|1",
              "2 cols ; 1|A|||Time,s,0,1 ; 1|B|||Stress,MPa,1,",
              "3 cols ; 0|A|Time|s|0,1,13 ; 0|B|Stress|MPa|1,-,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Time,s,0,1 ; 1|B|||Stress,MPa,1, ; 0|C|||31,32,33" },
            { "Rate Count\n1/s -\n0.1 2\n0.2 3",
              "2 cols ; 0|A|Rate|1/s|0.1,0.2 ; 0|B|Count|-|2,3",
              "2 cols ; 0|Rate|Rate|1/s|0.1,0.2 ; 0|Count|Count|-|2,3",
              "2 cols ; 1|A|||Rate,1/s,0.1,0.2 ; 1|B|||Count,-,2,3",
              "3 cols ; 0|A|Rate|1/s|0.1,0.2,13 ; 0|B|Count|-|2,3,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Rate,1/s,0.1,0.2 ; 1|B|||Count,-,2,3 ; 0|C|||31,32,33" },
            { "Load\n1\n2\n3",
              "1 cols ; 0|A|Load||1,2,3",
              "1 cols ; 0|Load|||1,2,3",
              "1 cols ; 1|A|||Load,1,2,3",
              "3 cols ; 0|A|Load||1,2,3 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Load,1,2,3 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "Al 7075\nMPa\n1.2",
              "1 cols ; 0|A|Al 7075|MPa|1.2",
              "1 cols ; 0|Al 7075|Al 7075|MPa|1.2",
              "1 cols ; 1|A|||Al 7075,MPa,1.2",
              "3 cols ; 0|A|Al 7075|MPa|1.2,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Al 7075,MPa,1.2 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "\"Sample, A\",1.2\n\"Sample, B\",1.3",
              "2 cols ; 1|A|||Sample, A,Sample, B ; 0|B|||1.2,1.3",
              "2 cols ; 1|Sample, A|||Sample, B ; 0|1.2|||1.3",
              "2 cols ; 1|A|||Sample, A,Sample, B ; 0|B|||1.2,1.3",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||1.2,1.3,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Sample, A,Sample, B,13 ; 0|B|||1.2,1.3,23 ; 0|C|||31,32,33" },
            { "\"a\"\n\"b\"\n\"c\"",
              "1 cols ; 1|A|||a,b,c",
              "1 cols ; 1|a|||b,c",
              "1 cols ; 1|A|||a,b,c",
              "3 cols ; 1|A|||a,b,c ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||a,b,c ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "Time Stress Strain\ns MPa %\n0 1 2\n1 2",
              "3 cols ; 0|A|Time|s|0,1 ; 0|B|Stress|MPa|1,2 ; 0|C|Strain|%|2",
              "3 cols ; 0|Time|Time|s|0,1 ; 0|Stress|Stress|MPa|1,2 ; 0|Strain|Strain|%|2",
              "3 cols ; 1|A|||Time,s,0,1 ; 1|B|||Stress,MPa,1,2 ; 1|C|||Strain,%,2,",
              "3 cols ; 0|A|Time|s|0,1,13 ; 0|B|Stress|MPa|1,2,23 ; 0|C|Strain|%|2,-,33",
              "3 cols ; 1|A|||Time,s,0,1 ; 1|B|||Stress,MPa,1,2 ; 1|C|||Strain,%,2," },
            { "\"\",\"x\",\"y\"\n\"1\",\" a\",1.5\n\"2\",\"b \",2.5",
              "3 cols ; 0|A|||1,2 ; 1|B|x||a,b ; 0|C|y||1.5,2.5",
              "3 cols ; 0|1|||1,2 ; 1|x||| a,b  ; 0|y|||1.5,2.5",
              "3 cols ; 0|A|||-,1,2 ; 1|B|||x, a,b  ; 1|C|||y,1.5,2.5",
              "3 cols ; 0|A|||1,2,13 ; 0|B|x||-,-,23 ; 0|C|y||1.5,2.5,33",
              "3 cols ; 0|A|||-,1,2 ; 1|B|||x, a,b  ; 1|C|||y,1.5,2.5" },
            { "\"name\",\"val\"\n\" \",1\n\"  \",2",
              "2 cols ; 0|A|name|| ; 0|B|val||1,2",
              "2 cols ; 1|name||| ,   ; 0|val|||1,2",
              "2 cols ; 1|A|||name, ,   ; 1|B|||val,1,2",
              "3 cols ; 0|A|name||-,-,13 ; 0|B|val||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||name, ,   ; 1|B|||val,1,2 ; 0|C|||31,32,33" },
            { "\"name\",\"val\"\n\"\",1\n\"b\",\"\"",
              "2 cols ; 1|A|name||,b ; 0|B|val||1",
              "2 cols ; 1|name|||,b ; 0|val|||1",
              "2 cols ; 1|A|||name,,b ; 1|B|||val,1,",
              "3 cols ; 0|A|name||-,-,13 ; 0|B|val||1,-,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||name,,b ; 1|B|||val,1, ; 0|C|||31,32,33" },
            { "\"a \"\"q\"\" b\",1\n\" \"\"x\"\"\",2\n\" \"\"y\"\" \",3",
              "2 cols ; 1|A|||a \"q\" b,\"x\",\"y\" ; 0|B|||1,2,3",
              "2 cols ; 1|a \"q\" b||| \"x\", \"y\"  ; 0|1|||2,3",
              "2 cols ; 1|A|||a \"q\" b, \"x\", \"y\"  ; 0|B|||1,2,3",
              "3 cols ; 1|A|||a \"q\" b,\"x\",\"y\" ; 0|B|||1,2,3 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||a \"q\" b, \"x\", \"y\"  ; 0|B|||1,2,3 ; 0|C|||31,32,33" },
            { "\"Name\";\"Wert\"\n\" a\";1,5\n\"b \";2,5\n\" \";3,5",
              "2 cols ; 1|A|Name;\"Wert\"||a;1,b ;2,;3 ; 0|B|||5,5,5",
              "2 cols ; 1|Name||| a,b ,  ; 0|Wert|||1.5,2.5,3.5",
              "2 cols ; 1|A|||Name, a,b ,  ; 1|B|||Wert,1,5,2,5,3,5",
              "3 cols ; 1|A|Name;\"Wert\"||a;1,b ;2,;3 ; 0|B|||5,5,5 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name, a,b ,  ; 1|B|||Wert,1,5,2,5,3,5 ; 0|C|||31,32,33" },
            { "\"Name\"\t\"Val\"\n\" a\"\t1\n\"b \"\t2\n\" \"\t3",
              "2 cols ; 1|A|Name||a,b, ; 0|B|Val||1,2,3",
              "2 cols ; 1|Name||| a,b ,  ; 0|Val|||1,2,3",
              "2 cols ; 1|A|||Name, a,b ,  ; 1|B|||Val,1,2,3",
              "3 cols ; 1|A|Name||a,b, ; 0|B|Val||1,2,3 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name, a,b ,  ; 1|B|||Val,1,2,3 ; 0|C|||31,32,33" },
            { "A\tB\n\"line1\nline2\"\t1\n\" lead\nline2\"\t2\n\"\nx\"\t3",
              "2 cols ; 1|A|A||line1\nline2,lead\nline2,x ; 0|B|B||1,2,3",
              "2 cols ; 1|A|||line1\nline2, lead\nline2,\nx ; 0|B|||1,2,3",
              "2 cols ; 1|A|||A,line1\nline2, lead\nline2,\nx ; 1|B|||B,1,2,3",
              "3 cols ; 1|A|A||line1\nline2,lead\nline2,x ; 0|B|B||1,2,3 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||A,line1\nline2, lead\nline2,\nx ; 1|B|||B,1,2,3 ; 0|C|||31,32,33" },
            { "A\tB\n1\t\" x\ny\"\n2\t3",
              "2 cols ; 0|A|A||1,2 ; 1|B|B||x\ny,3",
              "2 cols ; 0|A|||1,2 ; 1|B||| x\ny,3",
              "2 cols ; 1|A|||A,1,2 ; 1|B|||B, x\ny,3",
              "3 cols ; 0|A|A||1,2,13 ; 0|B|B||-,3,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||A,1,2 ; 1|B|||B, x\ny,3 ; 0|C|||31,32,33" },
            { "a,b\n\" x\ny\",1\n2,3",
              "2 cols ; 1|A|a||x\ny,2 ; 0|B|b||1,3",
              "2 cols ; 1|a||| x\ny,2 ; 0|b|||1,3",
              "2 cols ; 1|A|||a, x\ny,2 ; 1|B|||b,1,3",
              "3 cols ; 0|A|a||-,2,13 ; 0|B|b||1,3,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||a, x\ny,2 ; 1|B|||b,1,3 ; 0|C|||31,32,33" },
            { "a;b\n\"\nx\";1\n2;3",
              "2 cols ; 1|A|a||x,2 ; 0|B|b||1,3",
              "2 cols ; 1|a|||\nx,2 ; 0|b|||1,3",
              "2 cols ; 1|A|||a,\nx,2 ; 1|B|||b,1,3",
              "3 cols ; 0|A|a||-,2,13 ; 0|B|b||1,3,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||a,\nx,2 ; 1|B|||b,1,3 ; 0|C|||31,32,33" },
            { "A,B\n1,\" x\ny\"\n2,3",
              "2 cols ; 0|A|A||1,2 ; 1|B|B||x\ny,3",
              "2 cols ; 0|A|||1,2 ; 1|B||| x\ny,3",
              "2 cols ; 1|A|||A,1,2 ; 1|B|||B, x\ny,3",
              "3 cols ; 0|A|A||1,2,13 ; 0|B|B||-,3,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||A,1,2 ; 1|B|||B, x\ny,3 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: paste_tsv follows the GUI rule
            //   9db7c1e0 rpc: '2 cols ; 1|x||| a b , c d  ; 0|y|||1,2'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||x, a b , c d  ; 1|B|||y,1,2'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||x, a b , c d  ; 1|B|||y,1,2 ; 0|C|||31,32,33'
            { "\"x\" \"y\"\n\" a b \" 1\n\" c d \" 2",
              "5 cols ; 1|A|x||\",\" ; 1|B|y||a,c ; 1|C|||b,d ; 1|D|||\",\" ; 0|E|||1,2",
              "5 cols ; 1|x|||\",\" ; 1|y|||a,c ; 1|3|||b,d ; 1|4|||\",\" ; 0|5|||1,2",
              "5 cols ; 1|A|||x,\",\" ; 1|B|||y,a,c ; 1|C|||,b,d ; 1|D|||,\",\" ; 0|E|||-,1,2",
              "5 cols ; 0|A|x||-,-,13 ; 0|B|y||-,-,23 ; 0|C|||-,-,33 ; 1|D|||\",\" ; 0|E|||1,2",
              "5 cols ; 1|A|||x,\",\" ; 1|B|||y,a,c ; 1|C|||,b,d ; 1|D|||,\",\" ; 0|E|||-,1,2" },
            { "\" a\tb\"\t1\n\"c\"\t2",
              "2 cols ; 1|A|||a\tb,c ; 0|B|||1,2",
              "2 cols ; 1|ab|||c ; 0|1|||2",
              "2 cols ; 1|A||| a\tb,c ; 0|B|||1,2",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A||| a\tb,c,13 ; 0|B|||1,2,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: the GUI reads the quoted cell as one cell, as table.paste_tsv does
            //   9db7c1e0 gui: '3 cols ; 1|A|||x,",",1 ; 1|B|||,a,b, ; 1|C|||,",",'
            //   9db7c1e0 guiv: '3 cols ; 1|A|||x,",",1 ; 1|B|||,a,b, ; 1|C|||,",",'
            { "x\n\" a \"\n\" b \"\n1",
              "1 cols ; 1|A|||x,a,b,1",
              "1 cols ; 1|x||| a , b ,1",
              "1 cols ; 1|A|||x, a , b ,1",
              "3 cols ; 1|A|||x,a,b,1 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x, a , b ,1 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: paste_tsv follows the GUI rule
            //   9db7c1e0 rpc: '2 cols ; 1|x||| ,a ; 0|y|||1'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||x, ,a ; 1|B|||y,1, '
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||x, ,a ; 1|B|||y,1,  ; 0|C|||31,32,33'
            { "\"x\" \"y\"\n\" \" 1\n\"a\" \" \"",
              "3 cols ; 1|A|x||\",a ; 1|B|y||\",\" ; 1|C|||1,\"",
              "3 cols ; 1|x|||\",a ; 1|y|||\",\" ; 1|3|||1,\"",
              "3 cols ; 1|A|||x,\",a ; 1|B|||y,\",\" ; 1|C|||,1,\"",
              "3 cols ; 0|A|x||-,-,13 ; 0|B|y||-,-,23 ; 0|C|||1,-,33",
              "3 cols ; 1|A|||x,\",a ; 1|B|||y,\",\" ; 1|C|||,1,\"" },
            { "\"x\",\"y\"\n1,\" a \"\n2,\" \"",
              "2 cols ; 0|A|x||1,2 ; 1|B|y||a,",
              "2 cols ; 0|x|||1,2 ; 1|y||| a , ",
              "2 cols ; 1|A|||x,1,2 ; 1|B|||y, a , ",
              "3 cols ; 0|A|x||1,2,13 ; 0|B|y||-,-,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1,2 ; 1|B|||y, a ,  ; 0|C|||31,32,33" },
            { "\"id\",\"note\",\"v\"\n1,\"see\n next\",2\n3,\" multi\nline\",4",
              "3 cols ; 0|A|id||1,3 ; 1|B|note||see\n next,multi\nline ; 0|C|v||2,4",
              "3 cols ; 0|id|||1,3 ; 1|note|||see\n next, multi\nline ; 0|v|||2,4",
              "3 cols ; 1|A|||id,1,3 ; 1|B|||note,see\n next, multi\nline ; 1|C|||v,2,4",
              "3 cols ; 0|A|id||1,3,13 ; 0|B|note||-,-,23 ; 0|C|v||2,4,33",
              "3 cols ; 1|A|||id,1,3 ; 1|B|||note,see\n next, multi\nline ; 1|C|||v,2,4" },
            { "\"x\";\"y\"\n1;\" a \"\"b\"\" \"\n2;\"\"",
              "2 cols ; 0|A|x||1,2 ; 1|B|y||a \"b\",",
              "2 cols ; 0|x|||1,2 ; 1|y||| a \"b\" ,",
              "2 cols ; 1|A|||x,1,2 ; 1|B|||y, a \"b\" ,",
              "3 cols ; 0|A|x||1,2,13 ; 0|B|y||-,-,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1,2 ; 1|B|||y, a \"b\" , ; 0|C|||31,32,33" },
            { "x\ty\n\" 1\"\t2\n\"3 \"\t4",
              "2 cols ; 0|A|x||1,3 ; 0|B|y||2,4",
              "2 cols ; 0|x|||1,3 ; 0|y|||2,4",
              "2 cols ; 1|A|||x, 1,3  ; 1|B|||y,2,4",
              "3 cols ; 0|A|x||1,3,13 ; 0|B|y||2,4,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x, 1,3  ; 1|B|||y,2,4 ; 0|C|||31,32,33" },
            { "\"x\",\"y\"\n\" 1\",2\n\"3 \",4",
              "2 cols ; 0|A|x||1,3 ; 0|B|y||2,4",
              "2 cols ; 0|x|||1,3 ; 0|y|||2,4",
              "2 cols ; 1|A|||x, 1,3  ; 1|B|||y,2,4",
              "3 cols ; 0|A|x||1,3,13 ; 0|B|y||2,4,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x, 1,3  ; 1|B|||y,2,4 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 joined the lines
            //   9db7c1e0 gui: '2 cols ; 0|A|||1 ; 0|B|||2'
            //   9db7c1e0 rpc: '2 cols ; 0|1||| ; 0|2|||'
            //   9db7c1e0 rpcf: '2 cols ; 0|A|||1 ; 0|B|||2'
            //   9db7c1e0 guiv: '3 cols ; 0|A|||1,12,13 ; 0|B|||2,22,23 ; 0|C|||31,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 0|A|||1,12,13 ; 0|B|||2,22,23 ; 0|C|||31,32,33'
            { "1\t\"\n2\t\"",
              "2 cols ; 0|A|||1,2 ; 1|B|||\",\"",
              "2 cols ; 0|1|||2 ; 1|\"|||\"",
              "2 cols ; 0|A|||1,2 ; 1|B|||\",\"",
              "3 cols ; 0|A|||1,2,13 ; 0|B|||-,-,23 ; 0|C|||31,32,33",
              "3 cols ; 0|A|||1,2,13 ; 1|B|||\",\",23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 joined the lines
            //   9db7c1e0 rpc: '3 cols ; 1|Name|||A, 2 , 3  ; 0|Value|||1 ; 1|Unit|||mm,,'
            //   9db7c1e0 rpcf: '3 cols ; 1|A|||Name,A, 2 , 3  ; 1|B|||Value,1,, ; 1|C|||Unit,mm,,'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Name,A, 2 , 3  ; 1|B|||Value,1,, ; 1|C|||Unit,mm,,'
            { "Name Value Unit\nA 1 mm\n\" 2 \"\n\" 3 \"",
              "3 cols ; 1|A|Name||A,\",\" ; 0|B|Value||1,2,3 ; 1|C|Unit||mm,\",\"",
              "3 cols ; 1|Name|||A,\",\" ; 0|Value|||1,2,3 ; 1|Unit|||mm,\",\"",
              "3 cols ; 1|A|||Name,A,\",\" ; 1|B|||Value,1,2,3 ; 1|C|||Unit,mm,\",\"",
              "3 cols ; 1|A|Name||A,\",\" ; 0|B|Value||1,2,3 ; 1|C|Unit||mm,\",\"",
              "3 cols ; 1|A|||Name,A,\",\" ; 1|B|||Value,1,2,3 ; 1|C|||Unit,mm,\",\"" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 joined the lines
            //   9db7c1e0 gui: '4 cols ; 1|A|Name||A," ; 0|B|Value||1,2 ; 1|C|||,B ; 0|D|||-,3'
            //   9db7c1e0 rpc: '2 cols ; 1|Name|||A, 2\nB" ; 0|Value|||1,3'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||Name,A, 2\nB" ; 1|B|||Value,1,3'
            //   9db7c1e0 guiv: '4 cols ; 0|A|Name||-,-,13 ; 0|B|Value||1,2,23 ; 0|C|||-,-,33 ; 0|D|||-,3'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Name,A, 2\nB" ; 1|B|||Value,1,3 ; 0|C|||31,32,33'
            { "Name Value\nA 1\n\" 2\n\"B\" 3",
              "2 cols ; 1|A|Name||A,\",B ; 0|B|Value||1,2,3",
              "2 cols ; 1|Name|||A,\",B ; 0|Value|||1,2,3",
              "2 cols ; 1|A|||Name,A,\",B ; 1|B|||Value,1,2,3",
              "3 cols ; 1|A|Name||A,\",B ; 0|B|Value||1,2,3 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name,A,\",B ; 1|B|||Value,1,2,3 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 joined the lines
            //   9db7c1e0 gui: '2 cols ; 1|A|Name||A,2 ; 0|B|Val||1,3'
            //   9db7c1e0 rpc: '2 cols ; 1|Name|||A, \t2\n ; 0|Val|||1,3'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||Name,A, \t2\n ; 1|B|||Val,1,3'
            //   9db7c1e0 guiv: '3 cols ; 0|A|Name||-,2,13 ; 0|B|Val||1,3,23 ; 0|C|||31,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Name,A, \t2\n ; 1|B|||Val,1,3 ; 0|C|||31,32,33'
            { "Name\tVal\nA\t1\n\" \t2\n\" \t3",
              "2 cols ; 1|A|Name||A,\",\" ; 0|B|Val||1,2,3",
              "2 cols ; 1|Name|||A,\" ,\"  ; 0|Val|||1,2,3",
              "2 cols ; 1|A|||Name,A,\" ,\"  ; 1|B|||Val,1,2,3",
              "3 cols ; 1|A|Name||A,\",\" ; 0|B|Val||1,2,3 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name,A,\" ,\"  ; 1|B|||Val,1,2,3 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 joined the lines
            //   9db7c1e0 gui: '2 cols ; 0|A|A||0.2 ; 0|B|1||3'
            //   9db7c1e0 rpc: '2 cols ; 1|A||| ,2\n ; 0|1|||3'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||A, ,2\n ; 0|B|||1,3'
            //   9db7c1e0 guiv: '3 cols ; 0|A|A||0.2,12,13 ; 0|B|1||3,22,23 ; 0|C|||31,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||A, ,2\n,13 ; 0|B|||1,3,23 ; 0|C|||31,32,33'
            { "A,1\n\" ,2\n\" ,3",
              "2 cols ; 1|A|||A,\",\" ; 0|B|||1,2,3",
              "2 cols ; 1|A|||\" ,\"  ; 0|1|||2,3",
              "2 cols ; 1|A|||A,\" ,\"  ; 0|B|||1,2,3",
              "3 cols ; 1|A|||A,\",\" ; 0|B|||1,2,3 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||A,\" ,\"  ; 0|B|||1,2,3 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 joined the lines
            //   9db7c1e0 gui: '4 cols ; 1|A|Name||A," ; 0|B|Value||1,2 ; 1|C|||,B ; 1|D|||,3"'
            //   9db7c1e0 rpc: '2 cols ; 1|Name|||A, 2\nB 3 ; 0|Value|||1'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||Name,A, 2\nB 3 ; 1|B|||Value,1,'
            //   9db7c1e0 guiv: '4 cols ; 0|A|Name||-,-,13 ; 0|B|Value||1,2,23 ; 0|C|||-,-,33 ; 1|D|||,3"'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Name,A, 2\nB 3 ; 1|B|||Value,1, ; 0|C|||31,32,33'
            { "Name Value\nA 1\n\" 2\nB 3\"",
              "2 cols ; 1|A|Name||A,\",B ; 1|B|Value||1,2,3\"",
              "2 cols ; 1|Name|||A,\",B ; 1|Value|||1,2,3\"",
              "2 cols ; 1|A|||Name,A,\",B ; 1|B|||Value,1,2,3\"",
              "3 cols ; 1|A|Name||A,\",B ; 1|B|Value||1,2,3\" ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name,A,\",B ; 1|B|||Value,1,2,3\" ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 joined the lines
            //   9db7c1e0 rpc: '2 cols ; 1|Item|||A,B ; 1|Size|||5,\nC\t6'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||Item,A,B ; 1|B|||Size,5,\nC\t6'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Item,A,B ; 1|B|||Size,5,\nC\t6 ; 0|C|||31,32,33'
            { "Item\tSize\nA\t5\nB\t\"\nC\t6",
              "2 cols ; 1|A|Item||A,B,C ; 1|B|Size||5,\",6",
              "2 cols ; 1|Item|||A,B,C ; 1|Size|||5,\",6",
              "2 cols ; 1|A|||Item,A,B,C ; 1|B|||Size,5,\",6",
              "3 cols ; 1|A|Item||A,B,C ; 1|B|Size||5,\",6 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Item,A,B,C ; 1|B|||Size,5,\",6 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: paste_tsv follows the GUI rule
            //   9db7c1e0 gui: '4 cols ; 1|A|||" ; 0|B|||2 ; 0|C|||3 ; 1|D|||4"'
            //   9db7c1e0 rpc: '1 cols ; 0|23 4|||'
            //   9db7c1e0 rpcf: '1 cols ; 1|A||| 2\n3 4'
            //   9db7c1e0 guiv: '4 cols ; 0|A|||-,12,13 ; 0|B|||2,22,23 ; 0|C|||3,32,33 ; 1|D|||4"'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A||| 2\n3 4,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33'
            { "\" 2\n3 4\"",
              "2 cols ; 1|A|||\",3 ; 1|B|||2,4\"",
              "2 cols ; 0|\"|||3 ; 1|2|||4\"",
              "2 cols ; 1|A|||\",3 ; 1|B|||2,4\"",
              "3 cols ; 0|A|||-,3,13 ; 0|B|||2,-,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||\",3,13 ; 1|B|||2,4\",23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: paste_tsv follows the GUI rule
            //   9db7c1e0 gui: '4 cols ; 0|A|"||5 ; 0|B|2||6 ; 0|C|3|| ; 0|D|4"||'
            //   9db7c1e0 rpc: '2 cols ; 0|23 4|||5 ; 0|2|||6'
            //   9db7c1e0 rpcf: '2 cols ; 1|A||| 2\n3 4,5 ; 0|B|||-,6'
            //   9db7c1e0 guiv: '4 cols ; 0|A|"||5,12,13 ; 0|B|2||6,22,23 ; 0|C|3||-,32,33 ; 0|D|4"||'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A||| 2\n3 4,5,13 ; 0|B|||-,6,23 ; 0|C|||31,32,33'
            { "\" 2\n3 4\"\n5 6",
              "2 cols ; 0|A|\"||3,5 ; 1|B|2||4\",6",
              "2 cols ; 0|\"|||3,5 ; 1|2|||4\",6",
              "2 cols ; 1|A|||\",3,5 ; 1|B|||2,4\",6",
              "3 cols ; 0|A|\"||3,5,13 ; 0|B|2||-,6,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||\",3,5 ; 1|B|||2,4\",6 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 joined the lines
            //   9db7c1e0 gui: '4 cols ; 1|A|Size||5"," ; 0|B|Count||2,3 ; 1|C|||,6" ; 0|D|||-,4'
            //   9db7c1e0 rpc: '2 cols ; 1|Size|||5", 3\n6 ; 0|Count|||2,4'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||Size,5", 3\n6 ; 1|B|||Count,2,4'
            //   9db7c1e0 guiv: '4 cols ; 0|A|Size||-,-,13 ; 0|B|Count||2,3,23 ; 0|C|||-,-,33 ; 0|D|||-,4'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Size,5", 3\n6 ; 1|B|||Count,2,4 ; 0|C|||31,32,33'
            { "Size Count\n5\" 2\n\" 3\n6\" 4",
              "2 cols ; 1|A|Size||5\",\",6\" ; 0|B|Count||2,3,4",
              "2 cols ; 1|Size|||5\",\",6\" ; 0|Count|||2,3,4",
              "2 cols ; 1|A|||Size,5\",\",6\" ; 1|B|||Count,2,3,4",
              "3 cols ; 1|A|Size||5\",\",6\" ; 0|B|Count||2,3,4 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Size,5\",\",6\" ; 1|B|||Count,2,3,4 ; 0|C|||31,32,33" },
            { "Pipe\t\" a\nb\"\t2",
              "3 cols ; 1|A|||Pipe ; 1|B|||a\nb ; 0|C|||2",
              "3 cols ; 0|Pipe||| ; 0|ab||| ; 0|2|||",
              "3 cols ; 1|A|||Pipe ; 1|B||| a\nb ; 0|C|||2",
              "3 cols ; 0|A|||-,12,13 ; 0|B|||-,22,23 ; 0|C|||2,32,33",
              "3 cols ; 1|A|||Pipe,12,13 ; 1|B||| a\nb,22,23 ; 0|C|||2,32,33" },
            { "A\t\"\n5\"",
              "2 cols ; 1|A|||A ; 0|B|||5",
              "2 cols ; 0|A||| ; 0|5|||",
              "2 cols ; 1|A|||A ; 0|B|||5",
              "3 cols ; 0|A|||-,12,13 ; 0|B|||5,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||A,12,13 ; 0|B|||5,22,23 ; 0|C|||31,32,33" },
            { "Name\tNote\nA\t\" big\nB\tsmall\"",
              "2 cols ; 1|A|||Name,A ; 1|B|||Note,big\nB\tsmall",
              "2 cols ; 1|Name|||A ; 1|Note||| big\nB\tsmall",
              "2 cols ; 1|A|||Name,A ; 1|B|||Note, big\nB\tsmall",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||-,-,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name,A,13 ; 1|B|||Note, big\nB\tsmall,23 ; 0|C|||31,32,33" },
            { "x\ty\n\"\n1\t2\"\t3",
              "2 cols ; 1|A|x||1\t2 ; 0|B|y||3",
              "2 cols ; 1|x|||\n1\t2 ; 0|y|||3",
              "2 cols ; 1|A|||x,\n1\t2 ; 1|B|||y,3",
              "3 cols ; 0|A|x||-,12,13 ; 0|B|y||3,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,\n1\t2,13 ; 1|B|||y,3,23 ; 0|C|||31,32,33" },
            { "Item\tSize\nA\t5\"\nB\t\"\n6\"",
              "2 cols ; 1|A|Item|A|B ; 0|B|Size|5\"|6",
              "2 cols ; 1|Item|Item|A|B ; 0|Size|Size|5\"|6",
              "2 cols ; 1|A|||Item,A,B ; 1|B|||Size,5\",\n6",
              "3 cols ; 0|A|Item|A|-,12,13 ; 0|B|Size|5\"|6,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Item,A,B ; 1|B|||Size,5\",\n6 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: words without a number stay one cell per line
            //   9db7c1e0 gui: '2 cols ; 1|A|||Item,A,B,C ; 1|B|||Size,5",",6"'
            //   9db7c1e0 rpc: '2 cols ; 1|Item|||A,B ; 1|Size|||5",\nC 6'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||Item,A,B ; 1|B|||Size,5",\nC 6'
            //   9db7c1e0 guiv: '3 cols ; 1|A|||Item,A,B,C ; 1|B|||Size,5",",6" ; 0|C|||31,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Item,A,B ; 1|B|||Size,5",\nC 6 ; 0|C|||31,32,33'
            { "Item Size\nA 5\"\nB \"\nC 6\"",
              "1 cols ; 1|A|||Item Size,A 5\",B \",C 6\"",
              "1 cols ; 1|Item Size|||A 5\",B \",C 6\"",
              "1 cols ; 1|A|||Item Size,A 5\",B \",C 6\"",
              "3 cols ; 1|A|||Item Size,A 5\",B \",C 6\" ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Item Size,A 5\",B \",C 6\" ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "x,y\n\" 1,2\n3,4\"",
              "2 cols ; 1|A|||x,1,2\n3,4 ; 1|B|||y,",
              "2 cols ; 1|x||| 1,2\n3,4 ; 0|y|||",
              "2 cols ; 1|A|||x, 1,2\n3,4 ; 1|B|||y,",
              "3 cols ; 0|A|||-,-,13 ; 0|B|||-,-,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x, 1,2\n3,4,13 ; 1|B|||y,,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: paste_tsv follows the GUI rule
            //   9db7c1e0 gui: '5 cols ; 1|A|x||",5 ; 0|B|y||1,6 ; 0|C|||2 ; 0|D|||3 ; 1|E|||4",'
            //   9db7c1e0 rpc: '2 cols ; 0|x|x|1 2\n3 4|5 ; 0|y|||6'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||x, 1 2\n3 4,5 ; 1|B|||y,,6'
            //   9db7c1e0 guiv: '5 cols ; 0|A|x||-,5,13 ; 0|B|y||1,6,23 ; 0|C|||2,-,33 ; 0|D|||3 ; 1|E|||4",'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||x, 1 2\n3 4,5 ; 1|B|||y,,6 ; 0|C|||31,32,33'
            { "x y\n\" 1 2\n3 4\"\n5 6",
              "3 cols ; 1|A|x||\",3,5 ; 1|B|y||1,4\",6 ; 0|C|||2",
              "3 cols ; 1|x|||\",3,5 ; 1|y|||1,4\",6 ; 0|3|||2",
              "3 cols ; 1|A|||x,\",3,5 ; 1|B|||y,1,4\",6 ; 0|C|||-,2",
              "3 cols ; 1|A|x||\",3,5 ; 1|B|y||1,4\",6 ; 0|C|||2",
              "3 cols ; 1|A|||x,\",3,5 ; 1|B|||y,1,4\",6 ; 0|C|||-,2" },
            // on purpose not as 9db7c1e0: the GUI reads the quoted cell as one cell, as table.paste_tsv does
            //   9db7c1e0 gui: '3 cols ; 1|A|||x,",b ; 1|B|||,a, ; 1|C|||,",'
            //   9db7c1e0 guiv: '3 cols ; 1|A|||x,",b ; 1|B|||,a, ; 1|C|||,",'
            { "\"x\"\n\" a \"\n\"b\"",
              "1 cols ; 1|A|||x,a,b",
              "1 cols ; 1|x||| a ,b",
              "1 cols ; 1|A|||x, a ,b",
              "3 cols ; 1|A|||x,a,b ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x, a ,b ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: the GUI reads the quoted cell as one cell, as table.paste_tsv does
            //   9db7c1e0 gui: '2 cols ; 1|A|||x,",b ; 1|B|||,",'
            //   9db7c1e0 guiv: '3 cols ; 1|A|||x,",b ; 1|B|||,", ; 0|C|||31,32,33'
            { "\"x\"\n\" \"\n\"b\"",
              "1 cols ; 1|A|||x,,b",
              "1 cols ; 1|x||| ,b",
              "1 cols ; 1|A|||x, ,b",
              "3 cols ; 1|A|||x,,b ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x, ,b ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: the GUI reads the quoted cell as one cell, as table.paste_tsv does
            //   9db7c1e0 gui: '2 cols ; 1|A|||x,"a," ; 1|B|||,",b"'
            //   9db7c1e0 guiv: '3 cols ; 1|A|||x,"a," ; 1|B|||,",b" ; 0|C|||31,32,33'
            { "\"x\"\n\"a \"\n\" b\"",
              "1 cols ; 1|A|||x,a,b",
              "1 cols ; 1|x|||a , b",
              "1 cols ; 1|A|||x,a , b",
              "3 cols ; 1|A|||x,a,b ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,a , b ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "\"id\",\"comment\"\n1,\" first line\nsecond line\"\n2,\"ok\"",
              "2 cols ; 0|A|id||1,2 ; 1|B|comment||first line\nsecond line,ok",
              "2 cols ; 0|id|||1,2 ; 1|comment||| first line\nsecond line,ok",
              "2 cols ; 1|A|||id,1,2 ; 1|B|||comment, first line\nsecond line,ok",
              "3 cols ; 0|A|id||1,2,13 ; 0|B|comment||-,-,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||id,1,2 ; 1|B|||comment, first line\nsecond line,ok ; 0|C|||31,32,33" },
            { "\"id\";\"comment\";\"v\"\n1;\" a\nb\";2\n3;\"c\";4",
              "3 cols ; 0|A|id||1,3 ; 1|B|comment||a\nb,c ; 0|C|v||2,4",
              "3 cols ; 0|id|||1,3 ; 1|comment||| a\nb,c ; 0|v|||2,4",
              "3 cols ; 1|A|||id,1,3 ; 1|B|||comment, a\nb,c ; 1|C|||v,2,4",
              "3 cols ; 0|A|id||1,3,13 ; 0|B|comment||-,-,23 ; 0|C|v||2,4,33",
              "3 cols ; 1|A|||id,1,3 ; 1|B|||comment, a\nb,c ; 1|C|||v,2,4" },
            { "\"id\",\"comment\",\"v\"\n1,\"\nstarts with newline\",2\n3,\"c\",4",
              "3 cols ; 0|A|id||1,3 ; 1|B|comment||starts with newline,c ; 0|C|v||2,4",
              "3 cols ; 0|id|||1,3 ; 1|comment|||\nstarts with newline,c ; 0|v|||2,4",
              "3 cols ; 1|A|||id,1,3 ; 1|B|||comment,\nstarts with newline,c ; 1|C|||v,2,4",
              "3 cols ; 0|A|id||1,3,13 ; 0|B|comment||-,-,23 ; 0|C|v||2,4,33",
              "3 cols ; 1|A|||id,1,3 ; 1|B|||comment,\nstarts with newline,c ; 1|C|||v,2,4" },
            { "id\tcomment\tv\n1\t\" a\tb\"\t2\n3\tc\t4",
              "3 cols ; 0|A|id||1,3 ; 1|B|comment||a\tb,c ; 0|C|v||2,4",
              "3 cols ; 0|id|||1,3 ; 1|comment||| a\tb,c ; 0|v|||2,4",
              "3 cols ; 1|A|||id,1,3 ; 1|B|||comment, a\tb,c ; 1|C|||v,2,4",
              "3 cols ; 0|A|id||1,3,13 ; 0|B|comment||-,-,23 ; 0|C|v||2,4,33",
              "3 cols ; 1|A|||id,1,3 ; 1|B|||comment, a\tb,c ; 1|C|||v,2,4" },
            { "id\tc\tv\n1\t\" a\nb\"\t2\n3\tc\t4",
              "3 cols ; 0|A|id||1,3 ; 1|B|c||a\nb,c ; 0|C|v||2,4",
              "3 cols ; 0|id|||1,3 ; 1|c||| a\nb,c ; 0|v|||2,4",
              "3 cols ; 1|A|||id,1,3 ; 1|B|||c, a\nb,c ; 1|C|||v,2,4",
              "3 cols ; 0|A|id||1,3,13 ; 0|B|c||-,-,23 ; 0|C|v||2,4,33",
              "3 cols ; 1|A|||id,1,3 ; 1|B|||c, a\nb,c ; 1|C|||v,2,4" },
            // on purpose not as 9db7c1e0: the GUI reads the quoted cell as one cell, as table.paste_tsv does
            //   9db7c1e0 gui: '3 cols ; 1|A|x||"a,","d ; 1|B|y||b",c"," ; 0|C|||1,2,3'
            //   9db7c1e0 guiv: '3 cols ; 1|A|x||"a,","d ; 1|B|y||b",c"," ; 0|C|||1,2,3'
            { "\"x\" \"y\"\n\"a b\" 1\n\" c\" 2\n\"d \" 3",
              "2 cols ; 1|A|x||a b,c,d ; 0|B|y||1,2,3",
              "2 cols ; 1|x|||a b, c,d  ; 0|y|||1,2,3",
              "2 cols ; 1|A|||x,a b, c,d  ; 1|B|||y,1,2,3",
              "3 cols ; 1|A|x||a b,c,d ; 0|B|y||1,2,3 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,a b, c,d  ; 1|B|||y,1,2,3 ; 0|C|||31,32,33" },
            { "x\n\" \"\n1",
              "1 cols ; 1|A|||x,,1",
              "1 cols ; 0|x|||-,1",
              "1 cols ; 1|A|||x, ,1",
              "3 cols ; 1|A|||x,,1 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x, ,1 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "\"id\",\"note\"\r\n1,\" a\r\nb\"\r\n2,\"c\"",
              "2 cols ; 0|A|id||1,2 ; 1|B|note||a\nb,c",
              "2 cols ; 0|id|||1,2 ; 1|note||| a\r\nb,c",
              "2 cols ; 1|A|||id,1,2 ; 1|B|||note, a\r\nb,c",
              "3 cols ; 0|A|id||1,2,13 ; 0|B|note||-,-,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||id,1,2 ; 1|B|||note, a\r\nb,c ; 0|C|||31,32,33" },
            { "A\tB\r\n\" lead\r\nline2\"\t2\r\n3\t4",
              "2 cols ; 1|A|A||lead\nline2,3 ; 0|B|B||2,4",
              "2 cols ; 1|A||| lead\r\nline2,3 ; 0|B|||2,4",
              "2 cols ; 1|A|||A, lead\r\nline2,3 ; 1|B|||B,2,4",
              "3 cols ; 0|A|A||-,3,13 ; 0|B|B||2,4,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||A, lead\r\nline2,3 ; 1|B|||B,2,4 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 joined the lines
            //   9db7c1e0 gui: '4 cols ; 1|A|Name||A," ; 0|B|Value||1,2 ; 1|C|||," ; 0|D|||-,3'
            //   9db7c1e0 rpc: '2 cols ; 1|Name|||A, 2\r\n ; 0|Value|||1,3'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||Name,A, 2\r\n ; 1|B|||Value,1,3'
            //   9db7c1e0 guiv: '4 cols ; 0|A|Name||-,-,13 ; 0|B|Value||1,2,23 ; 0|C|||-,-,33 ; 0|D|||-,3'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Name,A, 2\r\n ; 1|B|||Value,1,3 ; 0|C|||31,32,33'
            { "Name Value\r\nA 1\r\n\" 2\r\n\" 3",
              "2 cols ; 1|A|Name||A,\",\" ; 0|B|Value||1,2,3",
              "2 cols ; 1|Name|||A,\",\" ; 0|Value|||1,2,3",
              "2 cols ; 1|A|||Name,A,\",\" ; 1|B|||Value,1,2,3",
              "3 cols ; 1|A|Name||A,\",\" ; 0|B|Value||1,2,3 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name,A,\",\" ; 1|B|||Value,1,2,3 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 joined the lines
            //   9db7c1e0 gui: '2 cols ; 0|A|||1 ; 0|B|||2'
            //   9db7c1e0 rpc: '2 cols ; 0|1||| ; 0|2|||'
            //   9db7c1e0 rpcf: '2 cols ; 0|A|||1 ; 0|B|||2'
            //   9db7c1e0 guiv: '3 cols ; 0|A|||1,12,13 ; 0|B|||2,22,23 ; 0|C|||31,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 0|A|||1,12,13 ; 0|B|||2,22,23 ; 0|C|||31,32,33'
            { "1\t\"\r\n2\t\"",
              "2 cols ; 0|A|||1,2 ; 1|B|||\",\"",
              "2 cols ; 0|1|||2 ; 1|\"|||\"",
              "2 cols ; 0|A|||1,2 ; 1|B|||\",\"",
              "3 cols ; 0|A|||1,2,13 ; 0|B|||-,-,23 ; 0|C|||31,32,33",
              "3 cols ; 0|A|||1,2,13 ; 1|B|||\",\",23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 joined the lines
            //   9db7c1e0 rpc: '2 cols ; 1|Size|||5", \t2 ; 0|N|||1'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||Size,5", \t2 ; 1|B|||N,1,'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Size,5", \t2 ; 1|B|||N,1, ; 0|C|||31,32,33'
            { "Size\tN\n5\"\t1\n\" \t2",
              "2 cols ; 1|A|Size||5\",\" ; 0|B|N||1,2",
              "2 cols ; 1|Size|||5\",\"  ; 0|N|||1,2",
              "2 cols ; 1|A|||Size,5\",\"  ; 1|B|||N,1,2",
              "3 cols ; 0|A|Size||-,-,13 ; 0|B|N||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Size,5\",\"  ; 1|B|||N,1,2 ; 0|C|||31,32,33" },
            { "\"a\",\"b\"\n1,\"x \"",
              "2 cols ; 0|A|a||1 ; 1|B|b||x",
              "2 cols ; 0|a|||1 ; 1|b|||x ",
              "2 cols ; 1|A|||a,1 ; 1|B|||b,x ",
              "3 cols ; 0|A|a||1,12,13 ; 0|B|b||-,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||a,1,13 ; 1|B|||b,x ,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: the GUI reads the quoted cell as one cell, as table.paste_tsv does
            //   9db7c1e0 gui: '3 cols ; 0|A|a||1 ; 1|B|b||" ; 1|C|||x"'
            //   9db7c1e0 guiv: '3 cols ; 0|A|a||1,12,13 ; 0|B|b||-,22,23 ; 0|C|||-,32,33'
            { "\"a\" \"b\"\n1 \" x\"",
              "2 cols ; 0|A|a||1 ; 1|B|b||x",
              "2 cols ; 0|a|||1 ; 1|b||| x",
              "2 cols ; 1|A|||a,1 ; 1|B|||b, x",
              "3 cols ; 0|A|a||1,12,13 ; 0|B|b||-,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||a,1,13 ; 1|B|||b, x,23 ; 0|C|||31,32,33" },
            { "\"id\",\"note\",\"v\"\n1,\" a, b\nc\",2\n3,\"d\",4",
              "3 cols ; 0|A|id||1,3 ; 1|B|note||a, b\nc,d ; 0|C|v||2,4",
              "3 cols ; 0|id|||1,3 ; 1|note||| a, b\nc,d ; 0|v|||2,4",
              "3 cols ; 1|A|||id,1,3 ; 1|B|||note, a, b\nc,d ; 1|C|||v,2,4",
              "3 cols ; 0|A|id||1,3,13 ; 0|B|note||-,-,23 ; 0|C|v||2,4,33",
              "3 cols ; 1|A|||id,1,3 ; 1|B|||note, a, b\nc,d ; 1|C|||v,2,4" },
            { "\"id\",\"note\",\"v\"\n1,\"a\n b\",2\n3,\" d\",4",
              "3 cols ; 0|A|id||1,3 ; 1|B|note||a\n b,d ; 0|C|v||2,4",
              "3 cols ; 0|id|||1,3 ; 1|note|||a\n b, d ; 0|v|||2,4",
              "3 cols ; 1|A|||id,1,3 ; 1|B|||note,a\n b, d ; 1|C|||v,2,4",
              "3 cols ; 0|A|id||1,3,13 ; 0|B|note||-,-,23 ; 0|C|v||2,4,33",
              "3 cols ; 1|A|||id,1,3 ; 1|B|||note,a\n b, d ; 1|C|||v,2,4" },
            { "x,y\n1,\" \"\n2,\"  \"\n3,\"\"",
              "2 cols ; 0|A|x||1,2,3 ; 0|B|y||",
              "2 cols ; 0|x|||1,2,3 ; 1|y||| ,  ,",
              "2 cols ; 1|A|||x,1,2,3 ; 1|B|||y, ,  ,",
              "3 cols ; 0|A|x||1,2,3 ; 0|B|y|| ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1,2,3 ; 1|B|||y, ,  , ; 0|C|||31,32,33" },
            { "x\ty\n1\t\" \"\n2\t\"  \"\n3\t\"\"",
              "2 cols ; 0|A|x||1,2,3 ; 0|B|y||",
              "2 cols ; 0|x|||1,2,3 ; 1|y||| ,  ,",
              "2 cols ; 1|A|||x,1,2,3 ; 1|B|||y, ,  ,",
              "3 cols ; 0|A|x||1,2,3 ; 0|B|y|| ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1,2,3 ; 1|B|||y, ,  , ; 0|C|||31,32,33" },
            { "\"x\" \"y\"\n1 \"\"\n2 \"a\"",
              "2 cols ; 0|A|x||1,2 ; 1|B|y||,a",
              "2 cols ; 0|x|||1,2 ; 1|y|||,a",
              "2 cols ; 1|A|||x,1,2 ; 1|B|||y,,a",
              "3 cols ; 0|A|x||1,2,13 ; 0|B|y||-,-,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1,2 ; 1|B|||y,,a ; 0|C|||31,32,33" },
            { "Size Count\n5\" 2\n6\" 3",
              "2 cols ; 1|A|Size||5\",6\" ; 0|B|Count||2,3",
              "2 cols ; 1|Size|||5\",6\" ; 0|Count|||2,3",
              "2 cols ; 1|A|||Size,5\",6\" ; 1|B|||Count,2,3",
              "3 cols ; 0|A|Size||-,-,13 ; 0|B|Count||2,3,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Size,5\",6\" ; 1|B|||Count,2,3 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 joined the lines
            //   9db7c1e0 gui: '3 cols ; 0|A|x||1 ; 1|B|y||2\t3 ; 0|C|||4'
            //   9db7c1e0 rpc: '3 cols ; 0|x|||1 ; 1|y|||\n2\t3\n ; 0|3|||4'
            //   9db7c1e0 rpcf: '3 cols ; 1|A|||x,1 ; 1|B|||y,\n2\t3\n ; 0|C|||-,4'
            //   9db7c1e0 guiv: '3 cols ; 0|A|x||1,12,13 ; 0|B|y||-,22,23 ; 0|C|||4,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||x,1,13 ; 1|B|||y,\n2\t3\n,23 ; 0|C|||-,4,33'
            { "x\ty\n1\t\"\n2\t3\n\"\t4",
              "2 cols ; 1|A|x||1,2,\" ; 1|B|y||\",3,4",
              "2 cols ; 1|x|||1,2,\" ; 1|y|||\",3,4",
              "2 cols ; 1|A|||x,1,2,\" ; 1|B|||y,\",3,4",
              "3 cols ; 1|A|x||1,2,\" ; 1|B|y||\",3,4 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1,2,\" ; 1|B|||y,\",3,4 ; 0|C|||31,32,33" },
            { "\"T\",\"v\"\n\"2026-12-11 10:20\",\" x\"\n\"2026-12-12 11:00\",\"y \"",
              "2 cols ; 1|A|||T,2026-12-11 10:20,2026-12-12 11:00 ; 1|B|||v,x,y",
              "2 cols ; 1|T|||2026-12-11 10:20,2026-12-12 11:00 ; 1|v||| x,y ",
              "2 cols ; 1|A|||T,2026-12-11 10:20,2026-12-12 11:00 ; 1|B|||v, x,y ",
              "3 cols ; 1|A|||T,2026-12-11 10:20,2026-12-12 11:00 ; 1|B|||v,x,y ; 0|C|||31,32,33",
              "3 cols ; 1|A|||T,2026-12-11 10:20,2026-12-12 11:00 ; 1|B|||v, x,y  ; 0|C|||31,32,33" },
            // R14K: the texts of the R14K comparison (separator detection, quotes closed by
            // any separator, ditto marks, R / LibreOffice / Excel / pandas output, cells whose
            // text ends with a line break), the strings from the build of R14K-01..02: what
            // 9db7c1e0 gave (where no 9db7c1e0 build was run, what 70aa2ac7 gave), or the
            // changes made on purpose (noted).
            { "Name;Wert\nA;1,5\nB;2,5",
              "2 cols ; 1|A|Name;Wert||A;1,B;2 ; 0|B|||5,5",
              "2 cols ; 1|Name|||A,B ; 0|Wert|||1.5,2.5",
              "2 cols ; 1|A|||Name,A,B ; 1|B|||Wert,1,5,2,5",
              "3 cols ; 0|A|Name;Wert||-,-,13 ; 0|B|||5,5,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name,A,B ; 1|B|||Wert,1,5,2,5 ; 0|C|||31,32,33" },
            { "\"Name\";\"Wert\"\n\"A\";1,5\n\"B\";2,5",
              "2 cols ; 1|A|Name;\"Wert\"||A;1,B;2 ; 0|B|||5,5",
              "2 cols ; 1|Name|||A,B ; 0|Wert|||1.5,2.5",
              "2 cols ; 1|A|||Name,A,B ; 1|B|||Wert,1,5,2,5",
              "3 cols ; 0|A|Name;\"Wert\"||-,-,13 ; 0|B|||5,5,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name,A,B ; 1|B|||Wert,1,5,2,5 ; 0|C|||31,32,33" },
            { "Probe;Temp;Druck\n1;20,5;1013,2\n2;21,0;1012,8",
              "3 cols ; 1|A|Probe;Temp;Druck||1;20,2;21 ; 1|B|||5;1013,0;1012 ; 0|C|||2,8",
              "3 cols ; 0|Probe|||1,2 ; 0|Temp|||20.5,21 ; 0|Druck|||1013.2,1012.8",
              "3 cols ; 1|A|||Probe,1,2 ; 1|B|||Temp,20,5,21,0 ; 1|C|||Druck,1013,2,1012,8",
              "3 cols ; 0|A|Probe;Temp;Druck||-,-,13 ; 0|B|||-,-,23 ; 0|C|||2,8,33",
              "3 cols ; 1|A|||Probe,1,2 ; 1|B|||Temp,20,5,21,0 ; 1|C|||Druck,1013,2,1012,8" },
            { "\"x, mm\"\t\"y, N\"\n1\t2\n3\t4",
              "2 cols ; 0|A|x, mm||1,3 ; 0|B|y, N||2,4",
              "2 cols ; 0|x, mm|||1,3 ; 0|y, N|||2,4",
              "2 cols ; 1|A|||x, mm,1,3 ; 1|B|||y, N,2,4",
              "3 cols ; 0|A|x, mm||1,3,13 ; 0|B|y, N||2,4,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x, mm,1,3 ; 1|B|||y, N,2,4 ; 0|C|||31,32,33" },
            { "x, mm\ty, N\n1\t2\n3\t4",
              "2 cols ; 0|A|x, mm||1,3 ; 0|B|y, N||2,4",
              "2 cols ; 0|x, mm|||1,3 ; 0|y, N|||2,4",
              "2 cols ; 1|A|||x, mm,1,3 ; 1|B|||y, N,2,4",
              "3 cols ; 0|A|x, mm||1,3,13 ; 0|B|y, N||2,4,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x, mm,1,3 ; 1|B|||y, N,2,4 ; 0|C|||31,32,33" },
            { "Load\n1,234\n2,345\n12,500",
              "1 cols ; 0|A|Load||1234,2345,12500",
              "2 cols ; 0|Load|||1,2,12 ; 0|2|||234,345,500",
              "2 cols ; 1|A|||Load,1,2,12 ; 0|B|||-,234,345,500",
              "3 cols ; 0|A|Load||1234,2345,12500 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Load,1,2,12 ; 0|B|||-,234,345,500 ; 0|C|||31,32,33" },
            { "Load\n1,234\n2,345\n\"12,500\"",
              "1 cols ; 0|A|Load||1234,2345,12500",
              // the quoted "12,500" is a number (R12-batchcsv-1); 9db7c1e0 kept a text column:
              // "2 cols ; 1|Load|||1,2,12,500 ; 0|2|||234,345"
              "2 cols ; 0|Load|||1,2,12500 ; 0|2|||234,345",
              "2 cols ; 1|A|||Load,1,2,12,500 ; 0|B|||-,234,345",
              "3 cols ; 0|A|Load||1234,2345,12500 ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Load,1,2,12,500 ; 0|B|||-,234,345 ; 0|C|||31,32,33" },
            { "a b c\n1 2 3\n4,5 6 7",
              "2 cols ; 0|A|a b c|1 2 3|4 ; 1|B|||5 6 7",
              "2 cols ; 0|a b c|a b c|1 2 3|4 ; 1|2|||5 6 7",
              "2 cols ; 1|A|||a b c,1 2 3,4 ; 1|B|||,,5 6 7",
              "3 cols ; 0|A|a b c|1 2 3|4,12,13 ; 0|B|||-,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||a b c,1 2 3,4 ; 1|B|||,,5 6 7 ; 0|C|||31,32,33" },
            { "x\ty,z\n1\t2,5\n3\t4,5",
              "2 cols ; 0|A|x||1,3 ; 0|B|y,z||2.5,4.5",
              "2 cols ; 0|x|||1,3 ; 1|y,z|||2,5,4,5",
              "2 cols ; 1|A|||x,1,3 ; 1|B|||y,z,2,5,4,5",
              "3 cols ; 0|A|x||1,3,13 ; 0|B|y,z||2.5,4.5,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,1,3 ; 1|B|||y,z,2,5,4,5 ; 0|C|||31,32,33" },
            { "x,y\n\"1\t2\",3\n4,5",
              "2 cols ; 1|A|x||1\t2,4 ; 0|B|y||3,5",
              "1 cols ; 1|x,y|||1\t2,3,4,5",
              "1 cols ; 1|A|||x,y,1\t2,3,4,5",
              "3 cols ; 0|A|x||-,4,13 ; 0|B|y||3,5,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,y,1\t2,3,4,5 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "x;y\n\"a,b\";1\n\"c,d\";2",
              "2 cols ; 1|A|x||a,b,c,d ; 0|B|y||1,2",
              "2 cols ; 1|x|||a,b,c,d ; 0|y|||1,2",
              "2 cols ; 1|A|||x,a,b,c,d ; 1|B|||y,1,2",
              "3 cols ; 0|A|x||-,-,13 ; 0|B|y||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,a,b,c,d ; 1|B|||y,1,2 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: the GUI reads the quoted cell as one cell, as table.paste_tsv does
            //   9db7c1e0 gui: '3 cols ; 1|A|Name||"Smith,,"Doe, ; 1|B|Value||J",A" ; 0|C|||1,2'
            //   9db7c1e0 guiv: '3 cols ; 0|A|Name||-,-,13 ; 0|B|Value||-,-,23 ; 0|C|||1,2,33'
            { "Name Value\n\"Smith, J\" 1\n\"Doe, A\" 2",
              "2 cols ; 1|A|Name||Smith, J,Doe, A ; 0|B|Value||1,2",
              "2 cols ; 1|Name|||Smith, J,Doe, A ; 0|Value|||1,2",
              "2 cols ; 1|A|||Name,Smith, J,Doe, A ; 1|B|||Value,1,2",
              "3 cols ; 0|A|Name||-,-,13 ; 0|B|Value||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name,Smith, J,Doe, A ; 1|B|||Value,1,2 ; 0|C|||31,32,33" },
            { "x;y\n\"a;b\";\"1,5\"\n\"c\";\"2,5\"",
              "2 cols ; 1|A|x||a;b,c ; 0|B|y||1.5,2.5",
              "2 cols ; 1|x|||a;b,c ; 1|y|||1,5,2,5",
              "2 cols ; 1|A|||x,a;b,c ; 1|B|||y,1,5,2,5",
              "3 cols ; 0|A|x||-,-,13 ; 0|B|y||1.5,2.5,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,a;b,c ; 1|B|||y,1,5,2,5 ; 0|C|||31,32,33" },
            { "x\ty\n\"a\",b\t1\n\"c\";d\t2",
              "2 cols ; 1|A|x||a,b,c;d ; 0|B|y||1,2",
              "2 cols ; 1|x|||a,b,c;d ; 0|y|||1,2",
              "2 cols ; 1|A|||x,a,b,c;d ; 1|B|||y,1,2",
              "3 cols ; 0|A|x||-,-,13 ; 0|B|y||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,a,b,c;d ; 1|B|||y,1,2 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 joined the lines
            //   9db7c1e0 gui: '2 cols ; 1|A|||Item,Pipe A,Pipe B ; 1|B|||Size,12", 3/4",Pipe C\t10,sch40'
            //   9db7c1e0 rpc: '2 cols ; 1|Item|||Pipe A,Pipe B ; 1|Size|||12", 3/4",\nPipe C\t10,sch40'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||Item,Pipe A,Pipe B ; 1|B|||Size,12", 3/4",\nPipe C\t10,sch40'
            //   9db7c1e0 guiv: '3 cols ; 1|A|||Item,Pipe A,Pipe B ; 1|B|||Size,12", 3/4",Pipe C\t10,sch40 ; 0|C|||31,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Item,Pipe A,Pipe B ; 1|B|||Size,12", 3/4",\nPipe C\t10,sch40 ; 0|C|||31,32,33'
            { "Item\tSize\nPipe A\t12\", 3/4\"\nPipe B\t\"\nPipe C\t10\", sch40",
              "2 cols ; 1|A|||Item,Pipe A,Pipe B,Pipe C ; 1|B|||Size,12\", 3/4\",\",10\", sch40",
              "2 cols ; 1|Item|||Pipe A,Pipe B,Pipe C ; 1|Size|||12\", 3/4\",\",10\", sch40",
              "2 cols ; 1|A|||Item,Pipe A,Pipe B,Pipe C ; 1|B|||Size,12\", 3/4\",\",10\", sch40",
              "3 cols ; 1|A|||Item,Pipe A,Pipe B,Pipe C ; 1|B|||Size,12\", 3/4\",\",10\", sch40 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Item,Pipe A,Pipe B,Pipe C ; 1|B|||Size,12\", 3/4\",\",10\", sch40 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 joined the lines
            //   9db7c1e0 gui: '2 cols ; 1|A|||Item,A ; 1|B|||Note,B\t5;x'
            //   9db7c1e0 rpc: '2 cols ; 1|Item|||A ; 1|Note|||\nB\t5;x'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||Item,A ; 1|B|||Note,\nB\t5;x'
            //   9db7c1e0 guiv: '3 cols ; 0|A|||-,-,13 ; 0|B|||-,-,23 ; 0|C|||31,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Item,A,13 ; 1|B|||Note,\nB\t5;x,23 ; 0|C|||31,32,33'
            { "Item\tNote\nA\t\"\nB\t5\";x",
              "2 cols ; 1|A|||Item,A,B ; 1|B|||Note,\",5\";x",
              "2 cols ; 1|Item|||A,B ; 1|Note|||\",5\";x",
              "2 cols ; 1|A|||Item,A,B ; 1|B|||Note,\",5\";x",
              "3 cols ; 1|A|||Item,A,B ; 1|B|||Note,\",5\";x ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Item,A,B ; 1|B|||Note,\",5\";x ; 0|C|||31,32,33" },
            { "a,b\n\"x\"\ty,1\n2,3",
              "2 cols ; 0|A|a,b|x|2.3 ; 0|B||y,1|",
              "2 cols ; 1|a,b|||x,2,3 ; 1|2|||y,1,",
              "2 cols ; 1|A|||a,b,x,2,3 ; 1|B|||,y,1,",
              "3 cols ; 0|A|a,b|x|2.3,12,13 ; 0|B||y,1|-,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||a,b,x,2,3 ; 1|B|||,y,1, ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 joined the lines
            //   9db7c1e0 gui: '2 cols ; 1|A|Name||A,,2\nB,3 ; 0|B|Value||1,4'
            //   9db7c1e0 rpc: '2 cols ; 1|Name|||A,,2\nB,3\n ; 0|Value|||1,4'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||Name,A,,2\nB,3\n ; 1|B|||Value,1,4'
            //   9db7c1e0 guiv: '3 cols ; 0|A|Name||-,-,13 ; 0|B|Value||1,4,23 ; 0|C|||31,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Name,A,,2\nB,3\n ; 1|B|||Value,1,4 ; 0|C|||31,32,33'
            { "Name,Value\nA,1\n\",2\nB,3\n\",4",
              "2 cols ; 1|A|Name||A,\",B,\" ; 0|B|Value||1,2,3,4",
              "2 cols ; 1|Name|||A,\",B,\" ; 0|Value|||1,2,3,4",
              "2 cols ; 1|A|||Name,A,\",B,\" ; 1|B|||Value,1,2,3,4",
              "3 cols ; 1|A|Name||A,\",B,\" ; 0|B|Value||1,2,3,4 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name,A,\",B,\" ; 1|B|||Value,1,2,3,4 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 joined the lines
            //   9db7c1e0 gui: '2 cols ; 1|A|Name||A,;2 ; 0|B|Value||1,3'
            //   9db7c1e0 rpc: '2 cols ; 1|Name|||A,;2\n ; 0|Value|||1,3'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||Name,A,;2\n ; 1|B|||Value,1,3'
            //   9db7c1e0 guiv: '3 cols ; 0|A|Name||-,-,13 ; 0|B|Value||1,3,23 ; 0|C|||31,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Name,A,;2\n ; 1|B|||Value,1,3 ; 0|C|||31,32,33'
            { "Name;Value\nA;1\n\";2\n\";3",
              "2 cols ; 1|A|Name||A,\",\" ; 0|B|Value||1,2,3",
              "2 cols ; 1|Name|||A,\",\" ; 0|Value|||1,2,3",
              "2 cols ; 1|A|||Name,A,\",\" ; 1|B|||Value,1,2,3",
              "3 cols ; 1|A|Name||A,\",\" ; 0|B|Value||1,2,3 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name,A,\",\" ; 1|B|||Value,1,2,3 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 joined the lines
            //   9db7c1e0 gui: '3 cols ; 0|A|x||1 ; 1|B|y||3\n4 ; 0|C|z||6'
            //   9db7c1e0 rpc: '3 cols ; 0|x|||1 ; 1|y|||\t3\n4\t ; 0|z|||6'
            //   9db7c1e0 rpcf: '3 cols ; 1|A|||x,1 ; 1|B|||y,\t3\n4\t ; 1|C|||z,6'
            //   9db7c1e0 guiv: '3 cols ; 0|A|x||1,12,13 ; 0|B|y||-,22,23 ; 0|C|z||6,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||x,1,13 ; 1|B|||y,\t3\n4\t,23 ; 1|C|||z,6,33'
            { "x\ty\tz\n1\t\"\t3\n4\t\"\t6",
              "3 cols ; 0|A|x||1,4 ; 1|B|y||\",\" ; 0|C|z||3,6",
              "3 cols ; 0|x|||1,4 ; 1|y|||\",\" ; 0|z|||3,6",
              "3 cols ; 1|A|||x,1,4 ; 1|B|||y,\",\" ; 1|C|||z,3,6",
              "3 cols ; 0|A|x||1,4,13 ; 0|B|y||-,-,23 ; 0|C|z||3,6,33",
              "3 cols ; 1|A|||x,1,4 ; 1|B|||y,\",\" ; 1|C|||z,3,6" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 joined the lines
            //   9db7c1e0 rpc: '2 cols ; 1|Name|||A,\t,\t3 ; 0|Value|||1'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||Name,A,\t,\t3 ; 1|B|||Value,1,,'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Name,A,\t,\t3 ; 1|B|||Value,1,, ; 0|C|||31,32,33'
            { "Name\tValue\nA\t1\n\"\t\"\n\"\t3",
              "2 cols ; 1|A|Name||A,\",\" ; 1|B|Value||1,\",3",
              "2 cols ; 1|Name|||A,\",\" ; 1|Value|||1,\",3",
              "2 cols ; 1|A|||Name,A,\",\" ; 1|B|||Value,1,\",3",
              "3 cols ; 1|A|Name||A,\",\" ; 1|B|Value||1,\",3 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name,A,\",\" ; 1|B|||Value,1,\",3 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 joined the lines
            //   9db7c1e0 gui: '2 cols ; 1|A|||Length,5"," ; 1|B|||,,6"'
            //   9db7c1e0 rpc: '1 cols ; 0|Length|Length|5"|6'
            //   9db7c1e0 rpcf: '1 cols ; 1|A|||Length,5",\n6'
            //   9db7c1e0 guiv: '3 cols ; 1|A|||Length,5"," ; 1|B|||,,6" ; 0|C|||31,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Length,5",\n6 ; 0|B|||21,22,23 ; 0|C|||31,32,33'
            { "Length\n5\"\n\"\n6\"",
              "1 cols ; 1|A|||Length,5\",\",6\"",
              "1 cols ; 1|Length|||5\",\",6\"",
              "1 cols ; 1|A|||Length,5\",\",6\"",
              "3 cols ; 1|A|||Length,5\",\",6\" ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Length,5\",\",6\" ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: words without a number stay one cell per line
            //   9db7c1e0 gui: '2 cols ; 1|A|||Name,A,B,C ; 1|B|||Value,5",6","'
            //   9db7c1e0 rpc: '2 cols ; 1|Name|||A,B,C ; 1|Value|||5",6",'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||Name,A,B,C ; 1|B|||Value,5",6",'
            //   9db7c1e0 guiv: '3 cols ; 1|A|||Name,A,B,C ; 1|B|||Value,5",6"," ; 0|C|||31,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Name,A,B,C ; 1|B|||Value,5",6", ; 0|C|||31,32,33'
            { "Name Value\nA 5\"\nB 6\"\nC \"",
              "1 cols ; 1|A|||Name Value,A 5\",B 6\",C \"",
              "1 cols ; 1|Name Value|||A 5\",B 6\",C \"",
              "1 cols ; 1|A|||Name Value,A 5\",B 6\",C \"",
              "3 cols ; 1|A|||Name Value,A 5\",B 6\",C \" ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name Value,A 5\",B 6\",C \" ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 joined the lines
            //   9db7c1e0 gui: '2 cols ; 1|A|a||x,1\ny ; 0|B|b||2'
            //   9db7c1e0 rpc: '2 cols ; 1|a|||x,1\ny ; 0|b|||2'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||a,x,1\ny ; 1|B|||b,2'
            //   9db7c1e0 guiv: '3 cols ; 0|A|a||-,12,13 ; 0|B|b||2,22,23 ; 0|C|||31,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||a,x,1\ny,13 ; 1|B|||b,2,23 ; 0|C|||31,32,33'
            { "a,b\n\"x,1\n\"y,2",
              "2 cols ; 1|A|a||\"x,\"y ; 0|B|b||1,2",
              "2 cols ; 1|a|||\"x,\"y ; 0|b|||1,2",
              "2 cols ; 1|A|||a,\"x,\"y ; 1|B|||b,1,2",
              "3 cols ; 0|A|a||-,-,13 ; 0|B|b||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||a,\"x,\"y ; 1|B|||b,1,2 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 joined the lines
            //   9db7c1e0 gui: '2 cols ; 1|A|x||abc\t1\ndef ; 0|B|y||2'
            //   9db7c1e0 rpc: '2 cols ; 1|x|||abc\t1\ndef ; 0|y|||2'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||x,abc\t1\ndef ; 1|B|||y,2'
            //   9db7c1e0 guiv: '3 cols ; 0|A|x||-,12,13 ; 0|B|y||2,22,23 ; 0|C|||31,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||x,abc\t1\ndef,13 ; 1|B|||y,2,23 ; 0|C|||31,32,33'
            { "x\ty\n\"abc\t1\n\"def\t2",
              "2 cols ; 1|A|x||\"abc,\"def ; 0|B|y||1,2",
              "2 cols ; 1|x|||\"abc,\"def ; 0|y|||1,2",
              "2 cols ; 1|A|||x,\"abc,\"def ; 1|B|||y,1,2",
              "3 cols ; 0|A|x||-,-,13 ; 0|B|y||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,\"abc,\"def ; 1|B|||y,1,2 ; 0|C|||31,32,33" },
            { "\"\",\"x\",\"y\",\"label\"\n\"1\",1.5,2,\"a b\"\n\"2\",NA,3,\"c, d\"\n\"3\",4.25,5,\"say \"\"hi\"\"\"",
              "4 cols ; 0|A|||1,2,3 ; 0|B|x||1.5,-,4.25 ; 0|C|y||2,3,5 ; 1|D|label||a b,c, d,say \"hi\"",
              "4 cols ; 0|1|||1,2,3 ; 0|x|||1.5,-,4.25 ; 0|y|||2,3,5 ; 1|label|||a b,c, d,say \"hi\"",
              "4 cols ; 0|A|||-,1,2,3 ; 1|B|||x,1.5,NA,4.25 ; 1|C|||y,2,3,5 ; 1|D|||label,a b,c, d,say \"hi\"",
              "4 cols ; 0|A|||1,2,3 ; 0|B|x||1.5,-,4.25 ; 0|C|y||2,3,5 ; 1|D|label||a b,c, d,say \"hi\"",
              "4 cols ; 0|A|||-,1,2,3 ; 1|B|||x,1.5,NA,4.25 ; 1|C|||y,2,3,5 ; 1|D|||label,a b,c, d,say \"hi\"" },
            { "\"\",\"note\",\"v\"\n\"1\",\"line1\nline2\",1\n\"2\",\"\",2",
              "3 cols ; 0|A|||1,2 ; 1|B|note||line1\nline2, ; 0|C|v||1,2",
              "3 cols ; 0|1|||1,2 ; 1|note|||line1\nline2, ; 0|v|||1,2",
              "3 cols ; 0|A|||-,1,2 ; 1|B|||note,line1\nline2, ; 1|C|||v,1,2",
              "3 cols ; 0|A|||1,2,13 ; 0|B|note||-,-,23 ; 0|C|v||1,2,33",
              "3 cols ; 0|A|||-,1,2 ; 1|B|||note,line1\nline2, ; 1|C|||v,1,2" },
            { "\"Sample\",\"Temp\",\"Note\"\n\"S1\",\"20.5\",\"ok\"\n\"S2\",\"21.0\",\"\"\n\"S3\",\"\",\"a \"\"b\"\"\"",
              "3 cols ; 1|A|Sample||S1,S2,S3 ; 0|B|Temp||20.5,21 ; 1|C|Note||ok,,a \"b\"",
              "3 cols ; 1|Sample|||S1,S2,S3 ; 0|Temp|||20.5,21 ; 1|Note|||ok,,a \"b\"",
              "3 cols ; 1|A|||Sample,S1,S2,S3 ; 1|B|||Temp,20.5,21.0, ; 1|C|||Note,ok,,a \"b\"",
              "3 cols ; 1|A|Sample||S1,S2,S3 ; 0|B|Temp||20.5,21 ; 1|C|Note||ok,,a \"b\"",
              "3 cols ; 1|A|||Sample,S1,S2,S3 ; 1|B|||Temp,20.5,21.0, ; 1|C|||Note,ok,,a \"b\"" },
            { "\"Probe\";\"Wert\"\n\"A\";\"1,5\"\n\"B\";\"2,5\"",
              "2 cols ; 1|A|Probe||A,B ; 0|B|Wert||1.5,2.5",
              "2 cols ; 1|Probe|||A,B ; 1|Wert|||1,5,2,5",
              "2 cols ; 1|A|||Probe,A,B ; 1|B|||Wert,1,5,2,5",
              "3 cols ; 0|A|Probe||-,-,13 ; 0|B|Wert||1.5,2.5,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Probe,A,B ; 1|B|||Wert,1,5,2,5 ; 0|C|||31,32,33" },
            { "A\tB\n\"abc\n\"\t1\n2\t3",
              "2 cols ; 1|A|A||abc,2 ; 0|B|B||1,3",
              "2 cols ; 1|A|||abc\n,2 ; 0|B|||1,3",
              "2 cols ; 1|A|||A,abc\n,2 ; 1|B|||B,1,3",
              "3 cols ; 0|A|A||-,2,13 ; 0|B|B||1,3,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||A,abc\n,2 ; 1|B|||B,1,3 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 joined the lines
            //   9db7c1e0 gui: '2 cols ; 0|A|A||-,2 ; 0|B|B||1,3'
            //   9db7c1e0 rpc: '2 cols ; 0|A|||-,2 ; 0|B|||1,3'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||A,\n,2 ; 1|B|||B,1,3'
            //   9db7c1e0 guiv: '3 cols ; 0|A|A||-,2,13 ; 0|B|B||1,3,23 ; 0|C|||31,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||A,\n,2 ; 1|B|||B,1,3 ; 0|C|||31,32,33'
            { "A\tB\n\"\n\"\t1\n2\t3",
              "2 cols ; 1|A|A|\"|\",2 ; 0|B|B||1,3",
              "2 cols ; 1|A|A|\"|\",2 ; 0|B|||1,3",
              "2 cols ; 1|A|||A,\",\",2 ; 1|B|||B,,1,3",
              "3 cols ; 0|A|A|\"|-,2,13 ; 0|B|B||1,3,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||A,\",\",2 ; 1|B|||B,,1,3 ; 0|C|||31,32,33" },
            { "A\tB\tC\n1\t\" x\n y\"\t2\n3\t\"\n\nz\"\t4",
              "3 cols ; 0|A|A||1,3 ; 1|B|B||x\n y,z ; 0|C|C||2,4",
              "3 cols ; 0|A|||1,3 ; 1|B||| x\n y,\n\nz ; 0|C|||2,4",
              "3 cols ; 1|A|||A,1,3 ; 1|B|||B, x\n y,\n\nz ; 1|C|||C,2,4",
              "3 cols ; 0|A|A||1,3,13 ; 0|B|B||-,-,23 ; 0|C|C||2,4,33",
              "3 cols ; 1|A|||A,1,3 ; 1|B|||B, x\n y,\n\nz ; 1|C|||C,2,4" },
            { "A\tB\n\"he said \"\"hi\"\"\nbye\"\t1\n2\t3",
              "2 cols ; 1|A|A||he said \"hi\"\nbye,2 ; 0|B|B||1,3",
              "2 cols ; 1|A|||he said \"hi\"\nbye,2 ; 0|B|||1,3",
              "2 cols ; 1|A|||A,he said \"hi\"\nbye,2 ; 1|B|||B,1,3",
              "3 cols ; 0|A|A||-,2,13 ; 0|B|B||1,3,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||A,he said \"hi\"\nbye,2 ; 1|B|||B,1,3 ; 0|C|||31,32,33" },
            { "x,y\n\"Tottori,\nJapan,\",1\n2,3",
              "2 cols ; 1|A|x||Tottori,\nJapan,,2 ; 0|B|y||1,3",
              "2 cols ; 1|x|||Tottori,\nJapan,,2 ; 0|y|||1,3",
              "2 cols ; 1|A|||x,Tottori,\nJapan,,2 ; 1|B|||y,1,3",
              "3 cols ; 0|A|x||-,2,13 ; 0|B|y||1,3,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,Tottori,\nJapan,,2 ; 1|B|||y,1,3 ; 0|C|||31,32,33" },
            { "A\tB\n\"a\n\n\"\t1\n2\t3",
              "2 cols ; 1|A|A||a,2 ; 0|B|B||1,3",
              "2 cols ; 1|A|||a\n\n,2 ; 0|B|||1,3",
              "2 cols ; 1|A|||A,a\n\n,2 ; 1|B|||B,1,3",
              "3 cols ; 0|A|A||-,2,13 ; 0|B|B||1,3,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||A,a\n\n,2 ; 1|B|||B,1,3 ; 0|C|||31,32,33" },
            { "Time\tStress\tStrain\ns\tMPa\t%\nsample1\tAl\tAl\n0\t0\t0\n1\t10.5\t0.1",
              "3 cols ; 0|A|Time|s|0,1 ; 0|B|Stress|MPa|0,10.5 ; 0|C|Strain|%|0,0.1",
              "3 cols ; 1|Time|||s,sample1,0,1 ; 1|Stress|||MPa,Al,0,10.5 ; 1|Strain|||%,Al,0,0.1",
              "3 cols ; 1|A|||Time,s,sample1,0,1 ; 1|B|||Stress,MPa,Al,0,10.5 ; 1|C|||Strain,%,Al,0,0.1",
              "3 cols ; 0|A|Time|s|0,1,13 ; 0|B|Stress|MPa|0,10.5,23 ; 0|C|Strain|%|0,0.1,33",
              "3 cols ; 1|A|||Time,s,sample1,0,1 ; 1|B|||Stress,MPa,Al,0,10.5 ; 1|C|||Strain,%,Al,0,0.1" },
            { "Time\tLoad\nsec\tkN\nrun \"A\"\trun \"B\"\n0\t1\n1\t2",
              "2 cols ; 0|A|Time|sec|0,1 ; 0|B|Load|kN|1,2",
              "2 cols ; 1|Time|||sec,run \"A\",0,1 ; 1|Load|||kN,run \"B\",1,2",
              "2 cols ; 1|A|||Time,sec,run \"A\",0,1 ; 1|B|||Load,kN,run \"B\",1,2",
              "3 cols ; 0|A|Time|sec|0,1,13 ; 0|B|Load|kN|1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Time,sec,run \"A\",0,1 ; 1|B|||Load,kN,run \"B\",1,2 ; 0|C|||31,32,33" },
            { "\tx\ty\n0\t1.5\ta\n1\t2.5\tb",
              "3 cols ; 0|A|||0,1 ; 0|B|x||1.5,2.5 ; 1|C|y||a,b",
              "3 cols ; 0|1|||0,1 ; 0|x|||1.5,2.5 ; 1|y|||a,b",
              "3 cols ; 0|A|||-,0,1 ; 1|B|||x,1.5,2.5 ; 1|C|||y,a,b",
              "3 cols ; 0|A|||0,1,13 ; 0|B|x||1.5,2.5,23 ; 0|C|y||-,-,33",
              "3 cols ; 0|A|||-,0,1 ; 1|B|||x,1.5,2.5 ; 1|C|||y,a,b" },
            { "\tname\tv\n0\ta, b\t1\n1\t\"\"\"q\"\"\"\t2",
              "3 cols ; 0|A|||0,1 ; 1|B|name||a, b,\"q\" ; 0|C|v||1,2",
              "3 cols ; 0|1|||0,1 ; 1|name|||a, b,\"q\" ; 0|v|||1,2",
              "3 cols ; 0|A|||-,0,1 ; 1|B|||name,a, b,\"q\" ; 1|C|||v,1,2",
              "3 cols ; 0|A|||0,1,13 ; 0|B|name||-,-,23 ; 0|C|v||1,2,33",
              "3 cols ; 0|A|||-,0,1 ; 1|B|||name,a, b,\"q\" ; 1|C|||v,1,2" },
            { "\tnote\tv\n0\t\"a\nb\"\t1\n1\tc\t2",
              "3 cols ; 0|A|||0,1 ; 1|B|note||a\nb,c ; 0|C|v||1,2",
              "3 cols ; 0|1|||0,1 ; 1|note|||a\nb,c ; 0|v|||1,2",
              "3 cols ; 0|A|||-,0,1 ; 1|B|||note,a\nb,c ; 1|C|||v,1,2",
              "3 cols ; 0|A|||0,1,13 ; 0|B|note||-,-,23 ; 0|C|v||1,2,33",
              "3 cols ; 0|A|||-,0,1 ; 1|B|||note,a\nb,c ; 1|C|||v,1,2" },
            { "A\tB\n\"x\n\"\t\"y\n\"\n1\t2",
              "2 cols ; 0|A|A|x|1 ; 0|B|B|y|2",
              "2 cols ; 0|A|A|x|1 ; 0|B|B|y|2",
              "2 cols ; 1|A|||A,x\n,1 ; 1|B|||B,y\n,2",
              "3 cols ; 0|A|A|x|1,12,13 ; 0|B|B|y|2,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||A,x\n,1 ; 1|B|||B,y\n,2 ; 0|C|||31,32,33" },
            { "x,y\n\"a\n\",1\n2,3",
              "2 cols ; 1|A|x||a,2 ; 0|B|y||1,3",
              "2 cols ; 1|x|||a\n,2 ; 0|y|||1,3",
              "2 cols ; 1|A|||x,a\n,2 ; 1|B|||y,1,3",
              "3 cols ; 0|A|x||-,2,13 ; 0|B|y||1,3,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,a\n,2 ; 1|B|||y,1,3 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: words without a number stay one cell per line; R13Y-03: a one-column table.paste_tsv reads its lines as quoted cells
            //   9db7c1e0 gui: '2 cols ; 1|A|||Note,a,plain ; 1|B|||,b,'
            //   9db7c1e0 rpc: '1 cols ; 1|Note|||a"b",plain'
            //   9db7c1e0 rpcf: '1 cols ; 1|A|||Note,a"b",plain'
            //   9db7c1e0 guiv: '3 cols ; 1|A|||Note,a,plain ; 1|B|||,b, ; 0|C|||31,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Note,a"b",plain ; 0|B|||21,22,23 ; 0|C|||31,32,33'
            { "Note\n\"a\" \"b\"\nplain",
              "1 cols ; 1|A|||Note,a\" \"b,plain",
              "1 cols ; 1|Note|||a\" \"b,plain",
              "1 cols ; 1|A|||Note,a\" \"b,plain",
              "3 cols ; 1|A|||Note,a\" \"b,plain ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Note,a\" \"b,plain ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: the GUI reads the quoted cell as one cell, as table.paste_tsv does
            //   9db7c1e0 gui: '3 cols ; 1|A|||Comment,"He,ok ; 1|B|||,said, ; 1|C|||,"yes",'
            //   9db7c1e0 guiv: '3 cols ; 1|A|||Comment,"He,ok ; 1|B|||,said, ; 1|C|||,"yes",'
            { "Comment\n\"He said \"\"yes\"\"\"\nok",
              "1 cols ; 1|A|||Comment,He said \"yes\",ok",
              "1 cols ; 1|Comment|||He said \"yes\",ok",
              "1 cols ; 1|A|||Comment,He said \"yes\",ok",
              "3 cols ; 1|A|||Comment,He said \"yes\",ok ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Comment,He said \"yes\",ok ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            { "# meta \"q\"\nName\n5\"\n6\"",
              "1 cols ; 1|A|||Name,5\",6\"",
              "1 cols ; 1|Name|||5\",6\"",
              "1 cols ; 1|A|||Name,5\",6\"",
              "3 cols ; 1|A|||Name,5\",6\" ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name,5\",6\" ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: the GUI reads the quoted cell as one cell, as table.paste_tsv does
            //   9db7c1e0 gui: '2 cols ; 1|A|||Name,"Smith,,"Doe, ; 1|B|||,J",A"'
            //   9db7c1e0 guiv: '3 cols ; 1|A|||Name,"Smith,,"Doe, ; 1|B|||,J",A" ; 0|C|||31,32,33'
            { "Name\n\"Smith, J\"\n\"Doe, A\"",
              "1 cols ; 1|A|||Name,Smith, J,Doe, A",
              "1 cols ; 1|Name|||Smith, J,Doe, A",
              "1 cols ; 1|A|||Name,Smith, J,Doe, A",
              "3 cols ; 1|A|||Name,Smith, J,Doe, A ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name,Smith, J,Doe, A ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: the GUI reads the quoted cell as one cell, as table.paste_tsv does; R13Y-03: a one-column table.paste_tsv reads its lines as quoted cells
            //   9db7c1e0 gui: '3 cols ; 1|A|||"a ; 1|B|||b" ; 0|C|||1'
            //   9db7c1e0 rpc: '1 cols ; 0|a b1|||'
            //   9db7c1e0 rpcf: '1 cols ; 1|A|||a b1'
            //   9db7c1e0 guiv: '3 cols ; 0|A|||-,12,13 ; 0|B|||-,22,23 ; 0|C|||1,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||a b1,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33'
            { "\"a b\" 1",
              "2 cols ; 1|A|||a b ; 0|B|||1",
              "1 cols ; 0|\"a b\" 1|||",
              "1 cols ; 1|A|||\"a b\" 1",
              "3 cols ; 0|A|||-,12,13 ; 0|B|||1,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||\"a b\" 1,12,13 ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 joined the lines
            //   9db7c1e0 gui: '2 cols ; 1|A|||Item,A,B ; 1|B|||Size,5",C\t6'
            //   9db7c1e0 rpc: '2 cols ; 1|Item|||A,B ; 1|Size|||5",\nC\t6'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||Item,A,B ; 1|B|||Size,5",\nC\t6'
            //   9db7c1e0 guiv: '3 cols ; 1|A|||Item,A,B ; 1|B|||Size,5",C\t6 ; 0|C|||31,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Item,A,B ; 1|B|||Size,5",\nC\t6 ; 0|C|||31,32,33'
            { "Item\tSize\nA\t5\"\nB\t\"\nC\t6\"",
              "2 cols ; 1|A|||Item,A,B,C ; 1|B|||Size,5\",\",6\"",
              "2 cols ; 1|Item|||A,B,C ; 1|Size|||5\",\",6\"",
              "2 cols ; 1|A|||Item,A,B,C ; 1|B|||Size,5\",\",6\"",
              "3 cols ; 1|A|||Item,A,B,C ; 1|B|||Size,5\",\",6\" ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Item,A,B,C ; 1|B|||Size,5\",\",6\" ; 0|C|||31,32,33" },
            // on purpose not as 9db7c1e0: R11V-02: a lone '"' (ditto mark) is a value; 9db7c1e0 joined the lines
            //   9db7c1e0 gui: '2 cols ; 1|A|||Item,A,B ; 1|B|||Size,5",C,6'
            //   9db7c1e0 rpc: '2 cols ; 1|Item|||A,B ; 1|Size|||5",\nC,6'
            //   9db7c1e0 rpcf: '2 cols ; 1|A|||Item,A,B ; 1|B|||Size,5",\nC,6'
            //   9db7c1e0 guiv: '3 cols ; 1|A|||Item,A,B ; 1|B|||Size,5",C,6 ; 0|C|||31,32,33'
            //   9db7c1e0 rpcfv: '3 cols ; 1|A|||Item,A,B ; 1|B|||Size,5",\nC,6 ; 0|C|||31,32,33'
            { "Item,Size\nA,\"5\"\"\"\nB,\"\nC,6\"",
              "2 cols ; 1|A|||Item,A,B,C ; 1|B|||Size,5\",\",6\"",
              "2 cols ; 1|Item|||A,B,C ; 1|Size|||5\",\",6\"",
              "2 cols ; 1|A|||Item,A,B,C ; 1|B|||Size,5\",\",6\"",
              "3 cols ; 1|A|||Item,A,B,C ; 1|B|||Size,5\",\",6\" ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Item,A,B,C ; 1|B|||Size,5\",\",6\" ; 0|C|||31,32,33" },
            // not from the 9db7c1e0 build: as 70aa2ac7 gave it (R14K-01)
            { "A\tB\n1\t\"abc\n\"\n2\t3",
              "2 cols ; 0|A|A||1,2 ; 1|B|B||abc,3",
              "2 cols ; 0|A|||1,2 ; 1|B|||abc\n,3",
              "2 cols ; 1|A|||A,1,2 ; 1|B|||B,abc\n,3",
              "3 cols ; 0|A|A||1,2,13 ; 0|B|B||-,3,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||A,1,2 ; 1|B|||B,abc\n,3 ; 0|C|||31,32,33" },
            // not from the 9db7c1e0 build: as 70aa2ac7 gave it (R14K-01)
            { "A,B\n\"x\n\",1\n\"y\n\",2",
              "2 cols ; 1|A|A||x,y ; 0|B|B||1,2",
              "2 cols ; 1|A|||x\n,y\n ; 0|B|||1,2",
              "2 cols ; 1|A|||A,x\n,y\n ; 1|B|||B,1,2",
              "3 cols ; 0|A|A||-,-,13 ; 0|B|B||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||A,x\n,y\n ; 1|B|||B,1,2 ; 0|C|||31,32,33" },
            // not from the 9db7c1e0 build: as 70aa2ac7 gave it (R14K-01)
            { "A\tB\n\"  abc\n  \"\t1\n2\t3",
              "2 cols ; 1|A|A||abc,2 ; 0|B|B||1,3",
              "2 cols ; 1|A|||  abc\n  ,2 ; 0|B|||1,3",
              "2 cols ; 1|A|||A,  abc\n  ,2 ; 1|B|||B,1,3",
              "3 cols ; 0|A|A||-,2,13 ; 0|B|B||1,3,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||A,  abc\n  ,2 ; 1|B|||B,1,3 ; 0|C|||31,32,33" },
            // not from the 9db7c1e0 build: as 70aa2ac7 gave it (R14K-01)
            { "A\tB\r\n\"abc\n\"\t1\r\n2\t3",
              "2 cols ; 1|A|A||abc,2 ; 0|B|B||1,3",
              "2 cols ; 1|A|||abc\n,2 ; 0|B|||1,3",
              "2 cols ; 1|A|||A,abc\n,2 ; 1|B|||B,1,3",
              "3 cols ; 0|A|A||-,2,13 ; 0|B|B||1,3,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||A,abc\n,2 ; 1|B|||B,1,3 ; 0|C|||31,32,33" },
            // not from the 9db7c1e0 build: as 70aa2ac7 gave it (R14K-01)
            { "\"a\",\"b\"\n\"x\n\",\"1\"\n\"y\",\"2\"",
              "2 cols ; 1|A|a||x,y ; 0|B|b||1,2",
              "2 cols ; 1|a|||x\n,y ; 0|b|||1,2",
              "2 cols ; 1|A|||a,x\n,y ; 1|B|||b,1,2",
              "3 cols ; 0|A|a||-,-,13 ; 0|B|b||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||a,x\n,y ; 1|B|||b,1,2 ; 0|C|||31,32,33" },
            // not from the 9db7c1e0 build: as 70aa2ac7 gave it (R14K-01)
            { "x;y\n\"a\n\";1\n\"b\";2",
              "2 cols ; 1|A|x||a,b ; 0|B|y||1,2",
              "2 cols ; 1|x|||a\n,b ; 0|y|||1,2",
              "2 cols ; 1|A|||x,a\n,b ; 1|B|||y,1,2",
              "3 cols ; 0|A|x||-,-,13 ; 0|B|y||1,2,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||x,a\n,b ; 1|B|||y,1,2 ; 0|C|||31,32,33" },
            // not from the 9db7c1e0 build: as 70aa2ac7 gave it (R14K-01)
            { "\"id\",\"list\"\n1,\"a,\nb,\"\n2,\"c\"",
              "2 cols ; 0|A|id||1,2 ; 1|B|list||a,\nb,,c",
              "2 cols ; 0|id|||1,2 ; 1|list|||a,\nb,,c",
              "2 cols ; 1|A|||id,1,2 ; 1|B|||list,a,\nb,,c",
              "3 cols ; 0|A|id||1,2,13 ; 0|B|list||-,-,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||id,1,2 ; 1|B|||list,a,\nb,,c ; 0|C|||31,32,33" },
            // not from the 9db7c1e0 build: as 70aa2ac7 gave it (R14K-01)
            { "Name\r\n5\"\r\n6\"\r\n",
              "1 cols ; 1|A|||Name,5\",6\"",
              "1 cols ; 1|Name|||5\",6\"",
              "1 cols ; 1|A|||Name,5\",6\"",
              "3 cols ; 1|A|||Name,5\",6\" ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Name,5\",6\" ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            // not from the 9db7c1e0 build: as 70aa2ac7 gave it (R14K-01)
            { "Note\n\"a\nb\"\nc",
              "1 cols ; 1|A|||Note,a\nb,c",
              "1 cols ; 1|Note|||a\nb,c",
              "1 cols ; 1|A|||Note,a\nb,c",
              "3 cols ; 1|A|||Note,a\nb,c ; 0|B|||21,22,23 ; 0|C|||31,32,33",
              "3 cols ; 1|A|||Note,a\nb,c ; 0|B|||21,22,23 ; 0|C|||31,32,33" },
            // not from the 9db7c1e0 build: as 70aa2ac7 gave it (R14K-01)
            { "id\tmemo\tv\n1\t\"first\nsecond\n\"\t10\n2\tplain\t20\n3\t\"x\"\t30",
              "3 cols ; 0|A|id||1,2,3 ; 1|B|memo||first\nsecond,plain,x ; 0|C|v||10,20,30",
              "3 cols ; 0|id|||1,2,3 ; 1|memo|||first\nsecond\n,plain,x ; 0|v|||10,20,30",
              "3 cols ; 1|A|||id,1,2,3 ; 1|B|||memo,first\nsecond\n,plain,x ; 1|C|||v,10,20,30",
              "3 cols ; 0|A|id||1,2,3 ; 1|B|memo||first\nsecond,plain,x ; 0|C|v||10,20,30",
              "3 cols ; 1|A|||id,1,2,3 ; 1|B|||memo,first\nsecond\n,plain,x ; 1|C|||v,10,20,30" },
            // not from the 9db7c1e0 build: as 70aa2ac7 gave it (R14K-01)
            { "Sample\tComment\tLoad\nS1\t\"crack at\nedge\n\"\t12.5\nS2\tok\t13.1",
              "3 cols ; 1|A|Sample||S1,S2 ; 1|B|Comment||crack at\nedge,ok ; 0|C|Load||12.5,13.1",
              "3 cols ; 1|Sample|||S1,S2 ; 1|Comment|||crack at\nedge\n,ok ; 0|Load|||12.5,13.1",
              "3 cols ; 1|A|||Sample,S1,S2 ; 1|B|||Comment,crack at\nedge\n,ok ; 1|C|||Load,12.5,13.1",
              "3 cols ; 0|A|Sample||-,-,13 ; 0|B|Comment||-,-,23 ; 0|C|Load||12.5,13.1,33",
              "3 cols ; 1|A|||Sample,S1,S2 ; 1|B|||Comment,crack at\nedge\n,ok ; 1|C|||Load,12.5,13.1" },
            };
            int n = 0;
            for (const Was179 &k : cases) {
                const QString text = QString::fromUtf8(k.text);
                const QString tag = QStringLiteral("R10Q179H%1").arg(n++);
                Table *g = w->newTable(tag + QStringLiteral("g"), 2, 1);
                Table *r = w->newTable(tag + QStringLiteral("r"), 2, 1);
                Table *f = w->newTable(tag + QStringLiteral("f"), 2, 1);
                Table *gv = makeNumbers179(w.win, tag + QStringLiteral("gv"));
                Table *fv = makeNumbers179(w.win, tag + QStringLiteral("fv"));
                CHECK179(g && r && f && gv && fv, "h: worksheets");
                if (!g || !r || !f || !gv || !fv)
                    continue;
                guiPaste179(g, text);
                guiPaste179(gv, text);
                const QJsonObject res = rpc.call(QStringLiteral("table.paste_tsv"),
                                                 QJsonObject { { "table", r->name() },
                                                               { "text", text },
                                                               { "header", true } });
                QCoreApplication::processEvents();
                CHECK179(res.contains(QStringLiteral("result")),
                         "h: table.paste_tsv of '" << k.text << "' failed");
                CHECK179(rpc.pasteTsv(f, text), "h: table.paste_tsv header=false of '" << k.text
                                                                                       << "' failed");
                CHECK179(rpc.pasteTsv(fv, text), "h: table.paste_tsv header=false of '"
                                                         << k.text << "' failed");
                const struct
                {
                    const char *how;
                    Table *t;
                    const char *want;
                } got[] = {
                    { "GUI paste", g, k.gui },
                    { "table.paste_tsv header=true", r, k.rpc },
                    { "table.paste_tsv header=false", f, k.rpcf },
                    { "GUI paste over numbers", gv, k.guiv },
                    { "table.paste_tsv header=false over numbers", fv, k.rpcfv },
                };
                for (const auto &e : got) {
                    const QString have = describe179(e.t);
                    CHECK179(have == QString::fromUtf8(e.want),
                             "h: " << e.how << " of '" << k.text << "' gave '"
                                   << have.toStdString() << "', want '" << e.want << "'");
                }
                for (Table *tmp : { g, r, f, gv, fv }) {
                    tmp->askOnCloseEvent(false);
                    w->closeWindow(tmp);
                }
                QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            }
        }

        // ---- 179i: full-width and no-break spaces split as the ASCII blank -------------------
        {
            const QVector<QVector<double>> want { { 1, 2 }, { 3, 4 } };
            const QString texts[] = {
                QStringLiteral("1") + QChar(0x3000) + QStringLiteral("2\n3") + QChar(0x3000)
                        + QStringLiteral("4"),
                QStringLiteral("1") + QChar(0x00A0) + QStringLiteral("2\n3") + QChar(0x00A0)
                        + QStringLiteral("4"),
                QStringLiteral("1") + QChar(0x3000) + QStringLiteral("  2\n") + QChar(0x3000)
                        + QStringLiteral("3 4"),
            };
            int n = 0;
            for (const QString &text : texts) {
                Table *g = w->newTable(QStringLiteral("R9P179WG%1").arg(n), 2, 1);
                Table *r = w->newTable(QStringLiteral("R9P179WR%1").arg(n), 2, 1);
                ++n;
                CHECK179(g && r, "i: worksheets");
                if (!g || !r)
                    continue;
                g->deselectAll();
                g->setCellsSelected(0, 0, 0, 0, true);
                g->pasteText(text);
                QCoreApplication::processEvents();
                CHECK179(gridIs179(g, want, &why),
                         "i: GUI paste of blank variant " << n << ": " << why);
                CHECK179(rpc.pasteTsv(r, text), "i: table.paste_tsv failed");
                CHECK179(gridIs179(r, want, &why),
                         "i: table.paste_tsv of blank variant " << n << ": " << why);
            }
        }

        // ---- 179j: a date/time column next to a number column --------------------------------
        {
            auto fresh = [](int r) {
                return r < 2 ? src179(r) : old179(r);
            };
            auto check = [&](Table *t, const char *how) {
                std::string why2;
                bool ok = t && t->numCols() == 2
                        && t->column(0)->columnMode() == SciDAVis::ColumnMode::DateTime
                        && t->column(1)->columnMode() == SciDAVis::ColumnMode::Numeric;
                if (!ok)
                    why2 = "columns " + describe179(t).toStdString();
                for (int r = 0; ok && r < 4; ++r) {
                    const double v = r < 2 ? double(5 + r) : double((r + 1) * 10);
                    if (t->column(0)->isInvalid(r) || t->column(0)->dateTimeAt(r) != fresh(r)) {
                        ok = false;
                        why2 = "DT row " + std::to_string(r + 1) + " is " + dt179(t->column(0), r);
                    } else if (t->column(1)->isInvalid(r)
                               || std::abs(t->column(1)->valueAt(r) - v) > 1e-12) {
                        ok = false;
                        why2 = "Val row " + std::to_string(r + 1) + " is '"
                                + t->text(r, 1).toStdString() + "'";
                    }
                }
                CHECK179(ok, "j: " << how << ": " << why2);
            };
            const QString texts[] = {
                QStringLiteral("2026-12-11 10:20:30.000 5\n2026-12-12 10:20:30.000 6"),
                QStringLiteral("2026/12/11 10:20:30 5\n2026/12/12 10:20:30 6"),
            };
            int n = 0;
            for (const QString &text : texts) {
                Table *g = makeDtVal179(w.win, QStringLiteral("R9P179DG%1").arg(n), false);
                Table *r = makeDtVal179(w.win, QStringLiteral("R9P179DR%1").arg(n), false);
                ++n;
                QUndoStack *us = undoOf179(g);
                CHECK179(g && r && us, "j: worksheets");
                if (!g || !r || !us)
                    continue;
                us->clear();
                g->deselectAll();
                g->setCellsSelected(0, 0, 0, 0, true);
                g->pasteText(text);
                QCoreApplication::processEvents();
                check(g, n == 1 ? "GUI paste of '-' dates and numbers"
                                : "GUI paste of '/' dates and numbers");
                CHECK179(us->index() == 1,
                         "j: the paste made " << us->index() << " Undo steps (want 1)");
                us->undo();
                QCoreApplication::processEvents();
                CHECK179(dtValIntact179(g, old179, &why), "j: after Undo: " << why);
                CHECK179(rpc.pasteTsv(r, text), "j: table.paste_tsv failed");
                check(r, n == 1 ? "table.paste_tsv of '-' dates and numbers"
                                : "table.paste_tsv of '/' dates and numbers");
            }
        }

        // ---- 179k: leading and repeated blanks through table.paste_tsv -----------------------
        {
            const QString text = QStringLiteral("  1.0   2.0\n  3.0   4.0\n");
            const QVector<QVector<double>> want { { 1, 2 }, { 3, 4 } };
            Table *g = w->newTable(QStringLiteral("R9P179AlignG"), 2, 1);
            Table *r = w->newTable(QStringLiteral("R9P179AlignR"), 2, 1);
            CHECK179(g && r, "k: worksheets");
            if (g && r) {
                g->deselectAll();
                g->setCellsSelected(0, 0, 0, 0, true);
                g->pasteText(text);
                QCoreApplication::processEvents();
                CHECK179(gridIs179(g, want, &why), "k: GUI paste of aligned columns: " << why);
                CHECK179(rpc.pasteTsv(r, text), "k: table.paste_tsv failed");
                CHECK179(gridIs179(r, want, &why),
                         "k: table.paste_tsv of aligned columns: " << why << " ("
                                 << describe179(r).toStdString() << ")");
            }
        }
    }

    if (g179Failures > 0) {
        std::cerr << "Suite 179 FAILED (" << g179Failures << " checks)" << std::endl;
        return 1;
    }
    std::cout << "Suite 179 PASS" << std::endl;
    return 0;
}
