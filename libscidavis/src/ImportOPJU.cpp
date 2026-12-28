/***************************************************************************
    File                 : ImportOPJU.cpp
    Project              : ToriGraph / SciDAVis
    Description          : Native Origin 2018+ Unicode ZIP-based (.opju) importer
 ***************************************************************************/

#include "ImportOPJU.h"

#include "ApplicationWindow.h"
#include "CanvasInlineTextEditor.h"
#include "ColorButton.h"
#include "Folder.h"
#include "Graph.h"
#include "Grid.h"
#include "I18nJapanese.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "Note.h"
#include "QwtBarCurve.h"
#include "QwtHistogram.h"
#include "SafeModalDialog.h"
#include "Table.h"
#include "ZipReader.h"
#include "future/core/column/Column.h"
#include "future/core/datatypes/DateTime2StringFilter.h"
#include "future/core/datatypes/Double2StringFilter.h"
#include "future/core/datatypes/NumericDateTimeBaseFilter.h"
#include "future/table/AsciiTableImportFilter.h"

#include <qwt_plot_curve.h>
#include <qwt_symbol.h>

#include <zlib.h>

#include <QByteArray>
#include <QColor>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLocale>
#include <QMessageBox>
#include <QPen>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QSet>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QString>
#include <QStringList>
#include <QTextCodec>
#include <QVariantMap>
#include <QVector>
#include <QXmlStreamReader>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <mutex>

namespace {

void registerOpjuTranslations()
{
    static std::once_flag s_once;
    std::call_once(s_once, []() {
        auto reg = [](const char *en, const char *ja) {
            ToriGraphFullJapaneseTranslator::registerExtraTranslation(QString::fromUtf8(en),
                                                                      QString::fromUtf8(ja));
        };
        reg("Origin .opju Import", "Origin .opju の読み込み");
        reg("The CPYUA .opju file holds more than %1 data cells and cannot be imported.",
            "CPYUA 形式の .opju ファイルのデータセルが %1 個を超えるため、インポートできません。");
        reg("The .opju file holds more than %1 data cells and cannot be imported.",
            ".opju ファイルのデータセルが %1 個を超えるため、インポートできません。");
        reg("%1 graph window(s) were skipped (unsupported binary CPYUA/graph layout)",
            "%1 件のグラフウィンドウは形式上の制約によりスキップされました");
        reg("%1 matrix window(s) were skipped",
            "%1 件の行列ウィンドウはスキップされました");
        reg("%1 dataset(s) could not be decoded and were skipped",
            "%1 件のデータセットはデコードできずスキップされました");
        reg("Not read from .opju files: graphs, notes, folders, results log, column formulas, cell "
            "masks, date and time formats and the X/Y ranges of matrices",
            ".opju から読み込まれないもの: グラフ、ノート、フォルダー、結果ログ、列の数式、セルのマスク、"
            "日付と時刻の表示形式、行列の X/Y 範囲");
    });
}

using torizip::inflateBuffer;
using torizip::kMaxArchiveBytes;
using torizip::kMaxEntryUncompressedBytes;
using torizip::ZipArchive;

constexpr int kObjectXOffset = 200;
constexpr int kMaxMatrixDim = 100000;
constexpr qint64 kMaxMatrixCells = 25000000LL; // 25M cells (~200 MB max)
constexpr int kMaxWorksheetCols = 100000;
constexpr int kMaxWorksheetRows = 25000000;
constexpr qint64 kMaxWorksheetCells = 25000000LL;
// Origin's date value (the default @DSP=0) is the astronomical Julian day minus 0.5, so its days
// start at midnight: 1998-06-11 21:23:01 = 2450975.890984, date(3/5/2014) = 2456721,
// date(1/1/2000) = 2451544, and the Unix epoch 1970-01-01 00:00 is 2440587 (OriginLab:
// "Date and Time in Origin", FAQ-936, LabTalk date(); liborigin's doubleToPosixTime() uses the same
// origin). A DateTime column reads a number as days since 1970-01-01 00:00
// (NumericDateTimeBaseFilter). A project saved with @DSP=1 stores the astronomical Julian day
// (0.5 larger, days start at noon) and would come out 12 hours late; the Project.xml read here
// carries no such setting, so the default is assumed.
constexpr double kJulianDayUnixEpoch = 2440587.0;
// Curves put a DateTime cell at the astronomical Julian day (PlotCurve, ScaleDraw), 0.5 more than
// Origin's value (in UTC), so the from / to of an axis showing Date / DateTime values move with
// them (ImportOPJU::originDateToPlotCoordinate).
constexpr double kOriginDateAxisShift = 0.5;
// Cells (values and text cells) one .opju file may decode to in all: each dataset or column is
// capped at kMaxWorksheetRows, but a file of many small ones expanded without bound (~400 MB).
constexpr qint64 kMaxOpjuParseCells = 50000000LL;
// lowered by the regression suite through torigraphSetOpjuParseCellBudgetForTesting()
qint64 g_opjuParseCellBudget = kMaxOpjuParseCells;

inline bool isValidMatrixDimensions(qint64 rows, qint64 cols)
{
    return rows > 0 && cols > 0 && rows <= kMaxMatrixDim && cols <= kMaxMatrixDim
            && (rows * cols) <= kMaxMatrixCells;
}

constexpr int kMaxOpjuXmlDepth = 128;
thread_local int g_opjuXmlDepth = 0;

struct OpjuXmlDepthGuard
{
    bool ok = false;
    OpjuXmlDepthGuard()
    {
        if (g_opjuXmlDepth < kMaxOpjuXmlDepth) {
            ++g_opjuXmlDepth;
            ok = true;
        }
    }
    ~OpjuXmlDepthGuard()
    {
        if (ok)
            --g_opjuXmlDepth;
    }
};

inline double clampLineWidth(double w, double fallback = 1.5)
{
    return std::isfinite(w) ? std::max(0.1, std::min(100.0, w)) : fallback;
}

inline double clampSymbolSize(double s, double fallback = 7.0)
{
    return std::isfinite(s) ? std::max(2.0, std::min(200.0, s)) : fallback;
}

// ---------------------------------------------------------------------------
// Little-endian binary readers with strict bounds checking
// ---------------------------------------------------------------------------
inline bool readU16LE(const QByteArray &buf, qint64 pos, quint16 &out)
{
    if (pos < 0 || pos + 2 > buf.size())
        return false;
    const auto *p = reinterpret_cast<const unsigned char *>(buf.constData() + pos);
    out = static_cast<quint16>(p[0]) | (static_cast<quint16>(p[1]) << 8);
    return true;
}

inline bool readU32LE(const QByteArray &buf, qint64 pos, quint32 &out)
{
    if (pos < 0 || pos + 4 > buf.size())
        return false;
    const auto *p = reinterpret_cast<const unsigned char *>(buf.constData() + pos);
    out = static_cast<quint32>(p[0]) | (static_cast<quint32>(p[1]) << 8)
            | (static_cast<quint32>(p[2]) << 16) | (static_cast<quint32>(p[3]) << 24);
    return true;
}

inline bool readU64LE(const QByteArray &buf, qint64 pos, quint64 &out)
{
    quint32 lo = 0, hi = 0;
    if (!readU32LE(buf, pos, lo) || !readU32LE(buf, pos + 4, hi))
        return false;
    out = static_cast<quint64>(lo) | (static_cast<quint64>(hi) << 32);
    return true;
}

inline bool readF32LE(const QByteArray &buf, qint64 pos, float &out)
{
    quint32 bits = 0;
    if (!readU32LE(buf, pos, bits))
        return false;
    std::memcpy(&out, &bits, sizeof(float));
    return true;
}

inline bool readF64LE(const QByteArray &buf, qint64 pos, double &out)
{
    quint64 bits = 0;
    if (!readU64LE(buf, pos, bits))
        return false;
    std::memcpy(&out, &bits, sizeof(double));
    return true;
}

// ---------------------------------------------------------------------------
// Origin missing-value sentinel detection & string decoding
// ---------------------------------------------------------------------------
inline bool isOriginMissingDouble(double v)
{
    if (!std::isfinite(v))
        return true;
    // Origin NANUM / _ONAN sentinels:
    //   -1.23456789e-300 (liborigin _ONAN / Origin C NANUM)
    //   <= -1.0e300 (large negative sentinel used in some Origin builds)
    if (v <= -1.0e300)
        return true;
    if (std::fabs(v - (-1.23456789e-300)) <= 1.0e-305)
        return true;
    return false;
}

inline bool isOriginMissingNumericText(const QString &s)
{
    const QString t = s.trimmed();
    if (t.isEmpty() || t == QLatin1String("--") || t == QLatin1String("-"))
        return true;
    if (t.compare(QLatin1String("NANUM"), Qt::CaseInsensitive) == 0
        || t.compare(QLatin1String("NaN"), Qt::CaseInsensitive) == 0
        || t.compare(QLatin1String("Inf"), Qt::CaseInsensitive) == 0
        || t.compare(QLatin1String("-Inf"), Qt::CaseInsensitive) == 0
        || t.compare(QLatin1String("null"), Qt::CaseInsensitive) == 0) {
        return true;
    }
    return false;
}

// The text encoding the user chose for the file being imported (ImportOPJU::importFile), or null.
// Origin writes .opju texts as UTF-8; the choice is for 8-bit texts that are not valid UTF-8, so a
// choice remembered from an older .opj cannot garble them.
QTextCodec *g_opjuChosenCodec = nullptr;

QString decodeTextBytes(const QByteArray &bytes, const QString &encodingHint = QString())
{
    if (bytes.isEmpty())
        return QString();

    auto decodeUtf16Le = [](const char *data, int byteLen) -> QString {
        const int u16Len = byteLen / 2;
        if (u16Len <= 0)
            return QString();
        QVector<ushort> aligned(u16Len);
        std::memcpy(aligned.data(), data, static_cast<size_t>(u16Len) * sizeof(ushort));
        return QString::fromUtf16(aligned.constData(), u16Len);
    };

    const QString hint = encodingHint.trimmed().toLower();
    if (hint == QLatin1String("utf-16") || hint == QLatin1String("utf-16le")
        || hint == QLatin1String("utf16") || hint == QLatin1String("utf16le")) {
        int start = 0;
        if (bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0xFF
            && static_cast<unsigned char>(bytes[1]) == 0xFE) {
            start = 2;
        }
        return decodeUtf16Le(bytes.constData() + start, bytes.size() - start);
    }

    // BOM detection
    if (bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xEF
        && static_cast<unsigned char>(bytes[1]) == 0xBB
        && static_cast<unsigned char>(bytes[2]) == 0xBF) {
        return QString::fromUtf8(bytes.constData() + 3, bytes.size() - 3);
    }
    if (bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0xFF
        && static_cast<unsigned char>(bytes[1]) == 0xFE) {
        return decodeUtf16Le(bytes.constData() + 2, bytes.size() - 2);
    }
    if (bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0xFE
        && static_cast<unsigned char>(bytes[1]) == 0xFF) {
        if (QTextCodec *be = QTextCodec::codecForName("UTF-16BE"))
            return be->toUnicode(bytes.constData() + 2, bytes.size() - 2);
    }

    if (!hint.isEmpty()) {
        if (QTextCodec *c = QTextCodec::codecForName(hint.toUtf8()))
            return c->toUnicode(bytes);
    }

    bool pureAscii = true;
    for (char ch : bytes) {
        if (static_cast<unsigned char>(ch) >= 0x80) {
            pureAscii = false;
            break;
        }
    }
    if (pureAscii)
        return QString::fromLatin1(bytes);

    if (QTextCodec *utf8 = QTextCodec::codecForName("UTF-8")) {
        QTextCodec::ConverterState state;
        const QString s = utf8->toUnicode(bytes.constData(), bytes.size(), &state);
        if (state.invalidChars == 0)
            return s;
    }
    if (g_opjuChosenCodec)
        return g_opjuChosenCodec->toUnicode(bytes);
    if (QTextCodec *sjis = QTextCodec::codecForName("Shift-JIS")) {
        QTextCodec::ConverterState state;
        const QString s = sjis->toUnicode(bytes.constData(), bytes.size(), &state);
        if (state.invalidChars == 0)
            return s;
    }
    return QString::fromLocal8Bit(bytes);
}

bool maybeDecompressInnerStream(const QByteArray &raw, bool forceZlib, QByteArray &out,
                                QString *outErr)
{
    if (raw.size() < 2) {
        out = raw;
        return !forceZlib;
    }
    const unsigned char b0 = static_cast<unsigned char>(raw[0]);
    const unsigned char b1 = static_cast<unsigned char>(raw[1]);
    const bool looksGzip = (b0 == 0x1F && b1 == 0x8B);
    const bool looksZlib = (b0 == 0x78 && (b1 == 0x01 || b1 == 0x5E || b1 == 0x9C || b1 == 0xDA));

    if (looksGzip || looksZlib || forceZlib) {
        QByteArray inflated;
        QString err;
        // MAX_WBITS + 32 enables automatic zlib/gzip header detection.
        if (inflateBuffer(raw.constData(), static_cast<quint64>(raw.size()), MAX_WBITS + 32,
                          kMaxEntryUncompressedBytes, inflated, &err)) {
            out = inflated;
            return true;
        }
        if (forceZlib) {
            // Try raw deflate fallback if explicitly marked compressed
            if (inflateBuffer(raw.constData(), static_cast<quint64>(raw.size()), -MAX_WBITS,
                              kMaxEntryUncompressedBytes, inflated, &err)) {
                out = inflated;
                return true;
            }
            if (outErr)
                *outErr = err;
            return false;
        }
        // Auto-detect false positive (raw binary bytes happened to start with 0x78 0x9C): keep raw
    }

    out = raw;
    return true;
}

// ---------------------------------------------------------------------------
// Intermediate Representation for parsed OPJU project
// ---------------------------------------------------------------------------
enum class OpjuDataType {
    Auto,
    Double,
    Float,
    Int32,
    UInt32,
    Int16,
    UInt16,
    Int8,
    UInt8,
    Text,
    TextNumeric,
    Date,
    Time,
    DateTime
};

struct OpjuColumn
{
    QString shortName;
    QString longName;
    QString units;
    QString comment;
    QString formula;
    SciDAVis::PlotDesignation designation = SciDAVis::Y;
    OpjuDataType dataType = OpjuDataType::Auto;
    int widthPixels = 0;
    int decimalPlaces = -1;
    int numericFormat = 0; // 0=auto('g'), 1=decimal('f'), 2=scientific('e')

    // External or inline binary/text data descriptor
    QString dataRef;
    QString baseDir;
    qint64 dataOffset = 0;
    qint64 dataLength = -1;
    int rowCountHint = -1;
    int stringStride = 0;
    bool compressed = false;
    QString encoding;
    QString stringFormat; // "", "nullTerminated", "lengthPrefixed", "fixed"

