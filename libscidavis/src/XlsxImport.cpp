/***************************************************************************
    File                 : XlsxImport.cpp
    Project              : ToriGraph / SciDAVis
    Description          : Excel 2007+ workbook (.xlsx / .xlsm) reader without
                           external libraries.
 ***************************************************************************/

#include "XlsxImport.h"

#include "core/Project.h"
#include "ApplicationWindow.h"
#include "I18nJapanese.h"
#include "MyWidget.h"
#include "SafeModalDialog.h"
#include "Table.h"
#include "Workbook.h"
#include "ZipReader.h"
#include "future/core/column/Column.h"
#include "future/core/datatypes/DateTime2StringFilter.h"
#include "future/core/datatypes/Double2StringFilter.h"
#include "future/table/AsciiTableImportFilter.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QCheckBox>
#include <QFileDialog>
#include <QGridLayout>
#include <QFileInfo>
#include <QHash>
#include <QLocale>
#include <QMessageBox>
#include <QRegularExpression>
#include <QSet>
#include <QStatusBar>
#include <QXmlStreamReader>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>

namespace XlsxImport {

namespace {

constexpr int kMaxRows = 1048576;
constexpr int kMaxCols = 16384;
constexpr qint64 kMaxTotalCells = 20000000LL;
constexpr double kMaxAbsDateSerial = 36520590.0;

QString trX(const char *s)
{
    registerTranslations();
    return QCoreApplication::translate("XlsxImport", s);
}

// ---------------------------------------------------------------------------
// Package parts
// ---------------------------------------------------------------------------
struct Relationship
{
    QString type;
    QString target; // resolved part path inside the archive
};

QString dirOfPart(const QString &part)
{
    const int slash = part.lastIndexOf(QLatin1Char('/'));
    return slash < 0 ? QString() : part.left(slash);
}

QString resolvePartPath(const QString &baseDir, const QString &target)
{
    QString t = target;
    t.replace(QLatin1Char('\\'), QLatin1Char('/'));
    QString combined;
    if (t.startsWith(QLatin1Char('/')))
        combined = t.mid(1);
    else
        combined = baseDir.isEmpty() ? t : baseDir + QLatin1Char('/') + t;
    QStringList out;
    for (const QString &seg : combined.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
        if (seg == QLatin1String("."))
            continue;
        if (seg == QLatin1String("..")) {
            if (!out.isEmpty())
                out.removeLast();
            continue;
        }
        out << seg;
    }
    return out.join(QLatin1Char('/'));
}

QHash<QString, Relationship> parseRelationships(const QByteArray &xml, const QString &baseDir)
{
    QHash<QString, Relationship> rels;
    QXmlStreamReader r(xml);
    while (!r.atEnd()) {
        if (r.readNext() != QXmlStreamReader::StartElement)
            continue;
        if (r.name() != QLatin1String("Relationship"))
            continue;
        const QXmlStreamAttributes a = r.attributes();
        if (a.value(QLatin1String("TargetMode")).compare(QLatin1String("External"),
                                                         Qt::CaseInsensitive)
            == 0)
            continue;
        Relationship rel;
        rel.type = a.value(QLatin1String("Type")).toString();
        rel.target = resolvePartPath(baseDir, a.value(QLatin1String("Target")).toString());
        rels.insert(a.value(QLatin1String("Id")).toString(), rel);
    }
    return rels;
}

bool readPart(const torizip::ZipArchive &zip, const QString &part, QByteArray &out,
              QString *outErr, bool *outMissing = nullptr)
{
    if (outMissing)
        *outMissing = false;
    const int idx = zip.findExactEntry(part);
    if (idx < 0) {
        if (outMissing)
            *outMissing = true;
        if (outErr)
            *outErr = QStringLiteral("missing part '%1'").arg(part);
        return false;
    }
    return zip.extract(idx, out, outErr);
}

bool typeEndsWith(const QString &type, const char *suffix)
{
    return type.endsWith(QLatin1String(suffix), Qt::CaseInsensitive);
}

// Characters that XML cannot hold, or would change, are written as _xHHHH_ in the texts of a
// workbook (ST_Xstring): "_x000D_" is a carriage return, "_x005F_" an underscore. Line ends become
// "\n" as everywhere else in XML.
QString unescapedText(QString text)
{
    static const QRegularExpression code(QStringLiteral("_x([0-9A-Fa-f]{4})_"));
    if (!text.contains(QLatin1String("_x")))
        return text;
    QString out;
    int last = 0;
    auto it = code.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        out += text.midRef(last, m.capturedStart() - last);
        const ushort c = ushort(m.capturedRef(1).toUInt(nullptr, 16));
        if (c >= 0x20 || c == '\t' || c == '\n' || c == '\r') // other control codes are dropped
            out += QChar(c);
        last = m.capturedEnd();
    }
    if (last == 0)
        return text;
    out += text.midRef(last);
    out.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    while (out.endsWith(QLatin1Char('\r'))) // no line follows
        out.chop(1);
    return out.replace(QLatin1Char('\r'), QLatin1Char('\n'));
}

// Text of an <si> / <is> element: every <t>, phonetic guides (<rPh>, furigana) left out.
QString readRichText(QXmlStreamReader &r)
{
    const QString endName = r.name().toString();
    QString text;
    while (!r.atEnd()) {
        const QXmlStreamReader::TokenType tt = r.readNext();
        if (tt == QXmlStreamReader::StartElement) {
            if (r.name() == QLatin1String("rPh") || r.name() == QLatin1String("phoneticPr"))
                r.skipCurrentElement();
            else if (r.name() == QLatin1String("t"))
                text += r.readElementText(QXmlStreamReader::IncludeChildElements);
        } else if (tt == QXmlStreamReader::EndElement && r.name() == endName) {
            break;
        }
    }
    return unescapedText(text);
}

// Returns false (with `outErr` set) when the XML is malformed instead of silently handing
// back the strings read so far (C3-12).
bool parseSharedStrings(const QByteArray &xml, QStringList &strings, QString *outErr)
{
    strings.clear();
    QXmlStreamReader r(xml);
    while (!r.atEnd()) {
        if (r.readNext() == QXmlStreamReader::StartElement && r.name() == QLatin1String("si"))
            strings << readRichText(r);
    }
    if (r.hasError()) {
        strings.clear();
        if (outErr)
            *outErr = QStringLiteral("sharedStrings.xml (line %1): %2")
                              .arg(r.lineNumber())
                              .arg(r.errorString());
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Number formats: which cell styles show an Excel serial number as a date/time
// ---------------------------------------------------------------------------
struct FormatKind
{
    bool isDate = false;
    bool datePart = false;
    bool timePart = false;
};

FormatKind classifyFormatCode(const QString &code)
{
    FormatKind k;
    // First section only ("pos;neg;zero;text")
    QString s;
    bool inQuote = false;
    for (int i = 0; i < code.size(); ++i) {
        const QChar c = code.at(i);
        if (c == QLatin1Char('"')) {
            inQuote = !inQuote;
            continue;
        }
        if (inQuote)
            continue;
        if (c == QLatin1Char('\\') || c == QLatin1Char('_') || c == QLatin1Char('*')) {
            ++i; // escaped / padding character
            continue;
        }
        if (c == QLatin1Char(';'))
            break;
        if (c == QLatin1Char('[')) {
            const int close = code.indexOf(QLatin1Char(']'), i + 1);
            if (close < 0)
                break;
            const QString inner = code.mid(i + 1, close - i - 1).toLower();
            static const QRegularExpression kElapsed(QStringLiteral("^(h+|m+|s+)$"));
            if (kElapsed.match(inner).hasMatch())
                return FormatKind(); // elapsed time ([h]:mm) is a duration, keep the number
            i = close;
            continue;
        }
        s += c;
    }
    s = s.toLower();
    s.remove(QStringLiteral("general"));
    static const QRegularExpression kFracSec(QStringLiteral("s\\.0+"));
    s.replace(kFracSec, QStringLiteral("s"));
    if (s.contains(QLatin1Char('0')) || s.contains(QLatin1Char('#'))
        || s.contains(QLatin1Char('?')) || s.contains(QLatin1Char('@')))
        return FormatKind();
    const bool hasH = s.contains(QLatin1Char('h'));
    const bool hasS = s.contains(QLatin1Char('s'));
    const bool hasM = s.contains(QLatin1Char('m'));
    const bool hasYD = s.contains(QLatin1Char('y')) || s.contains(QLatin1Char('d'))
            || s.contains(QLatin1Char('g')) || s.contains(QLatin1Char('e'));
    k.timePart = hasH || hasS || s.contains(QStringLiteral("am/pm"));
    k.datePart = hasYD || (hasM && !k.timePart);
    k.isDate = k.timePart || k.datePart;
    return k;
}

FormatKind classifyBuiltinFormat(int id)
{
    FormatKind k;
    if ((id >= 14 && id <= 17) || (id >= 27 && id <= 31) || (id >= 34 && id <= 36)
        || (id >= 50 && id <= 58)) {
        k.isDate = k.datePart = true;
    } else if ((id >= 18 && id <= 21) || id == 32 || id == 33 || id == 45 || id == 47) {
        k.isDate = k.timePart = true;
    } else if (id == 22) {
        k.isDate = k.datePart = k.timePart = true;
    }
    return k;
}

bool parseStyles(const QByteArray &xml, QVector<FormatKind> &kinds, QString *outErr)
{
    kinds.clear();
    QHash<int, QString> customFormats;
    QVector<int> xfFormatIds;
    QXmlStreamReader r(xml);
    bool inCellXfs = false;
    while (!r.atEnd()) {
        const QXmlStreamReader::TokenType tt = r.readNext();
        if (tt == QXmlStreamReader::StartElement) {
            if (r.name() == QLatin1String("numFmt")) {
                const QXmlStreamAttributes a = r.attributes();
                bool ok = false;
                const int id = a.value(QLatin1String("numFmtId")).toInt(&ok);
                if (ok && id >= 0)
                    customFormats.insert(id, a.value(QLatin1String("formatCode")).toString());
            } else if (r.name() == QLatin1String("cellXfs")) {
                inCellXfs = true;
            } else if (inCellXfs && r.name() == QLatin1String("xf")) {
                xfFormatIds << r.attributes().value(QLatin1String("numFmtId")).toInt();
            }
        } else if (tt == QXmlStreamReader::EndElement && r.name() == QLatin1String("cellXfs")) {
            inCellXfs = false;
        }
    }
    if (r.hasError()) {
        if (outErr)
            *outErr = QStringLiteral("styles.xml (line %1): %2")
                              .arg(r.lineNumber())
                              .arg(r.errorString());
        return false;
    }
    kinds.reserve(xfFormatIds.size());
    for (int id : xfFormatIds) {
        auto it = customFormats.constFind(id);
        kinds << ((it != customFormats.constEnd()) ? classifyFormatCode(it.value())
                                                   : classifyBuiltinFormat(id));
    }
    return true;
}

// ---------------------------------------------------------------------------
// Worksheet
// ---------------------------------------------------------------------------
// "B12" -> col 1, row 11. Returns false for malformed references.
bool parseCellRef(const QStringRef &ref, int &col, int &row)
{
    int i = 0;
    int c = 0;
    while (i < ref.size() && ref.at(i).isLetter()) {
        const int ch = ref.at(i).toUpper().unicode();
        if (ch < 'A' || ch > 'Z')
            return false;
        c = c * 26 + (ch - 'A' + 1);
        if (c > kMaxCols)
            return false;
        ++i;
    }
    if (i == 0 || i >= ref.size())
        return false;
    bool ok = false;
    const int rr = ref.mid(i).toInt(&ok);
    if (!ok || rr < 1 || rr > kMaxRows)
        return false;
    col = c - 1;
    row = rr - 1;
    return true;
}

double dateTimeToSerial(const QDateTime &dt, bool date1904)
{
    QDate base;
    if (date1904)
        base = QDate(1904, 1, 1);
    else if (dt.date() >= QDate(1900, 1, 1) && dt.date() < QDate(1900, 3, 1))
        base = QDate(1899, 12, 31);
    else
        base = QDate(1899, 12, 30);
    const qint64 days = base.daysTo(dt.date());
    return double(days) + double(dt.time().msecsSinceStartOfDay()) / 86400000.0;
}

bool parseWorksheet(const QByteArray &xml, const QStringList &sharedStrings,
                    const QVector<FormatKind> &styles, bool date1904, Sheet &sheet,
                    QString *outErr)
{
    struct SparseCell
    {
        int row = 0;
        int col = 0;
        int seq = 0;
        Cell cell;
    };

    QVector<SparseCell> sparseCells;
    QXmlStreamReader r(xml);
    int curRow = -1;
    int curCol = -1;
    int seqCounter = 0;
    while (!r.atEnd()) {
        const QXmlStreamReader::TokenType tt = r.readNext();
        if (tt != QXmlStreamReader::StartElement)
            continue;
        if (r.name() == QLatin1String("row")) {
            bool ok = false;
            const int rr = r.attributes().value(QLatin1String("r")).toInt(&ok);
            curRow = (ok && rr >= 1 && rr <= kMaxRows) ? rr - 1 : curRow + 1;
            curCol = -1;
            continue;
        }
        if (r.name() == QLatin1String("mergeCell")) {
            const QStringRef ref = r.attributes().value(QLatin1String("ref"));
            const int colon = ref.indexOf(QLatin1Char(':'));
            if (colon > 0) {
                int c1 = 0, r1 = 0, c2 = 0, r2 = 0;
                if (parseCellRef(ref.left(colon), c1, r1)
                    && parseCellRef(ref.mid(colon + 1), c2, r2)) {
                    MergeRange mr;
                    mr.top = std::min(r1, r2);
                    mr.bottom = std::max(r1, r2);
                    mr.left = std::min(c1, c2);
                    mr.right = std::max(c1, c2);
                    if (mr.top < mr.bottom || mr.left < mr.right)
                        sheet.mergedCells.append(mr);
                }
            }
            continue;
        }
        if (r.name() != QLatin1String("c"))
            continue;

        const QXmlStreamAttributes a = r.attributes();
        int col = curCol + 1;
        int row = std::max(0, curRow);
        if (a.hasAttribute(QLatin1String("r"))) {
            int pc = 0, pr = 0;
            if (parseCellRef(a.value(QLatin1String("r")), pc, pr)) {
                col = pc;
                row = pr;
            }
        }
        curCol = col;
        if (curRow < 0)
            curRow = row;
        const QString type = a.value(QLatin1String("t")).toString();
        bool styleOk = false;
        const int styleIdx = a.value(QLatin1String("s")).toInt(&styleOk);

        QString valueText;
        QString inlineText;
        bool hasValue = false;
        bool hasInline = false;
        bool hasFormula = false;
        while (!r.atEnd()) {
            const QXmlStreamReader::TokenType ct = r.readNext();
            if (ct == QXmlStreamReader::StartElement) {
                if (r.name() == QLatin1String("v")) {
                    valueText = r.readElementText(QXmlStreamReader::IncludeChildElements);
                    hasValue = true;
                } else if (r.name() == QLatin1String("is")) {
                    inlineText = readRichText(r);
                    hasInline = true;
                } else {
                    if (r.name() == QLatin1String("f"))
                        hasFormula = true;
                    r.skipCurrentElement(); // <f>, <extLst>
                }
            } else if (ct == QXmlStreamReader::EndElement && r.name() == QLatin1String("c")) {
                break;
            }
        }

        Cell cell;
        if (type == QLatin1String("s")) {
            bool ok = false;
            const int idx = valueText.trimmed().toInt(&ok);
            if (ok && idx >= 0 && idx < sharedStrings.size()) {
                cell.type = Cell::Text;
                cell.text = sharedStrings.at(idx);
            }
        } else if (type == QLatin1String("inlineStr")) {
            if (hasInline || hasValue) {
                cell.type = Cell::Text;
                cell.text = hasInline ? inlineText : unescapedText(valueText);
            }
        } else if (type == QLatin1String("str")) {
            if (hasValue) {
                cell.type = Cell::Text;
                cell.text = unescapedText(valueText);
            }
        } else if (type == QLatin1String("b")) {
            if (hasValue) {
                cell.type = Cell::Bool;
                cell.number = (valueText.trimmed() == QLatin1String("1")) ? 1.0 : 0.0;
            }
        } else if (type == QLatin1String("e")) {
            cell.type = Cell::Error;
            cell.text = valueText;
        } else if (type == QLatin1String("d")) {
            QDateTime dt = QDateTime::fromString(valueText.trimmed(), Qt::ISODate);
            if (dt.isValid()) {
                cell.type = Cell::Number;
                cell.number = dateTimeToSerial(dt, date1904);
                cell.isDate = true;
                cell.hasDatePart = true;
                cell.hasTimePart = dt.time().msecsSinceStartOfDay() != 0;
            } else if (!valueText.isEmpty()) {
                cell.type = Cell::Text;
                cell.text = valueText;
            }
        } else if (hasValue && !valueText.trimmed().isEmpty()) {
            bool ok = false;
            const double v = QLocale::c().toDouble(valueText.trimmed(), &ok);
            if (ok && std::isfinite(v)) {
                cell.type = Cell::Number;
                cell.number = v;
                if (styleOk && styleIdx >= 0 && styleIdx < styles.size()
                    && styles.at(styleIdx).isDate) {
                    cell.isDate = true;
                    cell.hasDatePart = styles.at(styleIdx).datePart;
                    cell.hasTimePart = styles.at(styleIdx).timePart;
                }
            } else if (ok) {
                cell.type = Cell::Error;
                cell.text = valueText;
            } else {
                cell.type = Cell::Text;
                cell.text = valueText;
            }
        }
        // Blank styled cells (e.g. XFD1048576 with only a style, or an empty/whitespace <v/>/<is/>)
        // carry no data: never let them grow rows/columns (E1-9).
        const bool isCellBlank = (cell.type == Cell::Empty
                                  || ((cell.type == Cell::Text || cell.type == Cell::Error)
                                      && cell.text.trimmed().isEmpty()));
        if (hasFormula && isCellBlank)
            ++sheet.uncachedFormulas;
        if (isCellBlank)
            continue;

        if (sparseCells.size() >= kMaxTotalCells) {
            if (outErr) {
                *outErr = trX("Worksheet \"%1\" exceeds the maximum import size "
                              "(20,000,000 cells).")
                                  .arg(sheet.name);
            }
            return false;
        }
        sparseCells.append({ row, col, seqCounter++, cell });
    }
    if (r.hasError()) {
        if (outErr)
            *outErr = QStringLiteral("XML error in sheet '%1' (line %2): %3")
                              .arg(sheet.name)
                              .arg(r.lineNumber())
                              .arg(r.errorString());
        return false;
    }

    if (sparseCells.isEmpty()) {
        sheet.mergedCells.clear();
        return true;
    }

    std::sort(sparseCells.begin(), sparseCells.end(), [](const SparseCell &a, const SparseCell &b) {
        if (a.row != b.row)
            return a.row < b.row;
        if (a.col != b.col)
            return a.col < b.col;
        return a.seq < b.seq;
    });
    // Deduplicate same coordinates, keeping the latest cell in XML order.
    {
        int outIdx = 0;
        for (int i = 0; i < sparseCells.size(); ++i) {
            if (outIdx > 0 && sparseCells[outIdx - 1].row == sparseCells[i].row
                && sparseCells[outIdx - 1].col == sparseCells[i].col) {
                sparseCells[outIdx - 1] = sparseCells[i];
            } else {
                sparseCells[outIdx++] = sparseCells[i];
            }
        }
        sparseCells.resize(outIdx);
    }

    // Guard against stray isolated outlier cells at huge row/column coordinates (e.g. XFD1048576)
    // before dense row/column allocation so a single stray marker cannot trigger OOM or bloat.
    for (int i = 1; i < sparseCells.size(); ++i) {
        const int rowGap = sparseCells[i].row - sparseCells[i - 1].row;
        const int tailCount = sparseCells.size() - i;
        if ((rowGap > 4096 && tailCount <= 8 && i >= tailCount * 4)
            || (rowGap > 65536 && tailCount <= 32 && i >= tailCount * 2)) {
            sheet.trimmedStrayCells += tailCount;
            sparseCells.resize(i);
            break;
        }
    }
    {
        QVector<int> colsSorted;
        colsSorted.reserve(sparseCells.size());
        for (const SparseCell &sc : sparseCells)
            colsSorted.append(sc.col);
        std::sort(colsSorted.begin(), colsSorted.end());
        int maxAllowedCol = std::numeric_limits<int>::max();
        for (int i = 1; i < colsSorted.size(); ++i) {
            const int colGap = colsSorted[i] - colsSorted[i - 1];
            const int rightTail = colsSorted.size() - i;
            if ((colGap > 256 && rightTail <= 4 && i >= rightTail * 4)
                || (colsSorted[i] >= 1024 && colsSorted[i - 1] < 256 && rightTail <= 4)) {
                maxAllowedCol = colsSorted[i - 1];
                break;
            }
        }
        if (maxAllowedCol < std::numeric_limits<int>::max()) {
            int outIdx = 0;
            for (int i = 0; i < sparseCells.size(); ++i) {
                if (sparseCells[i].col > maxAllowedCol)
                    ++sheet.trimmedStrayCells;
                else
                    sparseCells[outIdx++] = sparseCells[i];
            }
            sparseCells.resize(outIdx);
        }
    }

    if (sparseCells.isEmpty()) {
        sheet.mergedCells.clear();
        return true;
    }

    int maxRow = 0;
    int maxCol = 0;
    qint64 denseBudget = 0;
    {
        int i = 0;
        while (i < sparseCells.size()) {
            const int curR = sparseCells[i].row;
            int rowMaxCol = 0;
            while (i < sparseCells.size() && sparseCells[i].row == curR) {
                rowMaxCol = std::max(rowMaxCol, sparseCells[i].col);
                ++i;
            }
            maxRow = std::max(maxRow, curR);
            maxCol = std::max(maxCol, rowMaxCol);
            denseBudget += qint64(rowMaxCol + 1);
        }
        denseBudget += qint64(maxRow + 1);
    }
    if (denseBudget > kMaxTotalCells || maxRow >= kMaxRows || maxCol >= kMaxCols) {
        if (outErr) {
            *outErr = trX("Worksheet \"%1\" exceeds the maximum import size "
                          "(20,000,000 cells).")
                              .arg(sheet.name);
        }
        return false;
    }

    sheet.rows.resize(maxRow + 1);
    {
        int i = 0;
        while (i < sparseCells.size()) {
            const int curR = sparseCells[i].row;
            int j = i;
            int rowMaxCol = 0;
            while (j < sparseCells.size() && sparseCells[j].row == curR) {
                rowMaxCol = std::max(rowMaxCol, sparseCells[j].col);
                ++j;
            }
            QVector<Cell> &rowCells = sheet.rows[curR];
            rowCells.resize(rowMaxCol + 1);
            for (int k = i; k < j; ++k)
                rowCells[sparseCells[k].col] = sparseCells[k].cell;
            i = j;
        }
    }
    sheet.columnCount = maxCol + 1;

    // Drop out-of-range or sheet-wide giant merge formatting spans so header lookup stays O(1)-safe.
    for (int i = sheet.mergedCells.size() - 1; i >= 0; --i) {
        const MergeRange &mr = sheet.mergedCells[i];
        const qint64 area = qint64(mr.bottom - mr.top + 1) * qint64(mr.right - mr.left + 1);
        if (mr.top > maxRow || mr.left > maxCol || area > 10000)
            sheet.mergedCells.removeAt(i);
    }
    return true;
}

bool looksLikeEncryptedOoxml(const QByteArray &data)
{
    // An encrypted (password-to-open) xlsx is an OLE compound file holding the streams
    // "EncryptionInfo" and "EncryptedPackage" (names stored as UTF-16LE).
    static const QByteArray kName = []() {
        QByteArray n;
        for (char ch : QByteArray("EncryptedPackage")) {
            n.append(ch);
            n.append('\0');
        }
        return n;
    }();
    return data.contains(kName);
}

QString damagedMessage(const QString &detail)
{
    return trX("The file is damaged or is not an Excel workbook (.xlsx).\n"
               "Open it in Excel and save it again as an Excel Workbook (.xlsx), or save the "
               "data as CSV and import that file.\n\nDetails: %1")
            .arg(detail);
}

// ---------------------------------------------------------------------------
// Sheet -> columns
// ---------------------------------------------------------------------------
QString excelColumnLetters(int col)
{
    QString s;
    int c = col + 1;
    while (c > 0) {
        const int rem = (c - 1) % 26;
        s.prepend(QChar('A' + rem));
        c = (c - 1) / 26;
    }
    return s;
}

const Cell &cellAt(const Sheet &sheet, int row, int col)
{
    static const Cell kEmpty;
    if (row < 0 || row >= sheet.rows.size())
        return kEmpty;
    const QVector<Cell> &cells = sheet.rows.at(row);
    return (col >= 0 && col < cells.size()) ? cells.at(col) : kEmpty;
}

bool isBlank(const Cell &c)
{
    return c.type == Cell::Empty || (c.type == Cell::Text && c.text.trimmed().isEmpty());
}

bool numericValue(const Cell &c, double &out)
{
    if (c.type == Cell::Number || c.type == Cell::Bool) {
        if (!std::isfinite(c.number))
            return false;
        out = c.number;
        return true;
    }
    if (c.type == Cell::Text) {
        bool ok = false;
        out = QLocale::c().toDouble(c.text.trimmed(), &ok);
        return ok && std::isfinite(out);
    }
    return false;
}

bool isNumericCell(const Cell &c)
{
    double v = 0.0;
    return numericValue(c, v);
}

bool isTextualCell(const Cell &c)
{
    return c.type == Cell::Text && !isBlank(c) && !isNumericCell(c);
}

QString cellDisplayText(const Cell &c, bool date1904)
{
    switch (c.type) {
    case Cell::Number:
        if (c.isDate) {
            const QDateTime dt = serialToDateTime(c.number, date1904);
            if (dt.isValid()) {
                if (c.hasDatePart && !c.hasTimePart)
                    return dt.date().toString(Qt::ISODate);
                const QString ms = dt.time().msec() != 0 ? QStringLiteral(".zzz") : QString();
                if (!c.hasDatePart)
                    return dt.time().toString(QStringLiteral("HH:mm:ss") + ms);
                return dt.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss") + ms);
            }
        }
        return std::isfinite(c.number) ? QString::number(c.number, 'g', 15) : QString();
    case Cell::Bool:
        return c.number != 0.0 ? QStringLiteral("TRUE") : QStringLiteral("FALSE");
    case Cell::Text:
    case Cell::Error:
        return c.text;
    case Cell::Empty:
        break;
    }
    return QString();
}

QString sanitizeWindowName(const QString &raw)
{
    QString out;
    out.reserve(raw.size());
    for (const QChar ch : raw) {
        if (ch.isLetterOrNumber() || ch == QLatin1Char('_') || ch == QLatin1Char('-'))
            out += ch;
        else
            out += QLatin1Char('_');
    }
    static const QRegularExpression kRuns(QStringLiteral("_+"));
    out.replace(kRuns, QStringLiteral("_"));
    while (out.startsWith(QLatin1Char('_')))
        out.remove(0, 1);
    while (out.endsWith(QLatin1Char('_')))
        out.chop(1);
    return out;
}

Table *findBlankInitialTable(ApplicationWindow *app)
{
    if (!app || app->projectname != QLatin1String("untitled"))
        return nullptr;
    if (QApplication::activeModalWidget()) // a script imports while a dialog may use the sheet
        return nullptr;
    const QList<MyWidget *> allWins = app->windowsList();
    if (allWins.size() != 1)
        return nullptr;
    Table *cand = qobject_cast<Table *>(allWins.first());
    if (!cand || !cand->d_future_table || !cand->windowLabel().isEmpty()
        || !app->dependingPlots(cand->name()).isEmpty() || cand->columnCount() > 2)
        return nullptr;
    for (int c = 0; c < cand->columnCount(); ++c) {
        Column *col = cand->column(c);
        if (!col || !col->longName().isEmpty() || !col->units().isEmpty()
            || !col->comment().isEmpty() || !col->formulaIntervals().isEmpty())
            return nullptr;
        for (int r = 0; r < col->rowCount(); ++r) {
            const bool empty = (col->columnMode() == SciDAVis::ColumnMode::Numeric)
                    ? col->isInvalid(r)
                    : col->textAt(r).isEmpty();
            if (!empty)
                return nullptr;
        }
    }
    return cand;
}

QString uniqueWindowName(ApplicationWindow *app, const QString &base)
{
    QSet<QString> used;
    for (MyWidget *w : app->windowsList()) {
        if (w)
            used.insert(w->name());
    }
    if (!used.contains(base))
        return base;
    for (int i = 2;; ++i) {
        const QString cand = base + QStringLiteral("_%1").arg(i);
        if (!used.contains(cand))
            return cand;
    }
}

} // namespace

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------
QDateTime serialToDateTime(double serial, bool date1904)
{
    if (!std::isfinite(serial) || std::fabs(serial) > kMaxAbsDateSerial)
        return QDateTime();
    QDate base;
    if (date1904)
        base = QDate(1904, 1, 1);
    else if (serial < 60.0)
        base = QDate(1899, 12, 31); // before Excel's fictitious 1900-02-29 (serial 60)
    else
        base = QDate(1899, 12, 30);
    const double scaledMs = serial * 86400000.0;
    if (!std::isfinite(scaledMs)
        || std::fabs(scaledMs) > double(std::numeric_limits<qint64>::max() / 4))
        return QDateTime();
    qint64 totalMs = static_cast<qint64>(std::llround(scaledMs));
    qint64 days = totalMs / 86400000LL;
    qint64 ms = totalMs % 86400000LL;
    if (ms < 0) {
        ms += 86400000LL;
        --days;
    }
    const QDate outDate = base.addDays(days);
    if (!outDate.isValid())
        return QDateTime();
    return QDateTime(outDate, QTime::fromMSecsSinceStartOfDay(static_cast<int>(ms)));
}

bool readWorkbookData(const QByteArray &data, Workbook &out, QString *outError,
                      const QString &onlySheet)
{
    out = Workbook();
    auto fail = [outError](const QString &msg) {
        if (outError)
            *outError = msg;
        return false;
    };

    if (data.isEmpty())
        return fail(damagedMessage(QStringLiteral("empty file")));
    if (data.startsWith(QByteArray::fromHex("D0CF11E0A1B11AE1"))) {
        if (looksLikeEncryptedOoxml(data)) {
            return fail(trX("This workbook is protected with a password (encrypted), so it "
                            "cannot be read.\nIn Excel, open it, remove the password (File > "
                            "Info > Protect Workbook > Encrypt with Password, clear the box), "
                            "save it and import it again."));
        }
        return fail(trX("This is an old Excel 97-2003 workbook (.xls), which cannot be read "
                        "directly.\nIn Excel, save it as an Excel Workbook (.xlsx) or as CSV and "
                        "import that file."));
    }

    torizip::ZipArchive zip;
    QString err;
    if (!zip.openData(data, &err))
        return fail(damagedMessage(err));

    // Workbook part from the package relationships (normally xl/workbook.xml)
    QString workbookPart = QStringLiteral("xl/workbook.xml");
    {
        QByteArray relsXml;
        if (readPart(zip, QStringLiteral("_rels/.rels"), relsXml, nullptr)) {
            const QHash<QString, Relationship> rels = parseRelationships(relsXml, QString());
            for (const Relationship &rel : rels) {
                if (typeEndsWith(rel.type, "/officeDocument") && !rel.target.isEmpty()) {
                    workbookPart = rel.target;
                    break;
                }
            }
        }
    }
    QByteArray workbookXml;
    bool missing = false;
    if (!readPart(zip, workbookPart, workbookXml, &err, &missing)) {
        if (missing && zip.findExactEntry(QStringLiteral("content.xml")) >= 0
            && zip.findExactEntry(QStringLiteral("mimetype")) >= 0) {
            return fail(trX("This is an OpenDocument spreadsheet (.ods), which cannot be read "
                            "directly.\nSave it as an Excel Workbook (.xlsx) or as CSV and import "
                            "that file."));
        }
        bool anyEncrypted = false;
        for (const torizip::ZipEntry &e : zip.entries())
            anyEncrypted = anyEncrypted || e.isEncrypted();
        if (anyEncrypted) {
            return fail(trX("This workbook is protected with a password (encrypted), so it "
                            "cannot be read.\nIn Excel, open it, remove the password (File > "
                            "Info > Protect Workbook > Encrypt with Password, clear the box), "
                            "save it and import it again."));
        }
        return fail(damagedMessage(err));
    }
    const QString workbookDir = dirOfPart(workbookPart);

    QHash<QString, Relationship> wbRels;
    {
        const QString relsPart = (workbookDir.isEmpty() ? QString() : workbookDir + QLatin1Char('/'))
                + QStringLiteral("_rels/") + workbookPart.section(QLatin1Char('/'), -1)
                + QStringLiteral(".rels");
        QByteArray relsXml;
        if (readPart(zip, relsPart, relsXml, nullptr))
            wbRels = parseRelationships(relsXml, workbookDir);
    }

    // Shared strings and styles
    QString sstPart, stylesPart;
    for (const Relationship &rel : wbRels) {
        if (typeEndsWith(rel.type, "/sharedStrings"))
            sstPart = rel.target;
        else if (typeEndsWith(rel.type, "/styles"))
            stylesPart = rel.target;
    }
    if (sstPart.isEmpty())
        sstPart = resolvePartPath(workbookDir, QStringLiteral("sharedStrings.xml"));
    if (stylesPart.isEmpty())
        stylesPart = resolvePartPath(workbookDir, QStringLiteral("styles.xml"));

    QStringList sharedStrings;
    {
        QByteArray xml;
        if (readPart(zip, sstPart, xml, &err, &missing)) {
            if (!parseSharedStrings(xml, sharedStrings, &err))
                return fail(damagedMessage(err));
        } else if (!missing)
            return fail(damagedMessage(err));
    }
    QVector<FormatKind> styles;
    {
        QByteArray xml;
        if (readPart(zip, stylesPart, xml, &err, &missing)) {
            if (!parseStyles(xml, styles, &err))
                return fail(damagedMessage(err));
        } else if (!missing)
            return fail(damagedMessage(err));
    }

    // Sheet list in tab order
    struct SheetRef
    {
        QString name, state, relId;
    };
    QVector<SheetRef> sheetRefs;
    {
        QXmlStreamReader r(workbookXml);
        while (!r.atEnd()) {
            if (r.readNext() != QXmlStreamReader::StartElement)
                continue;
            if (r.name() == QLatin1String("workbookPr")) {
                const QStringRef v = r.attributes().value(QLatin1String("date1904"));
                out.date1904 = (v == QLatin1String("1") || v == QLatin1String("true"));
            } else if (r.name() == QLatin1String("sheet")) {
                SheetRef ref;
                for (const QXmlStreamAttribute &attr : r.attributes()) {
                    if (attr.name() == QLatin1String("name") && attr.namespaceUri().isEmpty())
                        ref.name = attr.value().toString();
                    else if (attr.name() == QLatin1String("state"))
                        ref.state = attr.value().toString();
                    else if (attr.name() == QLatin1String("id") && !attr.namespaceUri().isEmpty())
                        ref.relId = attr.value().toString();
                }
                sheetRefs << ref;
            }
        }
        if (r.hasError())
            return fail(damagedMessage(QStringLiteral("workbook.xml: %1").arg(r.errorString())));
    }

    constexpr int kMaxWorkbookSheets = 256;
    if (sheetRefs.size() > kMaxWorkbookSheets) {
        return fail(trX("Workbook contains too many sheets (%1; maximum %2).")
                            .arg(sheetRefs.size())
                            .arg(kMaxWorkbookSheets));
    }

    bool foundRequested = onlySheet.isEmpty();
    QStringList allNames;
    QSet<QString> seenParts;
    qint64 totalWorkbookCells = 0;
    for (int si = 0; si < sheetRefs.size(); ++si) {
        const SheetRef &ref = sheetRefs.at(si);
        allNames << ref.name;
        auto relIt = wbRels.constFind(ref.relId);
        QString part;
        if (relIt != wbRels.constEnd()) {
            if (!typeEndsWith(relIt->type, "/worksheet")) {
                if (!onlySheet.isEmpty()
                    && ref.name.compare(onlySheet, Qt::CaseInsensitive) == 0) {
                    return fail(trX("Sheet \"%1\" is a chart or macro sheet and contains no "
                                    "worksheet table data.")
                                        .arg(ref.name));
                }
                ++out.skippedNonWorksheets; // chart sheet, dialog sheet, macro sheet
                continue;
            }
            part = relIt->target;
        } else {
            part = resolvePartPath(workbookDir,
                                   QStringLiteral("worksheets/sheet%1.xml").arg(si + 1));
        }
        if (!onlySheet.isEmpty() && ref.name.compare(onlySheet, Qt::CaseInsensitive) != 0)
            continue;
        foundRequested = true;

        const QString partKey = part.toLower();
        if (seenParts.contains(partKey)) {
            return fail(damagedMessage(
                    QStringLiteral("multiple sheets reference the same worksheet part '%1'")
                            .arg(part)));
        }
        seenParts.insert(partKey);

        QByteArray xml;
        if (!readPart(zip, part, xml, &err))
            return fail(damagedMessage(err));
        Sheet sheet;
        sheet.name = ref.name;
        sheet.state = ref.state;
        if (!parseWorksheet(xml, sharedStrings, styles, out.date1904, sheet, &err)) {
            if (err.contains(QStringLiteral("20,000,000")))
                return fail(err);
            return fail(damagedMessage(err));
        }
        qint64 sheetCells = sheet.rows.size();
        for (const QVector<Cell> &rowCells : sheet.rows)
            sheetCells += rowCells.size();
        if (totalWorkbookCells + sheetCells > kMaxTotalCells) {
            return fail(trX("Workbook exceeds the maximum import size (20,000,000 cells)."));
        }
        totalWorkbookCells += sheetCells;
        out.sheets << std::move(sheet);
    }
    if (!foundRequested) {
        return fail(trX("Sheet \"%1\" was not found in the workbook.\nSheets: %2")
                            .arg(onlySheet, allNames.join(QStringLiteral(", "))));
    }
    if (sheetRefs.isEmpty())
        return fail(damagedMessage(QStringLiteral("the workbook lists no sheets")));
    return true;
}

bool readWorkbook(const QString &path, Workbook &out, QString *outError, const QString &onlySheet)
{
    QFile f(path);
    if (!f.exists()) {
        if (outError)
            *outError = trX("File not found: %1").arg(path);
        return false;
    }
    if (f.size() > torizip::kMaxArchiveBytes) {
        if (outError)
            *outError = trX("The file is too large to import (over 512 MB): %1").arg(path);
        return false;
    }
    if (!f.open(QIODevice::ReadOnly)) {
        if (outError)
            *outError = trX("Cannot open %1: %2").arg(path, f.errorString());
        return false;
    }
    const QByteArray data = f.readAll();
    f.close();
    return readWorkbookData(data, out, outError, onlySheet);
}

QList<Column *> sheetToColumns(const Sheet &sheet, bool date1904, SheetLayout *outLayout,
                               int keepOriginShortNamesMode)
{
    SheetLayout layout;
    QList<Column *> cols;

    // Used range & non-empty columns (avoids 131 GB OOM when a stray cell sits at e.g. XFD1048576)
    int firstRow = -1, lastRow = -1, firstCol = std::numeric_limits<int>::max(), lastCol = -1;
    QSet<int> nonEmptyColSet;
    for (int r = 0; r < sheet.rows.size(); ++r) {
        const QVector<Cell> &cells = sheet.rows.at(r);
        for (int c = 0; c < cells.size(); ++c) {
            if (isBlank(cells.at(c)))
                continue;
            if (firstRow < 0)
                firstRow = r;
            lastRow = r;
            firstCol = std::min(firstCol, c);
            lastCol = std::max(lastCol, c);
            nonEmptyColSet.insert(c);
        }
    }
    if (firstRow < 0 || nonEmptyColSet.isEmpty()) {
        if (outLayout)
            *outLayout = layout;
        return cols;
    }

    const int spanCols = lastCol - firstCol + 1;
    const qint64 rawSpanCells = qint64(lastRow - firstRow + 1) * qint64(spanCols);
    QVector<int> targetCols;
    if (spanCols <= 64 && rawSpanCells <= kMaxTotalCells) {
        targetCols.reserve(spanCols);
        for (int c = firstCol; c <= lastCol; ++c)
            targetCols.append(c);
    } else {
        targetCols.reserve(nonEmptyColSet.size());
        for (int c : nonEmptyColSet)
            targetCols.append(c);
        std::sort(targetCols.begin(), targetCols.end());
    }

    auto isMissingOrErrorCell = [&](const Cell &c) {
        if (isBlank(c) || c.type == Cell::Error)
            return true;
        if (c.type == Cell::Text)
            return AsciiTableImportFilter::isMissingDataToken(cellDisplayText(c, date1904));
        return false;
    };
    const Cell kEmptyCell{};
    auto findMergeCovering = [&](int r, int c) -> const MergeRange * {
        for (const MergeRange &mr : sheet.mergedCells) {
            if (r >= mr.top && r <= mr.bottom && c >= mr.left && c <= mr.right)
                return &mr;
        }
        return nullptr;
    };
    auto effectiveCell = [&](int r, int c, bool allowVerticalMerge,
                             bool allowFullSpanHorizontal) -> const Cell & {
        const Cell &direct = cellAt(sheet, r, c);
        if (!isBlank(direct))
            return direct;
        const MergeRange *mr = findMergeCovering(r, c);
        if (!mr)
            return kEmptyCell;
        const int colSpan = mr->right - mr->left + 1;
        if (colSpan == 1 && !allowVerticalMerge)
            return kEmptyCell;
        if (!allowFullSpanHorizontal && targetCols.size() >= 2 && mr->left <= targetCols.first()
            && mr->right >= targetCols.last() && colSpan >= targetCols.size()) {
            bool anyOutside = false;
            for (int tc : targetCols) {
                if (tc < mr->left || tc > mr->right) {
                    if (!isBlank(cellAt(sheet, mr->top, tc))) {
                        anyOutside = true;
                        break;
                    }
                }
            }
            if (!anyOutside)
                return kEmptyCell;
        }
        return cellAt(sheet, mr->top, mr->left);
    };

    auto rowHasNumeric = [&](int r) {
        for (int c : targetCols)
            if (isNumericCell(cellAt(sheet, r, c)))
                return true;
        return false;
    };
    auto rowHasTextual = [&](int r) {
        for (int c : targetCols)
            if (isTextualCell(cellAt(sheet, r, c)))
                return true;
        return false;
    };
    auto rowHasNonMissingText = [&](int r) {
        for (int c : targetCols) {
            const Cell &cell = cellAt(sheet, r, c);
            if (!isMissingOrErrorCell(cell) && isTextualCell(cell))
                return true;
        }
        return false;
    };
    auto countRowNonBlank = [&](int r) {
        int cnt = 0;
        for (int c : targetCols)
            if (!isBlank(cellAt(sheet, r, c)))
                ++cnt;
        return cnt;
    };
    auto countRowNonBlankEff = [&](int r, bool allowVerticalMerge) {
        int cnt = 0;
        for (int c : targetCols)
            if (!isBlank(effectiveCell(r, c, allowVerticalMerge, false)))
                ++cnt;
        return cnt;
    };
    // Per target column, the last row holding a number and the last row holding a non-missing
    // non-number (-1 = none), found by one scan from the bottom. Rescanning [from, lastRow] for
    // every candidate row was O(N^2) for a text ID column next to a column whose last row is text.
    QVector<int> lastNumericRow, lastNonNumericRow;
    auto ensureTailScan = [&]() {
        if (!lastNumericRow.isEmpty())
            return;
        lastNumericRow.fill(-1, spanCols);
        lastNonNumericRow.fill(-1, spanCols);
        for (int c : targetCols) {
            int lastNum = -1, lastText = -1;
            for (int r = lastRow; r >= firstRow && (lastNum < 0 || lastText < 0); --r) {
                const Cell &cell = cellAt(sheet, r, c);
                if (isMissingOrErrorCell(cell))
                    continue;
                if (isNumericCell(cell)) {
                    if (lastNum < 0)
                        lastNum = r;
                } else if (lastText < 0) {
                    lastText = r;
                }
            }
            lastNumericRow[c - firstCol] = lastNum;
            lastNonNumericRow[c - firstCol] = lastText;
        }
    };
    // Every non-missing cell of rows [from, lastRow] in column c is a number, and there is one.
    auto columnNumericFrom = [&](int c, int from) {
        ensureTailScan();
        return lastNonNumericRow[c - firstCol] < from && lastNumericRow[c - firstCol] >= from;
    };

    auto columnMostlyNumericFrom = [&](int c, int from) {
        int nums = 0, texts = 0;
        for (int r = from; r <= lastRow; ++r) {
            const Cell &cell = cellAt(sheet, r, c);
            if (isMissingOrErrorCell(cell))
                continue;
            if (isNumericCell(cell))
                ++nums;
            else
                ++texts;
        }
        return nums > 0
                && (texts == 0
                    || (nums >= 5 && qint64(nums) * 10 >= qint64(nums + texts) * 9)
                    || nums >= texts);
    };

    auto allColsNumericFrom = [&](int from) {
        if (from > lastRow || targetCols.isEmpty())
            return false;
        // every target column is numeric from `from` on (same result as rescanning the rows)
        for (int c : targetCols) {
            if (!columnNumericFrom(c, from))
                return false;
        }
        return true;
    };

    int firstNumericRow = -1;
    for (int r = firstRow; r <= lastRow; ++r) {
        if (rowHasNumeric(r)) {
            firstNumericRow = r;
            break;
        }
    }

    // Names of which some are numbers, above a column of texts ("Alloy | 2020 | 2021"): the numbers
    // rise or fall, and the text is no label like those below it. "Steel | 1 | 2" above
    // "Copper | 3 | 5" may be a record, "Alloy | 2020 | 2021" above it may not: there the numbers
    // have to be far from the values of their columns.
    auto isNamesRowWithNumbers = [&](int row) {
        if (row < 0 || row >= lastRow || countRowNonBlank(row) != targetCols.size())
            return false;
        const int minNames = std::min<int>(2, targetCols.size());
        for (int r = firstRow; r < row; ++r) {
            if (countRowNonBlankEff(r, true) >= minNames)
                return false; // the names are above
        }
        auto letters = [](const QString &s) {
            QString out;
            for (const QChar ch : s) {
                const QChar kind = ch.isLetter() ? (ch.isUpper() ? 'A' : 'a')
                        : ch.isDigit()           ? QChar('0')
                                                 : ch;
                if (!out.endsWith(kind))
                    out += kind;
            }
            return out;
        };
        QVector<double> numbers;
        bool anyText = false, likeText = false, far = true, alike = true;
        for (int c : targetCols) {
            const Cell &cell = cellAt(sheet, row, c);
            const bool numbersBelow = columnMostlyNumericFrom(c, row + 1);
            double v = 0.0;
            if (numericValue(cell, v)) {
                if (!numbersBelow
                    || (v != std::floor(v) && QString::number(v, 'g', 2).toDouble() != v))
                    return false;
                numbers << v;
                bool nearOne = false;
                for (int r = row + 1; r <= lastRow && (far || !nearOne); ++r) {
                    double below = 0.0;
                    if (!numericValue(cellAt(sheet, r, c), below))
                        continue;
                    far = far && std::fabs(v) > 10.0 * std::fabs(below);
                    nearOne = nearOne || (v * below > 0.0 && std::fabs(v) <= 2.0 * std::fabs(below)
                                          && std::fabs(below) <= 2.0 * std::fabs(v));
                }
                alike = alike && nearOne;
                continue;
            }
            if (isMissingOrErrorCell(cell))
                return false;
            anyText = true;
            const QString name = cellDisplayText(cell, date1904).trimmed();
            QStringList labels;
            for (int r = row + 1; r <= lastRow
                 && r <= row + AsciiTableImportFilter::kLabelRows; ++r) {
                const Cell &label = cellAt(sheet, r, c);
                if (!isBlank(label) && !isNumericCell(label))
                    labels << cellDisplayText(label, date1904).trimmed();
            }
            if ((!numbersBelow && labels.isEmpty())
                || AsciiTableImportFilter::readsLikeLabel(name, labels))
                return false;
            for (const QString &label : labels)
                likeText = likeText || letters(label) == letters(name);
        }
        if (!anyText || numbers.isEmpty() || (!far && (likeText || numbers.size() < 2)))
            return false;
        // Years, or three evenly spaced numbers or more that are unlike the values below:
        // "Control | 1.2 | 3.4", "As-quenched | 120 | 130 | 145" and "ID1 | 10 | 20 | 30" above
        // "B-7 | 11 | 21 | 31" are records of a sheet without names.
        const bool years = std::all_of(numbers.cbegin(), numbers.cend(), [](double v) {
            return v >= 1900.0 && v <= 2100.0 && v == std::floor(v);
        });
        bool even = numbers.size() >= 3 && !alike;
        for (int i = 2; i < numbers.size() && even; ++i) {
            const double step = numbers.at(1) - numbers.at(0);
            even = std::fabs(numbers.at(i) - numbers.at(i - 1) - step) <= 1e-9 * std::fabs(step);
        }
        if (!years && !even)
            return false;
        bool rising = true, falling = numbers.size() >= 3;
        for (int i = 1; i < numbers.size(); ++i) {
            rising = rising && numbers.at(i) > numbers.at(i - 1);
            falling = falling && numbers.at(i) < numbers.at(i - 1);
        }
        return rising || falling;
    };
    int namesWithNumbers = -1;
    if (isNamesRowWithNumbers(firstNumericRow)) {
        namesWithNumbers = firstNumericRow++;
        while (firstNumericRow < lastRow && !rowHasNumeric(firstNumericRow))
            ++firstNumericRow;
    }

    // Detect data start row even when row 1+ contains title / comment preamble or mixed headers.
    int detectedDataStart = -1;
    QVector<int> numberRowsAbove; // rows of numbers between firstNumericRow and the data
    if (firstNumericRow >= 0) {
        for (int r = firstNumericRow; r <= lastRow; ++r) {
            if (!rowHasNumeric(r))
                continue;
            bool hasCleanNumericCol = false;
            for (int c : targetCols) {
                if (columnNumericFrom(c, r)) {
                    hasCleanNumericCol = true;
                    break;
                }
            }
            if (hasCleanNumericCol) {
                // P1-D4(c): if row r still has non-missing text (e.g. "Time (s) | 300 | 400" or
                // "Exp | 2026") while a row shortly below starts an all-numeric data block,
                // keep advancing so the mixed header / preamble row is not swallowed as data.
                if (rowHasNonMissingText(r)) {
                    bool pureTextHeaderAbove = false;
                    for (int rr = firstRow; rr < r; ++rr) {
                        if (rowHasTextual(rr) && !rowHasNumeric(rr)
                            && countRowNonBlankEff(rr, true)
                                    >= std::min<int>(2, targetCols.size())) {
                            pureTextHeaderAbove = true;
                            break;
                        }
                    }
                    if (!pureTextHeaderAbove) {
                        bool pureNumericBelow = false;
                        const int lookLimit = std::min(lastRow, r + 8);
                        for (int rNext = r + 1; rNext <= lookLimit; ++rNext) {
                            if (allColsNumericFrom(rNext)) {
                                pureNumericBelow = true;
                                break;
                            }
                        }
                        if (pureNumericBelow)
                            continue;
                    }
                }
                detectedDataStart = r;
                break;
            }
        }
        if (detectedDataStart < 0) {
            detectedDataStart = firstNumericRow;
        } else if (detectedDataStart > firstNumericRow) {
            QSet<int> numericDataCols;
            for (int c : targetCols) {
                if (columnMostlyNumericFrom(c, detectedDataStart))
                    numericDataCols.insert(c);
            }
            int lastTextRow = detectedDataStart - 1;
            while (lastTextRow >= firstNumericRow && !rowHasNonMissingText(lastTextRow))
                --lastTextRow;
            for (int r = firstNumericRow; r < detectedDataStart; ++r) {
                int numInNumCols = 0;
                int textInNumCols = 0;
                for (int c : targetCols) {
                    if (!numericDataCols.contains(c))
                        continue;
                    const Cell &cell = cellAt(sheet, r, c);
                    if (isMissingOrErrorCell(cell))
                        continue;
                    if (isNumericCell(cell))
                        ++numInNumCols;
                    else
                        ++textInNumCols;
                }
                if (numInNumCols > 0 && textInNumCols == 0) {
                    // P1-D3(a): only rewind to r when no text header row sits in [r, detectedDataStart-1]
                    if (r > lastTextRow) {
                        detectedDataStart = r;
                        break;
                    }
                    numberRowsAbove << r;
                }
            }
            // Rows of numbers above a row of texts: the data start there when that row is a note
            // or repeats the names, not when it holds the names of a longer table below.
            if (!numberRowsAbove.isEmpty()) {
                const int first = numberRowsAbove.first();
                const int minNames = std::min<int>(2, targetCols.size());
                auto textsOf = [&](int r) {
                    QStringList texts;
                    for (int c : targetCols)
                        texts << cellDisplayText(cellAt(sheet, r, c), date1904).trimmed();
                    return texts;
                };
                auto isNamesRow = [&](int r) {
                    return r == namesWithNumbers
                            || (!rowHasNumeric(r) && countRowNonBlank(r) >= minNames);
                };
                QVector<QStringList> namesAbove;
                for (int r = firstRow; r < first; ++r) {
                    if (isNamesRow(r))
                        namesAbove << textsOf(r);
                }
                int pureRows = 0;
                for (int r : numberRowsAbove)
                    pureRows += rowHasNonMissingText(r) ? 0 : 1;
                bool newNames = false, repeated = false;
                for (int r = first; r < detectedDataStart; ++r) {
                    if (targetCols.size() >= 2 && isNamesRow(r)) {
                        newNames = true;
                        repeated = repeated || namesAbove.contains(textsOf(r));
                    }
                }
                int rowsBelow = 0;
                for (int r = detectedDataStart; r <= lastRow; ++r)
                    rowsBelow += rowHasNumeric(r) ? 1 : 0;
                const bool isData = !namesAbove.isEmpty() || pureRows == numberRowsAbove.size();
                if (repeated
                    || (newNames ? isData && numberRowsAbove.size() >= rowsBelow
                                 : !namesAbove.isEmpty() || pureRows >= 2)) {
                    detectedDataStart = first;
                    numberRowsAbove.clear();
                }
            }
        }
    }

    // Rows between the names and the first number that are records without a value ("N/A" words,
    // #N/A, or a label only) are data rows by the rule all imports share
    // (AsciiTableImportFilter::classifyRowBelowNames).
    if (detectedDataStart > firstRow) {
        using Filter = AsciiTableImportFilter;
        QVector<Filter::ColumnContent> below;
        for (int c : targetCols)
            below << (columnMostlyNumericFrom(c, detectedDataStart)
                              ? Filter::ColumnContent::Numbers
                              : Filter::ColumnContent::Texts);
        QVector<QStringList> labels;
        for (int c : targetCols) {
            QStringList texts;
            for (int r = detectedDataStart;
                 r <= lastRow && r < detectedDataStart + Filter::kLabelRows; ++r) {
                const Cell &cell = cellAt(sheet, r, c);
                if (!isBlank(cell) && !isNumericCell(cell))
                    texts << cellDisplayText(cell, date1904);
            }
            labels << texts;
        }
        auto classifyRow = [&](int r) {
            QStringList cells;
            QVector<bool> isNumber;
            for (int c : targetCols) {
                const Cell &cell = cellAt(sheet, r, c);
                cells << (isBlank(cell) ? QString() : cellDisplayText(cell, date1904));
                isNumber << isNumericCell(cell);
            }
            return Filter::classifyRowBelowNames(cells, isNumber, below, labels);
        };
        int top = detectedDataStart;
        int r = detectedDataStart - 1;
        for (; r >= firstRow && r != namesWithNumbers; --r) {
            const Filter::RowBelowNames row = classifyRow(r);
            if (row.kind == Filter::RowBelowNames::Data || row.record) // "A1 | broken" above "A2 | 300"
                top = r;
            else if (row.kind != Filter::RowBelowNames::Blank)
                break;
        }
        if (r >= firstRow && rowHasNonMissingText(r))
            detectedDataStart = top;
    }

    bool hasHeader = false;
    bool hasUnits = false;
    bool hasComments = false;
    int headerRowIdx = firstRow;
    int unitsRowIdx = -1;
    int commentsRowIdx = -1;
    int dataStart = firstRow;

    if (detectedDataStart > firstRow) {
        dataStart = detectedDataStart;
        const bool allDataColsNumeric = allColsNumericFrom(dataStart);
        auto isMixedHeaderRow = [&](int r) {
            return r == namesWithNumbers
                    || (allDataColsNumeric && targetCols.size() >= 2 && rowHasNonMissingText(r)
                        && countRowNonBlankEff(r, true) == targetCols.size());
        };
        auto hasFallbackUnitSyntax = [](const QString &raw) {
            const QString s = raw.trimmed();
            static const QRegularExpression date(QStringLiteral("^\\d+[-/]\\d+[-/]\\d+"));
            if (s.isEmpty() || s.size() > 16 || date.match(s).hasMatch())
                return false;
            if ((s.startsWith(QLatin1Char('(')) && s.endsWith(QLatin1Char(')')))
                || (s.startsWith(QLatin1Char('[')) && s.endsWith(QLatin1Char(']')))) {
                return true;
            }
            for (const QChar ch : s) {
                const ushort u = ch.unicode();
                if (u == '/' || u == '^' || u == '%' || u == '*' || u == '-'
                    || u == 0x2030 /*‰*/ || u == 0x00B0 /*°*/ || u == 0x2103 /*℃*/
                    || u == 0x2109 /*℉*/ || u == 0x03A9 /*Ω*/ || u == 0x03BC /*μ*/
                    || u == 0x00B5 /*µ*/ || u == 0x00C5 /*Å*/ || u == 0x00B7 /*·*/
                    || u == 0x22C5 /*⋅*/ || u == 0x00B2 /*²*/ || u == 0x00B3 /*³*/
                    || u == 0x207B /*⁻*/ || u == 0x2014 /*—*/ || u == 0x2013 /*–*/) {
                    return true;
                }
            }
            return false;
        };
        struct UnitScanResult
        {
            int numericCols = 0;
            int recognized = 0;
            int nonEmptyUnits = 0;
            bool isUnits = false;
            bool strictRecognized = false;
        };
        auto scanUnitRowCols = [&](int rUnit, int rName, bool allowMissingMarkers) -> UnitScanResult {
            UnitScanResult res;
            bool allRecognized = true, shortCells = true, hasInlineHeaderUnit = false;
            bool allFallbackUnitLike = true;
            for (int c : targetCols) {
                const bool okCol = allowMissingMarkers ? columnMostlyNumericFrom(c, dataStart)
                                                       : columnNumericFrom(c, dataStart);
                if (!okCol)
                    continue;
                ++res.numericCols;
                const Cell &uc = effectiveCell(rUnit, c, false /*allowVerticalMerge*/,
                                               true /*allowFullSpanHorizontal*/);
                if (isBlank(uc))
                    continue;
                if (isNumericCell(uc))
                    return UnitScanResult{};
                ++res.nonEmptyUnits;
                const QString rawTxt = cellDisplayText(uc, date1904).trimmed();
                QString sn, ln, un;
                AsciiTableImportFilter::splitHeaderNameAndUnits(rawTxt, sn, ln, un);
                if (!ln.isEmpty() && !un.isEmpty() && ln != rawTxt)
                    hasInlineHeaderUnit = true;
                QString cleaned;
                if (AsciiTableImportFilter::looksLikeUnitCell(rawTxt, &cleaned)) {
                    ++res.recognized;
                } else {
                    allRecognized = false;
                    if (!hasFallbackUnitSyntax(rawTxt))
                        allFallbackUnitLike = false;
                }
                if (cleaned.size() > 32)
                    shortCells = false;
            }
            const int nonBlankPrev = countRowNonBlankEff(rName, true);
            const int nonBlankLast = countRowNonBlankEff(rUnit, false);
            const bool fallbackUnitsOk = res.nonEmptyUnits >= 1 && shortCells
                    && allFallbackUnitLike && nonBlankPrev >= nonBlankLast
                    && !(nonBlankPrev == 1 && targetCols.size() >= 2);
            // (a title in one cell is not the names row of the units below it)
            res.strictRecognized = !hasInlineHeaderUnit && res.numericCols >= 1 && allRecognized
                    && res.recognized >= 1 && !(nonBlankPrev == 1 && nonBlankLast >= 2);
            res.isUnits = !hasInlineHeaderUnit && res.numericCols >= 1
                    && (res.strictRecognized || fallbackUnitsOk);
            return res;
        };

        QVector<int> candRows;
        for (int r = firstRow; r < dataStart; ++r) {
            if (countRowNonBlankEff(r, true) > 0)
                candRows.append(r);
        }
        if (candRows.size() == 1) {
            const int rHdr = candRows.first();
            if ((rowHasTextual(rHdr) && !rowHasNumeric(rHdr)) || isMixedHeaderRow(rHdr)) {
                hasHeader = true;
                headerRowIdx = rHdr;
            }
        } else if (candRows.size() >= 2) {
            bool matched3RowOrigin = false;
            if (candRows.size() >= 3) {
                const int rName = candRows.at(candRows.size() - 3);
                const int rUnit = candRows.at(candRows.size() - 2);
                const int rComment = candRows.at(candRows.size() - 1);
                const bool nameOk = ((rowHasTextual(rName) && !rowHasNumeric(rName))
                                     || isMixedHeaderRow(rName))
                        && countRowNonBlankEff(rName, true) >= (targetCols.size() >= 2 ? 2 : 1);
                const bool unitTextOnly = rowHasTextual(rUnit) && !rowHasNumeric(rUnit);
                const bool commentTextOnly = rowHasTextual(rComment) && !rowHasNumeric(rComment);
                if (nameOk && unitTextOnly && commentTextOnly) {
                    UnitScanResult uRes = scanUnitRowCols(rUnit, rName, false);
                    if (uRes.numericCols == 0)
                        uRes = scanUnitRowCols(rUnit, rName, true);
                    UnitScanResult cRes = scanUnitRowCols(rComment, rUnit, false);
                    if (cRes.numericCols == 0)
                        cRes = scanUnitRowCols(rComment, rUnit, true);
                    if (uRes.isUnits
                        && (uRes.recognized > cRes.recognized || !cRes.strictRecognized)) {
                        hasHeader = true;
                        headerRowIdx = rName;
                        hasUnits = true;
                        unitsRowIdx = rUnit;
                        hasComments = true;
                        commentsRowIdx = rComment;
                        matched3RowOrigin = true;
                    }
                }
            }
            if (!matched3RowOrigin) {
                const int rLast = candRows.at(candRows.size() - 1);
                const int rPrev = candRows.at(candRows.size() - 2);
                const bool lastTextOnly = rowHasTextual(rLast) && !rowHasNumeric(rLast);
                const bool prevTextOnly = rowHasTextual(rPrev) && !rowHasNumeric(rPrev);
                const bool lastHeaderCand = lastTextOnly || isMixedHeaderRow(rLast);
                const bool prevHeaderCand = prevTextOnly || isMixedHeaderRow(rPrev);
                bool lastIsUnits = false;
                if (lastTextOnly && prevHeaderCand) {
                    UnitScanResult unitScan = scanUnitRowCols(rLast, rPrev, false);
                    if (unitScan.numericCols == 0)
                        unitScan = scanUnitRowCols(rLast, rPrev, true);
                    lastIsUnits = unitScan.isUnits;
                }
                if (lastIsUnits) {
                    hasHeader = true;
                    headerRowIdx = rPrev;
                    hasUnits = true;
                    unitsRowIdx = rLast;
                } else if (prevTextOnly && lastTextOnly && rLast - rPrev == 2
                           && countRowNonBlankEff(rPrev, true) >= (targetCols.size() >= 2 ? 2 : 1)) {
                    // Origin 3-row export where the middle Units row is completely blank:
                    // keep row 0 as Long Name and row 2 as Comments.
                    hasHeader = true;
                    headerRowIdx = rPrev;
                    hasComments = true;
                    commentsRowIdx = rLast;
                } else if (lastHeaderCand) {
                    hasHeader = true;
                    headerRowIdx = rLast;
                } else if (prevHeaderCand) {
                    hasHeader = true;
                    headerRowIdx = rPrev;
                }
            }
        }
    }

    const int nRows = std::max(0, lastRow - dataStart + 1);
    layout.headerRow = hasHeader;
    layout.unitsRow = hasUnits;
    layout.commentsRow = hasComments;
    layout.trimmedStrayCells = sheet.trimmedStrayCells;
    layout.dataRows = nRows;
    for (int r : numberRowsAbove)
        layout.skippedRows += (r < dataStart && r != headerRowIdx) ? 1 : 0;
    layout.numbersAsNames = hasHeader && namesWithNumbers == headerRowIdx;

    if (qint64(nRows) * qint64(targetCols.size()) > kMaxTotalCells) {
        layout.dataRows = -1;
        if (outLayout)
            *outLayout = layout;
        return cols;
    }

    const bool keepOriginShortNames = keepOriginShortNamesMode >= 0
            ? keepOriginShortNamesMode != 0
            : AsciiTableImportFilter::defaultKeepOriginShortNames();
    QSet<QString> usedNames;
    QVector<bool> colIsNumeric;
    int outColIdx = 0;
    for (int c : targetCols) {
        int nums = 0, dates = 0, texts = 0, missingTexts = 0;
        bool datePart = false, timePart = false;
        for (int r = dataStart; r <= lastRow; ++r) {
            const Cell &cell = cellAt(sheet, r, c);
            if (isBlank(cell) || cell.type == Cell::Error)
                continue;
            if (isMissingOrErrorCell(cell)) {
                ++missingTexts;
                continue;
            }
            if (isNumericCell(cell)) {
                ++nums;
                if (cell.type == Cell::Number && cell.isDate) {
                    ++dates;
                    datePart = datePart || cell.hasDatePart;
                    timePart = timePart || cell.hasTimePart;
                }
            } else {
                ++texts;
            }
        }
        const bool keepNumericDespiteText = (nums >= 5)
                && (qint64(nums) * 10 >= qint64(nums + texts) * 9);
        const bool forceText =
                (nums == 0 && missingTexts > 0) || (texts > 0 && !keepNumericDespiteText);
        const SciDAVis::ColumnMode mode = forceText
                ? SciDAVis::ColumnMode::Text
                : ((nums > 0 && dates == nums) ? SciDAVis::ColumnMode::DateTime
                                               : SciDAVis::ColumnMode::Numeric);
        if (!forceText && texts > 0)
            layout.nonNumericCells += texts;

        // Names, units, comments, and grouped <mergeCells> headers
        QString shortName, longName, units, commentText;
        if (hasHeader) {
            const Cell &hc = effectiveCell(headerRowIdx, c, true /*allowVerticalMerge*/,
                                           false /*allowFullSpanHorizontal*/);
            const QString raw = isBlank(hc) ? QString() : cellDisplayText(hc, date1904).trimmed();
            if (!raw.isEmpty()) {
                AsciiTableImportFilter::splitHeaderNameAndUnits(raw, shortName, longName, units);
                if (longName.isEmpty())
                    longName = units.isEmpty() ? raw : shortName;
            }
            if (headerRowIdx > firstRow) {
                const int groupRow = headerRowIdx - 1;
                if (const MergeRange *mr = findMergeCovering(groupRow, c)) {
                    const int colSpan = mr->right - mr->left + 1;
                    if (mr->bottom < headerRowIdx && colSpan >= 2
                        && colSpan < targetCols.size()) {
                        const Cell &gc = cellAt(sheet, mr->top, mr->left);
                        if (isTextualCell(gc)) {
                            const QString groupTxt = cellDisplayText(gc, date1904).trimmed();
                            if (!groupTxt.isEmpty() && !longName.isEmpty()
                                && groupTxt != longName) {
                                longName = groupTxt + QStringLiteral(" - ") + longName;
                            }
                        }
                    }
                }
            }
        }
        if (hasUnits && unitsRowIdx >= 0) {
            const Cell &uc = effectiveCell(unitsRowIdx, c, false /*allowVerticalMerge*/,
                                           true /*allowFullSpanHorizontal*/);
            if (!isBlank(uc)) {
                QString cleaned;
                AsciiTableImportFilter::looksLikeUnitCell(cellDisplayText(uc, date1904), &cleaned);
                if (!cleaned.isEmpty())
                    units = cleaned;
            }
        }
        if (hasComments && commentsRowIdx >= 0) {
            const Cell &cmc = effectiveCell(commentsRowIdx, c, false /*allowVerticalMerge*/,
                                            true /*allowFullSpanHorizontal*/);
            if (!isBlank(cmc))
                commentText = cellDisplayText(cmc, date1904).trimmed();
        }
        if (keepOriginShortNames) {
            if (longName.isEmpty() && !shortName.trimmed().isEmpty())
                longName = shortName.trimmed();
            shortName = future::Table::originColumnLetter(outColIdx);
        } else if (shortName.trimmed().isEmpty()) {
            shortName = excelColumnLetters(c);
        }
        shortName.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral("_"));
        if (usedNames.contains(shortName)) {
            int k = 2;
            while (usedNames.contains(shortName + QStringLiteral("_%1").arg(k)))
                ++k;
            shortName += QStringLiteral("_%1").arg(k);
        }
        usedNames.insert(shortName);

        Column *col = nullptr;
        if (mode == SciDAVis::ColumnMode::Numeric) {
            std::unique_ptr<QVector<qreal>> values(
                    new QVector<qreal>(nRows, std::numeric_limits<double>::quiet_NaN()));
            // Runs of empty cells, ascending and separated by valid cells: the attribute is
            // built from them in one step (setValue() per run scanned all the runs so far, a
            // time growing with the square of the rows for alternating blank cells).
            QList<Interval<int>> invalidRuns;
            int runStart = -1;
            for (int i = 0; i < nRows; ++i) {
                double v = 0.0;
                const Cell &cell = cellAt(sheet, dataStart + i, c);
                const bool ok = !isMissingOrErrorCell(cell) && numericValue(cell, v);
                if (ok) {
                    (*values)[i] = v;
                    if (runStart >= 0) {
                        invalidRuns.append(Interval<int>(runStart, i - 1));
                        runStart = -1;
                    }
                } else if (runStart < 0) {
                    runStart = i;
                }
            }
            if (runStart >= 0 && nRows > 0)
                invalidRuns.append(Interval<int>(runStart, nRows - 1));
            col = new Column(shortName, std::move(values), IntervalAttribute<bool>(invalidRuns));
            if (auto *d2s = qobject_cast<Double2StringFilter *>(col->outputFilter())) {
                d2s->setNumericFormat('g');
                d2s->setNumDigits(6);
            }
            ++layout.numericColumns;
        } else if (mode == SciDAVis::ColumnMode::DateTime) {
            std::unique_ptr<QList<QDateTime>> values(new QList<QDateTime>());
            values->reserve(nRows);
            bool anyMs = false;
            // empty rows as ascending runs, made into the attribute in one step (see above)
            QList<Interval<int>> invalidRuns;
            auto markInvalid = [&invalidRuns](int row) {
                if (!invalidRuns.isEmpty() && invalidRuns.last().end() == row - 1)
                    invalidRuns.last().setEnd(row);
                else
                    invalidRuns.append(Interval<int>(row, row));
            };
            for (int i = 0; i < nRows; ++i) {
                const Cell &cell = cellAt(sheet, dataStart + i, c);
                if (cell.type == Cell::Number && cell.isDate) {
                    const QDateTime dt = serialToDateTime(cell.number, date1904);
                    values->append(dt);
                    if (!dt.isValid())
                        markInvalid(i);
                    else if (dt.time().msec() != 0)
                        anyMs = true;
                } else {
                    values->append(QDateTime());
                    markInvalid(i);
                }
            }
            col = new Column(shortName, std::move(values), IntervalAttribute<bool>(invalidRuns));
            QString fmt;
            if (datePart && timePart)
                fmt = QStringLiteral("yyyy-MM-dd hh:mm:ss");
            else if (timePart)
                fmt = QStringLiteral("hh:mm:ss");
            else
                fmt = QStringLiteral("yyyy-MM-dd");
            // the exports and table.get_column write the text shown: keep distinct times distinct
            if (timePart && anyMs)
                fmt += QStringLiteral(".zzz");
            if (auto *dt2s = qobject_cast<DateTime2StringFilter *>(col->outputFilter()))
                dt2s->setFormat(fmt);
            ++layout.dateColumns;
        } else {
            std::unique_ptr<QStringList> values(new QStringList());
            values->reserve(nRows);
            for (int i = 0; i < nRows; ++i) {
                const Cell &cell = cellAt(sheet, dataStart + i, c);
                values->append(isBlank(cell) ? QString() : cellDisplayText(cell, date1904));
            }
            col = new Column(shortName, std::move(values), IntervalAttribute<bool>());
            ++layout.textColumns;
        }
        if (!longName.isEmpty())
            col->setLongName(longName);
        if (!units.isEmpty())
            col->setUnits(units);
        if (!commentText.isEmpty())
            col->setComment(commentText);
        colIsNumeric << (mode != SciDAVis::ColumnMode::Text);
        cols << col;
        ++outColIdx;
    }

    // Plot designations as for CSV files: a text first column followed by numbers keeps no
    // designation and the next column becomes X, with conservative X1/Y1/X2/Y2 and yErr detection.
    Table::assignImportedPlotDesignations(cols, colIsNumeric);

    if (outLayout)
        *outLayout = layout;
    return cols;
}

QString tableBaseName(const QString &bookBaseName, const QString &sheetName)
{
    QString book = sanitizeWindowName(bookBaseName);
    QString sheet = sanitizeWindowName(sheetName);
    if (book.isEmpty())
        book = QStringLiteral("Book");
    if (sheet.isEmpty())
        return book;
    return book + QLatin1Char('_') + sheet;
}

bool importAsWorkbookSetting()
{
    return ApplicationWindow::getSettings()
            .value(QStringLiteral("/Import/XlsxIntoWorkbook"), true)
            .toBool();
}

void setImportAsWorkbookSetting(bool on)
{
    ApplicationWindow::getSettings().setValue(QStringLiteral("/Import/XlsxIntoWorkbook"), on);
}

bool importIntoProject(ApplicationWindow *app, const QString &path, const QString &sheet,
                       QString *outError, ImportResult *outResult, bool asWorkbook,
                       bool includeHidden, ColumnNaming naming)
{
    const ScopedProjectUndoStep oneStep(app ? app->project() : nullptr);
    ImportResult result;
    if (!app) {
        if (outError)
            *outError = QStringLiteral("ApplicationWindow is null.");
        return false;
    }
    Workbook wb;
    if (!readWorkbook(path, wb, outError, sheet))
        return false;

    int visibleCount = 0;
    for (const Sheet &sh : wb.sheets) {
        const bool isHidden = sh.state.compare(QLatin1String("hidden"), Qt::CaseInsensitive) == 0
                || sh.state.compare(QLatin1String("veryHidden"), Qt::CaseInsensitive) == 0;
        if (!isHidden)
            ++visibleCount;
    }
    const bool skipHidden = !includeHidden && sheet.isEmpty() && visibleCount > 0;

    // Column naming: by default the importing window's UI style, not the process-wide value
    // (that one belongs to whichever window switched its style last). Scripts (RPC) ask for
    // the header so that a column keeps its name whatever the UI style.
    int keepOriginShortNames = app->isOriginProUiStyle() ? 1 : 0;
    if (naming == ColumnNaming::Header)
        keepOriginShortNames = 0;
    else if (naming == ColumnNaming::OriginLetters)
        keepOriginShortNames = 1;

    const QFileInfo fi(path);
    Table *blankInitial = findBlankInitialTable(app);
    QStringList parts;
    QString oversizedSheetName;
    QStringList oversizedSheets;
    auto processSheet = [&](const Sheet &sh) {
        result.uncachedFormulas += sh.uncachedFormulas;
        result.trimmedStrayCells += sh.trimmedStrayCells;
        SheetLayout layout;
        QList<Column *> cols = sheetToColumns(sh, wb.date1904, &layout, keepOriginShortNames);
        if (cols.isEmpty()) {
            if (layout.dataRows < 0) {
                if (oversizedSheetName.isEmpty())
                    oversizedSheetName = sh.name;
                oversizedSheets << sh.name;
            } else {
                result.emptySheets << sh.name;
            }
            return;
        }
        result.nonNumericCells += layout.nonNumericCells;
        const QString name =
                uniqueWindowName(app, tableBaseName(fi.completeBaseName(), sh.name));
        // D4-5: keep the full source path (not just the file name) in the window label
        Table *t = app->newTable(
                name,
                QStringLiteral("%1 [%2]").arg(QDir::toNativeSeparators(fi.absoluteFilePath()),
                                              sh.name),
                cols);
        if (!t) {
            qDeleteAll(cols);
            return;
        }
        if (blankInitial) {
            blankInitial->askOnCloseEvent(false);
            if (blankInitial->d_future_table)
                blankInitial->d_future_table->remove();
            blankInitial = nullptr;
        }
        if (t->d_future_table) {
            t->d_future_table->setImportSource(QDir::toNativeSeparators(fi.absoluteFilePath()),
                                               sh.name, QString(), QString(), 0, -1, cols.size());
        }
        result.tables << t->name();
        QString part = trX("%1 (%2 rows x %3 columns").arg(sh.name).arg(layout.dataRows).arg(
                cols.size());
        if (layout.unitsRow)
            part += trX(", unit row");
        if (layout.commentsRow)
            part += trX(", comment row");
        if (layout.dateColumns > 0)
            part += trX(", %1 date column(s)").arg(layout.dateColumns);
        if (layout.textColumns > 0)
            part += trX(", %1 text column(s)").arg(layout.textColumns);
        if (layout.nonNumericCells > 0)
            part += trX(", %1 non-numeric cell(s) marked invalid").arg(layout.nonNumericCells);
        if (layout.skippedRows > 0) {
            part += trX(", %1 row(s) of numbers above the table left out").arg(layout.skippedRows);
            result.warnings << QStringLiteral("Sheet '%1': %2 row(s) of numbers above the column "
                                              "names of the table were left out.")
                                       .arg(sh.name, QString::number(layout.skippedRows));
        }
        if (layout.numbersAsNames) {
            part += trX(", a row with numbers was taken as the column names");
            result.warnings << QStringLiteral("Sheet '%1': a row with numbers was taken as the "
                                              "column names, not as data.")
                                       .arg(sh.name);
        }
        if (sh.uncachedFormulas > 0)
            part += trX(", %1 uncached formula(s)").arg(sh.uncachedFormulas);
        if (sh.trimmedStrayCells > 0)
            part += trX(", %1 stray cell(s) trimmed").arg(sh.trimmedStrayCells);
        part += QLatin1Char(')');
        parts << part;
    };

    for (const Sheet &sh : wb.sheets) {
        const bool isHidden = sh.state.compare(QLatin1String("hidden"), Qt::CaseInsensitive) == 0
                || sh.state.compare(QLatin1String("veryHidden"), Qt::CaseInsensitive) == 0;
        if (skipHidden && isHidden) {
            result.hiddenSheetsSkipped << sh.name;
            continue;
        }
        processSheet(sh);
    }

    if (result.tables.isEmpty() && skipHidden && !result.hiddenSheetsSkipped.isEmpty()) {
        result.hiddenSheetsSkipped.clear();
        for (const Sheet &sh : wb.sheets) {
            const bool isHidden =
                    sh.state.compare(QLatin1String("hidden"), Qt::CaseInsensitive) == 0
                    || sh.state.compare(QLatin1String("veryHidden"), Qt::CaseInsensitive) == 0;
            if (isHidden)
                processSheet(sh);
        }
    }

    if (asWorkbook
        && (result.tables.size() >= 2 || (result.tables.size() == 1 && sheet.isEmpty()))) {
        // D8: one workbook, one sheet tab per worksheet (first sheet shown; 1-sheet books also
        // get the [+] sheet tab bar when importing a whole file)
        QList<Table *> sheets;
        for (const QString &n : result.tables)
            for (MyWidget *w : app->windowsList())
                if (Table *t = qobject_cast<Table *>(w))
                    if (t->name() == n) {
                        sheets << t;
                        break;
                    }
        if (sheets.size() == result.tables.size())
            result.workbook = WorkbookManager::instance(app)->createBookFromTables(
                    tableBaseName(fi.completeBaseName(), QString()), sheets, sheets.first());
    }

    if (result.tables.isEmpty()) {
        if (outError) {
            if (!oversizedSheetName.isEmpty()) {
                *outError = trX("Worksheet \"%1\" exceeds the maximum import size "
                                "(20,000,000 cells).")
                                    .arg(oversizedSheetName);
            } else if (wb.sheets.isEmpty() && wb.skippedNonWorksheets > 0) {
                *outError = trX("This workbook contains only chart or macro sheets and no "
                                "worksheet table data: %1")
                                    .arg(fi.fileName());
            } else {
                *outError = trX("The workbook contains no data (all sheets are empty): %1")
                                    .arg(fi.fileName());
            }
        }
        if (outResult)
            *outResult = result;
        return false;
    }
    result.summary = trX("%1: %2 sheet(s) imported - %3")
                             .arg(fi.fileName())
                             .arg(result.tables.size())
                             .arg(parts.join(QStringLiteral(", ")));
    if (!oversizedSheets.isEmpty())
        result.summary += trX(" / warning: oversized sheet(s) skipped (>20,000,000 cells): %1")
                                  .arg(oversizedSheets.join(QStringLiteral(", ")));
    if (!result.emptySheets.isEmpty())
        result.summary += trX(" / empty sheets skipped: %1")
                                  .arg(result.emptySheets.join(QStringLiteral(", ")));
    if (!result.hiddenSheetsSkipped.isEmpty())
        result.summary += trX(" / hidden sheets skipped: %1")
                                  .arg(result.hiddenSheetsSkipped.join(QStringLiteral(", ")));
    app->modifiedProject();
    if (outResult)
        *outResult = result;
    return true;
}

bool importDroppedFile(ApplicationWindow *app, const QString &path, QString *outSummary)
{
    QString err;
    ImportResult res;
    const bool ok = importIntoProject(app, path, QString(), &err, &res, importAsWorkbookSetting());
    if (ok) {
        if (outSummary)
            *outSummary = res.summary;
        app->setProperty("torigraph_last_xlsx_import_error", QString());
        if (!res.tables.isEmpty()) {
            Table *firstTbl = nullptr;
            for (MyWidget *w : app->windowsList()) {
                if (w && w->name() == res.tables.first()) {
                    firstTbl = qobject_cast<Table *>(w);
                    break;
                }
            }
            if (firstTbl && !ApplicationWindow::isNonInteractiveContext(app)) {
                if (!firstTbl->isMaximized() && !firstTbl->isMinimized()
                    && app->d_workspace.viewMode() == QMdiArea::SubWindowView) {
                    const QSize vp = app->d_workspace.viewport()
                            ? app->d_workspace.viewport()->size()
                            : QSize();
                    const int maxW = (vp.width() >= 360) ? qMax(360, vp.width() - 12) : 960;
                    const int maxH = (vp.height() >= 260) ? qMax(260, vp.height() - 12) : 720;
                    const int wantW = qMin(maxW, qMax(firstTbl->width(), 640));
                    const int wantH = qMin(maxH, qMax(firstTbl->height(), 400));
                    if (wantW > firstTbl->width() || wantH > firstTbl->height())
                        firstTbl->resize(wantW, wantH);
                }
                app->offerPlotAfterImport(firstTbl);
            }
        }
        return true;
    }
    const QString msg = err + QStringLiteral("\n\n") + QFileInfo(path).fileName();
    app->setProperty("torigraph_last_xlsx_import_error", err);
    app->setProperty("torigraph_last_drop_unsupported_message", msg);
    if (!ApplicationWindow::isNonInteractiveContext(app))
        SafeModal::warning(app, trX("Excel Import"), msg);
    else
        app->statusBar()->showMessage(err.section(QLatin1Char('\n'), 0, 0), 15000);
    return false;
}

void importWithDialog(ApplicationWindow *app)
{
    if (!app || ApplicationWindow::isNonInteractiveContext(app))
        return;
    QPointer<ApplicationWindow> appGuard(app);
    // Qt's own file dialog, so that the workbook choice can sit right in it (D8)
    SafeWidgetGuard<QFileDialog> dlgGuard{ QPointer<QFileDialog>(
            new QFileDialog(appGuard, trX("Import Excel Workbook"), appGuard->asciiDirPath,
                            trX("Excel workbook (*.xlsx *.xlsm)") + QStringLiteral(";;")
                                    + trX("All files (*)"))) };
    if (!dlgGuard.ptr)
        return;
    dlgGuard.ptr->setFileMode(QFileDialog::ExistingFiles);
    dlgGuard.ptr->setAcceptMode(QFileDialog::AcceptOpen);
    dlgGuard.ptr->setOption(QFileDialog::DontUseNativeDialog, true);
    QPointer<QCheckBox> asBookGuard(new QCheckBox(
            trX("Put the sheets of a file into one workbook (sheet tabs)"), dlgGuard.ptr));
    asBookGuard->setObjectName(QStringLiteral("torigraph_xlsx_as_workbook"));
    asBookGuard->setToolTip(trX("Off: every sheet becomes a separate worksheet window."));
    asBookGuard->setChecked(importAsWorkbookSetting());
    if (auto *grid = qobject_cast<QGridLayout *>(dlgGuard.ptr->layout()))
        grid->addWidget(asBookGuard, grid->rowCount(), 0, 1, grid->columnCount());
    const int res = dlgGuard.ptr->exec();
    if (!appGuard || !dlgGuard.ptr)
        return;
    if (res != QDialog::Accepted)
        return;
    const QStringList files = dlgGuard.ptr->selectedFiles();
    if (files.isEmpty())
        return;
    if (asBookGuard)
        setImportAsWorkbookSetting(asBookGuard->isChecked());
    appGuard->asciiDirPath = QFileInfo(files.first()).absolutePath();
    QStringList summaries;
    for (const QString &f : files) {
        if (!appGuard)
            return;
        QString summary;
        if (importDroppedFile(appGuard, f, &summary))
            summaries << summary;
    }
    if (appGuard && appGuard->statusBar() && !summaries.isEmpty())
        appGuard->statusBar()->showMessage(summaries.join(QStringLiteral(" / ")), 15000);
}

void registerTranslations()
{
    static bool s_registered = false;
    if (s_registered)
        return;
    s_registered = true;
    auto reg = [](const char *en, const char *ja) {
        ToriGraphFullJapaneseTranslator::registerExtraTranslation(QString::fromUtf8(en),
                                                                  QString::fromUtf8(ja));
    };
    reg("The file is damaged or is not an Excel workbook (.xlsx).\n"
        "Open it in Excel and save it again as an Excel Workbook (.xlsx), or save the data as "
        "CSV and import that file.\n\nDetails: %1",
        "ファイルが壊れているか、Excel ブック (.xlsx) ではありません。\n"
        "Excel で開いて「Excel ブック (.xlsx)」として保存し直すか、データを CSV で保存して"
        "そのファイルを読み込んでください。\n\n詳細: %1");
    reg("This workbook is protected with a password (encrypted), so it cannot be read.\n"
        "In Excel, open it, remove the password (File > Info > Protect Workbook > Encrypt "
        "with Password, clear the box), save it and import it again.",
        "このブックはパスワードで保護(暗号化)されているため読み込めません。\n"
        "Excel で開き、[ファイル] > [情報] > [ブックの保護] > [パスワードを使用して暗号化] "
        "でパスワードを消して保存してから、もう一度読み込んでください。");
    reg("This is an old Excel 97-2003 workbook (.xls), which cannot be read directly.\n"
        "In Excel, save it as an Excel Workbook (.xlsx) or as CSV and import that file.",
        "これは古い Excel 97-2003 形式のブック (.xls) のため、直接は読み込めません。\n"
        "Excel で「Excel ブック (.xlsx)」または CSV として保存し直し、そのファイルを読み込んで"
        "ください。");
    reg("This is an OpenDocument spreadsheet (.ods), which cannot be read directly.\n"
        "Save it as an Excel Workbook (.xlsx) or as CSV and import that file.",
        "これは OpenDocument 形式の表 (.ods) のため、直接は読み込めません。\n"
        "「Excel ブック (.xlsx)」または CSV として保存し直し、そのファイルを読み込んでください。");
    reg("Sheet \"%1\" was not found in the workbook.\nSheets: %2",
        "シート「%1」がブックにありません。\nシート: %2");
    reg("Sheet \"%1\" is a chart or macro sheet and contains no worksheet table data.",
        "シート「%1」はグラフシートまたはマクロシートのため、表データがありません。");
    reg("This workbook contains only chart or macro sheets and no worksheet table data: %1",
        "このブックにはグラフシートまたはマクロシートしかなく、表データがありません: %1");
    reg("Worksheet \"%1\" exceeds the maximum import size (20,000,000 cells).",
        "ワークシート「%1」のセル数が上限(20,000,000セル)を超えているため読み込めません。");
    reg("File not found: %1", "ファイルが見つかりません: %1");
    reg("The file is too large to import (over 512 MB): %1",
        "ファイルが大きすぎて読み込めません (512 MB 超): %1");
    reg("Cannot open %1: %2", "%1 を開けません: %2");
    reg("The workbook contains no data (all sheets are empty): %1",
        "ブックにデータがありません (すべてのシートが空です): %1");
    reg("%1 (%2 rows x %3 columns", "%1 (%2 行 x %3 列");
    reg(", unit row", "、単位行あり");
    reg(", comment row", "、コメント行あり");
    reg(", %1 date column(s)", "、日時 %1 列");
    reg(", %1 text column(s)", "、文字列 %1 列");
    reg(", %1 non-numeric cell(s) marked invalid", "、非数値セル %1 個を無効値化");
    reg(", %1 row(s) of numbers above the table left out",
        "、表より上の数値の行 %1 行は読み込んでいません");
    reg(", a row with numbers was taken as the column names", "、数値を含む行を列名にしました");
    reg(", %1 uncached formula(s)", "、未計算の数式 %1 個");
    reg(", %1 stray cell(s) trimmed", "、離れた孤立セル %1 個を除外");
    reg("%1: %2 sheet(s) imported - %3", "%1: %2 シートを読み込みました - %3");
    reg(" / empty sheets skipped: %1", " / 空のシートは読み込みませんでした: %1");
    reg(" / hidden sheets skipped: %1", " / 非表示シートはスキップ: %1");
    reg("Excel Import", "Excel の読み込み");
    reg("Import Excel Workbook", "Excel ブックを読み込む");
    reg("Excel workbook (*.xlsx *.xlsm)", "Excel ブック (*.xlsx *.xlsm)");
    reg("All files (*)", "すべてのファイル (*)");
    reg("Put the sheets of a file into one workbook (sheet tabs)",
        "1 つのファイルのシートを 1 つのブックにまとめる (シートのタブ)");
    reg("Off: every sheet becomes a separate worksheet window.",
        "オフ: シートごとに別々のワークシートのウィンドウになります。");
    reg("Import Excel Wor&kbook (.xlsx)...", "Excel ブックを読み込む (.xlsx)(&K)...");
    reg("Import Excel Workbook (.xlsx)...", "Excel ブックを読み込む (.xlsx)...");
    reg("Import every sheet of an Excel workbook (.xlsx) as worksheets",
        "Excel ブック (.xlsx) の各シートをワークシートとして読み込む");
    reg("Old Excel (.xls) and OpenDocument (.ods) files cannot be read directly.\n"
        "Save them as an Excel Workbook (.xlsx) or as CSV and drop that file, or copy the "
        "cells in Excel (Ctrl+C) and paste them into a worksheet here (Ctrl+V).",
        "古い Excel 形式 (.xls) と OpenDocument 形式 (.ods) は直接読み込めません。\n"
        "「Excel ブック (.xlsx)」または CSV として保存し直してドロップするか、Excel でセルを"
        "コピー (Ctrl+C) してワークシートに貼り付けて (Ctrl+V) ください。");
}

} // namespace XlsxImport
