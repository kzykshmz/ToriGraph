#include "ole_test_common.h"
#include "future/core/datatypes/Double2StringFilter.h"
#include "future/matrix/future_Matrix.h"
#include "future/table/future_Table.h"

#include <QClipboard>
#include <QKeyEvent>
#include <QMimeData>
#include <QTableView>
#include <QThread>
#include <QUndoStack>

#include <algorithm>
#include <cmath>
#include <iostream>

// =============================================================================
// Suite 120: worksheet / matrix clipboard and keyboard with the data Windows really delivers
//   120a full-width digits from Japanese Excel ("１２３", "－６", "４．５") and Fortran exponents
//        ("1.0D+00") paste as numbers (table and matrix), as the text import reads them; an
//        overflowing number ("1e400") is a missing value and does not make row 0 a header
//   120b an unterminated leading quote ("abc, copied by Excel as it is) no longer merges all the
//        following rows into one record; quoted multi-line Excel cells still work
//   120c copying a decimal-format ('f') column / matrix keeps small values (1.2e-20 was "0.000...")
//   120d pasting values into formula cells replaces their row formulas (as typing does), so a
//        recalculation no longer overwrites the pasted values; one Undo restores the formulas
//   120e Ctrl+V / Ctrl+X / Delete on the worksheet view: Excel TSV (CRLF, trailing CRLF, #N/A),
//        HTML-only clipboard, column/row growth and single-step Undo
//   120f full-width digits typed into a worksheet / matrix cell (Japanese IME) are numbers
// =============================================================================

namespace {

int g120Failures = 0;

#define CHECK120(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] " << msg << " (line " << __LINE__ << ")" << std::endl;            \
            ++g120Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractiveGuard120
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractiveGuard120()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractiveGuard120()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

//! Saves the system clipboard on entry and puts it back on exit.
struct ClipboardGuard120
{
    QMimeData *saved = nullptr;
    bool wasEmpty = true;
    ClipboardGuard120()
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
    ~ClipboardGuard120()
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
};

//! Puts text on the clipboard; retries while another process holds the clipboard open.
bool setClipboardText120(const QString &text)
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

//! Runs a copy action and returns the clipboard text (retried like setClipboardText120).
//! \a repeatAction false is for actions that change the worksheet (Ctrl+X): sending them again
//! would cut the already emptied cells, so the clipboard is only read again, not the action sent.
template<typename F>
QString copyToText120(F copyAction, bool repeatAction = true)
{
    const QString sentinel = QStringLiteral("__sentinel120__");
    setClipboardText120(sentinel);
    copyAction();
    for (int attempt = 0; attempt < 20; ++attempt) {
        if (attempt > 0 && repeatAction) {
            setClipboardText120(sentinel);
            copyAction();
        }
        QCoreApplication::processEvents();
        const QString text = QApplication::clipboard()->text();
        if (!text.isEmpty() && text != sentinel)
            return text;
        QThread::msleep(100);
    }
    return QString();
}

//! Accepts ShortcutOverride on the worksheet view, so that the key press itself reaches the
//! view (Table::eventFilter) instead of a menu shortcut of some other window.
//! A key sent to a widget still goes through Qt's shortcut map first, and the map resolves
//! window shortcuts against the focus window. In a full single-process run the harness window
//! of the earlier suites is visible and focused, so its Edit actions (Ctrl+V / Ctrl+X / Delete)
//! took the key and acted on that window's own active worksheet. In the app the worksheet's own
//! window is the focused one and its shortcut reaches the same worksheet, so this is only a
//! test precondition.
struct NoForeignShortcut120 : QObject
{
    bool eventFilter(QObject *, QEvent *e) override
    {
        if (e->type() == QEvent::ShortcutOverride) {
            e->accept();
            return true;
        }
        return false;
    }
};

void sendKey120(QWidget *target, Qt::Key key, Qt::KeyboardModifiers mods)
{
    NoForeignShortcut120 noShortcut;
    target->installEventFilter(&noShortcut);
    QKeyEvent ev(QEvent::KeyPress, key, mods);
    QApplication::sendEvent(target, &ev);
    target->removeEventFilter(&noShortcut);
}

void sendCtrlKey120(QWidget *target, Qt::Key key)
{
    sendKey120(target, key, Qt::ControlModifier);
}

bool near120(double a, double b)
{
    return std::fabs(a - b) <= 1e-12 * std::max(1.0, std::fabs(b));
}

QString dumpTable120(Table *t)
{
    QString s;
    for (int c = 0; c < t->numCols(); ++c)
        s += QStringLiteral("[c%1 mode %2] ").arg(c).arg(int(t->column(c)->columnMode()));
    s += QStringLiteral(" rows=%1\n").arg(t->numRows());
    for (int r = 0; r < t->numRows(); ++r) {
        QStringList cells;
        for (int c = 0; c < t->numCols(); ++c) {
            Column *col = t->column(c);
            if (r >= col->rowCount() || col->isInvalid(r))
                cells << QStringLiteral("~");
            else if (col->columnMode() == SciDAVis::ColumnMode::Numeric)
                cells << QString::number(col->valueAt(r), 'g', 17);
            else
                cells << QStringLiteral("'") + col->asStringColumn()->textAt(r) + QStringLiteral("'");
        }
        s += cells.join(QStringLiteral(" | ")) + QStringLiteral("\n");
    }
    return s;
}

} // namespace