    // Inline parsed values
    QVector<double> numericValues;
    QVector<QString> textValues;
    QVariantMap mixedTexts; // row -> text of the empty cells of a numeric column
    bool hasNumeric = false;
    bool hasText = false;
    QByteArray inlineBinary;
};

struct OpjuWorksheet
{
    QString workbookName;
    QString sheetName;
    QString resolvedName;
    QString label;
    QString folderPath;
    bool hidden = false;
    QVector<OpjuColumn> columns;
};

struct OpjuMatrix
{
    QString name;
    QString sheetName;
    QString label;
    QString folderPath;
    QString formula;
    bool hidden = false;
    int rows = 0;
    int cols = 0;
    bool hasCoords = false;
    double xStart = 1.0, xEnd = 10.0, yStart = 1.0, yEnd = 10.0;
    OpjuDataType dataType = OpjuDataType::Double;
    QString dataRef;
    QString baseDir;
    qint64 dataOffset = 0;
    qint64 dataLength = -1;
    bool compressed = false;
    QVector<double> values;
};

struct OpjuNote
{
    QString name;
    QString label;
    QString folderPath;
    QString text;
    QString dataRef;
    QString baseDir;
    bool hidden = false;
};

struct OpjuCurve
{
    QString tableName;
    QString sheetName;
    QString xColName;
    QString yColName;
    QString errColName;
    int plotStyle = Graph::Line;
    QColor lineColor;
    double lineWidth = 1.5;
    int lineStyle = 0; // 0=Solid, 1=Dash, 2=Dot, 3=DashDot, 4=DashDotDot
    int connectType = QwtPlotCurve::Lines;
    bool hasExplicitConnect = false;
    int symbolShape = 0; // SciDAVis SymbolBox index (0=NoSymbol, 1=Ellipse, 2=Rect, ...)
    double symbolSize = 7.0;
    QColor symbolColor;
    QColor symbolFillColor;
    bool symbolFilled = true;
    bool fillArea = false;
    QColor fillColor;
    QString legendText;
};

struct OpjuAxis
{
    QString title;
    bool hasRange = false;
    double minVal = 0.0;
    double maxVal = 1.0;
    double step = 0.0;
    int majorTicks = 5;
    int minorTicks = 5;
    int scaleType = 0; // 0=Linear, 1=Log10
    bool inverted = false;
    bool showMajorGrid = false;
    bool showMinorGrid = false;
    bool hidden = false;
    bool showLabels = true;
    bool configured = false;
};

struct OpjuLayer
{
    QString title;
    QVector<OpjuCurve> curves;
    OpjuAxis xAxis;
    OpjuAxis yAxis;
    OpjuAxis x2Axis;
    OpjuAxis y2Axis;
    QString legendText;
    QStringList annotations;
};

struct OpjuGraph
{
    QString name;
    QString label;
    QString folderPath;
    bool hidden = false;
    QVector<OpjuLayer> layers;
};

struct OpjuFolderNode
{
    QString name;
    QString fullPath;
    QVector<OpjuFolderNode> children;
    QVector<QPair<QString, QString>> windowRefs; // (type, name)
};

struct OpjuProject
{
    QString rootFolderName;
    QVector<OpjuFolderNode> rootSubfolders;
    QVector<OpjuWorksheet> worksheets;
    QVector<OpjuMatrix> matrices;
    QVector<OpjuNote> notes;
    QVector<OpjuGraph> graphs;
    int skippedDatasets = 0;
    int skippedGraphs = 0;
    int skippedMatrices = 0;
    bool isCpyuaContainer = false;
};

// ---------------------------------------------------------------------------
// Parsing helpers for attributes, colors, enums, and Origin text tags
// ---------------------------------------------------------------------------
QString attrCI(const QXmlStreamAttributes &attrs, std::initializer_list<const char *> names)
{
    for (const char *n : names) {
        const QLatin1String target(n);
        for (const QXmlStreamAttribute &a : attrs) {
            if (a.name().compare(target, Qt::CaseInsensitive) == 0)
                return a.value().toString();
        }
    }
    return QString();
}

bool parseBoolAttr(const QString &s, bool defaultVal = false)
{
    const QString t = s.trimmed().toLower();
    if (t.isEmpty())
        return defaultVal;
    return (t == QLatin1String("1") || t == QLatin1String("true") || t == QLatin1String("yes")
            || t == QLatin1String("on"));
}

OpjuDataType parseDataType(const QString &raw)
{
    const QString t = raw.trimmed().toLower();
    if (t.isEmpty())
        return OpjuDataType::Auto;
    if (t == QLatin1String("double") || t == QLatin1String("float64") || t == QLatin1String("f64")
        || t == QLatin1String("numeric") || t == QLatin1String("real") || t == QLatin1String("0"))
        return OpjuDataType::Double;
    if (t == QLatin1String("float") || t == QLatin1String("float32") || t == QLatin1String("f32")
        || t == QLatin1String("single"))
        return OpjuDataType::Float;
    if (t == QLatin1String("int32") || t == QLatin1String("int") || t == QLatin1String("i32")
        || t == QLatin1String("long"))
        return OpjuDataType::Int32;
    if (t == QLatin1String("uint32") || t == QLatin1String("uint") || t == QLatin1String("u32")
        || t == QLatin1String("ulong"))
        return OpjuDataType::UInt32;
    if (t == QLatin1String("int16") || t == QLatin1String("short") || t == QLatin1String("i16"))
        return OpjuDataType::Int16;
    if (t == QLatin1String("uint16") || t == QLatin1String("ushort") || t == QLatin1String("u16"))
        return OpjuDataType::UInt16;
    if (t == QLatin1String("int8") || t == QLatin1String("i8") || t == QLatin1String("sbyte"))
        return OpjuDataType::Int8;
    if (t == QLatin1String("uint8") || t == QLatin1String("u8") || t == QLatin1String("byte"))
        return OpjuDataType::UInt8;
    if (t == QLatin1String("text") || t == QLatin1String("string") || t == QLatin1String("str")
        || t == QLatin1String("utf8") || t == QLatin1String("utf-8")
        || t == QLatin1String("utf16") || t == QLatin1String("utf-16")
        || t == QLatin1String("utf16le") || t == QLatin1String("utf-16le")
        || t == QLatin1String("1"))
        return OpjuDataType::Text;
    if (t == QLatin1String("textnumeric") || t == QLatin1String("text_numeric")
        || t == QLatin1String("mixed") || t == QLatin1String("9"))
        return OpjuDataType::TextNumeric;
    if (t == QLatin1String("date") || t == QLatin1String("2"))
        return OpjuDataType::Date;
    if (t == QLatin1String("time") || t == QLatin1String("3"))
        return OpjuDataType::Time;
    if (t == QLatin1String("datetime"))
        return OpjuDataType::DateTime;
    return OpjuDataType::Auto;
}

SciDAVis::PlotDesignation parsePlotDesignation(const QString &raw, int colIndex)
{
    const QString t = raw.trimmed().toLower();
    if (t.isEmpty())
        return (colIndex == 0) ? SciDAVis::X : SciDAVis::Y;
    if (t == QLatin1String("x") || t == QLatin1String("3"))
        return SciDAVis::X;
    if (t == QLatin1String("y") || t == QLatin1String("0"))
        return SciDAVis::Y;
    if (t == QLatin1String("z") || t == QLatin1String("5"))
        return SciDAVis::Z;
    if (t == QLatin1String("xerr") || t == QLatin1String("xerror") || t == QLatin1String("x_err")
        || t == QLatin1String("6"))
        return SciDAVis::xErr;
    if (t == QLatin1String("yerr") || t == QLatin1String("yerror") || t == QLatin1String("y_err")
        || t == QLatin1String("err") || t == QLatin1String("2"))
        return SciDAVis::yErr;
    if (t == QLatin1String("label") || t == QLatin1String("l") || t == QLatin1String("none")
        || t == QLatin1String("n") || t == QLatin1String("disregard") || t == QLatin1String("1")
        || t == QLatin1String("4"))
        return SciDAVis::noDesignation;
    return SciDAVis::Y;
}

QColor parseColor(const QString &raw)
{
    const QString t = raw.trimmed();
    if (t.isEmpty() || t.compare(QLatin1String("auto"), Qt::CaseInsensitive) == 0
        || t.compare(QLatin1String("automatic"), Qt::CaseInsensitive) == 0)
        return QColor();

    // rgb(r,g,b) or rgba(r,g,b,a)
    static const QRegularExpression kRgbRe(
            QStringLiteral("^rgba?\\s*\\(\\s*(\\d+)\\s*,\\s*(\\d+)\\s*,\\s*(\\d+)(?:\\s*,\\s*(\\d+))?\\s*\\)$"),
            QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch m = kRgbRe.match(t);
    if (m.hasMatch()) {
        const int r = std::clamp(m.captured(1).toInt(), 0, 255);
        const int g = std::clamp(m.captured(2).toInt(), 0, 255);
        const int b = std::clamp(m.captured(3).toInt(), 0, 255);
        const int a = m.captured(4).isEmpty() ? 255 : std::clamp(m.captured(4).toInt(), 0, 255);
        return QColor(r, g, b, a);
    }

    // Numeric Origin palette index (0..23) or packed 0x00BBGGRR
    bool ok = false;
    const int idx = t.toInt(&ok);
    if (ok && idx >= 0) {
        if (idx < static_cast<int>(ColorButton::colors_count))
            return ColorButton::color(static_cast<unsigned int>(idx));
        return QColor(idx & 0xFF, (idx >> 8) & 0xFF, (idx >> 16) & 0xFF);
    }

    QColor c(t);
    if (c.isValid())
        return c;
    return QColor();
}

int parseLineStyle(const QString &raw)
{
    const QString t = raw.trimmed().toLower();
    if (t == QLatin1String("dash") || t == QLatin1String("dashed") || t == QLatin1String("shortdash")
        || t == QLatin1String("1"))
        return 1;
    if (t == QLatin1String("dot") || t == QLatin1String("dotted") || t == QLatin1String("shortdot")
        || t == QLatin1String("2"))
        return 2;
    if (t == QLatin1String("dashdot") || t == QLatin1String("shortdashdot")
        || t == QLatin1String("3"))
        return 3;
    if (t == QLatin1String("dashdotdot") || t == QLatin1String("4"))
        return 4;
    return 0; // Solid
}

int parsePlotStyle(const QString &raw)
{
    const QString t = raw.trimmed().toLower();
    if (t == QLatin1String("scatter") || t == QLatin1String("symbol")
        || t == QLatin1String("symbols") || t == QLatin1String("dot") || t == QLatin1String("201"))
        return Graph::Scatter;
    if (t == QLatin1String("linesymbol") || t == QLatin1String("linesymbols")
        || t == QLatin1String("line+symbol") || t == QLatin1String("202"))
        return Graph::LineSymbols;
    if (t == QLatin1String("area") || t == QLatin1String("areastack") || t == QLatin1String("204"))
        return Graph::Area;
    if (t == QLatin1String("column") || t == QLatin1String("bar")
        || t == QLatin1String("verticalbars") || t == QLatin1String("vbar")
        || t == QLatin1String("203"))
        return Graph::VerticalBars;
    if (t == QLatin1String("hbar") || t == QLatin1String("horizontalbars")
        || t == QLatin1String("215"))
        return Graph::HorizontalBars;
    if (t == QLatin1String("histogram") || t == QLatin1String("hist") || t == QLatin1String("219"))
        return Graph::Histogram;
    if (t == QLatin1String("box") || t == QLatin1String("boxplot"))
        return Graph::Box;
    if (t == QLatin1String("pie"))
        return Graph::Pie;
    if (t == QLatin1String("errorbar") || t == QLatin1String("errorbars")
        || t == QLatin1String("yerr") || t == QLatin1String("xerr"))
        return Graph::ErrorBars;
    return Graph::Line;
}

int parseSymbolShape(const QString &raw)
{
    const QString t = raw.trimmed().toLower();
    if (t.isEmpty() || t == QLatin1String("none") || t == QLatin1String("0"))
        return 0;
    if (t == QLatin1String("circle") || t == QLatin1String("ellipse")
        || t == QLatin1String("sphere") || t == QLatin1String("2"))
        return 1; // Ellipse
    if (t == QLatin1String("square") || t == QLatin1String("rect")
        || t == QLatin1String("rectangle") || t == QLatin1String("1"))
        return 2; // Rect
    if (t == QLatin1String("diamond") || t == QLatin1String("5"))
        return 3; // Diamond
    if (t == QLatin1String("dtriangle") || t == QLatin1String("downtriangle")
        || t == QLatin1String("4"))
        return 5; // DTriangle
    if (t == QLatin1String("utriangle") || t == QLatin1String("triangle")
        || t == QLatin1String("uptriangle") || t == QLatin1String("3"))
        return 6; // UTriangle
    if (t == QLatin1String("ltriangle") || t == QLatin1String("lefttriangle")
        || t == QLatin1String("15"))
        return 7;
    if (t == QLatin1String("rtriangle") || t == QLatin1String("righttriangle")
        || t == QLatin1String("16"))
        return 8;
    if (t == QLatin1String("cross") || t == QLatin1String("plus") || t == QLatin1String("+")
        || t == QLatin1String("6"))
        return 9;
    if (t == QLatin1String("xcross") || t == QLatin1String("x") || t == QLatin1String("7"))
        return 10;
    if (t == QLatin1String("hline") || t == QLatin1String("horizontal") || t == QLatin1String("9"))
        return 11;
    if (t == QLatin1String("vline") || t == QLatin1String("vertical") || t == QLatin1String("10"))
        return 12;
    if (t == QLatin1String("star") || t == QLatin1String("18"))
        return 14;
    if (t == QLatin1String("hexagon") || t == QLatin1String("pentagon") || t == QLatin1String("17"))
        return 15;
    return 1; // default circle
}

int parseScaleType(const QString &raw)
{
    const QString t = raw.trimmed().toLower();
    if (t == QLatin1String("log") || t == QLatin1String("log10") || t == QLatin1String("logarithmic")
        || t == QLatin1String("1"))
        return 1;
    return 0; // Linear
}

QString parseOriginRichText(const QString &raw)
{
    if (raw.isEmpty())
        return raw;
    QString out = raw;
    // Convert \l(k) curve symbol tags -> \c{k}
    static const QRegularExpression kLineTag(QStringLiteral("\\\\\\s*l\\s*\\(\\s*(\\d+)\\s*\\)"));
    out.replace(kLineTag, QStringLiteral("\\c{\\1}"));
    return CanvasInlineTextEditor::normalizeOriginRichText(out);
}

// Parse Origin dataset reference like "[Book1]Sheet1!A", "T_Book1", or "Book1_A"
void splitDatasetSpec(const QString &spec, QString &outTable, QString &outSheet, QString &outCol)
{
    const QString s = spec.trimmed();
    if (s.isEmpty())
        return;

    // [Book1]Sheet1!ColA or [Book1]Sheet1!Col(A)
    static const QRegularExpression kOriginRangeRe(
            QStringLiteral("^\\[([^\\]]+)\\]([^!]*)!(?:Col\\(([^\\)]+)\\)|(.+))$"),
            QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch m = kOriginRangeRe.match(s);
    if (m.hasMatch()) {
        outTable = m.captured(1).trimmed();
        outSheet = m.captured(2).trimmed();
        outCol = m.captured(3).isEmpty() ? m.captured(4).trimmed() : m.captured(3).trimmed();
        return;
    }

    // Col(A)
    static const QRegularExpression kColParenRe(QStringLiteral("^Col\\(([^\\)]+)\\)$"),
                                                QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch cm = kColParenRe.match(s);
    if (cm.hasMatch()) {
        outCol = cm.captured(1).trimmed();
        return;
    }

    if (s.startsWith(QLatin1String("T_")) || s.startsWith(QLatin1String("E_"))) {
        outTable = s.mid(2);
        return;
    }

    // Table_Col (strip known table prefix or split on '_' when table is not yet set)
    if (!outTable.isEmpty() && s.size() > outTable.size() + 1
        && s.startsWith(outTable + QLatin1Char('_'), Qt::CaseInsensitive)) {
        outCol = s.mid(outTable.size() + 1);
        return;
    }
    if (outTable.isEmpty() && s.contains(QLatin1Char('_'))) {
        const int idx = s.lastIndexOf(QLatin1Char('_'));
        if (idx > 0 && idx + 1 < s.size()) {
            outTable = s.left(idx);
            outCol = s.mid(idx + 1);
            return;
        }
    }

    outCol = s;
}

// ---------------------------------------------------------------------------
// Binary & inline data decoding for Columns and Matrices
// ---------------------------------------------------------------------------
bool decodeBinaryIntoColumn(const QByteArray &rawBytes, OpjuColumn &col, QString *outErr,
                            qint64 maxCells = kMaxWorksheetRows, bool *budgetExceeded = nullptr)
{
    QByteArray payload;
    qint64 off = std::max<qint64>(0, col.dataOffset);
    if (off > rawBytes.size()) {
        if (outErr)
            *outErr = QStringLiteral("Binary column offset exceeds stream length.");
        return false;
    }
    qint64 len = (col.dataLength >= 0) ? std::min<qint64>(col.dataLength, rawBytes.size() - off)
                                       : (rawBytes.size() - off);
    const QByteArray slice = rawBytes.mid(static_cast<int>(off), static_cast<int>(len));

    if (!maybeDecompressInnerStream(slice, col.compressed, payload, outErr))
        return false;

    const qint64 cellCap = std::max<qint64>(0, maxCells);
    const OpjuDataType dt = (col.dataType == OpjuDataType::Auto) ? OpjuDataType::Double : col.dataType;

    if (dt == OpjuDataType::Text) {
        col.hasText = true;
        const qint64 beforeText = col.textValues.size();
        const QString enc = col.encoding.trimmed().toLower();
        const bool isUtf16 = (enc == QLatin1String("utf-16") || enc == QLatin1String("utf-16le")
                              || enc == QLatin1String("utf16") || enc == QLatin1String("utf16le"));

        if (col.stringStride > 0) {
            const qint64 count = payload.size() / col.stringStride;
            const qint64 remaining = std::max<qint64>(0, kMaxWorksheetRows - col.textValues.size());
            const qint64 hint = (col.rowCountHint > 0) ? static_cast<qint64>(col.rowCountHint)
                                                       : count;
            const qint64 n64 = std::min({ count, hint, remaining });
            if (n64 > cellCap) {
                if (budgetExceeded)
                    *budgetExceeded = true;
                return false;
            }
            const int n = static_cast<int>(n64);
            col.textValues.reserve(col.textValues.size() + n);
            for (int i = 0; i < n; ++i) {
                QByteArray cell = payload.mid(i * col.stringStride, col.stringStride);
                if (isUtf16) {
                    int endBytes = cell.size();
                    for (int k = 0; k + 1 < cell.size(); k += 2) {
                        if (cell[k] == '\0' && cell[k + 1] == '\0') {
                            endBytes = k;
                            break;
                        }
                    }
                    col.textValues.append(decodeTextBytes(cell.left(endBytes), QStringLiteral("utf-16le")));
                } else {
                    const int nul = cell.indexOf('\0');
                    if (nul >= 0)
                        cell.truncate(nul);
                    col.textValues.append(decodeTextBytes(cell, col.encoding));
                }
            }
            return true;
        }

        if (col.stringFormat.compare(QLatin1String("lengthPrefixed"), Qt::CaseInsensitive) == 0) {
            qint64 p = 0;
            while (p + 4 <= payload.size() && col.textValues.size() < kMaxWorksheetRows) {
                quint32 byteLen = 0;
                if (!readU32LE(payload, p, byteLen))
                    break;
                p += 4;
                if (p + static_cast<qint64>(byteLen) > payload.size())
                    break;
                if (col.textValues.size() - beforeText >= cellCap) {
                    if (budgetExceeded)
                        *budgetExceeded = true;
                    return false;
                }
                col.textValues.append(
                        decodeTextBytes(payload.mid(static_cast<int>(p), static_cast<int>(byteLen)),
                                        col.encoding));
                p += static_cast<qint64>(byteLen);
                if (col.rowCountHint > 0 && col.textValues.size() >= col.rowCountHint)
                    break;
            }
            return true;
        }

        if (isUtf16) {
            int p = 0;
            if (payload.size() >= 2 && static_cast<unsigned char>(payload[0]) == 0xFF
                && static_cast<unsigned char>(payload[1]) == 0xFE) {
                p = 2;
            }
            while (p + 1 < payload.size() && col.textValues.size() < kMaxWorksheetRows) {
                if (col.textValues.size() - beforeText >= cellCap) {
                    if (budgetExceeded)
                        *budgetExceeded = true;
                    return false;
                }
                int start = p;
                while (p + 1 < payload.size() && !(payload[p] == '\0' && payload[p + 1] == '\0'))
                    p += 2;
                col.textValues.append(decodeTextBytes(payload.mid(start, p - start),
                                                      QStringLiteral("utf-16le")));
                p += 2; // skip null terminator
                if (col.rowCountHint > 0 && col.textValues.size() >= col.rowCountHint)
                    break;
            }
            return true;
        }

        // Null-terminated or newline-delimited UTF-8 / Shift-JIS buffer
        if (payload.contains('\0')) {
            int p = 0;
            while (p < payload.size() && col.textValues.size() < kMaxWorksheetRows) {
                if (col.textValues.size() - beforeText >= cellCap) {
                    if (budgetExceeded)
                        *budgetExceeded = true;
                    return false;
                }
                int nul = payload.indexOf('\0', p);
                if (nul < 0)
                    nul = payload.size();
                col.textValues.append(decodeTextBytes(payload.mid(p, nul - p), col.encoding));
                p = nul + 1;
                if (col.rowCountHint > 0 && col.textValues.size() >= col.rowCountHint)
                    break;
            }
        } else {
            const QString all = decodeTextBytes(payload, col.encoding);
            int pos = 0;
            const int allLen = all.size();
            while (pos <= allLen) {
                if (col.textValues.size() >= kMaxWorksheetRows)
                    break;
                if (col.textValues.size() - beforeText >= cellCap) {
                    if (budgetExceeded)
                        *budgetExceeded = true;
                    return false;
                }
                const int nl = all.indexOf(QLatin1Char('\n'), pos);
                int lineEnd = (nl < 0) ? allLen : nl;
                if (nl >= 0 && lineEnd > pos && all.at(lineEnd - 1) == QLatin1Char('\r'))
                    --lineEnd;
                col.textValues.append(all.mid(pos, lineEnd - pos));
                if (col.rowCountHint > 0 && col.textValues.size() >= col.rowCountHint)
                    break;
                if (nl < 0)
                    break;
                pos = nl + 1;
            }
        }
        return true;
    }

    // Numeric binary formats
    col.hasNumeric = true;
    const double qnan = std::numeric_limits<double>::quiet_NaN();
    int elemSize = 8;
    switch (dt) {
    case OpjuDataType::Double:
    case OpjuDataType::Date:
    case OpjuDataType::Time:
    case OpjuDataType::DateTime:
    case OpjuDataType::TextNumeric:
    case OpjuDataType::Auto:
        elemSize = 8;
        break;
    case OpjuDataType::Float:
    case OpjuDataType::Int32:
    case OpjuDataType::UInt32:
        elemSize = 4;
        break;
    case OpjuDataType::Int16:
    case OpjuDataType::UInt16:
        elemSize = 2;
        break;
    case OpjuDataType::Int8:
    case OpjuDataType::UInt8:
        elemSize = 1;
        break;
    default:
        elemSize = 8;
        break;
    }

    const qint64 availCount64 = static_cast<qint64>(payload.size()) / elemSize;
    const qint64 hint64 = (col.rowCountHint > 0) ? static_cast<qint64>(col.rowCountHint) : availCount64;
    const qint64 remaining64 = std::max<qint64>(0, kMaxWorksheetRows - col.numericValues.size());
    const qint64 n64 = std::min({ availCount64, hint64, remaining64 });
    if (n64 > cellCap) {
        if (budgetExceeded)
            *budgetExceeded = true;
        return false;
    }
    const int n = static_cast<int>(n64);
    col.numericValues.reserve(col.numericValues.size() + n);

    for (int i = 0; i < n; ++i) {
        const qint64 p = static_cast<qint64>(i) * elemSize;
        double v = qnan;
        switch (dt) {
        case OpjuDataType::Float: {
            float fv = 0.0f;
            if (readF32LE(payload, p, fv))
                v = static_cast<double>(fv);
            break;
        }
        case OpjuDataType::Int32: {
            quint32 u = 0;
            if (readU32LE(payload, p, u))
                v = static_cast<double>(static_cast<qint32>(u));
            break;
        }
        case OpjuDataType::UInt32: {
            quint32 u = 0;
            if (readU32LE(payload, p, u))
                v = static_cast<double>(u);
            break;
        }
        case OpjuDataType::Int16: {
            quint16 u = 0;
            if (readU16LE(payload, p, u))
                v = static_cast<double>(static_cast<qint16>(u));
            break;
        }
        case OpjuDataType::UInt16: {
            quint16 u = 0;
            if (readU16LE(payload, p, u))
                v = static_cast<double>(u);
            break;
        }
        case OpjuDataType::Int8:
            v = static_cast<double>(static_cast<qint8>(payload[static_cast<int>(p)]));
            break;
        case OpjuDataType::UInt8:
            v = static_cast<double>(static_cast<quint8>(payload[static_cast<int>(p)]));
            break;
        default: {
            double dv = qnan;
            if (readF64LE(payload, p, dv))
                v = dv;
            break;
        }
        }
        col.numericValues.append(isOriginMissingDouble(v) ? qnan : v);
    }
    return true;
}

void parseInlineTextTokensIntoColumn(const QString &text, OpjuColumn &col,
                                     qint64 maxCells = kMaxWorksheetRows,
                                     bool *budgetExceeded = nullptr)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty())
        return;

    const bool hasNewline = trimmed.contains(QLatin1Char('\n'));
    const bool hasComma = trimmed.contains(QLatin1Char(','));
    const bool hasTab = trimmed.contains(QLatin1Char('\t'));

    const double qnan = std::numeric_limits<double>::quiet_NaN();
    const bool forceText = (col.dataType == OpjuDataType::Text);
    const int existingRows = forceText
            ? col.textValues.size()
            : std::max(col.numericValues.size(), col.textValues.size());
    const int rowCap = std::max(0, kMaxWorksheetRows - existingRows);
    const qint64 maxAllowed64 = std::min<qint64>(rowCap, std::max<qint64>(0, maxCells));
    if (maxAllowed64 <= 0) {
        if (maxCells < rowCap && budgetExceeded)
            *budgetExceeded = true;
        return;
    }

    qint64 count = 0;
    int numericCount = 0;
    int nonNumericCount = 0;
    bool abortedForBudget = false;
    QVector<double> nums;
    QVector<QString> strs;

    auto emitToken = [&](const QStringRef &tokRef) -> bool {
        if (count >= maxAllowed64) {
            if (maxCells < rowCap) {
                if (budgetExceeded)
                    *budgetExceeded = true;
                abortedForBudget = true;
            }
            return false;
        }
        ++count;
        const QString tok = tokRef.toString();
        strs.append(tok);
        if (forceText)
            return true;
        if (isOriginMissingNumericText(tok)) {
            nums.append(qnan);
            return true;
        }
        bool ok = false;
        const double v = tok.toDouble(&ok);
        if (ok && !isOriginMissingDouble(v)) {
            nums.append(v);
            ++numericCount;
        } else {
            nums.append(qnan);
            ++nonNumericCount;
        }
        return true;
    };

    const int n = trimmed.size();
    int pos = 0;
    if (hasNewline) {
        while (pos <= n) {
            const int nl = trimmed.indexOf(QLatin1Char('\n'), pos);
            int tokEnd = (nl < 0) ? n : nl;
            if (nl >= 0 && tokEnd > pos && trimmed.at(tokEnd - 1) == QLatin1Char('\r'))
                --tokEnd;
            if (!emitToken(trimmed.midRef(pos, tokEnd - pos).trimmed()))
                break;
            if (nl < 0)
                break;
            pos = nl + 1;
        }
    } else if (hasTab || hasComma) {
        const QLatin1Char delim = hasTab ? QLatin1Char('\t') : QLatin1Char(',');
        while (pos <= n) {
            const int sep = trimmed.indexOf(delim, pos);
            const int tokEnd = (sep < 0) ? n : sep;
            if (!emitToken(trimmed.midRef(pos, tokEnd - pos).trimmed()))
                break;
            if (sep < 0)
                break;
            pos = sep + 1;
        }
    } else {
        while (pos < n) {
            while (pos < n && trimmed.at(pos).isSpace())
                ++pos;
            if (pos >= n)
                break;
            const int start = pos;
            while (pos < n && !trimmed.at(pos).isSpace())
                ++pos;
            if (!emitToken(trimmed.midRef(start, pos - start)))
                break;
        }
    }

    if (abortedForBudget || count <= 0)
        return;

    if (forceText) {
        col.hasText = true;
        col.textValues.append(strs);
        return;
    }

    if (nonNumericCount > 0 && (col.dataType == OpjuDataType::Auto || numericCount == 0)) {
        col.hasText = true;
        col.textValues.append(strs);
    } else {
        col.hasNumeric = true;
        col.numericValues.append(nums);
    }
}

bool decodeBinaryIntoMatrix(const QByteArray &rawBytes, OpjuMatrix &mat, QString *outErr,
                            qint64 maxCells = kMaxMatrixCells, bool *budgetExceeded = nullptr)
{
    if (mat.rows < 0 || mat.cols < 0 || mat.rows > kMaxMatrixDim || mat.cols > kMaxMatrixDim) {
        if (outErr)
            *outErr = QStringLiteral("Matrix dimensions exceed supported limits.");
        return false;
    }
    if (mat.rows > 0 && mat.cols > 0 && !isValidMatrixDimensions(mat.rows, mat.cols)) {
        if (outErr)
            *outErr = QStringLiteral("Matrix cell count exceeds supported limits.");
        return false;
    }

    QByteArray payload;
    qint64 off = std::max<qint64>(0, mat.dataOffset);
    if (off > rawBytes.size()) {
        if (outErr)
            *outErr = QStringLiteral("Binary matrix offset exceeds stream length.");
        return false;
    }
    qint64 len = (mat.dataLength >= 0) ? std::min<qint64>(mat.dataLength, rawBytes.size() - off)
                                       : (rawBytes.size() - off);
    const QByteArray slice = rawBytes.mid(static_cast<int>(off), static_cast<int>(len));

    if (!maybeDecompressInnerStream(slice, mat.compressed, payload, outErr))
        return false;

    const OpjuDataType dt = (mat.dataType == OpjuDataType::Auto) ? OpjuDataType::Double : mat.dataType;
    const int elemSize = (dt == OpjuDataType::Float || dt == OpjuDataType::Int32
                          || dt == OpjuDataType::UInt32)
            ? 4
            : (dt == OpjuDataType::Int16 || dt == OpjuDataType::UInt16)
            ? 2
            : (dt == OpjuDataType::Int8 || dt == OpjuDataType::UInt8) ? 1 : 8;

    const qint64 existing = static_cast<qint64>(mat.values.size());
    const qint64 remainingBudget = kMaxMatrixCells - existing;
    if (remainingBudget <= 0)
        return true;

    const qint64 avail = static_cast<qint64>(payload.size()) / elemSize;
    const bool hasExplicitDims = (mat.rows > 0 && mat.cols > 0);
    const qint64 expected = hasExplicitDims
            ? (static_cast<qint64>(mat.rows) * static_cast<qint64>(mat.cols))
            : avail;
    const qint64 remainingExpected = hasExplicitDims ? (expected - existing) : avail;
    if (remainingExpected <= 0)
        return true;
    const qint64 count64 = std::min({ avail, remainingExpected, remainingBudget });
    if (count64 <= 0)
        return true;
    if (count64 > std::max<qint64>(0, maxCells)) {
        if (budgetExceeded)
            *budgetExceeded = true;
        return false;
    }
    const int count = static_cast<int>(count64);
    mat.values.reserve(static_cast<int>(existing + count64));

    for (int i = 0; i < count; ++i) {
        const qint64 p = static_cast<qint64>(i) * elemSize;
        double v = 0.0;
        switch (dt) {
        case OpjuDataType::Float: {
            float fv = 0.0f;
            if (readF32LE(payload, p, fv))
                v = static_cast<double>(fv);
            break;
        }
        case OpjuDataType::Int32: {
            quint32 u = 0;
            if (readU32LE(payload, p, u))
                v = static_cast<double>(static_cast<qint32>(u));
            break;
        }
        case OpjuDataType::UInt32: {
            quint32 u = 0;
            if (readU32LE(payload, p, u))
                v = static_cast<double>(u);
            break;
        }
        case OpjuDataType::Int16: {
            quint16 u = 0;
            if (readU16LE(payload, p, u))
                v = static_cast<double>(static_cast<qint16>(u));
            break;
        }
        case OpjuDataType::UInt16: {
            quint16 u = 0;
            if (readU16LE(payload, p, u))
                v = static_cast<double>(u);
            break;
        }
        case OpjuDataType::Int8:
            v = static_cast<double>(static_cast<qint8>(payload[static_cast<int>(p)]));
            break;
        case OpjuDataType::UInt8:
            v = static_cast<double>(static_cast<quint8>(payload[static_cast<int>(p)]));
            break;
        default:
            readF64LE(payload, p, v);
            break;
        }
        mat.values.append(isOriginMissingDouble(v) ? std::numeric_limits<double>::quiet_NaN() : v);
    }
    return true;
}

// ---------------------------------------------------------------------------
// XML Parser for OriginProj / *.xml inside the ZIP archive
// ---------------------------------------------------------------------------
class OpjuXmlParser
{
public:
    OpjuXmlParser(const ZipArchive &zip, OpjuProject &proj)
        : d_zip(zip), d_proj(proj)
    {
    }

    bool parseArchive(QString *outErr)
    {
        // 1. Identify candidate root XML entries
        static const QStringList kRootCandidates = {
            QStringLiteral("OriginProj.xml"),
            QStringLiteral("OriginProj"),
            QStringLiteral("Project.xml"),
            QStringLiteral("OriginProject.xml"),
            QStringLiteral("project.xml"),
            QStringLiteral("manifest.xml")
        };

        int rootIdx = -1;
        for (const QString &cand : kRootCandidates) {
            rootIdx = d_zip.findEntry(cand);
            if (rootIdx >= 0)
                break;
        }

        if (rootIdx >= 0) {
            if (!parseXmlEntry(rootIdx, QString(), outErr))
                return false;
        }

        // 2. Parse any remaining unparsed XML entries in deterministic order
        for (int i = 0; i < d_zip.entries().size(); ++i) {
            if (d_parsedEntries.contains(i))
                continue;
            const QString lower = d_zip.entries()[i].name.toLower();
            if (lower.endsWith(QLatin1String(".xml")) || lower == QLatin1String("originproj")) {
                QString subErr;
                if (!parseXmlEntry(i, QString(), &subErr)) {
                    if (d_cellBudgetExceeded) {
                        if (outErr)
                            *outErr = subErr;
                        return false;
                    }
                    // Only fail overall if no root XML was parsed and this was our only XML
                    if (rootIdx < 0 && d_parsedXmlCount == 0) {
                        if (outErr)
                            *outErr = subErr;
                        return false;
                    }
                }
            }
        }

        if (d_parsedXmlCount == 0) {
            if (outErr)
                *outErr = QStringLiteral(
                        "Invalid .opju archive: no Origin XML project metadata found inside ZIP.");
            return false;
        }

        // 3. Resolve external binary/text streams referenced by columns, matrices, notes
        return resolveExternalStreams(outErr);
    }

    bool cellBudgetExceeded() const { return d_cellBudgetExceeded; }

private:
    bool setOverBudget(QString *outErr) const
    {
        if (outErr)
            *outErr = QObject::tr("The .opju file holds more than %1 data cells and cannot "
                                  "be imported.")
                              .arg(g_opjuParseCellBudget);
        return false;
    }

    bool consumeCellBudget(qint64 count)
    {
        if (d_cellBudgetExceeded)
            return false;
        if (count < 0 || count > d_cellsLeft) {
            d_cellsLeft = -1;
            d_cellBudgetExceeded = true;
            return false;
        }
        d_cellsLeft -= count;
        return true;
    }

    bool parseXmlEntry(int entryIdx, const QString &folderContext, QString *outErr)
    {
        if (d_cellBudgetExceeded)
            return setOverBudget(outErr);
        if (d_parsedEntries.contains(entryIdx))
            return true;
        d_parsedEntries.insert(entryIdx);

        QByteArray raw;
        if (!d_zip.extract(entryIdx, raw, outErr))
            return false;

        QByteArray xmlBytes;
        if (!maybeDecompressInnerStream(raw, false, xmlBytes, outErr))
            return false;

        const QString entryName = d_zip.entries()[entryIdx].name;
        const int slashPos = entryName.lastIndexOf(QLatin1Char('/'));
        const QString baseDir = (slashPos >= 0) ? entryName.left(slashPos) : QString();

        const QString xmlText = decodeTextBytes(xmlBytes);
        QXmlStreamReader xr(xmlText);

        bool sawStartElement = false;
        while (!xr.atEnd() && !d_cellBudgetExceeded) {
            xr.readNext();
            if (xr.isStartElement()) {
                sawStartElement = true;
                handleTopElement(xr, baseDir, folderContext);
            }
        }
        if (d_cellBudgetExceeded)
            return setOverBudget(outErr);

        if (xr.hasError()) {
            if (outErr)
                *outErr = QStringLiteral("XML parse error in '%1' (line %2): %3")
                                  .arg(entryName)
                                  .arg(xr.lineNumber())
                                  .arg(xr.errorString());
            return false;
        }
        if (!sawStartElement) {
            if (outErr)
                *outErr = QStringLiteral("Empty XML document in '%1'.").arg(entryName);
            return false;
        }

        ++d_parsedXmlCount;
        return true;
    }

    void handleTopElement(QXmlStreamReader &xr, const QString &baseDir,
                          const QString &folderContext)
    {
        const QString tag = xr.name().toString().toLower();
        if (tag == QLatin1String("originproject") || tag == QLatin1String("originproj")
            || tag == QLatin1String("project") || tag == QLatin1String("originstorage")) {
            const QString rootName = attrCI(xr.attributes(), { "name", "rootName", "title" });
            if (!rootName.isEmpty() && d_proj.rootFolderName.isEmpty())
                d_proj.rootFolderName = rootName;
            parseContainerChildren(xr, baseDir, folderContext, nullptr);
        } else if (tag == QLatin1String("folder") || tag == QLatin1String("projectfolder")) {
            OpjuFolderNode fn = parseFolderElement(xr, baseDir, folderContext);
            if (!fn.name.isEmpty())
                d_proj.rootSubfolders.append(fn);
        } else if (tag == QLatin1String("workbook") || tag == QLatin1String("spreadsheet")
                   || tag == QLatin1String("table") || tag == QLatin1String("worksheet")
                   || tag == QLatin1String("sheet")) {
            parseWorkbookOrSheet(xr, baseDir, folderContext, QString());
        } else if (tag == QLatin1String("matrix") || tag == QLatin1String("matrixbook")
                   || tag == QLatin1String("matrixsheet")) {
            parseMatrixElement(xr, baseDir, folderContext);
        } else if (tag == QLatin1String("note") || tag == QLatin1String("notes")
                   || tag == QLatin1String("textwindow")) {
            parseNoteElement(xr, baseDir, folderContext);
        } else if (tag == QLatin1String("graph") || tag == QLatin1String("graphpage")
                   || tag == QLatin1String("multilayer") || tag == QLatin1String("plotpage")) {
            parseGraphElement(xr, baseDir, folderContext);
        } else {
            // Walk children in case of wrapper tags (e.g. <Workbooks>, <Graphs>, <Pages>)
            parseContainerChildren(xr, baseDir, folderContext, nullptr);
        }
    }

    void parseContainerChildren(QXmlStreamReader &xr, const QString &baseDir,
                                const QString &folderPath, OpjuFolderNode *currentFolder)
    {
        OpjuXmlDepthGuard depthGuard;
        if (!depthGuard.ok) {
            xr.skipCurrentElement();
            return;
        }
        while (!xr.atEnd() && !d_cellBudgetExceeded) {
            const QXmlStreamReader::TokenType tok = xr.readNext();
            if (tok == QXmlStreamReader::EndElement)
                break;
            if (tok != QXmlStreamReader::StartElement)
                continue;

            const QString tag = xr.name().toString().toLower();
            const QXmlStreamAttributes attrs = xr.attributes();

            // External XML file reference inside project tree
            const QString extRef = attrCI(attrs, { "src", "href", "file", "xml", "path" });
            if (!extRef.isEmpty() && extRef.toLower().endsWith(QLatin1String(".xml"))
                && tag != QLatin1String("column") && tag != QLatin1String("data")) {
                const int idx = d_zip.findEntry(extRef, baseDir);
                if (idx >= 0) {
                    QString ignored;
                    parseXmlEntry(idx, folderPath, &ignored);
                }
                xr.skipCurrentElement();
                continue;
            }

            if (tag == QLatin1String("folder") || tag == QLatin1String("projectfolder")
                || tag == QLatin1String("dir")) {
                OpjuFolderNode child = parseFolderElement(xr, baseDir, folderPath);
                if (!child.name.isEmpty()) {
                    if (currentFolder)
                        currentFolder->children.append(child);
                    else
                        d_proj.rootSubfolders.append(child);
                }
            } else if (tag == QLatin1String("workbook") || tag == QLatin1String("spreadsheet")
                       || tag == QLatin1String("table") || tag == QLatin1String("worksheet")
                       || tag == QLatin1String("sheet")) {
                const int before = d_proj.worksheets.size();
                parseWorkbookOrSheet(xr, baseDir, folderPath, QString());
                if (currentFolder) {
                    for (int i = before; i < d_proj.worksheets.size(); ++i) {
                        currentFolder->windowRefs.append(
                                qMakePair(QStringLiteral("Table"), d_proj.worksheets[i].resolvedName));
                    }
                }
            } else if (tag == QLatin1String("matrix") || tag == QLatin1String("matrixbook")
                       || tag == QLatin1String("matrixsheet")) {
                const int before = d_proj.matrices.size();
                parseMatrixElement(xr, baseDir, folderPath);
                if (currentFolder) {
                    for (int i = before; i < d_proj.matrices.size(); ++i) {
                        currentFolder->windowRefs.append(
                                qMakePair(QStringLiteral("Matrix"), d_proj.matrices[i].name));
                    }
                }
            } else if (tag == QLatin1String("note") || tag == QLatin1String("textwindow")) {
                const int before = d_proj.notes.size();
                parseNoteElement(xr, baseDir, folderPath);
                if (currentFolder) {
                    for (int i = before; i < d_proj.notes.size(); ++i) {
                        currentFolder->windowRefs.append(
                                qMakePair(QStringLiteral("Note"), d_proj.notes[i].name));
                    }
                }
            } else if (tag == QLatin1String("graph") || tag == QLatin1String("graphpage")
                       || tag == QLatin1String("multilayer") || tag == QLatin1String("plotpage")) {
                const int before = d_proj.graphs.size();
                parseGraphElement(xr, baseDir, folderPath);
                if (currentFolder) {
                    for (int i = before; i < d_proj.graphs.size(); ++i) {
                        currentFolder->windowRefs.append(
                                qMakePair(QStringLiteral("MultiLayer"), d_proj.graphs[i].name));
                    }
                }
            } else if (tag == QLatin1String("window") || tag == QLatin1String("page")
                       || tag == QLatin1String("item")) {
                const QString wType = attrCI(attrs, { "type", "kind", "class" }).toLower();
                const QString wName = attrCI(attrs, { "name", "id", "ref" });
                if (currentFolder && !wName.isEmpty()) {
                    QString scidavisType = QStringLiteral("Table");
                    if (wType.contains(QLatin1String("matrix")))
                        scidavisType = QStringLiteral("Matrix");
                    else if (wType.contains(QLatin1String("graph"))
                             || wType.contains(QLatin1String("plot"))
                             || wType.contains(QLatin1String("multilayer")))
                        scidavisType = QStringLiteral("MultiLayer");
                    else if (wType.contains(QLatin1String("note")))
                        scidavisType = QStringLiteral("Note");
                    currentFolder->windowRefs.append(qMakePair(scidavisType, wName));
                }
                xr.skipCurrentElement();
            } else if (tag == QLatin1String("workbooks") || tag == QLatin1String("tables")
                       || tag == QLatin1String("spreadsheets") || tag == QLatin1String("matrices")
                       || tag == QLatin1String("graphs") || tag == QLatin1String("notes")
                       || tag == QLatin1String("folders") || tag == QLatin1String("pages")
                       || tag == QLatin1String("projecttree") || tag == QLatin1String("tree")) {
                parseContainerChildren(xr, baseDir, folderPath, currentFolder);
            } else {
                xr.skipCurrentElement();
            }
        }
    }

    OpjuFolderNode parseFolderElement(QXmlStreamReader &xr, const QString &baseDir,
                                      const QString &parentPath)
    {
        OpjuFolderNode node;
        OpjuXmlDepthGuard depthGuard;
        if (!depthGuard.ok) {
            xr.skipCurrentElement();
            return node;
        }
        node.name = attrCI(xr.attributes(), { "name", "title", "id" }).trimmed();
        if (node.name.isEmpty())
            node.name = QStringLiteral("Folder");
        node.fullPath = parentPath.isEmpty() ? (QLatin1Char('/') + node.name)
                                             : (parentPath + QLatin1Char('/') + node.name);
        parseContainerChildren(xr, baseDir, node.fullPath, &node);
        return node;
    }

    void parseWorkbookOrSheet(QXmlStreamReader &xr, const QString &baseDir,
                              const QString &folderPath, const QString &parentBookName)
    {
        OpjuXmlDepthGuard depthGuard;
        if (!depthGuard.ok) {
            xr.skipCurrentElement();
            return;
        }
        const QString tag = xr.name().toString().toLower();
        const QXmlStreamAttributes attrs = xr.attributes();
        const QString elemName = attrCI(attrs, { "name", "shortName", "id" }).trimmed();
        const QString label = attrCI(attrs, { "label", "longName", "title" }).trimmed();
        const bool hidden = parseBoolAttr(attrCI(attrs, { "hidden" }), false);
        const QString attrFolder = attrCI(attrs, { "folder", "folderPath" }).trimmed();
        const QString effFolder = attrFolder.isEmpty() ? folderPath : attrFolder;

        const bool isWorkbookTag = (tag == QLatin1String("workbook"));
        const QString bookName = !parentBookName.isEmpty()
                ? parentBookName
                : (!elemName.isEmpty() ? elemName
                                       : QStringLiteral("Book%1").arg(d_proj.worksheets.size() + 1));

        OpjuWorksheet directSheet;
        directSheet.workbookName = bookName;
        directSheet.sheetName = isWorkbookTag ? QStringLiteral("Sheet1")
                                              : (!elemName.isEmpty() ? elemName : QStringLiteral("Sheet1"));
        directSheet.label = label;
        directSheet.folderPath = effFolder;
        directSheet.hidden = hidden;

        int childSheetsAdded = 0;
        const int startIdx = d_proj.worksheets.size();

        while (!xr.atEnd() && !d_cellBudgetExceeded) {
            const QXmlStreamReader::TokenType tok = xr.readNext();
            if (tok == QXmlStreamReader::EndElement)
                break;
            if (tok != QXmlStreamReader::StartElement)
                continue;

            const QString ctag = xr.name().toString().toLower();
            if (ctag == QLatin1String("worksheet") || ctag == QLatin1String("sheet")) {
                parseWorkbookOrSheet(xr, baseDir, effFolder, bookName);
                ++childSheetsAdded;
            } else if (ctag == QLatin1String("column") || ctag == QLatin1String("col")) {
                if (directSheet.columns.size() < kMaxWorksheetCols) {
                    OpjuColumn col = parseColumnElement(xr, baseDir, directSheet.columns.size());
                    directSheet.columns.append(col);
                } else {
                    xr.skipCurrentElement();
                }
            } else if (ctag == QLatin1String("columns")) {
                while (!xr.atEnd() && !d_cellBudgetExceeded) {
                    const auto t2 = xr.readNext();
                    if (t2 == QXmlStreamReader::EndElement)
                        break;
                    if (t2 == QXmlStreamReader::StartElement) {
                        const QString t2Name = xr.name().toString().toLower();
                        if ((t2Name == QLatin1String("column") || t2Name == QLatin1String("col"))
                            && directSheet.columns.size() < kMaxWorksheetCols) {
                            directSheet.columns.append(
                                    parseColumnElement(xr, baseDir, directSheet.columns.size()));
                        } else {
                            xr.skipCurrentElement();
                        }
                    }
                }
            } else if (ctag == QLatin1String("rows") || ctag == QLatin1String("data")) {
                parseRowOrientedData(xr, directSheet);
            } else if (ctag == QLatin1String("label") || ctag == QLatin1String("longname")) {
                directSheet.label = xr.readElementText().trimmed();
            } else {
                xr.skipCurrentElement();
            }
        }

        if (childSheetsAdded > 0) {
            // Assign resolved names for multi-sheet workbooks
            for (int i = startIdx; i < d_proj.worksheets.size(); ++i) {
                OpjuWorksheet &ws = d_proj.worksheets[i];
                if (ws.label.isEmpty())
                    ws.label = label;
                if (i == startIdx && childSheetsAdded == 1) {
                    ws.resolvedName = ws.workbookName;
                } else {
                    const QString sn = ws.sheetName.isEmpty()
                            ? QStringLiteral("Sheet%1").arg(i - startIdx + 1)
                            : ws.sheetName;
                    ws.resolvedName = (i == startIdx)
                            ? ws.workbookName
                            : QStringLiteral("%1@%2").arg(ws.workbookName, sn);
                }
            }
        } else if (!directSheet.columns.isEmpty()) {
            directSheet.resolvedName = parentBookName.isEmpty()
                    ? directSheet.workbookName
                    : QStringLiteral("%1@%2").arg(parentBookName, directSheet.sheetName);
            d_proj.worksheets.append(directSheet);
        }
    }

    OpjuColumn parseColumnElement(QXmlStreamReader &xr, const QString &baseDir, int colIndex)
    {
        OpjuColumn col;
        col.baseDir = baseDir;
        const QXmlStreamAttributes attrs = xr.attributes();

        col.shortName = attrCI(attrs, { "name", "shortName", "id" }).trimmed();
        col.longName = attrCI(attrs, { "longName", "label", "title" }).trimmed();
        col.units = attrCI(attrs, { "units", "unit" }).trimmed();
        col.comment = attrCI(attrs, { "comment", "comments", "description" }).trimmed();
        col.formula = attrCI(attrs, { "formula", "command" }).trimmed();
        col.designation = parsePlotDesignation(
                attrCI(attrs, { "designation", "plotDesignation", "type", "role" }), colIndex);
        col.dataType = parseDataType(
                attrCI(attrs, { "dataType", "valueType", "binaryType", "storageType", "format" }));
        if (col.dataType == OpjuDataType::Auto) {
            const QString typeAttr = attrCI(attrs, { "type" }).trimmed().toLower();
            if (typeAttr == QLatin1String("date") || typeAttr == QLatin1String("time")
                || typeAttr == QLatin1String("datetime") || typeAttr == QLatin1String("text")
                || typeAttr == QLatin1String("string") || typeAttr == QLatin1String("str")) {
                col.dataType = parseDataType(typeAttr);
            }
        }
        col.dataRef = attrCI(attrs, { "dataFile", "dataRef", "stream", "src", "file", "binary" })
                              .trimmed();
        col.encoding = attrCI(attrs, { "encoding", "charset" }).trimmed();
        col.stringFormat = attrCI(attrs, { "stringFormat", "strFormat" }).trimmed();

        const QString offStr = attrCI(attrs, { "offset", "dataOffset" });
        if (!offStr.isEmpty())
            col.dataOffset = offStr.toLongLong();
        const QString lenStr = attrCI(attrs, { "length", "size", "dataLength", "byteLength" });
        if (!lenStr.isEmpty())
            col.dataLength = lenStr.toLongLong();
        const QString rowsStr = attrCI(attrs, { "rows", "rowCount", "count" });
        if (!rowsStr.isEmpty())
            col.rowCountHint = rowsStr.toInt();
        const QString strideStr = attrCI(attrs, { "stride", "recordSize", "itemSize" });
        if (!strideStr.isEmpty())
            col.stringStride = strideStr.toInt();
        const QString widthStr = attrCI(attrs, { "width" });
        if (!widthStr.isEmpty()) {
            const int w = widthStr.toInt();
            col.widthPixels = (w > 0 && w <= 40) ? (w * 10) : w;
        }
        const QString decStr = attrCI(attrs, { "decimalPlaces", "decimals", "precision" });
        if (!decStr.isEmpty())
            col.decimalPlaces = decStr.toInt();

        const QString compStr = attrCI(attrs, { "compressed", "compression" }).trimmed().toLower();
        if (compStr == QLatin1String("zlib") || compStr == QLatin1String("gzip")
            || compStr == QLatin1String("deflate") || parseBoolAttr(compStr, false)) {
            col.compressed = true;
        }

        while (!xr.atEnd() && !d_cellBudgetExceeded) {
            const QXmlStreamReader::TokenType tok = xr.readNext();
            if (tok == QXmlStreamReader::EndElement)
                break;
            if (tok != QXmlStreamReader::StartElement)
                continue;

            const QString ctag = xr.name().toString().toLower();
            const QXmlStreamAttributes cattrs = xr.attributes();
            if (ctag == QLatin1String("shortname") || ctag == QLatin1String("name")) {
                col.shortName = xr.readElementText().trimmed();
            } else if (ctag == QLatin1String("longname") || ctag == QLatin1String("label")) {
                col.longName = xr.readElementText().trimmed();
            } else if (ctag == QLatin1String("units") || ctag == QLatin1String("unit")) {
                col.units = xr.readElementText().trimmed();
            } else if (ctag == QLatin1String("comment") || ctag == QLatin1String("comments")) {
                col.comment = xr.readElementText().trimmed();
            } else if (ctag == QLatin1String("formula") || ctag == QLatin1String("command")) {
                col.formula = xr.readElementText().trimmed();
            } else if (ctag == QLatin1String("designation")
                       || ctag == QLatin1String("plotdesignation")) {
                col.designation = parsePlotDesignation(xr.readElementText(), colIndex);
            } else if (ctag == QLatin1String("data") || ctag == QLatin1String("values")) {
                parseColumnDataElement(xr, col);
            } else if (ctag == QLatin1String("cell") || ctag == QLatin1String("v")
                       || ctag == QLatin1String("value") || ctag == QLatin1String("item")) {
                const QString cellTxt = xr.readElementText();
                appendSingleCell(col, cellTxt);
            } else {
                xr.skipCurrentElement();
            }
        }

        if (col.shortName.isEmpty()) {
            // Default Origin column naming: A, B, C, ..., Z, AA, AB, ...
            int n = colIndex;
            QString s;
            do {
                s.prepend(QChar('A' + (n % 26)));
                n = n / 26 - 1;
            } while (n >= 0);
            col.shortName = s;
        }
        return col;
    }

    void appendSingleCell(OpjuColumn &col, const QString &rawText)
    {
        if (d_cellBudgetExceeded)
            return;
        if (col.textValues.size() >= kMaxWorksheetRows
            || col.numericValues.size() >= kMaxWorksheetRows)
            return;
        if (!consumeCellBudget(1))
            return;
        const double qnan = std::numeric_limits<double>::quiet_NaN();
        if (col.dataType == OpjuDataType::Text) {
            col.hasText = true;
            col.textValues.append(rawText);
            return;
        }
        const QString t = rawText.trimmed();
        if (isOriginMissingNumericText(t)) {
            if (col.hasText) {
                col.textValues.append(QString());
            } else {
                col.hasNumeric = true;
                col.numericValues.append(qnan);
            }
            return;
        }
        bool ok = false;
        const double v = t.toDouble(&ok);
        if (ok && !isOriginMissingDouble(v) && !col.hasText) {
            col.hasNumeric = true;
            col.numericValues.append(v);
        } else {
            // Promote previously collected numeric values to text if mixed
            if (!col.hasText && !col.numericValues.isEmpty()) {
                for (double prev : col.numericValues) {
                    col.textValues.append(std::isfinite(prev) ? QString::number(prev, 'g', 15)
                                                              : QString());
                }
                col.numericValues.clear();
                col.hasNumeric = false;
            }
            col.hasText = true;
            col.textValues.append(rawText);
        }
    }

    void parseColumnDataElement(QXmlStreamReader &xr, OpjuColumn &col)
    {
        const QXmlStreamAttributes attrs = xr.attributes();
        const QString ref = attrCI(attrs, { "src", "file", "dataFile", "stream", "ref" }).trimmed();
        if (!ref.isEmpty())
            col.dataRef = ref;
        const QString dt = attrCI(attrs, { "dataType", "type", "binaryType", "format" });
        if (!dt.isEmpty() && col.dataType == OpjuDataType::Auto)
            col.dataType = parseDataType(dt);
        const QString offStr = attrCI(attrs, { "offset" });
        if (!offStr.isEmpty())
            col.dataOffset = offStr.toLongLong();
        const QString lenStr = attrCI(attrs, { "length", "size", "byteLength" });
        if (!lenStr.isEmpty())
            col.dataLength = lenStr.toLongLong();
        const QString rowsStr = attrCI(attrs, { "rows", "count" });
        if (!rowsStr.isEmpty())
            col.rowCountHint = rowsStr.toInt();
        const QString compStr = attrCI(attrs, { "compressed", "compression" }).trimmed().toLower();
        if (compStr == QLatin1String("zlib") || compStr == QLatin1String("gzip")
            || compStr == QLatin1String("deflate") || parseBoolAttr(compStr, false)) {
            col.compressed = true;
        }
        const QString enc = attrCI(attrs, { "encoding" }).trimmed().toLower();
        if (!enc.isEmpty() && enc != QLatin1String("base64"))
            col.encoding = enc;

        QString collectedText;
        bool hadChildCells = false;
        while (!xr.atEnd() && !d_cellBudgetExceeded) {
            const auto tok = xr.readNext();
            if (tok == QXmlStreamReader::EndElement)
                break;
            if (tok == QXmlStreamReader::Characters) {
                collectedText.append(xr.text().toString());
            } else if (tok == QXmlStreamReader::StartElement) {
                const QString ctag = xr.name().toString().toLower();
                if (ctag == QLatin1String("cell") || ctag == QLatin1String("v")
                    || ctag == QLatin1String("value") || ctag == QLatin1String("row")
                    || ctag == QLatin1String("item")) {
                    hadChildCells = true;
                    appendSingleCell(col, xr.readElementText());
                } else {
                    xr.skipCurrentElement();
                }
            }
        }
        if (d_cellBudgetExceeded)
            return;

        if (!hadChildCells && !collectedText.trimmed().isEmpty()) {
            if (enc == QLatin1String("base64")) {
                col.inlineBinary = QByteArray::fromBase64(collectedText.toLatin1());
            } else {
                const qint64 before = col.numericValues.size() + col.textValues.size();
                bool hitBudget = false;
                parseInlineTextTokensIntoColumn(collectedText, col,
                                                std::max<qint64>(0, d_cellsLeft), &hitBudget);
                const qint64 added = std::max<qint64>(
                        0, col.numericValues.size() + col.textValues.size() - before);
                if (hitBudget || !consumeCellBudget(added)) {
                    d_cellsLeft = -1;
                    d_cellBudgetExceeded = true;
                }
            }
        }
    }

    void parseRowOrientedData(QXmlStreamReader &xr, OpjuWorksheet &ws)
    {
        while (!xr.atEnd() && !d_cellBudgetExceeded) {
            const auto tok = xr.readNext();
            if (tok == QXmlStreamReader::EndElement)
                break;
            if (tok != QXmlStreamReader::StartElement)
                continue;
            const QString tag = xr.name().toString().toLower();
            if (tag == QLatin1String("row") || tag == QLatin1String("r")) {
                int cIdx = 0;
                while (!xr.atEnd() && !d_cellBudgetExceeded) {
                    const auto t2 = xr.readNext();
                    if (t2 == QXmlStreamReader::EndElement)
                        break;
                    if (t2 != QXmlStreamReader::StartElement)
                        continue;
                    const QString ctag = xr.name().toString().toLower();
                    if (ctag == QLatin1String("cell") || ctag == QLatin1String("c")
                        || ctag == QLatin1String("v")) {
                        const QString idxAttr = attrCI(xr.attributes(), { "col", "index" });
                        bool colValid = true;
                        if (!idxAttr.isEmpty()) {
                            bool ok = false;
                            const qint64 parsed = idxAttr.toLongLong(&ok);
                            if (ok && parsed >= 0 && parsed < kMaxWorksheetCols)
                                cIdx = static_cast<int>(parsed);
                            else
                                colValid = false;
                        }
                        const QString cellTxt = xr.readElementText();
                        if (!colValid || cIdx < 0 || cIdx >= kMaxWorksheetCols)
                            continue;
                        while (ws.columns.size() <= cIdx) {
                            OpjuColumn nc;
                            int n = ws.columns.size();
                            QString s;
                            do {
                                s.prepend(QChar('A' + (n % 26)));
                                n = n / 26 - 1;
                            } while (n >= 0);
                            nc.shortName = s;
                            nc.designation = (ws.columns.isEmpty()) ? SciDAVis::X : SciDAVis::Y;
                            ws.columns.append(nc);
                        }
                        appendSingleCell(ws.columns[cIdx], cellTxt);
                        ++cIdx;
                    } else {
                        xr.skipCurrentElement();
                    }
                }
            } else {
                xr.skipCurrentElement();
            }
        }
    }

    void parseMatrixElement(QXmlStreamReader &xr, const QString &baseDir,
                            const QString &folderPath)
    {
        OpjuXmlDepthGuard depthGuard;
        if (!depthGuard.ok) {
            xr.skipCurrentElement();
            return;
        }
        OpjuMatrix mat;
        mat.baseDir = baseDir;
        const QXmlStreamAttributes attrs = xr.attributes();
        mat.name = attrCI(attrs, { "name", "shortName", "id" }).trimmed();
        if (mat.name.isEmpty())
            mat.name = QStringLiteral("MBook%1").arg(d_proj.matrices.size() + 1);
        mat.label = attrCI(attrs, { "label", "longName", "title" }).trimmed();
        const QString attrFolder = attrCI(attrs, { "folder", "folderPath" }).trimmed();
        mat.folderPath = attrFolder.isEmpty() ? folderPath : attrFolder;
        mat.formula = attrCI(attrs, { "formula", "command" }).trimmed();
        mat.hidden = parseBoolAttr(attrCI(attrs, { "hidden" }), false);

        bool invalidDims = false;
        const QString rowsStr = attrCI(attrs, { "rows", "rowCount" }).trimmed();
        const QString colsStr = attrCI(attrs, { "cols", "colCount", "columns" }).trimmed();
        if (!rowsStr.isEmpty()) {
            bool ok = false;
            const qint64 r = rowsStr.toLongLong(&ok);
            if (!ok || r <= 0 || r > kMaxMatrixDim)
                invalidDims = true;
            else
                mat.rows = static_cast<int>(r);
        }
        if (!colsStr.isEmpty()) {
            bool ok = false;
            const qint64 c = colsStr.toLongLong(&ok);
            if (!ok || c <= 0 || c > kMaxMatrixDim)
                invalidDims = true;
            else
                mat.cols = static_cast<int>(c);
        }
        if (!invalidDims && mat.rows > 0 && mat.cols > 0
            && !isValidMatrixDimensions(mat.rows, mat.cols)) {
            invalidDims = true;
        }

        mat.dataType = parseDataType(attrCI(attrs, { "dataType", "valueType", "binaryType" }));
        mat.dataRef = attrCI(attrs, { "dataFile", "dataRef", "stream", "src", "file" }).trimmed();

        const QString offStr = attrCI(attrs, { "offset" });
        if (!offStr.isEmpty())
            mat.dataOffset = offStr.toLongLong();
        const QString lenStr = attrCI(attrs, { "length", "size" });
        if (!lenStr.isEmpty())
            mat.dataLength = lenStr.toLongLong();
        const QString compStr = attrCI(attrs, { "compressed", "compression" }).trimmed().toLower();
        if (compStr == QLatin1String("zlib") || compStr == QLatin1String("gzip")
            || parseBoolAttr(compStr, false))
            mat.compressed = true;

        const QString xMinS = attrCI(attrs, { "xMin", "xStart", "x1" });
        const QString xMaxS = attrCI(attrs, { "xMax", "xEnd", "x2" });
        const QString yMinS = attrCI(attrs, { "yMin", "yStart", "y1" });
        const QString yMaxS = attrCI(attrs, { "yMax", "yEnd", "y2" });
        if (!xMinS.isEmpty() && !xMaxS.isEmpty() && !yMinS.isEmpty() && !yMaxS.isEmpty()) {
            mat.xStart = xMinS.toDouble();
            mat.xEnd = xMaxS.toDouble();
            mat.yStart = yMinS.toDouble();
            mat.yEnd = yMaxS.toDouble();
            mat.hasCoords = true;
        }

        int parsedRowCount = 0;
        int parsedMaxCols = 0;

        while (!xr.atEnd() && !d_cellBudgetExceeded) {
            const auto tok = xr.readNext();
            if (tok == QXmlStreamReader::EndElement)
                break;
            if (tok != QXmlStreamReader::StartElement)
                continue;
            const QString ctag = xr.name().toString().toLower();
            const QXmlStreamAttributes cattrs = xr.attributes();
            if (ctag == QLatin1String("matrixsheet") || ctag == QLatin1String("sheet")) {
                parseMatrixElement(xr, baseDir, mat.folderPath);
            } else if (invalidDims) {
                xr.skipCurrentElement();
            } else if (ctag == QLatin1String("formula") || ctag == QLatin1String("command")) {
                mat.formula = xr.readElementText().trimmed();
            } else if (ctag == QLatin1String("data") || ctag == QLatin1String("values")) {
                const QString ref = attrCI(cattrs, { "src", "file", "dataFile", "stream" }).trimmed();
                if (!ref.isEmpty())
                    mat.dataRef = ref;
                const QString dt = attrCI(cattrs, { "dataType", "type" });
                if (!dt.isEmpty())
                    mat.dataType = parseDataType(dt);
                const QString enc = attrCI(cattrs, { "encoding" }).trimmed().toLower();
                const QString txt = xr.readElementText().trimmed();
                if (!txt.isEmpty()) {
                    if (enc == QLatin1String("base64")) {
                        const qint64 maxExpected = (mat.rows > 0 && mat.cols > 0)
                                ? std::min(static_cast<qint64>(mat.rows)
                                                   * static_cast<qint64>(mat.cols),
                                           kMaxMatrixCells)
                                : kMaxMatrixCells;
                        if (static_cast<qint64>(mat.values.size()) >= maxExpected)
                            continue;
                        const qint64 before = mat.values.size();
                        bool hitBudget = false;
                        QString ignored;
                        if (!decodeBinaryIntoMatrix(QByteArray::fromBase64(txt.toLatin1()), mat,
                                                    &ignored, std::max<qint64>(0, d_cellsLeft),
                                                    &hitBudget)) {
                            if (hitBudget) {
                                d_cellsLeft = -1;
                                d_cellBudgetExceeded = true;
                                return;
                            }
                            invalidDims = true;
                            mat.values.clear();
                        } else if (!consumeCellBudget(
                                           std::max<qint64>(0, mat.values.size() - before))) {
                            return;
                        }
                    } else {
                        auto isMatrixSep = [](QChar ch) -> bool {
                            return ch == QLatin1Char(',') || ch.isSpace();
                        };
                        const int txtLen = txt.size();
                        int linePos = 0;
                        while (linePos < txtLen && !invalidDims) {
                            const int nl = txt.indexOf(QLatin1Char('\n'), linePos);
                            int lineEnd = (nl < 0) ? txtLen : nl;
                            if (nl >= 0 && lineEnd > linePos
                                && txt.at(lineEnd - 1) == QLatin1Char('\r')) {
                                --lineEnd;
                            }
                            int p = linePos;
                            int colsInRow = 0;
                            while (p < lineEnd) {
                                while (p < lineEnd && isMatrixSep(txt.at(p)))
                                    ++p;
                                if (p >= lineEnd)
                                    break;
                                const int tokStart = p;
                                while (p < lineEnd && !isMatrixSep(txt.at(p)))
                                    ++p;
                                if (colsInRow == 0 && parsedRowCount >= kMaxMatrixDim) {
                                    invalidDims = true;
                                    mat.values.clear();
                                    break;
                                }
                                if (colsInRow >= kMaxMatrixDim
                                    || static_cast<qint64>(mat.values.size()) >= kMaxMatrixCells) {
                                    invalidDims = true;
                                    mat.values.clear();
                                    break;
                                }
                                if (!consumeCellBudget(1)) {
                                    invalidDims = true;
                                    mat.values.clear();
                                    return;
                                }
                                if (colsInRow == 0)
                                    ++parsedRowCount;
                                bool ok = false;
                                const double v =
                                        txt.midRef(tokStart, p - tokStart).toDouble(&ok);
                                mat.values.append((ok && !isOriginMissingDouble(v))
                                                   ? v
                                                   : std::numeric_limits<double>::quiet_NaN());
                                ++colsInRow;
                            }
                            if (invalidDims)
                                break;
                            if (colsInRow > 0)
                                parsedMaxCols = std::max(parsedMaxCols, colsInRow);
                            if (nl < 0)
                                break;
                            linePos = nl + 1;
                        }
                    }
                }
            } else if (ctag == QLatin1String("row")) {
                if (parsedRowCount >= kMaxMatrixDim) {
                    invalidDims = true;
                    mat.values.clear();
                    xr.skipCurrentElement();
                    continue;
                }
                ++parsedRowCount;
                int c = 0;
                while (!xr.atEnd() && !d_cellBudgetExceeded) {
                    const auto t2 = xr.readNext();
                    if (t2 == QXmlStreamReader::EndElement)
                        break;
                    if (t2 == QXmlStreamReader::StartElement) {
                        const QString vtag = xr.name().toString().toLower();
                        if (!invalidDims
                            && (vtag == QLatin1String("cell") || vtag == QLatin1String("v"))) {
                            if (c >= kMaxMatrixDim
                                || static_cast<qint64>(mat.values.size()) >= kMaxMatrixCells) {
                                invalidDims = true;
                                mat.values.clear();
                                xr.skipCurrentElement();
                                continue;
                            }
                            if (!consumeCellBudget(1)) {
                                invalidDims = true;
                                mat.values.clear();
                                return;
                            }
                            bool ok = false;
                            const double v = xr.readElementText().trimmed().toDouble(&ok);
                            mat.values.append((ok && !isOriginMissingDouble(v))
                                               ? v
                                               : std::numeric_limits<double>::quiet_NaN());
                            ++c;
                        } else {
                            xr.skipCurrentElement();
                        }
                    }
                }
                parsedMaxCols = std::max(parsedMaxCols, c);
            } else {
                xr.skipCurrentElement();
            }
        }
        if (d_cellBudgetExceeded)
            return;

        if (mat.rows <= 0)
            mat.rows = parsedRowCount;
        if (mat.cols <= 0)
            mat.cols = parsedMaxCols;
        if (!invalidDims && isValidMatrixDimensions(mat.rows, mat.cols)) {
            d_proj.matrices.append(mat);
        } else if (invalidDims || mat.rows > 0 || mat.cols > 0 || parsedRowCount > 0
                   || parsedMaxCols > 0) {
            ++d_proj.skippedMatrices;
        }
    }

    void parseNoteElement(QXmlStreamReader &xr, const QString &baseDir, const QString &folderPath)
    {
        OpjuNote note;
        note.baseDir = baseDir;
        const QXmlStreamAttributes attrs = xr.attributes();
        note.name = attrCI(attrs, { "name", "shortName", "id" }).trimmed();
        if (note.name.isEmpty())
            note.name = QStringLiteral("Notes%1").arg(d_proj.notes.size() + 1);
        note.label = attrCI(attrs, { "label", "longName", "title" }).trimmed();
        const QString attrFolder = attrCI(attrs, { "folder", "folderPath" }).trimmed();
        note.folderPath = attrFolder.isEmpty() ? folderPath : attrFolder;
        note.dataRef = attrCI(attrs, { "src", "file", "dataFile", "stream" }).trimmed();
        note.hidden = parseBoolAttr(attrCI(attrs, { "hidden" }), false);

        QString directText;
        while (!xr.atEnd()) {
            const auto tok = xr.readNext();
            if (tok == QXmlStreamReader::EndElement)
                break;
            if (tok == QXmlStreamReader::Characters) {
                directText.append(xr.text().toString());
            } else if (tok == QXmlStreamReader::StartElement) {
                const QString ctag = xr.name().toString().toLower();
                if (ctag == QLatin1String("text") || ctag == QLatin1String("content")
                    || ctag == QLatin1String("body")) {
                    note.text = xr.readElementText();
                } else if (ctag == QLatin1String("label") || ctag == QLatin1String("title")) {
                    note.label = xr.readElementText().trimmed();
                } else {
                    xr.skipCurrentElement();
                }
            }
        }
        if (note.text.isEmpty() && !directText.trimmed().isEmpty())
            note.text = directText.trimmed();
        d_proj.notes.append(note);
    }

    void parseGraphElement(QXmlStreamReader &xr, const QString &baseDir, const QString &folderPath)
    {
        Q_UNUSED(baseDir);
        OpjuGraph g;
        const QXmlStreamAttributes attrs = xr.attributes();
        g.name = attrCI(attrs, { "name", "shortName", "id" }).trimmed();
        if (g.name.isEmpty())
            g.name = QStringLiteral("Graph%1").arg(d_proj.graphs.size() + 1);
        g.label = attrCI(attrs, { "label", "longName", "title" }).trimmed();
        const QString attrFolder = attrCI(attrs, { "folder", "folderPath" }).trimmed();
        g.folderPath = attrFolder.isEmpty() ? folderPath : attrFolder;
        g.hidden = parseBoolAttr(attrCI(attrs, { "hidden" }), false);

        OpjuLayer implicitLayer;
        bool hasImplicitLayerContent = false;

        while (!xr.atEnd()) {
            const auto tok = xr.readNext();
            if (tok == QXmlStreamReader::EndElement)
                break;
            if (tok != QXmlStreamReader::StartElement)
                continue;
            const QString ctag = xr.name().toString().toLower();
            if (ctag == QLatin1String("layer") || ctag == QLatin1String("graphlayer")) {
                g.layers.append(parseLayerElement(xr));
            } else if (ctag == QLatin1String("plot") || ctag == QLatin1String("curve")
                       || ctag == QLatin1String("dataplot")) {
                implicitLayer.curves.append(parseCurveElement(xr));
                hasImplicitLayerContent = true;
            } else if (ctag == QLatin1String("axis") || ctag == QLatin1String("xaxis")
                       || ctag == QLatin1String("yaxis") || ctag == QLatin1String("bottomaxis")
                       || ctag == QLatin1String("leftaxis") || ctag == QLatin1String("topaxis")
                       || ctag == QLatin1String("rightaxis")) {
                parseAxisElement(xr, implicitLayer);
                hasImplicitLayerContent = true;
            } else if (ctag == QLatin1String("legend")) {
                implicitLayer.legendText = parseLegendOrText(xr);
                hasImplicitLayerContent = true;
            } else if (ctag == QLatin1String("text") || ctag == QLatin1String("annotation")) {
                const QString t = parseLegendOrText(xr);
                if (!t.isEmpty()) {
                    implicitLayer.annotations.append(t);
                    hasImplicitLayerContent = true;
                }
            } else if (ctag == QLatin1String("layers")) {
                while (!xr.atEnd()) {
                    const auto t2 = xr.readNext();
                    if (t2 == QXmlStreamReader::EndElement)
                        break;
                    if (t2 == QXmlStreamReader::StartElement) {
                        const QString t2Name = xr.name().toString().toLower();
                        if (t2Name == QLatin1String("layer")
                            || t2Name == QLatin1String("graphlayer")) {
                            g.layers.append(parseLayerElement(xr));
                        } else {
                            xr.skipCurrentElement();
                        }
                    }
                }
            } else {
                xr.skipCurrentElement();
            }
        }

        if (g.layers.isEmpty() && hasImplicitLayerContent)
            g.layers.append(implicitLayer);
        if (!g.layers.isEmpty())
            d_proj.graphs.append(g);
    }

    OpjuLayer parseLayerElement(QXmlStreamReader &xr)
    {
        OpjuLayer layer;
        layer.title = attrCI(xr.attributes(), { "title", "label" }).trimmed();

        while (!xr.atEnd()) {
            const auto tok = xr.readNext();
            if (tok == QXmlStreamReader::EndElement)
                break;
            if (tok != QXmlStreamReader::StartElement)
                continue;
            const QString ctag = xr.name().toString().toLower();
            if (ctag == QLatin1String("plot") || ctag == QLatin1String("curve")
                || ctag == QLatin1String("dataplot")) {
                layer.curves.append(parseCurveElement(xr));
            } else if (ctag == QLatin1String("plots") || ctag == QLatin1String("curves")) {
                while (!xr.atEnd()) {
                    const auto t2 = xr.readNext();
                    if (t2 == QXmlStreamReader::EndElement)
                        break;
                    if (t2 == QXmlStreamReader::StartElement) {
                        const QString t2Name = xr.name().toString().toLower();
                        if (t2Name == QLatin1String("plot") || t2Name == QLatin1String("curve")
                            || t2Name == QLatin1String("dataplot")) {
                            layer.curves.append(parseCurveElement(xr));
                        } else {
                            xr.skipCurrentElement();
                        }
                    }
                }
            } else if (ctag == QLatin1String("axis") || ctag == QLatin1String("xaxis")
                       || ctag == QLatin1String("yaxis") || ctag == QLatin1String("bottomaxis")
                       || ctag == QLatin1String("leftaxis") || ctag == QLatin1String("topaxis")
                       || ctag == QLatin1String("rightaxis")) {
                parseAxisElement(xr, layer);
            } else if (ctag == QLatin1String("axes")) {
                while (!xr.atEnd()) {
                    const auto t2 = xr.readNext();
                    if (t2 == QXmlStreamReader::EndElement)
                        break;
                    if (t2 == QXmlStreamReader::StartElement) {
                        parseAxisElement(xr, layer);
                    }
                }
            } else if (ctag == QLatin1String("legend")) {
                layer.legendText = parseLegendOrText(xr);
            } else if (ctag == QLatin1String("text") || ctag == QLatin1String("annotation")) {
                const QString t = parseLegendOrText(xr);
                if (!t.isEmpty())
                    layer.annotations.append(t);
            } else if (ctag == QLatin1String("title")) {
                layer.title = xr.readElementText().trimmed();
            } else {
                xr.skipCurrentElement();
            }
        }
        return layer;
    }

    OpjuCurve parseCurveElement(QXmlStreamReader &xr)
    {
        OpjuCurve cv;
        const QXmlStreamAttributes attrs = xr.attributes();
        cv.tableName = attrCI(attrs, { "table", "workbook", "dataName", "book" }).trimmed();
        cv.sheetName = attrCI(attrs, { "sheet", "worksheet" }).trimmed();

        const QString xSpec = attrCI(attrs, { "xCol", "xColumn", "x", "xData" }).trimmed();
        const QString ySpec = attrCI(attrs, { "yCol", "yColumn", "y", "yData" }).trimmed();
        const QString errSpec = attrCI(attrs, { "errCol", "yErr", "xErr", "errorCol" }).trimmed();

        if (cv.tableName.startsWith(QLatin1String("T_"))
            || cv.tableName.startsWith(QLatin1String("E_"))) {
            cv.tableName = cv.tableName.mid(2);
        }
        if (!xSpec.isEmpty())
            splitDatasetSpec(xSpec, cv.tableName, cv.sheetName, cv.xColName);
        if (!ySpec.isEmpty())
            splitDatasetSpec(ySpec, cv.tableName, cv.sheetName, cv.yColName);
        if (!errSpec.isEmpty()) {
            QString tTmp = cv.tableName, sTmp = cv.sheetName;
            splitDatasetSpec(errSpec, tTmp, sTmp, cv.errColName);
        }

        const QString typeStr = attrCI(attrs, { "type", "plotType", "style" });
        if (!typeStr.isEmpty())
            cv.plotStyle = parsePlotStyle(typeStr);

        cv.lineColor = parseColor(attrCI(attrs, { "lineColor", "color" }));
        const QString lwStr = attrCI(attrs, { "lineWidth", "width" });
        if (!lwStr.isEmpty()) {
            bool ok = false;
            const double w = lwStr.toDouble(&ok);
            if (ok)
                cv.lineWidth = clampLineWidth(w, cv.lineWidth);
        }
        cv.lineStyle = parseLineStyle(attrCI(attrs, { "lineStyle", "dash" }));

        const QString symStr = attrCI(attrs, { "symbol", "symbolShape", "marker" });
        if (!symStr.isEmpty())
            cv.symbolShape = parseSymbolShape(symStr);
        else if (cv.plotStyle == Graph::Scatter || cv.plotStyle == Graph::LineSymbols)
            cv.symbolShape = 1; // Circle default for scatter/line+symbol

        const QString szStr = attrCI(attrs, { "symbolSize", "markerSize" });
        if (!szStr.isEmpty()) {
            bool ok = false;
            const double s = szStr.toDouble(&ok);
            if (ok)
                cv.symbolSize = clampSymbolSize(s, cv.symbolSize);
        }

        cv.symbolColor = parseColor(attrCI(attrs, { "symbolColor", "markerColor" }));
        cv.symbolFillColor = parseColor(attrCI(attrs, { "symbolFillColor", "markerFillColor" }));
        cv.symbolFilled = parseBoolAttr(attrCI(attrs, { "symbolFilled", "symbolFill" }), true);
        cv.fillArea = parseBoolAttr(attrCI(attrs, { "fillArea", "filled" }), false);
        cv.fillColor = parseColor(attrCI(attrs, { "fillColor", "areaColor" }));
        cv.legendText = attrCI(attrs, { "legend", "title", "label" }).trimmed();

        const QString connStr = attrCI(attrs, { "connect", "lineConnect" }).trimmed().toLower();
        if (!connStr.isEmpty()) {
            cv.hasExplicitConnect = true;
            if (connStr == QLatin1String("none") || connStr == QLatin1String("noline"))
                cv.connectType = QwtPlotCurve::NoCurve;
            else if (connStr == QLatin1String("line") || connStr == QLatin1String("lines")
                     || connStr == QLatin1String("straight"))
                cv.connectType = QwtPlotCurve::Lines;
            else if (connStr == QLatin1String("spline") || connStr == QLatin1String("bspline")
                     || connStr == QLatin1String("bezier"))
                cv.connectType = 5;
            else if (connStr == QLatin1String("steph") || connStr == QLatin1String("steps"))
                cv.connectType = QwtPlotCurve::Steps;
            else if (connStr == QLatin1String("stepv"))
                cv.connectType = 6;
            else
                cv.hasExplicitConnect = false;
        }
        if (!cv.hasExplicitConnect && cv.plotStyle == Graph::Scatter)
            cv.connectType = QwtPlotCurve::NoCurve;

        while (!xr.atEnd()) {
            const auto tok = xr.readNext();
            if (tok == QXmlStreamReader::EndElement)
                break;
            if (tok != QXmlStreamReader::StartElement)
                continue;
            const QString ctag = xr.name().toString().toLower();
            const QXmlStreamAttributes cattrs = xr.attributes();
            if (ctag == QLatin1String("line")) {
                const QColor lc = parseColor(attrCI(cattrs, { "color" }));
                if (lc.isValid())
                    cv.lineColor = lc;
                const QString lw = attrCI(cattrs, { "width" });
                if (!lw.isEmpty()) {
                    bool ok = false;
                    const double w = lw.toDouble(&ok);
                    if (ok)
                        cv.lineWidth = clampLineWidth(w, cv.lineWidth);
                }
                const QString ls = attrCI(cattrs, { "style" });
                if (!ls.isEmpty())
                    cv.lineStyle = parseLineStyle(ls);
                xr.skipCurrentElement();
            } else if (ctag == QLatin1String("symbol") || ctag == QLatin1String("marker")) {
                const QString sh = attrCI(cattrs, { "shape", "type" });
                if (!sh.isEmpty())
                    cv.symbolShape = parseSymbolShape(sh);
                const QString sz = attrCI(cattrs, { "size" });
                if (!sz.isEmpty()) {
                    bool ok = false;
                    const double s = sz.toDouble(&ok);
                    if (ok)
                        cv.symbolSize = clampSymbolSize(s, cv.symbolSize);
                }
                const QColor sc = parseColor(attrCI(cattrs, { "color", "edgeColor" }));
                if (sc.isValid())
                    cv.symbolColor = sc;
                const QColor fc = parseColor(attrCI(cattrs, { "fillColor" }));
                if (fc.isValid())
                    cv.symbolFillColor = fc;
                xr.skipCurrentElement();
            } else if (ctag == QLatin1String("legend") || ctag == QLatin1String("title")) {
                cv.legendText = xr.readElementText().trimmed();
            } else {
                xr.skipCurrentElement();
            }
        }
        return cv;
    }

    void parseAxisElement(QXmlStreamReader &xr, OpjuLayer &layer)
    {
        const QString tag = xr.name().toString().toLower();
        const QXmlStreamAttributes attrs = xr.attributes();
        const QString id = attrCI(attrs, { "id", "name", "orientation", "position", "which" })
                                   .trimmed()
                                   .toLower();

        OpjuAxis *target = &layer.xAxis;
        if (tag == QLatin1String("yaxis") || tag == QLatin1String("leftaxis")
            || id == QLatin1String("y") || id == QLatin1String("left")
            || id == QLatin1String("yleft")) {
            target = &layer.yAxis;
        } else if (tag == QLatin1String("topaxis") || id == QLatin1String("x2")
                   || id == QLatin1String("top") || id == QLatin1String("xtop")) {
            target = &layer.x2Axis;
        } else if (tag == QLatin1String("rightaxis") || id == QLatin1String("y2")
                   || id == QLatin1String("right") || id == QLatin1String("yright")) {
            target = &layer.y2Axis;
        }

        target->configured = true;
        const QString titleAttr = attrCI(attrs, { "title", "label" }).trimmed();
        if (!titleAttr.isEmpty())
            target->title = titleAttr;

        const QString minS = attrCI(attrs, { "min", "from", "start" });
        const QString maxS = attrCI(attrs, { "max", "to", "end" });
        if (!minS.isEmpty() && !maxS.isEmpty()) {
            bool ok1 = false, ok2 = false;
            const double mn = minS.toDouble(&ok1);
            const double mx = maxS.toDouble(&ok2);
            if (ok1 && ok2 && std::isfinite(mn) && std::isfinite(mx) && mn < mx) {
                target->hasRange = true;
                target->minVal = mn;
                target->maxVal = mx;
            }
        }
        const QString stepS = attrCI(attrs, { "step", "inc", "increment" });
        if (!stepS.isEmpty())
            target->step = stepS.toDouble();
        const QString majS = attrCI(attrs, { "majorTicks" });
        if (!majS.isEmpty())
            target->majorTicks = std::max(2, majS.toInt());
        const QString minTS = attrCI(attrs, { "minorTicks" });
        if (!minTS.isEmpty())
            target->minorTicks = std::max(0, minTS.toInt());

        const QString scaleS = attrCI(attrs, { "scale", "scaleType", "type" });
        if (!scaleS.isEmpty())
            target->scaleType = parseScaleType(scaleS);
        target->inverted = parseBoolAttr(attrCI(attrs, { "inverted", "reverse" }), false);
        target->showMajorGrid = parseBoolAttr(attrCI(attrs, { "majorGrid", "grid" }), false);
        target->showMinorGrid = parseBoolAttr(attrCI(attrs, { "minorGrid" }), false);
        target->hidden = parseBoolAttr(attrCI(attrs, { "hidden" }), false);
        if (!attrCI(attrs, { "visible" }).isEmpty())
            target->hidden = !parseBoolAttr(attrCI(attrs, { "visible" }), true);
        target->showLabels = parseBoolAttr(attrCI(attrs, { "showLabels" }), true);

        while (!xr.atEnd()) {
            const auto tok = xr.readNext();
            if (tok == QXmlStreamReader::EndElement)
                break;
            if (tok != QXmlStreamReader::StartElement)
                continue;
            const QString ctag = xr.name().toString().toLower();
            const QXmlStreamAttributes cattrs = xr.attributes();
            if (ctag == QLatin1String("title") || ctag == QLatin1String("label")) {
                target->title = xr.readElementText().trimmed();
            } else if (ctag == QLatin1String("scale") || ctag == QLatin1String("range")) {
                const QString mnS = attrCI(cattrs, { "min", "from", "start" });
                const QString mxS = attrCI(cattrs, { "max", "to", "end" });
                if (!mnS.isEmpty() && !mxS.isEmpty()) {
                    bool ok1 = false, ok2 = false;
                    const double mn = mnS.toDouble(&ok1);
                    const double mx = mxS.toDouble(&ok2);
                    if (ok1 && ok2 && std::isfinite(mn) && std::isfinite(mx) && mn < mx) {
                        target->hasRange = true;
                        target->minVal = mn;
                        target->maxVal = mx;
                    }
                }
                const QString st = attrCI(cattrs, { "type", "scale", "scaleType" });
                if (!st.isEmpty())
                    target->scaleType = parseScaleType(st);
                const QString step = attrCI(cattrs, { "step", "inc" });
                if (!step.isEmpty())
                    target->step = step.toDouble();
                xr.skipCurrentElement();
            } else if (ctag == QLatin1String("grid")) {
                target->showMajorGrid = parseBoolAttr(
                        attrCI(cattrs, { "major", "visible", "enabled" }), true);
                target->showMinorGrid = parseBoolAttr(attrCI(cattrs, { "minor" }), false);
                xr.skipCurrentElement();
            } else {
                xr.skipCurrentElement();
            }
        }
    }

    QString parseLegendOrText(QXmlStreamReader &xr)
    {
        QString txt = attrCI(xr.attributes(), { "text", "value" });
        const QString body = xr.readElementText();
        if (!body.trimmed().isEmpty())
            txt = body;
        return txt.trimmed();
    }

    //! Decodes the binary streams of the columns and matrices. Fails when they hold more than
    //! kMaxOpjuParseCells cells in all: thousands of columns may refer to one 256 MiB stream,
    //! each decoding up to kMaxWorksheetRows values of it. A stream shared by several columns
    //! is extracted (inflated) once while the extracted streams kept stay below 512 MiB.
    bool resolveExternalStreams(QString *outErr)
    {
        if (d_cellBudgetExceeded)
            return setOverBudget(outErr);
        constexpr qint64 kMaxCachedStreamBytes = 512LL * 1024 * 1024;
        QHash<int, QByteArray> streamCache; // entry index -> extracted bytes (null: failed)
        qint64 cachedBytes = 0;
        auto extractCached = [&](int idx) -> const QByteArray * {
            auto it = streamCache.find(idx);
            if (it == streamCache.end()) {
                QByteArray stream;
                QString ignored;
                if (!d_zip.extract(idx, stream, &ignored))
                    stream = QByteArray();
                if (cachedBytes + stream.size() > kMaxCachedStreamBytes) {
                    streamCache.clear();
                    cachedBytes = 0;
                }
                cachedBytes += stream.size();
                it = streamCache.insert(idx, stream);
            }
            return it->isNull() ? nullptr : &it.value();
        };

        for (OpjuWorksheet &ws : d_proj.worksheets) {
            for (OpjuColumn &col : ws.columns) {
                const qint64 before = col.numericValues.size() + col.textValues.size();
                bool hitBudget = false;
                if (!col.inlineBinary.isEmpty()) {
                    QString ignored;
                    decodeBinaryIntoColumn(col.inlineBinary, col, &ignored,
                                           std::max<qint64>(0, d_cellsLeft), &hitBudget);
                } else if (!col.dataRef.isEmpty()) {
                    const int idx = d_zip.findEntry(col.dataRef, col.baseDir);
                    if (idx >= 0) {
                        QString ignored;
                        if (const QByteArray *stream = extractCached(idx)) {
                            decodeBinaryIntoColumn(*stream, col, &ignored,
                                                   std::max<qint64>(0, d_cellsLeft), &hitBudget);
                        }
                    }
                }
                if (hitBudget) {
                    d_cellsLeft = -1;
                    d_cellBudgetExceeded = true;
                    return setOverBudget(outErr);
                }
                if (!consumeCellBudget(std::max<qint64>(
                            0, col.numericValues.size() + col.textValues.size() - before))) {
                    return setOverBudget(outErr);
                }
            }
        }

        for (OpjuMatrix &mat : d_proj.matrices) {
            const qint64 before = mat.values.size();
            if (mat.values.isEmpty() && !mat.dataRef.isEmpty()) {
                const int idx = d_zip.findEntry(mat.dataRef, mat.baseDir);
                if (idx >= 0) {
                    QString ignored;
                    bool hitBudget = false;
                    if (const QByteArray *stream = extractCached(idx)) {
                        decodeBinaryIntoMatrix(*stream, mat, &ignored,
                                               std::max<qint64>(0, d_cellsLeft), &hitBudget);
                    }
                    if (hitBudget) {
                        d_cellsLeft = -1;
                        d_cellBudgetExceeded = true;
                        return setOverBudget(outErr);
                    }
                }
            }
            if (!consumeCellBudget(std::max<qint64>(0, mat.values.size() - before)))
                return setOverBudget(outErr);
        }
        streamCache.clear();

        for (OpjuNote &note : d_proj.notes) {
            if (note.text.isEmpty() && !note.dataRef.isEmpty()) {
                const int idx = d_zip.findEntry(note.dataRef, note.baseDir);
                if (idx >= 0) {
                    QByteArray stream;
                    QString ignored;
                    if (d_zip.extract(idx, stream, &ignored)) {
                        QByteArray decomp;
                        if (maybeDecompressInnerStream(stream, false, decomp, &ignored))
                            note.text = decodeTextBytes(decomp);
                    }
                }
            }
        }
        return true;
    }

    const ZipArchive &d_zip;
    OpjuProject &d_proj;
    QSet<int> d_parsedEntries;
    int d_parsedXmlCount = 0;
    qint64 d_cellsLeft = g_opjuParseCellBudget;
    bool d_cellBudgetExceeded = false;
};

// ---------------------------------------------------------------------------
// ToriGraph Object Reconstruction
// ---------------------------------------------------------------------------
Table *resolveTable(ApplicationWindow *mw, const QHash<QString, Table *> &tableMap,
                    const QString &tableName, const QString &sheetName)
{
    if (!mw)
        return nullptr;
    if (!tableName.isEmpty() && !sheetName.isEmpty()) {
        const QString key = QStringLiteral("%1@%2").arg(tableName, sheetName).toLower();
        if (tableMap.contains(key))
            return tableMap.value(key);
    }
    if (!tableName.isEmpty()) {
        const QString key = tableName.toLower();
        if (tableMap.contains(key))
            return tableMap.value(key);
        if (Table *t = mw->table(tableName))
            return t;
        const QString hyphen = QString(tableName).replace(QLatin1Char('_'), QLatin1Char('-'));
        if (Table *t = mw->table(hyphen))
            return t;
        for (MyWidget *w : mw->windowsList()) {
            if (w && w->inherits("Table")) {
                auto *t = static_cast<Table *>(w);
                if (t->name().compare(tableName, Qt::CaseInsensitive) == 0
                    || t->name().compare(hyphen, Qt::CaseInsensitive) == 0) {
                    return t;
                }
            }
        }
    }
    return nullptr;
}

QString resolveColumnShortName(Table *table, const QString &requested, bool preferX)
{
    if (!table || table->numCols() <= 0)
        return QString();

    if (!requested.isEmpty()) {
        if (table->column(requested))
            return requested;
        for (int c = 0; c < table->numCols(); ++c) {
            Column *col = table->column(c);
            if (!col)
                continue;
            if (col->name().compare(requested, Qt::CaseInsensitive) == 0
                || col->longName().compare(requested, Qt::CaseInsensitive) == 0) {
                return col->name();
            }
        }
    }

    if (preferX) {
        for (int c = 0; c < table->numCols(); ++c) {
            if (table->colPlotDesignation(c) == SciDAVis::X)
                return table->column(c)->name();
        }
        return table->column(0)->name();
    }
    return QString();
}

QString resolveLegendPlaceholders(const QString &raw, const QVector<OpjuCurve> &curves,
                                  ApplicationWindow *mw, const QHash<QString, Table *> &tableMap)
{
    QString out = parseOriginRichText(raw);
    static const QRegularExpression kPctRe(
            QStringLiteral("%\\(\\s*(\\d+)(?:\\s*,\\s*([^\\)]*))?\\)"));
    QRegularExpressionMatchIterator it = kPctRe.globalMatch(out);
    QVector<QPair<QPair<int, int>, QString>> edits;
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        bool ok = false;
        const int idx = m.captured(1).toInt(&ok) - 1;
        if (!ok || idx < 0 || idx >= curves.size()) {
            edits.append({ qMakePair(m.capturedStart(0), m.capturedLength(0)), QString() });
            continue;
        }
        const OpjuCurve &cv = curves[idx];
        const QString mod = m.captured(2).trimmed().toUpper();
        Table *tbl = resolveTable(mw, tableMap, cv.tableName, cv.sheetName);
        const QString yName = resolveColumnShortName(tbl, cv.yColName, false);
        const QString xName = resolveColumnShortName(tbl, cv.xColName, true);
        Column *yCol = (tbl && !yName.isEmpty()) ? tbl->column(yName) : nullptr;
        Column *xCol = (tbl && !xName.isEmpty()) ? tbl->column(xName) : nullptr;

        QString rep;
        if (mod.startsWith(QLatin1String("@X"))) {
            if (xCol && !xCol->longName().isEmpty())
                rep = xCol->longName();
            else if (xCol && !xCol->comment().isEmpty())
                rep = xCol->comment();
            else
                rep = xName;
        } else if (mod == QLatin1String("@U") && yCol) {
            rep = yCol->units();
        } else if (mod == QLatin1String("@C") && yCol) {
            rep = yCol->comment();
        } else if (mod == QLatin1String("@L") && yCol) {
            rep = yCol->longName();
        } else if (mod == QLatin1String("@SN")) {
            rep = yName;
        } else if (mod == QLatin1String("@WS") || mod == QLatin1String("@WL")) {
            rep = (tbl && !tbl->windowLabel().isEmpty() && mod == QLatin1String("@WL"))
                    ? tbl->windowLabel()
                    : cv.tableName;
        } else {
            if (!cv.legendText.isEmpty())
                rep = cv.legendText;
            else if (yCol && !yCol->longName().isEmpty())
                rep = yCol->longName();
            else if (yCol && !yCol->comment().isEmpty())
                rep = yCol->comment();
            else
                rep = yName;
        }
        edits.append({ qMakePair(m.capturedStart(0), m.capturedLength(0)), rep });
    }
    for (int i = edits.size() - 1; i >= 0; --i)
        out.replace(edits[i].first.first, edits[i].first.second, edits[i].second);
    return out;
}

void createFolderSubtree(ApplicationWindow *mw, Folder *parentFolder, const OpjuFolderNode &node,
                         QHash<QString, Folder *> &folderByPath, int &folderCount)
{
    if (!mw || !parentFolder)
        return;
    Folder &f = parentFolder->addChild<Folder>(node.name);
    if (FolderListItem *parentItem = parentFolder->folderListItem()) {
        FolderListItem *fi = new FolderListItem(parentItem, &f);
        fi->setFlags(fi->flags() | Qt::ItemIsEditable);
        f.setFolderListItem(fi);
    }
    folderByPath.insert(node.fullPath.toLower(), &f);
    ++folderCount;
    for (const OpjuFolderNode &child : node.children)
        createFolderSubtree(mw, &f, child, folderByPath, folderCount);
}

Folder *ensureFolderPath(ApplicationWindow *mw, Folder *rootFolder, const QString &rawPath,
                         QHash<QString, Folder *> &folderByPath, int &folderCount)
{
    if (!mw || !rootFolder)
        return rootFolder;
    const QString cleaned = rawPath.trimmed();
    if (cleaned.isEmpty() || cleaned == QLatin1String("/"))
        return rootFolder;

    const QString key = cleaned.startsWith(QLatin1Char('/')) ? cleaned.toLower()
                                                             : (QLatin1Char('/') + cleaned.toLower());
    if (folderByPath.contains(key))
        return folderByPath.value(key);

    const QStringList parts = cleaned.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    Folder *cur = rootFolder;
    QString accum;
    for (const QString &part : parts) {
        accum += QLatin1Char('/') + part;
        const QString k = accum.toLower();
        if (folderByPath.contains(k)) {
            cur = folderByPath.value(k);
        } else {
            Folder &nf = cur->addChild<Folder>(part);
            if (FolderListItem *parentItem = cur->folderListItem()) {
                FolderListItem *fi = new FolderListItem(parentItem, &nf);
                fi->setFlags(fi->flags() | Qt::ItemIsEditable);
                nf.setFolderListItem(fi);
            }
            folderByPath.insert(k, &nf);
            cur = &nf;
            ++folderCount;
        }
    }
    return cur;
}

void moveWindowToFolder(Folder *rootFolder, Folder *targetFolder, MyWidget *w)
{
    if (!targetFolder || !w)
        return;
    Folder *srcFolder = w->folder() ? w->folder() : rootFolder;
    if (!srcFolder || targetFolder == srcFolder)
        return;
    srcFolder->removeWindow(w);
    targetFolder->addWindow(w);
    targetFolder->setActiveWindow(w);
}

void moveFolderRefWindows(Folder *rootFolder, const OpjuFolderNode &node,
                          const QHash<QString, Folder *> &folderByPath)
{
    Folder *target = folderByPath.value(node.fullPath.toLower(), nullptr);
    if (target && target != rootFolder) {
        for (const auto &ref : node.windowRefs) {
            MyWidget *w = rootFolder->window(ref.second, ref.first.toLatin1().constData());
            if (w)
                moveWindowToFolder(rootFolder, target, w);
        }
    }
    for (const OpjuFolderNode &child : node.children)
        moveFolderRefWindows(rootFolder, child, folderByPath);
}

bool materializeProject(ApplicationWindow *mw, const OpjuProject &proj,
                        ImportOPJU::ImportStats &stats)
{
    if (!mw)
        return false;

    stats.datasetsSkipped += proj.skippedDatasets;
    stats.graphsSkipped += proj.skippedGraphs;
    stats.matricesSkipped += proj.skippedMatrices;
    stats.isCpyuaContainer = stats.isCpyuaContainer || proj.isCpyuaContainer;

    int xoffset = 0;
    QHash<QString, Table *> tableMap;
    QVector<QPair<MyWidget *, QString>> windowFolderAssignments;
    // Date / DateTime / Time columns: an axis plotting them holds Origin date or time values
    // (see kOriginDateAxisShift, ImportOPJU::originAxisValueToPlotCoordinate).
    QHash<const Column *, ImportOPJU::OriginAxisValueKind> originDateCols;

    // 1. Import Worksheets / Tables
    int tableVisCount = 0;
    for (const OpjuWorksheet &ws : proj.worksheets) {
        const int colCount = ws.columns.size();
        if (colCount <= 0)
            continue;

        int maxRows = 0;
        for (const OpjuColumn &c : ws.columns) {
            maxRows = std::max(maxRows, c.numericValues.size());
            maxRows = std::max(maxRows, c.textValues.size());
        }
        if (maxRows <= 0)
            maxRows = 30;
        if (colCount > kMaxWorksheetCols || maxRows > kMaxWorksheetRows
            || static_cast<qint64>(colCount) * static_cast<qint64>(maxRows) > kMaxWorksheetCells) {
            ++stats.datasetsSkipped;
            continue;
        }

        const QString tblName = ws.resolvedName.isEmpty() ? ws.workbookName : ws.resolvedName;
        Table *table = mw->newTable(tblName, maxRows, colCount);
        if (!table)
            continue;
        if (table->name() != tblName) // the curves of the file refer to the Origin name
            mw->renamedTables << tblName << table->name();

        if (!ws.label.isEmpty())
            table->setWindowLabel(ws.label);

        // Fill the sheet with automatic recalculation off, and keep it off when the sheet has
        // column formulas: they are Origin's LabTalk, and evaluating them on import emptied the
        // columns ToriGraph cannot parse (and replaced random values). The file's values stay
        // until the user recalculates (same as importOPJ.cpp).
        const bool prevAutoRecalc = table->autoRecalcFormulas();
        if (prevAutoRecalc)
            table->setAutoRecalcFormulas(false);
        bool sheetHasFormula = false;

        // free the names of the new table ("A", "B" ...): a sheet with the columns B, A got "B 1"
        for (int j = 0; j < colCount; ++j) {
            if (Column *col = ws.columns[j].shortName.isEmpty() ? nullptr : table->column(j))
                col->setName(QStringLiteral("~%1").arg(j));
        }
        for (int j = 0; j < colCount; ++j) {
            const OpjuColumn &src = ws.columns[j];
            Column *col = table->column(j);
            if (!col)
                continue;

            if (!src.shortName.isEmpty())
                col->setName(src.shortName);
            if (!src.longName.isEmpty())
                col->setLongName(src.longName);
            if (!src.units.isEmpty())
                col->setUnits(src.units);
            if (!src.comment.isEmpty())
                col->setComment(src.comment);
            if (!src.formula.isEmpty()) {
                col->setFormula(Interval<int>(0, std::max(0, maxRows - 1)), src.formula);
                sheetHasFormula = true;
            }
            if (src.widthPixels > 0)
                table->setColumnWidth(j, src.widthPixels);

            table->setColPlotDesignation(j, src.designation);

            const bool isDateLike = (src.dataType == OpjuDataType::Date
                                     || src.dataType == OpjuDataType::Time
                                     || src.dataType == OpjuDataType::DateTime);
            const QString dateFmt = (src.dataType == OpjuDataType::Date)
                    ? QStringLiteral("yyyy-MM-dd")
                    : ((src.dataType == OpjuDataType::Time) ? QStringLiteral("hh:mm:ss")
                                                            : QStringLiteral("yyyy-MM-dd hh:mm:ss"));
            // the milliseconds are shown when there are any (the exports write the shown text)
            auto setDateFormat = [&src, &dateFmt](Column *c) {
                bool anyMs = false;
                for (int r = 0; !anyMs && r < c->rowCount(); ++r)
                    anyMs = !c->isInvalid(r) && c->timeAt(r).msec() != 0;
                if (auto *dt2s = qobject_cast<DateTime2StringFilter *>(c->outputFilter()))
                    dt2s->setFormat(anyMs && src.dataType != OpjuDataType::Date
                                            ? dateFmt + QStringLiteral(".zzz")
                                            : dateFmt);
            };
            bool populatedDate = false;
            if (src.dataType == OpjuDataType::Date)
                originDateCols.insert(col, ImportOPJU::OriginAxisValueKind::Date);
            else if (src.dataType == OpjuDataType::DateTime)
                originDateCols.insert(col, ImportOPJU::OriginAxisValueKind::DateTime);
            else if (src.dataType == OpjuDataType::Time)
                originDateCols.insert(col, ImportOPJU::OriginAxisValueKind::Time);
            if (isDateLike && src.hasNumeric && !src.numericValues.isEmpty()) {
                col->setColumnMode(SciDAVis::ColumnMode::Numeric);
                const int nRows = std::min(src.numericValues.size(), maxRows);
                // Date / DateTime cells are Julian days; a Time cell is a fraction of a day
                // (on 1970-01-01, as before).
                const double dayOffset =
                        (src.dataType == OpjuDataType::Time) ? 0.0 : kJulianDayUnixEpoch;
                QVector<double> days = src.numericValues.mid(0, nRows);
                for (double &v : days)
                    v = isOriginMissingDouble(v) ? std::numeric_limits<double>::quiet_NaN()
                                                 : v - dayOffset;
                ImportOPJU::setImportedNumbers(col, days);
                col->setColumnMode(SciDAVis::ColumnMode::DateTime);
                setDateFormat(col);
                populatedDate = true;
            } else if (isDateLike && src.hasText && !src.textValues.isEmpty()) {
                const int nRows = std::min(src.textValues.size(), maxRows);
                QVector<QDateTime> parsedDates(nRows);
                bool anyValidDate = false;
                for (int r = 0; r < nRows; ++r) {
                    const QString txt = src.textValues[r].trimmed();
                    if (txt.isEmpty())
                        continue;
                    QDateTime dt = QDateTime::fromString(txt, Qt::ISODateWithMs);
                    if (!dt.isValid())
                        dt = QDateTime::fromString(txt, Qt::ISODate);
                    if (!dt.isValid() && src.dataType == OpjuDataType::Time) {
                        QTime tm = QTime::fromString(txt, QStringLiteral("hh:mm:ss.zzz"));
                        if (!tm.isValid())
                            tm = QTime::fromString(txt, QStringLiteral("hh:mm:ss"));
                        if (!tm.isValid())
                            tm = QTime::fromString(txt, QStringLiteral("hh:mm"));
                        if (tm.isValid())
                            dt = QDateTime(QDate(1970, 1, 1), tm);
                    }
                    if (!dt.isValid()) {
                        dt = QDateTime::fromString(txt, QStringLiteral("yyyy-MM-dd hh:mm:ss"));
                        if (!dt.isValid()) {
                            const QDate d = QDate::fromString(txt, QStringLiteral("yyyy/MM/dd"));
                            if (d.isValid())
                                dt = QDateTime(d, QTime(0, 0));
                        }
                    }
                    if (dt.isValid()) {
                        parsedDates[r] = dt;
                        anyValidDate = true;
                    }
                }
                if (anyValidDate) {
                    col->setColumnMode(SciDAVis::ColumnMode::DateTime);
                    ScopedColumnFill fill({ col });
                    for (int r = 0; r < nRows; ++r) {
                        if (parsedDates[r].isValid())
                            col->setDateTimeAt(r, parsedDates[r]);
                    }
                    fill.finish();
                    setDateFormat(col);
                    populatedDate = true;
                }
            }

            if (!populatedDate) {
                const bool useText =
                        (src.dataType == OpjuDataType::Text) || (src.hasText && !src.hasNumeric);
                if (useText) {
                    col->setColumnMode(SciDAVis::ColumnMode::Text);
                    QStringList texts;
                    for (const QString &text : src.textValues.mid(0, maxRows))
                        texts << (text.isEmpty() ? QString() : text);
                    ImportOPJU::setImportedTexts(col, texts);
                } else {
                    col->setColumnMode(SciDAVis::ColumnMode::Numeric);
                    QVector<double> values = src.numericValues.mid(0, maxRows);
                    for (double &v : values) {
                        if (isOriginMissingDouble(v))
                            v = std::numeric_limits<double>::quiet_NaN();
                    }
                    ImportOPJU::setImportedNumbers(col, values);
                    if (!src.mixedTexts.isEmpty() && table->d_future_table)
                        table->d_future_table->setMixedCellTextsMapWithUndo(col, src.mixedTexts);
                    if (src.decimalPlaces >= 0 || src.numericFormat != 0) {
                        if (auto *flt = dynamic_cast<Double2StringFilter *>(col->outputFilter())) {
                            char fmt = 'g';
                            if (src.numericFormat == 1)
                                fmt = 'f';
                            else if (src.numericFormat == 2)
                                fmt = 'e';
                            flt->setNumericFormat(fmt);
                            if (src.decimalPlaces >= 0)
                                flt->setNumDigits(src.decimalPlaces);
                        }
                    }
                }
            }
        }
        if (prevAutoRecalc && !sheetHasFormula)
            table->setAutoRecalcFormulas(true);
        // also when the import ran in Manual mode: a later switch to Auto leaves this sheet off
        // (ApplicationWindow::applyRecalcModeToTables)
        if (sheetHasFormula)
            table->setOriginFormulasPending(true);

        if (ws.hidden) {
            mw->hideWindow(table);
        } else {
            table->showNormal();
            table->move(QPoint(tableVisCount * 24 + xoffset * kObjectXOffset, tableVisCount * 24));
            ++tableVisCount;
        }

        tableMap.insert(tblName.toLower(), table);
        if (!ws.workbookName.isEmpty() && !tableMap.contains(ws.workbookName.toLower()))
            tableMap.insert(ws.workbookName.toLower(), table);
        if (!ws.workbookName.isEmpty() && !ws.sheetName.isEmpty()) {
            tableMap.insert(
                    QStringLiteral("%1@%2").arg(ws.workbookName, ws.sheetName).toLower(), table);
        }
        if (!ws.folderPath.isEmpty())
            windowFolderAssignments.append(qMakePair(static_cast<MyWidget *>(table), ws.folderPath));
        ++stats.tablesImported;
    }
    if (tableVisCount > 0)
        ++xoffset;

    // 2. Import Matrices
    int matVisCount = 0;
    for (const OpjuMatrix &m : proj.matrices) {
        if (!isValidMatrixDimensions(m.rows, m.cols)) {
            ++stats.matricesSkipped;
            continue;
        }
        const qint64 totalCells = static_cast<qint64>(m.rows) * static_cast<qint64>(m.cols);
        Matrix *mat = mw->newMatrix(m.name, m.rows, m.cols);
        if (!mat) {
            ++stats.matricesSkipped;
            continue;
        }
        if (mat->name() != m.name)
            mw->renamedTables << m.name << mat->name();
        if (!m.label.isEmpty())
            mat->setWindowLabel(m.label);
        if (!m.formula.isEmpty())
            mat->setFormula(m.formula);
        if (m.hasCoords)
            mat->setCoordinates(m.xStart, m.xEnd, m.yStart, m.yEnd);

        // cells missing in the file are empty cells (NaN), not zeros
        const double missing = std::numeric_limits<double>::quiet_NaN();
        QVector<qreal> cells(static_cast<int>(totalCells), missing);
        const qint64 srcSize = static_cast<qint64>(m.values.size());
        for (int r = 0; r < m.rows; ++r) {
            const qint64 rowBase = static_cast<qint64>(r) * static_cast<qint64>(m.cols);
            for (int c = 0; c < m.cols; ++c) {
                const qint64 srcIdx = rowBase + static_cast<qint64>(c);
                if (srcIdx < srcSize) {
                    const double v = m.values[static_cast<int>(srcIdx)];
                    const qint64 dstIdx = static_cast<qint64>(c) * static_cast<qint64>(m.rows)
                            + static_cast<qint64>(r);
                    cells[static_cast<int>(dstIdx)] = isOriginMissingDouble(v) ? missing : v;
                }
            }
        }
        mat->setCells(cells);

        if (m.hidden) {
            mw->hideWindow(mat);
        } else {
            mat->showNormal();
            mat->move(QPoint(matVisCount * 28 + xoffset * kObjectXOffset, matVisCount * 28));
            ++matVisCount;
        }
        if (!m.folderPath.isEmpty())
            windowFolderAssignments.append(qMakePair(static_cast<MyWidget *>(mat), m.folderPath));
        ++stats.matricesImported;
    }
    if (matVisCount > 0)
        ++xoffset;

    // 3. Import Notes
    int noteVisCount = 0;
    for (const OpjuNote &n : proj.notes) {
        Note *note = mw->newNote(n.name);
        if (!note)
            continue;
        if (!n.label.isEmpty())
            note->setWindowLabel(n.label);
        note->setText(n.text);
        if (n.hidden) {
            mw->hideWindow(note);
        } else {
            note->move(QPoint(noteVisCount * 20 + xoffset * kObjectXOffset, noteVisCount * 20));
            ++noteVisCount;
        }
        if (!n.folderPath.isEmpty())
            windowFolderAssignments.append(qMakePair(static_cast<MyWidget *>(note), n.folderPath));
        ++stats.notesImported;
    }
    if (noteVisCount > 0)
        ++xoffset;

    // 4. Import 2D MultiLayer Graphs
    int graphVisCount = 0;
    for (const OpjuGraph &g : proj.graphs) {
        MultiLayer *ml = mw->multilayerPlot(g.name);
        if (!ml) {
            ++stats.graphsSkipped;
            continue;
        }
        ml->hide();
        if (!g.label.isEmpty())
            ml->setWindowLabel(g.label);

        int requestedCurves = 0;
        int addedCurves = 0;
        for (const OpjuLayer &layer : g.layers) {
            Graph *graph = ml->addLayer();
            if (!graph)
                continue;

            int autoColor = 0;
            Column *firstXCol = nullptr;
            Column *firstYCol = nullptr;

            for (const OpjuCurve &cv : layer.curves) {
                ++requestedCurves;
                Table *table = resolveTable(mw, tableMap, cv.tableName, cv.sheetName);
                if (!table)
                    continue;
                const QString actualTbl = table->name();
                const QString xShort = resolveColumnShortName(table, cv.xColName, true);
                const QString yShort = resolveColumnShortName(table, cv.yColName, false);
                if (yShort.isEmpty())
                    continue;

                if (!firstXCol && !xShort.isEmpty())
                    firstXCol = table->column(xShort);
                if (!firstYCol)
                    firstYCol = table->column(yShort);

                const int prevCurves = graph->curves();
                const double safeLineWidth = clampLineWidth(cv.lineWidth);
                const double safeSymbolSize = clampSymbolSize(cv.symbolSize);
                if (cv.plotStyle == Graph::ErrorBars) {
                    const QString errShort = resolveColumnShortName(
                            table, cv.errColName.isEmpty() ? yShort : cv.errColName, false);
                    graph->addErrorBars(QStringLiteral("%1_%2").arg(actualTbl, yShort), table,
                                        QStringLiteral("%1_%2").arg(actualTbl, errShort), 1,
                                        std::max(1, static_cast<int>(std::ceil(safeLineWidth))),
                                        std::max(3, static_cast<int>(std::ceil(safeSymbolSize))),
                                        cv.lineColor.isValid() ? cv.lineColor : QColor(Qt::black),
                                        true, true, true);
                } else if (cv.plotStyle == Graph::Histogram || cv.plotStyle == Graph::Box
                           || cv.plotStyle == Graph::Pie) {
                    graph->insertCurvesList(
                            table, QStringList() << QStringLiteral("%1_%2").arg(actualTbl, yShort),
                            cv.plotStyle,
                            std::max(1, static_cast<int>(std::ceil(safeLineWidth))),
                            std::max(3, static_cast<int>(std::ceil(safeSymbolSize))));
                } else {
                    if (xShort.isEmpty())
                        continue;
                    graph->insertCurve(table, QStringLiteral("%1_%2").arg(actualTbl, xShort),
                                       QStringLiteral("%1_%2").arg(actualTbl, yShort),
                                       cv.plotStyle);
                }

                if (graph->curves() <= prevCurves)
                    continue;
                ++addedCurves;
                const int curveIdx = graph->curves() - 1;
                if (cv.plotStyle == Graph::ErrorBars)
                    continue;

                CurveLayout cl = graph->initCurveLayout(cv.plotStyle, layer.curves.size());
                const unsigned int fallbackIdx = static_cast<unsigned int>(
                        autoColor++ % static_cast<int>(ColorButton::colors_count));
                cl.lCol = cv.lineColor.isValid() ? ColorButton::colorIndex(cv.lineColor)
                                                 : fallbackIdx;
                cl.lWidth = safeLineWidth;
                cl.lStyle = cv.lineStyle;
                cl.sType = cv.symbolShape;
                cl.sSize = std::max(2, static_cast<int>(std::lround(safeSymbolSize)));
                cl.symCol = cv.symbolColor.isValid() ? ColorButton::colorIndex(cv.symbolColor)
                                                     : cl.lCol;
                cl.symbolFill = cv.symbolFilled;
                cl.fillCol = cv.symbolFillColor.isValid()
                        ? ColorButton::colorIndex(cv.symbolFillColor)
                        : cl.symCol;
                cl.filledArea = (cv.fillArea || cv.plotStyle == Graph::Area
                                 || cv.plotStyle == Graph::VerticalBars
                                 || cv.plotStyle == Graph::HorizontalBars
                                 || cv.plotStyle == Graph::Histogram)
                        ? 1
                        : 0;
                if (cl.filledArea) {
                    cl.aStyle = 0;
                    cl.aCol = cv.fillColor.isValid() ? ColorButton::colorIndex(cv.fillColor)
                                                     : cl.lCol;
                }

                graph->updateCurveLayout(curveIdx, &cl);
                if (cv.hasExplicitConnect || cv.plotStyle != Graph::Scatter)
                    graph->setCurveStyle(curveIdx, cv.connectType);

                // Preserve exact 24-bit RGB colors and fractional line widths on the curve pen
                if (QwtPlotCurve *qwtCurve = graph->curve(curveIdx)) {
                    QPen pen = qwtCurve->pen();
                    if (cv.lineColor.isValid())
                        pen.setColor(cv.lineColor);
                    pen.setWidthF(cl.lWidth);
                    qwtCurve->setPen(pen);
                    if (cv.symbolShape > 0
                        && (cv.symbolColor.isValid() || cv.symbolFillColor.isValid())) {
                        QwtSymbol sym = qwtCurve->symbol();
                        if (cv.symbolColor.isValid()) {
                            QPen sp = sym.pen();
                            sp.setColor(cv.symbolColor);
                            sym.setPen(sp);
                        }
                        if (cv.symbolFilled && cv.symbolFillColor.isValid()) {
                            QBrush sb = sym.brush();
                            sb.setColor(cv.symbolFillColor);
                            sb.setStyle(Qt::SolidPattern);
                            sym.setBrush(sb);
                        }
                        qwtCurve->setSymbol(sym);
                    }
                }
            }

            // Axis titles (with ISIJ-clean fallback from column Long Name / Units)
            const QString xTitle = !layer.xAxis.title.isEmpty()
                    ? resolveLegendPlaceholders(layer.xAxis.title, layer.curves, mw, tableMap)
                    : (firstXCol ? firstXCol->formattedAxisTitle(Column::UnitFormat::ISIJSlash)
                                 : QString());
            const QString yTitle = !layer.yAxis.title.isEmpty()
                    ? resolveLegendPlaceholders(layer.yAxis.title, layer.curves, mw, tableMap)
                    : (firstYCol ? firstYCol->formattedAxisTitle(Column::UnitFormat::ISIJSlash)
                                 : QString());
            if (!xTitle.isEmpty())
                graph->setXAxisTitle(xTitle);
            if (!yTitle.isEmpty())
                graph->setYAxisTitle(yTitle);
            if (!layer.x2Axis.title.isEmpty())
                graph->setTopAxisTitle(
                        resolveLegendPlaceholders(layer.x2Axis.title, layer.curves, mw, tableMap));
            if (!layer.y2Axis.title.isEmpty())
                graph->setRightAxisTitle(
                        resolveLegendPlaceholders(layer.y2Axis.title, layer.curves, mw, tableMap));
            if (!layer.title.isEmpty())
                graph->setTitle(resolveLegendPlaceholders(layer.title, layer.curves, mw, tableMap));

            // Axis scales (Linear / Log10). An axis plotting a Date / DateTime / Time column
            // holds Origin date or time values; the curves sit at the astronomical Julian day of
            // the cell's wall clock (ImportOPJU::originAxisValueToPlotCoordinate).
            using AxisKind = ImportOPJU::OriginAxisValueKind;
            auto originAxisKind = [&](const Column *c) {
                if (!c || c->columnMode() != SciDAVis::ColumnMode::DateTime)
                    return AxisKind::Plain;
                return originDateCols.value(c, AxisKind::Plain);
            };
            const AxisKind xKind = originAxisKind(firstXCol);
            const AxisKind yKind = originAxisKind(firstYCol);
            auto applyAxisScale = [&](int qwtAxis, const OpjuAxis &ax) {
                if (!ax.configured)
                    return;
                if (ax.hasRange && std::isfinite(ax.minVal) && std::isfinite(ax.maxVal)
                    && ax.minVal < ax.maxVal) {
                    int st = ax.scaleType;
                    if (st == 1 && (ax.minVal <= 0.0 || ax.maxVal <= 0.0))
                        st = 0; // guard log10 against non-positive bounds
                    const bool horizontal =
                            (qwtAxis == QwtPlot::xBottom || qwtAxis == QwtPlot::xTop);
                    const AxisKind kind =
                            (st == 0) ? (horizontal ? xKind : yKind) : AxisKind::Plain;
                    const double lo = ImportOPJU::originAxisValueToPlotCoordinate(ax.minVal, kind);
                    const double hi = ImportOPJU::originAxisValueToPlotCoordinate(ax.maxVal, kind);
                    graph->setScale(qwtAxis, lo, hi, ax.step, ax.majorTicks, ax.minorTicks, st,
                                    ax.inverted);
                } else if (ax.scaleType == 1) {
                    // Log10 requested without explicit range: keep positive autoscale bounds
                    graph->setScale(qwtAxis, 0.1, 100.0, 0.0, ax.majorTicks, ax.minorTicks, 1,
                                    ax.inverted);
                }
            };
            applyAxisScale(QwtPlot::xBottom, layer.xAxis);
            applyAxisScale(QwtPlot::yLeft, layer.yAxis);
            if (layer.x2Axis.configured)
                applyAxisScale(QwtPlot::xTop, layer.x2Axis);
            if (layer.y2Axis.configured)
                applyAxisScale(QwtPlot::yRight, layer.y2Axis);

            // Grid lines
            if (Grid *grid = graph->grid()) {
                grid->enableX(layer.xAxis.showMajorGrid);
                grid->enableXMin(layer.xAxis.showMinorGrid);
                grid->enableY(layer.yAxis.showMajorGrid);
                grid->enableYMin(layer.yAxis.showMinorGrid);
            }

            // Legend & annotations
            if (!layer.legendText.isEmpty()) {
                const QString leg = resolveLegendPlaceholders(layer.legendText, layer.curves, mw,
                                                              tableMap);
                if (!leg.trimmed().isEmpty())
                    graph->newLegend(leg);
            }
            for (const QString &ann : layer.annotations) {
                const QString resolved = resolveLegendPlaceholders(ann, layer.curves, mw, tableMap);
                if (!resolved.trimmed().isEmpty())
                    graph->newLegend(resolved);
            }

            graph->setAutoscaleFonts(mw->autoScaleFonts);
            graph->setIgnoreResizeEvents(!mw->autoResizeLayers);
        }

        if (!g.hidden) {
            ml->move(QPoint(graphVisCount * 24 + xoffset * kObjectXOffset, graphVisCount * 24));
            ++graphVisCount;
            ml->show();
            ml->arrangeLayers(true, true);
            ml->fitLayersToPage(); // arrangeLayers() leaves layers larger than the page
        } else {
            ml->show();
            ml->arrangeLayers(true, true);
            ml->fitLayersToPage(); // arrangeLayers() leaves layers larger than the page
            mw->hideWindow(ml);
        }
        if (!g.folderPath.isEmpty())
            windowFolderAssignments.append(qMakePair(static_cast<MyWidget *>(ml), g.folderPath));
        if (requestedCurves > 0 && addedCurves == 0)
            ++stats.graphsSkipped;
        ++stats.graphsImported;
    }

    // 5. Reconstruct Folder Hierarchy
    Folder *baseFolder = mw->currentFolder() ? mw->currentFolder() : mw->projectFolder();
    if (baseFolder) {
        if (!proj.rootFolderName.isEmpty() && baseFolder == mw->projectFolder()) {
            if (auto *item = dynamic_cast<FolderListItem *>(mw->folders.topLevelItem(0))) {
                item->setText(0, proj.rootFolderName);
                if (item->folder())
                    item->folder()->setName(proj.rootFolderName);
            }
        }

        QHash<QString, Folder *> folderByPath;
        folderByPath.insert(QStringLiteral("/"), baseFolder);
        {
            QSignalBlocker sbFolders(&mw->folders);
            for (const OpjuFolderNode &fn : proj.rootSubfolders)
                createFolderSubtree(mw, baseFolder, fn, folderByPath, stats.foldersImported);

            for (const auto &assign : windowFolderAssignments) {
                Folder *target = ensureFolderPath(mw, baseFolder, assign.second, folderByPath,
                                                  stats.foldersImported);
                moveWindowToFolder(baseFolder, target, assign.first);
            }
            for (const OpjuFolderNode &fn : proj.rootSubfolders)
                moveFolderRefWindows(baseFolder, fn, folderByPath);
        }

        if (!baseFolder->folders().isEmpty())
            mw->folders.setVisible(true);
        mw->changeFolder(baseFolder, true);
    }

    return true;
}

// ---------------------------------------------------------------------------
// Native OriginPro 2018-2026 CPYUA Binary .opju Parser
//
// <"CPYUA ..."> <u32 S> 0A <S bytes> 0A <5 bytes>, then the datasets, "00 00 00 00 00 0A", then the
// windows. A header block is <80> <LEB128 length> <run-length coded bytes>. A dataset is a header
// block, a descriptor <18> <u64 size> <u64 packed size> <8 bytes> 0A, the cells and 4 blobs
// (<LEB128 length> <bytes> [0A when not empty]; the first is a storage tree).
// ---------------------------------------------------------------------------

//! Run-length code of the header blocks: 01..7F = that many literal bytes, 80..BF = (c & 3F) + 3
//! zero bytes, C0..FF = (c & 3F) + 3 copies of the next byte.
bool decodeCpyuaRle(const QByteArray &src, qint64 offset, qint64 compLen, QByteArray &out)
{
    out.clear();
    if (offset < 0 || compLen < 0 || compLen > src.size() || offset > src.size() - compLen)
        return false;
    const auto *p = reinterpret_cast<const unsigned char *>(src.constData() + offset);
    qint64 i = 0;
    constexpr int kMaxDecoded = 64 * 1024;
    while (i < compLen) {
        const unsigned char c = p[i++];
        const int count = (c & 0x80U) ? static_cast<int>(c & 0x3FU) + 3 : static_cast<int>(c);
        if (count == 0 || out.size() + count > kMaxDecoded)
            return false;
        if (c < 0x80U) {
            if (i + count > compLen)
                return false;
            out.append(reinterpret_cast<const char *>(p + i), count);
            i += count;
        } else if (c < 0xC0U) {
            out.append(count, '\0');
        } else {
            if (i >= compLen)
                return false;
            out.append(count, static_cast<char>(p[i++]));
        }
    }
    return true;
}

bool readLeb128(const unsigned char *buf, qint64 len, qint64 &pos, quint64 &out)
{
    out = 0;
    unsigned int shift = 0;
    while (pos < len && shift < 63) {
        const unsigned char b = buf[pos++];
        out |= static_cast<quint64>(b & 0x7FU) << shift;
        if ((b & 0x80U) == 0)
            return true;
        shift += 7;
    }
    return false;
}

bool readCpyuaConstDouble(const unsigned char *buf, qint64 len, qint64 &pos, double &out)
{
    if (pos >= len)
        return false;
    const unsigned char vc = buf[pos++];
    const double qnan = std::numeric_limits<double>::quiet_NaN();
    if (vc == 0x00U || vc == 0x65U) {
        out = qnan;
        return true;
    }
    if (vc == 0x64U) {
        out = 0.0;
        return true;
    }
    if (vc == 0x50U) {
        if (pos + 8 > len)
            return false;
        quint64 bits = 0;
        for (int b = 0; b < 8; ++b)
            bits |= static_cast<quint64>(buf[pos + b]) << (8 * b);
        pos += 8;
        std::memcpy(&out, &bits, sizeof(double));
        if (isOriginMissingDouble(out))
            out = qnan;
        return true;
    }
    // Compact high-byte double literals: 0x11(1B), 0x1a(2B), 0x23(3B), 0x2c(4B),
    // 0x35(5B), 0x3e(6B), 0x47(7B) -> vc = 9 * nb + 8
    if (vc >= 0x11U && vc <= 0x47U && ((vc - 0x08U) % 9U == 0U)) {
        const int nb = static_cast<int>((vc - 0x08U) / 9U);
        if (pos + nb > len)
            return false;
        unsigned char raw8[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
        for (int b = 0; b < nb; ++b)
            raw8[8 - nb + b] = buf[pos + b];
        pos += nb;
        std::memcpy(&out, raw8, sizeof(double));
        if (isOriginMissingDouble(out))
            out = qnan;
        return true;
    }
    return false;
}

//! The FCM / DFCM predictor tables of decodeCpyuaFpcChunk(), kept for a whole dataset payload:
//! allocating and zeroing two 2^preds tables (8 MiB each for preds = 20) for every run tag made a
//! tiny file of thousands of 1-value FPC runs take minutes. Every chunk still starts from zeroed
//! tables: the entries a chunk wrote are listed and cleared before the next chunk.
struct CpyuaFpcTables
{
    QVector<quint64> fcm;
    QVector<quint64> dfcm;
    QVector<int> touchedFcm;
    QVector<int> touchedDfcm;
    bool fullClear = false;

    void prepare(int tableSize)
    {
        if (fcm.size() < tableSize) {
            fcm.fill(0ULL, tableSize);
            dfcm.fill(0ULL, tableSize);
            touchedFcm.clear();
            touchedDfcm.clear();
            fullClear = false;
            return;
        }
        // Clearing every touched entry costs as much as the chunk that wrote them; past an
        // eighth of the tables one fill is cheaper.
        if (fullClear || touchedFcm.size() > fcm.size() / 8) {
            std::fill(fcm.begin(), fcm.end(), 0ULL);
            std::fill(dfcm.begin(), dfcm.end(), 0ULL);
        } else {
            for (int i : touchedFcm)
                fcm[i] = 0ULL;
            for (int i : touchedDfcm)
                dfcm[i] = 0ULL;
        }
        touchedFcm.clear();
        touchedDfcm.clear();
        fullClear = false;
    }
};

bool decodeCpyuaFpcChunk(const unsigned char *buf, qint64 len, qint64 &pos, int count, int preds,
                         QVector<double> &out, CpyuaFpcTables &tables)
{
    if (preds < 1 || preds > 20 || count < 0)
        return false;
    const quint64 tableSize = 1ULL << preds;
    const quint64 mask = tableSize - 1ULL;
    // Each value is at least half a code byte: a count the payload cannot hold is rejected
    // before the tables are prepared.
    if (static_cast<quint64>(count) > 2ULL * static_cast<quint64>(std::max<qint64>(0, len - pos)))
        return false;
    tables.prepare(static_cast<int>(tableSize));
    quint64 *fcm = tables.fcm.data();
    quint64 *dfcm = tables.dfcm.data();
    quint64 hash1 = 0, hash2 = 0, lastval = 0;
    const double qnan = std::numeric_limits<double>::quiet_NaN();

    int i = 0;
    while (i < count) {
        if (pos >= len)
            return false;
        const unsigned char code = buf[pos++];
        for (int shift : { 0, 4 }) {
            if (i >= count)
                break;
            const unsigned int nib = (code >> shift) & 0x0FU;
            const bool useDfcm = (nib & 0x08U) != 0U;
            int nbytes = static_cast<int>(nib & 0x07U);
            if (nbytes >= 4)
                nbytes += 1;
            if (pos + nbytes > len)
                return false;
            const quint64 pred = useDfcm ? (dfcm[hash2] + lastval) : fcm[hash1];
            quint64 xorVal = 0;
            for (int b = 0; b < nbytes; ++b)
                xorVal |= static_cast<quint64>(buf[pos + b]) << (8 * b);
            pos += nbytes;
            const quint64 val = pred ^ xorVal;
            fcm[hash1] = val;
            const quint64 diff = val - lastval;
            dfcm[hash2] = diff;
            if (!tables.fullClear) {
                if (tables.touchedFcm.size() > tables.fcm.size() / 8) {
                    tables.fullClear = true;
                    tables.touchedFcm.clear();
                    tables.touchedDfcm.clear();
                } else {
                    tables.touchedFcm.append(static_cast<int>(hash1));
                    tables.touchedDfcm.append(static_cast<int>(hash2));
                }
            }
            hash1 = ((hash1 << 6) ^ (val >> 48)) & mask;
            hash2 = ((hash2 << 2) ^ (diff >> 40)) & mask;
            lastval = val;

            double dv = qnan;
            std::memcpy(&dv, &val, sizeof(double));
            out.append(isOriginMissingDouble(dv) ? qnan : dv);
            ++i;
        }
    }
    return true;
}

//! The cells of one CPYUA dataset. \c texts is empty for a dataset without text cells; otherwise it
//! has one entry per row (null = no text in that cell) and \c numbers is NaN there.
struct CpyuaCells
{
    QVector<double> numbers;
    QVector<QString> texts;
    //! cells that may still be decoded; \c budgetExceeded is set when only this limit is too small
    //! (a dataset longer than a worksheet is just not readable)
    quint64 maxCells = static_cast<quint64>(kMaxWorksheetRows);
    bool budgetExceeded = false;

    bool fits(quint64 add)
    {
        const quint64 have = static_cast<quint64>(numbers.size());
        const quint64 sheetRows = static_cast<quint64>(kMaxWorksheetRows);
        if (add > sheetRows || have + add > sheetRows)
            return false;
        if (have + add <= maxCells)
            return true;
        budgetExceeded = true;
        return false;
    }
    void appendText(const QString &text)
    {
        while (texts.size() < numbers.size())
            texts.append(QString());
        texts.append(text);
        numbers.append(std::numeric_limits<double>::quiet_NaN());
    }
    void truncate(int rows)
    {
        if (rows < numbers.size())
            numbers.resize(rows);
        if (rows < texts.size())
            texts.resize(rows);
    }
};

//! The text pool of a dataset whose text cells are offsets (payload type 04).
struct CpyuaTextPool
{
    QByteArray bytes; //!< NUL-separated strings; the offset 1 is the first byte
    QHash<quint64, QString> cache;

    //! offset 0 = empty cell. Only the start of a string is accepted (a file could otherwise ask
    //! for every tail of one long string).
    bool textAt(quint64 offset, const QString &hint, QString &out)
    {
        out = QString();
        if (offset == 0)
            return true;
        if (offset > static_cast<quint64>(bytes.size()))
            return false;
        const int start = static_cast<int>(offset) - 1;
        if (start > 0 && bytes[start - 1] != '\0')
            return false;
        const auto it = cache.constFind(offset);
        if (it != cache.constEnd()) {
            out = it.value();
            return true;
        }
        int end = bytes.indexOf('\0', start);
        if (end < 0)
            end = bytes.size();
        out = decodeTextBytes(bytes.mid(start, end - start), hint);
        cache.insert(offset, out);
        return true;
    }
};

//! LZ4 block (no frame) of a known decoded size.
bool decodeLz4Block(const unsigned char *src, qint64 len, qint64 outSize, QByteArray &out)
{
    out.clear();
    if (outSize < 0 || outSize > 256LL * 1024 * 1024 || outSize > 255 * len + 64)
        return false;
    out.reserve(static_cast<int>(outSize));
    qint64 i = 0;
    auto readLength = [&](qint64 base, qint64 &length) {
        length = base;
        if (base != 15)
            return true;
        while (i < len) {
            const unsigned char b = src[i++];
            length += b;
            if (b != 255U)
                return length <= outSize;
        }
        return false;
    };
    while (i < len) {
        const unsigned char token = src[i++];
        qint64 count = 0;
        if (!readLength(token >> 4, count) || count > len - i || out.size() + count > outSize)
            return false;
        out.append(reinterpret_cast<const char *>(src + i), static_cast<int>(count));
        i += count;
        if (i == len)
            break; // the last sequence has no match
        if (len - i < 2)
            return false;
        const int distance = src[i] | (src[i + 1] << 8);
        i += 2;
        if (!readLength(token & 0x0F, count))
            return false;
        count += 4;
        if (distance == 0 || distance > out.size() || out.size() + count > outSize)
            return false;
        for (qint64 k = 0; k < count; ++k)
            out.append(out.at(out.size() - distance));
    }
    return out.size() == outSize;
}

//! Reads the text pool from the storage tree of a dataset; \c pool stays empty when there is none.
void readCpyuaTextPool(const QByteArray &storage, CpyuaTextPool &pool)
{
    const QByteArray key("_MSER_STRINGS_PSET");
    const int at = storage.indexOf(key);
    if (at < 0)
        return;
    // <05 01> <LEB128 size> <1 byte>, then `size` bytes: <u32 decoded size> <LZ4 block>
    const auto *buf = reinterpret_cast<const unsigned char *>(storage.constData());
    const qint64 len = storage.size();
    qint64 pos = at + key.size();
    quint64 size = 0;
    quint32 decodedSize = 0;
    if (pos + 2 > len || buf[pos] != 0x05U || buf[pos + 1] != 0x01U)
        return;
    pos += 2;
    if (!readLeb128(buf, len, pos, size) || size < 5 || size >= static_cast<quint64>(len - pos)
        || !readU32LE(storage, pos + 1, decodedSize))
        return;
    QByteArray decoded;
    if (!decodeLz4Block(buf + pos + 5, static_cast<qint64>(size) - 4, decodedSize, decoded))
        return;
    constexpr int kPoolHeader = 24;
    pool.bytes = decoded.mid(kPoolHeader);
}

//! Decodes \c count cells of a tag stream: an odd tag t = (t + 1) / 2 cells one by one, an even
//! tag = t / 2 copies of the next cell.
bool decodeCpyuaNumberRun(const unsigned char *buf, qint64 len, qint64 &pos, quint64 count,
                          CpyuaCells &out, CpyuaFpcTables &fpcTables)
{
    const double qnan = std::numeric_limits<double>::quiet_NaN();
    quint64 got = 0;
    while (got < count) {
        quint64 tag = 0;
        if (!readLeb128(buf, len, pos, tag) || tag == 0)
            return false;
        const quint64 rc = (tag >> 1) + (tag & 1ULL);
        if (!out.fits(rc))
            return false;
        if ((tag & 1ULL) && rc > 1) {
            if (pos >= len)
                return false;
            const int preds = static_cast<int>(buf[pos++]);
            if (!decodeCpyuaFpcChunk(buf, len, pos, static_cast<int>(rc), preds, out.numbers,
                                     fpcTables))
                return false;
        } else {
            double v = qnan;
            if (!readCpyuaConstDouble(buf, len, pos, v))
                return false;
            for (quint64 k = 0; k < rc; ++k)
                out.numbers.append(v);
        }
        got += rc;
    }
    return got == count;
}

//! A text cell: <LEB128 length> <bytes>, or an offset into \c pool.
bool readCpyuaText(const QByteArray &data, qint64 &pos, CpyuaTextPool *pool, const QString &hint,
                   QString &out)
{
    const auto *buf = reinterpret_cast<const unsigned char *>(data.constData());
    quint64 v = 0;
    if (!readLeb128(buf, data.size(), pos, v))
        return false;
    if (pool)
        return pool->textAt(v, hint, out);
    if (v > static_cast<quint64>(data.size() - pos))
        return false;
    out = v ? decodeTextBytes(data.mid(static_cast<int>(pos), static_cast<int>(v)), hint)
            : QString();
    pos += static_cast<qint64>(v);
    return true;
}

//! The same tag stream as decodeCpyuaNumberRun(), of text cells.
bool decodeCpyuaTextRun(const QByteArray &pay, qint64 &pos, quint64 count, CpyuaTextPool *pool,
                        const QString &hint, CpyuaCells &out)
{
    const auto *buf = reinterpret_cast<const unsigned char *>(pay.constData());
    quint64 got = 0;
    while (got < count) {
        quint64 tag = 0;
        if (!readLeb128(buf, pay.size(), pos, tag) || tag == 0)
            return false;
        const quint64 rc = (tag >> 1) + (tag & 1ULL);
        if (!out.fits(rc))
            return false;
        QString text;
        for (quint64 k = 0; k < rc; ++k) {
            if ((k == 0 || (tag & 1ULL)) && !readCpyuaText(pay, pos, pool, hint, text))
                return false;
            out.appendText(text);
        }
        got += rc;
    }
    return got == count;
}

//! Decodes the packed cells of a dataset: <05 | 04> <LEB128 rows>, then one tag stream of numbers,
//! or for a text & numeric column (\c mixed) entries of FF FF <LEB128 count> <kind> <tag stream>
//! and <kind> 00 <cell>, closed by CE FA. kind 0 = numbers, 1 = texts (type 04: pool offsets).
bool decodeCpyuaPayload(const QByteArray &pay, bool mixed, CpyuaTextPool &pool,
                        const QString &textHint, CpyuaCells &out)
{
    const auto *buf = reinterpret_cast<const unsigned char *>(pay.constData());
    const qint64 len = pay.size();
    if (len < 2 || (buf[0] != 0x05U && buf[0] != 0x04U))
        return false;
    CpyuaTextPool *textPool = buf[0] == 0x04U ? &pool : nullptr;
    qint64 pos = 1;
    quint64 totalRows = 0;
    if (!readLeb128(buf, len, pos, totalRows) || !out.fits(totalRows))
        return false;
    out.numbers.reserve(static_cast<int>(std::min<quint64>(totalRows, 1000000ULL)));

    CpyuaFpcTables fpcTables; // allocated by the first FPC run, reused by the next ones
    if (!mixed)
        return !textPool && decodeCpyuaNumberRun(buf, len, pos, totalRows, out, fpcTables);

    while (pos + 2 <= len) {
        if (buf[pos] == 0xCEU && buf[pos + 1] == 0xFAU)
            return static_cast<quint64>(out.numbers.size()) == totalRows;
        const bool run = buf[pos] == 0xFFU && buf[pos + 1] == 0xFFU;
        quint64 count = 1;
        if (run) {
            pos += 2;
            if (!readLeb128(buf, len, pos, count) || pos >= len)
                return false;
        }
        const unsigned char kind = buf[pos++];
        if (kind > 0x01U || (!run && buf[pos++] != 0x00U))
            return false;
        if (run) {
            if (kind == 0x01U ? !decodeCpyuaTextRun(pay, pos, count, textPool, textHint, out)
                              : !decodeCpyuaNumberRun(buf, len, pos, count, out, fpcTables))
                return false;
        } else if (!out.fits(1)) {
            return false;
        } else if (kind == 0x01U) {
            QString text;
            if (!readCpyuaText(pay, pos, textPool, textHint, text))
                return false;
            out.appendText(text);
        } else {
            double v = std::numeric_limits<double>::quiet_NaN();
            if (!readCpyuaConstDouble(buf, len, pos, v))
                return false;
            out.numbers.append(v);
        }
    }
    return false;
}

// Windows code page number -> QTextCodec name hint for decodeTextBytes(). 0 (or an unknown
// page) returns an empty hint = automatic detection (UTF-8, then Shift-JIS/CP932).
QString cpyuaCodecHint(int codePage)
{
    switch (codePage) {
    case 932:
        return QStringLiteral("Shift-JIS");
    case 936:
        return QStringLiteral("GBK");
    case 949:
        return QStringLiteral("EUC-KR");
    case 950:
        return QStringLiteral("Big5");
    case 65001:
        return QStringLiteral("UTF-8");
    default:
        break;
    }
    if (codePage <= 0)
        return QString();
    const QString candidates[] = { QStringLiteral("windows-%1").arg(codePage),
                                   QStringLiteral("CP%1").arg(codePage),
                                   QStringLiteral("IBM%1").arg(codePage) };
    for (const QString &name : candidates) {
        if (QTextCodec::codecForName(name.toUtf8()))
            return name;
    }
    return QString();
}

//! The cells of a column with texts as in the .opj import: it is Text, unless its texts are missing
//! value tokens ("--") or at least 5 cells and 90 % of the cells are numbers; then the texts are kept
//! as the texts of empty cells.
void fillCpyuaColumnCells(const CpyuaCells &cells, OpjuColumn &col)
{
    int numberCells = 0, textCells = 0, missingTexts = 0;
    for (int r = 0; r < cells.numbers.size(); ++r) {
        const QString text = cells.texts.value(r);
        if (std::isfinite(cells.numbers[r]))
            ++numberCells;
        else if (!text.isEmpty())
            ++(AsciiTableImportFilter::isMissingDataToken(text) ? missingTexts : textCells);
    }
    const bool setAsText = textCells > 0
            ? (numberCells < 5 || qint64(numberCells) * 10 < qint64(numberCells + textCells) * 9)
            : (missingTexts > 0 && numberCells == 0);
    if (!setAsText) {
        col.dataType = OpjuDataType::Double;
        col.hasNumeric = true;
        col.numericValues = cells.numbers;
        for (int r = 0; r < cells.texts.size(); ++r) {
            if (!cells.texts[r].trimmed().isEmpty())
                col.mixedTexts.insert(QString::number(r), cells.texts[r]);
        }
        return;
    }
    col.dataType = OpjuDataType::Text;
    col.hasText = true;
    col.textValues = cells.texts;
    col.textValues.resize(cells.numbers.size());
    const QLocale locale;
    for (int r = 0; r < cells.numbers.size(); ++r) {
        if (std::isfinite(cells.numbers[r]))
            col.textValues[r] = locale.toString(cells.numbers[r], 'g', 16);
    }
}

// `codePage` selects the 8-bit text encoding of column names / comments (Windows code page
// number, e.g. 932 = Shift-JIS); 0 keeps the automatic detection used so far.
bool parseCpyuaOpjuBuffer(const QByteArray &data, OpjuProject &proj, QString *outErr,
                          int codePage = 0)
{
    proj.isCpyuaContainer = true;
    const QString textHint = cpyuaCodecHint(codePage);
    if (data.size() < 64 || !data.startsWith("CPYU")) {
        if (outErr)
            *outErr = QObject::tr("Invalid CPYUA .opju header.");
        return false;
    }
    const auto *bytes = reinterpret_cast<const unsigned char *>(data.constData());
    const qint64 fileSize = data.size();

    // The global header <u32 size> 0A: 0x7C bytes in recent files, 0x7B in older ones.
    qint64 pos = -1;
    for (int at = data.indexOf(QByteArray("\0\0\0\x0a", 4)); at >= 0;
         at = data.indexOf(QByteArray("\0\0\0\x0a", 4), at + 1)) {
        const int size = at > 0 ? bytes[at - 1] : 0;
        if (size >= 0x70 && size <= 0x90) {
            pos = static_cast<qint64>(at) + 4 + size + 1 + 5;
            break;
        }
    }
    if (pos < 0) {
        if (outErr)
            *outErr = QObject::tr("Could not locate Origin global header in CPYUA .opju file.");
        return false;
    }
    if (pos >= fileSize) {
        if (outErr)
            *outErr = QObject::tr("Truncated CPYUA .opju file after global header.");
        return false;
    }
    // Cells the datasets may still decode to: run tags let each tiny dataset expand to
    // kMaxWorksheetRows values, so a hundred of them asked for 20 GB.
    qint64 cellsLeft = g_opjuParseCellBudget;

    struct RawCpyuaDataset
    {
        int oneBasedId = 0;
        QString fullName; // "Book_Col", "Book_Col@2" (second sheet) or the name of a matrix
        QString tableName;
        QString colName;
        int sheet = 1;
        CpyuaCells cells;
        bool skipped = false;
        bool hasMetadata = false;
        int order = std::numeric_limits<int>::max(); // position of its column in the window
        bool isMatrix = false;
        int matrixCols = 0, matrixRows = 0;
        SciDAVis::PlotDesignation designation = SciDAVis::Y;
        QString longName;
        QString units;
        QString comment;
    };
    QVector<RawCpyuaDataset> datasets;

    // <80> <LEB128 length> <run-length coded bytes>; returns the position after it, or -1
    auto readHeaderBlock = [&](qint64 p, QByteArray &decoded) -> qint64 {
        if (p < 0 || p + 3 > fileSize || bytes[p] != 0x80U)
            return -1;
        qint64 q = p + 1;
        quint64 packed = 0;
        if (!readLeb128(bytes, fileSize, q, packed) || packed < 12 || packed > 4096
            || !decodeCpyuaRle(data, q, static_cast<qint64>(packed), decoded))
            return -1;
        return q + static_cast<qint64>(packed);
    };
    // <LEB128 length> <bytes> [0A when not empty]; returns the position after it, or -1
    auto readBlob = [&](qint64 p, QByteArray *blob) -> qint64 {
        quint64 length = 0;
        if (p < 0 || !readLeb128(bytes, fileSize, p, length)
            || length > static_cast<quint64>(fileSize - p))
            return -1;
        if (blob)
            *blob = data.mid(static_cast<int>(p), static_cast<int>(length));
        p += static_cast<qint64>(length);
        if (length == 0)
            return p;
        return (p < fileSize && bytes[p] == 0x0AU) ? p + 1 : -1;
    };
    constexpr int kDatasetHeader = 0x93;
    constexpr int kDatasetName = 0x58, kDatasetNameLen = 25;
    auto fixedText = [&textHint](const QByteArray &block, int from, int maxLen) -> QString {
        const QByteArray field = block.mid(from, maxLen);
        const int nul = field.indexOf('\0');
        return decodeTextBytes(nul < 0 ? field : field.left(nul), textHint).trimmed();
    };
    auto readDatasetHeader = [&](qint64 p, QByteArray &hdr) -> qint64 {
        const qint64 after = readHeaderBlock(p, hdr);
        // <18> <24 bytes> 0A follows
        return (after > 0 && hdr.size() == kDatasetHeader && after + 26 <= fileSize
                && bytes[after] == 0x18U && bytes[after + 25] == 0x0AU
                && static_cast<unsigned char>(hdr[kDatasetName]) > 0x20U)
                ? after
                : -1;
    };

    // 1. The datasets. One that cannot be decoded keeps its slot (the windows refer to datasets by
    //    number); after one whose extent is not known, the walk resumes at the next dataset header.
    qint64 metaStart = pos;
    while (pos + 2 < fileSize && bytes[pos] == 0x80U) {
        const qint64 blockStart = pos;
        QByteArray hdr;
        const qint64 afterHdr = readDatasetHeader(pos, hdr);
        RawCpyuaDataset ds;
        ds.oneBasedId = datasets.size() + 1;
        qint64 end = -1;
        if (afterHdr > 0) {
            ds.fullName = fixedText(hdr, kDatasetName, kDatasetNameLen);
            const auto *h = reinterpret_cast<const unsigned char *>(hdr.constData());
            const bool isTextType = (h[0x16] & 0x20U) != 0U;
            const bool mixed = (h[0x17] & 0x01U) != 0U;
            const int valueSize = h[0x3D];
            quint32 usedRows = 0;
            readU32LE(hdr, 0x21, usedRows);
            quint64 packedSize = 0;
            readU64LE(data, afterHdr + 9, packedSize);
            const qint64 payloadPos = afterHdr + 26;
            qint64 afterPayload = -1;
            bool decoded = false;
            CpyuaCells &cells = ds.cells;
            cells.maxCells = static_cast<quint64>(cellsLeft);

            constexpr quint64 kNotPacked = 0x2222222222222222ULL;
            if (packedSize == kNotPacked) {
                // <05> <LEB128 rows>, then the cells: texts, or a tag stream of integers
                qint64 p = payloadPos;
                quint64 rows = 0;
                bool ok = p < fileSize && bytes[p] == 0x05U
                        && readLeb128(bytes, fileSize, ++p, rows) && cells.fits(rows);
                decoded = ok;
                if (ok && isTextType) {
                    QString text;
                    for (quint64 r = 0; ok && r < rows; ++r) {
                        ok = readCpyuaText(data, p, nullptr, textHint, text);
                        if (ok)
                            cells.appendText(text);
                    }
                } else if (ok && (valueSize == 2 || valueSize == 4)) {
                    const bool isUnsigned = h[0x3F] == 8U;
                    while (ok && static_cast<quint64>(cells.numbers.size()) < rows) {
                        quint64 tag = 0;
                        ok = readLeb128(bytes, fileSize, p, tag) && tag != 0;
                        const quint64 rc = (tag >> 1) + (tag & 1ULL);
                        ok = ok && rc <= rows - static_cast<quint64>(cells.numbers.size());
                        double v = 0.0;
                        for (quint64 k = 0; ok && k < rc; ++k) {
                            if (k == 0 || (tag & 1ULL)) {
                                if (valueSize == 2) {
                                    quint16 raw = 0;
                                    ok = readU16LE(data, p, raw);
                                    p += 2;
                                    v = isUnsigned ? double(raw) : double(static_cast<qint16>(raw));
                                } else {
                                    quint64 raw = 0;
                                    ok = readLeb128(bytes, fileSize, p, raw);
                                    // only 0 has been seen: how the sign is coded is not known
                                    decoded = decoded && raw == 0;
                                }
                            }
                            cells.numbers.append(v);
                        }
                    }
                } else {
                    ok = false;
                }
                afterPayload = ok ? p : -1;
                decoded = decoded && ok;
            } else if (packedSize <= static_cast<quint64>(fileSize - payloadPos)) {
                afterPayload = payloadPos + static_cast<qint64>(packedSize);
            }
            QByteArray storage;
            end = readBlob(afterPayload, &storage);
            for (int k = 0; k < 3; ++k)
                end = readBlob(end, nullptr);
            if (end > 0 && packedSize != kNotPacked) {
                CpyuaTextPool pool;
                readCpyuaTextPool(storage, pool);
                // complex numbers (valueSize 16 without texts) are not read
                decoded = (mixed || valueSize == 8)
                        && decodeCpyuaPayload(data.mid(static_cast<int>(payloadPos),
                                                       static_cast<int>(packedSize)),
                                              mixed, pool, textHint, cells);
            }
            cellsLeft -= cells.numbers.size();
            if (cells.budgetExceeded || cellsLeft < 0) {
                if (outErr)
                    *outErr = QObject::tr("The CPYUA .opju file holds more than %1 data cells and "
                                          "cannot be imported.")
                                      .arg(g_opjuParseCellBudget);
                return false;
            }
            ds.skipped = !decoded || end < 0;
            if (ds.skipped)
                cells = CpyuaCells {};
            // The rows past the last used one are the empty rest of the sheet, stored as zeros.
            else if (usedRows <= static_cast<quint32>(cells.numbers.size()))
                cells.truncate(static_cast<int>(usedRows));
        } else {
            ds.skipped = true;
        }

        const int underscore = ds.fullName.lastIndexOf(QLatin1Char('_'));
        ds.tableName = underscore > 0 ? ds.fullName.left(underscore) : ds.fullName;
        ds.colName = underscore > 0 ? ds.fullName.mid(underscore + 1) : ds.fullName;
        const int sheetMark = ds.colName.lastIndexOf(QLatin1Char('@'));
        if (sheetMark > 0) {
            bool isNumber = false;
            const int sheet = ds.colName.mid(sheetMark + 1).toInt(&isNumber);
            if (isNumber && sheet > 0) {
                ds.sheet = sheet;
                ds.colName.truncate(sheetMark);
            }
        }

        if (end < 0) {
            QByteArray next;
            for (qint64 p = blockStart + 1; end < 0 && p + 3 < fileSize; ++p) {
                if (bytes[p] == 0x80U && readDatasetHeader(p, next) > 0)
                    end = p;
            }
        }
        datasets.append(ds);
        metaStart = end > 0 ? end : blockStart + 1;
        if (end < 0)
            break;
        pos = end;
    }

    if (datasets.isEmpty()) {
        if (outErr)
            *outErr = QObject::tr("No readable datasets found in CPYUA .opju file.");
        return false;
    }

    // 2. The windows: a window block (195 bytes), then per sheet a layer block (361 or 385 bytes)
    //    and per column a record (515 or 519 bytes) <10> .. <u16 dataset number at 4> ..
    //    <designation at 0x11> <short name at 0x12>, a storage blob and the label blob
    //    <length> "Long Name\r\nUnits\r\nComments".
    QSet<QString> dataWindowNames;
    for (const RawCpyuaDataset &ds : datasets)
        dataWindowNames.insert(ds.tableName.toLower());
    QSet<QString> graphNames;
    QString windowName;
    int windowMatrices = 0;
    int layerIndex = 0, layerCols = 0, layerRows = 0;
    int columnOrder = 0;
    int seqShift = 0;

    auto isColumnOf = [](const RawCpyuaDataset &cand, const QString &window, const QString &sn) {
        if (cand.fullName.isEmpty())
            return false;
        if (cand.tableName.compare(window, Qt::CaseInsensitive) == 0
            && cand.colName.compare(sn, Qt::CaseInsensitive) == 0)
            return true;
        // the name field of a dataset holds 24 characters
        return cand.fullName.size() >= kDatasetNameLen - 1
                && (window + QLatin1Char('_') + sn).startsWith(cand.fullName, Qt::CaseInsensitive);
    };

    QByteArray block;
    for (qint64 p = metaStart; p + 4 < fileSize; ++p) {
        if (bytes[p] != 0x80U)
            continue;
        const qint64 after = readHeaderBlock(p, block);
        if (after < 0)
            continue;
        const auto *b = reinterpret_cast<const unsigned char *>(block.constData());

        if (block.size() >= 180 && block.size() <= 220 && b[0] == 0 && b[1] == 0 && b[2] > 0x20U) {
            const QString name = fixedText(block, 2, 25);
            const QString templateName = fixedText(block, 0x45, 32);
            if (name.isEmpty() || templateName.isEmpty())
                continue;
            windowName = name;
            windowMatrices = 0;
            layerIndex = layerCols = layerRows = 0;
            if (!dataWindowNames.contains(name.toLower())
                && templateName.compare(QLatin1String("ORIGIN"), Qt::CaseInsensitive) != 0)
                graphNames.insert(name.toLower());
            p = after - 1;
            continue;
        }
        if (block.size() >= 340 && block.size() <= 400) {
            ++layerIndex;
            layerCols = b[0x2B] | (b[0x2C] << 8);
            layerRows = b[0x52] | (b[0x53] << 8);
            continue;
        }
        if (block.size() < 500 || block.size() > 540 || b[0] != 0x10U)
            continue;

        const int dsId = b[4] | (b[5] << 8);
        const QString sn = fixedText(block, 0x12, 12);
        int target = dsId - 1;
        if (target >= 0 && target < datasets.size()
            && (datasets[target].fullName.compare(windowName, Qt::CaseInsensitive) == 0
                || datasets[target].fullName.compare(windowName + QLatin1Char('_') + sn,
                                                     Qt::CaseInsensitive)
                        == 0)
            && !windowName.isEmpty() && !datasets[target].hasMetadata
            && static_cast<qint64>(layerCols) * layerRows > 0
            && (sn.isEmpty() || windowMatrices > 0)) {
            // the values of a matrix object: the dataset has the name of the window
            RawCpyuaDataset &ds = datasets[target];
            ds.hasMetadata = true;
            ds.isMatrix = true;
            ds.matrixCols = layerCols;
            ds.matrixRows = layerRows;
            ds.tableName = windowName;
            ds.sheet = ++windowMatrices;
            p = after - 1;
            continue;
        }
        if (sn.isEmpty())
            continue; // a curve of a graph

        const bool exact = target >= 0 && target < datasets.size()
                && isColumnOf(datasets[target], windowName, sn);
        if (exact && datasets[target].hasMetadata)
            continue;
        if (!exact) {
            // the numbers are shifted when a damaged part of the file hid some datasets
            target = dsId - seqShift - 1;
            if (target < 0 || target >= datasets.size() || datasets[target].hasMetadata
                || !isColumnOf(datasets[target], windowName, sn)) {
                target = -1;
                for (int j = 0; j < datasets.size() && j < dsId && target < 0; ++j) {
                    if (!datasets[j].hasMetadata && isColumnOf(datasets[j], windowName, sn))
                        target = j;
                }
                if (target < 0)
                    continue;
                seqShift = dsId - datasets[target].oneBasedId;
            }
        }

        RawCpyuaDataset &ds = datasets[target];
        ds.hasMetadata = true;
        ds.order = columnOrder++;
        ds.tableName = windowName;
        ds.colName = sn;
        if (ds.fullName.size() >= kDatasetNameLen - 1 && layerIndex > 0)
            ds.sheet = layerIndex; // the sheet number may be cut off
        switch (b[0x11]) {
        case 0x03U:
            ds.designation = SciDAVis::X;
            break;
        case 0x05U:
            ds.designation = SciDAVis::Z;
            break;
        case 0x02U:
            ds.designation = SciDAVis::yErr;
            break;
        case 0x06U:
            ds.designation = SciDAVis::xErr;
            break;
        case 0x01U:
        case 0x04U:
            ds.designation = SciDAVis::noDesignation;
            break;
        default:
            ds.designation = SciDAVis::Y;
            break;
        }

        QByteArray label;
        const qint64 afterLabel = readBlob(readBlob(after, nullptr), &label);
        if (afterLabel > 0 && !label.isEmpty()) {
            qint64 at = 0;
            quint64 length = 0;
            if (readLeb128(reinterpret_cast<const unsigned char *>(label.constData()), label.size(),
                           at, length)
                && length <= static_cast<quint64>(label.size() - at)) {
                QByteArray text = label.mid(static_cast<int>(at), static_cast<int>(length));
                const int nul = text.indexOf('\0');
                if (nul >= 0)
                    text.truncate(nul);
                const QStringList parts =
                        decodeTextBytes(text, textHint).split(QStringLiteral("\r\n"));
                ds.longName = parts.value(0).trimmed();
                ds.units = parts.value(1).trimmed();
                ds.comment = QStringList(parts.mid(2)).join(QLatin1Char(' ')).trimmed();
            }
        }
        p = after - 1;
    }
    proj.skippedGraphs += graphNames.size();

    // 3. One worksheet per sheet of a workbook ("Book1", "Book1@2" as in the .opj import) with the
    //    columns in the order of the window, and the matrices.
    std::stable_sort(datasets.begin(), datasets.end(),
                     [](const RawCpyuaDataset &a, const RawCpyuaDataset &b) {
                         return a.order < b.order;
                     });
    QHash<QString, int> wsIdxByName;
    for (RawCpyuaDataset &ds : datasets) {
        const QString resolved = ds.sheet > 1
                ? QStringLiteral("%1@%2").arg(ds.tableName).arg(ds.sheet)
                : ds.tableName;
        if (ds.isMatrix) {
            if (ds.skipped
                || static_cast<qint64>(ds.matrixCols) * ds.matrixRows < ds.cells.numbers.size()) {
                ++proj.skippedMatrices;
                continue;
            }
            OpjuMatrix mat;
            mat.name = resolved;
            mat.rows = ds.matrixRows;
            mat.cols = ds.matrixCols;
            mat.values = ds.cells.numbers;
            proj.matrices.append(mat);
            continue;
        }
        if (ds.skipped) {
            ++proj.skippedDatasets;
            continue;
        }
        const QString key = resolved.toLower();
        int wsIdx = wsIdxByName.value(key, -1);
        if (wsIdx < 0) {
            OpjuWorksheet ws;
            ws.workbookName = ds.tableName;
            ws.sheetName = QStringLiteral("Sheet%1").arg(ds.sheet);
            ws.resolvedName = resolved;
            wsIdx = proj.worksheets.size();
            proj.worksheets.append(ws);
            wsIdxByName.insert(key, wsIdx);
        }

        OpjuWorksheet &ws = proj.worksheets[wsIdx];
        bool wsHasNumericX = false;
        for (const OpjuColumn &existing : ws.columns) {
            if (existing.designation == SciDAVis::X) {
                wsHasNumericX = true;
                break;
            }
        }
        OpjuColumn col;
        col.shortName = ds.colName;
        col.longName = ds.longName;
        col.units = ds.units;
        col.comment = ds.comment;
        fillCpyuaColumnCells(ds.cells, col);
        if (ds.hasMetadata)
            col.designation = ds.designation;
        else if (col.hasText)
            col.designation = SciDAVis::noDesignation;
        else
            col.designation = wsHasNumericX ? SciDAVis::Y : SciDAVis::X;
        ws.columns.append(col);
    }

    if (proj.worksheets.isEmpty() && proj.matrices.isEmpty()) {
        if (outErr)
            *outErr = QObject::tr("No readable datasets found in CPYUA .opju file.");
        return false;
    }
    return true;
}

} // namespace

//! Regression-test hook (declared by the regression suite, not in ImportOPJU.h): replaces the
//! number of cells one .opju import may decode in all; a value <= 0 restores the default.
void torigraphSetOpjuParseCellBudgetForTesting(qint64 cells);
void torigraphSetOpjuParseCellBudgetForTesting(qint64 cells)
{
    g_opjuParseCellBudget = cells > 0 ? cells : kMaxOpjuParseCells;
}

void ImportOPJU::setImportedNumbers(Column *col, const QVector<double> &values)
{
    QVector<double> cells = values;
    QList<Interval<int>> empty;
    for (int r = 0; r < cells.size(); ++r) {
        if (std::isfinite(cells[r]))
            continue;
        const int from = r;
        for (; r < cells.size() && !std::isfinite(cells[r]); ++r)
            cells[r] = 0.0;
        empty << Interval<int>(from, r - 1);
    }
    col->replaceValues(0, cells);
    if (cells.size() < col->rowCount())
        empty << Interval<int>(cells.size(), col->rowCount() - 1);
    col->replaceInvalidIntervals(empty);
}

void ImportOPJU::setImportedTexts(Column *col, const QStringList &texts)
{
    QList<Interval<int>> empty;
    for (int r = 0; r < texts.size(); ++r) {
        const int from = r;
        while (r < texts.size() && texts[r].isNull())
            ++r;
        if (r > from)
            empty << Interval<int>(from, r - 1);
    }
    col->replaceTexts(0, texts);
    if (texts.size() < col->rowCount())
        empty << Interval<int>(texts.size(), col->rowCount() - 1);
    col->replaceInvalidIntervals(empty);
}

double ImportOPJU::originDateToPlotCoordinate(double originDate)
{
    // The wall-clock time the value stands for, as a DateTime cell holds it (local wall clock,
    // NumericDateTimeBaseFilter::localWallClock), then PlotCurve's coordinate of that cell.
    const double days = originDate - kJulianDayUnixEpoch;
    if (!std::isfinite(days) || std::fabs(days) > 3.0e6)
        return originDate + kOriginDateAxisShift;
    const double whole = std::floor(days);
    const qint64 ms = std::llround((days - whole) * 86400000.0);
    const QDateTime wall = QDateTime(QDate(1970, 1, 1), QTime(0, 0), Qt::UTC)
                                   .addDays(static_cast<qint64>(whole))
                                   .addMSecs(ms);
    const QDateTime cell = NumericDateTimeBaseFilter::localWallClock(wall);
    if (!cell.isValid())
        return originDate + kOriginDateAxisShift;
    return cell.toMSecsSinceEpoch() / 86400000.0 + 2440587.5;
}

double ImportOPJU::originAxisValueToPlotCoordinate(double value, OriginAxisValueKind kind)
{
    switch (kind) {
    case OriginAxisValueKind::Date:
    case OriginAxisValueKind::DateTime:
        // the cell holds value - 2440587 (days since 1970-01-01 00:00 on the wall clock)
        return originDateToPlotCoordinate(value);
    case OriginAxisValueKind::Time:
        // a Time cell holds the fraction of a day as it is, i.e. that time on 1970-01-01
        // (.opju numeric and text cells, importOPJ's Origin::Time column)
        return originDateToPlotCoordinate(value + kJulianDayUnixEpoch);
    case OriginAxisValueKind::Plain:
        break;
    }
    return value;
}

bool ImportOPJU::isZipOpjuFile(const QString &fileName)
{
    QFile f(fileName);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QByteArray head = f.read(4);
    f.close();
    if (head.size() < 4)
        return false;
    return (head[0] == 'P' && head[1] == 'K'
            && ((head[2] == 0x03 && head[3] == 0x04) || (head[2] == 0x05 && head[3] == 0x06)
                || (head[2] == 0x07 && head[3] == 0x08)));
}

bool ImportOPJU::isCpyuaOpjuFile(const QString &fileName)
{
    QFile f(fileName);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QByteArray head = f.read(5);
    f.close();
    return head.startsWith("CPYU");
}

bool ImportOPJU::isSupportedOpjuFile(const QString &fileName)
{
    return isZipOpjuFile(fileName) || isCpyuaOpjuFile(fileName);
}

bool ImportOPJU::importFile(ApplicationWindow *app, const QString &fileName, QString *outError)
{
    ImportStats stats;
    return importFile(app, fileName, outError, &stats, 0);
}

bool ImportOPJU::importFile(ApplicationWindow *app, const QString &fileName, QString *outError,
                            int codePage)
{
    ImportStats stats;
    return importFile(app, fileName, outError, &stats, codePage);
}

bool ImportOPJU::importFile(ApplicationWindow *app, const QString &fileName, QString *outError,
                            ImportStats *outStats, int codePage, const QString &codecName)
{
    registerOpjuTranslations();
    const QScopedValueRollback<QTextCodec *> chosenCodec(
            g_opjuChosenCodec,
            codecName.trimmed().isEmpty() ? nullptr
                                          : QTextCodec::codecForName(codecName.trimmed().toUtf8()));
    if (!app) {
        if (outError)
            *outError = QStringLiteral("ApplicationWindow is null.");
        return false;
    }

    app->setStatusBarText(QObject::tr("Importing Origin .opju project ..."));

    OpjuProject project;
    QString err;

    if (isCpyuaOpjuFile(fileName)) {
        QFile f(fileName);
        if (f.size() <= 0 || f.size() > kMaxArchiveBytes || !f.open(QIODevice::ReadOnly)) {
            app->setStatusBarText(QString());
            if (outError)
                *outError = QObject::tr("Failed to read CPYUA .opju file '%1'.").arg(fileName);
            return false;
        }
        const QByteArray raw = f.readAll();
        f.close();
        if (!parseCpyuaOpjuBuffer(raw, project, &err, codePage)) {
            app->setStatusBarText(QString());
            if (outError)
                *outError = err;
            return false;
        }
    } else {
        ZipArchive zip;
        if (!zip.open(fileName, &err)) {
            app->setStatusBarText(QString());
            if (outError)
                *outError = QObject::tr("Invalid .opju file: %1").arg(err);
            return false;
        }

        OpjuXmlParser parser(zip, project);
        if (!parser.parseArchive(&err)) {
            bool decodedEmbeddedCpyua = false;
            if (!parser.cellBudgetExceeded()) {
                // Fallback: check if the ZIP contains an embedded CPYUA stream
                for (int i = 0; i < zip.entries().size(); ++i) {
                    QByteArray entryBytes;
                    QString ignored;
                    if (zip.extract(i, entryBytes, &ignored) && entryBytes.startsWith("CPYU")) {
                        project = OpjuProject{};
                        if (parseCpyuaOpjuBuffer(entryBytes, project, &ignored, codePage)) {
                            decodedEmbeddedCpyua = true;
                            break;
                        }
                    }
                }
            }
            if (!decodedEmbeddedCpyua) {
                app->setStatusBarText(QString());
                if (outError)
                    *outError = err;
                return false;
            }
        }
    }

    ImportStats stats;
    // Names given to windows whose Origin name is taken are only valid for this file (importOPJ).
    app->renamedTables.clear();
    const bool ok = materializeProject(app, project, stats);
    app->renamedTables.clear();
    if (stats.graphsSkipped > 0)
        stats.warnings << QObject::tr(
                                  "%1 graph window(s) were skipped (unsupported binary "
                                  "CPYUA/graph layout)")
                                  .arg(stats.graphsSkipped);
    if (stats.matricesSkipped > 0)
        stats.warnings << QObject::tr("%1 matrix window(s) were skipped").arg(stats.matricesSkipped);
    if (stats.datasetsSkipped > 0)
        stats.warnings << QObject::tr("%1 dataset(s) could not be decoded and were skipped")
                                  .arg(stats.datasetsSkipped);
    if (stats.isCpyuaContainer)
        stats.warnings << QObject::tr("Not read from .opju files: graphs, notes, folders, results "
                                      "log, column formulas, cell masks, date and time formats and "
                                      "the X/Y ranges of matrices");

    const QString joinedWarn = stats.warnings.join(QLatin1Char('\n'));
    app->setProperty("torigraph_last_opju_warnings", joinedWarn);
    if (ok && !stats.warnings.isEmpty()) {
        app->showResults(QStringLiteral("[.opju] %1\n%2\n")
                                 .arg(QFileInfo(fileName).fileName(), joinedWarn),
                         app->logWindow.isVisible());
        app->setStatusBarText(stats.warnings.join(QStringLiteral("; ")));
        if (!ApplicationWindow::isNonInteractiveContext(app))
            SafeModal::information(app, QObject::tr("Origin .opju Import"), joinedWarn);
    } else {
        app->setStatusBarText(QString());
    }
    if (outStats)
        *outStats = stats;
    if (!ok && outError && outError->isEmpty())
        *outError = QObject::tr("Failed to construct ToriGraph windows from .opju project.");
    return ok;
}
