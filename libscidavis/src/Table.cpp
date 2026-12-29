/***************************************************************************
    File                 : Table.cpp
    Project              : SciDAVis
    Description          : Table worksheet class
    --------------------------------------------------------------------
    Copyright            : (C) 2006-2009 Tilman Benkert (thzs*gmx.net)
    Copyright            : (C) 2006-2009 Knut Franke (knut.franke*gmx.de)
    Copyright            : (C) 2006-2007 Ion Vasilief (ion_vasilief*yahoo.fr)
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
#include "Table.h"
#include "SheetPrinter.h"
#include "ApplicationWindow.h"
#include "MultiLayer.h"
#include "Graph.h"
#include "PlotCurve.h"
#include "core/Project.h"
#include "core/column/Column.h"
#include "lib/Interval.h"
#include "table/TableModel.h"
#include "core/datatypes/Double2StringFilter.h"
#include "core/datatypes/String2DoubleFilter.h"
#include "core/datatypes/DateTime2StringFilter.h"
#include "core/datatypes/Double2DateTimeFilter.h"
#include "table/AsciiTableImportFilter.h"
#include "table/TableDoubleHeaderView.h"
#include "XlsxImport.h"
#include "ScriptEdit.h"
#include "SafeModalDialog.h"

#include <QMessageBox>
#include <QDir>
#include <QFileInfo>
#include <QItemSelectionModel>
#include <QAbstractItemView>
#include <QSet>
#include <QPair>
#include <algorithm>
#include <QDateTime>
#include <QTextStream>
#include <QTextCodec>
#include <QClipboard>
#include <QMimeData>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QApplication>
#include <QPainter>
#include <QEvent>
#include <QCloseEvent>
#include <QLayout>
#include <QLocale>
#include <QShortcut>
#include <QProgressDialog>
#include <QFile>
#include <QTemporaryFile>
#include <QSaveFile>
#include <QDialog>
#include <QFormLayout>
#include <QDialogButtonBox>
#include <QPlainTextEdit>
#include <QCheckBox>
#include <QGroupBox>
#include <QToolButton>
#include <QTextCursor>
#include <QUndoStack>
#include <QRegularExpression>
#include "CopiedCells.h"
#include "MuParserScript.h"
#include "Script.h"
#include "I18nJapanese.h"
#include <mutex>
#include <optional>
#include <QScopedValueRollback>
#include <QStatusBar>
#include <QVBoxLayout>
#include <QPushButton>
#include <QLabel>
#include <QLineEdit>
#include <memory>
#include <vector>
#include <cmath>
#include <iostream>
using namespace std;

namespace {
QString stripLeadingFormulaEquals(const QString &raw)
{
    QString s = raw.trimmed();
    if (s.startsWith(QLatin1Char('=')))
        s = s.mid(1).trimmed();
    return s;
}

bool isGroupedNumberTokenGlobal(const QString &tok)
{
    static const QRegularExpression kGroupedNumberRx(
            QStringLiteral("^[+-]?\\d{1,3}(?:,\\d{3})+(?:\\.\\d+)?(?:[eE][+-]?\\d+)?$"));
    return kGroupedNumberRx.match(tok).hasMatch();
}

bool parseTableDoubleToken(const QString &s, double &outVal, bool decimalComma = false)
{
    return AsciiTableImportFilter::parseCellNumber(s.trimmed(), outVal, decimalComma);
}

// Lines of numbers with decimal commas under a locale that uses them ("1,5\n2,5",
// "Kraft\n1,5 2,5"): the ',' does not separate columns. A header with a ',' ("x,y") does.
bool isDecimalCommaLines(const QStringList &lines)
{
    QLocale loc;
    if (loc.decimalPoint() != QLatin1Char(','))
        return false;
    loc.setNumberOptions(QLocale::RejectGroupSeparator);
    static const QRegularExpression blanks(QStringLiteral("\\s+"));
    bool anyData = false, anyComma = false;
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        bool numbers = true;
        for (const QString &tok : line.split(blanks)) {
            bool ok = false;
            loc.toDouble(tok, &ok);
            numbers = numbers && (ok || AsciiTableImportFilter::isMissingDataToken(tok));
        }
        if (numbers)
            anyComma = anyComma || line.contains(QLatin1Char(','));
        else if (anyData || line.contains(QLatin1Char(',')))
            return false;
        anyData = anyData || numbers;
    }
    return anyComma;
}
} // namespace

namespace {
// A date as the date/time columns write it or read it (String2DateTimeFilter::date_formats):
// "2026-12-11", "2026/12/11", "11.12.2026", "12/11/26".
const QRegularExpression &pastedDateRx()
{
    static const QRegularExpression rx(QStringLiteral(
            "^(?:\\d{4}[-/.]\\d{1,2}[-/.]\\d{1,2}|\\d{1,2}[-/.]\\d{1,2}[-/.](?:\\d{4}|\\d{2}))$"));
    return rx;
}

// A clock time: "10:20", "10:20:30", "10:20:30.000", "10:20:30,5", "10:20:30:000".
const QRegularExpression &pastedTimeRx()
{
    static const QRegularExpression rx(
            QStringLiteral("^\\d{1,2}:\\d{2}(?::\\d{2}(?:[.,:]\\d+)?)?$"));
    return rx;
}

// A date, a clock time, or a date and a time joined by splitPastedLineAtBlanks().
bool isPastedDateOrTimeToken(const QString &tok)
{
    const int blank = tok.indexOf(QLatin1Char(' '));
    return pastedDateRx().match(blank < 0 ? tok : tok.left(blank)).hasMatch()
            || pastedTimeRx().match(tok).hasMatch();
}

// A number (read as the paste reads numbers: decimal commas, full-width digits, Fortran
// exponents) or a date/time: the data of a pasted table, as opposed to words. Missing-value
// tokens ("--", "NaN" written as a word aside) are not counted: "hello - world" is a sentence.
bool isPastedDataToken(QString tok)
{
    if (tok.size() >= 2 && tok.startsWith(QLatin1Char('"')) && tok.endsWith(QLatin1Char('"')))
        tok = tok.mid(1, tok.size() - 2).trimmed();
    if (tok.isEmpty())
        return false;
    if (isPastedDateOrTimeToken(tok))
        return true;
    double v = 0.0;
    return parseTableDoubleToken(tok, v);
}

// pastedQuoteOpensCell() for text split at its blanks (no tab, ',' or ';' outside quotes): the
// rule of R11V-02 and R12Z-01, kept as it was.
bool pastedQuoteOpensBlankCell(const QString &s, int i)
{
    const int n = s.size();
    const QChar next = s.at(i + 1);
    auto isBreak = [](QChar c) { return c == QLatin1Char('\n') || c == QLatin1Char('\r'); };
    auto isSep = [](QChar c) {
        return c == QLatin1Char('\t') || c == QLatin1Char(',') || c == QLatin1Char(';');
    };
    // a tab (the separator): the ditto mark ("x\ty\n1\t2\n\"\t3")
    if (next == QLatin1Char('\t'))
        return false;
    if (next.isSpace()) {
        // A blank or a line break: the ditto mark ("A 1\n\" 2\n\" 3", "\" 1 \" 2"), unless a
        // closing quote follows that ends a cell: a quoted cell that starts with a blank, as
        // R's write.csv and LibreOffice write it ("\" a, b\",1", "\" a\"\t1", "\" a b\" 1",
        // "A\t\" \"\nB\t1"), read as in 9db7c1e0 (R12Z-01). The closing quote is followed by a
        // separator, the end of the line or of the text, or a blank after a character that is
        // not one ("\" 1 \" 2" and "\" 2 \"" in blank-separated lines stay ditto marks).
        // Over line breaks (an Excel cell of several lines that starts with a blank or a line
        // break, "\" indented\nline2\"\t1", "\"\nline2\"\t1") only in tab-separated text: no tab
        // inside, the closing quote after a character other than a line break, a tab after it
        // (or the end of the line when a tab is before the opening quote). A ditto mark that a
        // line break follows ("1\t\"\n2\t\"", "Name\nA\n\"\n\"\nB") is not joined to the next.
        const bool sepBefore = i > 0 && isSep(s.at(i - 1));
        bool crossed = false;
        for (int p = i + 1; p < n; ++p) {
            const QChar c = s.at(p);
            if (isBreak(c)) {
                crossed = true;
                continue;
            }
            // a tab inside: the '"' is the ditto mark of a tab-separated line ("\" \t2")
            if (c == QLatin1Char('\t'))
                return false;
            if (c != QLatin1Char('"'))
                continue;
            if (p + 1 < n && s.at(p + 1) == QLatin1Char('"')) {
                ++p;
                continue;
            }
            const QChar prev = s.at(p - 1);
            const bool atEnd = p + 1 == n || isBreak(s.at(p + 1));
            if (crossed) {
                if (isBreak(prev))
                    return false;
                return (p + 1 < n && s.at(p + 1) == QLatin1Char('\t'))
                        || (atEnd && i > 0 && s.at(i - 1) == QLatin1Char('\t'));
            }
            if (p + 1 < n && isSep(s.at(p + 1)))
                return true;
            if (atEnd)
                return !prev.isSpace() || sepBefore;
            return s.at(p + 1).isSpace() && !prev.isSpace();
        }
        return false;
    }
    if (next != QLatin1Char(',') && next != QLatin1Char(';'))
        return true;
    // ',' or ';': the ditto mark in a CSV ("A,1\n\",2\n\",3"), unless the quote closes on the
    // same line before a separator, a blank or the end: a quoted ',' ("x,\",\",y")
    for (int p = i + 1; p < n; ++p) {
        const QChar c = s.at(p);
        if (c == QLatin1Char('\n') || c == QLatin1Char('\r'))
            return false;
        if (c != QLatin1Char('"'))
            continue;
        if (p + 1 < n && s.at(p + 1) == QLatin1Char('"')) {
            ++p;
            continue;
        }
        return p + 1 == n || s.at(p + 1).isSpace() || s.at(p + 1) == QLatin1Char(',')
                || s.at(p + 1) == QLatin1Char(';');
    }
    return false;
}
} // namespace

bool Table::pastedQuoteOpensCell(const QString &s, int i, QChar sep)
{
    const int n = s.size();
    if (i + 1 >= n)
        return false;
    if (sep == QLatin1Char(' '))
        return pastedQuoteOpensBlankCell(s, i);
    // Separated text (tab, ',', ';' or another character; a null sep stands for any of tab,
    // ',' and ';' while the separator is looked for) is read as in 9db7c1e0 (RFC 4180): the
    // '"' opens a quoted cell that runs to the next '"' ("" is a quote inside), line breaks
    // included. The '"' is the ditto mark, a value of its own (R11V-02), only
    //  (a) when the separator follows it ("x\ty\n1\t2\n\"\t3", "A,1\n\",2\n\",3"); after ','
    //      or ';' not when the quote closes on the same line: a quoted separator ("x,\",\",y");
    //  (b) when no closing quote ends a cell after it. The closing quote is the first '"'
    //      after it (not ""); it ends a cell when blanks and then a separator (tab, ',' or ';'
    //      as in 9db7c1e0, or the separator of the text), a line break or the end of the text
    //      follow it. When only blanks follow the '"' up to the end of its line or to a
    //      separator, a closing quote at the start of a line or, over a line break, right after
    //      a separator starts a cell of a later line, and so does one that a separator on a
    //      later line comes before and no separator follows ("1\t\"\n2\t\"",
    //      "x\ty\n\"\n\"\t3", "B\t\"\nC\t6\"" are ditto marks; R14K-01, R14K-02). While the
    //      separator is looked for, a blank after the closing quote also ends the cell (the
    //      text may be split at its blanks: "\"a, b\" 1").
    // Cells that start with a blank or a line break (R's write.csv, LibreOffice, Excel cells of
    // several lines: "1,\" a\nb\",2", "1;\"\nx\";2", "1\t\" a\tb\"\t2") are quoted cells again,
    // as in 9db7c1e0 (R12Z-01, R13Y-01, R13Y-02).
    auto isBreak = [](QChar c) { return c == QLatin1Char('\n') || c == QLatin1Char('\r'); };
    auto isAnySep = [](QChar c) {
        return c == QLatin1Char('\t') || c == QLatin1Char(',') || c == QLatin1Char(';');
    };
    auto isSep = [sep, isAnySep](QChar c) { return sep.isNull() ? isAnySep(c) : c == sep; };
    const QChar next = s.at(i + 1);
    const bool sepNext = isSep(next);
    if (sepNext && next == QLatin1Char('\t'))
        return false; // (a)
    // Whether the '"' is followed by blanks only up to the end of its line or to a separator:
    // a ditto mark that ends its cell ("B\t\"\nC\t6\"", "\" \t2\n\" \t3") rather than a quoted
    // cell that starts with text ("\"abc\n\"\t1", "\"Tottori,\nJapan,\",1"; R14K-01).
    bool blankCell = true;
    for (int p = i + 1; p < n && !isBreak(s.at(p)) && !isSep(s.at(p)); ++p) {
        if (s.at(p) != QLatin1Char(' ')) {
            blankCell = false;
            break;
        }
    }
    bool crossed = false;
    bool sepAfterBreak = false;
    for (int p = i + 1; p < n; ++p) {
        const QChar c = s.at(p);
        if (isBreak(c)) {
            if (sepNext)
                return false; // (a): no quoted separator on the line ("\",3\n")
            crossed = true;
            continue;
        }
        if (crossed && isSep(c))
            sepAfterBreak = true;
        if (c != QLatin1Char('"'))
            continue;
        if (p + 1 < n && s.at(p + 1) == QLatin1Char('"')) {
            ++p;
            continue;
        }
        // (b): the closing quote. At the start of a line or, over a line break, right after a
        // separator it starts a cell of a later line when the '"' ended its cell (the ditto
        // mark: "1\t\"\n2\t\"", "x\ty\n\"\n\"\t3"); after text it closes the cell, whose
        // text ends with a line break (Excel's Alt+Enter, R and LibreOffice: "\"abc\n\"\t1",
        // "\"a\n\n\"\t1", "\"x\n\",1"; R14K-01).
        const QChar prev = s.at(p - 1);
        if (blankCell && (isBreak(prev) || (crossed && isSep(prev))))
            return false;
        int q = p + 1;
        while (q < n && s.at(q) == QLatin1Char(' '))
            ++q;
        // A separator on a later line before it, and no separator after it: the ditto mark,
        // and the quote is an inch mark at the end of a later line ("B\t\"\nC\t6\"",
        // "B,\"\nC,6\"", "B\t\"\nC\t10\", sch40"; R14K-02). A cell of several lines that
        // starts with a line break stays quoted when no separator is inside ("\"\nline2\"\t1",
        // "1;\"\nx\";2") or the separator follows its closing quote ("\"\n1\t2\"\t3").
        if (blankCell && sepAfterBreak && !(q < n && isSep(s.at(q))))
            return false;
        if (q == n || isBreak(s.at(q)) || isSep(s.at(q)) || isAnySep(s.at(q)))
            return true;
        return sep.isNull() && !sepNext && q > p + 1;
    }
    return false;
}

QStringList Table::splitPastedLineAtBlanks(const QString &line)
{
    // QChar::isSpace(): ASCII blanks and tabs, U+3000, U+00A0 and the other Unicode spaces, as
    // QString::trimmed() and the QRegExp("\\s+") split used before R8X-02 (R9P-02)
    QStringList raw;
    const int n = line.size();
    int i = 0;
    while (i < n) {
        while (i < n && line.at(i).isSpace())
            ++i;
        if (i >= n)
            break;
        int end = -1;
        if (line.at(i) == QLatin1Char('"') && pastedQuoteOpensCell(line, i, QLatin1Char(' '))) {
            // "a b": up to the closing quote ("" is a quote inside) when a blank or the end of
            // the line follows it; an unclosed quote is an ordinary character, and so is a
            // quote followed by a blank (R11V-02)
            int p = i + 1;
            while (p < n) {
                if (line.at(p) == QLatin1Char('"')) {
                    if (p + 1 < n && line.at(p + 1) == QLatin1Char('"')) {
                        p += 2;
                        continue;
                    }
                    if (p + 1 == n || line.at(p + 1).isSpace())
                        end = p + 1;
                    break;
                }
                ++p;
            }
        }
        if (end < 0) {
            end = i;
            while (end < n && !line.at(end).isSpace())
                ++end;
        }
        raw << line.mid(i, end - i);
        i = end;
    }

    // A date followed by a clock time is one cell (R9P-01): what a date/time column puts on the
    // clipboard ("2026-12-11 10:20:30.000"), with an am/pm word ("10:20 PM") or a weekday note
    // between them ("2024/01/02 (Tue) 10:00") as the date/time columns read it.
    static const QRegularExpression kNote(QStringLiteral("^(?:\\(.*\\)|\\x{FF08}.*\\x{FF09})$"));
    static const QRegularExpression kAmPm(QStringLiteral("^[AaPp]\\.?[Mm]\\.?$"));
    QStringList cells;
    for (int k = 0; k < raw.size(); ++k) {
        if (pastedDateRx().match(raw.at(k)).hasMatch()) {
            int t = k + 1;
            if (t + 1 < raw.size() && kNote.match(raw.at(t)).hasMatch())
                ++t;
            if (t < raw.size() && pastedTimeRx().match(raw.at(t)).hasMatch()) {
                if (t + 1 < raw.size() && kAmPm.match(raw.at(t + 1)).hasMatch())
                    ++t;
                cells << raw.mid(k, t - k + 1).join(QLatin1Char(' '));
                k = t;
                continue;
            }
        }
        cells << raw.at(k);
    }
    return cells;
}

bool Table::pastedLinesSplitAtBlanks(const QStringList &lines)
{
    QVector<QStringList> rows;
    int maxTokens = 0;
    QStringList filled;
    for (const QString &line : lines) {
        if (!line.trimmed().isEmpty())
            filled << line.trimmed();
    }
    // comments above the table are dropped by the paste; a '#' further down is a cell
    // ("Sample Stress\n#1 100\n#2 200": two columns, as in 9db7c1e0) (R10Q-03)
    for (const QString &tl : filled.mid(pastedCommentLines(filled, QStringLiteral(" ")))) {
        rows << splitPastedLineAtBlanks(tl);
        maxTokens = std::max(maxTokens, int(rows.last().size()));
    }
    // one token per line (a copied date/time column, "2026-12-11 10:20:30.000"): one cell each
    if (maxTokens < 2)
        return false;
    auto hasData = [](const QStringList &cells) {
        return std::any_of(cells.cbegin(), cells.cend(), isPastedDataToken);
    };
    // words or sentences without a number ("hello world"): one cell per line (R8X-02)
    if (std::none_of(rows.cbegin(), rows.cend(), hasData))
        return false;
    // A title of one to three lines over one column of data lines of one token each is not
    // split, whatever else the title holds ("Stress (MPa)\n1\n2", "Sample 1\n1.2\n1.3",
    // "Al 7075\nMPa\n1.2"), as in 9db7c1e0 (R10Q-01). A title line holds a word: a token that is
    // not a number, a date/time or a missing value. Lines of values only are data, however
    // many cells the last of them has: "1\n2 3\n4", "Stress\n1\n2 3\n4", "Time Load\n0 1\n1 2\n2",
    // "1 2\n3\n4" and "x\n1 2\n3" are split as there (R11V-01).
    auto isTitleLine = [](const QStringList &cells) {
        return std::any_of(cells.cbegin(), cells.cend(), [](const QString &tok) {
            return !isPastedDataToken(tok) && !AsciiTableImportFilter::isMissingDataToken(tok)
                    && !AsciiTableImportFilter::isOverflowNumberToken(tok);
        });
    };
    for (int h = 1; h <= 3 && h < rows.size(); ++h) {
        if (!isTitleLine(rows.at(h - 1)))
            break;
        const auto data = rows.cbegin() + h;
        if (std::all_of(data, rows.cend(), [](const QStringList &cells) { return cells.size() <= 1; })
            && std::any_of(data, rows.cend(), hasData))
            return false;
    }
    // Everything else is split at its blanks, as in 9db7c1e0 (R9P-01): two header lines
    // ("Time Stress\ns MPa"), units with blanks ("Strain (%)"), a text column ("A 1.2 3.4"), a
    // text cell among numbers ("5 x"), a header with fewer words than the data ("Stress\n1 2").
    return true;
}

namespace {
// Whether the quotes of '\n'-separated pasted text are left open at its end. Excel copies a
// cell that starts with a double quote but holds no line break as it is ("abc, 5" ...): such
// quotes are ordinary characters and must not swallow the following cells and rows.
bool pastedQuotesUnclosed(const QString &normalized, QChar sep)
{
    if (!normalized.contains(QLatin1Char('"')))
        return false;
    bool inQuotes = false;
    bool atFieldStart = true;
    const int n = normalized.size();
    for (int i = 0; i < n; ++i) {
        const QChar ch = normalized.at(i);
        if (inQuotes) {
            if (ch == QLatin1Char('"')) {
                if (i + 1 < n && normalized.at(i + 1) == QLatin1Char('"'))
                    ++i;
                else
                    inQuotes = false;
            }
        } else if (ch == QLatin1Char('\n') || ch == QLatin1Char('\t') || ch == QLatin1Char(',')
                   || ch == QLatin1Char(';')) {
            atFieldStart = true;
        } else if (atFieldStart && ch == QLatin1Char('"')) {
            inQuotes = Table::pastedQuoteOpensCell(normalized, i, sep);
            atFieldStart = false;
        } else if (ch != QLatin1Char(' ')) {
            atFieldStart = false;
        }
    }
    return inQuotes;
}
} // namespace

QChar Table::pastedSeparator(const QString &text)
{
    QString src = text;
    src.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    src.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    const bool literalQuotes =
            !src.contains(QLatin1Char('"')) || pastedQuotesUnclosed(src, QChar());
    // ("0,5;1,25" where ',' is the decimal mark: ';' separates)
    const bool commaLast = QLocale().decimalPoint() == QLatin1Char(',');
    for (const QChar target : { QLatin1Char('\t'), QLatin1Char(commaLast ? ';' : ','),
                                QLatin1Char(commaLast ? ',' : ';') }) {
        if (!src.contains(target))
            continue;
        if (literalQuotes)
            return target;
        bool inQuotes = false;
        bool atFieldStart = true;
        const int n = src.size();
        for (int i = 0; i < n; ++i) {
            const QChar ch = src.at(i);
            if (inQuotes) {
                if (ch == QLatin1Char('"')) {
                    if (i + 1 < n && src.at(i + 1) == QLatin1Char('"'))
                        ++i;
                    else
                        inQuotes = false;
                }
            } else if (ch == target) {
                return target;
            } else if (ch == QLatin1Char('\n') || ch == QLatin1Char('\t')
                       || ch == QLatin1Char(',') || ch == QLatin1Char(';')) {
                atFieldStart = true;
            } else if (atFieldStart && ch == QLatin1Char('"')) {
                inQuotes = pastedQuoteOpensCell(src, i, QChar());
                atFieldStart = false;
            } else if (ch != QLatin1Char(' ')) {
                atFieldStart = false;
            }
        }
    }
    return QLatin1Char(' ');
}

QChar Table::clipboardSeparator(const QMimeData *mime)
{
    if (!mime)
        return QChar();
    if (mime->hasFormat(CopiedCells::mimeType()))
        return QLatin1Char('\t');
    // Excel, LibreOffice Calc
    for (const QString &format : mime->formats()) {
        if (format.contains(QLatin1String("\"XML Spreadsheet\""))
            || format.contains(QLatin1String("\"Biff")))
            return QLatin1Char('\t');
    }
    return QChar();
}

int Table::pastedCommentLines(const QStringList &lines, const QString &sep)
{
    const auto isHash = [](const QString &line) {
        return line.trimmed().startsWith(QLatin1Char('#'));
    };
    if (lines.isEmpty() || !isHash(lines.first()))
        return 0;
    const auto below = std::find_if_not(lines.cbegin(), lines.cend(), isHash);
    const bool blanks = sep == QLatin1String(" ");
    const bool oneColumn = blanks && below != lines.cend()
            && !pastedLinesSplitAtBlanks(lines.mid(int(below - lines.cbegin())));
    const auto cellsOf = [&](const QString &line) {
        return oneColumn ? QStringList(line)
                         : blanks ? splitPastedLineAtBlanks(line) : line.split(sep);
    };
    const auto isNumber = [](const QString &cell) {
        double v = 0.0;
        return parseTableDoubleToken(cell, v) && !std::isnan(v);
    };
    const auto holdsValue = [&](const QStringList &cells) {
        return std::any_of(cells.cbegin() + 1, cells.cend(), [&](const QString &c) {
            return isNumber(c) || AsciiTableImportFilter::isMissingDataToken(c.trimmed());
        });
    };
    // The first line below the '#' lines tells names ("#2theta" above numbers) and settings
    // ("#Temp\t300" above a header or numbers) from the labels of rows.
    const QStringList next = below != lines.cend() ? cellsOf(*below) : QStringList();
    const bool numbersBelow = !next.isEmpty() && std::all_of(next.cbegin(), next.cend(), isNumber);
    int n = 0;
    for (; n < lines.size() && isHash(lines.at(n)); ++n) {
        const QStringList cells = cellsOf(lines.at(n));
        const QString first = cells.first().trimmed();
        if (!first.startsWith(QLatin1Char('#')) || AsciiTableImportFilter::isMissingDataToken(first))
            break; // "\t#N/A", "#N/A"
        if (AsciiTableImportFilter::isHashCommentRow(cells, {}, blanks && !oneColumn,
                                                     next.size() > 1, /*allowAlphaHashIds=*/true,
                                                     QLocale()))
            continue;
        bool isRow = false;
        if (!first.at(1).isDigit()) // "#A1\t520"
            isRow = next.isEmpty() || (!numbersBelow && holdsValue(next));
        else if (cells.size() == 1) // "#1"
            isRow = !numbersBelow || first.mid(1).toInt() > 0;
        else // "#1\t10"
            isRow = !numbersBelow || holdsValue(cells);
        if (isRow)
            break;
    }
    return n;
}

QStringList Table::splitPastedRecords(const QString &text, QChar sep)
{
    QString src = text;
    src.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    src.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    if (sep.isNull())
        sep = pastedSeparator(src);
    if (pastedQuotesUnclosed(src, sep) || !src.contains(QLatin1Char('"')))
        return src.split(QLatin1Char('\n'));
    QStringList out;
    int recStart = 0;
    bool inQuotes = false;
    bool atFieldStart = true;
    const int n = src.size();
    for (int i = 0; i < n; ++i) {
        const QChar ch = src.at(i);
        if (inQuotes) {
            if (ch == QLatin1Char('"')) {
                if (i + 1 < n && src.at(i + 1) == QLatin1Char('"'))
                    ++i;
                else
                    inQuotes = false;
            }
        } else if (ch == QLatin1Char('\n')) {
            out.append(src.mid(recStart, i - recStart));
            recStart = i + 1;
            atFieldStart = true;
        } else if (ch == QLatin1Char('\t') || ch == QLatin1Char(',') || ch == QLatin1Char(';')) {
            atFieldStart = true;
        } else if (atFieldStart && ch == QLatin1Char('"')) {
            // a lone '"' (the ditto mark) is a value, not an opening quote (R11V-02)
            inQuotes = pastedQuoteOpensCell(src, i, sep);
            atFieldStart = false;
        } else if (ch != QLatin1Char(' ')) {
            atFieldStart = false;
        }
    }
    if (recStart <= n)
        out.append(src.mid(recStart));
    return out;
}

namespace {

void registerTableWorksheetTranslations()
{
    static std::once_flag s_once;
    std::call_once(s_once, []() {
        auto reg = [](const char *en, const char *ja) {
            ToriGraphFullJapaneseTranslator::registerExtraTranslation(QString::fromUtf8(en),
                                                                      QString::fromUtf8(ja));
        };
        // paste (D2)
        reg("%n pasted cell(s) were not numbers; their text is kept in the numeric column.",
            "数値でない %n 個のセルは、文字のまま数値列に残しました。");
        // fill down / find & replace (D3)
        reg("%1: fill down", "%1: 下方向へコピー");
        reg("%1: replace", "%1: 置換");
        reg("Find and Replace in Worksheet", "ワークシートの検索と置換");
        reg("Find in Worksheet", "ワークシートの検索");
        reg("Find:", "検索する文字列:");
        reg("Replace with:", "置換後の文字列:");
        reg("Match case", "大文字と小文字を区別する");
        reg("Whole cell", "セル全体が一致するものだけ");
        reg("Selected cells only", "選択したセルだけ");
        reg("Find Next", "次を検索");
        reg("Replace", "置換");
        reg("Replace All", "すべて置換");
        reg("Not found.", "見つかりませんでした。");
        reg("%n cell(s) replaced.", "%n 個のセルを置換しました。");
        reg("Convert Numeric Column to Text?", "数値列をテキスト列へ変換しますか?");
        reg("The replacement text is not numeric for %n column(s).\n"
            "Convert those column(s) to Text so the replaced text is preserved?",
            "%n 列で置換後の文字列が数値ではありません。\n"
            "文字列を保持するため、該当列をテキスト列へ変換しますか?");
        reg("Convert to Text", "テキスト列へ変換");
        // column formulas (D5)
        reg("Formula error: %1", "数式のエラー: %1");
        reg("Column %1: %2", "列 %1: %2");
        reg("Column formula error in %1: %2", "列 %1 の数式エラー: %2");
        reg("%1: modify column properties", "%1: 列プロパティを変更");
        reg("The formula could not be evaluated.", "数式を計算できませんでした。");
        reg("Circular reference: the formula depends on its own result. "
            "The values were not updated.",
            "循環参照: 数式が自分自身の結果を参照しています。値は更新していません。");
        reg("Not updated: the formula uses a column with a circular reference.",
            "未更新: 循環参照のある列を数式が参照しています。");
        reg("Circular reference between worksheets: the values did not settle and may be "
            "out of date.",
            "ワークシート間の循環参照: 値が定まらず、古い値の可能性があります。");
        // export / reimport (D4/D6)
        reg("Could not open the file: %1\n%2", "ファイルを開けませんでした: %1\n%2");
        reg("Could not parse data from file: %1", "ファイルからデータを読み取れませんでした: %1");
        reg("Import failed", "読み込みに失敗しました");
        reg("%1: re-import from source", "%1: 元ファイルから再読込");
        reg("No original source file is recorded for this worksheet.",
            "このワークシートには元のファイルパスが記録されていません。");
        reg("Source file not found:\n%1", "元のファイルが見つかりません:\n%1");
        reg("Sheet '%1' was not found in '%2'.", "シート '%1' が '%2' 内に見つかりませんでした。");
        reg("Re-imported from %1", "元ファイルから再読込しました: %1");
        reg("No cells are selected. Select the cells to export first.",
            "選択されたセルがありません。書き出すセルを先に選択してください。");
        reg("Exported %1", "書き出しました: %1");
        reg("Export stopped at table %1: %2", "表 %1 で書き出しを中止しました: %2");
        reg("Please verify that you have the right to write to this location!",
            "この場所に書き込む権限があるか確認してください。");
        reg("Writing failed (%1). The disk may be full or the file may be in use.",
            "書き込みに失敗しました(%1)。ディスクの空きが無いか、ファイルが他のアプリで開かれている可能性があります。");
    });
}

int computeImportedColumnSpan(future::Table *ft)
{
    if (!ft)
        return 0;
    const int totalCols = ft->columnCount();
    int span = ft->importSourceColumnCount();
    if (span < 0)
        span = totalCols;
    span = qBound(0, span, totalCols);
    // Preserve trailing formula/derived columns even when import_source_columns is unset or stale.
    while (span > 0) {
        Column *c = ft->column(span - 1);
        if (!c || c->formulaIntervals().isEmpty())
            break;
        --span;
    }
    return span;
}

QVector<int> collectPreservedFormulaCols(future::Table *ft, int startCol, int prevRows, int newRows)
{
    QVector<int> derivedCols;
    if (!ft)
        return derivedCols;
    for (int c = qMax(0, startCol); c < ft->columnCount(); ++c) {
        Column *uc = ft->column(c);
        if (!uc)
            continue;
        const QList<Interval<int>> fxIntervals = uc->formulaIntervals();
        if (fxIntervals.isEmpty())
            continue;
        if (fxIntervals.size() == 1 && fxIntervals.at(0).start() == 0
            && (prevRows <= 0 || fxIntervals.at(0).end() >= prevRows - 1) && newRows > 0
            && fxIntervals.at(0).end() != newRows - 1) {
            uc->setFormula(Interval<int>(0, newRows - 1), uc->formula(0));
        }
        derivedCols.append(c);
    }
    return derivedCols;
}
} // namespace


Table::Table(ScriptingEnv *env, const QString &fname, const QString &sep, int ignoredLines,
             bool renameCols, bool stripSpaces, bool simplifySpaces, bool convertToNumeric,
             QLocale numericLocale, const QString &label, QWidget *parent, const char *name,
             Qt::WindowFlags f)
    : TableView(label, parent, name, f), scripted(env)
{

    AsciiTableImportFilter filter;
    filter.set_ignored_lines(ignoredLines);
    filter.set_separator(sep);
    filter.set_first_row_names_columns(renameCols);
    filter.set_trim_whitespace(stripSpaces);
    filter.set_simplify_whitespace(simplifySpaces);
    filter.set_convert_to_numeric(convertToNumeric);
    filter.set_numeric_locale(numericLocale);

    // The caller shows lastImportError(): a dialog here would run the event loop (and with it this
    // window's event filter) before init().
    QFile file(fname);
    if (file.open(QIODevice::ReadOnly)) {
        d_future_table = static_cast<future::Table *>(filter.importAspect(file));
        if (!d_future_table || d_future_table->columnCount() == 0) {
            delete d_future_table;
            d_future_table = nullptr;
            d_import_failed = true;
            d_last_import_error = tr("Could not parse data from file: %1")
                                          .arg(QDir::toNativeSeparators(fname));
            const QString refusal = AsciiTableImportFilter::lastImportReport().refusal;
            if (!refusal.isEmpty())
                d_last_import_error += QStringLiteral("\n") + refusal;
            qWarning("%s", qPrintable(d_last_import_error));
        } else {
            d_future_table->setName(label);
            d_import_failed = false;
        }
    } else {
        d_future_table = nullptr;
        d_import_failed = true;
        d_last_import_error = tr("Could not open the file: %1\n%2")
                                      .arg(QDir::toNativeSeparators(fname), file.errorString());
        qWarning("%s", qPrintable(d_last_import_error));
    }
    setWindowLabel(fname);
    if (d_future_table && !fname.isEmpty()) {
        d_future_table->setImportSource(fname, QString(), sep,
                                        AsciiTableImportFilter::dialogDefaultEncoding(),
                                        ignoredLines,
                                        AsciiTableImportFilter::dialogDefaultUnitsRow(),
                                        d_future_table->columnCount(),
                                        future::Table::numericLocaleNameForImport(numericLocale),
                                        future::Table::importOptions(renameCols, convertToNumeric,
                                                                     stripSpaces, simplifySpaces));
    }
    init();
}

Table::Table(ScriptingEnv *env, int r, int c, const QString &label, QWidget *parent,
             const char *name, Qt::WindowFlags f)
    : TableView(label, parent, name, f), scripted(env)
{
    d_future_table = new future::Table(r, c, label);
    if (d_future_table) {
        for (int i = 0; i < d_future_table->columnCount(); ++i) {
            Column *colPtr = d_future_table->column(i);
            if (colPtr && colPtr->columnMode() == SciDAVis::ColumnMode::Numeric) {
                if (auto *flt = dynamic_cast<Double2StringFilter *>(colPtr->outputFilter())) {
                    if (flt->numericFormat() == 'f' && flt->numDigits() == 14) {
                        flt->setNumericFormat('g');
                        flt->setNumDigits(6);
                    }
                }
            }
        }
    }
    init();
}

namespace {
static int s_tableUndoRedoReplayDepth = 0;

static bool isUndoStackInMacro(const QUndoStack *us)
{
    return us && us->count() > 0 && !us->canUndo() && !us->canRedo();
}

QHash<const Table *, QList<QStringList>> &pendingRemovedColNames()
{
    static QHash<const Table *, QList<QStringList>> map;
    return map;
}

bool s_validateFormulaErrorsOnly = false;
//! Set with s_validateFormulaErrorsOnly when a formula gives other values than the column has.
bool s_formulaValuesDiffer = false;

QVector<QPointer<Table>> &pendingUndoRedoErrorRefreshTables()
{
    static QVector<QPointer<Table>> tables;
    return tables;
}

void enqueueUndoRedoErrorRefresh(Table *t)
{
    if (!t)
        return;
    QVector<QPointer<Table>> &list = pendingUndoRedoErrorRefreshTables();
    for (const QPointer<Table> &p : list) {
        if (p.data() == t)
            return;
    }
    list.append(QPointer<Table>(t));
}

bool prepareRuntimeFormulaErrorRefresh(Table *t, QVector<int> &fColsOut);
} // namespace

Table::~Table()
{
    pendingRemovedColNames().remove(this);
    if (d_future_table && !d_future_table->parentAspect() && d_future_table->view() == this) {
        future::Table *ft = d_future_table.data();
        d_future_table.clear();
        ft->setView(nullptr);
        if (!ft->property("_tg_owned_by_undo_cmd").toBool())
            delete ft;
    }
}

void Table::beginUndoRedoReplay()
{
    ++s_tableUndoRedoReplayDepth;
}

void Table::endUndoRedoReplay()
{
    if (s_tableUndoRedoReplayDepth > 0)
        --s_tableUndoRedoReplayDepth;
    if (s_tableUndoRedoReplayDepth == 0) {
        const QVector<QPointer<Table>> tables = pendingUndoRedoErrorRefreshTables();
        pendingUndoRedoErrorRefreshTables().clear();
        for (const QPointer<Table> &tp : tables) {
            // a column whose formula the step took away has no formula error any more
            for (int c = 0; tp && c < tp->numCols(); ++c) {
                if (tp->column(c) && tp->column(c)->formulaIntervals().isEmpty())
                    tp->setColumnFormulaError(c, QString());
            }
            QVector<int> fCols;
            if (tp && prepareRuntimeFormulaErrorRefresh(tp.data(), fCols)) {
                QScopedValueRollback<bool> valGuard(s_validateFormulaErrorsOnly, true);
                tp->evaluateCrossTableDag(fCols, true);
            }
        }
    }
}

bool Table::isUndoRedoReplaying()
{
    return s_tableUndoRedoReplayDepth > 0;
}

void Table::init()
{
    if (d_future_table) {
        TableView::setTable(d_future_table);
        birthdate = QLocale().toString(d_future_table->creationTime());
    } else // the rest is meaningless
        return;

    setMinimumSize(400, 300);
    resize(680, 500);
    ui.gridLayout1->removeWidget(ui.formula_box);
    delete ui.formula_box;
    ui.formula_box = new ScriptEdit(scriptEnv, ui.formula_tab);
    ui.formula_box->setObjectName(QString::fromUtf8("formula_box"));
    ui.formula_box->setMinimumSize(QSize(60, 10));
    ui.formula_box->setAcceptRichText(false);
    ui.formula_box->setLineWrapMode(QTextEdit::WidgetWidth);
    ui.gridLayout1->addWidget(ui.formula_box, 1, 0, 1, 3);

    for (int i = 0; i < columnCount(); i++)
        ui.add_reference_combobox->addItem("col(\"" + column(i)->name() + "\")");

    ui.add_function_combobox->addItems(scriptEnv->mathFunctions());
    updateFunctionDoc();

    connect(ui.add_function_combobox, SIGNAL(currentIndexChanged(int)), this,
            SLOT(updateFunctionDoc()));
    connect(ui.set_formula_button, SIGNAL(pressed()), this, SLOT(applyFormula()));
    connect(ui.add_function_button, SIGNAL(pressed()), this, SLOT(addFunction()));
    connect(ui.add_reference_button, SIGNAL(pressed()), this, SLOT(addReference()));

    connect(d_future_table, SIGNAL(columnsAboutToBeRemoved(int, int)), this,
            SLOT(handleColumnsAboutToBeRemoved(int, int)));
    connect(d_future_table, SIGNAL(columnsRemoved(int, int)), this,
            SLOT(handleColumnsRemoved(int, int)));
    connect(d_future_table, &future::Table::columnsInserted, this, [this](int first, int count) {
        if (isUndoRedoReplaying()) {
            enqueueUndoRedoErrorRefresh(this);
        } else if (d_auto_recalc_formulas && !d_in_auto_recalc && numCols() > 0) {
            scheduleOrRunDependentRecalc(first, count);
        }
    });
    connect(d_future_table, SIGNAL(rowsInserted(int, int)), this, SLOT(handleRowChange()));
    connect(d_future_table, SIGNAL(rowsRemoved(int, int)), this, SLOT(handleRowChange()));
    connect(d_future_table, SIGNAL(dataChanged(int, int, int, int)), this,
            SLOT(handleColumnChange(int, int, int, int)));
    connect(d_future_table, SIGNAL(columnsReplaced(int, int)), this,
            SLOT(handleColumnChange(int, int)));

    connect(d_future_table, SIGNAL(columnsInserted(int, int)), this, SLOT(handleChange()));
    connect(d_future_table, SIGNAL(columnsReplaced(int, int)), this, SLOT(handleChange()));
    connect(d_future_table, SIGNAL(columnsRemoved(int, int)), this, SLOT(handleChange()));
    connect(d_future_table, SIGNAL(rowsInserted(int, int)), this, SLOT(handleChange()));
    connect(d_future_table, SIGNAL(rowsRemoved(int, int)), this, SLOT(handleChange()));
    connect(d_future_table, SIGNAL(dataChanged(int, int, int, int)), this, SLOT(handleChange()));
    connect(d_future_table, SIGNAL(headerDataChanged(Qt::Orientation, int, int)), this,
            SLOT(handleChange()));
    connect(d_future_table, SIGNAL(recalculate()), this, SLOT(recalculate()));
    connect(d_future_table, SIGNAL(requestColumnPropertiesDialog(int)), this,
            SLOT(showColumnPropertiesDialog(int)));
    connect(d_future_table, SIGNAL(autoRecalcFormulasChanged(bool)), this,
            SLOT(syncAutoRecalcFromFuture(bool)));
    d_auto_recalc_formulas = d_future_table->autoRecalcFormulas();

    connect(d_future_table, SIGNAL(aspectDescriptionChanged(const AbstractAspect *)), this,
            SLOT(handleAspectDescriptionChange(const AbstractAspect *)));
    connect(d_future_table, SIGNAL(aspectDescriptionAboutToChange(const AbstractAspect *)), this,
            SLOT(handleAspectDescriptionAboutToChange(const AbstractAspect *)));

    this->installEventFilter(this);
    if (d_view_widget && d_view_widget->viewport())
        d_view_widget->viewport()->installEventFilter(this);
    if (d_horizontal_header) {
        if (d_horizontal_header->viewport())
            d_horizontal_header->viewport()->installEventFilter(this);
    }
}

void Table::handleChange()
{
    emit modifiedWindow(this);
}

void Table::handleColumnChange(int first, int count)
{
    const bool includeChanged = d_future_table
            && d_future_table->property("_tg_recalc_include_changed").toBool();
    if (includeChanged)
        d_future_table->setProperty("_tg_recalc_include_changed", QVariant());
    for (int i = first; i < first + count; i++)
        emit modifiedData(this, colName(i));
    if (isUndoRedoReplaying())
        enqueueUndoRedoErrorRefresh(this);
    else if (d_auto_recalc_formulas && !d_in_auto_recalc)
        scheduleOrRunDependentRecalc(includeChanged ? -1 : first, includeChanged ? 0 : count);
}

void Table::handleColumnChange(int top, int left, int bottom, int right)
{
    Q_UNUSED(top);
    Q_UNUSED(bottom);
    handleColumnChange(left, right - left + 1);
}

void Table::handleColumnsAboutToBeRemoved(int first, int count)
{
    QStringList names;
    names.reserve(qMax(0, count));
    for (int i = first; i < first + count; i++) {
        const QString cn = colName(i);
        names << cn;
        emit aboutToRemoveCol(cn);
    }
    pendingRemovedColNames()[this].append(names);
}

void Table::handleColumnsRemoved(int first, int count)
{
    QStringList names;
    auto it = pendingRemovedColNames().find(this);
    if (it != pendingRemovedColNames().end() && !it->isEmpty()) {
        names = it->takeLast();
        if (it->isEmpty())
            pendingRemovedColNames().erase(it);
    } else {
        for (int i = first; i < first + count; i++)
            names << colName(i);
    }
    for (const QString &cn : names)
        emit removedCol(cn);
    if (isUndoRedoReplaying())
        enqueueUndoRedoErrorRefresh(this);
    else if (d_auto_recalc_formulas && !d_in_auto_recalc && numCols() > 0)
        scheduleOrRunDependentRecalc(-1, 0);
}

void Table::handleRowChange()
{
    for (int i = 0; i < numCols(); i++)
        emit modifiedData(this, colName(i));
    if (isUndoRedoReplaying())
        enqueueUndoRedoErrorRefresh(this);
    else if (d_auto_recalc_formulas && !d_in_auto_recalc)
        scheduleOrRunDependentRecalc(-1, 0);
}

void Table::setBackgroundColor(const QColor &col)
{
    QPalette palette = d_view_widget->palette();
    palette.setColor(QPalette::Window, col);
    palette.setColor(QPalette::Base, col);
    d_view_widget->setPalette(palette);
    if (d_future_table)
        d_future_table->setProperty("_tg_bg_color", col.isValid() ? QVariant(col) : QVariant());
    if (d_view_widget && d_view_widget->viewport())
        d_view_widget->viewport()->update();
}

void Table::setTextColor(const QColor &col)
{
    QPalette palette = d_view_widget->palette();
    palette.setColor(QPalette::WindowText, col);
    palette.setColor(QPalette::Text, col);
    d_view_widget->setPalette(palette);
    if (d_future_table)
        d_future_table->setProperty("_tg_text_color", col.isValid() ? QVariant(col) : QVariant());
    if (d_view_widget && d_view_widget->viewport())
        d_view_widget->viewport()->update();
}

void Table::setTextFont(const QFont &fnt)
{
    d_view_widget->setFont(fnt);
}

void Table::setHeaderColor(const QColor &col)
{
    QPalette palette;
    palette.setColor(QPalette::WindowText, col);
    d_view_widget->horizontalHeader()->setPalette(palette);
}

void Table::setHeaderFont(const QFont &fnt)
{
    d_view_widget->horizontalHeader()->setFont(fnt);
}

void Table::exportPDF(const QString &fileName)
{
    print(fileName);
}

void Table::print()
{
    print(QString());
}

void Table::print(const QString &fileName)
{
    SheetPrinter::print(d_view_widget, fileName, d_view_widget->horizontalHeader()->font(),
                        [this](int row, int col) { return text(row, col); });
}

int Table::colX(int col)
{
    return d_future_table ? d_future_table->colX(col) : 0;
}

int Table::colY(int col)
{
    return d_future_table ? d_future_table->colY(col) : 0;
}

void Table::setPlotDesignation(SciDAVis::PlotDesignation pd)
{
    if (d_future_table)
        d_future_table->setSelectionAs(pd);
}

int Table::columnWidth(int col)
{
    return d_future_table ? d_view_widget->columnWidth(col) : 0;
}

void Table::setColWidths(const QStringList &widths)
{
    for (int i = 0; i < widths.count(); i++)
        d_view_widget->setColumnWidth(i, widths[i].toInt());
}

void Table::setColumnTypes(const QStringList &ctl)
{
    // TODO: obsolete, remove in 0.3.0
    int n = qMin((int)ctl.count(), numCols());
    for (int i = 0; i < n; i++) {
        QStringList l = ctl[i].split(";");
        switch (l[0].toInt()) {
        //	old enum: enum ColType{Numeric = 0, Text = 1, Date = 2, Time = 3, Month = 4, Day =
        // 5};
        case 0:
            column(i)->setColumnMode(SciDAVis::ColumnMode::Numeric);
            break;
        case 1:
            future::Table::convertColumnToTextKeepingMixed(column(i));
            break;
        case 2:
        case 3:
        case 6:
            column(i)->setColumnMode(SciDAVis::ColumnMode::DateTime);
            break;
        case 4:
            column(i)->setColumnMode(SciDAVis::ColumnMode::Month);
            break;
        case 5:
            column(i)->setColumnMode(SciDAVis::ColumnMode::Day);
            break;
        }
    }
}

QString Table::saveColumnWidths()
{
    // TODO: obsolete, remove in 0.3.0
    QString s = "ColWidth\t";
    for (int i = 0; i < numCols(); i++)
        s += QString::number(columnWidth(i)) + "\t";

    return s + "\n";
}

QString Table::saveColumnTypes()
{
    // TODO: obsolete, remove in 0.3.0
    QString s = "ColType";
    for (int i = 0; i < numCols(); i++)
        s += "\t" + QString::number(static_cast<int>(column(i)->columnMode())) + ";0/6";
    return s + "\n";
}

QString Table::saveColumnFormats()
{
    QString formats = QStringLiteral("ColFormat");
    QString labels = QStringLiteral("LabelColumns");
    for (int i = 0; i < numCols(); i++) {
        QString f = columnFormat(i);
        if (const auto *d2s = qobject_cast<Double2StringFilter *>(column(i)->outputFilter()))
            f = QStringLiteral("%1;%2;%3;%4;%5")
                        .arg(QChar(d2s->numericFormat()))
                        .arg(d2s->numDigits())
                        .arg(d2s->isDefaultFormat() ? 1 : 0)
                        .arg(d2s->isEngineeringNotation() ? 1 : 0)
                        .arg(d2s->thousandsSeparator() ? 1 : 0);
        formats += "\t" + f.replace('\t', ' ').replace('\n', ' ');
        const QVariant label = column(i)->property("_tg_label_role");
        labels += "\t" + (label.isValid() ? QString::number(label.toBool() ? 1 : 0) : QString());
    }
    return formats + "\n" + labels + "\n";
}

void Table::setCommands(const QStringList &com)
{
    if (!d_future_table)
        return;
    d_future_table->beginMacro(tr("%1: apply formula to column").arg(name()));
    const bool prevGuard = d_in_auto_recalc;
    d_in_auto_recalc = true;
    for (int i = 0; i < (int)com.size() && i < numCols(); i++) {
        const QString trimmed = stripLeadingFormulaEquals(com.at(i));
        if (trimmed.isEmpty())
            column(i)->clearFormulas();
        else
            column(i)->setFormula(Interval<int>(0, qMax(0, numRows() - 1)), trimmed);
    }
    d_in_auto_recalc = prevGuard;
    if (d_auto_recalc_formulas && !d_in_auto_recalc && !isUndoRedoReplaying()) {
        autoRecalculateDependentColumns(-1, 0);
        reportFormulaErrorsToUser();
    }
    d_future_table->endMacro();
    if (d_future_table->columnCount() > 0)
        emit d_future_table->headerDataChanged(Qt::Horizontal, 0,
                                               d_future_table->columnCount() - 1);
}

void Table::setCommand(int col, const QString &com)
{
    Column *c = column(col);
    if (!c || !d_future_table)
        return;
    d_future_table->beginMacro(tr("%1: apply formula to column").arg(name()));
    const QString trimmed = stripLeadingFormulaEquals(com);
    const bool prevGuard = d_in_auto_recalc;
    d_in_auto_recalc = true;
    if (trimmed.isEmpty())
        c->clearFormulas();
    else
        c->setFormula(Interval<int>(0, qMax(0, numRows() - 1)), trimmed);
    d_in_auto_recalc = prevGuard;
    if (!trimmed.isEmpty() && d_auto_recalc_formulas && !d_in_auto_recalc && !isUndoRedoReplaying()) {
        evaluateCrossTableDag({ col }, false);
        autoRecalculateDependentColumns(col, 1);
        reportFormulaErrorsToUser(col);
    } else if (trimmed.isEmpty()) {
        setColumnFormulaError(col, QString());
        if (d_auto_recalc_formulas && !d_in_auto_recalc && !isUndoRedoReplaying()) {
            autoRecalculateDependentColumns(col, 1);
            reportFormulaErrorsToUser(col);
        }
    }
    d_future_table->endMacro();
    emit d_future_table->headerDataChanged(Qt::Horizontal, col, col);
}

void Table::setCommands(const QString &com)
{
    QStringList lst = com.split("\t");
    lst.pop_front();
    setCommands(lst);
}

bool Table::recalculate()
{
    int firstCol = firstSelectedColumn();
    int lastCol = lastSelectedColumn();
    bool anySelectedHasFormula = false;
    if (firstCol >= 0 && lastCol >= firstCol) {
        for (int col = firstCol; col <= lastCol; ++col) {
            Column *c = column(col);
            if (c && !c->formulaIntervals().isEmpty() && isColumnSelected(col)) {
                anySelectedHasFormula = true;
                break;
            }
        }
    }
    if (!anySelectedHasFormula) {
        firstCol = 0;
        lastCol = numCols() - 1;
    }
    QVector<int> targetCols;
    for (int col = firstCol; col <= lastCol; ++col) {
        Column *c = column(col);
        if (c && !c->formulaIntervals().isEmpty()
            && (!anySelectedHasFormula || isColumnSelected(col)))
            targetCols.push_back(col);
    }
    if (targetCols.isEmpty())
        return true;

    const bool partialRows = (selectedRowCount(false) >= 2 && selectedRowCount(false) < numRows());
    if (partialRows) {
        for (int col : targetCols) {
            if (!recalculate(col, true))
                return false;
        }
        return true;
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    evaluateCrossTableDag(targetCols, false);
    QApplication::restoreOverrideCursor();
    bool allOk = true;
    int firstErrCol = -1;
    for (int col : targetCols) {
        if (Column *c = column(col)) {
            if (!c->formulaError().isEmpty()) {
                allOk = false;
                if (firstErrCol < 0)
                    firstErrCol = col;
            }
        }
    }
    if (!allOk)
        reportFormulaErrorsToUser(firstErrCol);
    return allOk;
}

namespace {
static bool collectSameTableRefs(Table *tbl, int ownCol, const QString &formula, QSet<int> &refs,
                                 bool &selfWithoutRow);
}

bool Table::recalculate(int col, bool only_selected_rows)
{
    if (Column *cp = column(col)) {
        for (const Interval<int> &iv : cp->formulaIntervals()) {
            QSet<int> refs;
            bool selfNoRow = false;
            collectSameTableRefs(this, col, cp->formula(iv.start()), refs, selfNoRow);
            if (selfNoRow) {
                setColumnFormulaError(
                        col, tr("Circular reference: the formula depends on its own result. "
                                "The values were not updated."));
                reportFormulaErrorsToUser(col);
                return false;
            }
        }
    }
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QString errMsg;
    const bool ok = recalculateColumnInternal(col, only_selected_rows, false, &errMsg);
    QApplication::restoreOverrideCursor();
    if (!ok) {
        if (!errMsg.isEmpty())
            setColumnFormulaError(col, tr("Formula error: %1").arg(errMsg));
        reportFormulaErrorsToUser(col);
    } else {
        setColumnFormulaError(col, QString());
    }
    return ok;
}

namespace {
//! Whether the result of a formula is a number (not a text, not empty).
bool isFormulaNumber(const QVariant &v)
{
    switch (static_cast<QMetaType::Type>(v.userType())) {
    case QMetaType::Double:
    case QMetaType::Float:
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
        return true;
    default:
        return false;
    }
}

//! The number `value` a formula gave for a cell of the date/time, month or day column `column`,
//! as the cell content: the inverse of what col() hands to the formula (MuParserScript.cpp,
//! formulaCellValue()). A date/time is the offset from the column's numeric base (days since
//! 1970-01-01 00:00 by default), a month its number (January = 1, as Double2MonthFilter), a day
//! of the week its number (Monday = 1, as Double2DayOfWeekFilter). A value that is not finite or
//! out of range gives an invalid date/time (an empty cell). R5E-03: the number was written as the
//! text "19844", which the date/time input filter could not read, so every row became empty.
QDateTime formulaNumberToDateTime(const Column *column, double value)
{
    if (!std::isfinite(value))
        return QDateTime();
    switch (column->columnMode()) {
    case SciDAVis::ColumnMode::DateTime: {
        if (const NumericDateTimeBaseFilter *base = column->numericDateTimeBaseFilter())
            return base->makeDateTime(value);
        return Double2DateTimeFilter(NumericDateTimeBaseFilter::UnitInterval::Day,
                                     NumericDateTimeBaseFilter::zeroOffsetDate)
                .makeDateTime(value);
    }
    case SciDAVis::ColumnMode::Month: {
        if (std::fabs(value) > 1e6)
            return QDateTime();
        const QDate d = QDate(1900, 1, 1).addMonths(qRound(value - 1.0));
        return d.isValid() ? QDateTime(d, QTime(0, 0, 0, 0)) : QDateTime();
    }
    case SciDAVis::ColumnMode::Day: {
        if (std::fabs(value) > 1e8)
            return QDateTime();
        const QDate d = QDate(1900, 1, 1).addDays(qRound(value - 1.0));
        return d.isValid() ? QDateTime(d, QTime(0, 0, 0, 0)) : QDateTime();
    }
    default:
        return QDateTime();
    }
}
} // namespace

bool Table::recalculateColumnInternal(int col, bool only_selected_rows, bool silentErrors,
                                      QString *errorOut, QList<Interval<int>> *failedRows)
{
    Column *col_ptr = column(col);
    if (!col_ptr || !scriptEnv)
        return false;
    bool keepOldValues = false;
    // the rows of a formula that cannot be evaluated become empty; rows with another formula or
    // with an entered value are not touched
    auto emptyRows = [&](const Interval<int> &iv) {
        const int startRow = qMax(0, iv.start());
        const int endRow = qMin(iv.end(), numRows() - 1);
        if (startRow > endRow || s_validateFormulaErrorsOnly
            || col_ptr->formula(startRow).isEmpty())
            return;
        if (col_ptr->columnMode() == SciDAVis::ColumnMode::Numeric) {
            const Interval<int> rows(startRow, endRow);
            if (!col_ptr->isInvalid(rows))
                col_ptr->setInvalid(rows, true);
        } else if (auto *strCol = col_ptr->asStringColumn()) {
            bool anyNonEmpty = false;
            for (int r = startRow; r <= endRow && !anyNonEmpty; ++r)
                anyNonEmpty = !strCol->textAt(r).isEmpty();
            if (anyNonEmpty) {
                QStringList blanks;
                blanks.reserve(endRow - startRow + 1);
                for (int r = startRow; r <= endRow; ++r)
                    blanks << QString();
                strCol->replaceTexts(startRow, blanks);
            }
        }
    };
    const bool ok = [&]() -> bool {

    if (only_selected_rows && selectedRowCount(false) < 2)
        only_selected_rows = false;

    QList<Interval<int>> formula_intervals = col_ptr->formulaIntervals();
    if (formula_intervals.isEmpty())
        return true;

    const int tableRows = numRows();
    if (tableRows <= 0)
        return true;
    if (only_selected_rows) {
        const int maxRow = qMax(tableRows, col_ptr->rowCount()) - 1;
        if (maxRow >= 0) {
            QList<Interval<int>> deselected =
                    Interval<int>(0, maxRow) - selectedRows().intervals();
            foreach (Interval<int> i, deselected)
                Interval<int>::subtractIntervalFromList(&formula_intervals, i);
        }
    }
    // from top to bottom, as a formula may refer to the rows above it
    std::sort(formula_intervals.begin(), formula_intervals.end(),
              [](const Interval<int> &a, const Interval<int> &b) { return a.start() < b.start(); });

    // The rows calculated so far are not in the column yet: a formula that refers to its own column
    // (D[i-1] + A) reads them from the results. A row that is still to be calculated is read as
    // it was before; that is only right if the calculation then leaves it as it is.
    struct EarlyRead
    {
        bool filled;
        double value;
    };
    QHash<int, EarlyRead> earlyReads;
    std::function<bool(int, double &)> computed; // result of a row of start_row..eval_row - 1
    int start_row = 0;
    int end_row = -1;
    int eval_row = 0;
    const MuParserScript::OwnColumnReader ownColumn(col_ptr, [&](int row, double &value) {
        if (row >= start_row && row < eval_row)
            return computed(row, value);
        const bool filled = MuParserScript::cellNumber(col_ptr, row, value);
        if (row >= eval_row && !earlyReads.contains(row))
            earlyReads.insert(row, { filled, filled ? value : 0.0 });
        return filled;
    });
    auto sameAsRead = [&earlyReads](int row, bool filled, double value) {
        const EarlyRead was = earlyReads.value(row);
        return was.filled == filled
                && (!filled || was.value == value || (std::isnan(was.value) && std::isnan(value)));
    };
    auto circular = [&]() {
        keepOldValues = true;
        if (errorOut)
            *errorOut = tr("Circular reference: the formula depends on its own result. "
                           "The values were not updated.");
        return false;
    };
    // after the last row of an interval: were its rows read before they changed?
    auto readTooEarly = [&]() {
        for (auto it = earlyReads.cbegin(); it != earlyReads.cend(); ++it) {
            double value = 0.0;
            if (it.key() >= start_row && it.key() <= end_row) {
                const bool filled = computed(it.key(), value);
                if (!sameAsRead(it.key(), filled, value))
                    return true;
            }
        }
        return false;
    };

    auto evaluate = [&](const Interval<int> &interval) {
        if (interval.start() > interval.end() || interval.end() < 0)
            return true;
        QString formula = col_ptr->formula(qMax(0, interval.start()));
        if (formula.isEmpty())
            return true;

        Script *colscript = scriptEnv->newScript(formula, this, QString("<%1>").arg(colName(col)));
        if (!colscript)
            return false;
        if (errorOut) {
            connect(colscript, &Script::error,
                    [errorOut](const QString &message, const QString &, int) {
                        if (errorOut->isEmpty())
                            *errorOut = message;
                    });
        }
        if (!silentErrors) {
            connect(colscript, SIGNAL(error(const QString &, const QString &, int)), scriptEnv,
                    SIGNAL(error(const QString &, const QString &, int)));
            connect(colscript, SIGNAL(print(const QString &)), scriptEnv,
                    SIGNAL(print(const QString &)));
        }

        if (!colscript->compile()) {
            delete colscript;
            return false;
        }

        colscript->setInt(col + 1, "j");
        QVariant ret;
        start_row = eval_row = qMax(0, interval.start());
        end_row = interval.end();
        if (!only_selected_rows && formula_intervals.size() == 1 && start_row == 0
            && end_row < tableRows - 1 && end_row >= qMax(0, col_ptr->rowCount() - 1)) {
            end_row = tableRows - 1;
            if (!s_validateFormulaErrorsOnly)
                col_ptr->setFormula(Interval<int>(0, end_row), formula);
        }
        if (end_row >= tableRows)
            end_row = tableRows - 1;
        if (end_row < start_row) {
            delete colscript;
            return true;
        }
        const qint64 span64 = static_cast<qint64>(end_row) - static_cast<qint64>(start_row) + 1LL;
        if (span64 <= 0 || span64 > static_cast<qint64>(tableRows)) {
            delete colscript;
            return false;
        }
        const int span = static_cast<int>(span64);

        switch (col_ptr->columnMode()) {
        case SciDAVis::ColumnMode::Numeric: {
            QVector<qreal> results(span, 0.0);
            QVector<bool> emptyRows(span, false);
            computed = [&](int row, double &value) {
                value = results.at(row - start_row);
                return !emptyRows.at(row - start_row);
            };
            for (int i = start_row; i <= end_row; i++) {
                eval_row = i;
                colscript->setInt(i + 1, "i");
                ret = colscript->eval();
                if (!ret.isValid()) {
                    delete colscript;
                    return false;
                }
                if (ret.type() == QVariant::String && ret.toString().isEmpty()) {
                    emptyRows[i - start_row] = true;
                    results[i - start_row] = 0.0;
                } else if (ret.canConvert(QVariant::Double)) {
                    results[i - start_row] = ret.toDouble();
                } else {
                    results[i - start_row] = NAN;
                }
            }
            if (readTooEarly()) {
                delete colscript;
                return circular();
            }
            bool anyChanged = (col_ptr->rowCount() <= end_row);
            if (!anyChanged) {
                for (int k = 0; k < span; ++k) {
                    const int r = start_row + k;
                    if (col_ptr->isInvalid(r) != emptyRows[k]) {
                        anyChanged = true;
                        break;
                    }
                    if (!emptyRows[k]) {
                        const double oldV = col_ptr->valueAt(r);
                        const double newV = results[k];
                        if ((std::isnan(oldV) != std::isnan(newV))
                            || (!std::isnan(newV) && oldV != newV)) {
                            anyChanged = true;
                            break;
                        }
                    }
                }
            }
            s_formulaValuesDiffer = s_formulaValuesDiffer || anyChanged;
            if (!s_validateFormulaErrorsOnly && anyChanged) {
                col_ptr->replaceValues(start_row, results);
                QList<Interval<int>> empty;
                for (int k = 0; k < span; ++k) {
                    if (emptyRows[k])
                        empty.append(Interval<int>(start_row + k, start_row + k));
                }
                col_ptr->setInvalid(empty);
            }
            // The formula owns the rows start_row..end_row: a value computed over a text left in
            // the cell replaces the text (D1-01), and so does an empty result (R2A-02), or the
            // old text would show again in the cell the formula left empty.
            if (!s_validateFormulaErrorsOnly && d_future_table && !isUndoRedoReplaying())
                d_future_table->dropMixedCellTextsInRows(col_ptr, start_row, end_row);
            break;
        }
        case SciDAVis::ColumnMode::DateTime:
        case SciDAVis::ColumnMode::Month:
        case SciDAVis::ColumnMode::Day: {
            // R5E-03: a number (col() of a date/time cell, col(A)+1, a plain number) becomes the
            // date/time it stands for; an empty result an empty cell; a text is read by the
            // column's input filter as before.
            QList<QDateTime> dates;
            dates.reserve(span);
            QVector<bool> isText(span, false);
            QStringList texts;
            bool anyNumber = false;
            bool anyText = false;
            computed = [&](int row, double &value) {
                const int k = row - start_row;
                QDateTime cell = dates.at(k);
                if (isText.at(k)) {
                    // read as asStringColumn()->replaceTexts() does below
                    AbstractSimpleFilter *in = col_ptr->inputFilter();
                    const Column text(QStringLiteral("text"), QStringList(texts.at(k)));
                    in->input(0, &text);
                    cell = in->output(0)->dateTimeAt(0);
                    in->input(0, col_ptr->asStringColumn());
                }
                return MuParserScript::dateTimeNumber(col_ptr, cell, value);
            };
            for (int i = start_row; i <= end_row; i++) {
                eval_row = i;
                colscript->setInt(i + 1, "i");
                ret = colscript->eval();
                if (!ret.isValid()) {
                    delete colscript;
                    return false;
                }
                QString text;
                if (isFormulaNumber(ret)) {
                    dates << formulaNumberToDateTime(col_ptr, ret.toDouble());
                    anyNumber = true;
                } else {
                    dates << QDateTime();
                    if (ret.canConvert(QVariant::String))
                        text = ret.toString();
                    if (!text.isEmpty()) {
                        isText[i - start_row] = true;
                        anyText = true;
                    }
                }
                texts << text;
            }
            if (readTooEarly()) {
                delete colscript;
                return circular();
            }
            if (!anyNumber) {
                // only texts or empty results: the text path as before
                bool anyChanged = (col_ptr->rowCount() <= end_row);
                for (int k = 0; !anyChanged && k < texts.size(); ++k)
                    anyChanged = col_ptr->asStringColumn()->textAt(start_row + k) != texts.at(k);
                s_formulaValuesDiffer = s_formulaValuesDiffer || anyChanged;
                if (!s_validateFormulaErrorsOnly && anyChanged)
                    col_ptr->asStringColumn()->replaceTexts(start_row, texts);
                break;
            }
            bool anyChanged = anyText || (col_ptr->rowCount() <= end_row);
            for (int k = 0; !anyChanged && k < span; ++k) {
                const int r = start_row + k;
                const bool newInvalid = !dates.at(k).isValid();
                if (col_ptr->isInvalid(r) != newInvalid
                    || (!newInvalid && col_ptr->dateTimeAt(r) != dates.at(k)))
                    anyChanged = true;
            }
            s_formulaValuesDiffer = s_formulaValuesDiffer || anyChanged;
            if (!anyChanged || s_validateFormulaErrorsOnly)
                break;
            const bool macro = anyText && d_future_table;
            if (macro)
                d_future_table->beginMacro(
                        tr("%1: apply formula to column").arg(name()));
            col_ptr->replaceDateTimes(start_row, dates);
            if (anyText) {
                int k = 0;
                while (k < span) {
                    if (!isText[k]) {
                        ++k;
                        continue;
                    }
                    int kEnd = k;
                    while (kEnd + 1 < span && isText[kEnd + 1])
                        ++kEnd;
                    col_ptr->asStringColumn()->replaceTexts(start_row + k,
                                                            texts.mid(k, kEnd - k + 1));
                    k = kEnd + 1;
                }
            }
            if (macro)
                d_future_table->endMacro();
            break;
        }
        default: {
            QStringList results;
            computed = [&](int row, double &value) {
                return MuParserScript::textNumber(results.at(row - start_row), value);
            };
            for (int i = start_row; i <= end_row; i++) {
                eval_row = i;
                colscript->setInt(i + 1, "i");
                ret = colscript->eval();
                if (!ret.isValid()) {
                    delete colscript;
                    return false;
                }
                if (ret.type() == QVariant::Double)
                    results << QLocale().toString(ret.toDouble(), 'g', 14);
                else if (ret.canConvert(QVariant::String))
                    results << ret.toString();
                else
                    results << QString();
            }
            if (readTooEarly()) {
                delete colscript;
                return circular();
            }
            bool anyChanged = (col_ptr->rowCount() <= end_row);
            if (!anyChanged) {
                for (int k = 0; k < results.size(); ++k) {
                    if (col_ptr->asStringColumn()->textAt(start_row + k) != results.at(k)) {
                        anyChanged = true;
                        break;
                    }
                }
            }
            s_formulaValuesDiffer = s_formulaValuesDiffer || anyChanged;
            if (!s_validateFormulaErrorsOnly && anyChanged)
                col_ptr->asStringColumn()->replaceTexts(start_row, results);
            break;
        }
        }
        delete colscript;
        return true;
    };
    bool allEvaluated = true;
    for (const Interval<int> &interval : formula_intervals) {
        if (evaluate(interval))
            continue;
        if (keepOldValues)
            return false;
        allEvaluated = false;
        emptyRows(interval);
        if (failedRows)
            failedRows->append(interval);
    }
    // rows of an interval further down that were read before they were calculated
    for (auto it = earlyReads.cbegin(); !s_validateFormulaErrorsOnly && it != earlyReads.cend();
         ++it) {
        double value = 0.0;
        const bool filled = MuParserScript::cellNumber(col_ptr, it.key(), value);
        if (sameAsRead(it.key(), filled, value))
            continue;
        if (allEvaluated)
            return circular();
        // read before its own formula failed: nothing of the column can be relied on
        for (const Interval<int> &interval : formula_intervals)
            emptyRows(interval);
        break;
    }
    return allEvaluated;
    }();
    if (!ok && errorOut && errorOut->isEmpty())
        *errorOut = tr("The formula could not be evaluated.");
    // a successful manual or automatic recalculation clears the error mark of the column
    if (ok && !only_selected_rows && !col_ptr->formulaError().isEmpty())
        setColumnFormulaError(col, QString());
    return ok;
}

namespace {
static ApplicationWindow *owningApplicationWindowForTable(const Table *tbl)
{
    const QObject *cur = tbl;
    while (cur) {
        if (const ApplicationWindow *aw = qobject_cast<const ApplicationWindow *>(cur))
            return const_cast<ApplicationWindow *>(aw);
        if (const QWidget *w = qobject_cast<const QWidget *>(cur)) {
            if (ApplicationWindow *winAw = qobject_cast<ApplicationWindow *>(w->window()))
                return winAw;
        }
        cur = cur->parent();
    }
    for (QWidget *tlw : QApplication::topLevelWidgets()) {
        if (ApplicationWindow *aw = qobject_cast<ApplicationWindow *>(tlw)) {
            if (aw->windowsList().contains(const_cast<Table *>(tbl)))
                return aw;
        }
    }
    return nullptr;
}

static QVector<int> collectFormulaColumnIndices(Table *tbl, int skipFirstCol, int skipCount,
                                                bool *outHasCrossTableRef = nullptr)
{
    if (outHasCrossTableRef)
        *outHasCrossTableRef = false;
    QVector<int> cols;
    if (!tbl || !tbl->d_future_table)
        return cols;
    for (const QPair<int, bool> &fc : tbl->formulaColumns()) {
        const int c = fc.first;
        if (skipCount > 0 && c >= skipFirstCol && c < skipFirstCol + skipCount)
            continue;
        cols.push_back(c);
        if (outHasCrossTableRef && fc.second)
            *outHasCrossTableRef = true;
    }
    return cols;
}

static bool s_inCrossTableAutoRecalc = false;

const char kLoadingProjectProperty[] = "_tg_loading_project"; // see Table::ProjectLoadBlocker

bool isProjectLoading(const Table *tbl)
{
    const ApplicationWindow *aw = owningApplicationWindowForTable(tbl);
    return aw && aw->property(kLoadingProjectProperty).toBool();
}

struct ScopedCrossTableRecalcGuard
{
    ScopedCrossTableRecalcGuard() { s_inCrossTableAutoRecalc = true; }
    ~ScopedCrossTableRecalcGuard() { s_inCrossTableAutoRecalc = false; }
};
} // namespace

const QVector<QPair<int, bool>> &Table::formulaColumns()
{
    // Called after every column write (dependent formula check) for this table and for every
    // other table of the project; reading all formulas each time made writing the columns of a
    // wide table quadratic. The epoch changes with any formula and any column insert/remove/move.
    const quint64 epoch = Column::formulaEpoch();
    const void *source = d_future_table.data();
    if (d_formula_columns_epoch == epoch && d_formula_columns_source == source)
        return d_formula_columns;
    d_formula_columns.clear();
    d_formula_columns_epoch = epoch;
    d_formula_columns_source = source;
    if (!d_future_table)
        return d_formula_columns;
    const int nCols = numCols();
    for (int c = 0; c < nCols; ++c) {
        Column *cp = column(c);
        if (!cp)
            continue;
        const QList<Interval<int>> ivs = cp->formulaIntervals();
        if (ivs.isEmpty())
            continue;
        bool colHasFormula = false;
        bool crossRef = false;
        for (const Interval<int> &iv : ivs) {
            const QString f = cp->formula(iv.start()).trimmed();
            if (!f.isEmpty()) {
                colHasFormula = true;
                if (f.contains(QLatin1Char('/'))
                    || f.contains(QLatin1String("tablecol"), Qt::CaseInsensitive)
                    || f.contains(QLatin1String("column__"), Qt::CaseInsensitive)) {
                    crossRef = true;
                }
            }
        }
        if (colHasFormula)
            d_formula_columns.append(qMakePair(c, crossRef));
    }
    return d_formula_columns;
}

namespace {
// Same-table column references of a formula: col("B"), col(B), col("B", i), cell("B", i),
// column("B"), col(2), column_(2), cell_(2, i). `selfRowRef` lists references that carry a row
// argument (cell(...) / col(name, row)): a column reading other rows of itself is a recursive
// series, not a circular reference. Returns false if some reference could not be resolved
// (e.g. col(j-1)); the caller then falls back to repeated passes.
static QStringList splitUnescapedFormulaPath(const QString &raw)
{
    QStringList parts;
    QString cur;
    for (int i = 0; i < raw.size(); ++i) {
        const QChar ch = raw.at(i);
        if (ch == QLatin1Char('\\') && i + 1 < raw.size()) {
            cur.append(raw.at(++i));
        } else if (ch == QLatin1Char('/')) {
            parts.append(cur);
            cur.clear();
        } else {
            cur.append(ch);
        }
    }
    parts.append(cur);
    return parts;
}

static QString decodeLegacyOrPathToken(const QString &s)
{
    QString out;
    out.reserve(s.size());
    for (int i = 0; i < s.size(); ++i) {
        const QChar ch = s.at(i);
        if (ch == QLatin1Char('\\') && i + 1 < s.size()) {
            const QChar next = s.at(i + 1);
            if (next == QLatin1Char('\\') || next == QLatin1Char('"')
                || next == QLatin1Char('/')) {
                out.append(next);
                ++i;
                continue;
            }
        }
        out.append(ch);
    }
    return out;
}

static int resolveFormulaColIndex(Table *tbl, const QString &name)
{
    if (!tbl || !tbl->d_future_table)
        return -1;
    Column *c = tbl->d_future_table->column(name, false);
    return c ? tbl->d_future_table->columnIndex(c) : -1;
}

// A column-reference function with its top-level arguments: parentheses, commas and quotes
// inside an argument belong to it, as in cell(max(i-1,1), "C").
struct FormulaRefCall
{
    QString fn;
    QStringList args; // trimmed
    QVector<QPair<int, int>> spans; // [start, end) of each argument in the formula
    bool hasRowBracket = false; // col(A)[i]
    // cell(row, col) / Cell(row, col), as opposed to cell("col", row)
    bool rowFirst() const
    {
        return fn == QLatin1String("Cell")
                || (fn == QLatin1String("cell") && !args.at(0).startsWith(QLatin1Char('"')));
    }
    bool isTableColumn() const
    {
        return fn == QLatin1String("tablecol") || fn == QLatin1String("column__");
    }
};

static bool isFormulaRefFunction(const QString &ident)
{
    static const QSet<QString> names{ QStringLiteral("col"),      QStringLiteral("column"),
                                      QStringLiteral("column_"),  QStringLiteral("column__"),
                                      QStringLiteral("cell"),     QStringLiteral("cell_"),
                                      QStringLiteral("Cell"),     QStringLiteral("wcol"),
                                      QStringLiteral("tablecol") };
    return names.contains(ident);
}

static int skipFormulaString(const QString &formula, int quotePos)
{
    int i = quotePos + 1;
    while (i < formula.size()) {
        if (formula.at(i) == QLatin1Char('\\') && i + 1 < formula.size()) {
            i += 2;
            continue;
        }
        if (formula.at(i++) == QLatin1Char('"'))
            break;
    }
    return i;
}

// Splits the arguments of the call whose '(' is at openPos; false without a closing ')'.
static bool parseFormulaRefCall(const QString &formula, const QString &fn, int openPos,
                                FormulaRefCall &call)
{
    call = FormulaRefCall();
    call.fn = fn;
    const int n = formula.size();
    int depth = 1;
    int argStart = openPos + 1;
    int i = argStart;
    while (i < n) {
        const QChar c = formula.at(i);
        if (c == QLatin1Char('"')) {
            i = skipFormulaString(formula, i);
            continue;
        }
        if (c == QLatin1Char('('))
            ++depth;
        else if (c == QLatin1Char(')'))
            --depth;
        if (depth == 0 || (depth == 1 && c == QLatin1Char(','))) {
            call.spans.append(qMakePair(argStart, i));
            call.args.append(formula.mid(argStart, i - argStart).trimmed());
            argStart = i + 1;
        }
        ++i;
        if (depth == 0) {
            while (i < n && formula.at(i).isSpace())
                ++i;
            call.hasRowBracket = i < n && formula.at(i) == QLatin1Char('[');
            return true;
        }
    }
    return false;
}

// Calls fn for every column-reference function, also those nested in the arguments of another
// one; strings and '#' comments are skipped (the script engine ignores comments, too).
template<typename Fn>
static void forEachFormulaRefCall(const QString &formula, Fn &&fn)
{
    const int n = formula.size();
    int i = 0;
    while (i < n) {
        const QChar c = formula.at(i);
        if (c == QLatin1Char('"')) {
            i = skipFormulaString(formula, i);
            continue;
        }
        if (c == QLatin1Char('#')) {
            while (i < n && formula.at(i) != QLatin1Char('\n'))
                ++i;
            continue;
        }
        if (!c.isLetterOrNumber() && c != QLatin1Char('_')) {
            ++i;
            continue;
        }
        const int start = i++;
        while (i < n && (formula.at(i).isLetterOrNumber() || formula.at(i) == QLatin1Char('_')))
            ++i;
        int open = i;
        while (open < n && formula.at(open).isSpace())
            ++open;
        if (open >= n || formula.at(open) != QLatin1Char('('))
            continue;
        const QString ident = formula.mid(start, i - start);
        FormulaRefCall call;
        if (isFormulaRefFunction(ident) && parseFormulaRefCall(formula, ident, open, call))
            fn(call);
        i = open + 1;
    }
}

// The text between the quotes when the whole argument is one string literal.
static bool quotedFormulaArgument(const QString &arg, QString &inner)
{
    if (arg.size() < 2 || !arg.startsWith(QLatin1Char('"'))
        || skipFormulaString(arg, 0) != arg.size() || !arg.endsWith(QLatin1Char('"')))
        return false;
    inner = arg.mid(1, arg.size() - 2);
    return true;
}

template<typename Fn>
static void forEachBareFormulaIdent(const QString &formula, Fn &&fn)
{
    const int n = formula.size();
    QHash<int, int> columnArgs; // start -> end of the column / table arguments of col(), cell() ...
    QSet<QString> assignedVars;
    int i = 0;
    while (i < n) {
        const auto skip = columnArgs.constFind(i);
        if (skip != columnArgs.cend() && *skip > i) {
            i = *skip;
            continue;
        }
        const QChar c = formula.at(i);
        if (c == QLatin1Char('"')) {
            ++i;
            while (i < n) {
                if (formula.at(i) == QLatin1Char('\\') && i + 1 < n) {
                    i += 2;
                    continue;
                }
                if (formula.at(i++) == QLatin1Char('"'))
                    break;
            }
            continue;
        }
        if (c == QLatin1Char('#')) {
            while (i < n && formula.at(i) != QLatin1Char('\n'))
                ++i;
            continue;
        }
        if (c.isDigit() || (c == QLatin1Char('.') && i + 1 < n && formula.at(i + 1).isDigit())) {
            while (i < n && (formula.at(i).isDigit() || formula.at(i) == QLatin1Char('.')))
                ++i;
            if (i < n && (formula.at(i) == QLatin1Char('e') || formula.at(i) == QLatin1Char('E'))) {
                int j = i + 1;
                if (j < n && (formula.at(j) == QLatin1Char('+') || formula.at(j) == QLatin1Char('-')))
                    ++j;
                if (j < n && formula.at(j).isDigit()) {
                    i = j;
                    while (i < n && formula.at(i).isDigit())
                        ++i;
                }
            }
            continue;
        }
        if (c.isLetter() || c == QLatin1Char('_')) {
            const int start = i++;
            while (i < n && (formula.at(i).isLetterOrNumber() || formula.at(i) == QLatin1Char('_')))
                ++i;
            const QString ident = formula.mid(start, i - start);
            int nextNonWs = i;
            while (nextNonWs < n && formula.at(nextNonWs).isSpace())
                ++nextNonWs;
            if (nextNonWs < n && formula.at(nextNonWs) == QLatin1Char('(')) {
                // The column (and table) argument of col/column/cell/tablecol/... is read by
                // forEachFormulaRefCall(); the row argument is an expression like any other.
                if (isFormulaRefFunction(ident)) {
                    FormulaRefCall call;
                    if (!parseFormulaRefCall(formula, ident, nextNonWs, call))
                        return;
                    const int colArg = (call.rowFirst() || call.isTableColumn()) ? 1 : 0;
                    for (int k = 0; k < call.spans.size(); ++k) {
                        if (k == colArg || (k == 0 && call.isTableColumn()))
                            columnArgs.insert(call.spans.at(k).first, call.spans.at(k).second);
                    }
                    i = nextNonWs + 1;
                }
                continue;
            }
            // Skip assignment LHS (ident = ... not followed by '==')
            if (nextNonWs < n && formula.at(nextNonWs) == QLatin1Char('=')
                && (nextNonWs + 1 >= n || formula.at(nextNonWs + 1) != QLatin1Char('='))) {
                assignedVars.insert(ident);
                continue;
            }
            // e[i] is the column e, e alone the constant (i[...] and j[...] are never columns)
            const bool hasBracket = (nextNonWs < n && formula.at(nextNonWs) == QLatin1Char('['));
            if (isReservedFormulaName(ident)
                && (!hasBracket || ident == QLatin1String("i") || ident == QLatin1String("j")))
                continue;
            if (assignedVars.contains(ident) && !hasBracket)
                continue; // the variable, not a column of that name
            fn(ident, start, i, hasBracket);
            continue;
        }
        ++i;
    }
}

// Column of an argument written without quotes: its name (as the script engine tries first), or
// its 1-based number, the only reading for the index functions column_(), cell_(), wcol().
static int resolveBareColumnArgument(Table *tbl, const QString &fn, const QString &arg)
{
    bool isNum = false;
    const int n = arg.toInt(&isNum);
    if (isNum
        && (fn == QLatin1String("column_") || fn == QLatin1String("cell_")
            || fn == QLatin1String("wcol") || fn == QLatin1String("column__")
            || fn == QLatin1String("tablecol")))
        return n - 1;
    const int byName = resolveFormulaColIndex(tbl, arg);
    return (byName < 0 && isNum) ? n - 1 : byName;
}

static bool collectSameTableRefs(Table *tbl, int ownCol, const QString &formula,
                                 QSet<int> &refs, bool &selfWithoutRow)
{
    bool allResolved = true;
    selfWithoutRow = false;
    forEachFormulaRefCall(formula, [&](const FormulaRefCall &call) {
        const QString &fn = call.fn;
        const bool tableColumn = call.isTableColumn();
        const bool rowFirst = call.rowFirst();
        if ((tableColumn || rowFirst) && call.args.size() != 2) {
            allResolved = false;
            return;
        }
        QString raw;
        if (tableColumn) {
            if (!quotedFormulaArgument(call.args.at(0), raw)) {
                allResolved = false;
                return;
            }
            if (decodeLegacyOrPathToken(raw) != tbl->name())
                return; // another table: handled by the cross-table passes
        }
        const QString &arg = call.args.at(tableColumn || rowFirst ? 1 : 0);
        const bool rowForm = rowFirst || fn.startsWith(QLatin1String("cell"))
                || (!tableColumn && call.args.size() > 1) || call.hasRowBracket;
        int idx = -1;
        if (!quotedFormulaArgument(arg, raw)) {
            idx = resolveBareColumnArgument(tbl, fn, arg);
        } else {
            // the whole text can be the column's name, "I/A" (see normalizeQuotedColumnArg())
            if (tableColumn || rowFirst || fn == QLatin1String("col") || fn == QLatin1String("cell"))
                idx = resolveFormulaColIndex(tbl, decodeLegacyOrPathToken(raw));
            if (idx < 0 && !tableColumn) {
                const QStringList parts = splitUnescapedFormulaPath(raw);
                if (parts.size() >= 2 && parts.at(parts.size() - 2) != tbl->name())
                    return; // another table: handled by the cross-table passes
                idx = resolveFormulaColIndex(tbl, parts.last());
            }
        }
        if (idx < 0 || idx >= tbl->numCols()) {
            allResolved = false;
            return;
        }
        if (idx == ownCol) {
            if (!rowForm)
                selfWithoutRow = true;
            return;
        }
        refs.insert(idx);
    });
    forEachBareFormulaIdent(formula, [&](const QString &ident, int, int, bool hasBracket) {
        const int idx = resolveFormulaColIndex(tbl, ident);
        if (idx < 0 || idx >= tbl->numCols())
            return;
        if (idx == ownCol) {
            if (!hasBracket)
                selfWithoutRow = true;
            return;
        }
        refs.insert(idx);
    });
    return allResolved;
}
static void collectCrossTableRefs(Table *ownerTbl, int ownCol, const QString &formula,
                                  const QHash<QString, Table *> &tablesByName,
                                  QSet<QPair<Table *, int>> &refs, bool &selfWithoutRow,
                                  bool &allResolved)
{
    selfWithoutRow = false;
    forEachFormulaRefCall(formula, [&](const FormulaRefCall &call) {
        const QString &fn = call.fn;
        const bool tableColumn = call.isTableColumn();
        const bool rowFirst = call.rowFirst();
        if ((tableColumn || rowFirst) && call.args.size() != 2) {
            allResolved = false;
            return;
        }
        Table *targetTbl = ownerTbl;
        QString raw;
        if (tableColumn) {
            targetTbl = quotedFormulaArgument(call.args.at(0), raw)
                    ? tablesByName.value(decodeLegacyOrPathToken(raw), nullptr)
                    : nullptr;
            if (!targetTbl) {
                allResolved = false;
                return;
            }
        }
        const QString &arg = call.args.at(tableColumn || rowFirst ? 1 : 0);
        const bool rowForm = rowFirst || fn.startsWith(QLatin1String("cell"))
                || (!tableColumn && call.args.size() > 1) || call.hasRowBracket;
        int idx = -1;
        if (!quotedFormulaArgument(arg, raw)) {
            idx = resolveBareColumnArgument(targetTbl, fn, arg);
        } else {
            // the whole text can be the column's name, "I/A" (see normalizeQuotedColumnArg())
            if (tableColumn || rowFirst || fn == QLatin1String("col") || fn == QLatin1String("cell"))
                idx = resolveFormulaColIndex(targetTbl, decodeLegacyOrPathToken(raw));
            if (idx < 0 && !tableColumn) {
                const QStringList parts = splitUnescapedFormulaPath(raw);
                if (parts.size() >= 2 && parts.at(parts.size() - 2) != ownerTbl->name()) {
                    targetTbl = tablesByName.value(parts.at(parts.size() - 2), nullptr);
                    if (!targetTbl) {
                        allResolved = false;
                        return;
                    }
                }
                idx = resolveFormulaColIndex(targetTbl, parts.last());
            }
        }
        if (idx < 0 || idx >= targetTbl->numCols()) {
            allResolved = false;
            return;
        }
        if (targetTbl == ownerTbl && idx == ownCol) {
            if (!rowForm)
                selfWithoutRow = true;
            return;
        }
        refs.insert(qMakePair(targetTbl, idx));
    });

    forEachBareFormulaIdent(formula, [&](const QString &ident, int, int, bool hasBracket) {
        const int idx = resolveFormulaColIndex(ownerTbl, ident);
        if (idx < 0 || idx >= ownerTbl->numCols())
            return;
        if (idx == ownCol) {
            if (!hasBracket)
                selfWithoutRow = true;
            return;
        }
        refs.insert(qMakePair(ownerTbl, idx));
    });
}
} // namespace

bool Table::formulaGivesValues(int col, const QVector<Table *> &available)
{
    const Column *c = column(col);
    if (!c || !scriptEnv || numRows() <= 0 || !c->formulaError().isEmpty())
        return false;
    const QString formula = c->formula(0);
    if (formula.trimmed().isEmpty())
        return false;
    int covered = 0;
    for (const Interval<int> &iv : c->formulaIntervals()) {
        if (c->formula(iv.start()) != formula)
            return false;
        covered += qMin(iv.end(), numRows() - 1) - iv.start() + 1;
    }
    if (covered < numRows())
        return false;

    QStringList names(name());
    for (Table *t : available)
        names << t->name();
    bool atHand = true;
    forEachFormulaRefCall(formula, [&](const FormulaRefCall &call) {
        QString raw;
        if (call.isTableColumn()) {
            atHand = atHand && quotedFormulaArgument(call.args.at(0), raw)
                    && names.contains(decodeLegacyOrPathToken(raw));
            return;
        }
        // "Src/y"; the whole text can be a column's name, too (see collectSameTableRefs())
        if (!quotedFormulaArgument(call.args.value(call.rowFirst() ? 1 : 0), raw)
            || resolveFormulaColIndex(this, decodeLegacyOrPathToken(raw)) >= 0)
            return;
        const QStringList parts = splitUnescapedFormulaPath(raw);
        atHand = atHand && (parts.size() < 2 || names.contains(parts.at(parts.size() - 2)));
    });
    if (!atHand)
        return false;

    QScopedValueRollback<bool> validateOnly(s_validateFormulaErrorsOnly, true);
    QScopedValueRollback<bool> differ(s_formulaValuesDiffer, false);
    return recalculateColumnInternal(col, false, true) && !s_formulaValuesDiffer;
}

void Table::setColumnFormulaError(int col, const QString &message)
{
    Column *c = column(col);
    if (!c || c->formulaError() == message)
        return;
    c->setFormulaError(message);
    if (d_future_table)
        emit d_future_table->headerDataChanged(Qt::Horizontal, col, col);
}

QList<int> Table::formulaErrorColumns() const
{
    QList<int> out;
    if (!d_future_table)
        return out;
    for (int c = 0; c < d_future_table->columnCount(); ++c) {
        if (Column *cp = d_future_table->column(c)) {
            if (!cp->formulaError().isEmpty())
                out << c;
        }
    }
    return out;
}

void Table::reportFormulaErrorsToUser(int focusCol) const
{
    if (!d_future_table)
        return;
    registerTableWorksheetTranslations();
    ApplicationWindow *aw = owningApplicationWindowForTable(this);
    if (!aw || !aw->statusBar())
        return;
    int errCol = -1;
    if (focusCol >= 0 && focusCol < d_future_table->columnCount()) {
        if (Column *cp = d_future_table->column(focusCol)) {
            if (!cp->formulaError().isEmpty())
                errCol = focusCol;
        }
    }
    if (errCol < 0) {
        const QList<int> errs = formulaErrorColumns();
        if (!errs.isEmpty())
            errCol = errs.first();
    }
    if (errCol >= 0) {
        if (Column *cp = d_future_table->column(errCol)) {
            aw->statusBar()->showMessage(
                    tr("Column formula error in %1: %2").arg(cp->name(), cp->formulaError()),
                    8000);
        }
    }
}

bool Table::evaluateCrossTableDag(const QVector<int> &localEvalCols, bool includeProjectTables)
{
    registerTableWorksheetTranslations();
    ApplicationWindow *aw = owningApplicationWindowForTable(this);
    QList<Table *> allTables;
    allTables.append(this);
    if (aw) {
        for (MyWidget *mw : aw->windowsList()) {
            if (!mw || mw == this || !mw->inherits("Table"))
                continue;
            Table *other = static_cast<Table *>(mw);
            if (!other->d_future_table || !other->scriptEnv)
                continue;
            allTables.append(other);
        }
    }

    QHash<QString, Table *> tablesByName;
    for (Table *t : allTables)
        tablesByName.insert(t->name(), t);

    struct DagNode
    {
        Table *tbl = nullptr;
        int col = -1;
        bool evaluate = false;
        bool markErrors = false;
        bool crossRef = false;
        bool unresolved = false;
        bool selfCircular = false;
    };

    QVector<DagNode> nodes;
    QHash<Table *, QHash<int, int>> nodeIndex;
    const QSet<int> localEvalSet(localEvalCols.begin(), localEvalCols.end());

    for (Table *t : allTables) {
        const bool isRoot = (t == this);
        // The rows of this table are being removed, inserted or sorted, column by column, and a
        // live statistics sheet that follows its columns brought us here. A formula column
        // calculated now would get the old number of rows back; all of them are calculated when
        // the table is finished (see scheduleOrRunDependentRecalc()).
        const bool changing = t->d_future_table && t->d_future_table->isFormulaRecalcDeferred();
        if (!isRoot && !t->autoRecalcFormulas() && includeProjectTables) {
            // Even when another table has auto-recalc disabled, include its formula nodes as
            // edges for cycle detection while leaving its evaluate flag false.
        }
        bool hasCross = false;
        const QVector<int> cols = collectFormulaColumnIndices(t, -1, 0, &hasCross);
        if (cols.isEmpty())
            continue;
        for (int c : cols) {
            DagNode n;
            n.tbl = t;
            n.col = c;
            if (isRoot) {
                n.evaluate = localEvalSet.contains(c);
                n.markErrors = includeProjectTables || localEvalSet.contains(c);
            } else {
                const bool hasErr = (t->column(c) && !t->column(c)->formulaError().isEmpty());
                n.evaluate = includeProjectTables
                        && (t->autoRecalcFormulas() || (s_validateFormulaErrorsOnly && hasErr))
                        && !t->d_in_auto_recalc && !changing && hasCross;
                n.markErrors = n.evaluate;
            }
            nodeIndex[t][c] = nodes.size();
            nodes.push_back(n);
        }
    }

    if (nodes.isEmpty())
        return false;

    QVector<QSet<int>> deps(nodes.size());
    QVector<QList<int>> users(nodes.size());
    QVector<bool> readsThis(nodes.size(), false);
    for (int i = 0; i < nodes.size(); ++i) {
        DagNode &n = nodes[i];
        Column *cp = n.tbl->column(n.col);
        if (!cp)
            continue;
        QSet<QPair<Table *, int>> rawRefs;
        bool resolved = true;
        for (const Interval<int> &iv : cp->formulaIntervals()) {
            const QString f = cp->formula(iv.start());
            if (f.contains(QLatin1Char('/'))
                || f.contains(QLatin1String("tablecol"), Qt::CaseInsensitive)
                || f.contains(QLatin1String("column__"), Qt::CaseInsensitive)) {
                n.crossRef = true;
            }
            bool selfNoRow = false;
            collectCrossTableRefs(n.tbl, n.col, f, tablesByName, rawRefs, selfNoRow, resolved);
            if (selfNoRow)
                n.selfCircular = true;
        }
        n.unresolved = !resolved;
        readsThis[i] = n.unresolved || n.tbl == this;
        for (const auto &ref : rawRefs) {
            readsThis[i] = readsThis[i] || ref.first == this;
            const int depIdx = nodeIndex.value(ref.first).value(ref.second, -1);
            if (depIdx >= 0 && !deps[i].contains(depIdx)) {
                deps[i].insert(depIdx);
                users[depIdx].append(i);
            }
        }
    }

    // While Undo is off (live statistics or the result sheet of a linked fit are written), only
    // the formulas that read this table: the others may depend on the user's edit that led here,
    // and recalculated now they would not be part of its Undo step.
    const Project *proj = d_future_table ? d_future_table->project() : nullptr;
    if (includeProjectTables && proj && proj->isUndoSuppressed()) {
        QList<int> stack;
        for (int i = 0; i < nodes.size(); ++i) {
            if (readsThis[i])
                stack << i;
        }
        while (!stack.isEmpty()) {
            for (int user : users[stack.takeLast()]) {
                if (!readsThis[user]) {
                    readsThis[user] = true;
                    stack << user;
                }
            }
        }
        for (int i = 0; i < nodes.size(); ++i) {
            if (!readsThis[i])
                nodes[i].evaluate = nodes[i].markErrors = false;
        }
    }

    QVector<int> indeg(nodes.size(), 0);
    for (int i = 0; i < nodes.size(); ++i)
        indeg[i] = deps[i].size();

    QList<int> ready;
    QVector<int> order;
    for (int i = 0; i < nodes.size(); ++i) {
        if (indeg[i] == 0 && !nodes[i].selfCircular)
            ready.append(i);
    }
    while (!ready.isEmpty()) {
        const int cur = ready.takeFirst();
        order.push_back(cur);
        for (int u : users[cur]) {
            if (--indeg[u] == 0 && !nodes[u].selfCircular)
                ready.append(u);
        }
    }

    QVector<bool> inOrder(nodes.size(), false);
    for (int idx : order)
        inOrder[idx] = true;

    auto reachesItself = [&](int start) -> bool {
        if (nodes[start].selfCircular)
            return true;
        QSet<int> seen;
        QList<int> stack = deps[start].values();
        while (!stack.isEmpty()) {
            const int x = stack.takeLast();
            if (x == start)
                return true;
            if (seen.contains(x))
                continue;
            seen.insert(x);
            stack << deps[x].values();
        }
        return false;
    };

    QHash<Table *, bool> prevGuards;
    QList<QMetaObject::Connection> conns;
    bool anyChanged = false;
    for (Table *t : allTables) {
        prevGuards.insert(t, t->d_in_auto_recalc);
        t->d_in_auto_recalc = true;
        if (t->d_future_table) {
            conns.append(QObject::connect(
                    t->d_future_table, &future::Table::dataChanged,
                    [&anyChanged](int, int, int, int) { anyChanged = true; }));
        }
    }

    QVector<int> orderPos(nodes.size(), -1);
    for (int p = 0; p < order.size(); ++p)
        orderPos[order[p]] = p;

    bool anyUnresolvedEval = false;
    QVector<bool> dirty(nodes.size(), false);
    auto evalPass = [&](bool onlyUnresolvedOrDirty) -> bool {
        bool passChanged = false;
        QVector<bool> nextDirty(nodes.size(), false);
        for (int pos = 0; pos < order.size(); ++pos) {
            const int idx = order[pos];
            const DagNode &n = nodes[idx];
            if (!n.evaluate)
                continue;
            if (onlyUnresolvedOrDirty && !n.unresolved && !dirty[idx])
                continue;
            if (n.unresolved)
                anyUnresolvedEval = true;
            bool colChanged = false;
            QMetaObject::Connection cc;
            if (n.tbl->d_future_table) {
                cc = QObject::connect(n.tbl->d_future_table, &future::Table::dataChanged,
                                      [&colChanged](int, int, int, int) { colChanged = true; });
            }
            QString err;
            if (n.tbl->recalculateColumnInternal(n.col, false, true, &err))
                n.tbl->setColumnFormulaError(n.col, QString());
            else
                n.tbl->setColumnFormulaError(n.col, tr("Formula error: %1").arg(err));
            if (cc)
                QObject::disconnect(cc);
            if (colChanged) {
                passChanged = true;
                anyChanged = true;
                for (int u : users[idx]) {
                    if (!nodes[u].evaluate)
                        continue;
                    if (orderPos[u] > pos)
                        dirty[u] = true;
                    else if (orderPos[u] >= 0)
                        nextDirty[u] = true;
                }
            }
        }
        dirty = std::move(nextDirty);
        return passChanged;
    };

    evalPass(false);
    if (anyUnresolvedEval) {
        const int maxPasses = qBound(1, order.size(), 16);
        for (int pass = 1; pass < maxPasses; ++pass) {
            if (!evalPass(true))
                break;
        }
    }

    for (const QMetaObject::Connection &c : conns)
        QObject::disconnect(c);
    for (auto it = prevGuards.cbegin(); it != prevGuards.cend(); ++it)
        it.key()->d_in_auto_recalc = it.value();

    for (int i = 0; i < nodes.size(); ++i) {
        if (inOrder[i])
            continue;
        const DagNode &n = nodes[i];
        if (!n.markErrors && !n.evaluate)
            continue;
        if (reachesItself(i)) {
            if (n.crossRef) {
                n.tbl->setColumnFormulaError(
                        n.col,
                        tr("Circular reference between worksheets: the values did not "
                           "settle and may be out of date."));
            } else {
                n.tbl->setColumnFormulaError(
                        n.col,
                        tr("Circular reference: the formula depends on its own result. "
                           "The values were not updated."));
            }
        } else {
            n.tbl->setColumnFormulaError(
                    n.col,
                    tr("Not updated: the formula uses a column with a circular reference."));
        }
    }
    return anyChanged;
}

namespace {
bool prepareRuntimeFormulaErrorRefresh(Table *t, QVector<int> &fColsOut)
{
    fColsOut.clear();
    if (!t || !t->d_future_table)
        return false;
    fColsOut = collectFormulaColumnIndices(t, -1, 0);
    if (!fColsOut.isEmpty())
        return true;
    if (ApplicationWindow *aw = owningApplicationWindowForTable(t)) {
        for (MyWidget *mw : aw->windowsList()) {
            if (mw && mw != t && mw->inherits("Table")) {
                bool hasCross = false;
                if (!collectFormulaColumnIndices(static_cast<Table *>(mw), -1, 0, &hasCross)
                             .isEmpty()
                    && hasCross) {
                    return true;
                }
            }
        }
    }
    return false;
}
} // namespace

bool Table::recalculateFormulaColumnsOrdered(const QVector<int> &fCols)
{
    registerTableWorksheetTranslations();
    // 1) dependency graph between all formula columns of this table (cycles through a column
    //    that was just edited must be found too); only `fCols` are evaluated
    const QVector<int> allCols = collectFormulaColumnIndices(this, -1, 0);
    const QSet<int> fSet(allCols.begin(), allCols.end());
    const QSet<int> evalSet(fCols.begin(), fCols.end());
    QHash<int, QSet<int>> deps; // column -> formula columns it reads
    QSet<int> selfCircular;
    bool allResolved = true;
    for (int c : allCols) {
        Column *cp = column(c);
        QSet<int> refs;
        for (const Interval<int> &iv : cp->formulaIntervals()) {
            bool selfNoRow = false;
            if (!collectSameTableRefs(this, c, cp->formula(iv.start()), refs, selfNoRow))
                allResolved = false;
            if (selfNoRow)
                selfCircular.insert(c);
        }
        deps[c] = refs & fSet;
    }

    // 2) topological order (Kahn); what is left over sits on or behind a cycle
    QHash<int, int> indeg;
    QHash<int, QList<int>> users;
    for (int c : allCols) {
        indeg[c] = deps[c].size();
        for (int d : deps[c])
            users[d] << c;
    }
    QList<int> ready, order;
    for (int c : allCols) {
        if (indeg[c] == 0 && !selfCircular.contains(c))
            ready << c;
    }
    while (!ready.isEmpty()) {
        const int c = ready.takeFirst();
        order << c;
        for (int u : users.value(c)) {
            if (--indeg[u] == 0 && !selfCircular.contains(u))
                ready << u;
        }
    }
    QSet<int> blocked;
    for (int c : allCols) {
        if (!order.contains(c))
            blocked.insert(c);
    }
    // a blocked column is circular if it can reach itself; otherwise it only depends on one
    auto reachesItself = [&](int start) -> bool {
        if (selfCircular.contains(start))
            return true;
        QSet<int> seen;
        QList<int> stack = deps.value(start).values();
        while (!stack.isEmpty()) {
            const int x = stack.takeLast();
            if (x == start)
                return true;
            if (seen.contains(x))
                continue;
            seen.insert(x);
            stack << deps.value(x).values();
        }
        return false;
    };

    bool anyChanged = false;
    QMetaObject::Connection conn = QObject::connect(
            d_future_table, &future::Table::dataChanged,
            [&anyChanged](int, int, int, int) { anyChanged = true; });

    auto evalOnce = [&]() {
        for (int c : order) {
            if (!evalSet.contains(c))
                continue;
            QString err;
            if (recalculateColumnInternal(c, false, true, &err))
                setColumnFormulaError(c, QString());
            else
                setColumnFormulaError(c, tr("Formula error: %1").arg(err));
        }
    };
    evalOnce();
    if (!allResolved) {
        // references we could not resolve statically (col(j-1), ...): repeat until stable
        for (int pass = 1; pass < allCols.size(); ++pass) {
            bool passChanged = false;
            QMetaObject::Connection pc = QObject::connect(
                    d_future_table, &future::Table::dataChanged,
                    [&passChanged](int, int, int, int) { passChanged = true; });
            evalOnce();
            QObject::disconnect(pc);
            if (!passChanged)
                break;
        }
    }
    QObject::disconnect(conn);

    for (int c : blocked) {
        if (reachesItself(c))
            setColumnFormulaError(
                    c, tr("Circular reference: the formula depends on its own result. "
                          "The values were not updated."));
        else
            setColumnFormulaError(
                    c, tr("Not updated: the formula uses a column with a circular reference."));
    }
    return anyChanged;
}

namespace {
//! The formula columns to calculate after an edit of `count` columns from `first` on: the other
//! ones, and an edited one whose formula reads an edited column. This is above all a column that
//! reads its own rows (a running sum): a value entered into it goes on into the rows below.
QVector<int> formulaColumnsAfterEdit(Table *tbl, int first, int count)
{
    QVector<int> cols = collectFormulaColumnIndices(tbl, first, count);
    if (count <= 0 || !tbl || !tbl->d_future_table)
        return cols;
    for (const QPair<int, bool> &fc : tbl->formulaColumns()) {
        const int c = fc.first;
        if (c < first || c >= first + count)
            continue;
        const Column *cp = tbl->column(c);
        QSet<QString> formulas;
        for (const Interval<int> &iv : cp->formulaIntervals())
            formulas.insert(cp->formula(iv.start()));
        QSet<int> refs;
        bool selfNoRow = false;
        bool readsEdited = false;
        for (const QString &formula : qAsConst(formulas))
            readsEdited = !collectSameTableRefs(tbl, -1, formula, refs, selfNoRow) || readsEdited;
        for (int ref : qAsConst(refs))
            readsEdited = readsEdited || (ref >= first && ref < first + count);
        if (readsEdited)
            cols.push_back(c);
    }
    return cols;
}
} // namespace

void Table::scheduleOrRunDependentRecalc(int changedFirstCol, int changedCount)
{
    if (!d_auto_recalc_formulas || d_in_auto_recalc || isUndoRedoReplaying() || !d_future_table
        || !scriptEnv) {
        return;
    }
    // A multi-column rewrite (sortColumns) is in progress: the table emits dataChanged() once
    // for all touched columns when it is finished, which brings us back here.
    if (d_future_table->isFormulaRecalcDeferred())
        return;
    // Masking rows does not change any formula result (formulas read masked cells too).
    if (d_future_table->isMaskingChangeInProgress() || isProjectLoading(this))
        return;

    QUndoStack *us = d_future_table->undoStack();
    const Project *proj = d_future_table->project();
    if (!us || (proj && proj->isUndoSuppressed()) || isUndoStackInMacro(us)) {
        // Not from inside the redo() that sent the signal: a column that reads its own rows is
        // written again, and Undo must take that back before the edit itself.
        QPointer<Table> self(this);
        AbstractAspect::runAfterCommand([self, changedFirstCol, changedCount]() {
            if (self)
                self->autoRecalculateDependentColumns(changedFirstCol, changedCount);
        });
        return;
    }

    // Signal arrived while no macro was open on QUndoStack: we are currently inside
    // cmd->undo() (via us->undo()), cmd->redo() (via us->redo()), or cmd->redo() inside an
    // unwrapped us->push(newCmd). Defer inspection until QUndoStack::indexChanged fires at
    // the end of undo()/redo()/push() so undo()/redo() NEVER push a new QUndoCommand or wipe Redo!
    if (d_pending_unwrapped_recalc) {
        if (changedCount <= 0 || d_pending_recalc_col_count <= 0) {
            d_pending_recalc_first_col = -1;
            d_pending_recalc_col_count = 0;
        } else {
            const int lo = qMin(d_pending_recalc_first_col, changedFirstCol);
            const int hi = qMax(d_pending_recalc_first_col + d_pending_recalc_col_count,
                                changedFirstCol + changedCount);
            d_pending_recalc_first_col = lo;
            d_pending_recalc_col_count = hi - lo;
        }
        return;
    }

    // Quick check: if neither this table nor any cross-referenced table has formulas, skip connecting.
    bool anyFormula = !formulaColumnsAfterEdit(this, changedFirstCol, changedCount).isEmpty();
    if (!anyFormula) {
        if (ApplicationWindow *aw = owningApplicationWindowForTable(this)) {
            for (MyWidget *mw : aw->windowsList()) {
                if (mw && mw != this && mw->inherits("Table")) {
                    bool hasCross = false;
                    if (!collectFormulaColumnIndices(static_cast<Table *>(mw), -1, 0, &hasCross).isEmpty()
                        && hasCross) {
                        anyFormula = true;
                        break;
                    }
                }
            }
        }
    }
    if (!anyFormula)
        return;

    d_pending_unwrapped_recalc = true;
    d_pending_recalc_first_col = changedFirstCol;
    d_pending_recalc_col_count = changedCount;

    const int preIdx = us->index();
    const int preCount = us->count();
    const QUndoCommand *preRedoCmd =
            (preIdx >= 0 && preIdx < preCount) ? us->command(preIdx) : nullptr;
    const QUndoCommand *preTopCmd =
            (preIdx > 0 && preIdx <= preCount) ? us->command(preIdx - 1) : nullptr;

    QPointer<Table> self(this);
    QPointer<QUndoStack> stackPtr(us);
    auto connHolder = std::make_shared<QMetaObject::Connection>();
    *connHolder = QObject::connect(
            us, &QUndoStack::indexChanged, this,
            [self, stackPtr, preIdx, preRedoCmd, preTopCmd, connHolder](int newIdx) {
                QObject::disconnect(*connHolder);
                if (!self)
                    return;
                const int firstCol = self->d_pending_recalc_first_col;
                const int colCnt = self->d_pending_recalc_col_count;
                self->d_pending_unwrapped_recalc = false;
                self->d_pending_recalc_first_col = -1;
                self->d_pending_recalc_col_count = 0;

                if (!stackPtr || Table::isUndoRedoReplaying() || !self->d_future_table)
                    return;

                // 1) Undo decreased index (note: when stack is at undoLimit, push keeps newIdx == preIdx
                //    while shifting command pointers so command(newIdx - 1) != preTopCmd).
                if (newIdx < preIdx) {
                    QVector<int> fCols;
                    if (prepareRuntimeFormulaErrorRefresh(self.data(), fCols)) {
                        QScopedValueRollback<bool> valGuard(s_validateFormulaErrorsOnly, true);
                        self->evaluateCrossTableDag(fCols, true);
                    }
                    return;
                }
                if (newIdx == preIdx && newIdx > 0 && newIdx <= stackPtr->count()
                    && stackPtr->command(newIdx - 1) == preTopCmd) {
                    return;
                }

                // 2) Redo advanced over the exact pre-existing QUndoCommand* that was at preIdx.
                if (newIdx > preIdx && preRedoCmd != nullptr && preIdx < stackPtr->count()
                    && stackPtr->command(preIdx) == preRedoCmd) {
                    QVector<int> fCols;
                    if (prepareRuntimeFormulaErrorRefresh(self.data(), fCols)) {
                        QScopedValueRollback<bool> valGuard(s_validateFormulaErrorsOnly, true);
                        self->evaluateCrossTableDag(fCols, true);
                    }
                    return;
                }

                // 3) Genuine unwrapped forward push(newCmd) completed: recalculate dependent formulas cleanly.
                self->d_future_table->beginMacro(
                        Table::tr("%1: apply formula to column").arg(self->name()));
                self->autoRecalculateDependentColumns(firstCol, colCnt);
                self->d_future_table->endMacro();
            });
}

void Table::autoRecalculateDependentColumns(int changedFirstCol, int changedCount)
{
    if (!d_auto_recalc_formulas || d_in_auto_recalc || isUndoRedoReplaying() || !d_future_table
        || !scriptEnv || isProjectLoading(this))
        return;

    const QVector<int> fCols = formulaColumnsAfterEdit(this, changedFirstCol, changedCount);
    if (s_inCrossTableAutoRecalc) {
        if (!fCols.isEmpty()) {
            d_in_auto_recalc = true;
            recalculateFormulaColumnsOrdered(fCols);
            d_in_auto_recalc = false;
        }
        return;
    }

    bool anyOtherCross = false;
    if (ApplicationWindow *aw = owningApplicationWindowForTable(this)) {
        for (MyWidget *mw : aw->windowsList()) {
            if (!mw || mw == this || !mw->inherits("Table"))
                continue;
            Table *other = static_cast<Table *>(mw);
            if (!other->autoRecalcFormulas() || other->d_in_auto_recalc || !other->d_future_table
                || !other->scriptEnv)
                continue;
            bool hasCrossRef = false;
            const QVector<int> otherCols = collectFormulaColumnIndices(other, -1, 0, &hasCrossRef);
            if (!otherCols.isEmpty() && hasCrossRef) {
                anyOtherCross = true;
                break;
            }
        }
    }

    if (!anyOtherCross) {
        if (!fCols.isEmpty()) {
            d_in_auto_recalc = true;
            recalculateFormulaColumnsOrdered(fCols);
            d_in_auto_recalc = false;
            reportFormulaErrorsToUser();
        }
        return;
    }

    ScopedCrossTableRecalcGuard crossGuard;
    evaluateCrossTableDag(fCols, true);
    reportFormulaErrorsToUser();
}

QString Table::saveCommands()
{
    // TODO: obsolete, remove for 0.3.0, only needed for template saving
    QString s = "<com>\n";
    for (int col = 0; col < numCols(); col++)
        if (!column(col)->formula(0).isEmpty()) {
            s += "<col nr=\"" + QString::number(col) + "\">\n";
            s += column(col)->formula(0);
            s += "\n</col>\n";
        }
    s += "</com>\n";
    return s;
}

QString Table::saveComments()
{
    // TODO: obsolete, remove for 0.3.0, only needed for template saving
    QString s = "Comments\t";
    for (int i = 0; i < numCols(); i++) {
        // The template format is one tab-separated line: a tab or line break inside a comment
        // would shift or cut off the following columns' comments (same policy as LongNames/Units).
        QString c = column(i)->comment();
        c.replace('\t', ' ').replace('\r', ' ').replace('\n', ' ');
        s += c + "\t";
    }
    return s + "\n";
}

QString Table::saveToString(const QString &geometry)
{
    QString s = "<table>\n";
    QString xml;
    if (d_future_table) {
        d_future_table->setAutoRecalcFormulas(d_auto_recalc_formulas);
        d_future_table->setProperty("_tg_sheet_label", property("_tg_sheet_label"));
        QXmlStreamWriter writer(&xml);
        d_future_table->save(&writer);
    }
    s += QString::number(xml.length()) + "\n"; // this is need in case there are newlines in the XML
    s += xml + "\n";
    s += geometry + "\n";
    s += "</table>\n";
    return s;
}

void Table::saveToDevice(QIODevice *device, const QString &geometry)
{
    QTextStream stream(device);
    stream.setCodec(QTextCodec::codecForName("UTF-8"));

    // write start tag
    stream << "<table>\n";
    stream.flush();

    // On Windows, writing to a QString has been observed to crash for large tables
    // (apparently due to excessive memory usage).
    // => use temporary file if possible
    QTemporaryFile tmp_file;
    QString tmp_string;
    if (d_future_table) {
        d_future_table->setAutoRecalcFormulas(d_auto_recalc_formulas);
        d_future_table->setProperty("_tg_sheet_label", property("_tg_sheet_label"));
        QXmlStreamWriter xml(&tmp_string);
        if (tmp_file.open())
            xml.setDevice(&tmp_file);
        d_future_table->save(&xml);
        if (tmp_file.isOpen() && (xml.hasError() || !tmp_file.flush())) {
            // The writer drops all text after half of a surrogate pair, which has no UTF-8 form,
            // and the disk for temporary files may be full: a string takes everything.
            tmp_file.close();
            tmp_string.clear();
            QXmlStreamWriter stringXml(&tmp_string);
            d_future_table->save(&stringXml);
        }
    }

    // write number of characters of QXmlStreamWriter's output
    // this is needed in case there are newlines in the XML
    int xml_chars = 0;
    if (tmp_file.isOpen()) {
        tmp_file.seek(0);
        QTextStream count(&tmp_file);
        count.setCodec(QTextCodec::codecForName("UTF-8"));
        while (!count.atEnd())
            xml_chars += count.read(1024).length();
    } else
        xml_chars = tmp_string.length();
    stream << xml_chars << "\n";
    stream.flush();

    // Copy QXmlStreamWriter's output to device
    if (tmp_file.isOpen()) {
        tmp_file.seek(0);
        qint64 bytes_read;
        char buffer[1024];
        while ((bytes_read = tmp_file.read(buffer, 1024)) > 0)
            device->write(buffer, bytes_read);
    } else
        stream << tmp_string;
    stream << "\n";

    // write geometry and end tag
    stream << geometry << "\n";
    stream << "</table>\n";
}

QString Table::saveHeader()
{
    // TODO: obsolete, remove for 0.3.0, only needed for template saving
    QString s = "header";
    for (int j = 0; j < numCols(); j++) {
        switch (column(j)->plotDesignation()) {
        case SciDAVis::X:
            s += "\t" + colLabel(j) + "[X]";
            break;
        case SciDAVis::Y:
            s += "\t" + colLabel(j) + "[Y]";
            break;
        case SciDAVis::Z:
            s += "\t" + colLabel(j) + "[Z]";
            break;
        case SciDAVis::xErr:
            s += "\t" + colLabel(j) + "[xEr]";
            break;
        case SciDAVis::yErr:
            s += "\t" + colLabel(j) + "[yEr]";
            break;
        default:
            s += "\t" + colLabel(j);
        }
    }
    return s += "\n";
}

int Table::firstXCol()
{
    for (int j = 0; j < numCols(); j++) {
        if (column(j)->plotDesignation() == SciDAVis::X)
            return j;
    }
    return -1;
}

void Table::setColComment(int col, const QString &s)
{
    if (Column *c = column(col))
        c->setComment(s);
}

void Table::setColName(int col, const QString &text)
{
    Column *c = column(col);
    if (!c)
        return;
    if (text.isEmpty() || c->name() == text) {
        c->setName(text);
        return;
    }
    // The macro lets handleAspectDescriptionChange rewrite the formula references to the
    // column as part of the same undo step.
    if (d_future_table)
        d_future_table->beginMacro(tr("%1: rename to %2").arg(c->name(), text));
    c->setName(text);
    if (d_future_table)
        d_future_table->endMacro();
}

QStringList Table::selectedColumns()
{
    // TODO for 0.3.0: extended selection support, Column * lists
    QStringList names;
    for (int i = 0; i < numCols(); i++) {
        if (isColumnSelected(i))
            names << name() + "_" + column(i)->name();
    }
    return names;
}

QStringList Table::YColumns()
{
    // TODO for 0.3.0: Column * list
    QStringList names;
    for (int i = 0; i < numCols(); i++) {
        if (column(i)->plotDesignation() == SciDAVis::Y)
            names << name() + "_" + column(i)->name();
    }
    return names;
}

QStringList Table::selectedYColumns()
{
    // TODO for 0.3.0: Column * list
    QStringList names;
    for (int i = 0; i < numCols(); i++) {
        if (isColumnSelected(i) && column(i)->plotDesignation() == SciDAVis::Y)
            names << name() + "_" + column(i)->name();
    }
    return names;
}

QStringList Table::selectedErrColumns()
{
    // TODO for 0.3.0: Column * list
    QStringList names;
    for (int i = 0; i < numCols(); i++) {
        if (isColumnSelected(i)
            && (column(i)->plotDesignation() == SciDAVis::xErr
                || column(i)->plotDesignation() == SciDAVis::yErr))
            names << name() + "_" + column(i)->name();
    }
    return names;
}

QStringList Table::drawableColumnSelection()
{
    // TODO for 0.3.0: Column * list
    QStringList names;
    for (int i = 0; i < numCols(); i++) {
        if (isColumnSelected(i) && column(i)->plotDesignation() == SciDAVis::Y)
            names << name() + "_" + column(i)->name();
    }

    for (int i = 0; i < numCols(); i++) {
        if (isColumnSelected(i)
            && (column(i)->plotDesignation() == SciDAVis::xErr
                || column(i)->plotDesignation() == SciDAVis::yErr))
            names << name() + "_" + column(i)->name();
    }
    return names;
}

QMap<int, QString> Table::selectedYLabels()
{
    // TODO for 0.3.0: Column * list
    QMap<int, QString> names;
    for (int i = 0; i < numCols(); i++) {
        if (isColumnSelected(i) && column(i)->plotDesignation() == SciDAVis::Y)
            names.insert(i, column(i)->name());
    }
    return names;
}

QStringList Table::columnsList()
{
    // TODO for 0.3.0: Column * list
    QStringList names;
    for (int i = 0; i < numCols(); i++)
        names << name() + "_" + column(i)->name();

    return names;
}

int Table::numSelectedRows()
{
    return selectedRowCount();
}

QString Table::unselectedRowsBetween()
{
    // the selected data columns, or all of them: these are the ones an analysis or a plot takes
    QList<Column *> cols, all;
    for (int c = 0; c < numCols(); ++c) {
        if (!column(c) || colPlotDesignation(c) == SciDAVis::X)
            continue;
        all << column(c);
        if (isColumnSelected(c, false))
            cols << column(c);
    }
    if (cols.isEmpty())
        cols = all;
    const auto left = [&](int row) {
        return !isRowSelected(row, false)
                && std::any_of(cols.cbegin(), cols.cend(), [row](const Column *col) {
                       return row < col->rowCount() && !col->isInvalid(row) && !col->isMasked(row);
                   });
    };
    QStringList gaps;
    const int last = lastSelectedRow(false);
    int start = -1;
    for (int r = firstSelectedRow(false); r >= 0 && r <= last; ++r) {
        if (left(r)) {
            if (start < 0)
                start = r;
        } else if (start >= 0) {
            gaps << (start == r - 1 ? QString::number(r)
                                    : QStringLiteral("%1-%2").arg(start + 1).arg(r));
            start = -1;
        }
    }
    if (gaps.size() > 5)
        gaps = gaps.mid(0, 3) << QStringLiteral("...") << gaps.last();
    return gaps.join(QStringLiteral(", "));
}

int Table::selectedColsNumber()
{
    return selectedColumnCount();
}

QString Table::colName(int col)
{ // returns the table name + horizontal header text
    Column *c = column(col);
    return c ? QString(name() + "_" + c->name()) : QString();
}

void Table::insertCols(int start, int count)
{
    if (d_future_table) {
        if (start < 0)
            start = 0;

        QList<Column *> cols;
        const QStringList names = d_future_table->nextSequentialColumnNames(count);
        for (const QString &nm : names)
            cols << new Column(nm, SciDAVis::ColumnMode::Numeric);
        d_future_table->insertColumns(start, cols);
    }
}

void Table::insertCol()
{
    if (d_future_table)
        d_future_table->insertEmptyColumns();
}

void Table::insertRow()
{
    if (d_future_table)
        d_future_table->insertEmptyRows();
}

void Table::addCol(SciDAVis::PlotDesignation pd)
{
    if (d_future_table) {
        d_future_table->beginMacro(tr("%1: add column").arg(name()));
        d_future_table->addColumn();
        column(d_future_table->columnCount() - 1)
                ->setColumnMode(SciDAVis::ColumnMode::Numeric); // in case we ever change the default
        column(d_future_table->columnCount() - 1)->setPlotDesignation(pd);
        d_future_table->endMacro();
    }
}

void Table::addColByUser(SciDAVis::PlotDesignation pd)
{
    if (d_future_table && d_future_table->canGrowTo(numRows(), qint64(numCols()) + 1))
        addCol(pd);
}

void Table::addColumns(int c)
{
    if (d_future_table) {
        QList<Column *> cols;
        const QStringList names = d_future_table->nextSequentialColumnNames(c);
        for (const QString &nm : names)
            cols << new Column(nm, SciDAVis::ColumnMode::Numeric);
        d_future_table->appendColumns(cols);
    }
}

void Table::clearCol()
{
    if (d_future_table)
        d_future_table->clearSelectedColumns();
}

namespace {
// A value (or nothing) written into cells by the user replaces the formulas of these cells, as
// typing a value does (TableModel::setData); otherwise the next recalculation of the column
// brings the old formula results back. Call it before the values are written: a column that reads
// its own rows (a running sum) is recalculated with each write.
void clearFormulas(Column *col, const Interval<int> &rows)
{
    if (!col->formulaIntervals().isEmpty())
        col->setFormula(rows, QString());
}
} // namespace

void Table::clearCell(int row, int col)
{
    Column *colPtr = column(col);
    if (!colPtr || row < 0 || row >= numRows())
        return;
    if (d_future_table)
        d_future_table->beginMacro(tr("%1: clear selected cell(s)").arg(name()));
    clearFormulas(colPtr, Interval<int>(row, row));
    if (colPtr->columnMode() == SciDAVis::ColumnMode::Text) {
        if (row < colPtr->rowCount()) {
            colPtr->setTextAt(row, QString());
            colPtr->setInvalid(row, false);
        }
    } else {
        if (d_future_table)
            d_future_table->setMixedCellTextWithUndo(colPtr, row, QString());
        else
            future::Table::setMixedCellText(colPtr, row, QString());
        colPtr->setInvalid(row, true);
    }
    if (d_future_table)
        d_future_table->endMacro();
}

void Table::deleteSelectedRows()
{
    if (d_future_table)
        d_future_table->removeSelectedRows();
}

void Table::cutSelection()
{
    if (d_future_table)
        d_future_table->cutSelection();
}

void Table::selectAllTable()
{
    selectAll();
}

void Table::deselect()
{
    d_view_widget->clearSelection();
}

void Table::clearSelection()
{
    if (!d_future_table)
        return;

    int firstRow = firstSelectedRow(false);
    int lastRow = lastSelectedRow(false);
    int firstCol = firstSelectedColumn(false);
    int lastCol = lastSelectedColumn(false);

    d_future_table->beginMacro(tr("%1: clear selected cell(s)").arg(name()));
    if (firstRow >= 0 && firstCol >= 0) {
        // One bulk command per run of selected cells in each column (instead of four Undo
        // commands per cell), limited to the column's own length so that short columns are
        // not extended, and honouring non-rectangular selections.
        const bool formulaMode = formulaModeActive();
        for (int c = firstCol; c <= lastCol && c < numCols(); ++c) {
            Column *colPtr = column(c);
            if (!colPtr)
                continue;
            const int rows = qMin(lastRow + 1, colPtr->rowCount());
            QList<Interval<int>> runs;
            int runStart = -1;
            for (int r = qMax(0, firstRow); r <= rows; ++r) {
                const bool sel = (r < rows) && isCellSelected(r, c);
                if (sel && runStart < 0)
                    runStart = r;
                else if (!sel && runStart >= 0) {
                    runs.append(Interval<int>(runStart, r - 1));
                    runStart = -1;
                }
            }
            for (int k = runs.size() - 1; k >= 0; --k) {
                const Interval<int> &i = runs.at(k);
                clearFormulas(colPtr, i);
                if (formulaMode) {
                    continue;
                } else if (colPtr->columnMode() == SciDAVis::ColumnMode::Text) {
                    QStringList empties;
                    for (int j = 0; j < i.size(); ++j)
                        empties << QString();
                    colPtr->replaceTexts(i.start(), empties);
                } else {
                    for (int r = i.start(); r <= i.end(); ++r)
                        d_future_table->setMixedCellTextWithUndo(colPtr, r, QString());
                    colPtr->setInvalid(i, true);
                }
            }
            if (!formulaMode) {
                const int maxSelRow = qMin(lastRow + 1, numRows());
                for (int r = qMax(0, firstRow); r < maxSelRow; ++r) {
                    if (isCellSelected(r, c) && future::Table::hasMixedCellText(colPtr, r))
                        d_future_table->setMixedCellTextWithUndo(colPtr, r, QString());
                }
            }
        }
    } else {
        int curRow = -1, curCol = -1;
        getCurrentCell(&curRow, &curCol);
        if (curRow >= 0 && curRow < numRows() && curCol >= 0 && curCol < numCols()) {
            Column *colPtr = column(curCol);
            if (colPtr
                && (curRow < colPtr->rowCount()
                    || future::Table::hasMixedCellText(colPtr, curRow))) {
                if (formulaModeActive())
                    colPtr->setFormula(curRow, QString());
                else
                    clearCell(curRow, curCol);
            }
        }
    }
    d_future_table->endMacro();
}

void Table::copySelection()
{
    if (d_future_table)
        d_future_table->copySelection();
}

void Table::copySelectionWithHeaders()
{
    if (d_future_table)
        d_future_table->copySelectionWithHeaders();
}

namespace {
bool resolveTableImportSource(const Table *tbl, QString &outPath, QString &outSheet, QString &outSep,
                              QString &outEnc, int &outIgnored, int &outUnitsRow)
{
    if (!tbl || !tbl->d_future_table)
        return false;
    outPath = tbl->d_future_table->importSourcePath();
    outSheet = tbl->d_future_table->importSourceSheet();
    outSep = tbl->d_future_table->importSourceSeparator();
    outEnc = tbl->d_future_table->importSourceEncoding();
    outIgnored = tbl->d_future_table->importSourceIgnoredLines();
    outUnitsRow = tbl->d_future_table->importSourceUnitsRow();
    if (!outPath.isEmpty())
        return true;

    const QString lbl = tbl->d_future_table->comment().trimmed();
    if (lbl.isEmpty())
        return false;
    const QRegularExpression sheetSuffixRx(QStringLiteral("^(.+)\\s+\\[([^\\[\\]]+)\\]$"));
    const QRegularExpressionMatch m = sheetSuffixRx.match(lbl);
    if (m.hasMatch()) {
        const QString cand = m.captured(1).trimmed();
        if (QFileInfo(cand).isFile()) {
            outPath = cand;
            outSheet = m.captured(2);
            return true;
        }
    }
    if ((lbl.contains(QLatin1Char('/')) || lbl.contains(QLatin1Char('\\')))
        && QFileInfo(lbl).isFile()) {
        outPath = lbl;
        return true;
    }
    return false;
}
} // namespace

bool Table::hasImportSource() const
{
    QString path, sheet, sep, enc;
    int ignored = 0, unitsRow = -1;
    return resolveTableImportSource(this, path, sheet, sep, enc, ignored, unitsRow);
}

bool Table::reimportFromSource()
{
    if (!d_future_table)
        return false;
    registerTableWorksheetTranslations();

    QString path, sheet, sep, enc;
    int ignoredLines = 0;
    int unitsRow = -1;
    if (!resolveTableImportSource(this, path, sheet, sep, enc, ignoredLines, unitsRow)
        || path.isEmpty()) {
        if (!ApplicationWindow::isNonInteractiveContext(this)) {
            SafeModal::information(this, tr("Import failed"),
                                   tr("No original source file is recorded for this worksheet."));
        }
        return false;
    }
    const QString numericLocaleName = d_future_table->importSourceNumericLocale();
    const int options = d_future_table->importSourceOptions();
    if (!QFileInfo::exists(path)) {
        const QString msg = tr("Source file not found:\n%1").arg(QDir::toNativeSeparators(path));
        if (!ApplicationWindow::isNonInteractiveContext(this))
            SafeModal::warning(this, tr("Import failed"), msg);
        return false;
    }

    const QString ext = QFileInfo(path).suffix().toLower();
    QList<Column *> newCols;
    if (ext == QLatin1String("xlsx") || ext == QLatin1String("xlsm")) {
        XlsxImport::Workbook wb;
        QString err;
        if (!XlsxImport::readWorkbook(path, wb, &err, sheet)) {
            if (!ApplicationWindow::isNonInteractiveContext(this))
                SafeModal::warning(this, tr("Import failed"), err);
            return false;
        }
        if (wb.sheets.isEmpty()) {
            const QString msg = tr("Sheet '%1' was not found in '%2'.")
                                        .arg(sheet, QDir::toNativeSeparators(path));
            if (!ApplicationWindow::isNonInteractiveContext(this))
                SafeModal::warning(this, tr("Import failed"), msg);
            return false;
        }
        newCols = XlsxImport::sheetToColumns(wb.sheets.first(), wb.date1904);
    } else {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            const QString msg = tr("Could not open the file: %1\n%2")
                                        .arg(QDir::toNativeSeparators(path), file.errorString());
            if (!ApplicationWindow::isNonInteractiveContext(this))
                SafeModal::warning(this, tr("Import failed"), msg);
            return false;
        }
        AsciiTableImportFilter filter;
        filter.set_first_row_names_columns(!(options & future::Table::ImportNoHeader));
        filter.set_convert_to_numeric(!(options & future::Table::ImportKeepText));
        filter.set_trim_whitespace(!(options & future::Table::ImportKeepSpaces));
        filter.set_simplify_whitespace(options & future::Table::ImportSimplifySpaces);
        filter.set_separator(sep);
        filter.set_encoding(enc);
        filter.set_units_row(unitsRow);
        if (ignoredLines > 0)
            filter.set_ignored_lines(ignoredLines);
        // Same decimal mark as the original import (German "1,5"); unrecorded = C locale.
        if (!numericLocaleName.isEmpty())
            filter.set_numeric_locale(QLocale(numericLocaleName));
        std::unique_ptr<future::Table> imported(
                static_cast<future::Table *>(filter.importAspect(file)));
        if (!imported) {
            if (!ApplicationWindow::isNonInteractiveContext(this)) {
                QString msg = tr("Could not parse data from file: %1")
                                      .arg(QDir::toNativeSeparators(path));
                const QString refusal = AsciiTableImportFilter::lastImportReport().refusal;
                if (!refusal.isEmpty())
                    msg += QStringLiteral("\n") + refusal;
                SafeModal::warning(this, tr("Import failed"), msg);
            }
            return false;
        }
        for (int i = 0; i < imported->columnCount(); ++i) {
            Column *src = imported->column(i);
            if (!src)
                continue;
            Column *cp = new Column(src->name(), src->columnMode());
            cp->copy(src);
            cp->setPlotDesignation(src->plotDesignation());
            cp->setLongName(src->longName());
            cp->setUnits(src->units());
            cp->setComment(src->comment());
            if (src->property("_tg_label_role").isValid())
                cp->setProperty("_tg_label_role", src->property("_tg_label_role"));
            newCols.append(cp);
        }
    }

    if (newCols.isEmpty()) {
        if (!ApplicationWindow::isNonInteractiveContext(this)) {
            SafeModal::warning(
                    this, tr("Import failed"),
                    tr("Could not parse data from file: %1").arg(QDir::toNativeSeparators(path)));
        }
        return false;
    }

    QHash<QString, SciDAVis::PlotDesignation> oldPdByName;
    QVector<SciDAVis::PlotDesignation> oldPdByIndex;
    oldPdByIndex.reserve(numCols());
    for (int i = 0; i < numCols(); ++i) {
        if (Column *cp = column(i)) {
            oldPdByName.insert(cp->name(), cp->plotDesignation());
            oldPdByIndex.push_back(cp->plotDesignation());
        } else {
            oldPdByIndex.push_back(SciDAVis::noDesignation);
        }
    }
    for (int i = 0; i < newCols.size(); ++i) {
        Column *nc = newCols.at(i);
        if (!nc)
            continue;
        if (oldPdByName.contains(nc->name()))
            nc->setPlotDesignation(oldPdByName.value(nc->name()));
        else if (i < oldPdByIndex.size())
            nc->setPlotDesignation(oldPdByIndex.at(i));
    }

    int maxRows = 0;
    for (Column *nc : newCols) {
        if (nc)
            maxRows = qMax(maxRows, nc->rowCount());
    }
    const int importedSpan = computeImportedColumnSpan(d_future_table);
    const int common = qMin(importedSpan, newCols.size());
    const int prevRows = numRows();

    QApplication::setOverrideCursor(Qt::WaitCursor);
    d_future_table->beginMacro(tr("%1: re-import from source").arg(name()));
    d_future_table->setRowCount(maxRows);
    // every name the table had before the import, the removed columns included
    const QStringList namesBeforeImport = colNames();
    if (importedSpan > newCols.size())
        d_future_table->removeColumns(newCols.size(), importedSpan - newCols.size());

    QVector<QString> targetNames(common);
    for (int i = 0; i < common; ++i) {
        Column *dst = d_future_table->column(i);
        Column *src = newCols.at(i);
        if (!dst || !src) {
            delete src;
            continue;
        }
        dst->clearFormulas();
        dst->clearMasks();
        // imported as text and changed to numbers in the worksheet since: stays numbers
        if ((options & future::Table::ImportKeepText)
            && src->columnMode() == SciDAVis::ColumnMode::Text
            && dst->columnMode() == SciDAVis::ColumnMode::Numeric)
            src->setColumnMode(SciDAVis::ColumnMode::Numeric);
        if (dst->columnMode() != src->columnMode())
            dst->setColumnMode(src->columnMode());
        dst->copy(src);
        targetNames[i] = src->name();
        dst->setPlotDesignation(src->plotDesignation());
        dst->setLongName(src->longName());
        dst->setUnits(src->units());
        dst->setComment(src->comment());
        dst->setLabelRole(src->property("_tg_label_role"));
        delete src;
    }

    // Two-pass rename prevents sibling collisions when columns are swapped or removed (e.g. [A,B]->[B,A]).
    // The columns are matched by name, so formula references keep the names they use; only the
    // names that are gone afterwards are rewritten (propagateRelabeledColumnNames below).
    const QStringList oldNames = colNamesInRange(0, common);
    std::optional<RenamePropagationBlocker> renameBlocker(std::in_place, this);
    int tmpIdx = 0;
    for (int i = 0; i < common; ++i) {
        Column *dst = d_future_table->column(i);
        if (!dst || targetNames[i].isEmpty() || dst->name() == targetNames[i])
            continue;
        QString tmpName;
        do {
            tmpName = QStringLiteral("__tg_reimp_tmp_%1").arg(tmpIdx++);
        } while (d_future_table->column(tmpName, false) != nullptr
                 || targetNames.contains(tmpName));
        dst->setName(tmpName);
    }
    for (int i = 0; i < common; ++i) {
        Column *dst = d_future_table->column(i);
        if (!dst || targetNames[i].isEmpty() || dst->name() == targetNames[i])
            continue;
        dst->setName(targetNames[i]);
    }
    renameBlocker.reset();

    if (newCols.size() > common) {
        QList<Column *> extraCols;
        extraCols.reserve(newCols.size() - common);
        for (int i = common; i < newCols.size(); ++i) {
            if (Column *nc = newCols.at(i))
                extraCols.append(nc);
        }
        if (!extraCols.isEmpty())
            d_future_table->insertColumns(common, extraCols);
    }
    propagateRelabeledColumnNames(oldNames, namesBeforeImport);
    d_future_table->setImportSource(path, sheet, sep, enc, ignoredLines, unitsRow,
                                    newCols.size(), numericLocaleName, options);
    const QVector<int> derivedCols =
            collectPreservedFormulaCols(d_future_table, newCols.size(), prevRows, maxRows);
    if (!derivedCols.isEmpty() && d_auto_recalc_formulas && !isUndoRedoReplaying()) {
        evaluateCrossTableDag(derivedCols, true);
        reportFormulaErrorsToUser(-1);
    }
    d_future_table->endMacro();
    QApplication::restoreOverrideCursor();
    notifyChanges();

    if (ApplicationWindow *aw = owningApplicationWindowForTable(this)) {
        for (MyWidget *mw : aw->windowsList()) {
            MultiLayer *ml = qobject_cast<MultiLayer *>(mw);
            if (!ml)
                continue;
            for (QWidget *gw : ml->graphPtrs()) {
                Graph *g = qobject_cast<Graph *>(gw);
                if (!g)
                    continue;
                bool graphUpdated = false;
                // setFullRange() reloads the curve's error bars, which may remove a curve and
                // shift the indices; walk a snapshot of the (never reused) curve keys instead.
                QVector<long> keys;
                for (int ci = 0; ci < g->curves(); ++ci)
                    keys.append(g->curveKey(ci));
                for (long key : keys) {
                    const int ci = g->curveIndex(key);
                    if (ci < 0)
                        continue;
                    DataCurve *dc = dynamic_cast<DataCurve *>(g->curve(ci));
                    if (!dc || dc->table() != this)
                        continue;
                    if (dc->startRow() == 0 && (prevRows <= 0 || dc->endRow() == prevRows - 1)) {
                        dc->setFullRange();
                        graphUpdated = true;
                    }
                }
                if (graphUpdated)
                    g->updatePlot();
            }
        }
    }

    bool anyMeta = false;
    for (int i = 0; i < numCols(); ++i) {
        autoExpandColumnWidthForHeader(i, false);
        if (Column *cp = column(i)) {
            if (!cp->longName().isEmpty() || !cp->units().isEmpty() || !cp->comment().isEmpty())
                anyMeta = true;
        }
    }
    if (anyMeta)
        showComments(true);
    if (ApplicationWindow *aw = owningApplicationWindowForTable(this)) {
        if (aw->statusBar()) {
            aw->statusBar()->showMessage(
                    tr("Re-imported from %1").arg(QDir::toNativeSeparators(path)), 5000);
        }
    }
    return true;
}

void Table::pasteSelection()
{
    pasteSelection(false);
}

void Table::pasteSelection(bool transposed)
{
    if (!d_future_table)
        return;
    const QClipboard *clipboard = QApplication::clipboard();
    if (!clipboard)
        return;
    CopiedCells copied;
    if (copied.read(clipboard->mimeData())) {
        QList<QStringList> grid;
        for (const QVector<CopiedCells::Cell> &row : qAsConst(copied.rows)) {
            QStringList cells;
            for (const CopiedCells::Cell &cell : row)
                cells << cell.text;
            grid << cells;
        }
        QApplication::setOverrideCursor(Qt::WaitCursor);
        pasteGrid(grid, transposed, &copied);
        QApplication::restoreOverrideCursor();
        return;
    }
    const QString rawText = clipboard->text();
    if (rawText.isEmpty())
        return;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    pasteText(rawText, transposed, clipboardSeparator(clipboard->mimeData()));
    QApplication::restoreOverrideCursor();
}

namespace {
// A number that overflows a double ("1e400") is a missing value, as in the text import;
// read as text it would make a header of the first row or a text column of the column.
bool isMissingPastedToken(const QString &s)
{
    return AsciiTableImportFilter::isMissingDataToken(s)
            || AsciiTableImportFilter::isOverflowNumberToken(s.trimmed());
}
} // namespace

bool Table::pasteText(const QString &rawText, bool transposed, QChar separator)
{
    if (!d_future_table || rawText.isEmpty())
        return false;

    QString normalized = rawText;
    if (normalized.startsWith(QChar(0xFEFF)))
        normalized.remove(0, 1);
    if (normalized.isEmpty())
        return false;
    normalized.replace("\r\n", "\n");
    normalized.replace('\r', '\n');

    // The separator first: a tab, else ',', else ';' outside quotes, else blanks. The quotes
    // are read by its rule (pastedQuoteOpensCell): RFC 4180 in separated text, the ditto mark
    // rule of R11V-02 in text split at its blanks (R13Y-01).
    const QChar pasteSep = separator.isNull() ? pastedSeparator(normalized) : separator;
    bool hasTab = pasteSep == QLatin1Char('\t');
    bool hasComma = pasteSep == QLatin1Char(',');
    bool hasSemicolon = pasteSep == QLatin1Char(';');

    // Excel copies a cell that starts with a double quote but holds no line break as it is
    // ("abc, 5" ...). Such an unterminated quote must not swallow the following cells and rows
    // into one field: when the quotes do not close, they are read as ordinary characters.
    const bool literalQuotes = pastedQuotesUnclosed(normalized, pasteSep);

    auto splitDelimitedLine = [literalQuotes](const QString &line, QChar sep) -> QStringList {
        if (literalQuotes || !line.contains(QLatin1Char('"'))) {
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
            return line.split(sep, Qt::KeepEmptyParts);
#else
            return line.split(sep, QString::KeepEmptyParts);
#endif
        }
        QStringList cells;
        const int n = line.size();
        int i = 0;
        while (true) {
            int scan = i;
            if (sep != QLatin1Char('\t')) {
                while (scan < n && line.at(scan) == QLatin1Char(' '))
                    ++scan;
            }
            if (scan < n && line.at(scan) == QLatin1Char('"')
                && pastedQuoteOpensCell(line, scan, sep)) {
                QString val;
                int p = scan + 1;
                while (p < n) {
                    if (line.at(p) == QLatin1Char('"')) {
                        if (p + 1 < n && line.at(p + 1) == QLatin1Char('"')) {
                            val.append(QLatin1Char('"'));
                            p += 2;
                        } else {
                            ++p;
                            break;
                        }
                    } else {
                        val.append(line.at(p++));
                    }
                }
                while (p < n && line.at(p) != sep) {
                    if (line.at(p) != QLatin1Char(' '))
                        val.append(line.at(p));
                    ++p;
                }
                cells.append(val);
                if (p < n && line.at(p) == sep) {
                    i = p + 1;
                    continue;
                }
                break;
            }
            int end = i;
            while (end < n && line.at(end) != sep)
                ++end;
            cells.append(line.mid(i, end - i));
            if (end < n && line.at(end) == sep) {
                i = end + 1;
                continue;
            }
            break;
        }
        return cells;
    };

    // records: a line break inside a quoted cell belongs to the cell (shared with
    // table.paste_tsv, R10Q-03)
    QStringList lines = splitPastedRecords(normalized, pasteSep);
    // The last line break opens no row. An empty line above it is an empty cell of a single column
    // ("1\n2\n\n\n" copied in Excel); below several columns (which have separators in an empty row)
    // it is none and is dropped from the grid.
    if (lines.size() > 1 && lines.last().isEmpty())
        lines.removeLast();
    const auto isMissingToken = isMissingPastedToken;

    auto isGroupedNumberToken = [](const QString &tok) -> bool {
        return isGroupedNumberTokenGlobal(tok);
    };
    auto unquoteCellTrim = [](const QString &raw) -> QString {
        QString cell = raw.trimmed();
        if (cell.size() >= 2 && cell.startsWith(QLatin1Char('"'))
            && cell.endsWith(QLatin1Char('"'))) {
            cell = cell.mid(1, cell.size() - 2)
                           .replace(QLatin1String("\"\""), QLatin1String("\""))
                           .trimmed();
        }
        return cell;
    };
    auto hasUnquotedComma = [](const QString &raw) -> bool {
        bool inQuotes = false;
        for (int i = 0; i < raw.size(); ++i) {
            const QChar ch = raw.at(i);
            if (ch == QLatin1Char('"'))
                inQuotes = !inQuotes;
            else if (ch == QLatin1Char(',') && !inQuotes)
                return true;
        }
        return false;
    };

    auto tryParseDouble = [](const QString &s, double &outVal) -> bool {
        return parseTableDoubleToken(s, outVal);
    };

    // Detect single-column paste containing thousand-grouped numbers (e.g. "12,345\n23,456" or
    // "Stress\n1,012\n1,030") when at most one column is selected, while splitting into CSV
    // columns whenever >= 2 columns are selected, any non-3-digit/decimal-first comma pair
    // appears (e.g. "10,20\n20,40" or "1.0,200\n2.0,400"), or the locale uses ',' as decimal.
    bool keepSingleColumn = false;
    bool stripSingleColGroupCommas = false;
    if (hasComma && !normalized.contains(QLatin1Char('"')) && isDecimalCommaLines(lines)
        && (selectedColumnCount(false) < 2 || normalized.contains(QLatin1Char(' '))))
        hasComma = false;
    if (!hasTab && hasComma && QLocale().decimalPoint() != QLatin1Char(',')) {
        int checkIdx = 0;
        while (checkIdx < lines.size()
               && (lines.at(checkIdx).trimmed().isEmpty()
                   || lines.at(checkIdx).trimmed().startsWith(QLatin1Char('#')))) {
            ++checkIdx;
        }
        const int postCommentIdx = checkIdx;
        // Allow up to 2 non-numeric header/unit lines only if they contain no unquoted comma
        for (int hStep = 0; hStep < 2 && checkIdx < lines.size(); ++hStep) {
            const QString rawHdr = lines.at(checkIdx).trimmed();
            if (rawHdr.isEmpty() || hasUnquotedComma(rawHdr))
                break;
            const QString uq = unquoteCellTrim(rawHdr);
            double dv = 0.0;
            if (isGroupedNumberToken(uq) || tryParseDouble(uq, dv) || isMissingToken(uq))
                break;
            ++checkIdx;
        }
        const int headerLineCount = checkIdx - postCommentIdx;
        bool allValidSingleCol = (checkIdx < lines.size());
        int groupedNumCount = 0;
        bool anyDecimalComma = false; // "0,125": the ',' of the column is the decimal mark
        int plainNumCount = 0;
        int nonEmptyDataCount = 0;
        bool anyUnquotedDataComma = false;
        for (int li = checkIdx; li < lines.size(); ++li) {
            const QString rawLine = lines.at(li).trimmed();
            if (rawLine.isEmpty())
                continue;
            ++nonEmptyDataCount;
            if (hasUnquotedComma(rawLine)) {
                anyUnquotedDataComma = true;
                if (rawLine.contains(QLatin1Char('"'))) {
                    allValidSingleCol = false;
                    break;
                }
            }
            const QString uq = unquoteCellTrim(rawLine);
            if (isGroupedNumberToken(uq)) {
                ++groupedNumCount;
                anyDecimalComma =
                        anyDecimalComma || AsciiTableImportFilter::isZeroBeforeSeparator(uq);
                continue;
            }
            if (uq.contains(QLatin1Char(','))) {
                allValidSingleCol = false;
                break;
            }
            if (isMissingToken(uq))
                continue;
            double dv = 0.0;
            bool okPlain = false;
            dv = QLocale::c().toDouble(uq, &okPlain);
            if (!okPlain) {
                allValidSingleCol = false;
                break;
            }
            ++plainNumCount;
            Q_UNUSED(dv);
        }
        const int selCols = selectedColumnCount(false);
        const bool explicitMultiColSelection =
                (selCols >= 2 && nonEmptyDataCount >= 1 && anyUnquotedDataComma);
        Q_UNUSED(headerLineCount);
        Q_UNUSED(plainNumCount);
        if (allValidSingleCol && groupedNumCount > 0 && !explicitMultiColSelection) {
            hasComma = false;
            hasSemicolon = false;
            keepSingleColumn = true;
            stripSingleColGroupCommas = !anyDecimalComma;
        }
    }

    // Strip leading '#' preamble lines above header/data (keep last '#' line if followed immediately by numeric row)
    if (!formulaModeActive() && lines.size() >= 2 && lines.first().trimmed().startsWith(QLatin1Char('#'))) {
        const int hashCount = pastedCommentLines(
                lines, keepSingleColumn ? QStringLiteral("\n")
                                        : hasTab ? QStringLiteral("\t")
                                                 : hasComma ? QStringLiteral(",")
                                                            : hasSemicolon ? QStringLiteral(";")
                                                                           : QStringLiteral(" "));
        if (hashCount > 0 && hashCount < lines.size()) {
            const QString firstNonHash = lines.at(hashCount).trimmed();
            QString firstCell = firstNonHash;
            if (hasTab)
                firstCell = firstNonHash.section(QLatin1Char('\t'), 0, 0).trimmed();
            else if (hasComma)
                firstCell = firstNonHash.section(QLatin1Char(','), 0, 0).trimmed();
            else if (hasSemicolon)
                firstCell = firstNonHash.section(QLatin1Char(';'), 0, 0).trimmed();
            double dv = 0.0;
            if ((tryParseDouble(firstCell, dv) && !std::isnan(dv))
                || (firstCell.startsWith(QLatin1Char('#')) && isMissingToken(firstCell))) {
                lines = lines.mid(hashCount - 1);
                lines[0] = lines[0].trimmed().mid(1).trimmed();
            } else {
                lines = lines.mid(hashCount);
            }
        }
        if (lines.isEmpty())
            return false;
    }

    // Without tab, comma or ';' the lines are split at their blanks (any Unicode space), a date
    // and its clock time staying one cell ("2026-12-11 10:20:30.000 5": two cells); words
    // without a number ("hello world") or a title over one column stay one cell per line
    // (R8X-02, R9P-01, R9P-02). The same rule as table.paste_tsv.
    if (!keepSingleColumn && !hasTab && !hasComma && !hasSemicolon
        && !pastedLinesSplitAtBlanks(lines))
        keepSingleColumn = true;

    const bool usedDelimitedSplit = hasTab || hasComma || hasSemicolon;
    QList<QStringList> grid;
    int maxCols = 0;
    for (const QString &line : lines) {
        QStringList rowCells;
        if (hasTab) {
            rowCells = splitDelimitedLine(line, QLatin1Char('\t'));
        } else if (hasComma) {
            rowCells = splitDelimitedLine(line, QLatin1Char(','));
        } else if (hasSemicolon) {
            rowCells = splitDelimitedLine(line, QLatin1Char(';'));
        } else if (keepSingleColumn) {
            rowCells << line.trimmed();
        } else {
            const QString trimmedLine = line.trimmed();
            if (trimmedLine.isEmpty())
                rowCells << QString();
            else
                rowCells = splitPastedLineAtBlanks(trimmedLine);
        }
        for (int i = 0; i < rowCells.size(); ++i) {
            QString cell = usedDelimitedSplit ? rowCells[i].trimmed() : unquoteCellTrim(rowCells[i]);
            if (stripSingleColGroupCommas && isGroupedNumberToken(cell))
                cell.remove(QLatin1Char(','));
            rowCells[i] = cell;
        }
        maxCols = qMax(maxCols, rowCells.size());
        grid.append(rowCells);
    }
    while (maxCols > 1 && grid.size() > 1 && lines.at(grid.size() - 1).isEmpty())
        grid.removeLast();
    return pasteGrid(grid, transposed);
}

bool Table::pasteGrid(QList<QStringList> grid, bool transposed, const CopiedCells *copied)
{
    const auto isMissingToken = isMissingPastedToken;
    auto tryParseDouble = [](const QString &s, double &outVal) -> bool {
        return parseTableDoubleToken(s, outVal);
    };
    int maxCols = 0;
    for (const QStringList &row : qAsConst(grid))
        maxCols = qMax(maxCols, row.size());

    if (transposed) {
        QList<QStringList> t;
        for (int c = 0; c < maxCols; ++c) {
            QStringList row;
            for (const QStringList &src : grid)
                row << ((c < src.size()) ? src.at(c) : QString());
            t << row;
        }
        maxCols = grid.size();
        grid = t;
    }

    int pastedRows = grid.size();
    int pastedCols = maxCols;
    const QVector<bool> pointGroups =
            AsciiTableImportFilter::pointGroupedColumns(grid, pastedCols);
    const QVector<bool> decimalComma =
            AsciiTableImportFilter::decimalCommaColumns(grid, pastedCols);
    if (pastedRows <= 0 || pastedCols <= 0)
        return false;
    // the cell copied in ToriGraph that stands at a place of the grid
    auto copiedCell = [&](int r, int c) -> const CopiedCells::Cell & {
        return transposed ? copied->rows.at(c).at(r) : copied->rows.at(r).at(c);
    };

    const QModelIndexList selIdxs = (d_view_widget && d_view_widget->selectionModel())
            ? d_view_widget->selectionModel()->selectedIndexes()
            : QModelIndexList();
    if (pastedRows == 1 && pastedCols == 1 && selIdxs.size() >= 2) {
        QMap<int, QList<int>> colRows;
        for (const QModelIndex &idx : selIdxs) {
            if (idx.isValid() && idx.column() >= 0 && idx.column() < numCols() && idx.row() >= 0
                && idx.row() < numRows()) {
                colRows[idx.column()].append(idx.row());
            }
        }
        if (!colRows.isEmpty()) {
            const QString scalarVal = grid[0].isEmpty() ? QString() : grid[0][0];
            const CopiedCells::Cell copiedScalar = copied ? copiedCell(0, 0) : CopiedCells::Cell();
            const bool isMissing = isMissingToken(scalarVal);
            double parsedNum = 0.0;
            bool isNumericVal = !isMissing && tryParseDouble(scalarVal, parsedNum)
                    && !std::isnan(parsedNum);
            if (copiedScalar.kind == CopiedCells::Number && std::isfinite(copiedScalar.value)) {
                parsedNum = copiedScalar.value;
                isNumericVal = true;
            }
            const bool isNonNumText = !isMissing && !isNumericVal;
            // copied from a text column: stays text ("001"), unless the column holds numbers
            const bool isTextCell =
                    copiedScalar.kind == CopiedCells::Text && !scalarVal.isEmpty();
            int droppedTextCells = 0;

            d_future_table->beginMacro(tr("%1: paste from clipboard").arg(name()));
            for (auto it = colRows.begin(); it != colRows.end(); ++it) {
                Column *colPtr = column(it.key());
                if (!colPtr)
                    continue;
                QList<int> rowsList = it.value();
                std::sort(rowsList.begin(), rowsList.end());
                rowsList.erase(std::unique(rowsList.begin(), rowsList.end()), rowsList.end());
                if (rowsList.isEmpty())
                    continue;

                QVector<Interval<int>> runs;
                int runStart = rowsList.first();
                int runPrev = runStart;
                for (int i = 1; i < rowsList.size(); ++i) {
                    const int r = rowsList.at(i);
                    if (r == runPrev + 1) {
                        runPrev = r;
                    } else {
                        runs.append(Interval<int>(runStart, runPrev));
                        runStart = runPrev = r;
                    }
                }
                runs.append(Interval<int>(runStart, runPrev));

                if (formulaModeActive()) {
                    for (const Interval<int> &iv : runs) {
                        colPtr->setFormula(iv, scalarVal);
                        colPtr->setInvalid(iv, false);
                    }
                    continue;
                }

                bool dropAsInvalid = false;
                if (colPtr->columnMode() == SciDAVis::ColumnMode::Numeric
                    && (isNonNumText || isTextCell)) {
                    QSet<int> targetSet;
                    for (int r : rowsList)
                        targetSet.insert(r);
                    bool otherNumbers = false;
                    for (int r = 0; r < colPtr->rowCount() && !otherNumbers; ++r) {
                        if (!targetSet.contains(r) && !colPtr->isInvalid(r))
                            otherNumbers = true;
                    }
                    if (!otherNumbers && colPtr->formulaIntervals().isEmpty()) {
                        // the texts left in the other empty cells stay, with Undo (R2A-01)
                        future::Table::convertColumnToTextKeepingMixed(colPtr);
                    } else if (isNonNumText) {
                        droppedTextCells += rowsList.size();
                        dropAsInvalid = true;
                    }
                }

                const bool hadRowFormulas = !colPtr->formulaIntervals().isEmpty();
                for (const Interval<int> &iv : runs) {
                    const int span = iv.size();
                    if (hadRowFormulas)
                        colPtr->setFormula(iv, QString()); // as typing a value (see below)
                    if (colPtr->columnMode() == SciDAVis::ColumnMode::Numeric) {
                        if (isMissing || dropAsInvalid) {
                            colPtr->setInvalid(iv, true);
                        } else {
                            QVector<qreal> vals(span, parsedNum);
                            colPtr->replaceValues(iv.start(), vals);
                        }
                        if (dropAsInvalid) {
                            // a text that is not a number is kept as the text of each empty
                            // cell, with Undo, as the paste of a cell range does (R3A-03)
                            for (int r = iv.start(); r <= iv.end(); ++r)
                                d_future_table->setMixedCellTextWithUndo(colPtr, r, scalarVal);
                        } else {
                            // the pasted cells drop a text left in them before (R2A-02)
                            d_future_table->dropMixedCellTextsInRows(colPtr, iv.start(),
                                                                     iv.end());
                        }
                    } else if (colPtr->columnMode() == SciDAVis::ColumnMode::Text) {
                        QStringList strs;
                        strs.reserve(span);
                        for (int k = 0; k < span; ++k)
                            strs << scalarVal;
                        colPtr->replaceTexts(iv.start(), strs);
                    } else {
                        QStringList strs;
                        strs.reserve(span);
                        const QString fillStr = isMissing ? QString() : scalarVal;
                        for (int k = 0; k < span; ++k)
                            strs << fillStr;
                        colPtr->asStringColumn()->replaceTexts(iv.start(), strs);
                        if (isMissing)
                            colPtr->setInvalid(iv, true);
                    }
                }
            }
            d_future_table->endMacro();

            if (droppedTextCells > 0) {
                registerTableWorksheetTranslations();
                if (ApplicationWindow *aw = owningApplicationWindowForTable(this)) {
                    aw->statusBar()->showMessage(
                            tr("%n pasted cell(s) were not numbers; their text is kept in the "
                               "numeric column.",
                               "", droppedTextCells),
                            10000);
                }
            }
            return true;
        }
    }

    int startRow = firstSelectedRow(false);
    int startCol = firstSelectedColumn(false);
    if (startRow < 0 || startCol < 0)
        getCurrentCell(&startRow, &startCol);
    if (startRow < 0)
        startRow = 0;
    if (startCol < 0)
        startCol = 0;

    d_future_table->beginMacro(tr("%1: paste from clipboard").arg(name()));

    int neededCols = startCol + pastedCols;
    if (neededCols > numCols())
        setNumCols(neededCols);

    auto stripOuterUnitBrackets = [](const QString &raw) -> QString {
        const QString s = raw.trimmed();
        if (s.size() >= 2) {
            if ((s.startsWith('(') && s.endsWith(')'))
                || (s.startsWith('[') && s.endsWith(']'))
                || (s.startsWith(QChar(0xFF08)) && s.endsWith(QChar(0xFF09)))
                || (s.startsWith(QChar(0xFF3B)) && s.endsWith(QChar(0xFF3D)))) {
                return s.mid(1, s.size() - 2).trimmed();
            }
        }
        return s;
    };

    int dataStartRow = 0;
    const int copiedHeaderRows = copied ? copied->headerRows : 0;
    if (startRow == 0 && !formulaModeActive() && !transposed && pastedRows >= 2
        && (!copied || copiedHeaderRows > 0)) {
        bool anyNumericTargetCol = false;
        for (int c = 0; c < pastedCols; ++c) {
            Column *colPtr = column(startCol + c);
            if (colPtr && colPtr->columnMode() == SciDAVis::ColumnMode::Numeric) {
                anyNumericTargetCol = true;
                break;
            }
        }
        auto rowNumericStatsOnNumCols = [&](int rIdx, bool &anyNum, bool &anyNonNumText) {
            anyNum = false;
            anyNonNumText = false;
            if (rIdx < 0 || rIdx >= pastedRows)
                return;
            for (int c = 0; c < pastedCols; ++c) {
                Column *colPtr = column(startCol + c);
                if (!colPtr)
                    continue;
                if (anyNumericTargetCol && colPtr->columnMode() != SciDAVis::ColumnMode::Numeric)
                    continue;
                const QString token = (c < grid[rIdx].size()) ? grid[rIdx][c].trimmed() : QString();
                if (token.isEmpty() || isMissingToken(token))
                    continue;
                double dv = 0.0;
                if (tryParseDouble(token, dv) && !std::isnan(dv))
                    anyNum = true;
                else
                    anyNonNumText = true;
            }
        };

        auto normalizeHeaderCell = [](QString s) -> QString {
            s.replace(QLatin1Char('\r'), QLatin1Char(' '));
            s.replace(QLatin1Char('\n'), QLatin1Char(' '));
            return s.simplified();
        };

        bool row0HasNumericOnNumCol = false;
        bool row0HasNonNumericHeaderOnNumCol = false;
        rowNumericStatsOnNumCols(0, row0HasNumericOnNumCol, row0HasNonNumericHeaderOnNumCol);
        auto allRowsPureNumericFrom = [&](int fromRow) -> bool {
            if (fromRow >= pastedRows)
                return false;
            bool sawAnyNum = false;
            for (int r = fromRow; r < pastedRows; ++r) {
                bool rNum = false, rTxt = false;
                rowNumericStatsOnNumCols(r, rNum, rTxt);
                if (rTxt)
                    return false;
                if (rNum)
                    sawAnyNum = true;
            }
            return sawAnyNum;
        };
        bool row0AllColsNonBlank = (pastedCols >= 2 && grid[0].size() >= pastedCols);
        for (int c = 0; row0AllColsNonBlank && c < pastedCols; ++c) {
            if (grid[0][c].trimmed().isEmpty())
                row0AllColsNonBlank = false;
        }
        const bool allowMixedHeaderRow0 = row0HasNonNumericHeaderOnNumCol && row0HasNumericOnNumCol
                && row0AllColsNonBlank
                && (allRowsPureNumericFrom(1)
                    || (pastedRows >= 3 && allRowsPureNumericFrom(2))
                    || (pastedRows >= 4 && allRowsPureNumericFrom(3)));
        if (copiedHeaderRows > 0
            || (row0HasNonNumericHeaderOnNumCol
                && (!row0HasNumericOnNumCol || allowMixedHeaderRow0))) {
            bool row1AnyNum = false;
            bool row1AnyNonNum = false;
            rowNumericStatsOnNumCols(1, row1AnyNum, row1AnyNonNum);
            auto rowHasUnitSyntax = [](const QString &raw) -> bool {
                const QString s = raw.trimmed();
                if (s.isEmpty() || s.size() > 24)
                    return false;
                if (s == QLatin1String("-") || s == QStringLiteral("\u2014")
                    || s == QStringLiteral("\u2013"))
                    return true;
                if ((s.startsWith(QLatin1Char('(')) && s.endsWith(QLatin1Char(')')))
                    || (s.startsWith(QLatin1Char('[')) && s.endsWith(QLatin1Char(']')))) {
                    return true;
                }
                for (const QChar ch : s) {
                    const ushort u = ch.unicode();
                    if (u == '/' || u == '^' || u == '%' || u == '*' || u == '-'
                        || u == 0x2030 || u == 0x00B0 || u == 0x2103 || u == 0x2109
                        || u == 0x03A9 || u == 0x03BC || u == 0x00B5 || u == 0x00C5
                        || u == 0x00B7 || u == 0x22C5 || u == 0x00B2 || u == 0x00B3
                        || u == 0x207B) {
                        return true;
                    }
                }
                return false;
            };
            struct RowUnitScan
            {
                int recognized = 0;
                int fallback = 0;
                int nonEmpty = 0;
                bool inlineHdrUnit = false;
            };
            auto scanRowUnits = [&](int rIdx) -> RowUnitScan {
                RowUnitScan res;
                for (int c = 0; c < pastedCols && c < grid[rIdx].size(); ++c) {
                    const QString t = grid[rIdx][c].trimmed();
                    if (t.isEmpty())
                        continue;
                    ++res.nonEmpty;
                    QString sn, ln, un;
                    AsciiTableImportFilter::splitHeaderNameAndUnits(t, sn, ln, un);
                    if (!ln.isEmpty() && !un.isEmpty() && ln != t)
                        res.inlineHdrUnit = true;
                    if (AsciiTableImportFilter::looksLikeUnitCell(t))
                        ++res.recognized;
                    else if (rowHasUnitSyntax(t))
                        ++res.fallback;
                }
                return res;
            };
            // A row with a label but without a value ("A1,,", "2024-01-01,N/A") is a record, not a
            // unit or comment row, by the rule all imports share
            // (AsciiTableImportFilter::classifyRowBelowNames).
            QVector<AsciiTableImportFilter::ColumnContent> contentBelow;
            for (int c = 0; c < pastedCols; ++c) {
                int nums = 0, texts = 0;
                for (int r = 2; r < pastedRows && r < 202; ++r) {
                    const QString tk = (c < grid[r].size()) ? grid[r][c].trimmed() : QString();
                    double dv = 0.0;
                    if (!tk.isEmpty() && !isMissingToken(tk))
                        ++(tryParseDouble(tk, dv) && !std::isnan(dv) ? nums : texts);
                }
                contentBelow << AsciiTableImportFilter::columnContent(nums, texts);
            }
            const bool numbersBelow =
                    contentBelow.contains(AsciiTableImportFilter::ColumnContent::Numbers);
            auto isRecordWithoutValue = [&](int rIdx) -> bool {
                if (!numbersBelow || rIdx >= pastedRows)
                    return false;
                QVector<bool> isNumber;
                for (const QString &cell : grid[rIdx]) {
                    double dv = 0.0;
                    isNumber << (!isMissingToken(cell.trimmed()) && tryParseDouble(cell, dv)
                                 && !std::isnan(dv));
                }
                if (isNumber.contains(true))
                    return false;
                using Row = AsciiTableImportFilter::RowBelowNames;
                const auto kind = AsciiTableImportFilter::classifyRowBelowNames(
                                          grid[rIdx], isNumber, contentBelow)
                                          .kind;
                if (kind != Row::Text)
                    return kind == Row::Data;
                QVector<QStringList> labels(pastedCols); // the texts in the rows after this one
                for (int r = rIdx + 1;
                     r < pastedRows && r <= rIdx + AsciiTableImportFilter::kLabelRows; ++r) {
                    for (int c = 0; c < pastedCols && c < grid[r].size(); ++c) {
                        double dv = 0.0;
                        if (!grid[r][c].trimmed().isEmpty() && !tryParseDouble(grid[r][c], dv))
                            labels[c] << grid[r][c];
                    }
                }
                return AsciiTableImportFilter::classifyRowBelowNames(grid[rIdx], isNumber,
                                                                     contentBelow, labels)
                        .record;
            };
            int headerRows = copiedHeaderRows;
            if (headerRows > 0) {
                // Copy with Headers: known
            } else if (row1AnyNum || isRecordWithoutValue(1)) {
                headerRows = 1;
            } else if (pastedRows >= 3 && !row1AnyNum) {
                bool row1HasUnitToken = row1AnyNonNum;
                if (!row1HasUnitToken) {
                    // Check if row 1 has '-' dimensionless unit markers while row 2 is numeric
                    for (int c = 0; c < grid[1].size(); ++c) {
                        const QString t1 = grid[1][c].trimmed();
                        if (t1 == QLatin1String("-") || t1 == QStringLiteral("\u2014"))
                            row1HasUnitToken = true;
                    }
                }
                bool row2AnyNum = false;
                bool row2AnyNonNum = false;
                int firstData = 2;
                while (isRecordWithoutValue(firstData))
                    ++firstData;
                rowNumericStatsOnNumCols(firstData, row2AnyNum, row2AnyNonNum);

                // Check 3-row Origin-style header (Long Name + Units + Comments) when row 2 is
                // also non-numeric text and row 3+ contains sufficient numeric data.
                if (pastedRows >= 4 && firstData == 2 && !row2AnyNum && row2AnyNonNum) {
                    int numFrom3 = 0;
                    int txtFrom3 = 0;
                    for (int r = 3; r < pastedRows; ++r) {
                        for (int c = 0; c < pastedCols; ++c) {
                            Column *colPtr = column(startCol + c);
                            if (!colPtr)
                                continue;
                            if (anyNumericTargetCol
                                && colPtr->columnMode() != SciDAVis::ColumnMode::Numeric)
                                continue;
                            const QString tk =
                                    (c < grid[r].size()) ? grid[r][c].trimmed() : QString();
                            if (tk.isEmpty() || isMissingToken(tk))
                                continue;
                            double dv = 0.0;
                            if (tryParseDouble(tk, dv) && !std::isnan(dv))
                                ++numFrom3;
                            else
                                ++txtFrom3;
                        }
                    }
                    bool row3AnyNum = false;
                    bool row3AnyNonNum = false;
                    rowNumericStatsOnNumCols(3, row3AnyNum, row3AnyNonNum);
                    const bool enoughDataFrom3 = (numFrom3 > 0)
                            && (pastedRows == 4 ? (row3AnyNum && !row3AnyNonNum)
                                                : (qint64(numFrom3) >= 9 * qint64(txtFrom3)));
                    if (enoughDataFrom3) {
                        const RowUnitScan u1 = scanRowUnits(1);
                        const RowUnitScan u2 = scanRowUnits(2);
                        const bool row1UnitLike = !u1.inlineHdrUnit
                                && (u1.recognized > 0 || u1.fallback > 0 || u1.nonEmpty == 0);
                        const bool row2StrictUnits =
                                (u2.nonEmpty > 0 && u2.recognized == u2.nonEmpty);
                        if (row1UnitLike && (u1.recognized >= u2.recognized || !row2StrictUnits))
                            headerRows = 3;
                    }
                }
                if (headerRows == 0 && row1HasUnitToken && row2AnyNum)
                    headerRows = 2;
            }

            if (headerRows >= 1 && headerRows <= 3) {
                auto isPureDigitsStr = [](const QString &s) -> bool {
                    if (s.isEmpty())
                        return false;
                    for (QChar ch : s) {
                        if (!ch.isDigit())
                            return false;
                    }
                    return true;
                };
                auto isValidAutoShortName = [&isPureDigitsStr](const QString &s) -> bool {
                    if (s.isEmpty() || isPureDigitsStr(s))
                        return false;
                    bool hasAlnum = false;
                    for (QChar ch : s) {
                        if (ch.isSpace())
                            return false;
                        const ushort u = ch.unicode();
                        if (u == ',' || u == ';' || u == '(' || u == ')' || u == '[' || u == ']'
                            || u == '/' || u == '\\' || u == ':' || u == '"' || u == '\'') {
                            return false;
                        }
                        if (ch.isLetterOrNumber())
                            hasAlnum = true;
                    }
                    return hasAlnum;
                };
                auto isColumnReferenced = [this](int colIdx) -> bool {
                    Column *cp = column(colIdx);
                    if (!cp)
                        return true;
                    const QString cName = cp->name();
                    const QString fullCol = name() + QLatin1Char('_') + cName;
                    ApplicationWindow *aw = owningApplicationWindowForTable(this);
                    QList<Table *> allTables;
                    if (aw) {
                        for (MyWidget *mw : aw->windowsList()) {
                            if (Table *t = qobject_cast<Table *>(mw))
                                allTables.append(t);
                            else if (MultiLayer *ml = qobject_cast<MultiLayer *>(mw)) {
                                for (QWidget *gw : ml->graphPtrs()) {
                                    Graph *g = qobject_cast<Graph *>(gw);
                                    if (!g)
                                        continue;
                                    for (int ci = 0; ci < g->curves(); ++ci) {
                                        if (auto *dc = dynamic_cast<DataCurve *>(g->curve(ci))) {
                                            if (dc->table() == this
                                                && (dc->xColumnName() == fullCol
                                                    || dc->yColumnName() == fullCol)) {
                                                return true;
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    } else {
                        allTables.append(this);
                    }
                    for (Table *t : allTables) {
                        for (int i = 0; i < t->numCols(); ++i) {
                            Column *oc = t->column(i);
                            if (!oc)
                                continue;
                            for (const Interval<int> &iv : oc->formulaIntervals()) {
                                const QString fx = oc->formula(iv.start());
                                if (fx.contains(QLatin1Char('"') + cName + QLatin1Char('"')))
                                    return true;
                            }
                        }
                    }
                    return false;
                };

                for (int c = 0; c < pastedCols; ++c) {
                    Column *colPtr = column(startCol + c);
                    if (!colPtr)
                        continue;
                    const QString h0 =
                            (c < grid[0].size()) ? normalizeHeaderCell(grid[0][c]) : QString();
                    QString shortCandidate;
                    if (headerRows == 1) {
                        if (!h0.isEmpty()) {
                            QString shortName, parsedLongName, parsedUnit;
                            AsciiTableImportFilter::splitHeaderNameAndUnits(
                                    h0, shortName, parsedLongName, parsedUnit);
                            colPtr->setLongName(parsedLongName.isEmpty() ? h0 : parsedLongName);
                            if (!parsedUnit.isEmpty())
                                colPtr->setUnits(parsedUnit);
                            shortCandidate = shortName;
                        }
                    } else {
                        const QString h1 =
                                (c < grid[1].size()) ? normalizeHeaderCell(grid[1][c]) : QString();
                        QString short0, long0, unit0;
                        AsciiTableImportFilter::splitHeaderNameAndUnits(h0, short0, long0, unit0);
                        const QString unit1 = stripOuterUnitBrackets(h1);
                        if (!h0.isEmpty()) {
                            colPtr->setLongName((!unit1.isEmpty() && unit0.isEmpty())
                                                        ? h0
                                                        : (long0.isEmpty() ? h0 : long0));
                            shortCandidate = short0;
                        }
                        if (!unit1.isEmpty())
                            colPtr->setUnits(unit1);
                        else if (!unit0.isEmpty())
                            colPtr->setUnits(unit0);
                        if (headerRows == 3) {
                            const QString h2 = (c < grid[2].size())
                                    ? normalizeHeaderCell(grid[2][c])
                                    : QString();
                            if (!h2.isEmpty())
                                colPtr->setComment(h2);
                        }
                    }
                    if (isPureDigitsStr(colPtr->name()) && isValidAutoShortName(shortCandidate)
                        && !isColumnReferenced(startCol + c)) {
                        QString uniqueShort = shortCandidate;
                        auto nameUsedElsewhere = [&](const QString &cand) -> bool {
                            for (int ci = 0; ci < numCols(); ++ci) {
                                if (ci == startCol + c)
                                    continue;
                                if (Column *oc = column(ci)) {
                                    if (oc->name() == cand)
                                        return true;
                                }
                            }
                            return false;
                        };
                        int suffix = 2;
                        while (nameUsedElsewhere(uniqueShort))
                            uniqueShort = QStringLiteral("%1_%2").arg(shortCandidate).arg(suffix++);
                        if (uniqueShort != colPtr->name())
                            colPtr->setName(uniqueShort);
                    }
                    autoExpandColumnWidthForHeader(startCol + c, false);
                }
                showComments(true);
                dataStartRow = headerRows;
            }
        }
    }

    const int dataRowCount = pastedRows - dataStartRow;
    int neededRows = startRow + qMax(1, dataRowCount);
    if (neededRows > numRows())
        setNumRows(neededRows);

    // Column-wise bulk writes: one replaceValues()/replaceTexts() per column plus one
    // setInvalid() for its empty cells, instead of one Undo command per cell (a 10,000-row
    // paste used to push tens of thousands of commands). Everything stays in this one macro.
    auto markInvalidRows = [](Column *colPtr, int firstRow, const QVector<bool> &invalid) {
        QList<Interval<int>> rows;
        for (int k = 0; k < invalid.size(); ++k) {
            if (invalid[k])
                rows.append(Interval<int>(firstRow + k, firstRow + k));
        }
        colPtr->setInvalid(rows);
    };
    // Pasted values replace the row formulas of the cells they land in, as typing a value into a
    // cell does (TableModel::setData); otherwise the next recalculation of the column silently
    // overwrites the pasted values with formula results.
    auto clearPastedRowFormulas = [&](Column *colPtr) {
        if (!colPtr->formulaIntervals().isEmpty())
            colPtr->setFormula(Interval<int>(startRow, startRow + dataRowCount - 1), QString());
    };
    int droppedTextCells = 0;
    for (int c = 0; c < pastedCols && dataRowCount > 0; ++c) {
        int targetCol = startCol + c;
        Column *colPtr = column(targetCol);
        if (!colPtr)
            continue;
        QStringList cells;
        cells.reserve(dataRowCount);
        for (int r = 0; r < dataRowCount; ++r) {
            const int srcRow = dataStartRow + r;
            cells << ((c < grid[srcRow].size()) ? grid[srcRow][c] : QString());
        }

        if (formulaModeActive()) {
            for (int r = 0; r < dataRowCount; ++r) {
                colPtr->setFormula(startRow + r, cells.at(r));
                colPtr->setInvalid(startRow + r, false);
            }
            continue;
        }

        // Cells copied in ToriGraph keep their type: the texts of a text column stay texts ("001"),
        // the numbers of a numeric column stay in a numeric one, whatever texts are among them.
        bool textSource = false;
        bool numberSource = false;
        if (copied) {
            bool onlyText = true, anyText = false;
            for (int r = 0; r < dataRowCount; ++r) {
                const CopiedCells::Cell &cell = copiedCell(dataStartRow + r, c);
                if (cell.kind == CopiedCells::Text)
                    anyText = anyText || !cell.text.isEmpty();
                else
                    onlyText = onlyText && cell.text.isEmpty();
                numberSource = numberSource || cell.kind == CopiedCells::Number;
            }
            textSource = onlyText && anyText;
            numberSource = numberSource && !anyText;
        }

        QVector<bool> invalid(dataRowCount, false);
        auto parsePasteColumnStats = [&](QVector<qreal> &values, int &numCells, int &textCells) {
            values.fill(0.0, dataRowCount);
            invalid.fill(false);
            numCells = 0;
            textCells = 0;
            for (int r = 0; r < dataRowCount; ++r) {
                const QString &cellStr = cells.at(r);
                const QString trimmed = cellStr.trimmed();
                double val = 0.0;
                if (copied && copiedCell(dataStartRow + r, c).kind == CopiedCells::Number
                    && std::isfinite(copiedCell(dataStartRow + r, c).value)) {
                    values[r] = copiedCell(dataStartRow + r, c).value; // all its digits
                    ++numCells;
                } else if (isMissingToken(cellStr)) {
                    invalid[r] = true;
                } else if (((pointGroups.value(c)
                             && AsciiTableImportFilter::parseGroupedNumber(
                                     trimmed.constData(), trimmed.size(), true, val))
                            || parseTableDoubleToken(trimmed, val, decimalComma.value(c)))
                           && !std::isnan(val) && std::isfinite(val)) {
                    values[r] = val;
                    ++numCells;
                } else {
                    invalid[r] = true;
                    ++textCells;
                }
            }
        };

        auto writeNumericAndMixedCells = [&](const QVector<qreal> &values) {
            clearPastedRowFormulas(colPtr);
            colPtr->replaceValues(startRow, values);
            markInvalidRows(colPtr, startRow, invalid);
            for (int r = 0; r < dataRowCount; ++r) {
                const QString &cellStr = cells.at(r);
                const QString nextMixed =
                        (invalid[r] && !isMissingToken(cellStr) && !cellStr.trimmed().isEmpty())
                        ? cellStr
                        : QString();
                if (d_future_table)
                    d_future_table->setMixedCellTextWithUndo(colPtr, startRow + r, nextMixed);
                else
                    future::Table::setMixedCellText(colPtr, startRow + r, nextMixed);
            }
        };

        if (colPtr->columnMode() == SciDAVis::ColumnMode::Numeric) {
            QVector<qreal> values;
            int numCells = 0;
            int textCells = 0;
            parsePasteColumnStats(values, numCells, textCells);
            if (textSource || (textCells > 0 && !numberSource)) {
                // Keep Numeric if >= 90% of non-missing pasted cells are finite numbers (stray
                // text becomes invalid/NaN). Otherwise convert to Text if no other numbers exist.
                const bool keepNumericByMajority = !textSource && (numCells > 0)
                        && (qint64(numCells) >= 9 * qint64(textCells));
                if (keepNumericByMajority) {
                    droppedTextCells += textCells;
                } else {
                    bool otherNumbers = false;
                    for (int r = 0; r < colPtr->rowCount() && !otherNumbers; ++r) {
                        if ((r < startRow || r >= startRow + dataRowCount) && !colPtr->isInvalid(r))
                            otherNumbers = true;
                    }
                    if (!otherNumbers && colPtr->formulaIntervals().isEmpty()) {
                        // the texts left in the empty cells outside the pasted rows stay, with
                        // Undo; the pasted rows are overwritten below (R2A-01)
                        future::Table::convertColumnToTextKeepingMixed(colPtr);
                    } else {
                        droppedTextCells += textCells;
                    }
                }
            }
            if (colPtr->columnMode() == SciDAVis::ColumnMode::Numeric) {
                writeNumericAndMixedCells(values);
                continue;
            }
            invalid.fill(false);
        } else if (colPtr->columnMode() == SciDAVis::ColumnMode::Text
                   && !textSource && !colPtr->property("_tg_label_role").toBool()
                   && colPtr->formulaIntervals().isEmpty()) {
            // Auto-recover from Text -> Numeric when overwriting all existing cells (or when no
            // non-numeric text exists outside the pasted range) and pasted data is >= 90% numeric.
            QVector<qreal> values;
            int numCells = 0;
            int textCells = 0;
            parsePasteColumnStats(values, numCells, textCells);
            const bool numericMajority =
                    (numCells > 0) && (qint64(numCells) >= 9 * qint64(textCells));
            if (numericMajority) {
                bool otherNonNumericText = false;
                if (!(startRow == 0 && startRow + dataRowCount >= colPtr->rowCount())) {
                    for (int r = 0; r < colPtr->rowCount(); ++r) {
                        if (r >= startRow && r < startRow + dataRowCount)
                            continue;
                        if (colPtr->isInvalid(r))
                            continue;
                        const QString t = colPtr->textAt(r).trimmed();
                        if (t.isEmpty() || isMissingToken(t))
                            continue;
                        double dv = 0.0;
                        if (!tryParseDouble(t, dv) || std::isnan(dv)) {
                            otherNonNumericText = true;
                            break;
                        }
                    }
                }
                if (!otherNonNumericText) {
                    colPtr->setColumnMode(SciDAVis::ColumnMode::Numeric);
                    if (textCells > 0)
                        droppedTextCells += textCells;
                    writeNumericAndMixedCells(values);
                    continue;
                }
            }
            invalid.fill(false);
        }

        clearPastedRowFormulas(colPtr);
        if (colPtr->columnMode() == SciDAVis::ColumnMode::Text) {
            colPtr->replaceTexts(startRow, cells);
        } else {
            for (int r = 0; r < dataRowCount; ++r) {
                if (isMissingToken(cells.at(r))) {
                    invalid[r] = true;
                    cells[r].clear();
                }
            }
            colPtr->asStringColumn()->replaceTexts(startRow, cells);
            markInvalidRows(colPtr, startRow, invalid);
        }
    }

    deselectAll();
    if (dataRowCount > 0) {
        setCellsSelected(startRow, startCol, startRow + dataRowCount - 1,
                         startCol + pastedCols - 1, true);
    }
    goToCell(startRow, startCol);

    d_future_table->endMacro();

    if (droppedTextCells > 0) {
        registerTableWorksheetTranslations();
        if (ApplicationWindow *aw = owningApplicationWindowForTable(this))
            aw->statusBar()->showMessage(
                    tr("%n pasted cell(s) were not numbers; their text is kept in the "
                       "numeric column.",
                       "", droppedTextCells),
                    10000);
    }
    return true;
}

void Table::fillSelectionDown()
{
    if (!d_future_table)
        return;
    int firstRow = firstSelectedRow(false);
    int lastRow = lastSelectedRow(false);
    int firstCol = firstSelectedColumn(false);
    int lastCol = lastSelectedColumn(false);
    const bool anySelected = (firstRow >= 0 && firstCol >= 0);
    if (!anySelected) {
        int r = -1, c = -1;
        getCurrentCell(&r, &c);
        firstRow = lastRow = r;
        firstCol = lastCol = c;
    }
    const auto hintSelection = [this]() {
        if (ApplicationWindow *app = owningApplicationWindowForTable(this))
            app->showUxHint(app->tr("Select the cell to copy and the cells below it first."));
    };
    if (firstRow < 0 || firstCol < 0) {
        hintSelection();
        return;
    }
    // Like Excel: with a single row selected, copy the row above into it.
    const bool rowAbove = (lastRow == firstRow);
    if (rowAbove && firstRow == 0) {
        hintSelection();
        return;
    }
    // The cells to fill: the selected ones only (a Ctrl selection has gaps). Each column takes
    // its own first selected cell.
    struct ColumnFill
    {
        int col;
        int srcRow;
        QList<Interval<int>> runs;
    };
    QVector<ColumnFill> fills;
    for (int c = firstCol; c <= lastCol && c < numCols(); ++c) {
        ColumnFill fill{ c, rowAbove ? firstRow - 1 : -1, {} };
        for (int r = firstRow; r <= lastRow; ++r) {
            if (anySelected && !isCellSelected(r, c))
                continue;
            if (fill.srcRow < 0)
                fill.srcRow = r;
            else if (!fill.runs.isEmpty() && fill.runs.last().end() == r - 1)
                fill.runs.last().setEnd(r);
            else
                fill.runs << Interval<int>(r, r);
        }
        if (!fill.runs.isEmpty() && column(c))
            fills << fill;
    }
    if (fills.isEmpty()) {
        hintSelection();
        return;
    }

    d_future_table->beginMacro(tr("%1: fill down").arg(name()));
    for (const ColumnFill &fill : fills) {
        const int c = fill.col;
        const int srcRow = fill.srcRow;
        Column *col = column(c);
        auto setFormulas = [&](const QString &formula) {
            for (const Interval<int> &iv : fill.runs)
                col->setFormula(iv, formula);
        };
        const QString srcFormula = col->formula(srcRow);
        if (formulaModeActive()) {
            setFormulas(srcFormula);
            continue;
        }
        if (!srcFormula.isEmpty()) {
            setFormulas(srcFormula);
            QList<Interval<int>> failed;
            if (recalculateColumnInternal(c, false, true, nullptr, &failed))
                continue;
            // the formula of another cell failed: the filled cells are calculated
            if (!failed.isEmpty()
                && std::none_of(failed.cbegin(), failed.cend(), [srcRow](const Interval<int> &iv) {
                       return iv.contains(srcRow);
                   }))
                continue;
        } else if (!col->formulaIntervals().isEmpty()) {
            setFormulas(QString());
        }
        const bool srcInvalid = col->isInvalid(srcRow);
        const bool numeric = col->columnMode() == SciDAVis::ColumnMode::Numeric;
        const double value = (numeric && !srcInvalid) ? col->valueAt(srcRow) : 0.0;
        const bool textColumn = col->columnMode() == SciDAVis::ColumnMode::Text;
        const QString text = (textColumn && !srcInvalid) ? col->textAt(srcRow) : QString();
        // (the date itself: its text need not show the year or the time)
        const QDateTime date =
                (numeric || textColumn || srcInvalid) ? QDateTime() : col->dateTimeAt(srcRow);
        for (const Interval<int> &iv : fill.runs) {
            if (numeric) {
                col->replaceValues(iv.start(), QVector<qreal>(iv.size(), value));
            } else if (textColumn) {
                QStringList texts;
                for (int k = 0; k < iv.size(); ++k)
                    texts << text;
                col->replaceTexts(iv.start(), texts);
            } else {
                QList<QDateTime> dates;
                for (int k = 0; k < iv.size(); ++k)
                    dates << date;
                col->replaceDateTimes(iv.start(), dates);
            }
            if (srcInvalid)
                col->setInvalid(iv, true);
        }
        // the filled cells take the source cell as it is shown: its number replaces a text left
        // in them, an empty source with a text left in it fills that text (D1-01)
        if (numeric) {
            const QVariantMap oldMixed = future::Table::mixedCellTextsMap(col);
            const QString srcMixed =
                    srcInvalid ? future::Table::mixedCellText(col, srcRow) : QString();
            if (!oldMixed.isEmpty() || !srcMixed.isEmpty()) {
                QVariantMap nextMixed = oldMixed;
                for (const Interval<int> &iv : fill.runs) {
                    for (int r = iv.start(); r <= iv.end(); ++r) {
                        if (srcMixed.isEmpty())
                            nextMixed.remove(QString::number(r));
                        else
                            nextMixed.insert(QString::number(r), srcMixed);
                    }
                }
                d_future_table->setMixedCellTextsMapWithUndo(col, nextMixed);
            }
        }
    }
    d_future_table->endMacro();
}

namespace {
bool cellTextMatches(const QString &cell, const QString &what, bool matchCase, bool wholeCell)
{
    const Qt::CaseSensitivity cs = matchCase ? Qt::CaseSensitive : Qt::CaseInsensitive;
    if (wholeCell)
        return cell.compare(what, cs) == 0;
    return cell.contains(what, cs);
}

QString cellRawEditString(Table *tbl, Column *col, int r, int c, bool formulaMode)
{
    if (!col || !tbl)
        return QString();
    if (formulaMode)
        return col->formula(r);
    if (col->isInvalid(r) || r >= col->rowCount())
        return QString();
    if (col->dataType() == SciDAVis::TypeDouble)
        return QLocale::c().toString(col->valueAt(r), 'g', QLocale::FloatingPointShortest);
    return tbl->text(r, c);
}

bool isDateColumn(const Column *col)
{
    return col->columnMode() == SciDAVis::ColumnMode::DateTime
            || col->columnMode() == SciDAVis::ColumnMode::Month
            || col->columnMode() == SciDAVis::ColumnMode::Day;
}

//! The date of row \a r after its displayed text was changed to \a now by Replace. What the
//! display format does not show (the date of "hh:mm", the time of "yyyy-MM-dd") stays as it is.
//! Invalid if \a now is no date.
QDateTime dateAfterReplace(Column *col, int r, const QString &now)
{
    // as if the text were typed into the cell
    AbstractSimpleFilter *in = col->inputFilter();
    const auto typed = [&](const QString &text) {
        const Column source(QStringLiteral("text"), QStringList(text));
        in->input(0, &source);
        const QDateTime dt = in->output(0)->dateTimeAt(0);
        in->input(0, col->asStringColumn());
        return dt;
    };
    const auto *out = qobject_cast<const DateTime2StringFilter *>(col->outputFilter());
    const QString format = out ? out->format() : QString();
    const QDateTime old = col->dateTimeAt(r);
    const QString shown = col->asStringColumn()->textAt(r);
    QDateTime was = QDateTime::fromString(shown, format);
    QDateTime is = QDateTime::fromString(now, format);
    if (was.toString(format) != shown || !is.isValid()) {
        is = typed(now);
        // a month or a day of the week is typed as its name or number, whatever the format
        if (col->columnMode() == SciDAVis::ColumnMode::DateTime)
            return is;
        was = typed(shown);
    }
    if (!old.isValid() || !was.isValid() || !is.isValid())
        return is;

    if (col->columnMode() == SciDAVis::ColumnMode::Day)
        return old.addDays(is.date().dayOfWeek() - was.date().dayOfWeek());
    // each part moves by as much as it changed in the text; a part that is not shown reads the
    // same in both texts
    const QDate d = old.date(), d0 = was.date(), d1 = is.date();
    const QTime t = old.time(), t0 = was.time(), t1 = is.time();
    const QDate month(d.year() + d1.year() - d0.year(), d.month() + d1.month() - d0.month(), 1);
    const QDate date(month.year(), month.month(),
                     qMin(d.day() + d1.day() - d0.day(), month.daysInMonth()));
    const QTime time(t.hour() + t1.hour() - t0.hour(), t.minute() + t1.minute() - t0.minute(),
                     t.second() + t1.second() - t0.second(), t.msec() + t1.msec() - t0.msec());
    if (!date.isValid() || !time.isValid())
        return QDateTime();
    return NumericDateTimeBaseFilter::localWallClock(QDateTime(date, time, Qt::UTC));
}
} // namespace

bool Table::findNextCell(const QString &what, bool matchCase, bool wholeCell)
{
    if (what.isEmpty() || numRows() <= 0 || numCols() <= 0)
        return false;
    int curRow = 0, curCol = -1;
    getCurrentCell(&curRow, &curCol);
    if (curRow < 0)
        curRow = 0;
    const bool formulaMode = formulaModeActive();
    const int rows = numRows(), cols = numCols();
    const long total = static_cast<long>(rows) * cols;
    long start = static_cast<long>(curRow) * cols + qMax(curCol, -1);
    for (long k = 1; k <= total; ++k) {
        const long pos = (start + k) % total;
        const int r = static_cast<int>(pos / cols);
        const int c = static_cast<int>(pos % cols);
        Column *col = column(c);
        if (!col || (!formulaMode && col->isInvalid(r)))
            continue;
        const QString raw = cellRawEditString(this, col, r, c, formulaMode);
        const QString disp = formulaMode ? raw : text(r, c);
        if (cellTextMatches(raw, what, matchCase, wholeCell)
            || (!disp.isEmpty() && disp != raw
                && cellTextMatches(disp, what, matchCase, wholeCell))) {
            deselectAll();
            goToCell(r, c);
            setCellSelected(r, c, true);
            return true;
        }
    }
    return false;
}

int Table::replaceAllCells(const QString &what, const QString &with, bool matchCase,
                           bool wholeCell, bool selectionOnly)
{
    if (what.isEmpty() || !d_future_table)
        return 0;
    registerTableWorksheetTranslations();
    const Qt::CaseSensitivity cs = matchCase ? Qt::CaseSensitive : Qt::CaseInsensitive;
    const bool formulaMode = formulaModeActive();

    struct PlannedEdit
    {
        int col = 0;
        int row = 0;
        QString nextVal;
        double numericVal = 0.0;
        QDateTime dateVal;
        bool isEmptyClear = false;
        bool isNumericValid = false;
    };
    QVector<PlannedEdit> edits;
    QSet<int> nonNumericConflictCols;

    for (int c = 0; c < numCols(); ++c) {
        Column *col = column(c);
        if (!col)
            continue;
        for (int r = 0; r < numRows(); ++r) {
            if ((!formulaMode && col->isInvalid(r)) || (selectionOnly && !isCellSelected(r, c)))
                continue;
            const QString old = cellRawEditString(this, col, r, c, formulaMode);
            if (!cellTextMatches(old, what, matchCase, wholeCell))
                continue;
            QString now = old;
            if (wholeCell)
                now = with;
            else
                now.replace(what, with, cs);
            if (now == old)
                continue;
            PlannedEdit pe;
            pe.col = c;
            pe.row = r;
            pe.nextVal = now;
            pe.isEmptyClear = now.trimmed().isEmpty()
                    || (!formulaMode && col->columnMode() != SciDAVis::ColumnMode::Text
                        && AsciiTableImportFilter::isMissingDataToken(now));
            if (!formulaMode && col->columnMode() == SciDAVis::ColumnMode::Numeric
                && !pe.isEmptyClear) {
                double dv = 0.0;
                if (parseTableDoubleToken(now, dv) && !std::isnan(dv)) {
                    pe.isNumericValid = true;
                    pe.numericVal = dv;
                } else {
                    nonNumericConflictCols.insert(c);
                }
            }
            if (!formulaMode && !pe.isEmptyClear && isDateColumn(col)) {
                pe.dateVal = dateAfterReplace(col, r, now);
                if (!pe.dateVal.isValid())
                    continue; // no date any more: the cell stays as it is
            }
            edits.append(pe);
        }
    }

    if (edits.isEmpty())
        return 0;

    QSet<int> colsToConvertToText;
    if (!nonNumericConflictCols.isEmpty() && !formulaMode) {
        if (!ApplicationWindow::isNonInteractiveContext(this)) {
            SafeWidgetGuard<QMessageBox> boxGuard{ QPointer<QMessageBox>(new QMessageBox(
                    QMessageBox::Warning, tr("Convert Numeric Column to Text?"),
                    tr("The replacement text is not numeric for %n column(s).\n"
                       "Convert those column(s) to Text so the replaced text is preserved?",
                       "", nonNumericConflictCols.size()),
                    QMessageBox::NoButton, this)) };
            if (!boxGuard.ptr)
                return 0;
            QPushButton *convertBtn =
                    boxGuard.ptr->addButton(tr("Convert to Text"), QMessageBox::AcceptRole);
            boxGuard.ptr->addButton(QMessageBox::Cancel);
            boxGuard.ptr->setDefaultButton(convertBtn);
            QPointer<Table> self(this);
            boxGuard.ptr->exec();
            if (!self || !boxGuard.ptr || !d_future_table)
                return 0;
            if (boxGuard.ptr->clickedButton() != convertBtn)
                return 0;
            colsToConvertToText = nonNumericConflictCols;
        } else {
            for (int c : nonNumericConflictCols) {
                Column *col = column(c);
                if (!col)
                    continue;
                QSet<int> targetedRows;
                for (const PlannedEdit &pe : edits) {
                    if (pe.col == c)
                        targetedRows.insert(pe.row);
                }
                bool otherNumbers = false;
                for (int r = 0; r < col->rowCount() && !otherNumbers; ++r) {
                    if (!targetedRows.contains(r) && !col->isInvalid(r))
                        otherNumbers = true;
                }
                if (!otherNumbers && col->formulaIntervals().isEmpty())
                    colsToConvertToText.insert(c);
            }
            QVector<PlannedEdit> filtered;
            filtered.reserve(edits.size());
            for (const PlannedEdit &pe : edits) {
                if (nonNumericConflictCols.contains(pe.col) && !colsToConvertToText.contains(pe.col)
                    && !pe.isEmptyClear && !pe.isNumericValid) {
                    continue;
                }
                filtered.append(pe);
            }
            edits = filtered;
            if (edits.isEmpty())
                return 0;
        }
    }

    int replaced = 0;
    d_future_table->beginMacro(tr("%1: replace").arg(name()));
    for (int c : colsToConvertToText) {
        if (Column *col = column(c))
            future::Table::convertColumnToTextKeepingMixed(col); // keeps the texts left (R2A-01)
    }
    for (const PlannedEdit &pe : edits) {
        Column *col = column(pe.col);
        if (!col)
            continue;
        if (!formulaMode)
            clearFormulas(col, Interval<int>(pe.row, pe.row));
        if (formulaMode) {
            col->setFormula(pe.row, pe.nextVal);
            col->setInvalid(pe.row, false);
        } else if (pe.isEmptyClear) {
            clearCell(pe.row, pe.col);
        } else if (col->columnMode() == SciDAVis::ColumnMode::Numeric) {
            col->setValueAt(pe.row, pe.numericVal);
            col->setInvalid(pe.row, false);
        } else if (col->columnMode() == SciDAVis::ColumnMode::Text) {
            col->setTextAt(pe.row, pe.nextVal);
            col->setInvalid(pe.row, false);
        } else {
            col->setDateTimeAt(pe.row, pe.dateVal);
        }
        ++replaced;
    }
    d_future_table->endMacro();
    return replaced;
}

void Table::showFindReplaceDialog(bool replace)
{
    registerTableWorksheetTranslations();
    if (!d_find_replace_dialog) {
        QDialog *dlg = new QDialog(this);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        QFormLayout *form = new QFormLayout();
        QLineEdit *findEdit = new QLineEdit(dlg);
        QLabel *replaceLabel = new QLabel(tr("Replace with:"), dlg);
        QLineEdit *replaceEdit = new QLineEdit(dlg);
        form->addRow(tr("Find:"), findEdit);
        form->addRow(replaceLabel, replaceEdit);
        QCheckBox *caseBox = new QCheckBox(tr("Match case"), dlg);
        QCheckBox *wholeBox = new QCheckBox(tr("Whole cell"), dlg);
        QCheckBox *selBox = new QCheckBox(tr("Selected cells only"), dlg);
        QLabel *status = new QLabel(dlg);
        QDialogButtonBox *buttons = new QDialogButtonBox(dlg);
        QPushButton *findBtn = buttons->addButton(tr("Find Next"), QDialogButtonBox::ActionRole);
        QPushButton *replaceOneBtn = buttons->addButton(tr("Replace"), QDialogButtonBox::ActionRole);
        QPushButton *replaceAllBtn =
                buttons->addButton(tr("Replace All"), QDialogButtonBox::ActionRole);
        buttons->addButton(QDialogButtonBox::Close);
        findBtn->setDefault(true);

        QVBoxLayout *vl = new QVBoxLayout(dlg);
        vl->addLayout(form);
        vl->addWidget(caseBox);
        vl->addWidget(wholeBox);
        vl->addWidget(selBox);
        vl->addWidget(status);
        vl->addWidget(buttons);

        d_find_replace_dialog = dlg;
        d_fr_find_edit = findEdit;
        d_fr_replace_label = replaceLabel;
        d_fr_replace_edit = replaceEdit;
        d_fr_case_box = caseBox;
        d_fr_whole_box = wholeBox;
        d_fr_sel_box = selBox;
        d_fr_status_label = status;
        d_fr_replace_one_btn = replaceOneBtn;
        d_fr_replace_all_btn = replaceAllBtn;

        connect(buttons, &QDialogButtonBox::rejected, dlg, &QDialog::close);
        connect(findBtn, &QPushButton::clicked, dlg, [this]() {
            if (!d_fr_find_edit || !d_fr_status_label)
                return;
            d_fr_status_label->setText(findNextCell(d_fr_find_edit->text(),
                                                    d_fr_case_box->isChecked(),
                                                    d_fr_whole_box->isChecked())
                                               ? QString()
                                               : tr("Not found."));
        });
        connect(replaceOneBtn, &QPushButton::clicked, dlg, [this]() {
            if (!d_fr_find_edit || !d_fr_replace_edit || !d_fr_status_label)
                return;
            QPointer<Table> self(this);
            const QString what = d_fr_find_edit->text();
            if (what.isEmpty())
                return;
            const bool matchCase = d_fr_case_box->isChecked();
            const bool wholeCell = d_fr_whole_box->isChecked();
            const bool formulaMode = formulaModeActive();
            int curRow = -1, curCol = -1;
            getCurrentCell(&curRow, &curCol);
            bool replacedCurrent = false;
            if (curRow >= 0 && curRow < numRows() && curCol >= 0 && curCol < numCols()) {
                Column *col = column(curCol);
                if (col && (formulaMode || !col->isInvalid(curRow))) {
                    const QString curRaw =
                            cellRawEditString(this, col, curRow, curCol, formulaMode);
                    if (cellTextMatches(curRaw, what, matchCase, wholeCell)) {
                        const Qt::CaseSensitivity cs =
                                matchCase ? Qt::CaseSensitive : Qt::CaseInsensitive;
                        const QString nextStr = wholeCell
                                ? d_fr_replace_edit->text()
                                : QString(curRaw).replace(what, d_fr_replace_edit->text(), cs);
                        const bool isEmptyClear = nextStr.trimmed().isEmpty()
                                || (!formulaMode && col->columnMode() != SciDAVis::ColumnMode::Text
                                    && AsciiTableImportFilter::isMissingDataToken(nextStr));
                        double dv = 0.0;
                        QDateTime date;
                        bool convertColToText = false;
                        bool canApply = true;
                        if (!formulaMode && !isEmptyClear && isDateColumn(col)) {
                            date = dateAfterReplace(col, curRow, nextStr);
                            canApply = date.isValid();
                        }
                        if (!formulaMode && col->columnMode() == SciDAVis::ColumnMode::Numeric
                            && !isEmptyClear) {
                            if (!parseTableDoubleToken(nextStr, dv) || std::isnan(dv)) {
                                if (!ApplicationWindow::isNonInteractiveContext(this)) {
                                    SafeWidgetGuard<QMessageBox> boxGuard{ QPointer<QMessageBox>(
                                            new QMessageBox(
                                                    QMessageBox::Warning,
                                                    tr("Convert Numeric Column to Text?"),
                                                    tr("The replacement text is not numeric for %n "
                                                       "column(s).\nConvert those column(s) to "
                                                       "Text so the replaced text is preserved?",
                                                       "", 1),
                                                    QMessageBox::NoButton, this)) };
                                    if (!boxGuard.ptr)
                                        return;
                                    QPushButton *convertBtn = boxGuard.ptr->addButton(
                                            tr("Convert to Text"), QMessageBox::AcceptRole);
                                    boxGuard.ptr->addButton(QMessageBox::Cancel);
                                    boxGuard.ptr->setDefaultButton(convertBtn);
                                    boxGuard.ptr->exec();
                                    if (!self || !boxGuard.ptr || !d_future_table
                                        || !d_fr_status_label)
                                        return;
                                    col = column(curCol);
                                    if (!col)
                                        return;
                                    if (boxGuard.ptr->clickedButton() != convertBtn)
                                        canApply = false;
                                    else
                                        convertColToText = true;
                                } else {
                                    canApply = false;
                                }
                            }
                        }
                        if (canApply && nextStr != curRaw) {
                            d_future_table->beginMacro(tr("%1: replace").arg(name()));
                            if (convertColToText)
                                future::Table::convertColumnToTextKeepingMixed(col);
                            if (!formulaMode)
                                clearFormulas(col, Interval<int>(curRow, curRow));
                            if (formulaMode) {
                                col->setFormula(curRow, nextStr);
                                col->setInvalid(curRow, false);
                            } else if (isEmptyClear) {
                                clearCell(curRow, curCol);
                            } else if (col->columnMode() == SciDAVis::ColumnMode::Numeric) {
                                col->setValueAt(curRow, dv);
                                col->setInvalid(curRow, false);
                            } else if (col->columnMode() == SciDAVis::ColumnMode::Text) {
                                col->setTextAt(curRow, nextStr);
                                col->setInvalid(curRow, false);
                            } else {
                                col->setDateTimeAt(curRow, date);
                            }
                            d_future_table->endMacro();
                            replacedCurrent = true;
                        }
                    }
                }
            }
            if (!self)
                return;
            const bool foundNext = findNextCell(what, matchCase, wholeCell);
            if (!self || !d_fr_status_label)
                return;
            if (!replacedCurrent && !foundNext)
                d_fr_status_label->setText(tr("Not found."));
            else if (replacedCurrent)
                d_fr_status_label->setText(tr("%n cell(s) replaced.", "", 1));
            else
                d_fr_status_label->setText(QString());
        });
        connect(replaceAllBtn, &QPushButton::clicked, dlg, [this]() {
            if (!d_fr_find_edit || !d_fr_replace_edit || !d_fr_status_label)
                return;
            QPointer<Table> guard(this);
            const int n = replaceAllCells(d_fr_find_edit->text(), d_fr_replace_edit->text(),
                                          d_fr_case_box->isChecked(), d_fr_whole_box->isChecked(),
                                          d_fr_sel_box->isChecked());
            if (!guard || !d_fr_status_label)
                return;
            d_fr_status_label->setText(tr("%n cell(s) replaced.", "", n));
        });
    }

    d_find_replace_dialog->setWindowTitle(
            replace ? tr("Find and Replace in Worksheet") : tr("Find in Worksheet"));
    if (d_fr_replace_label)
        d_fr_replace_label->setVisible(replace);
    if (d_fr_replace_edit)
        d_fr_replace_edit->setVisible(replace);
    if (d_fr_sel_box)
        d_fr_sel_box->setVisible(replace);
    if (d_fr_replace_one_btn)
        d_fr_replace_one_btn->setVisible(replace);
    if (d_fr_replace_all_btn)
        d_fr_replace_all_btn->setVisible(replace);
    if (d_fr_status_label)
        d_fr_status_label->clear();

    d_find_replace_dialog->show();
    d_find_replace_dialog->raise();
    d_find_replace_dialog->activateWindow();
    if (d_fr_find_edit) {
        d_fr_find_edit->setFocus();
        d_fr_find_edit->selectAll();
    }
}

void Table::removeCol()
{
    if (d_future_table)
        d_future_table->removeSelectedColumns();
}

void Table::removeCol(const QStringList &list)
{
    if (d_future_table && !list.isEmpty()) {
        d_future_table->beginMacro(tr("%1: remove %2 column(s)").arg(name()).arg(list.size()));
        foreach (QString colLabelName, list) {
            const int idx = colIndex(colLabelName);
            if (idx >= 0)
                d_future_table->removeColumns(idx, 1);
        }
        d_future_table->endMacro();
    }
}

int Table::numRows()
{
    return d_future_table ? d_future_table->rowCount() : 0;
}

int Table::numCols()
{
    return d_future_table ? d_future_table->columnCount() : 0;
}

int Table::rowCount()
{
    return d_future_table ? d_future_table->rowCount() : 0;
}

int Table::columnCount()
{
    return d_future_table ? d_future_table->columnCount() : 0;
}

bool Table::numberInText(const QString &text, double &out)
{
    const QString txt = text.trimmed();
    if (QLocale().decimalPoint() != QLatin1Char(',') && txt.contains(QLatin1Char(','))
        && (AsciiTableImportFilter::isZeroBeforeSeparator(txt) || !isGroupedNumberTokenGlobal(txt)))
        return false;
    return AsciiTableImportFilter::parseCellNumber(txt, out);
}

double Table::cell(int row, int col)
{
    Column *colPtr = column(col);
    if (!colPtr)
        return 0.0;
    if (!colPtr->isInvalid(row)) {
        if (colPtr->columnMode() == SciDAVis::ColumnMode::Text) {
            QString yval = colPtr->textAt(row);
            double dbval = 0.0;
            return numberInText(yval, dbval) ? dbval : std::numeric_limits<double>::quiet_NaN();
        }
        return colPtr->valueAt(row);
    } else
        return 0.0;
}

double Table::exactCellValue(int row, int col)
{
    const double noValue = std::numeric_limits<double>::quiet_NaN();
    Column *colPtr = column(col);
    if (!colPtr || colPtr->isInvalid(row))
        return noValue;
    if (colPtr->columnMode() == SciDAVis::ColumnMode::Numeric) {
        const double v = colPtr->valueAt(row);
        return std::isfinite(v) ? v : noValue;
    }
    if (colPtr->columnMode() != SciDAVis::ColumnMode::Text)
        return noValue;
    const QString txt = colPtr->textAt(row).trimmed();
    double v = 0.0;
    return numberInText(txt, v) && std::isfinite(v) ? v : noValue;
}

void Table::setCell(int row, int col, double val)
{
    Column *colPtr = column(col);
    if (!colPtr)
        return;
    const bool ownMacro = d_future_table && !colPtr->isFilling(); // else an empty command per cell
    if (ownMacro)
        d_future_table->beginMacro(tr("%1: change cell value(s)").arg(name()));
    if (d_future_table) {
        d_future_table->setMixedCellTextWithUndo(colPtr, row, QString());
    } else {
        future::Table::setMixedCellText(colPtr, row, QString());
    }
    colPtr->setValueAt(row, val);
    if (ownMacro)
        d_future_table->endMacro();
}

QString Table::text(int row, int col)
{
    Column *colPtr = column(col);
    if (!colPtr)
        return QString();
    if (colPtr->isInvalid(row))
        return future::Table::mixedCellText(colPtr, row);
    return colPtr->asStringColumn()->textAt(row);
}

void Table::setText(int row, int col, const QString &text)
{
    Column *colPtr = column(col);
    if (!colPtr)
        return;
    const bool ownMacro = d_future_table && !colPtr->isFilling(); // else an empty command per cell
    if (ownMacro)
        d_future_table->beginMacro(tr("%1: change cell value(s)").arg(name()));
    colPtr->asStringColumn()->setTextAt(row, text);
    if (ownMacro)
        d_future_table->endMacro();
}

void Table::importV0x0001XXHeader(QStringList header, bool keepUnderscores)
{
    if (!d_future_table)
        return;
    QStringList col_label = QStringList();
    QList<SciDAVis::PlotDesignation> col_plot_type = QList<SciDAVis::PlotDesignation>();
    for (int i = 0; i < header.count(); i++) {
        if (header[i].isEmpty())
            continue;

        QString s = header[i];
        if (!keepUnderscores)
            s.replace("_", "-");
        if (s.contains("[X]")) {
            col_label << s.remove("[X]");
            col_plot_type << SciDAVis::X;
        } else if (s.contains("[Y]")) {
            col_label << s.remove("[Y]");
            col_plot_type << SciDAVis::Y;
        } else if (s.contains("[Z]")) {
            col_label << s.remove("[Z]");
            col_plot_type << SciDAVis::Z;
        } else if (s.contains("[xEr]")) {
            col_label << s.remove("[xEr]");
            col_plot_type << SciDAVis::xErr;
        } else if (s.contains("[yEr]")) {
            col_label << s.remove("[yEr]");
            col_plot_type << SciDAVis::yErr;
        } else {
            col_label << s;
            col_plot_type << SciDAVis::noDesignation;
        }
    }
    const ScopedProjectUndoStep oneStep(d_future_table->project());
    QList<Column *> quarantine;
    for (int i = 0; i < col_label.count() && i < d_future_table->columnCount(); i++)
        quarantine << column(i);
    int i = 0;
    foreach (Column *col, quarantine) {
        d_future_table->removeChild(col, true);
        // setting column name while col is still part of table triggers renaming
        // to prevent name clashes
        col->setName(col_label.at(i));
        col->setPlotDesignation(col_plot_type.at(i));
        i++;
    }
    d_future_table->appendColumns(quarantine);
}

void Table::setHeader(QStringList header)
{
    if (!d_future_table)
        return;
    // The columns leave the table and come back: an Undo that stopped in between left a table with
    // some of its columns only.
    const ScopedProjectUndoStep oneStep(d_future_table->project());
    QList<Column *> quarantine;
    for (int i = 0; i < header.count() && i < d_future_table->columnCount(); i++)
        quarantine << column(i);
    int i = 0;
    foreach (Column *col, quarantine) {
        d_future_table->removeChild(col, true);
        // setting column name while col is still part of table triggers renaming
        // to prevent name clashes
        col->setName(header.at(i));
        i++;
    }
    d_future_table->appendColumns(quarantine);
}

int Table::colIndex(const QString &name)
{
    return d_future_table ? d_future_table->columnIndex(column(name)) : -1;
}

bool Table::noXColumn()
{
    return d_future_table ? d_future_table->columnCount(SciDAVis::X) == 0 : true;
}

bool Table::noYColumn()
{
    return d_future_table ? d_future_table->columnCount(SciDAVis::Y) == 0 : true;
}

static bool isBlankSeparator(const QString &separator)
{
    return !separator.isEmpty() && separator.count(QLatin1Char(' ')) == separator.size();
}

QString Table::emptyNumericCsvField(const QString &separator)
{
    return isBlankSeparator(separator) ? QStringLiteral("nan") : QString();
}

QString Table::quoteCsvField(const QString &raw, const QString &separator)
{
    // A field must be quoted when it contains any non-blank character of the separator, not
    // only the separator as a whole: with ", " or ";\t" a cell "Al,Zn" would otherwise be
    // written bare and readers that split on ',' (Excel) would break the row.
    bool hasSepChar = false;
    for (const QChar ch : separator) {
        if (!ch.isSpace() && raw.contains(ch)) {
            hasSepChar = true;
            break;
        }
    }
    const bool needsQuotes = (!separator.isEmpty() && raw.contains(separator)) || hasSepChar
            || raw.contains(QLatin1Char('"')) || raw.contains(QLatin1Char('\n'))
            || raw.contains(QLatin1Char('\r'))
            // between blanks an empty field leaves no trace: the values after it would move one
            // column to the left when the file is read
            || (raw.isEmpty() && isBlankSeparator(separator));
    if (!needsQuotes)
        return raw;
    QString escaped = raw;
    escaped.replace(QLatin1String("\""), QLatin1String("\"\""));
    return QLatin1Char('"') + escaped + QLatin1Char('"');
}

QString Table::quoteFirstCsvField(const QString &raw, const QString &separator)
{
    const QString field = quoteCsvField(raw, separator);
    const QString text = raw.trimmed();
    const bool comment = text.startsWith(QLatin1Char('#'))
            || (isBlankSeparator(separator)
                && (text.startsWith(QLatin1Char(';')) || text.startsWith(QLatin1Char('!'))));
    return comment && field == raw ? QLatin1Char('"') + raw + QLatin1Char('"') : field;
}

bool Table::exportASCII(const QString &fname, const QString &separator, bool withLabels,
                        bool exportSelection)
{
    return exportASCII(fname, separator, withLabels, exportSelection, AsciiExportOptions());
}

bool Table::exportASCII(const QString &fname, const QString &separator, bool withLabels,
                        bool exportSelection, const AsciiExportOptions &options)
{
    registerTableWorksheetTranslations();
    d_last_export_error.clear();
    auto fail = [this, &fname](const QString &reason) -> bool {
        d_last_export_error = reason;
        QApplication::restoreOverrideCursor();
        if (!ApplicationWindow::isNonInteractiveContext(this)) {
            SafeModal::critical(nullptr, tr("ASCII Export Error"),
                                tr("Could not write to file: <br><h4>") + fname.toHtmlEscaped()
                                        + QStringLiteral("</h4><p>") + reason.toHtmlEscaped());
        }
        return false;
    };

    // QSaveFile: the old file is only replaced once everything was written successfully.
    QSaveFile file(fname);
    if (!file.open(QIODevice::WriteOnly))
        return fail(tr("Please verify that you have the right to write to this location!")
                    + QStringLiteral(" (") + file.errorString() + QStringLiteral(")"));

    QTextStream out(&file);
    out.setCodec("UTF-8");
    out.setGenerateByteOrderMark(options.utf8Bom);

    bool lineStart = true;
    auto quoteField = [&separator, &lineStart](const QString &raw) -> QString {
        return lineStart ? quoteFirstCsvField(raw, separator) : quoteCsvField(raw, separator);
    };

    auto quoteText = [&](const QString &raw) -> QString {
        const QString field = quoteField(raw);
        const QString text = raw.trimmed();
        const bool comment = text.startsWith(QLatin1Char('#')) || text.startsWith(QLatin1Char(';'))
                || text.startsWith(QLatin1Char('!'));
        return options.forImport && comment && field == raw
                ? QLatin1Char('"') + raw + QLatin1Char('"')
                : field;
    };

    const QString noNumber = emptyNumericCsvField(separator);

    QLocale cLoc = QLocale::c();
    cLoc.setNumberOptions(QLocale::OmitGroupSeparator);

    const int rows = numRows();
    const int cols = numCols();
    QList<int> colIdx;
    int topRow = 0, bottomRow = rows - 1;
    if (exportSelection) {
        for (int i = 0; i < cols; i++) {
            if (isColumnSelected(i))
                colIdx << i;
        }
        topRow = firstSelectedRow();
        bottomRow = lastSelectedRow();
    } else {
        for (int i = 0; i < cols; i++)
            colIdx << i;
    }
    if (exportSelection && (colIdx.isEmpty() || topRow < 0 || bottomRow < topRow)) {
        // Nothing selected: do not leave an empty file behind (QSaveFile discards on return).
        return fail(tr("No cells are selected. Select the cells to export first."));
    }

    if (withLabels && !colIdx.isEmpty()) {
        QStringList header = colNames();
        const bool anyNonDigitName = !header.filter(QRegExp("\\D")).isEmpty();
        QStringList nameRow, unitRow;
        bool anyUnit = false;
        for (int c : colIdx) {
            Column *col = column(c);
            QString label = anyNonDigitName ? header[c] : QStringLiteral("C") + header[c];
            if (options.longNameAndUnits && col && !col->longName().trimmed().isEmpty())
                label = col->longName().trimmed();
            lineStart = nameRow.isEmpty();
            nameRow << quoteText(label);
            const QString unit = col ? col->units().trimmed() : QString();
            if (!unit.isEmpty())
                anyUnit = true;
            unitRow << quoteField(unit);
        }
        out << nameRow.join(separator) << "\n";
        if (options.longNameAndUnits && anyUnit)
            out << unitRow.join(separator) << "\n";
    }

    QList<Column *> col_ptrs;
    for (int c : colIdx)
        col_ptrs << column(c);

    for (int i = topRow; i <= bottomRow && i >= 0; i++) {
        if (exportSelection && !isRowSelected(i))
            continue; // between two selected blocks
        bool first = true;
        foreach (Column *col, col_ptrs) {
            lineStart = first;
            if (first)
                first = false;
            else
                out << separator;
            if (!col) {
                continue;
            }
            if (col->isInvalid(i)) {
                const bool numeric = col->columnMode() == SciDAVis::ColumnMode::Numeric;
                const QString mixed = numeric ? future::Table::mixedCellText(col, i) : QString();
                out << (numeric && mixed.isEmpty() ? noNumber : quoteField(mixed));
                continue;
            }
            if (col->columnMode() == SciDAVis::ColumnMode::Numeric) {
                const double val = col->valueAt(i);
                // shortest text that reads back as exactly the same double (up to 17 digits)
                out << (std::isfinite(val)
                                ? quoteField(cLoc.toString(val, 'g',
                                                           QLocale::FloatingPointShortest))
                                : noNumber);
            } else if (options.forImport && col->columnMode() == SciDAVis::ColumnMode::DateTime) {
                out << col->dateTimeAt(i).toString(QStringLiteral("yyyy-MM-dd hh:mm:ss.zzz"));
            } else {
                out << quoteText(col->asStringColumn()->textAt(i));
            }
        }
        out << "\n";
    }

    out.flush();
    if (out.status() != QTextStream::Ok || file.error() != QFileDevice::NoError)
        return fail(tr("Writing failed (%1). The disk may be full or the file may be in use.")
                            .arg(file.errorString()));
    if (!file.commit())
        return fail(tr("Writing failed (%1). The disk may be full or the file may be in use.")
                            .arg(file.errorString()));
    return true;
}

void Table::customEvent(QEvent *e)
{
    if (e->type() == SCRIPTING_CHANGE_EVENT)
        scriptingChangeEvent((ScriptingChangeEvent *)e);
}

void Table::closeEvent(QCloseEvent *e)
{
    auto acceptAndRemove = [this, e]() {
        e->accept();
        QPointer<Table> self(this);
        if (d_future_table)
            d_future_table->remove();
        if (!self)
            return;
        const bool ownedByUndo =
                d_future_table && d_future_table->property("_tg_owned_by_undo_cmd").toBool();
        if (!ownedByUndo)
            self->deleteLater();
    };
    if (askOnClose && !ApplicationWindow::isNonInteractiveContext(this)) {
        QPointer<Table> self(this);
        SafeWidgetGuard<QMessageBox> boxGuard{ QPointer<QMessageBox>(new QMessageBox(
                QMessageBox::Information, tr("ToriGraph"),
                tr("Do you want to hide or delete") + "<p><b>'" + objectName() + "'</b> ?",
                QMessageBox::NoButton, this)) };
        if (!boxGuard.ptr)
            return;
        QPushButton *deleteBtn =
                boxGuard.ptr->addButton(tr("Delete"), QMessageBox::DestructiveRole);
        QPushButton *hideBtn = boxGuard.ptr->addButton(tr("Hide"), QMessageBox::AcceptRole);
        QPushButton *cancelBtn = boxGuard.ptr->addButton(tr("Cancel"), QMessageBox::RejectRole);
        boxGuard.ptr->setDefaultButton(hideBtn);
        boxGuard.ptr->setEscapeButton(cancelBtn);
        boxGuard.ptr->exec();
        if (!self)
            return;
        if (!boxGuard.ptr) {
            e->ignore();
            return;
        }
        if (boxGuard.ptr->clickedButton() == deleteBtn) {
            acceptAndRemove();
            return;
        }
        if (boxGuard.ptr->clickedButton() == hideBtn) {
            e->ignore();
            emit hiddenWindow(this);
        } else {
            e->ignore();
        }
    } else {
        acceptAndRemove();
        return;
    }
}

void Table::setNumRows(int rows)
{
    if (d_future_table)
        d_future_table->setRowCount(rows);
}

void Table::setNumCols(int cols)
{
    if (d_future_table)
        d_future_table->setColumnCount(cols);
}

void Table::copy(Table *m)
{
    if (!m || !d_future_table)
        return;

    d_future_table->copy(m->d_future_table);
    d_auto_recalc_formulas = m->d_auto_recalc_formulas;
    d_future_table->setAutoRecalcFormulas(d_auto_recalc_formulas);
    setOriginFormulasPending(m->originFormulasPending());
}

QString Table::saveAsTemplate(const QString &geometryInfo)
{
    QString s = "<table>\t" + QString::number(numRows()) + "\t";
    s += QString::number(numCols()) + "\n";
    s += geometryInfo;
    s += saveHeader();
    s += saveColumnWidths();
    s += saveCommands();
    s += saveColumnTypes();
    s += saveComments();
    QString lnLine = QStringLiteral("LongNames");
    QString unLine = QStringLiteral("Units");
    for (int i = 0; i < numCols(); ++i) {
        QString ln = colLongName(i);
        ln.replace('\t', ' ').replace('\n', ' ');
        QString un = colUnits(i);
        un.replace('\t', ' ').replace('\n', ' ');
        lnLine += "\t" + ln;
        unLine += "\t" + un;
    }
    s += lnLine + "\n";
    s += unLine + "\n";
    s += saveColumnFormats();
    s += QStringLiteral("AutoRecalc\t%1\n").arg(d_auto_recalc_formulas ? 1 : 0);
    s += QStringLiteral("FormulaLogBase\t10\n");
    s += "</table>\n";
    return s;
}

void Table::restore(const QStringList &list_in)
{
    if (list_in.isEmpty())
        return;
    const bool prevAutoRecalc = d_auto_recalc_formulas;
    d_auto_recalc_formulas = false;

    bool hasModernLogBase = list_in.contains(QStringLiteral("FormulaLogBase\t10"));
    if (!hasModernLogBase) {
        if (ApplicationWindow *aw = owningApplicationWindowForTable(this)) {
            if (aw->property("_tg_loading_formula_log_base").toInt() == 10)
                hasModernLogBase = true;
        }
    }

    // TODO: obsolete, remove in 0.3.0, only needed for template loading
    QStringList temp_list;
    QStringList::const_iterator iterator = list_in.begin();

    if (iterator != list_in.end()) {
        temp_list = (*iterator++).split("\t");
        if (!temp_list.isEmpty())
            temp_list.removeFirst();
        // templates of the old format have no LongNames line; the names in the others are the
        // ones their formulas use ("E_mod" with col("E_mod"))
        const bool currentFormat =
                std::any_of(list_in.cbegin(), list_in.cend(), [](const QString &line) {
                    return line == QLatin1String("LongNames")
                            || line.startsWith(QLatin1String("LongNames\t"));
                });
        importV0x0001XXHeader(temp_list, currentFormat);
    }

    if (iterator != list_in.end()) {
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
        setColWidths((*iterator).right((*iterator).length() - 9).split("\t", Qt::SkipEmptyParts));
#else
        setColWidths((*iterator).right((*iterator).length() - 9).split("\t", QString::SkipEmptyParts));
#endif
        iterator++;
    }

    if (iterator != list_in.end()) {
        temp_list = (*iterator++).split("\t");
        if (!temp_list.isEmpty() && temp_list[0] == "com") {
            temp_list.removeFirst();
            if (!hasModernLogBase) {
                for (QString &cmd : temp_list)
                    cmd = future::Table::migrateLegacyFormula(cmd);
            }
            setCommands(temp_list);
        } else if (!temp_list.isEmpty() && temp_list[0] == "<com>") {
            QStringList commands;
            for (int col = 0; col < numCols(); col++)
                commands << "";
            for (; iterator != list_in.end() && *iterator != "</com>";) {
                bool okCol = false;
                int col = (*iterator).mid(9, (*iterator).length() - 11).toInt(&okCol);
                QString formula;
                for (iterator++; iterator != list_in.end() && *iterator != "</col>"; iterator++)
                    formula += *iterator + "\n";
                if (!formula.isEmpty())
                    formula.truncate(formula.length() - 1);
                if (okCol && col >= 0 && col < commands.size())
                    commands[col] = hasModernLogBase ? formula
                                                     : future::Table::migrateLegacyFormula(formula);
                if (iterator != list_in.end())
                    iterator++;
            }
            if (iterator != list_in.end())
                iterator++;
            setCommands(commands);
        }
    }

    if (iterator != list_in.end()) {
        temp_list = (*iterator++).split("\t");
        if (!temp_list.isEmpty())
            temp_list.removeFirst();
        setColumnTypes(temp_list);
    }

    if (iterator != list_in.end()) {
        temp_list = (*iterator++).split("\t");
        if (!temp_list.isEmpty())
            temp_list.removeFirst();
        setColComments(temp_list);
    }

    bool restoredAutoRecalc = prevAutoRecalc;
    bool anyMetadata = false;
    for (; iterator != list_in.end(); ++iterator) {
        const QString line = *iterator;
        if (line.trimmed() == "</table>")
            break;
        if (line.startsWith("LongNames\t") || line == "LongNames") {
            const QStringList parts = line.split("\t");
            for (int i = 1; i < parts.size() && (i - 1) < numCols(); ++i) {
                setColLongName(i - 1, parts[i]);
                if (!parts[i].trimmed().isEmpty())
                    anyMetadata = true;
            }
        } else if (line.startsWith("Units\t") || line == "Units") {
            const QStringList parts = line.split("\t");
            for (int i = 1; i < parts.size() && (i - 1) < numCols(); ++i) {
                setColUnits(i - 1, parts[i]);
                if (!parts[i].trimmed().isEmpty())
                    anyMetadata = true;
            }
        } else if (line.startsWith("ColFormat\t")) {
            const QStringList parts = line.split("\t");
            for (int i = 1; i < parts.size() && (i - 1) < numCols(); ++i) {
                const QString f = parts[i];
                AbstractSimpleFilter *filter = column(i - 1)->outputFilter();
                if (f.isEmpty())
                    continue;
                if (auto *d2s = qobject_cast<Double2StringFilter *>(filter)) {
                    const QStringList v = f.split(QLatin1Char(';'));
                    if (v.size() < 5 || v[0].isEmpty())
                        continue;
                    d2s->setNumericFormat(v[0].at(0).toLatin1());
                    d2s->setNumDigits(v[1].toInt());
                    d2s->setDisplayOptions(v[2] == "1", v[3] == "1", v[4] == "1");
                } else if (auto *dt = qobject_cast<DateTime2StringFilter *>(filter)) {
                    dt->setFormat(f);
                }
            }
        } else if (line.startsWith("LabelColumns\t")) {
            const QStringList parts = line.split("\t");
            for (int i = 1; i < parts.size() && (i - 1) < numCols(); ++i) {
                if (!parts[i].isEmpty())
                    column(i - 1)->setProperty("_tg_label_role", parts[i] == QLatin1String("1"));
            }
        } else if (line.startsWith("AutoRecalc\t")) {
            const QStringList parts = line.split("\t");
            if (parts.size() >= 2)
                restoredAutoRecalc = (parts[1].trimmed().toInt() != 0);
        }
    }

    if (anyMetadata)
        showComments(true);

    d_auto_recalc_formulas = restoredAutoRecalc;
    if (d_future_table)
        d_future_table->setAutoRecalcFormulas(restoredAutoRecalc);
}

void Table::clear()
{
    if (d_future_table)
        d_future_table->clear();
}

QStringList Table::colNames()
{
    QStringList list;
    if (d_future_table)
        for (int i = 0; i < d_future_table->columnCount(); i++)
            list << column(i)->name();
    return list;
}

QString Table::colLabel(int col)
{
    Column *c = column(col);
    return c ? c->name() : QString();
}

SciDAVis::PlotDesignation Table::colPlotDesignation(int col)
{
    Column *c = column(col);
    return c ? c->plotDesignation() : SciDAVis::noDesignation;
}

void Table::setColPlotDesignation(int col, SciDAVis::PlotDesignation d)
{
    if (Column *c = column(col))
        c->setPlotDesignation(d);
}

QList<int> Table::plotDesignations()
{
    QList<int> list;
    if (d_future_table)
        for (int i = 0; i < d_future_table->columnCount(); i++)
            list << column(i)->plotDesignation();
    return list;
}

QList<SciDAVis::ColumnMode> Table::columnTypes()
{
    QList<SciDAVis::ColumnMode> list;
    if (d_future_table)
        for (int i = 0; i < d_future_table->columnCount(); i++)
            list << column(i)->columnMode();
    return list;
}

SciDAVis::ColumnMode Table::columnType(int col)
{
    Column *c = column(col);
    return c ? c->columnMode() : SciDAVis::ColumnMode::Numeric;
}

void Table::setColumnTypes(QList<SciDAVis::ColumnMode> ctl)
{
    if (!d_future_table)
        return;
    const int n = qMin(ctl.size(), d_future_table->columnCount());
    for (int i = 0; i < n; i++) {
        if (Column *c = column(i))
            future::Table::changeColumnModeKeepingMixed(c, ctl.at(i));
    }
}

void Table::setColumnType(int col, SciDAVis::ColumnMode mode)
{
    if (Column *c = column(col))
        future::Table::changeColumnModeKeepingMixed(c, mode);
}

QString Table::columnFormat(int col)
{
    // TODO: obsolete, remove in 0.3.0
    Column *col_ptr = column(col);
    if (!col_ptr)
        return QString();
    if (col_ptr->columnMode() != SciDAVis::ColumnMode::DateTime && col_ptr->columnMode() != SciDAVis::ColumnMode::Month
        && col_ptr->columnMode() != SciDAVis::ColumnMode::Day)
        return QString();

    DateTime2StringFilter *filter = static_cast<DateTime2StringFilter *>(col_ptr->outputFilter());
    return filter ? filter->format() : QString();
}

void Table::columnNumericFormat(int col)
{
    if (!d_future_table || numCols() <= 0)
        return;
    if (col < 0 || col >= numCols())
        col = firstSelectedColumn(false);
    if (col < 0 || col >= numCols())
        col = 0;

    if (numRows() > 0) {
        deselectAll();
        setCellsSelected(0, col, numRows() - 1, col, true);
        goToCell(0, col);
    }
    setColumnForControlTabs(col);
    d_future_table->setCurrentColumn(col);
    showControlTypeTab();
}

void Table::showColMenu(int col)
{
    columnNumericFormat(col);
}

bool Table::eventFilter(QObject *watched, QEvent *event)
{
    // Worksheet keys: Ctrl+F = find, Ctrl+H = replace, Ctrl+D = fill down. Ctrl+H and Ctrl+D
    // are also application shortcuts (Ctrl+H = help, Ctrl+D = data reader in graphs), and a
    // Ctrl+F menu shortcut may be assigned again later (New Function Plot is Ctrl+Shift+F now).
    // While the worksheet has the focus these keys go to the worksheet; the application
    // shortcuts themselves are unchanged.
    if (event->type() == QEvent::ShortcutOverride
        && (watched == this || watched == d_view_widget
            || (d_view_widget && watched == d_view_widget->viewport()))) {
        QKeyEvent *ke = static_cast<QKeyEvent *>(event);
        const Qt::KeyboardModifiers mods =
                ke->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier);
        if (mods == Qt::ControlModifier
            && (ke->key() == Qt::Key_F || ke->key() == Qt::Key_H || ke->key() == Qt::Key_D)) {
            event->accept();
            return true;
        }
    }
    if (event->type() == QEvent::KeyPress
        && (watched == this || watched == d_view_widget
            || (d_view_widget && watched == d_view_widget->viewport()))) {
        QKeyEvent *ke = static_cast<QKeyEvent *>(event);
        const Qt::KeyboardModifiers mods =
                ke->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier);
        if (mods == Qt::ControlModifier && ke->key() == Qt::Key_D) {
            fillSelectionDown();
            return true;
        }
        if (mods == Qt::ControlModifier && (ke->key() == Qt::Key_F || ke->key() == Qt::Key_H)) {
            showFindReplaceDialog(ke->key() == Qt::Key_H);
            return true;
        }
        if (ke->key() == Qt::Key_Backspace && mods == Qt::NoModifier && !formulaModeActive()) {
            // Excel/Origin: Backspace starts editing the active cell with its content erased
            // (Esc restores it); Delete clears the whole selection.
            if (d_view_widget) {
                const QModelIndex idx = d_view_widget->currentIndex();
                if (idx.isValid()) {
                    d_view_widget->edit(idx);
                    if (QLineEdit *le = qobject_cast<QLineEdit *>(QApplication::focusWidget()))
                        le->clear();
                    return true;
                }
            }
        }
    }
    if (event->type() == QEvent::KeyPress
        && (watched == this || watched == d_view_widget
            || (d_view_widget && watched == d_view_widget->viewport()))) {
        QKeyEvent *ke = static_cast<QKeyEvent *>(event);
        if (ke->matches(QKeySequence::Paste)) {
            pasteSelection();
            return true;
        }
        if (ke->matches(QKeySequence::Copy)) {
            copySelection();
            return true;
        }
        if (ke->matches(QKeySequence::Cut)) {
            cutSelection();
            return true;
        }
        if (ke->key() == Qt::Key_Delete || ke->key() == Qt::Key_Backspace) {
            clearSelection();
            return true;
        }
        const bool noCtrlAlt =
                ((ke->modifiers() & (Qt::ControlModifier | Qt::AltModifier)) == 0);
        if (noCtrlAlt && (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter)) {
            const bool shiftDown = (ke->modifiers() & Qt::ShiftModifier) != 0;
            const QModelIndexList selIdxs = (d_view_widget && d_view_widget->selectionModel())
                    ? d_view_widget->selectionModel()->selectedIndexes()
                    : QModelIndexList();
            if (selIdxs.size() >= 2 && d_view_widget) {
                QModelIndexList sorted = selIdxs;
                std::sort(sorted.begin(), sorted.end(),
                          [](const QModelIndex &a, const QModelIndex &b) {
                              return (a.column() != b.column()) ? (a.column() < b.column())
                                                                : (a.row() < b.row());
                          });
                const int curPos = sorted.indexOf(d_view_widget->currentIndex());
                const int delta = shiftDown ? -1 : 1;
                const int nextPos = (curPos < 0)
                        ? (shiftDown ? sorted.size() - 1 : 0)
                        : ((curPos + delta + sorted.size()) % sorted.size());
                d_view_widget->selectionModel()->setCurrentIndex(sorted.at(nextPos),
                                                                 QItemSelectionModel::Current);
                d_view_widget->scrollTo(sorted.at(nextPos), QAbstractItemView::EnsureVisible);
                return true;
            }
            int curRow = -1, curCol = -1;
            getCurrentCell(&curRow, &curCol);
            if (curRow < 0 || curCol < 0 || !isCellSelected(curRow, curCol)) {
                int selRow = shiftDown ? firstSelectedRow(false) : lastSelectedRow(false);
                int selCol = firstSelectedColumn(false);
                if (selRow >= 0 && selCol >= 0) {
                    curRow = selRow;
                    curCol = selCol;
                }
            }
            if (curRow < 0)
                curRow = 0;
            if (curCol < 0)
                curCol = 0;
            int nextRow = shiftDown ? qMax(0, curRow - 1) : (curRow + 1);
            if (!shiftDown && nextRow >= numRows())
                setNumRows(nextRow + 1);
            deselectAll();
            goToCell(nextRow, curCol);
            setCellSelected(nextRow, curCol, true);
            return true;
        }
        const bool isBacktab = (ke->key() == Qt::Key_Backtab)
                || (ke->key() == Qt::Key_Tab && (ke->modifiers() & Qt::ShiftModifier));
        const bool isForwardTab =
                (ke->key() == Qt::Key_Tab && !(ke->modifiers() & Qt::ShiftModifier));
        if (noCtrlAlt && (isForwardTab || isBacktab)) {
            const QModelIndexList selIdxs = (d_view_widget && d_view_widget->selectionModel())
                    ? d_view_widget->selectionModel()->selectedIndexes()
                    : QModelIndexList();
            if (selIdxs.size() >= 2 && d_view_widget) {
                QModelIndexList sorted = selIdxs;
                std::sort(sorted.begin(), sorted.end(),
                          [](const QModelIndex &a, const QModelIndex &b) {
                              return (a.row() != b.row()) ? (a.row() < b.row())
                                                          : (a.column() < b.column());
                          });
                const int curPos = sorted.indexOf(d_view_widget->currentIndex());
                const int delta = isBacktab ? -1 : 1;
                const int nextPos = (curPos < 0)
                        ? (isBacktab ? sorted.size() - 1 : 0)
                        : ((curPos + delta + sorted.size()) % sorted.size());
                d_view_widget->selectionModel()->setCurrentIndex(sorted.at(nextPos),
                                                                 QItemSelectionModel::Current);
                d_view_widget->scrollTo(sorted.at(nextPos), QAbstractItemView::EnsureVisible);
                return true;
            }
            int curRow = -1, curCol = -1;
            getCurrentCell(&curRow, &curCol);
            if (curRow < 0 || curCol < 0 || !isCellSelected(curRow, curCol)) {
                int selRow = firstSelectedRow(false);
                int selCol = isBacktab ? firstSelectedColumn(false) : lastSelectedColumn(false);
                if (selRow >= 0 && selCol >= 0) {
                    curRow = selRow;
                    curCol = selCol;
                }
            }
            if (curRow < 0)
                curRow = 0;
            if (curCol < 0)
                curCol = 0;
            if (numCols() > 0 && numRows() > 0) {
                int nextRow = curRow;
                int nextCol = curCol;
                if (isBacktab) {
                    if (curCol > 0) {
                        nextCol = curCol - 1;
                    } else {
                        nextCol = numCols() - 1;
                        nextRow = (curRow > 0) ? (curRow - 1) : (numRows() - 1);
                    }
                } else {
                    if (curCol + 1 < numCols()) {
                        nextCol = curCol + 1;
                    } else {
                        nextCol = 0;
                        nextRow = (curRow + 1 < numRows()) ? (curRow + 1) : 0;
                    }
                }
                deselectAll();
                goToCell(nextRow, nextCol);
                setCellSelected(nextRow, nextCol, true);
            }
            return true;
        }
    } else if (event->type() == QEvent::MouseButtonDblClick
               && (watched == d_horizontal_header
                   || (d_horizontal_header && watched == d_horizontal_header->viewport()))) {
        QMouseEvent *me = static_cast<QMouseEvent *>(event);
        if (d_horizontal_header && d_horizontal_header->handleSubHeaderDoubleClick(me->pos()))
            return true;
        int col = d_horizontal_header ? d_horizontal_header->logicalIndexAt(me->pos()) : -1;
        if (col >= 0 && col < numCols()) {
            showColumnPropertiesDialog(col);
            return true;
        }
    }

    return TableView::eventFilter(watched, event);
}

int Table::verticalHeaderWidth()
{
    return d_view_widget->verticalHeader()->width();
}

QString Table::colComment(int col)
{
    Column *c = column(col);
    return c ? c->comment() : QString();
}

QStringList Table::colComments()
{
    QStringList list;
    if (d_future_table) {
        for (int i = 0; i < d_future_table->columnCount(); i++) {
            Column *c = column(i);
            list << (c ? c->comment() : QString());
        }
    }
    return list;
}

void Table::setColComments(const QStringList &list)
{
    if (d_future_table) {
        const int n = qMin(list.size(), d_future_table->columnCount());
        for (int i = 0; i < n; i++) {
            if (Column *c = column(i))
                c->setComment(list.at(i));
        }
    }
}

bool Table::commentsEnabled()
{
    return areCommentsShown();
}

QString Table::colLongName(int col) const
{
    const Column *c = column(col);
    return c ? c->longName() : QString();
}

void Table::setColLongName(int col, const QString &s)
{
    if (Column *c = column(col))
        c->setLongName(s);
}

QString Table::colUnits(int col) const
{
    const Column *c = column(col);
    return c ? c->units() : QString();
}

void Table::setColUnits(int col, const QString &s)
{
    if (Column *c = column(col))
        c->setUnits(s);
}

void Table::syncAutoRecalcFromFuture(bool on)
{
    d_auto_recalc_formulas = on;
}

void Table::setAutoRecalcFormulas(bool on)
{
    d_auto_recalc_formulas = on;
    if (d_future_table)
        d_future_table->setAutoRecalcFormulas(on);
    if (d_auto_recalc_formulas && !d_in_auto_recalc && d_future_table)
        autoRecalculateDependentColumns(-1, 0);
}

bool Table::autoRecalcFormulas() const
{
    return d_auto_recalc_formulas;
}

bool Table::originFormulasPending() const
{
    return d_future_table && d_future_table->originFormulasPending();
}

void Table::setOriginFormulasPending(bool on)
{
    if (d_future_table)
        d_future_table->setOriginFormulasPending(on);
}

bool Table::recalculateFormulaColumnsChecked(const QVector<int> &cols)
{
    if (!d_future_table || cols.isEmpty())
        return false;
    // includeProjectTables = false: the other worksheets' formulas are edges of the graph only
    return evaluateCrossTableDag(cols, false);
}

void Table::showColumnPropertiesDialog(int col)
{
    if (!d_future_table || numCols() <= 0 || ApplicationWindow::isNonInteractiveContext(this))
        return;
    if (col < 0 || col >= numCols())
        col = firstSelectedColumn(false);
    if (col < 0 || col >= numCols()) {
        if (d_future_table->currentColumn())
            col = d_future_table->columnIndex(d_future_table->currentColumn());
    }
    if (col < 0 || col >= numCols())
        col = 0;

    QPointer<Table> self(this);
    QPointer<QWidget> lastMetaEdit;
    SafeWidgetGuard<QDialog> dlgGuard{ QPointer<QDialog>(new QDialog(this)) };
    if (!dlgGuard.ptr)
        return;
    QDialog *dlg = dlgGuard.ptr.data();
    dlg->setWindowTitle(tr("Column Properties"));
    dlg->setMinimumWidth(480);

    QVBoxLayout *mainLay = new QVBoxLayout(dlg);

    // Top bar: Column selector + Prev / Next navigation
    QHBoxLayout *navLay = new QHBoxLayout();
    QLabel *lblColTarget = new QLabel(tr("Column:"), dlg);
    QComboBox *boxColSelect = new QComboBox(dlg);
    boxColSelect->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    QPushButton *btnPrevCol = new QPushButton(tr("<< Previous"), dlg);
    QPushButton *btnNextCol = new QPushButton(tr("Next >>"), dlg);
    navLay->addWidget(lblColTarget);
    navLay->addWidget(boxColSelect, 1);
    navLay->addWidget(btnPrevCol);
    navLay->addWidget(btnNextCol);
    mainLay->addLayout(navLay);

    // Labels & Designation group
    QGroupBox *grpMeta = new QGroupBox(tr("Column Labels && Designation"), dlg);
    QFormLayout *metaForm = new QFormLayout(grpMeta);
    QLineEdit *editShortName = new QLineEdit(grpMeta);
    QLineEdit *editLongName = new QLineEdit(grpMeta);
    editLongName->setPlaceholderText(tr("e.g. Nominal Stress, Temperature"));
    QLineEdit *editUnits = new QLineEdit(grpMeta);
    editUnits->setPlaceholderText(tr("e.g. MPa, %, K, eV"));

    static constexpr int kRoleLabelCode = 100;
    QComboBox *boxDesignation = new QComboBox(grpMeta);
    boxDesignation->addItem(tr("X (Abscissa)"), int(SciDAVis::X));
    boxDesignation->addItem(tr("Y (Ordinate)"), int(SciDAVis::Y));
    boxDesignation->addItem(tr("Z"), int(SciDAVis::Z));
    boxDesignation->addItem(tr("X Error"), int(SciDAVis::xErr));
    boxDesignation->addItem(tr("Y Error"), int(SciDAVis::yErr));
    boxDesignation->addItem(tr("Label"), kRoleLabelCode);
    boxDesignation->addItem(tr("None (Disregard)"), int(SciDAVis::noDesignation));

    QHBoxLayout *typeRowLay = new QHBoxLayout();
    QComboBox *boxDataType = new QComboBox(grpMeta);
    boxDataType->addItem(tr("Numeric"), int(SciDAVis::ColumnMode::Numeric));
    boxDataType->addItem(tr("Text"), int(SciDAVis::ColumnMode::Text));
    boxDataType->addItem(tr("Date and time"), int(SciDAVis::ColumnMode::DateTime));
    boxDataType->addItem(tr("Month names"), int(SciDAVis::ColumnMode::Month));
    boxDataType->addItem(tr("Day names"), int(SciDAVis::ColumnMode::Day));
    QPushButton *btnFormatPanel = new QPushButton(tr("Type && Format..."), grpMeta);
    typeRowLay->addWidget(boxDataType, 1);
    typeRowLay->addWidget(btnFormatPanel);

    QPlainTextEdit *editComments = new QPlainTextEdit(grpMeta);
    editComments->setFixedHeight(56);

    QWidget *symBar = new QWidget(grpMeta);
    lastMetaEdit = editLongName;
    {
        QHBoxLayout *symLay = new QHBoxLayout(symBar);
        symLay->setContentsMargins(0, 0, 0, 0);
        symLay->setSpacing(2);
        auto trackFocus = [&](QWidget *w) {
            QObject::connect(qApp, &QApplication::focusChanged, symBar,
                             [w, &lastMetaEdit](QWidget *, QWidget *now) {
                                 if (now == w)
                                     lastMetaEdit = w;
                             });
        };
        trackFocus(editLongName);
        trackFocus(editUnits);
        trackFocus(editComments);

        auto toUniChar = [](QChar ch, bool isSup) -> QChar {
            if (isSup) {
                switch (ch.unicode()) {
                case '0': return QChar(0x2070);
                case '1': return QChar(0x00B9);
                case '2': return QChar(0x00B2);
                case '3': return QChar(0x00B3);
                case '4': return QChar(0x2074);
                case '5': return QChar(0x2075);
                case '6': return QChar(0x2076);
                case '7': return QChar(0x2077);
                case '8': return QChar(0x2078);
                case '9': return QChar(0x2079);
                case '+': return QChar(0x207A);
                case '-': return QChar(0x207B);
                default: return ch;
                }
            }
            switch (ch.unicode()) {
            case '0': return QChar(0x2080);
            case '1': return QChar(0x2081);
            case '2': return QChar(0x2082);
            case '3': return QChar(0x2083);
            case '4': return QChar(0x2084);
            case '5': return QChar(0x2085);
            case '6': return QChar(0x2086);
            case '7': return QChar(0x2087);
            case '8': return QChar(0x2088);
            case '9': return QChar(0x2089);
            case '+': return QChar(0x208A);
            case '-': return QChar(0x208B);
            default: return ch;
            }
        };

        struct DlgSymSpec {
            const char *label;
            const char *insertText;
            int subSupMode;
            bool preferUnits;
        };
        static const DlgSymSpec kDlgSyms[] = {
            { "\xCF\x83", "\xCF\x83", 0, false },
            { "\xCE\xB5", "\xCE\xB5", 0, false },
            { "2\xCE\xB8", "2\xCE\xB8", 0, false },
            { "\xCE\xBCm", "\xCE\xBCm", 0, true },
            { "\xC2\xB0""C", "\xC2\xB0""C", 0, true },
            { "\xC3\x85", "\xC3\x85", 0, true },
            { "\xC2\xB1", "\xC2\xB1", 0, false },
            { "\xC2\xB0", "\xC2\xB0", 0, true },
            { "cm\xE2\x81\xBB\xC2\xB9", "cm\xE2\x81\xBB\xC2\xB9", 0, true },
            { "x\xE2\x82\x82", "", 1, false },
            { "x\xC2\xB2", "", 2, false },
        };
        for (const auto &sp : kDlgSyms) {
            QToolButton *tb = new QToolButton(symBar);
            tb->setText(QString::fromUtf8(sp.label));
            tb->setAutoRaise(true);
            tb->setFocusPolicy(Qt::NoFocus);
            tb->setFixedHeight(21);
            tb->setStyleSheet(QStringLiteral(
                    "QToolButton { border: 1px solid #CBD5E1; border-radius: 3px;"
                    " background: #F8FAFC; color: #1E293B; padding: 0px 4px; font-size: 8.5pt; }"
                    "QToolButton:hover { background: #DBEAFE; border-color: #60A5FA; }"));
            const QString ins = QString::fromUtf8(sp.insertText);
            const int mode = sp.subSupMode;
            const bool prefU = sp.preferUnits;
            connect(tb, &QToolButton::clicked, dlg,
                    [editUnits, editLongName, &lastMetaEdit, ins, mode, prefU, toUniChar]() {
                        QWidget *target = lastMetaEdit ? lastMetaEdit.data()
                                                       : (prefU ? static_cast<QWidget *>(editUnits)
                                                                : static_cast<QWidget *>(editLongName));
                        if (QLineEdit *le = qobject_cast<QLineEdit *>(target)) {
                            if (mode == 1 || mode == 2) {
                                const bool isSup = (mode == 2);
                                if (le->hasSelectedText()) {
                                    QString conv;
                                    for (QChar ch : le->selectedText())
                                        conv.append(toUniChar(ch, isSup));
                                    le->insert(conv);
                                } else {
                                    le->insert(isSup ? QString::fromUtf8("\xC2\xB2")
                                                     : QString::fromUtf8("\xE2\x82\x82"));
                                }
                            } else {
                                le->insert(ins);
                            }
                            le->setFocus();
                        } else if (QPlainTextEdit *pe = qobject_cast<QPlainTextEdit *>(target)) {
                            QTextCursor tc = pe->textCursor();
                            if (mode == 1 || mode == 2) {
                                const bool isSup = (mode == 2);
                                if (tc.hasSelection()) {
                                    QString conv;
                                    for (QChar ch : tc.selectedText())
                                        conv.append(toUniChar(ch, isSup));
                                    tc.insertText(conv);
                                } else {
                                    tc.insertText(isSup ? QString::fromUtf8("\xC2\xB2")
                                                        : QString::fromUtf8("\xE2\x82\x82"));
                                }
                            } else {
                                tc.insertText(ins);
                            }
                            pe->setFocus();
                        }
                    });
            symLay->addWidget(tb);
        }
        symLay->addStretch(1);
    }

    metaForm->addRow(tr("Short Name:"), editShortName);
    metaForm->addRow(tr("Long Name:"), editLongName);
    metaForm->addRow(tr("Units:"), editUnits);
    metaForm->addRow(tr("Symbols:"), symBar);
    metaForm->addRow(tr("Plot Designation:"), boxDesignation);
    metaForm->addRow(tr("Data Type:"), typeRowLay);
    metaForm->addRow(tr("Comments:"), editComments);
    mainLay->addWidget(grpMeta);

    // Formula F(x)= group
    QGroupBox *grpFormula = new QGroupBox(tr("F(x)= Column Formula"), dlg);
    QVBoxLayout *fLay = new QVBoxLayout(grpFormula);
    QHBoxLayout *refLay = new QHBoxLayout();
    QComboBox *boxRefCol = new QComboBox(grpFormula);
    QPushButton *btnInsertRef = new QPushButton(tr("Insert Column"), grpFormula);
    refLay->addWidget(new QLabel(tr("Reference:"), grpFormula));
    refLay->addWidget(boxRefCol, 1);
    refLay->addWidget(btnInsertRef);
    fLay->addLayout(refLay);

    QPlainTextEdit *editFormula = new QPlainTextEdit(grpFormula);
    editFormula->setFixedHeight(64);
    editFormula->setPlaceholderText(QStringLiteral("col(\"1\") * 2.0 + 1.0"));
    fLay->addWidget(editFormula);

    QLabel *lblFormulaError = new QLabel(grpFormula);
    lblFormulaError->setWordWrap(true);
    lblFormulaError->setStyleSheet(QStringLiteral("color: #B91C1C; font-size: 8.5pt;"));
    lblFormulaError->hide();
    fLay->addWidget(lblFormulaError);

    QCheckBox *chkAutoRecalc =
            new QCheckBox(tr("Auto-recalculate formulas when source cells change"), grpFormula);
    chkAutoRecalc->setChecked(d_auto_recalc_formulas);
    fLay->addWidget(chkAutoRecalc);
    mainLay->addWidget(grpFormula);

    QDialogButtonBox *btnBox = new QDialogButtonBox(
            QDialogButtonBox::Ok | QDialogButtonBox::Apply | QDialogButtonBox::Cancel, dlg);
    mainLay->addWidget(btnBox);

    int currentCol = col;
    bool loadingUi = false;

    auto rebuildCombos = [&]() {
        loadingUi = true;
        boxColSelect->clear();
        boxRefCol->clear();
        for (int i = 0; i < numCols(); ++i) {
            Column *cp = column(i);
            if (!cp)
                continue;
            const QString disp = cp->longName().trimmed().isEmpty()
                    ? QString("%1. %2").arg(i + 1).arg(cp->name())
                    : QString("%1. %2 (%3)").arg(i + 1).arg(cp->name(), cp->longName().trimmed());
            boxColSelect->addItem(disp, i);
            boxRefCol->addItem(QString("col(\"%1\")").arg(cp->name()));
        }
        boxColSelect->setCurrentIndex(qBound(0, currentCol, qMax(0, boxColSelect->count() - 1)));
        loadingUi = false;
    };

    auto columnRoleCode = [](const Column *cp) -> int {
        if (!cp)
            return int(SciDAVis::noDesignation);
        if (cp->plotDesignation() == SciDAVis::noDesignation) {
            const QVariant prop = cp->property("_tg_label_role");
            if (prop.isValid() ? prop.toBool() : (cp->columnMode() == SciDAVis::ColumnMode::Text))
                return kRoleLabelCode;
        }
        return int(cp->plotDesignation());
    };

    auto loadColIntoUi = [&](int cIdx) {
        if (cIdx < 0 || cIdx >= numCols())
            return;
        currentCol = cIdx;
        Column *cp = column(cIdx);
        if (!cp)
            return;
        loadingUi = true;
        boxColSelect->setCurrentIndex(cIdx);
        editShortName->setText(cp->name());
        editLongName->setText(cp->longName());
        editUnits->setText(cp->units());
        const int pdIdx = boxDesignation->findData(columnRoleCode(cp));
        boxDesignation->setCurrentIndex(pdIdx >= 0 ? pdIdx : 0);
        const int dtIdx = boxDataType->findData(int(cp->columnMode()));
        boxDataType->setCurrentIndex(dtIdx >= 0 ? dtIdx : 0);
        editComments->setPlainText(cp->comment());

        QString fx;
        const QList<Interval<int>> ivs = cp->formulaIntervals();
        for (const Interval<int> &iv : ivs) {
            const QString f = cp->formula(iv.start()).trimmed();
            if (!f.isEmpty()) {
                fx = f;
                break;
            }
        }
        if (fx.isEmpty())
            fx = cp->formula(0).trimmed();
        editFormula->setPlainText(fx);
        const QString errMsg = cp->formulaError();
        lblFormulaError->setText(errMsg);
        lblFormulaError->setVisible(!errMsg.isEmpty());
        loadingUi = false;
    };

    auto applyUiToColumn = [&]() -> bool {
        if (currentCol < 0 || currentCol >= numCols())
            return false;
        Column *cp = column(currentCol);
        if (!cp || !d_future_table)
            return false;

        registerTableWorksheetTranslations();
        // Turning automatic recalculation on for this sheet is the user's own decision: the
        // imported Origin formulas no longer keep it off on later mode switches.
        if (chkAutoRecalc->isChecked() && !d_auto_recalc_formulas)
            setOriginFormulasPending(false);
        d_auto_recalc_formulas = chkAutoRecalc->isChecked();
        d_future_table->setAutoRecalcFormulas(d_auto_recalc_formulas);

        const QString newShort = editShortName->text().trimmed();
        const QString newLong = editLongName->text().trimmed();
        const QString newUnits = editUnits->text().trimmed();
        const QString newComment = editComments->toPlainText();
        const int newRoleCode = boxDesignation->currentData().toInt();
        const bool wantLabel = (newRoleCode == kRoleLabelCode);
        const SciDAVis::PlotDesignation newPd = wantLabel
                ? SciDAVis::noDesignation
                : static_cast<SciDAVis::PlotDesignation>(newRoleCode);
        const SciDAVis::ColumnMode newMode = wantLabel
                ? SciDAVis::ColumnMode::Text
                : static_cast<SciDAVis::ColumnMode>(boxDataType->currentData().toInt());
        const QString newFx = stripLeadingFormulaEquals(editFormula->toPlainText());

        QString curFx;
        const QList<Interval<int>> curIvs = cp->formulaIntervals();
        for (const Interval<int> &iv : curIvs) {
            const QString f = cp->formula(iv.start()).trimmed();
            if (!f.isEmpty()) {
                curFx = f;
                break;
            }
        }
        if (curFx.isEmpty())
            curFx = cp->formula(0).trimmed();

        const bool shortChanged = (!newShort.isEmpty() && newShort != cp->name());
        const bool longChanged = (newLong != cp->longName());
        const bool unitsChanged = (newUnits != cp->units());
        const bool commentChanged = (newComment != cp->comment());
        const bool roleChanged = (newRoleCode != columnRoleCode(cp));
        const bool pdChanged = (newPd != cp->plotDesignation()) || roleChanged;
        const bool modeChanged = (newMode != cp->columnMode());
        const bool fxChanged = (newFx != curFx);

        if (!shortChanged && !longChanged && !unitsChanged && !commentChanged && !pdChanged
            && !modeChanged && !fxChanged) {
            return true;
        }

        d_future_table->beginMacro(tr("%1: modify column properties").arg(name()));
        if (shortChanged)
            cp->setName(newShort);
        if (longChanged)
            cp->setLongName(newLong);
        if (unitsChanged)
            cp->setUnits(newUnits);
        if (commentChanged)
            cp->setComment(newComment);
        if (roleChanged)
            cp->setLabelRole(wantLabel);
        if (newPd != cp->plotDesignation())
            cp->setPlotDesignation(newPd);
        QString unreadNotice;
        if (modeChanged) {
            const QMap<int, QString> texts = future::Table::textsWithValue(cp);
            future::Table::changeColumnModeKeepingMixed(cp, newMode);
            if (newMode != SciDAVis::ColumnMode::Numeric) // there the texts stay in their cells
                unreadNotice = unreadTextsNotice(cp, future::Table::unreadTexts(cp, texts));
        }

        if (fxChanged) {
            if (!newFx.isEmpty()) {
                if (cp->rowCount() < numRows())
                    cp->insertRows(cp->rowCount(), numRows() - cp->rowCount());
                const bool prevGuard = d_in_auto_recalc;
                d_in_auto_recalc = true;
                cp->setFormula(Interval<int>(0, qMax(0, numRows() - 1)), newFx);
                d_in_auto_recalc = prevGuard;
                evaluateCrossTableDag({ currentCol }, false);
                if (d_auto_recalc_formulas && !d_in_auto_recalc)
                    autoRecalculateDependentColumns(currentCol, 1);
            } else {
                cp->clearFormulas();
                setColumnFormulaError(currentCol, QString());
                if (d_auto_recalc_formulas && !d_in_auto_recalc)
                    autoRecalculateDependentColumns(currentCol, 1);
            }
        }
        d_future_table->endMacro();
        if (!unreadNotice.isEmpty())
            showUnreadTexts(dlg, { unreadNotice });

        const QString errMsg = cp->formulaError();
        lblFormulaError->setText(errMsg);
        lblFormulaError->setVisible(!errMsg.isEmpty());

        if (!cp->longName().isEmpty() || !cp->units().isEmpty()
            || !cp->comment().isEmpty() || !newFx.isEmpty()) {
            showComments(true);
        }
        autoExpandColumnWidthForHeader(currentCol, false);
        setColumnForControlTabs(currentCol);
        d_future_table->setCurrentColumn(currentCol);
        rebuildCombos();

        if (!errMsg.isEmpty()) {
            reportFormulaErrorsToUser(currentCol);
            return false;
        }
        return true;
    };

    rebuildCombos();
    loadColIntoUi(currentCol);
    editLongName->setFocus();

    connect(boxDesignation,
            static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), dlg,
            [&](int) {
                if (loadingUi)
                    return;
                if (boxDesignation->currentData().toInt() == kRoleLabelCode) {
                    const int txtIdx = boxDataType->findData(int(SciDAVis::ColumnMode::Text));
                    if (txtIdx >= 0 && boxDataType->currentIndex() != txtIdx) {
                        QSignalBlocker sb(boxDataType);
                        boxDataType->setCurrentIndex(txtIdx);
                    }
                }
            });
    connect(boxDataType,
            static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), dlg,
            [&](int) {
                if (loadingUi)
                    return;
                if (boxDataType->currentData().toInt() != int(SciDAVis::ColumnMode::Text)
                    && boxDesignation->currentData().toInt() == kRoleLabelCode) {
                    const int noneIdx =
                            boxDesignation->findData(int(SciDAVis::noDesignation));
                    if (noneIdx >= 0) {
                        QSignalBlocker sb(boxDesignation);
                        boxDesignation->setCurrentIndex(noneIdx);
                    }
                }
            });

    connect(btnInsertRef, &QPushButton::clicked, dlg, [&]() {
        editFormula->insertPlainText(boxRefCol->currentText());
        editFormula->setFocus();
    });
    connect(boxColSelect, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
            dlg, [&](int newIdx) {
                if (!self || !dlgGuard.ptr || loadingUi || newIdx < 0 || newIdx >= numCols()
                    || newIdx == currentCol) {
                    return;
                }
                applyUiToColumn();
                if (!self || !dlgGuard.ptr)
                    return;
                loadColIntoUi(newIdx);
            });
    connect(btnPrevCol, &QPushButton::clicked, dlg, [&]() {
        if (!self || !dlgGuard.ptr || numCols() <= 1)
            return;
        applyUiToColumn();
        if (!self || !dlgGuard.ptr)
            return;
        loadColIntoUi((currentCol - 1 + numCols()) % numCols());
    });
    connect(btnNextCol, &QPushButton::clicked, dlg, [&]() {
        if (!self || !dlgGuard.ptr || numCols() <= 1)
            return;
        applyUiToColumn();
        if (!self || !dlgGuard.ptr)
            return;
        loadColIntoUi((currentCol + 1) % numCols());
    });
    connect(btnFormatPanel, &QPushButton::clicked, dlg, [&]() {
        if (!self || !dlgGuard.ptr)
            return;
        applyUiToColumn();
        if (!self || !dlgGuard.ptr)
            return;
        const int targetCol = currentCol;
        dlgGuard.ptr->accept();
        if (self)
            self->columnNumericFormat(targetCol);
    });
    if (QPushButton *applyBtn = btnBox->button(QDialogButtonBox::Apply)) {
        connect(applyBtn, &QPushButton::clicked, dlg, [&]() {
            if (!self || !dlgGuard.ptr)
                return;
            applyUiToColumn();
        });
    }
    connect(btnBox, &QDialogButtonBox::accepted, dlg, [&]() {
        if (!self || !dlgGuard.ptr)
            return;
        if (applyUiToColumn() && dlgGuard.ptr)
            dlgGuard.ptr->accept();
    });
    connect(btnBox, &QDialogButtonBox::rejected, dlg, &QDialog::reject);

    dlgGuard.ptr->exec();
    if (!self)
        return;
}

void Table::applyFormula()
{
    if (!d_future_table)
        return;

    QApplication::setOverrideCursor(Qt::WaitCursor);
    d_future_table->beginMacro(tr("%1: apply formula to column").arg(name()));

    const QString formula = stripLeadingFormulaEquals(ui.formula_box->toPlainText());
    const int firstCol = firstSelectedColumn();
    const int lastCol = lastSelectedColumn();
    QVector<int> targetCols;
    if (firstCol >= 0 && lastCol >= firstCol) {
        const bool prevGuard = d_in_auto_recalc;
        d_in_auto_recalc = true;
        for (int col = firstCol; col <= lastCol; col++) {
            Column *col_ptr = column(col);
            if (!col_ptr || !isColumnSelected(col)) // a Ctrl selection has gaps
                continue;
            if (formula.isEmpty()) {
                col_ptr->clearFormulas();
                setColumnFormulaError(col, QString());
            } else {
                if (col_ptr->rowCount() < rowCount())
                    col_ptr->insertRows(col_ptr->rowCount(), rowCount() - col_ptr->rowCount());
                col_ptr->setFormula(Interval<int>(0, qMax(0, rowCount() - 1)), formula);
                targetCols.push_back(col);
            }
        }
        d_in_auto_recalc = prevGuard;
        if (!targetCols.isEmpty()) {
            evaluateCrossTableDag(targetCols, false);
            reportFormulaErrorsToUser(targetCols.first());
        }
        if (d_auto_recalc_formulas && !d_in_auto_recalc)
            autoRecalculateDependentColumns(firstCol, lastCol - firstCol + 1);
    }

    d_future_table->endMacro();
    QApplication::restoreOverrideCursor();
}

void Table::addFunction()
{
    static_cast<ScriptEdit *>(ui.formula_box)
            ->insertFunction(ui.add_function_combobox->currentText());
}

void Table::addReference()
{
    ui.formula_box->insertPlainText(ui.add_reference_combobox->currentText());
}

void Table::updateFunctionDoc()
{
    ui.add_function_combobox->setToolTip(
            scriptEnv->mathFunctionDoc(ui.add_function_combobox->currentText()));
}

namespace {

// The same reference forms as collectCrossTableRefs() (the formula dependency analysis).
const QRegularExpression &renameColRefRx()
{
    static const QRegularExpression rx(QStringLiteral(
            "(?<![A-Za-z0-9_])(col|column|column_|cell|cell_)\\s*\\(\\s*(\"((?:[^\"\\\\]|\\\\.)*)\"|[^,()]*)\\s*(,|\\))"));
    return rx;
}

const QRegularExpression &renameTableColRefRx()
{
    static const QRegularExpression rx(QStringLiteral(
            "(?<![A-Za-z0-9_])(tablecol|column__)\\s*\\(\\s*\"((?:[^\"\\\\]|\\\\.)*)\"\\s*,\\s*(\"((?:[^\"\\\\]|\\\\.)*)\"|[^,()]*)\\s*(,|\\))"));
    return rx;
}

// How a function reads its quoted column argument (MuParserScript::translateLegacyFunctions):
// - Legacy: col("...") and tablecol("...", "...") take the text as written (the translation
//   escapes it for column()), with \" for ". A name ending in \ would escape the closing quote
//   and \" in a name cannot be told from ", so such a rename leaves the reference alone.
// - Path: column("..."), cell("...", i) (and column_ / cell_) take a path of
//   resolveColumnPath(): '/' separates the table (and folders) from the column and \ escapes
//   the next character (\\, \/, \").
enum class RefArgStyle { Legacy, Path };

RefArgStyle quotedArgStyle(const QString &fn)
{
    return (fn == QLatin1String("col") || fn == QLatin1String("tablecol")
            || fn == QLatin1String("column__"))
            ? RefArgStyle::Legacy
            : RefArgStyle::Path;
}

QString legacyDecode(QString raw)
{
    raw.replace(QLatin1String("\\\""), QLatin1String("\""));
    return raw;
}

bool legacyEncode(const QString &name, QString &out)
{
    if (name.contains(QLatin1String("\\\"")) || name.endsWith(QLatin1Char('\\')))
        return false;
    out = name;
    out.replace(QLatin1String("\""), QLatin1String("\\\""));
    return true;
}

struct TwoArgCellMatch
{
    bool quoted = false;
    int argStart = 0; // inner text start when quoted, trimmed arg start otherwise
    int argLen = 0;
    QString text; // raw inner text when quoted, trimmed arg otherwise
};

// Visits the column argument (arg 2) of Origin-style 2-arg Cell(row, col) and cell(row, col)
// (when lowercase cell's arg 1 is not a quoted string literal, matching MuParserScript.cpp).
template<typename Fn>
void forEachTwoArgCellColArg(const QString &formula, Fn &&fn)
{
    const int n = formula.size();
    int i = 0;
    while (i < n) {
        const QChar c = formula.at(i);
        if (c == QLatin1Char('"')) {
            ++i;
            while (i < n) {
                if (formula.at(i) == QLatin1Char('\\') && i + 1 < n) {
                    i += 2;
                    continue;
                }
                if (formula.at(i++) == QLatin1Char('"'))
                    break;
            }
            continue;
        }
        if (c == QLatin1Char('#')) {
            while (i < n && formula.at(i) != QLatin1Char('\n'))
                ++i;
            continue;
        }
        if (c.isLetter() || c == QLatin1Char('_')) {
            const int idStart = i++;
            while (i < n && (formula.at(i).isLetterOrNumber() || formula.at(i) == QLatin1Char('_')))
                ++i;
            const QString ident = formula.mid(idStart, i - idStart);
            if (ident != QLatin1String("cell") && ident != QLatin1String("Cell"))
                continue;
            int openPos = i;
            while (openPos < n && formula.at(openPos).isSpace())
                ++openPos;
            if (openPos >= n || formula.at(openPos) != QLatin1Char('('))
                continue;
            int depth = 1;
            int pos = openPos + 1;
            int argStart = pos;
            int commaCount = 0;
            int arg0Start = -1, arg0End = -1;
            int arg1Start = -1, arg1End = -1;
            bool foundClose = false;
            while (pos < n && depth > 0) {
                const QChar ch = formula.at(pos);
                if (ch == QLatin1Char('"')) {
                    ++pos;
                    while (pos < n) {
                        if (formula.at(pos) == QLatin1Char('\\') && pos + 1 < n) {
                            pos += 2;
                            continue;
                        }
                        if (formula.at(pos++) == QLatin1Char('"'))
                            break;
                    }
                    continue;
                }
                if (ch == QLatin1Char('(')) {
                    ++depth;
                } else if (ch == QLatin1Char(')')) {
                    --depth;
                    if (depth == 0) {
                        if (commaCount == 1) {
                            arg1Start = argStart;
                            arg1End = pos;
                        }
                        foundClose = true;
                        break;
                    }
                } else if (ch == QLatin1Char(',') && depth == 1) {
                    if (commaCount == 0) {
                        arg0Start = argStart;
                        arg0End = pos;
                    }
                    ++commaCount;
                    argStart = pos + 1;
                }
                ++pos;
            }
            if (!foundClose || commaCount != 1) {
                i = openPos + 1;
                continue;
            }
            const QString arg0Trim = formula.mid(arg0Start, arg0End - arg0Start).trimmed();
            const bool isCapitalCell = (ident == QLatin1String("Cell"));
            if (!isCapitalCell && arg0Trim.size() >= 2 && arg0Trim.startsWith(QLatin1Char('"'))
                && arg0Trim.endsWith(QLatin1Char('"'))) {
                i = arg1Start;
                continue;
            }
            int tStart = arg1Start;
            int tEnd = arg1End;
            while (tStart < tEnd && formula.at(tStart).isSpace())
                ++tStart;
            while (tEnd > tStart && formula.at(tEnd - 1).isSpace())
                --tEnd;
            if (tEnd > tStart) {
                TwoArgCellMatch m;
                if (tEnd - tStart >= 2 && formula.at(tStart) == QLatin1Char('"')
                    && formula.at(tEnd - 1) == QLatin1Char('"')) {
                    int q = tStart + 1;
                    bool singleLit = false;
                    while (q < tEnd) {
                        if (formula.at(q) == QLatin1Char('\\') && q + 1 < tEnd) {
                            q += 2;
                            continue;
                        }
                        if (formula.at(q) == QLatin1Char('"')) {
                            singleLit = (q == tEnd - 1);
                            break;
                        }
                        ++q;
                    }
                    if (singleLit) {
                        m.quoted = true;
                        m.argStart = tStart + 1;
                        m.argLen = (tEnd - 1) - (tStart + 1);
                        m.text = formula.mid(m.argStart, m.argLen);
                        fn(m);
                    }
                } else {
                    m.quoted = false;
                    m.argStart = tStart;
                    m.argLen = tEnd - tStart;
                    m.text = formula.mid(m.argStart, m.argLen);
                    fn(m);
                }
            }
            i = arg0Start;
            continue;
        }
        ++i;
    }
}

QString pathEscape(QString s)
{
    s.replace(QLatin1String("\\"), QLatin1String("\\\\"));
    s.replace(QLatin1String("/"), QLatin1String("\\/"));
    s.replace(QLatin1String("\""), QLatin1String("\\\""));
    return s;
}

bool encodeTableColArg(const QString &name, QString &out)
{
    if (name.contains(QLatin1Char('/')) || name.contains(QLatin1Char('\\'))) {
        out = pathEscape(name);
        return true;
    }
    return legacyEncode(name, out);
}

// Components of a path argument (resolveColumnPath()), with their span in the raw text.
struct PathComponent
{
    QString text;
    int start = 0; // offset in the raw argument
    int end = 0; // one past the last raw character
};

QVector<PathComponent> splitPathArgument(const QString &raw)
{
    QVector<PathComponent> out;
    PathComponent cur;
    for (int i = 0; i < raw.size(); ++i) {
        const QChar ch = raw.at(i);
        if (ch == QLatin1Char('\\') && i + 1 < raw.size()) {
            cur.text.append(raw.at(++i));
        } else if (ch == QLatin1Char('/')) {
            cur.end = i;
            out.push_back(cur);
            cur = PathComponent();
            cur.start = i + 1;
        } else {
            cur.text.append(ch);
        }
    }
    cur.end = raw.size();
    out.push_back(cur);
    return out;
}

// Text for a column argument written without quotes, col(A): kept unquoted when the new name is
// a plain identifier, quoted otherwise in the function's own convention. False when the name
// cannot be written (a legacy argument with ").
bool bareColumnArgument(const QString &newCol, RefArgStyle style, QString &out)
{
    static const QRegularExpression ident(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
    if (ident.match(newCol).hasMatch()) {
        out = newCol;
        return true;
    }
    if (style == RefArgStyle::Path) {
        out = QLatin1Char('"') + pathEscape(newCol) + QLatin1Char('"');
        return true;
    }
    QString lit;
    if (!legacyEncode(newCol, lit))
        return false;
    out = QLatin1Char('"') + lit + QLatin1Char('"');
    return true;
}

struct FormulaEdit
{
    int start = 0;
    int length = 0;
    QString text;
};

QString applyFormulaEdits(const QString &formula, QVector<FormulaEdit> edits)
{
    if (edits.isEmpty())
        return formula;
    std::sort(edits.begin(), edits.end(),
              [](const FormulaEdit &a, const FormulaEdit &b) { return a.start > b.start; });
    QString out = formula;
    for (const FormulaEdit &e : edits)
        out.replace(e.start, e.length, e.text);
    return out;
}

// Edit for an unquoted argument captured as `capIdx` (it may carry surrounding blanks).
bool bareArgumentEdit(const QRegularExpressionMatch &m, int capIdx, const QString &oldCol,
                      const QString &newCol, RefArgStyle style, FormulaEdit &edit)
{
    const QString raw = m.captured(capIdx);
    const QString arg = raw.trimmed();
    if (arg.isEmpty() || arg != oldCol)
        return false;
    bool isNum = false;
    arg.toInt(&isNum);
    if (isNum)
        return false; // a column number, not a name
    if (!bareColumnArgument(newCol, style, edit.text))
        return false;
    edit.start = m.capturedStart(capIdx) + raw.indexOf(arg);
    edit.length = arg.size();
    return true;
}

// Tables of the application, `self` first (also when it is not registered yet).
QList<Table *> renameTargetTables(ApplicationWindow *app, Table *self)
{
    QList<Table *> out;
    if (self)
        out.append(self);
    if (!app)
        return out;
    for (MyWidget *mw : app->windowsList()) {
        Table *t = qobject_cast<Table *>(mw);
        if (t && t != self && t->d_future_table)
            out.append(t);
    }
    return out;
}

} // namespace

QString Table::rewriteTableRefsInFormula(const QString &formula, const QString &oldTableName,
                                         const QString &newTableName)
{
    if (formula.isEmpty() || oldTableName.isEmpty() || newTableName.isEmpty()
        || oldTableName == newTableName)
        return formula;
    QString out = formula;
    QString encodedNewTable;
    if (encodeTableColArg(newTableName, encodedNewTable)) {
        const QRegularExpression tableColRx(QStringLiteral(
                "((?<![A-Za-z0-9_])(?:tablecol|column__)\\s*\\(\\s*\")"
                "((?:[^\"\\\\]|\\\\.)*)"
                "(\"\\s*,)"));
        QRegularExpressionMatchIterator itTbl = tableColRx.globalMatch(formula);
        QVector<FormulaEdit> tblEdits;
        while (itTbl.hasNext()) {
            const QRegularExpressionMatch m = itTbl.next();
            if (decodeLegacyOrPathToken(m.captured(2)) == oldTableName) {
                tblEdits.push_back(
                        { m.capturedStart(2), int(m.captured(2).size()), encodedNewTable });
            }
        }
        out = applyFormulaEdits(formula, tblEdits);
    }

    // Match the path parsing convention in rewriteColumnRefsInFormula(): for path arguments
    // the second-to-last '/'-separated component is the table name, leaving folder prefixes
    // (e.g. "/Sub/", "../Sub/") and escaped slashes intact.
    QVector<FormulaEdit> edits;
    QRegularExpressionMatchIterator it = renameColRefRx().globalMatch(out);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        if (m.capturedStart(3) < 0)
            continue;
        const RefArgStyle style = quotedArgStyle(m.captured(1));
        const QString raw = m.captured(3);
        const int rawStart = m.capturedStart(3);
        if (style == RefArgStyle::Legacy) {
            // Path-style col("T/A") is passed verbatim to resolveColumnPath(), so split on
            // unescaped '/' and escape '\', '/', and '"' in newTableName (2-arg tablecol/column__
            // use encodeTableColArg above).
            const QVector<PathComponent> parts = splitPathArgument(raw);
            if (parts.size() >= 2 && parts.at(parts.size() - 2).text == oldTableName) {
                const PathComponent &tblPart = parts.at(parts.size() - 2);
                edits.push_back({ rawStart + tblPart.start, tblPart.end - tblPart.start,
                                  pathEscape(newTableName) });
            }
            continue;
        }
        const QVector<PathComponent> parts = splitPathArgument(raw);
        if (parts.size() < 2)
            continue;
        const PathComponent &tblPart = parts.at(parts.size() - 2);
        if (tblPart.text != oldTableName)
            continue;
        edits.push_back(
                { rawStart + tblPart.start, tblPart.end - tblPart.start, pathEscape(newTableName) });
    }
    forEachTwoArgCellColArg(out, [&](const TwoArgCellMatch &cm) {
        if (!cm.quoted)
            return;
        const QVector<PathComponent> parts = splitPathArgument(cm.text);
        if (parts.size() < 2)
            return;
        const PathComponent &tblPart = parts.at(parts.size() - 2);
        if (tblPart.text != oldTableName)
            return;
        edits.push_back({ cm.argStart + tblPart.start, tblPart.end - tblPart.start,
                          pathEscape(newTableName) });
    });
    return applyFormulaEdits(out, edits);
}

QString Table::rewriteColumnRefsInFormula(const QString &formula, const QString &formulaTable,
                                          const QString &targetTable, const QString &oldCol,
                                          const QString &newCol)
{
    if (formula.isEmpty() || targetTable.isEmpty() || oldCol.isEmpty() || newCol.isEmpty()
        || oldCol == newCol)
        return formula;

    QVector<FormulaEdit> edits;

    // col("A"), col("T/A"), col(A), cell("A", i), column("T/A"), ...
    QRegularExpressionMatchIterator it = renameColRefRx().globalMatch(formula);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        const RefArgStyle style = quotedArgStyle(m.captured(1));
        if (m.capturedStart(3) < 0) {
            if (m.captured(1) == QLatin1String("cell"))
                continue; // cell(row, col) is handled by forEachTwoArgCellColArg
            FormulaEdit e;
            if (formulaTable == targetTable && bareArgumentEdit(m, 2, oldCol, newCol, style, e))
                edits.push_back(e);
            continue;
        }
        const QString raw = m.captured(3);
        const int rawStart = m.capturedStart(3);
        if (style == RefArgStyle::Legacy) {
            // col("A") names a column of the formula's table; col("T/A") is read as column A of
            // table T (the dependency analysis), unless the whole text is the column's name.
            if (formulaTable == targetTable
                && (legacyDecode(raw) == oldCol || decodeLegacyOrPathToken(raw) == oldCol)) {
                QString lit;
                if (legacyEncode(newCol, lit))
                    edits.push_back({ rawStart, int(raw.size()), lit });
                continue;
            }
            // col("T/A") is passed on as a path: '/' and '\' of the new name must be escaped.
            // (The script engine cannot read a string that ends in '\'.)
            const QVector<PathComponent> parts = splitPathArgument(raw);
            if (parts.size() < 2 || newCol.endsWith(QLatin1Char('\\')))
                continue;
            const PathComponent &colPart = parts.last();
            if (parts.at(parts.size() - 2).text == targetTable && colPart.text == oldCol)
                edits.push_back({ rawStart + colPart.start, colPart.end - colPart.start,
                                  pathEscape(newCol) });
            continue;
        }
        // cell("I/A", i): the whole text is first looked up as a column of the formula's table
        if (m.captured(1) == QLatin1String("cell") && formulaTable == targetTable
            && decodeLegacyOrPathToken(raw) == oldCol) {
            edits.push_back({ rawStart, int(raw.size()), pathEscape(newCol) });
            continue;
        }
        // path argument: the last component is the column, the one before it the table
        const QVector<PathComponent> parts = splitPathArgument(raw);
        const PathComponent &colPart = parts.last();
        if (colPart.text != oldCol)
            continue;
        const QString refTable = parts.size() >= 2 ? parts.at(parts.size() - 2).text : formulaTable;
        if (refTable != targetTable)
            continue;
        edits.push_back(
                { rawStart + colPart.start, colPart.end - colPart.start, pathEscape(newCol) });
    }

    // Cell(row, col) and cell(row, col) (with quoted "A" / "T/A" or bare A in arg 2)
    forEachTwoArgCellColArg(formula, [&](const TwoArgCellMatch &cm) {
        if (!cm.quoted) {
            if (formulaTable != targetTable || cm.text != oldCol)
                return;
            bool isNum = false;
            cm.text.toInt(&isNum);
            if (isNum)
                return;
            QString rep;
            if (!bareColumnArgument(newCol, RefArgStyle::Path, rep))
                return;
            edits.push_back({ cm.argStart, cm.argLen, rep });
            return;
        }
        if (formulaTable == targetTable && decodeLegacyOrPathToken(cm.text) == oldCol) {
            edits.push_back({ cm.argStart, cm.argLen, pathEscape(newCol) });
            return;
        }
        const QVector<PathComponent> parts = splitPathArgument(cm.text);
        const PathComponent &colPart = parts.last();
        if (colPart.text != oldCol)
            return;
        const QString refTable = parts.size() >= 2 ? parts.at(parts.size() - 2).text : formulaTable;
        if (refTable != targetTable)
            return;
        edits.push_back(
                { cm.argStart + colPart.start, colPart.end - colPart.start, pathEscape(newCol) });
    });

    // tablecol("T", "A"), tablecol("T", A), column__("T", ...)
    QRegularExpressionMatchIterator itTbl = renameTableColRefRx().globalMatch(formula);
    while (itTbl.hasNext()) {
        const QRegularExpressionMatch m = itTbl.next();
        const bool isPathFn = (m.captured(1) == QLatin1String("column__"));
        if (decodeLegacyOrPathToken(m.captured(2)) != targetTable
            && legacyDecode(m.captured(2)) != targetTable)
            continue;
        if (m.capturedStart(4) >= 0) {
            if (isPathFn) {
                if (decodeLegacyOrPathToken(m.captured(4)) != oldCol)
                    continue;
                edits.push_back({ m.capturedStart(4), int(m.captured(4).size()),
                                  pathEscape(newCol) });
            } else {
                QString lit;
                if ((legacyDecode(m.captured(4)) != oldCol
                     && decodeLegacyOrPathToken(m.captured(4)) != oldCol)
                    || !legacyEncode(newCol, lit))
                    continue;
                edits.push_back({ m.capturedStart(4), int(m.captured(4).size()), lit });
            }
        } else {
            FormulaEdit e;
            const RefArgStyle fnStyle = isPathFn ? RefArgStyle::Path : RefArgStyle::Legacy;
            if (bareArgumentEdit(m, 3, oldCol, newCol, fnStyle, e))
                edits.push_back(e);
        }
    }

    if (formulaTable == targetTable) {
        // A name that means something else when written alone (e, pi, the row number i, a variable
        // of the formula) needs the form col("e").
        const bool ambiguous = isReservedFormulaName(newCol)
                || formula.contains(QRegularExpression(QStringLiteral("(?<![A-Za-z0-9_])%1\\s*=(?!=)")
                                                               .arg(QRegularExpression::escape(newCol))));
        forEachBareFormulaIdent(formula, [&](const QString &ident, int start, int end, bool) {
            if (ident != oldCol)
                return;
            QString rep;
            if (!bareColumnArgument(newCol, RefArgStyle::Legacy, rep))
                return;
            if (ambiguous && !rep.startsWith(QLatin1Char('"')))
                rep = QLatin1Char('"') + rep + QLatin1Char('"');
            if (!rep.startsWith(QLatin1Char('"'))) {
                edits.push_back({ start, end - start, rep });
            } else {
                edits.push_back({ start, end - start, QStringLiteral("col(") + rep + QStringLiteral(")") });
            }
        });
    }

    return applyFormulaEdits(formula, edits);
}

void Table::updateCrossTableFormulaReferences(ApplicationWindow *app, const QString &oldTableName,
                                              const QString &newTableName)
{
    if (!app || oldTableName.isEmpty() || newTableName.isEmpty() || oldTableName == newTableName)
        return;
    const QList<Table *> tables = renameTargetTables(app, nullptr);
    for (Table *other : tables) {
        struct PendingUpdate
        {
            int col = 0;
            Interval<int> iv;
            QString formula;
        };
        QVector<PendingUpdate> updates;
        for (int c = 0; c < other->numCols(); ++c) {
            Column *cp = other->column(c);
            if (!cp)
                continue;
            const QList<Interval<int>> ivs = cp->formulaIntervals();
            for (const Interval<int> &iv : ivs) {
                const QString f = cp->formula(iv.start());
                const QString updated = rewriteTableRefsInFormula(f, oldTableName, newTableName);
                if (updated != f)
                    updates.push_back({ c, iv, updated });
            }
        }
        if (updates.isEmpty())
            continue;
        const bool prevGuard = other->d_in_auto_recalc;
        other->d_in_auto_recalc = true;
        other->d_future_table->beginMacro(
                QCoreApplication::translate("WorkbookManager", "Update formula references to %1")
                        .arg(newTableName));
        for (const PendingUpdate &u : updates) {
            if (Column *cp = other->column(u.col))
                cp->setFormula(u.iv, u.formula);
        }
        other->d_future_table->endMacro();
        other->d_in_auto_recalc = prevGuard;
    }
}

namespace {
quint64 s_tableRenamePropagations = 0;
} // namespace

Table::RenamePropagationBlocker::RenamePropagationBlocker(Table *table) : d_table(table)
{
    if (d_table)
        ++d_table->d_rename_propagation_blocked;
}

Table::RenamePropagationBlocker::~RenamePropagationBlocker()
{
    if (d_table)
        --d_table->d_rename_propagation_blocked;
}

Table::ProjectLoadBlocker::ProjectLoadBlocker(ApplicationWindow *app) : d_app(app)
{
    if (d_app) {
        d_previous = d_app->property(kLoadingProjectProperty);
        d_app->setProperty(kLoadingProjectProperty, true);
    }
}

Table::ProjectLoadBlocker::~ProjectLoadBlocker()
{
    if (d_app)
        d_app->setProperty(kLoadingProjectProperty, d_previous);
}

void Table::markFormulaErrorsAfterLoad(const QList<Table *> &tables)
{
    QScopedValueRollback<bool> valGuard(s_validateFormulaErrorsOnly, true);
    for (Table *t : tables) {
        if (!t || !t->autoRecalcFormulas() || !t->scriptEnv)
            continue;
        bool hasCross = false;
        const QVector<int> cols = collectFormulaColumnIndices(t, -1, 0, &hasCross);
        if (hasCross)
            t->evaluateCrossTableDag(cols, false);
    }
}

quint64 Table::tableRenamePropagationCount()
{
    return s_tableRenamePropagations;
}

QStringList Table::colNamesInRange(int first, int count) const
{
    QStringList out;
    for (int i = 0; i < count; ++i) {
        const Column *c = d_future_table ? d_future_table->column(first + i) : nullptr;
        out << (c ? c->name() : QString());
    }
    return out;
}

void Table::propagateRelabeledColumnNames(const QStringList &oldNames,
                                          const QStringList &namesBeforeImport, int firstCol)
{
    if (!d_future_table || oldNames.isEmpty())
        return;
    if (isUndoRedoReplaying()
        || (d_future_table->undoStack() && !isUndoStackInMacro(d_future_table->undoStack())))
        return;

    // Only names that are gone: a name still in the table resolves to that column by name.
    // And only onto names the import brought in: a new name that some column of the table
    // already had before the import (a header moved to another position, [A,B] -> [C,A], or the
    // name of a removed column, [A,B,C] -> [C,X]) is not a rename target, otherwise the
    // references to the vanished name would silently merge with those to that other column.
    // The new names are all in the table and the rewritten old names are not, so applying the
    // pairs one after the other cannot chain (A -> B -> C).
    const QStringList finalNames = colNames();
    QVector<QPair<QString, QString>> renames;
    for (int i = 0; i < oldNames.size(); ++i) {
        const Column *c = d_future_table->column(firstCol + i);
        if (!c)
            continue;
        const QString &oldName = oldNames.at(i);
        const QString newName = c->name();
        if (oldName.isEmpty() || newName.isEmpty() || oldName == newName
            || finalNames.contains(oldName) || namesBeforeImport.contains(newName))
            continue;
        renames.push_back(qMakePair(oldName, newName));
    }
    if (renames.isEmpty())
        return;

    const QString selfName = name();
    const QList<Table *> tables = renameTargetTables(owningApplicationWindowForTable(this), this);
    for (Table *t : tables) {
        const QString formulaTable = t->name();
        const bool prevGuard = t->d_in_auto_recalc;
        t->d_in_auto_recalc = true;
        for (int i = 0; i < t->numCols(); ++i) {
            Column *cp = t->column(i);
            if (!cp)
                continue;
            const QList<Interval<int>> formulaIntervals = cp->formulaIntervals();
            for (const Interval<int> &interval : formulaIntervals) {
                const QString formula = cp->formula(interval.start());
                QString updated = formula;
                for (const auto &r : renames)
                    updated = rewriteColumnRefsInFormula(updated, formulaTable, selfName, r.first,
                                                         r.second);
                if (updated != formula)
                    cp->setFormula(interval, updated);
            }
        }
        t->d_in_auto_recalc = prevGuard;
    }
}

void Table::handleAspectDescriptionAboutToChange(const AbstractAspect *aspect)
{
    if (d_future_table && aspect == d_future_table) {
        d_stored_table_name = aspect->name();
        d_has_stored_table_name = true;
        return;
    }
    const Column *col = qobject_cast<const Column *>(aspect);
    if (col && d_future_table && d_future_table->columnIndex(col) != -1) {
        d_stored_column_labels[col] = aspect->name();
    }
}

void Table::handleAspectDescriptionChange(const AbstractAspect *aspect)
{
    if (isUndoRedoReplaying())
        enqueueUndoRedoErrorRefresh(this);
    if (aspect == d_future_table) {
        setObjectName(d_future_table->name());
        updateCaption();
        if (!d_has_stored_table_name)
            return;
        const QString oldTableName = d_stored_table_name;
        const QString newTableName = d_future_table->name();
        d_stored_table_name.clear();
        d_has_stored_table_name = false;
        if (oldTableName.isEmpty() || oldTableName == newTableName)
            return;
        // A table being read from a project (temporary name -> saved name -> unique name): the
        // loader records the renames and names the explorer item itself.
        if (isRenamePropagationBlocked())
            return;
        // A rename, or the undo / redo of one: graphs, graph undo snapshots and the project
        // explorer follow the name each time. Formula references are rewritten only on the
        // forward edit (inside the rename macro); undo / redo replays those commands.
        ApplicationWindow *aw = owningApplicationWindowForTable(this);
        if (!aw || !aw->windowsList().contains(this))
            return;
        ++s_tableRenamePropagations;
        aw->updateTableNames(oldTableName, newTableName);
        aw->renameListViewItem(oldTableName, newTableName);
        aw->modifiedProject();
        const bool forwardEdit = !isUndoRedoReplaying()
                && (!d_future_table->undoStack()
                    || isUndoStackInMacro(d_future_table->undoStack()));
        if (forwardEdit)
            updateCrossTableFormulaReferences(aw, oldTableName, newTableName);
        return;
    }
    const Column *col = qobject_cast<const Column *>(aspect);
    if (!col || !d_future_table)
        return;
    const int colIdx = d_future_table->columnIndex(col);
    if (colIdx == -1)
        return;

    const bool inUndoOrOutsideMacro = isUndoRedoReplaying()
            || (d_future_table->undoStack() && !isUndoStackInMacro(d_future_table->undoStack()));

    if (d_stored_column_labels.contains(col)) {
        const QString old_name = d_stored_column_labels.take(col);
        const QString new_name = col->name();
        if (old_name != new_name) {
            emit changedColHeader(name() + "_" + old_name, name() + "_" + new_name);

            // Not for a column re-pointed through a temporary name (re-import, overwrite
            // import): the columns are matched by name there, so the references keep theirs.
            if (!inUndoOrOutsideMacro && !isRenamePropagationBlocked()) {
                // References to this column, resolved like the formula dependency analysis:
                // own-table col("A") / col("Self/A") / tablecol("Self","A") and other tables'
                // col("Self/A") / tablecol("Self","A"). tablecol("Other","A") in this table is
                // left alone. The setFormula commands join the rename macro (undoable).
                const QString selfName = name();
                const QList<Table *> tables =
                        renameTargetTables(owningApplicationWindowForTable(this), this);
                for (Table *t : tables) {
                    const QString formulaTable = t->name();
                    const bool prevGuard = t->d_in_auto_recalc;
                    t->d_in_auto_recalc = true;
                    for (int i = 0; i < t->numCols(); i++) {
                        Column *cp = t->column(i);
                        if (!cp)
                            continue;
                        const QList<Interval<int>> formula_intervals = cp->formulaIntervals();
                        for (const Interval<int> &interval : formula_intervals) {
                            const QString formula = cp->formula(interval.start());
                            const QString updated = rewriteColumnRefsInFormula(
                                    formula, formulaTable, selfName, old_name, new_name);
                            if (updated != formula)
                                cp->setFormula(interval, updated);
                        }
                    }
                    t->d_in_auto_recalc = prevGuard;
                }
            }
        }
    }

    if (!inUndoOrOutsideMacro && d_auto_recalc_formulas && !d_in_auto_recalc
        && !col->formulaIntervals().isEmpty()) {
        d_in_auto_recalc = true;
        recalculateColumnInternal(colIdx, false, true);
        d_in_auto_recalc = false;
    }
    handleChange();
}

// this function is for backwards compatibility (used by Python),
void Table::importASCII(const QString &fname, const QString &sep, int ignoredLines, bool renameCols,
                        bool stripSpaces, bool simplifySpaces, bool newTable)
{
    Q_UNUSED(newTable)

    AsciiTableImportFilter filter;
    filter.set_ignored_lines(ignoredLines);
    filter.set_separator(sep);
    filter.set_first_row_names_columns(renameCols);
    filter.set_trim_whitespace(stripSpaces);
    filter.set_simplify_whitespace(simplifySpaces);

    QFile file(fname);
    if (file.open(QIODevice::ReadOnly)) {
        future::Table *temp = static_cast<future::Table *>(filter.importAspect(file));
        if (!temp || temp->columnCount() == 0) {
            delete temp;
            d_import_failed = true;
            d_last_import_error = tr("Could not parse data from file: %1")
                                          .arg(QDir::toNativeSeparators(fname));
            const QString refusal = AsciiTableImportFilter::lastImportReport().refusal;
            if (!refusal.isEmpty())
                d_last_import_error += QStringLiteral("\n") + refusal;
            return;
        }
        d_import_failed = false;
        const int prevRows = numRows();
        const int newRows = temp->rowCount();
        const int importedSpan = computeImportedColumnSpan(d_future_table);
        const int overwritten_cols = qMin(temp->columnCount(), importedSpan);
        if (newRows != prevRows)
            d_future_table->setRowCount(newRows);
        QVector<QString> targetNames(overwritten_cols);
        for (int i = 0; i < overwritten_cols; i++) {
            Column *dst = column(i);
            Column *src = temp->column(i);
            if (!dst || !src)
                continue;
            dst->clearFormulas();
            dst->clearMasks();
            if (src->columnMode() != dst->columnMode())
                dst->setColumnMode(src->columnMode());
            dst->copy(src);
            if (src->columnMode() == SciDAVis::ColumnMode::DateTime) {
                if (auto *srcDT2S = dynamic_cast<DateTime2StringFilter *>(src->outputFilter())) {
                    if (auto *dstDT2S = dynamic_cast<DateTime2StringFilter *>(dst->outputFilter()))
                        dstDT2S->setFormat(srcDT2S->format());
                }
            }
            if (renameCols)
                targetNames[i] = src->name();
        }
        // every name the table had before the import, the removed columns included
        const QStringList namesBeforeImport = colNames();
        // Remove the surplus imported columns first, so that a header moving left ([A,B,C] ->
        // [C,A]) does not collide with the old column "C" during the rename below.
        if (importedSpan > overwritten_cols)
            d_future_table->removeColumns(overwritten_cols, importedSpan - overwritten_cols);
        QStringList oldNames;
        if (renameCols) {
            // matched by name: formula references keep the names they use (the names that are
            // gone afterwards are rewritten by propagateRelabeledColumnNames below)
            oldNames = colNamesInRange(0, overwritten_cols);
            RenamePropagationBlocker renameBlocker(this);
            int tmpIdx = 0;
            for (int i = 0; i < overwritten_cols; i++) {
                Column *dst = column(i);
                if (!dst || targetNames[i].isEmpty() || dst->name() == targetNames[i])
                    continue;
                QString tmpName;
                do {
                    tmpName = QStringLiteral("__tg_ascii_tmp_%1").arg(tmpIdx++);
                } while (d_future_table->column(tmpName, false) != nullptr
                         || targetNames.contains(tmpName));
                dst->setName(tmpName);
            }
            for (int i = 0; i < overwritten_cols; i++) {
                Column *dst = column(i);
                if (!dst || targetNames[i].isEmpty() || dst->name() == targetNames[i])
                    continue;
                dst->setName(targetNames[i]);
            }
        }
        String2DoubleFilter *numFilter = nullptr;
        QList<Column *> extraCols;
        for (int i = overwritten_cols; i < temp->columnCount(); i++) {
            Column *src = temp->column(i);
            if (!src)
                continue;
            Column *new_col = new Column(src->name(), SciDAVis::ColumnMode::Numeric);
            new_col->setPlotDesignation(SciDAVis::Y);
            if (src->columnMode() == SciDAVis::ColumnMode::Numeric) {
                new_col->copy(src);
            } else if (src->columnMode() == SciDAVis::ColumnMode::Text) {
                if (!numFilter)
                    numFilter = new String2DoubleFilter;
                numFilter->input(0, src);
                new_col->copy(numFilter->output(0));
            } else {
                new_col->setColumnMode(src->columnMode());
                new_col->copy(src);
            }
            extraCols.append(new_col);
        }
        if (!extraCols.isEmpty())
            d_future_table->insertColumns(overwritten_cols, extraCols);
        propagateRelabeledColumnNames(oldNames, namesBeforeImport);
        delete numFilter;
        d_future_table->setImportSource(fname, QString(), sep,
                                        AsciiTableImportFilter::dialogDefaultEncoding(),
                                        ignoredLines,
                                        AsciiTableImportFilter::dialogDefaultUnitsRow(),
                                        temp->columnCount());
        const QVector<int> derivedCols =
                collectPreservedFormulaCols(d_future_table, temp->columnCount(), prevRows, newRows);
        if (!derivedCols.isEmpty() && d_auto_recalc_formulas && !isUndoRedoReplaying()) {
            evaluateCrossTableDag(derivedCols, true);
            reportFormulaErrorsToUser(-1);
        }
        delete temp;
        setWindowLabel(fname);
    } else {
        d_import_failed = true;
        d_last_import_error = tr("Could not open the file: %1\n%2")
                                      .arg(QDir::toNativeSeparators(fname), file.errorString());
    }
}

void Table::assignImportedPlotDesignations(QList<Column *> &cols, const QVector<bool> &colIsNumeric)
{
    const int n = cols.size();
    if (n <= 0)
        return;

    auto isColNum = [&colIsNumeric](int idx) -> bool {
        return idx >= 0 && idx < colIsNumeric.size() && colIsNumeric[idx];
    };

    auto looksLikeYErr = [](const Column *col) -> bool {
        if (!col)
            return false;
        static const QRegularExpression kXErrGuardRe(
                QStringLiteral("(?:^|[\\s_\\(\\[\\-])x_?err(?:$|[\\s_\\)\\]\\d])"),
                QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression kYErrRe(
                QStringLiteral("(?:^|[\\s_\\(\\[\\-])(sd|se|sem|stddev|std\\.?\\s*dev|stdev|err|"
                               "error|yerr|\\x{00B1}|\\+/-)(?:$|[\\s_\\)\\]\\d])"),
                QRegularExpression::CaseInsensitiveOption);
        const QString sName = col->name().trimmed();
        const QString lName = col->longName().trimmed();
        if (kXErrGuardRe.match(sName).hasMatch() || kXErrGuardRe.match(lName).hasMatch())
            return false;
        return kYErrRe.match(sName).hasMatch() || kYErrRe.match(lName).hasMatch();
    };
    // "sigma" is the stress as well as a standard deviation ("strain,sigma",
    // "T,sigma_y,sigma_uts"): it is the error of the column before it only when it names that
    // column ("Load,Load sigma", "y,sigma(y)") or follows a plain "y" or a mean without naming
    // anything ("y1,sigma1").
    auto isSigmaOf = [](const Column *col, const Column *before) -> bool {
        if (!col || !before)
            return false;
        static const QRegularExpression kSigmaRe(
                QStringLiteral("^(?:(.*?)[\\s_\\(\\[\\-]+)?sigma\\d*(?:[\\s_\\(\\[\\-]+(.*?)[\\)\\]]*)?$"),
                QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression kPlainRe(
                QStringLiteral("^(?:y_?\\d*|mean|avg|average)$"),
                QRegularExpression::CaseInsensitiveOption);
        const QStringList names { before->name().trimmed(), before->longName().trimmed() };
        for (const QString &own : { col->name().trimmed(), col->longName().trimmed() }) {
            const QRegularExpressionMatch m = kSigmaRe.match(own);
            if (!m.hasMatch())
                continue;
            QString of = (m.captured(1) + m.captured(2)).trimmed();
            bool isIndex = false;
            of.toInt(&isIndex);
            const bool alone = of.isEmpty() || isIndex;
            if (of.isEmpty())
                of = col->units().trimmed(); // "sigma(y)" is split into a name and "units"
            for (const QString &name : names) {
                if (!name.isEmpty()
                    && ((alone && kPlainRe.match(name).hasMatch())
                        || of.compare(name, Qt::CaseInsensitive) == 0))
                    return true;
            }
        }
        return false;
    };

    // Names, values and their errors ("Condition,HV,SD"): the names are the X categories.
    static const QRegularExpression kErrorJaRe(QStringLiteral("(?:標準偏差|(?<!相対)誤差)$"));
    const bool namesValuesErrors = n == 3 && !isColNum(0) && isColNum(1) && isColNum(2) && cols[1]
            && cols[2]
            && (looksLikeYErr(cols[2]) || isSigmaOf(cols[2], cols[1])
                || kErrorJaRe.match(cols[2]->name().trimmed()).hasMatch()
                || kErrorJaRe.match(cols[2]->longName().trimmed()).hasMatch());

    int firstXIdx = 0;
    if (n >= 3 && !isColNum(0) && isColNum(1) && isColNum(2) && !namesValuesErrors) {
        if (cols[0])
            cols[0]->setPlotDesignation(SciDAVis::noDesignation);
        firstXIdx = 1;
    }
    if (cols[firstXIdx])
        cols[firstXIdx]->setPlotDesignation(SciDAVis::X);

    auto isPureDigits = [](const QString &s) -> bool {
        if (s.isEmpty())
            return false;
        for (QChar ch : s) {
            if (!ch.isDigit())
                return false;
        }
        return true;
    };

    auto stripTrailingIndex = [&isPureDigits](const QString &raw, QString &outBase, int &outNum) {
        outBase.clear();
        outNum = 0;
        const QString s = raw.trimmed();
        if (s.isEmpty())
            return;
        static const QRegularExpression kIdxRe(QStringLiteral("^(.+?)[_\\-\\s]*(\\d+)$"));
        const QRegularExpressionMatch m = kIdxRe.match(s);
        if (m.hasMatch()) {
            const QString b = m.captured(1).trimmed();
            bool ok = false;
            const int num = m.captured(2).toInt(&ok);
            if (ok && !b.isEmpty() && !isPureDigits(b)) {
                outBase = b.toLower();
                outNum = num;
                return;
            }
        }
        if (!isPureDigits(s))
            outBase = s.toLower();
    };

    Column *firstX = cols[firstXIdx];
    QString xShortBase, xLongBase;
    int xShortNum = 0, xLongNum = 0;
    if (firstX) {
        stripTrailingIndex(firstX->name(), xShortBase, xShortNum);
        stripTrailingIndex(firstX->longName(), xLongBase, xLongNum);
    }
    const QString xUnits = firstX ? firstX->units().trimmed() : QString();

    auto looksLikeSecondaryX = [&](const Column *col, int colIdx) -> bool {
        if (!col)
            return false;
        const QString sName = col->name().trimmed();
        const QString lName = col->longName().trimmed();
        const QString uName = col->units().trimmed();

        // Explicit [X] / [X2] marker (or splitHeaderNameAndUnits put "X" into units from "Time [X]")
        static const QRegularExpression kExplicitXRe(
                QStringLiteral("(?:^|[\\s_])\\[X\\d*\\](?:$|[\\s_])"),
                QRegularExpression::CaseInsensitiveOption);
        if (kExplicitXRe.match(sName).hasMatch() || kExplicitXRe.match(lName).hasMatch()
            || uName.compare(QLatin1String("X"), Qt::CaseInsensitive) == 0) {
            return true;
        }

        // Conservative sequential X pattern: require at least one following numeric Y candidate
        bool hasFollowingNumeric = false;
        for (int k = colIdx + 1; k < n; ++k) {
            if (isColNum(k)) {
                hasFollowingNumeric = true;
                break;
            }
        }
        if (!hasFollowingNumeric)
            return false;

        if (!xUnits.isEmpty() && !uName.isEmpty()
            && xUnits.compare(uName, Qt::CaseInsensitive) != 0) {
            return false;
        }

        QString cShortBase, cLongBase;
        int cShortNum = 0, cLongNum = 0;
        stripTrailingIndex(sName, cShortBase, cShortNum);
        stripTrailingIndex(lName, cLongBase, cLongNum);

        if (cShortBase == QLatin1String("x") && cShortNum >= 2)
            return true;
        if (cLongBase == QLatin1String("x") && cLongNum >= 2)
            return true;

        auto matchesFirstXBase = [&](const QString &cBase, int cNum) -> bool {
            if (cBase.isEmpty() || cNum < 2)
                return false;
            return (!xShortBase.isEmpty() && cBase == xShortBase)
                    || (!xLongBase.isEmpty() && cBase == xLongBase);
        };
        if (matchesFirstXBase(cShortBase, cShortNum) || matchesFirstXBase(cLongBase, cLongNum))
            return true;

        // Duplicate header columns like "Strain, Stress, Strain, Stress" produce shortName
        // "Strain_2" with longName "Strain".
        if (!lName.isEmpty() && firstX && !firstX->longName().trimmed().isEmpty()
            && lName.compare(firstX->longName().trimmed(), Qt::CaseInsensitive) == 0) {
            return true;
        }
        return false;
    };

    bool seenY = false;
    for (int c = firstXIdx + 1; c < n; ++c) {
        if (!cols[c])
            continue;
        SciDAVis::PlotDesignation pd = SciDAVis::Y;
        if (isColNum(c)) {
            if (seenY
                && (namesValuesErrors || looksLikeYErr(cols[c])
                    || isSigmaOf(cols[c], cols[c - 1]))) {
                pd = SciDAVis::yErr;
            } else if (seenY && looksLikeSecondaryX(cols[c], c)) {
                pd = SciDAVis::X;
                seenY = false;
            } else {
                seenY = true;
            }
        }
        cols[c]->setPlotDesignation(pd);
    }
}
