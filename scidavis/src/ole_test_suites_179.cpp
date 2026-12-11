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
// 179h The R9P-01 inputs give, through the GUI and table.paste_tsv, the columns, types, values,
//      names and units that 9db7c1e0 gave (the strings below were taken from a 9db7c1e0 build).
// 179i "1<U+3000>2\n3<U+3000>4" and the no-break space give two numeric columns (GUI and RPC).
// 179j "2026-12-11 10:20:30.000 5" lines fill the date/time column and the number column next to
//      it (GUI and RPC, '-' and '/' dates); one Undo restores.
// 179k table.paste_tsv of blank-aligned lines with leading blanks ("  1.0   2.0") gives two
//      columns, not empty cells for every extra blank.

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
        };
        for (const Rule179 &k : rules) {
            const QStringList lines = QString::fromUtf8(k.text).split(QLatin1Char('\n'));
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
        };
        for (const Tokens179 &k : tokens) {
            const QStringList got = Table::splitPastedLineAtBlanks(QString::fromUtf8(k.line));
            CHECK179(got == k.cells,
                     "a: '" << k.line << "' gave the cells '"
                            << got.join(QStringLiteral("|")).toStdString() << "'");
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

        // ---- 179h: the R9P-01 inputs paste as they did before R8X-02 -------------------------
        {
            struct Was179
            {
                const char *text;
                const char *gui; // describe179() after the GUI paste, from a 9db7c1e0 build
                const char *rpc; // the same after table.paste_tsv (header read at row 0)
            };
            const Was179 cases[] = {
                { "Time Stress\ns MPa\n0 1.2",
                  "2 cols ; 0|A|Time|s|0 ; 0|B|Stress|MPa|1.2",
                  "2 cols ; 0|Time|Time|s|0 ; 0|Stress|Stress|MPa|1.2" },
                { "Strain (%) Stress (MPa)\n0.1 100",
                  "4 cols ; 0|A|Strain||0.1 ; 0|B|(%)||100 ; 0|C|Stress|| ; 0|D|(MPa)||",
                  "4 cols ; 0|Strain|||0.1 ; 0|(%)|||100 ; 0|Stress||| ; 0|(MPa)|||" },
                { "A 1.2 3.4\nB 5.6 7.8",
                  "3 cols ; 1|A|||A,B ; 0|B|||1.2,5.6 ; 0|C|||3.4,7.8",
                  "3 cols ; 1|A|||B ; 0|1.2|||5.6 ; 0|3.4|||7.8" },
                // 9db7c1e0's table.paste_tsv kept any single line as one cell ("1|1 2 A"); the
                // shared rule splits it as the GUI paste did, and paste_tsv at row 0 reads the
                // one line as the header
                { "1 2 A", "3 cols ; 0|A|||1 ; 0|B|||2 ; 1|C|||A",
                  "3 cols ; 0|1||| ; 0|2||| ; 0|A|||" },
                { "1 2\n3 4\n5 x",
                  "2 cols ; 0|A|||1,3,5 ; 1|B|||2,4,x",
                  "2 cols ; 0|1|||3,5 ; 1|2|||4,x" },
                { "x y\n1 2 3",
                  "3 cols ; 0|A|x||1 ; 0|B|y||2 ; 0|C|||3",
                  "3 cols ; 0|x|||1 ; 0|y|||2 ; 0|3|||3" },
                { "Stress\n1 2",
                  "2 cols ; 0|A|Stress||1 ; 0|B|||2",
                  "2 cols ; 0|Stress|||1 ; 0|2|||2" },
                { "Stress\n1 2\n3 4",
                  "2 cols ; 0|A|Stress||1,3 ; 0|B|||2,4",
                  "2 cols ; 0|Stress|||1,3 ; 0|2|||2,4" },
                { "Time Stress\n0 1.2\n1 2.3",
                  "2 cols ; 0|A|Time||0,1 ; 0|B|Stress||1.2,2.3",
                  "2 cols ; 0|Time|||0,1 ; 0|Stress|||1.2,2.3" },
                { "1 2 3\n4 5 6",
                  "3 cols ; 0|A|||1,4 ; 0|B|||2,5 ; 0|C|||3,6",
                  "3 cols ; 0|1|||4 ; 0|2|||5 ; 0|3|||6" },
            };
            int n = 0;
            for (const Was179 &k : cases) {
                const QString text = QString::fromUtf8(k.text);
                Table *g = w->newTable(QStringLiteral("R9P179G%1").arg(n), 2, 1);
                Table *r = w->newTable(QStringLiteral("R9P179R%1").arg(n), 2, 1);
                ++n;
                CHECK179(g && r, "h: worksheets");
                if (!g || !r)
                    continue;
                g->deselectAll();
                g->setCellsSelected(0, 0, 0, 0, true);
                g->pasteText(text);
                QCoreApplication::processEvents();
                const QJsonObject res = rpc.call(QStringLiteral("table.paste_tsv"),
                                                 QJsonObject { { "table", r->name() },
                                                               { "text", text } });
                QCoreApplication::processEvents();
                CHECK179(res.contains(QStringLiteral("result")),
                         "h: table.paste_tsv of '" << k.text << "' failed");
                const QString gotGui = describe179(g);
                const QString gotRpc = describe179(r);
                CHECK179(gotGui == QString::fromUtf8(k.gui),
                         "h: GUI paste of '" << k.text << "' gave '" << gotGui.toStdString()
                                             << "', before R8X-02 '" << k.gui << "'");
                CHECK179(gotRpc == QString::fromUtf8(k.rpc),
                         "h: table.paste_tsv of '" << k.text << "' gave '"
                                                   << gotRpc.toStdString()
                                                   << "', before R8X-02 '" << k.rpc << "'");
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