int runSuite120WorksheetClipboardAndKeys(ApplicationWindow * /*mw*/)
{
    g120Failures = 0;
    NonInteractiveGuard120 guard;
    ClipboardGuard120 clipGuard;

    ApplicationWindow *w = new ApplicationWindow();
    w->applyUserSettings();

    // =========================================================================
    // 120a: full-width digits, Fortran exponents, overflow
    // =========================================================================
    {
        Table *t = w->newTable(QStringLiteral("FullWidth120"), 3, 2);
        t->setCellsSelected(0, 0, 0, 0, true);
        CHECK120(t->pasteText(QString::fromUtf8("１２３\t４．５\r\n－６\t７\r\n")),
                 "120a: pasteText full-width failed");
        CHECK120(t->column(0)->columnMode() == SciDAVis::ColumnMode::Numeric
                         && t->column(1)->columnMode() == SciDAVis::ColumnMode::Numeric
                         && near120(t->cell(0, 0), 123.0) && near120(t->cell(0, 1), 4.5)
                         && near120(t->cell(1, 0), -6.0) && near120(t->cell(1, 1), 7.0),
                 "120a: full-width Excel digits were not pasted as numbers:\n"
                         << dumpTable120(t).toStdString());

        Table *tf = w->newTable(QStringLiteral("Fortran120"), 3, 2);
        tf->setCellsSelected(0, 0, 0, 0, true);
        CHECK120(tf->pasteText(QStringLiteral("1.0D+00\t1e400\r\n2.5d-3\t3\r\n")),
                 "120a: pasteText Fortran failed");
        CHECK120(tf->column(0)->columnMode() == SciDAVis::ColumnMode::Numeric
                         && tf->column(0)->longName().isEmpty() && near120(tf->cell(0, 0), 1.0)
                         && near120(tf->cell(1, 0), 2.5e-3) && tf->column(1)->isInvalid(0)
                         && near120(tf->cell(1, 1), 3.0),
                 "120a: the '1.0D+00' / '1e400' row was lost as a header or read as text:\n"
                         << dumpTable120(tf).toStdString());

        Matrix *m = w->newMatrix(QStringLiteral("FullWidthM120"), 2, 2);
        m->setCellsSelected(0, 0, 0, 0);
        CHECK120(setClipboardText120(QString::fromUtf8("１\t２．５\r\n1.0D+01\t4\r\n")),
                 "120a: could not set the clipboard");
        m->pasteSelection();
        CHECK120(near120(m->cell(0, 0), 1.0) && near120(m->cell(0, 1), 2.5)
                         && near120(m->cell(1, 0), 10.0) && near120(m->cell(1, 1), 4.0),
                 "120a: matrix paste turned full-width / Fortran numbers into 0: "
                         << m->cell(0, 0) << " " << m->cell(0, 1) << " " << m->cell(1, 0));
    }

    // =========================================================================
    // 120b: unterminated leading quote, quoted multi-line cell
    // =========================================================================
    {
        Table *t = w->newTable(QStringLiteral("OpenQuote120"), 3, 2);
        t->setCellsSelected(0, 0, 0, 0, true);
        CHECK120(t->pasteText(QStringLiteral("\"abc\t1\r\nx\t2\r\ny\t3\r\n")),
                 "120b: pasteText open quote failed");
        CHECK120(t->numCols() == 2 && t->numRows() == 3 && t->text(0, 0) == QStringLiteral("\"abc")
                         && t->text(2, 0) == QStringLiteral("y") && near120(t->cell(0, 1), 1.0)
                         && near120(t->cell(2, 1), 3.0),
                 "120b: an unterminated quote merged the following rows into one record:\n"
                         << dumpTable120(t).toStdString());

        Table *tq = w->newTable(QStringLiteral("QuotedCell120"), 2, 2);
        tq->setCellsSelected(0, 0, 0, 0, true);
        CHECK120(tq->pasteText(QStringLiteral("\"line1\nline2\"\t1\r\n\"say \"\"hi\"\"\"\t2\r\n")),
                 "120b: pasteText quoted cell failed");
        CHECK120(tq->numRows() == 2 && tq->text(0, 0) == QStringLiteral("line1\nline2")
                         && tq->text(1, 0) == QStringLiteral("say \"hi\"")
                         && near120(tq->cell(1, 1), 2.0),
                 "120b: quoted Excel cells (line break, doubled quotes) were not read:\n"
                         << dumpTable120(tq).toStdString());
    }

    // =========================================================================
    // 120c: copying a decimal-format column / matrix keeps small values
    // =========================================================================
    {
        Table *t = w->newTable(QStringLiteral("CopyF120"), 3, 1);
        Column *c0 = t->column(0);
        c0->setValueAt(0, 1.234567e-20);
        c0->setValueAt(1, 1.0 / 3.0);
        c0->setValueAt(2, -1.5e20);
        static_cast<Double2StringFilter *>(c0->outputFilter())->setNumericFormat('f');
        static_cast<Double2StringFilter *>(c0->outputFilter())->setNumDigits(2);
        t->deselectAll();
        t->setCellsSelected(0, 0, 2, 0, true);
        const QString clip = copyToText120([t]() { t->copySelection(); });
        const QStringList lines = clip.split(QLatin1Char('\n'));
        double v0 = 0.0, v2 = 0.0;
        bool ok0 = false, ok2 = false;
        if (lines.size() == 3) {
            v0 = QLocale().toDouble(lines.at(0), &ok0);
            v2 = QLocale().toDouble(lines.at(2), &ok2);
        }
        CHECK120(ok0 && ok2 && std::fabs(v0 - 1.234567e-20) < 1e-30 && near120(v2, -1.5e20),
                 "120c: copying a decimal-format column lost small values: '" << clip.toStdString()
                                                                               << "'");

        const QString hdrClip = copyToText120([t]() { t->copySelectionWithHeaders(); });
        CHECK120(hdrClip.contains(QStringLiteral("e-20")),
                 "120c: copy with headers lost small values: '" << hdrClip.toStdString() << "'");

        Matrix *m = w->newMatrix(QStringLiteral("CopyFM120"), 1, 2);
        m->d_future_matrix->setNumericFormat('f');
        m->setCell(0, 0, 2.5e-18);
        m->setCell(0, 1, 7.0);
        m->setCellsSelected(0, 0, 0, 1);
        const QString mclip = copyToText120([m]() { m->copySelection(); });
        const QStringList mcells = mclip.split(QLatin1Char('\t'));
        bool okm = false;
        const double mv = mcells.size() == 2 ? QLocale().toDouble(mcells.at(0), &okm) : 0.0;
        CHECK120(okm && std::fabs(mv - 2.5e-18) < 1e-28,
                 "120c: copying a decimal-format matrix lost small values: '"
                         << mclip.toStdString() << "'");
    }

    // =========================================================================
    // 120d: pasting into formula cells
    // =========================================================================
    {
        Table *t = w->newTable(QStringLiteral("FormulaPaste120"), 3, 2);
        for (int r = 0; r < 3; ++r)
            t->column(0)->setValueAt(r, r + 1.0);
        const QString fx = QStringLiteral("col(\"1\")*2");
        t->column(1)->setFormula(Interval<int>(0, 2), fx);
        t->recalculate();
        CHECK120(near120(t->cell(0, 1), 2.0) && near120(t->cell(2, 1), 6.0), "120d: formula setup");
        QUndoStack *us = t->d_future_table->undoStack();
        t->deselectAll();
        t->setCellsSelected(0, 1, 0, 1, true);
        CHECK120(t->pasteText(QStringLiteral("100\r\n")), "120d: pasteText into a formula cell failed");
        CHECK120(near120(t->cell(0, 1), 100.0) && t->column(1)->formula(0).isEmpty()
                         && t->column(1)->formula(1) == fx,
                 "120d: the pasted cell kept its row formula: '"
                         << t->column(1)->formula(0).toStdString() << "'");
        us->undo();
        CHECK120(near120(t->cell(0, 1), 2.0) && t->column(1)->formula(0) == fx,
                 "120d: one Undo did not restore the formula cell:\n" << dumpTable120(t).toStdString());
        us->redo();
        t->column(0)->setValueAt(0, 7.0);
        QCoreApplication::processEvents();
        t->recalculate();
        CHECK120(near120(t->cell(0, 1), 100.0) && near120(t->cell(1, 1), 4.0),
                 "120d: a recalculation overwrote the pasted value:\n" << dumpTable120(t).toStdString());

        // one value pasted into a multi-cell selection of formula cells
        t->deselectAll();
        t->setCellsSelected(1, 1, 2, 1, true);
        CHECK120(t->pasteText(QStringLiteral("5")), "120d: scalar paste failed");
        t->recalculate();
        CHECK120(near120(t->cell(1, 1), 5.0) && near120(t->cell(2, 1), 5.0)
                         && t->column(1)->formula(2).isEmpty(),
                 "120d: a scalar pasted into formula cells was overwritten:\n"
                         << dumpTable120(t).toStdString());
    }

    // =========================================================================
    // 120e: keys on the worksheet view
    // =========================================================================
    {
        Table *t = w->newTable(QStringLiteral("Keys120"), 2, 2);
        for (int r = 0; r < 2; ++r) {
            t->column(0)->setValueAt(r, r + 1.0);
            t->column(1)->setValueAt(r, 10.0 * (r + 1));
        }
        QWidget *view = t->findChild<QTableView *>();
        CHECK120(view != nullptr, "120e: worksheet view not found");
        QUndoStack *us = t->d_future_table->undoStack();
        if (view) {
            auto *html = new QMimeData;
            html->setHtml(QStringLiteral("<table><tr><td>9</td></tr></table>"));
            QApplication::clipboard()->setMimeData(html);
            QCoreApplication::processEvents();
            t->deselectAll();
            t->setCellsSelected(0, 0, 0, 0, true);
            sendCtrlKey120(view, Qt::Key_V);
            CHECK120(near120(t->cell(0, 0), 1.0) && t->numRows() == 2,
                     "120e: an HTML-only clipboard changed the worksheet");

            // Excel TSV at (1,1): grows to 3 columns x 4 rows; #N/A -> empty; one Undo
            CHECK120(setClipboardText120(QString::fromUtf8("5\t６\r\n#N/A\t8\r\n9\t10\r\n")),
                     "120e: could not set the clipboard");
            t->deselectAll();
            t->setCellsSelected(1, 1, 1, 1, true);
            sendCtrlKey120(view, Qt::Key_V);
            CHECK120(t->numCols() == 3 && t->numRows() == 4 && near120(t->cell(1, 1), 5.0)
                             && near120(t->cell(1, 2), 6.0) && t->column(1)->isInvalid(2)
                             && near120(t->cell(3, 2), 10.0) && near120(t->cell(1, 0), 2.0),
                     "120e: Ctrl+V of Excel TSV:\n" << dumpTable120(t).toStdString());
            us->undo();
            CHECK120(t->numCols() == 2 && t->numRows() == 2 && near120(t->cell(1, 1), 20.0),
                     "120e: one Undo did not restore the worksheet:\n" << dumpTable120(t).toStdString());

            // Ctrl+X copies and clears; one Undo restores
            t->deselectAll();
            t->setCellsSelected(0, 0, 1, 0, true);
            const QString cut = copyToText120([view]() { sendCtrlKey120(view, Qt::Key_X); }, false);
            CHECK120(cut == QStringLiteral("1\n2") && t->column(0)->isInvalid(0)
                             && t->column(0)->isInvalid(1),
                     "120e: Ctrl+X: '" << cut.toStdString() << "'\n" << dumpTable120(t).toStdString());
            us->undo();
            CHECK120(near120(t->cell(0, 0), 1.0) && near120(t->cell(1, 0), 2.0),
                     "120e: Undo after Ctrl+X did not restore the cells");

            // Delete clears the selection; one Undo restores
            t->deselectAll();
            t->setCellsSelected(0, 1, 1, 1, true);
            sendKey120(view, Qt::Key_Delete, Qt::NoModifier);
            CHECK120(t->column(1)->isInvalid(0) && t->column(1)->isInvalid(1), "120e: Delete");
            us->undo();
            CHECK120(near120(t->cell(0, 1), 10.0) && near120(t->cell(1, 1), 20.0),
                     "120e: Undo after Delete did not restore the cells");
        }
    }

    // =========================================================================
    // 120f: full-width digits typed into a cell (Japanese IME) are numbers
    // =========================================================================
    {
        Table *t = w->newTable(QStringLiteral("TypeFW120"), 3, 1);
        t->column(0)->setValueAt(0, 1.0);
        t->column(0)->setValueAt(1, 2.0);
        QTableView *view = t->findChild<QTableView *>();
        CHECK120(view && view->model(), "120f: worksheet view not found");
        if (view && view->model()) {
            view->model()->setData(view->model()->index(2, 0), QString::fromUtf8("－４．５"),
                                   Qt::EditRole);
            CHECK120(t->column(0)->columnMode() == SciDAVis::ColumnMode::Numeric
                             && !t->column(0)->isInvalid(2) && near120(t->cell(2, 0), -4.5),
                     "120f: a full-width number typed into a cell was dropped:\n"
                             << dumpTable120(t).toStdString());
        }

        Matrix *m = w->newMatrix(QStringLiteral("TypeFWM120"), 1, 1);
        QTableView *mview = m->findChild<QTableView *>();
        CHECK120(mview && mview->model(), "120f: matrix view not found");
        if (mview && mview->model()) {
            mview->model()->setData(mview->model()->index(0, 0), QString::fromUtf8("１２３"),
                                    Qt::EditRole);
            CHECK120(near120(m->cell(0, 0), 123.0),
                     "120f: a full-width number typed into a matrix cell: " << m->cell(0, 0));
        }

        // Origin-style Long Name / Units rows: promoted to headers, one Undo removes them again
        Table *th = w->newTable(QStringLiteral("Header120"), 2, 2);
        th->setCellsSelected(0, 0, 0, 0, true);
        CHECK120(th->pasteText(QStringLiteral("Strain\tStress\r\n%\tMPa\r\n0.1\t100\r\n0.2\t200\r\n")),
                 "120f: header paste failed");
        CHECK120(th->column(1)->longName() == QStringLiteral("Stress")
                         && th->column(1)->units() == QStringLiteral("MPa")
                         && near120(th->cell(1, 1), 200.0),
                 "120f: Long Name / Units rows were not promoted:\n" << dumpTable120(th).toStdString());
        th->d_future_table->undoStack()->undo();
        CHECK120(th->column(1)->longName().isEmpty() && th->column(1)->units().isEmpty()
                         && th->column(1)->isInvalid(0),
                 "120f: one Undo left the pasted headers / values behind");
    }

    w->savedProject();
    w->setOleEmbeddedMode(true);
    delete w;

    if (g120Failures == 0)
        std::cout << "[PASS] Suite 120 worksheet / matrix clipboard and keys passed" << std::endl;
    return g120Failures == 0 ? 0 : 1;
}
