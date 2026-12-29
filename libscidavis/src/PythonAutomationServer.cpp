/***************************************************************************
    File                 : PythonAutomationServer.cpp
    Project              : ToriGraph (SciDAVis)
    --------------------------------------------------------------------
    Description          : Headless JSON-RPC 2.0 Automation Server (TCP &
                           Named Pipe) and In-App Python Automation Console
 ***************************************************************************/
#ifdef _MSC_VER
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif

#include "PythonAutomationServer.h"
#include "PythonAutomationServer_Internal.h"

#ifdef _MSC_VER
#pragma warning(disable : 4267 4373)
#endif

#include "AdvancedSignalProc.h"
#include "ApplicationWindow.h"
#include "ArrowMarker.h"
#include "AutoUpdater.h"
#include "BoxCurve.h"
#include "CurveMathTools.h"
#include "ExtraPlotTypes.h"
#include "Differentiation.h"
#include "FFT.h"
#include "FFTFilter.h"
#include "Folder.h"
#include "FunctionCurve.h"
#include "Graph.h"
#include "Graph3D.h"
#include "GraphDigitizer.h"
#include "GraphInspectorDock.h"
#include "GraphStatsAndSurfaceFit.h"
#include "Grid.h"
#include "ImportOPJU.h"
#include "XlsxImport.h"
#include "Workbook.h"
#include "Integration.h"
#include "Interpolation.h"
#include "Legend.h"
#include "Matrix.h"
#include "ModernRibbonAndHud.h"
#include "MultiLayer.h"
#include "MultiPeakFit.h"
#include "MyParser.h"
#include "NonLinearFit.h"
#include "Note.h"
#include "OriginGadgets.h"
#include "PiecewiseAndRobustFit.h"
#include "Plot.h"
#include "PlotCurve.h"
#include "PolynomialFit.h"
#include "QwtBarCurve.h"
#include "QwtErrorPlotCurve.h"
#include "QwtHistogram.h"
#include "QwtPieCurve.h"
#include "RecalcEngine.h"
#include "SafeModalDialog.h"
#include "ScaleDraw.h"
#include "SmoothFilter.h"
#include "Spectrogram.h"
#include "Table.h"
#include "VectorCurve.h"
#include "globals.h"

#include "core/column/Column.h"
#include "core/datatypes/Double2StringFilter.h"
#include "lib/Interval.h"
#include "matrix/future_Matrix.h"
#include "table/AsciiTableImportFilter.h"
#include "table/future_Table.h"
#include "core/Project.h"

#ifdef Q_OS_WIN
#include "EmfPaintDevice.h"
#include "OleServer.h"
#include <ole2.h>
#include <accctrl.h>
#include <aclapi.h>
#include <sddl.h>
#ifdef _MSC_VER
#pragma comment(lib, "advapi32.lib")
#endif
#endif

#ifndef Q_OS_WIN
#include <cerrno>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif

#ifdef ORIGIN_IMPORT
#include "importOPJ.h"
#endif

#include <qwt_plot.h>
#include <qwt_plot_canvas.h>
#include <qwt_plot_layout.h>
#include <qwt_scale_div.h>
#include <qwt_scale_engine.h>
#include <qwt_scale_widget.h>
#include <qwt_symbol.h>

#include <gsl/gsl_cdf.h>
#include <gsl/gsl_errno.h>
#include <gsl/gsl_linalg.h>
#include <gsl/gsl_matrix.h>
#include <gsl/gsl_permutation.h>
#include <gsl/gsl_statistics.h>

#include <QAction>
#include <QApplication>
#include <QBuffer>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QEvent>
#include <QEventLoop>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFont>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QJsonValue>
#include <QKeySequence>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLocale>
#include <QMdiSubWindow>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QMetaMethod>
#include <QMetaObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QSaveFile>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTableView>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryFile>
#include <QTextCharFormat>
#include <QTextCodec>
#include <QTextCursor>
#include <QTextDecoder>
#include <QTextStream>
#include <QTimer>
#include <QToolBar>
#include <QUndoStack>
#include <QUrl>
#include <QVBoxLayout>

#include <zlib.h>

#include <algorithm>
#include <cmath>
#include <deque>
#include <functional>
#include <limits>
#include <memory>
#include <numeric>
#include <stdexcept>
#include <type_traits>
#include <vector>

using namespace rpc_internal;

namespace {

int parseStrictPositiveInt(const QJsonObject &params, const QString &key, int defaultVal)
{
    if (!params.contains(key) || params.value(key).isUndefined() || params.value(key).isNull())
        return defaultVal;
    const int v = parseStrictJsonInt(params.value(key), key);
    if (v <= 0) {
        throwInvalidParams(
                QStringLiteral("Parameter '%1' must be a positive integer (>= 1), got %2.")
                        .arg(key)
                        .arg(v));
    }
    return v;
}

QJsonValue sanitizeJsonValueSurrogates(const QJsonValue &v)
{
    if (v.isString())
        return QJsonValue(sanitizeUtf16Surrogates(v.toString()));
    if (v.isArray()) {
        const QJsonArray src = v.toArray();
        QJsonArray dst;
        for (const QJsonValue &it : src)
            dst.append(sanitizeJsonValueSurrogates(it));
        return dst;
    }
    if (v.isObject()) {
        const QJsonObject src = v.toObject();
        QJsonObject dst;
        for (auto it = src.begin(); it != src.end(); ++it)
            dst.insert(sanitizeUtf16Surrogates(it.key()), sanitizeJsonValueSurrogates(it.value()));
        return dst;
    }
    return v;
}

// The same size as Python source text for to_python_script ("13" or "12.9").
QString fontPtPy(const QFont &f, double minPt)
{
    double pt = f.pointSizeF();
    if (!(pt > 0.0))
        pt = f.pointSize();
    pt = std::max(minPt, std::round(pt * 100.0) / 100.0);
    return QString::number(pt, 'g', 6);
}

QByteArray gzipCompressBytes(const QByteArray &raw)
{
    z_stream zs{};
    if (deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 15 + 16, 8, Z_DEFAULT_STRATEGY)
        != Z_OK) {
        throwRpcRuntime(QStringLiteral("zlib deflateInit2 failed while compressing project."));
    }
    zs.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(raw.constData()));
    zs.avail_in = static_cast<uInt>(raw.size());

    QByteArray out;
    out.reserve(std::max(128, raw.size() / 2));
    char chunk[32768];
    int ret = Z_OK;
    do {
        zs.next_out = reinterpret_cast<Bytef *>(chunk);
        zs.avail_out = sizeof(chunk);
        ret = deflate(&zs, zs.avail_in > 0 ? Z_NO_FLUSH : Z_FINISH);
        if (ret == Z_STREAM_ERROR || ret == Z_MEM_ERROR) {
            deflateEnd(&zs);
            throwRpcRuntime(QStringLiteral("zlib deflate failed while compressing project."));
        }
        const int have = static_cast<int>(sizeof(chunk) - zs.avail_out);
        if (have > 0)
            out.append(chunk, have);
    } while (ret != Z_STREAM_END);

    deflateEnd(&zs);
    return out;
}

QJsonArray parseCompactParamsSignature(const char *sigCstr)
{
    QJsonArray arr;
    const QString sig = QString::fromUtf8(sigCstr ? sigCstr : "").trimmed();
    if (sig.isEmpty())
        return arr;
    const QStringList parts = sig.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString &rawPart : parts) {
        const QString item = rawPart.trimmed();
        const int colonPos = item.indexOf(QLatin1Char(':'));
        if (colonPos <= 0)
            continue;
        const QString pName = item.left(colonPos).trimmed();
        QString rest = item.mid(colonPos + 1).trimmed();

        QStringList enumVals;
        const int brOpen = rest.indexOf(QLatin1Char('['));
        const int brClose = rest.lastIndexOf(QLatin1Char(']'));
        if (brOpen >= 0 && brClose > brOpen) {
            const QString inside = rest.mid(brOpen + 1, brClose - brOpen - 1);
            if (inside.contains(QLatin1Char('|'))) {
                enumVals = inside.split(QLatin1Char('|'), Qt::SkipEmptyParts);
                rest.remove(brOpen, brClose - brOpen + 1);
                rest = rest.trimmed();
            }
        }

        bool required = false;
        QString defStr;
        bool hasDefault = false;
        const int eqPos = rest.indexOf(QLatin1Char('='));
        QString pType;
        if (eqPos >= 0) {
            pType = rest.left(eqPos).trimmed();
            defStr = rest.mid(eqPos + 1).trimmed();
            if (defStr.size() >= 2 && defStr.startsWith(QLatin1Char('\''))
                && defStr.endsWith(QLatin1Char('\''))) {
                defStr = defStr.mid(1, defStr.size() - 2);
            }
            hasDefault = true;
        } else {
            pType = rest;
        }
        if (pType.endsWith(QLatin1Char('*'))) {
            required = true;
            pType.chop(1);
            pType = pType.trimmed();
        }

        QJsonObject pObj;
        pObj[QStringLiteral("name")] = pName;
        pObj[QStringLiteral("type")] = pType;
        pObj[QStringLiteral("required")] = required;
        if (hasDefault && !required) {
            if (defStr == QStringLiteral("null"))
                pObj[QStringLiteral("default")] = QJsonValue::Null;
            else if (defStr == QStringLiteral("true"))
                pObj[QStringLiteral("default")] = true;
            else if (defStr == QStringLiteral("false"))
                pObj[QStringLiteral("default")] = false;
            else if (defStr == QStringLiteral("[]"))
                pObj[QStringLiteral("default")] = QJsonArray();
            else {
                bool okInt = false;
                const int iv = defStr.toInt(&okInt);
                if (okInt) {
                    pObj[QStringLiteral("default")] = iv;
                } else {
                    bool okDbl = false;
                    const double dv = defStr.toDouble(&okDbl);
                    if (okDbl && std::isfinite(dv))
                        pObj[QStringLiteral("default")] = dv;
                    else
                        pObj[QStringLiteral("default")] = defStr;
                }
            }
        }
        if (!enumVals.isEmpty())
            pObj[QStringLiteral("enum")] = toJsonArray(enumVals);
        arr.append(pObj);
    }
    return arr;
}

QString pyEscapeStr(const QString &raw)
{
    const QString s = sanitizeUtf16Surrogates(raw);
    QString out;
    out.reserve(s.size() + 8);
    out.append(QLatin1Char('\''));
    for (int i = 0; i < s.size(); ++i) {
        const ushort u = s.at(i).unicode();
        if (u == '\\')
            out.append(QStringLiteral("\\\\"));
        else if (u == '\'')
            out.append(QStringLiteral("\\'"));
        else if (u == '\n')
            out.append(QStringLiteral("\\n"));
        else if (u == '\r')
            out.append(QStringLiteral("\\r"));
        else if (u == '\t')
            out.append(QStringLiteral("\\t"));
        else if (u < 0x20 || u == 0x7F || (u >= 0x80 && u <= 0x9F))
            out.append(QStringLiteral("\\x%1").arg(u, 2, 16, QLatin1Char('0')));
        else if (u == 0x2028 || u == 0x2029)
            out.append(QStringLiteral("\\u%1").arg(u, 4, 16, QLatin1Char('0')));
        else if (u == '%' && i + 1 < s.size()
                 && (s.at(i + 1).digitValue() != -1 || s.at(i + 1) == QLatin1Char('L')))
            // The literal is put into script lines with chained QString::arg() calls: a "%1" (or
            // "%L1") of the user's text would be replaced by a later argument.
            out.append(QStringLiteral("\\x25"));
        else
            out.append(s.at(i));
    }
    out.append(QLatin1Char('\''));
    return out;
}

QString pyFormatNum(double v)
{
    if (!std::isfinite(v))
        return QStringLiteral("None");
    if (v == 0.0)
        return QStringLiteral("0.0");
    // 12 digits where they are the number; time stamps, 1/3 ... need all that tell it from others
    const QString text = QString::number(v, 'g', 12);
    return text.toDouble() == v ? text
                                : QString::number(v, 'g', QLocale::FloatingPointShortest);
}

//! A number that was calculated here: without the rounding noise of the last digits.
QString pyFormatCalculated(double v)
{
    return pyFormatNum(QString::number(v, 'g', 12).toDouble());
}

} // namespace

//! Regression-test hook (declared by the test program): when set, it receives the message about
//! every parameter that was ignored, so that a test cannot pass on a setting it never made.
QStringList *torigraphIgnoredParamsForTesting = nullptr;

namespace rpc_internal {

[[noreturn]] void throwInvalidParamsWithAvailable(const QString &msg,
                                                  const QStringList &available,
                                                  const QJsonObject &extraData)
{
    QJsonArray availArr;
    for (const QString &s : available)
        availArr.append(s);
    QJsonObject dataObj = extraData;
    dataObj[QStringLiteral("available")] = availArr;
    QString fullMsg = msg;
    if (!available.isEmpty()) {
        const QStringList preview = available.mid(0, 24);
        QString joined = preview.join(QStringLiteral(", "));
        if (available.size() > preview.size())
            joined += QStringLiteral(", ...");
        fullMsg += QStringLiteral(" Available: [%1]").arg(joined);
    } else {
        fullMsg += QStringLiteral(" Available: []");
    }
    throw RpcDispatchException(-32602, fullMsg, dataObj);
}

QString cleanColumnName(const QString &requested)
{
    QString name = sanitizeUtf16Surrogates(requested);
    name.remove(QLatin1Char('\n'));
    name.remove(QLatin1Char('\r'));
    name.remove(QLatin1Char('\t'));
    return name;
}

QString sanitizeUtf16Surrogates(const QString &in)
{
    bool needsFix = false;
    for (int i = 0; i < in.size(); ++i) {
        const QChar ch = in.at(i);
        if (ch.isHighSurrogate()) {
            if (i + 1 < in.size() && in.at(i + 1).isLowSurrogate()) {
                ++i;
            } else {
                needsFix = true;
                break;
            }
        } else if (ch.isLowSurrogate()) {
            needsFix = true;
            break;
        }
    }
    if (!needsFix)
        return in;

    QString out;
    out.reserve(in.size());
    for (int i = 0; i < in.size(); ++i) {
        const QChar ch = in.at(i);
        if (ch.isHighSurrogate()) {
            if (i + 1 < in.size() && in.at(i + 1).isLowSurrogate()) {
                out.append(ch);
                out.append(in.at(i + 1));
                ++i;
            } else {
                out.append(QChar::ReplacementCharacter);
            }
        } else if (ch.isLowSurrogate()) {
            out.append(QChar::ReplacementCharacter);
        } else {
            out.append(ch);
        }
    }
    return out;
}

BatchExecutionContext &rpcBatchContext()
{
    static BatchExecutionContext s_ctx;
    return s_ctx;
}

QColor parseColorValue(const QJsonValue &val, const QColor &fallback)
{
    if (val.isUndefined() || val.isNull())
        return fallback;
    if (val.isString()) {
        const QString s = val.toString().trimmed();
        if (s.isEmpty())
            return fallback;
        QColor c(s);
        if (c.isValid())
            return c;
        throwInvalidParams(QStringLiteral("Invalid color specification '%1'.").arg(s));
    }
    if (val.isArray()) {
        const QJsonArray a = val.toArray();
        if (a.size() < 3 || a.size() > 4) {
            throwInvalidParams(
                    QStringLiteral("Color array must have 3 ([r, g, b]) or 4 ([r, g, b, a]) numeric elements."));
        }
        for (int i = 0; i < a.size(); ++i) {
            if (!a[i].isDouble() || a[i].isBool() || !std::isfinite(a[i].toDouble())) {
                throwInvalidParams(
                        QStringLiteral("Color array elements must be finite numbers in [0, 255]."));
            }
        }
        const int r = clampRoundParamToInt(a[0].toDouble(), 0, 255, 0);
        const int g = clampRoundParamToInt(a[1].toDouble(), 0, 255, 0);
        const int b = clampRoundParamToInt(a[2].toDouble(), 0, 255, 0);
        const int al =
                (a.size() >= 4) ? clampRoundParamToInt(a[3].toDouble(), 0, 255, 255) : 255;
        return QColor(r, g, b, al);
    }
    throwInvalidParams(
            QStringLiteral("Color parameter must be a color string or [r, g, b] array."));
}

QColor parseFillColorValue(const QJsonValue &val, const QColor &fallback)
{
    QColor c = parseColorValue(val, fallback);
    const bool ownAlpha = (val.isArray() && val.toArray().size() == 4)
            || (val.isString() && val.toString().trimmed().startsWith(QLatin1Char('#'))
                && val.toString().trimmed().size() == 9) // #AARRGGBB
            || c.alpha() < 255; // "transparent"
    if (!ownAlpha)
        c.setAlpha(fallback.alpha());
    return c;
}

Qt::PenStyle parsePenStyleValue(const QJsonValue &val, Qt::PenStyle fallback)
{
    if (val.isUndefined() || val.isNull())
        return fallback;
    if (val.isDouble() && !val.isBool()) {
        const int s = parseStrictJsonInt(val, QStringLiteral("line_style"));
        if (s >= int(Qt::NoPen) && s <= int(Qt::DashDotDotLine))
            return static_cast<Qt::PenStyle>(s);
        throwInvalidParamsWithAvailable(
                QStringLiteral("Unknown integer line_style %1.").arg(s),
                { QStringLiteral("solid"), QStringLiteral("dash"), QStringLiteral("dot"),
                  QStringLiteral("dashdot"), QStringLiteral("dashdotdot"),
                  QStringLiteral("none") });
    }
    if (val.isString()) {
        const QString raw = val.toString().trimmed();
        if (raw.isEmpty())
            return fallback;
        const QString s = raw.toLower();
        if (s == QStringLiteral("none") || s == QStringLiteral("nopen")
            || s == QStringLiteral("off") || s == QStringLiteral("blank"))
            return Qt::NoPen;
        if (s == QStringLiteral("-") || s == QStringLiteral("solid")
            || s == QStringLiteral("solidline") || s == QStringLiteral("solid_line"))
            return Qt::SolidLine;
        if (s == QStringLiteral("--") || s == QStringLiteral("dash")
            || s == QStringLiteral("dashed") || s == QStringLiteral("dashline")
            || s == QStringLiteral("dash_line"))
            return Qt::DashLine;
        if (s == QStringLiteral(":") || s == QStringLiteral("dot") || s == QStringLiteral("dotted")
            || s == QStringLiteral("dotline") || s == QStringLiteral("dot_line"))
            return Qt::DotLine;
        if (s == QStringLiteral("-.") || s == QStringLiteral("dashdot")
            || s == QStringLiteral("dash_dot") || s == QStringLiteral("dash-dot")
            || s == QStringLiteral("dashdotline"))
            return Qt::DashDotLine;
        if (s == QStringLiteral("..-") || s == QStringLiteral("-..")
            || s == QStringLiteral("dashdotdot") || s == QStringLiteral("dash_dot_dot")
            || s == QStringLiteral("dash-dot-dot") || s == QStringLiteral("dashdotdotline"))
            return Qt::DashDotDotLine;
        static const QStringList kPenStyles = {
            QStringLiteral("-"),          QStringLiteral("--"),      QStringLiteral(":"),
            QStringLiteral("-."),         QStringLiteral("solid"),   QStringLiteral("dash"),
            QStringLiteral("dot"),        QStringLiteral("dashdot"), QStringLiteral("dashdotdot"),
            QStringLiteral("none")
        };
        throwInvalidParamsWithAvailable(
                QStringLiteral("Unknown line style '%1'.").arg(raw), kPenStyles);
    }
    throwInvalidParams(QStringLiteral("Line style must be a string or integer code."));
}

QString windowTypeString(MyWidget *w)
{
    if (!w)
        return QStringLiteral("unknown");
    if (w->inherits("Table"))
        return QStringLiteral("Table");
    if (w->inherits("Matrix"))
        return QStringLiteral("Matrix");
    if (w->inherits("MultiLayer"))
        return QStringLiteral("MultiLayer");
    if (w->inherits("Graph3D"))
        return QStringLiteral("Graph3D");
    if (w->inherits("Note"))
        return QStringLiteral("Note");
    return QString::fromLatin1(w->metaObject()->className());
}

QStringList collectWindowNames(ApplicationWindow *app, const char *inheritsClass)
{
    QStringList out;
    if (!app)
        return out;
    for (MyWidget *w : app->windowsList()) {
        if (!w)
            continue;
        if (!inheritsClass || w->inherits(inheritsClass))
            out.append(w->name());
    }
    return out;
}

MyWidget *findWindowByName(ApplicationWindow *app, const QString &name)
{
    if (!app)
        return nullptr;
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
        return nullptr;
    const QList<MyWidget *> windows = app->windowsList();
    for (MyWidget *w : windows) {
        if (w && w->name() == trimmed)
            return w;
    }
    for (MyWidget *w : windows) {
        if (w && w->name().compare(trimmed, Qt::CaseInsensitive) == 0)
            return w;
    }
    for (MyWidget *w : windows) {
        if (w && !w->windowLabel().trimmed().isEmpty()
            && w->windowLabel().trimmed() == trimmed)
            return w;
    }
    for (MyWidget *w : windows) {
        if (w && !w->windowLabel().trimmed().isEmpty()
            && w->windowLabel().trimmed().compare(trimmed, Qt::CaseInsensitive) == 0)
            return w;
    }
    QString hyphenNorm = trimmed;
    hyphenNorm.replace(QLatin1Char('_'), QLatin1Char('-'));
    if (hyphenNorm != trimmed) {
        for (MyWidget *w : windows) {
            if (w && (w->name() == hyphenNorm
                      || w->name().compare(hyphenNorm, Qt::CaseInsensitive) == 0)) {
                return w;
            }
        }
    }
    return nullptr;
}

Table *resolveTable(ApplicationWindow *app, const QJsonObject &params,
                    const QString &key, bool required)
{
    if (!app)
        throwRpcRuntime(QStringLiteral("ApplicationWindow is null."));
    QString name = optionalJsonString(params, key).trimmed();
    if (name.isEmpty() && key != QStringLiteral("name"))
        name = optionalJsonString(params, QStringLiteral("window")).trimmed();
    if (!name.isEmpty()) {
        if (Table *t = app->table(name))
            return t;
        if (MyWidget *mw = findWindowByName(app, name)) {
            if (mw->inherits("Table"))
                return static_cast<Table *>(mw);
        }
        if (required) {
            throwInvalidParamsWithAvailable(
                    QStringLiteral("Table not found: '%1'.").arg(name),
                    collectWindowNames(app, "Table"));
        }
        return nullptr;
    }
    if (QWidget *act = app->d_workspace.activeSubWindow()) {
        if (act->inherits("Table"))
            return static_cast<Table *>(act);
    }
    const QList<MyWidget *> windows = app->windowsList();
    for (int i = windows.size() - 1; i >= 0; --i) {
        if (windows[i] && windows[i]->inherits("Table"))
            return static_cast<Table *>(windows[i]);
    }
    if (required) {
        throwInvalidParamsWithAvailable(QStringLiteral("No Table window available."),
                                        collectWindowNames(app, "Table"));
    }
    return nullptr;
}

Matrix *resolveMatrix(ApplicationWindow *app, const QJsonObject &params,
                      const QString &key, bool required)
{
    if (!app)
        throwRpcRuntime(QStringLiteral("ApplicationWindow is null."));
    QString name = optionalJsonString(params, key).trimmed();
    if (name.isEmpty() && key != QStringLiteral("name"))
        name = optionalJsonString(params, QStringLiteral("window")).trimmed();
    if (!name.isEmpty()) {
        if (Matrix *m = app->matrix(name))
            return m;
        if (MyWidget *mw = findWindowByName(app, name)) {
            if (mw->inherits("Matrix"))
                return static_cast<Matrix *>(mw);
        }
        if (required) {
            throwInvalidParamsWithAvailable(
                    QStringLiteral("Matrix not found: '%1'.").arg(name),
                    collectWindowNames(app, "Matrix"));
        }
        return nullptr;
    }
    if (QWidget *act = app->d_workspace.activeSubWindow()) {
        if (act->inherits("Matrix"))
            return static_cast<Matrix *>(act);
    }
    const QList<MyWidget *> windows = app->windowsList();
    for (int i = windows.size() - 1; i >= 0; --i) {
        if (windows[i] && windows[i]->inherits("Matrix"))
            return static_cast<Matrix *>(windows[i]);
    }
    if (required) {
        throwInvalidParamsWithAvailable(QStringLiteral("No Matrix window available."),
                                        collectWindowNames(app, "Matrix"));
    }
    return nullptr;
}

MultiLayer *resolveMultiLayer(ApplicationWindow *app, const QJsonObject &params,
                              const QString &key, bool required)
{
    if (!app)
        throwRpcRuntime(QStringLiteral("ApplicationWindow is null."));
    QString name = optionalJsonString(params, key).trimmed();
    if (name.isEmpty())
        name = optionalJsonString(params, QStringLiteral("graph_name")).trimmed();
    if (name.isEmpty() && key != QStringLiteral("name"))
        name = optionalJsonString(params, QStringLiteral("window")).trimmed();
    if (!name.isEmpty()) {
        if (MyWidget *mw = findWindowByName(app, name)) {
            if (mw->inherits("MultiLayer"))
                return static_cast<MultiLayer *>(mw);
        }
        if (required) {
            throwInvalidParamsWithAvailable(
                    QStringLiteral("MultiLayer graph not found: '%1'.").arg(name),
                    collectWindowNames(app, "MultiLayer"));
        }
        return nullptr;
    }
    if (QWidget *act = app->d_workspace.activeSubWindow()) {
        if (act->inherits("MultiLayer"))
            return static_cast<MultiLayer *>(act);
    }
    const QList<MyWidget *> windows = app->windowsList();
    for (int i = windows.size() - 1; i >= 0; --i) {
        if (windows[i] && windows[i]->inherits("MultiLayer"))
            return static_cast<MultiLayer *>(windows[i]);
    }
    if (required) {
        throwInvalidParamsWithAvailable(
                QStringLiteral("No MultiLayer graph window available."),
                collectWindowNames(app, "MultiLayer"));
    }
    return nullptr;
}

Graph *resolveGraphLayer(MultiLayer *ml, const QJsonObject &params, bool required)
{
    if (!ml) {
        if (required)
            throwInvalidParams(QStringLiteral("MultiLayer graph is null."));
        return nullptr;
    }
    const QList<Graph *> layers = ml->layersList();
    if (params.contains(QStringLiteral("layer")) && !params.value(QStringLiteral("layer")).isNull()
        && !params.value(QStringLiteral("layer")).isUndefined()) {
        const int idx = parseStrictJsonInt(params.value(QStringLiteral("layer")),
                                           QStringLiteral("layer"));
        if (idx >= 0 && idx < layers.size())
            return layers[idx];
        if (required) {
            QStringList avail;
            for (int i = 0; i < layers.size(); ++i)
                avail.append(QString::number(i));
            throwInvalidParamsWithAvailable(
                    QStringLiteral("0-based layer index %1 out of range for graph '%2' (layer_count=%3).")
                            .arg(idx)
                            .arg(ml->name())
                            .arg(layers.size()),
                    avail);
        }
        return nullptr;
    }
    if (Graph *act = ml->activeGraph())
        return act;
    if (!layers.isEmpty())
        return layers.first();
    if (required)
        throwInvalidParams(QStringLiteral("Graph window '%1' has no layers.").arg(ml->name()));
    return nullptr;
}

int resolveColumnIndex(Table *t, const QJsonValue &colSpec, bool required)
{
    if (!t) {
        if (required)
            throwInvalidParams(QStringLiteral("Table is null."));
        return -1;
    }
    auto availColLabels = [&]() -> QStringList {
        QStringList cols;
        for (int c = 0; c < t->numCols(); ++c)
            cols.append(t->colLabel(c));
        return cols;
    };
    if (colSpec.isDouble() && !colSpec.isBool()) {
        const int idx = parseStrictJsonInt(colSpec, QStringLiteral("col"));
        if (idx >= 0 && idx < t->numCols())
            return idx;
        if (required) {
            throwInvalidParamsWithAvailable(
                    QStringLiteral("Column index %1 out of range in table '%2' (cols=%3).")
                            .arg(idx)
                            .arg(t->name())
                            .arg(t->numCols()),
                    availColLabels());
        }
        return -1;
    }
    if (colSpec.isString()) {
        // 0. The name as given: spaces at its ends may be part of the label
        const QString given = cleanColumnName(colSpec.toString());
        for (int c = 0; !given.isEmpty() && c < t->numCols(); ++c) {
            if (t->colLabel(c) == given)
                return c;
        }
        const QString raw = given.trimmed();
        if (raw.isEmpty()) {
            if (required) {
                throwInvalidParamsWithAvailable(
                        QStringLiteral("Column name is empty in table '%1'.").arg(t->name()),
                        availColLabels());
            }
            return -1;
        }
        // 1. Exact case-sensitive short column label match first (handles numeric labels like "0", "100")
        for (int c = 0; c < t->numCols(); ++c) {
            if (t->colLabel(c) == raw)
                return c;
        }
        // 2. Exact case-sensitive full column name match ("Table_Col")
        for (int c = 0; c < t->numCols(); ++c) {
            if (t->colName(c) == raw)
                return c;
        }
        // 3. Case-insensitive short column label match
        for (int c = 0; c < t->numCols(); ++c) {
            if (t->colLabel(c).compare(raw, Qt::CaseInsensitive) == 0)
                return c;
        }
        // 4. Case-insensitive full name or long name match
        const QString longName = colSpec.toString().trimmed();
        for (int c = 0; c < t->numCols(); ++c) {
            if (t->colName(c).trimmed().compare(raw, Qt::CaseInsensitive) == 0
                || t->colLongName(c).compare(longName, Qt::CaseInsensitive) == 0)
                return c;
        }
        // 5. A label with spaces at its ends, asked for without them
        for (int c = 0; c < t->numCols(); ++c) {
            if (t->colLabel(c).trimmed().compare(raw, Qt::CaseInsensitive) == 0)
                return c;
        }
        int idx = t->colIndex(raw);
        if (idx >= 0 && idx < t->numCols())
            return idx;
        const QString full = QString(t->name()) + QStringLiteral("_") + raw;
        idx = t->colIndex(full);
        if (idx >= 0 && idx < t->numCols())
            return idx;
        bool okInt = false;
        int asInt = raw.toInt(&okInt);
        if (okInt && asInt >= 0 && asInt < t->numCols())
            return asInt;
        if (required) {
            throwInvalidParamsWithAvailable(
                    QStringLiteral("Column '%1' not found in table '%2'.").arg(raw, t->name()),
                    availColLabels());
        }
        return -1;
    }
    if (required) {
        throwInvalidParamsWithAvailable(
                QStringLiteral("Column specification must be a 0-based integer index or column name."),
                availColLabels());
    }
    return -1;
}

void requireRightAxisFreeOfColorBar(const Graph *g, const QString &graphName)
{
    if (g && g->hasColorScaleOnAxis(QwtPlot::yRight)) {
        throwInvalidParams(
                QStringLiteral("The right axis of '%1' shows the color bar (Z scale), so a curve "
                               "cannot use it. Use the left axis, or create the graph without a "
                               "color bar (show_colorbar=false, or graph.set_colorbar visible=false "
                               "for a heatmap).")
                        .arg(graphName));
    }
}

void enforceArialGraphFonts(Graph *g)
{
    if (!g)
        return;
    BatchExecutionContext &bctx = rpcBatchContext();
    if (bctx.active && bctx.deferReplot) {
        bctx.markDirtyGraph(g);
        if (MultiLayer *ml = g->multiLayerParent())
            bctx.markDirtyMultiLayer(ml);
        return;
    }
    for (int ax = 0; ax < QwtPlot::axisCnt; ++ax) {
        QFont nf = g->axisFont(ax);
        nf.setFamily(QStringLiteral("Arial"));
        nf.setBold(false);
        nf.setHintingPreference(QFont::PreferNoHinting);
        g->setAxisFont(ax, nf);

        QFont tf = g->axisTitleFont(ax);
        tf.setFamily(QStringLiteral("Arial"));
        tf.setBold(false);
        tf.setHintingPreference(QFont::PreferNoHinting);
        g->setAxisTitleFont(ax, tf);
    }
    if (Legend *leg = g->legend()) {
        QFont lf = leg->font();
        lf.setFamily(QStringLiteral("Arial"));
        lf.setBold(false);
        lf.setHintingPreference(QFont::PreferNoHinting);
        leg->setFont(lf);
    }
    for (int tid : g->textMarkerKeys()) {
        if (Legend *tm = g->textMarker(tid)) {
            QFont tmf = tm->font();
            tmf.setFamily(QStringLiteral("Arial"));
            tmf.setHintingPreference(QFont::PreferNoHinting);
            tm->setFont(tmf);
        }
    }
    if (g->plotWidget()) {
        QwtText t = g->plotWidget()->title();
        QFont f = t.font();
        f.setFamily(QStringLiteral("Arial"));
        f.setBold(false);
        f.setHintingPreference(QFont::PreferNoHinting);
        t.setFont(f);
        g->plotWidget()->setTitle(t);

        const QwtPlotItemList &items = g->plotWidget()->itemList();
        for (QwtPlotItem *it : items) {
            if (it && it->rtti() == QwtPlotItem::Rtti_PlotSpectrogram) {
                if (auto *spec = dynamic_cast<Spectrogram *>(it))
                    spec->enforceColorBarArialFont();
            }
        }
    }
}

bool resolveStylePresetForRpc(const QString &rawPreset, MultiLayer::GraphStylePresetSpec *outSpec,
                              bool throwOnUnknown)
{
    const QString trimmed = rawPreset.trimmed();
    if (trimmed.isEmpty())
        return false;
    const QString lower = trimmed.toLower();
    MultiLayer::GraphStylePresetSpec spec;
    bool resolved = false;
    if (lower == QStringLiteral("journal"))
        resolved = MultiLayer::findStylePreset(QStringLiteral("isij_85mm"), &spec);
    else
        resolved = MultiLayer::findStylePreset(trimmed, &spec);
    if (!resolved) {
        if (!throwOnUnknown)
            return false;
        QStringList avail;
        for (const auto &s : MultiLayer::listStylePresets())
            avail << s.id;
        throwInvalidParamsWithAvailable(
                QStringLiteral("Unknown style preset '%1'.").arg(trimmed), avail);
    }
    if (outSpec)
        *outSpec = spec;
    return true;
}

void applyResolvedStylePreset(MultiLayer *ml, const MultiLayer::GraphStylePresetSpec &spec)
{
    if (!ml)
        return;
    ml->applyStylePresetSpec(spec);
    if (spec.fontFamily.compare(QStringLiteral("Arial"), Qt::CaseInsensitive) == 0
        && !spec.boldTitle && !spec.boldTick && !spec.boldLegend) {
        for (Graph *lg : ml->layersList())
            enforceArialGraphFonts(lg);
    }
}

void replotGraphOrDefer(Graph *g)
{
    if (!g)
        return;
    BatchExecutionContext &bctx = rpcBatchContext();
    if (bctx.active && bctx.deferReplot) {
        bctx.markDirtyGraph(g);
        if (MultiLayer *ml = g->multiLayerParent())
            bctx.markDirtyMultiLayer(ml);
        return;
    }
    g->replot();
}

void enforceArialGraph3DFonts(Graph3D *g3d)
{
    if (!g3d)
        return;
    QFont xf = g3d->xAxisLabelFont();
    xf.setFamily(QStringLiteral("Arial"));
    xf.setBold(false);
    g3d->setXAxisLabelFont(xf);

    QFont yf = g3d->yAxisLabelFont();
    yf.setFamily(QStringLiteral("Arial"));
    yf.setBold(false);
    g3d->setYAxisLabelFont(yf);

    QFont zf = g3d->zAxisLabelFont();
    zf.setFamily(QStringLiteral("Arial"));
    zf.setBold(false);
    g3d->setZAxisLabelFont(zf);

    QFont nf = g3d->numbersFont();
    nf.setFamily(QStringLiteral("Arial"));
    nf.setBold(false);
    g3d->setNumbersFont(nf);

    QFont tf = g3d->titleFont();
    tf.setFamily(QStringLiteral("Arial"));
    tf.setBold(false);
    g3d->setTitleFont(tf);
}

QString sanitizeWindowNameForSciDAVis(const QString &raw,
                                      const QString &fallbackPrefix,
                                      bool preserveUnderscores)
{
    QString s = sanitizeUtf16Surrogates(raw).trimmed();
    if (!preserveUnderscores) {
        s.replace(QLatin1Char('-'), QLatin1Char('_'));
        s.replace(QRegExp(QStringLiteral("\\W+")), QStringLiteral("_"));
        while (s.startsWith(QLatin1Char('_')))
            s.remove(0, 1);
        while (s.endsWith(QLatin1Char('_')))
            s.chop(1);
        if (s.isEmpty())
            s = fallbackPrefix;
        s.replace(QLatin1Char('_'), QLatin1Char('-'));
        return s;
    }

    QString out;
    out.reserve(s.size());
    bool prevSep = false;
    for (int i = 0; i < s.size(); ++i) {
        const QChar ch = s.at(i);
        const bool isAsciiWordOrDash = (ch >= QLatin1Char('A') && ch <= QLatin1Char('Z'))
                || (ch >= QLatin1Char('a') && ch <= QLatin1Char('z'))
                || (ch >= QLatin1Char('0') && ch <= QLatin1Char('9'))
                || ch == QLatin1Char('_') || ch == QLatin1Char('-');
        if (isAsciiWordOrDash) {
            out.append(ch);
            prevSep = false;
        } else if (!prevSep && !out.isEmpty()) {
            out.append(QLatin1Char('_'));
            prevSep = true;
        }
    }
    while (out.endsWith(QLatin1Char('_')) || out.endsWith(QLatin1Char('-')))
        out.chop(1);
    while (out.startsWith(QLatin1Char('_')) || out.startsWith(QLatin1Char('-')))
        out.remove(0, 1);
    if (out.isEmpty())
        out = fallbackPrefix;
    return out;
}

QString makeUniqueValidWindowName(ApplicationWindow *app, const QString &sanitizedBase,
                                  MyWidget *targetWidget)
{
    auto hasConflict = [&](const QString &cand) -> bool {
        if (app && app->alreadyUsedName(cand))
            return true;
        // a workbook's name, as for another window (a worksheet may take its own workbook's)
        if (app && app->workbookHasName(cand, targetWidget))
            return true;
        if (targetWidget && targetWidget->inherits("Table")) {
            if (static_cast<Table *>(targetWidget)->colNames().contains(cand))
                return true;
        }
        return false;
    };
    if (!hasConflict(sanitizedBase))
        return sanitizedBase;
    for (int suffix = 2; suffix < 100000; ++suffix) {
        const QString cand = QStringLiteral("%1-%2").arg(sanitizedBase).arg(suffix);
        if (!hasConflict(cand))
            return cand;
    }
    return app->generateUniqueName(sanitizedBase + QStringLiteral("-"), false);
}

void applyDefaultNumericFormat6g(Table *t, int colIdx)
{
    if (!t || colIdx < 0 || colIdx >= t->numCols())
        return;
    Column *col = t->column(colIdx);
    if (!col || col->columnMode() != SciDAVis::ColumnMode::Numeric)
        return;
    if (auto *f = qobject_cast<Double2StringFilter *>(col->outputFilter())) {
        // Each setter pushes a command and redraws the column header: skip what is already set
        // (wide imports call this for thousands of columns).
        if (f->numericFormat() != 'g')
            f->setNumericFormat('g');
        if (f->numDigits() != 6)
            f->setNumDigits(6);
    }
}

Table *createUniqueTableHeadless(ApplicationWindow *app, int rows, int cols, const QString &reqName)
{
    rows = std::max(1, rows);
    cols = std::max(1, cols);
    const QString trimmedReq = reqName.trimmed();
    QString finalName;
    if (trimmedReq.isEmpty()) {
        finalName = app->generateUniqueName(QStringLiteral("Table"), true);
    } else {
        const QString base = sanitizeWindowNameForSciDAVis(trimmedReq, QStringLiteral("Table"), true);
        finalName = makeUniqueValidWindowName(app, base, nullptr);
    }
    Table *t = app->newTable(rows, cols, finalName, QString());
    if (!t)
        throwRpcRuntime(QStringLiteral("Failed to create Table '%1'.").arg(finalName));
    if (!trimmedReq.isEmpty() && trimmedReq != finalName)
        t->setWindowLabel(trimmedReq);
    for (int c = 0; c < t->numCols(); ++c)
        applyDefaultNumericFormat6g(t, c);
    if (RecalcManager *rm = RecalcManager::instance(app))
        t->setAutoRecalcFormulas(rm->recalcMode() == RecalcManager::Auto);
    return t;
}

QVariant &rpcPrevNonInteractiveSlot()
{
    static QVariant v; // value of "torigraph_noninteractive" before the current RPC call
    return v;
}

QString pageUnitToString(MultiLayer::PageUnit u)
{
    switch (u) {
    case MultiLayer::UnitMm:
        return QStringLiteral("mm");
    case MultiLayer::UnitCm:
        return QStringLiteral("cm");
    case MultiLayer::UnitInch:
        return QStringLiteral("inch");
    default:
        return QStringLiteral("px");
    }
}

extern const ApiMethodCatalogRow kApiCatalogSpecs[] = {
    // 1. App / Project / GUI / Introspection
    { "ping", "app", "Session.ping()", "Health check returning pong, endpoint, and server PID.", "",
      "app.ping()" },
    { "app.info", "app", "Session.info()",
      "Return ToriGraph version, PID, language, active endpoint, window count, and method count.",
      "", "app.info()" },
    { "app.supported_methods", "app", "Session.supported_methods()",
      "Return the complete ordered list of supported JSON-RPC 2.0 method names.", "",
      "app.supported_methods()" },
    { "app.describe_api", "app", "Session.describe_api(method=None, *, domain=None)",
      "Self-discovery catalog returning structured schemas, parameter types/enums, and Python SDK examples for one method, a domain, or all methods.",
      "method:str=''; domain:str=''", "app.describe_api(domain='graph')" },
    { "app.new_project", "app", "Session.new_project(*, force=None)",
      "Reset the workspace in-place to a clean empty project.", "force:bool|null=null",
      "app.new_project()" },
    { "app.batch", "app",
      "Session.batch(*, atomic=True, stop_on_error=True, defer_replot=True)",
      "Execute an atomic pipeline of RPC commands with '$prev.<key>' and '$steps[k].<key>' token interpolation, coalesced undo/replot, and automatic workspace rollback on error.",
      "commands:list[dict]*; stop_on_error:bool=true; atomic:bool=true; defer_replot:bool=true",
      "with app.batch(atomic=True) as b:\n    t = app.create_table(rows=10, cols=2)" },
    { "app.open_project", "app", "Session.open_project(path, *, append=False, force=None)",
      "Open a .sciprj/.sciprj.gz project (or append it as a subfolder when append=True).",
      "path:str*; append:bool=false; force:bool|null=null", "app.open_project('study.sciprj')" },
    { "app.save_project", "app", "Session.save_project(path, *, compress=False, snapshot=False)",
      "Save the current project to .sciprj or gzip-compressed .sciprj.gz.",
      "path:str*; compress:bool=false; snapshot:bool=false", "app.save_project('study.sciprj')" },
    { "app.import_csv", "app",
      "Session.import_csv(path, *, separator=None, encoding='auto', header=True, units_row=None, skip_lines=0, numeric=True, name=None)",
      "Import CSV/TSV/ASCII, headerless .xy/.xye, or Rigaku .ras data with UTF-8/UTF-16/Shift-JIS auto-decoding, RFC 4180 quotes, 2-row [Name, Units] auto-promotion, and 'Name (Unit)' header parsing. A comment line right above the numbers ('# x,y', as numpy.savetxt writes it) names the columns. 'warnings' in the result says what was left out.",
      "path:str*; separator:str=''; encoding:str='auto'[auto|utf-8|shift_jis|utf-16]; header:bool=true; units_row:int|bool|null=null; skip_lines:int=0; strip_spaces:bool=true; simplify_spaces:bool=false; numeric:bool=true; with_comments:bool=false; name:str=''",
      "t = app.import_csv('tensile_sjis.csv', encoding='auto')" },
    { "app.import_opj", "app", "Session.import_opj(path, *, codec='')",
      "Import an Origin .opj or Origin 2018+ .opju project file into the workspace. An .opju file gives its worksheets and matrices only; the result says what was left out in skipped_graphs, skipped_matrices, skipped_datasets and warnings.",
      "path:str*; codec:str=''", "app.import_opj('project.opju')" },
    { "app.import_xlsx", "app", "Session.import_xlsx(path, *, sheet=None, workbook=True)",
      "Import an Excel workbook (.xlsx/.xlsm) without Excel: every sheet (or only `sheet`) becomes a worksheet named <book>_<sheet>; a text first row becomes Long Name, a unit second row becomes Units, date-formatted cells become date/time columns.",
      "path:str*; sheet:str=''; workbook:bool=true", "tables = app.import_xlsx('tensile.xlsx')" },
    { "app.list_sample_datasets", "app", "Session.list_sample_datasets(category=None)",
      "List built-in curated Materials Science & physics sample datasets (Arrhenius, DP980 tensile, FCC Cu XRD, TiO2 Tauc, LiFePO4 EIS, DSC Kissinger, Si bands).",
      "category:str=''", "app.list_sample_datasets()" },
    { "app.load_sample_dataset", "app",
      "Session.load_sample_dataset(dataset_id, *, auto_plot=True, preset=None)",
      "Load a built-in curated scientific sample dataset into a worksheet/matrix and optionally create a publication-styled plot.",
      "id:str='tensile_alznmg'; auto_plot:bool=true; preset:str=''",
      "res = app.load_sample_dataset('tensile_alznmg', auto_plot=True)" },
    { "app.list_windows", "app", "Session.list_windows(window_type=None)",
      "List open workspace windows (optionally filtered by Table, Matrix, MultiLayer, Graph3D, Note).",
      "type:str=''", "app.list_windows('MultiLayer')" },
    { "app.window_info", "app", "Session.window_info(name)",
      "Return detailed serialized metadata for a named window.", "name:str*",
      "app.window_info('Graph1')" },
    { "app.activate_window", "app", "Session.activate_window(name)",
      "Activate the specified MDI window by name.", "name:str*", "app.activate_window('Table1')" },
    { "app.rename_window", "app", "Session.rename_window(name, new_name, *, old_name=None)",
      "Rename an existing window (ASCII letters, digits, '-' and '_').",
      "name:str=''; old_name:str=''; new_name:str*", "app.rename_window('Table1', 'Tensile-Raw')" },
    { "app.close_window", "app", "Session.close_window(name)",
      "Close and delete a named window without confirmation prompts.", "name:str*",
      "app.close_window('Table1')" },
    { "app.clone_window", "app", "Session.clone_window(name, *, new_name=None)",
      "Duplicate an existing Table, Matrix, or Graph window.",
      "name:str*; new_name:str=''", "app.clone_window('Graph1', new_name='Graph1-Copy')" },
    { "app.set_language", "app", "Session.set_language(language=None, *, lang=None)",
      "Switch UI/translation language between Japanese ('ja') and English ('en').",
      "language:str='ja'[ja|en]; lang:str=''", "app.set_language('en')" },
    { "app.get_language", "app", "Session.get_language()",
      "Return active application language ('ja' or 'en').", "", "app.get_language()" },
    { "app.set_recalc_mode", "app", "Session.set_recalc_mode(mode)",
      "Set column/analysis recalculation mode ('auto', 'manual', or 'disabled').",
      "mode:str*[auto|manual|disabled]", "app.set_recalc_mode('auto')" },
    { "app.recalculate", "app", "Session.recalculate()",
      "Evaluate all dirty column formulas and registered analysis links.", "", "app.recalculate()" },
    { "app.undo", "app", "Session.undo(window=None, *, graph=None, table=None, matrix=None)",
      "Undo the last operation on the given graph/table/matrix window. Without a window: undo the latest step the RPCs made, across the graphs' stacks and the project stack of tables and matrices (RPCs that change nothing, such as reads, do not count), not on the active window; repeated calls go back through the steps in the order they were made, from one graph to another. app.activate_window selects its window's stack instead. When no such step is left, the active window or the most recently modified stack is used.",
      "window:str=''; graph:str=''; table:str=''; matrix:str=''", "app.undo(table=tbl)" },
    { "app.redo", "app", "Session.redo(window=None, *, graph=None, table=None, matrix=None)",
      "Redo the last undone operation on the given graph/table/matrix window. Without a window: redo the steps undone since the last new change, forward in the reverse order of the undos (as app.undo); when none is left, the stack the last RPC changed or undid, then the active window or the most recently modified stack is used.",
      "window:str=''; graph:str=''; table:str=''; matrix:str=''", "app.redo(table=tbl)" },
    { "app.set_focus_hud", "app", "Session.set_focus_hud(enabled=True)",
      "Enable, disable, or toggle the floating canvas Focus HUD.", "enabled:bool=true",
      "app.set_focus_hud(False)" },
    { "app.get_focus_hud", "app", "Session.get_focus_hud()",
      "Query whether the Focus HUD is enabled.", "", "app.get_focus_hud()" },
    { "app.set_workspace_mode", "app", "Session.set_workspace_mode(mode)",
      "Switch workspace layout mode ('tabs', 'split', or 'mdi').",
      "mode:str*[tabs|split|mdi]", "app.set_workspace_mode('tabs')" },
    { "app.get_ui_style", "app", "Session.get_ui_style()",
      "Return the active GUI style ('torigraph' or 'origin').", "", "app.get_ui_style()" },
    { "app.set_ui_style", "app", "Session.set_ui_style(style, *, persist=False)",
      "Switch GUI style live between 'torigraph' (Modern Ribbon) and 'origin' / 'gui_1_0_0' (GUI 1.0.0).",
      "style:str*[torigraph|origin]; persist:bool=false", "app.set_ui_style('origin')" },
    { "app.list_style_presets", "app", "Session.list_style_presets()",
      "List all built-in, personal, and shared graph style presets (page size, DPI, typography, curve/symbol defaults, and slide paste scale).",
      "", "app.list_style_presets()" },
    { "app.save_style_preset", "app",
      "Session.save_style_preset(id=None, name=None, *, page_width_mm=None, page_height_mm=None, keep_aspect_ratio=None, target_dpi=None, margin_px=None, frame_preset=None, axis_line_width=None, minor_tick_len=None, major_tick_len=None, font_family=None, axis_title_pt=None, tick_label_pt=None, legend_pt=None, bold_title=None, bold_tick=None, bold_legend=None, curve_width=None, symbol_size=None, legend_frame=None, format_isij_unit_slash=None, large_slide_layout=None, slide_paste_percent=None)",
      "Create or update a personal graph style preset (or override a built-in preset); omitted fields keep defaults or the values of the existing preset with this 'id' (without an 'id': with this 'name'). Returns the 'id' of the stored preset.",
      "id:str=''; name:str=''; page_width_mm:float=85.0; page_height_mm:float=85.0; keep_aspect_ratio:bool=true; target_dpi:int=600; margin_px:int=6; frame_preset:int=0; axis_line_width:int=1; minor_tick_len:int=2; major_tick_len:int=4; font_family:str='Arial'; axis_title_pt:float=11.0; tick_label_pt:float=10.0; legend_pt:float=9.0; bold_title:bool=false; bold_tick:bool=false; bold_legend:bool=false; curve_width:float=2.0; min_curve_width:float=2.0; symbol_size:int=7; min_symbol_size:int=7; legend_frame:int=0; format_isij_unit_slash:bool=true; large_slide_layout:bool=false; slide_paste_percent:float=null",
      "app.save_style_preset(id='lab_custom', name='Lab Custom 90mm', page_width_mm=90.0, target_dpi=600)" },
    { "app.delete_style_preset", "app", "Session.delete_style_preset(id, *, reset=False)",
      "Delete a personal graph style preset, or pass reset=True to restore a built-in preset to factory defaults.",
      "id:str*; reset:bool=false", "app.delete_style_preset('lab_custom')" },
    { "app.check_updates", "app", "Session.check_updates()",
      "Check release feed metadata for available ToriGraph updates.",
      "feed_url:str=''; include_prerelease:bool=false; current_version:str=null; timeout_ms:int=10000",
      "app.check_updates()" },
    { "app.list_actions", "app", "Session.list_actions(filter_text=None)",
      "List registered QAction commands and shortcuts.", "filter:str=''",
      "app.list_actions('grid')" },
    { "app.trigger_action", "app", "Session.trigger_action(name, *, checked=None)",
      "Trigger a safe view/navigation/toggle QAction or 0-arg slot from a fixed allow-list (destructive commands and modal dialogs are rejected with -32602).",
      "name:str*; checked:bool=null", "app.trigger_action('actionNextWindow')" },
    { "app.grab_gui_diagnostic", "app", "Session.call(method='app.grab_gui_diagnostic', path='')",
      "Capture main-window screenshot and ribbon/dock/table geometry diagnostics.",
      "path:str=''; width:int=0; height:int=0; ribbon_tab:int=0; show_explorer:bool=null; expand_inspector:bool=null; inspector_tab:int=null; scroll_inspector:bool|int=null; focus_hud:bool=null; workspace_mode:str=''\x5btabs|split|mdi]; dock_explorer:str=''\x5bleft|right|bottom]; explorer_width:int=null; focus_table_drawer:bool=null; check_all_tabs:bool=true",
      "app.call('app.grab_gui_diagnostic', path='ui.png')" },
    { "gui.record_start", "gui", "Session.gui_record_start(path=None, *, record_hover=False, move_interval_ms=15)",
      "Start recording the user's mouse, wheel and key operations (locally, until gui.record_stop; keys typed into password fields are not recorded).",
      "path:str=''; record_hover:bool=false; move_interval_ms:int=15",
      "app.gui_record_start()" },
    { "gui.record_stop", "gui", "Session.gui_record_stop(path=None, *, include_recording=True)",
      "Stop recording; return the JSON recording and/or save it to a local file.",
      "path:str=''; include_recording:bool=true",
      "rec = app.gui_record_stop('ops.json')" },
    { "gui.record_status", "gui", "Session.gui_record_status()",
      "Report whether an operation recording or replay is running and how many events were recorded.",
      "", "app.gui_record_status()" },
    { "gui.replay", "gui",
      "Session.gui_replay(recording=None, *, path=None, speed=1.0, max_gap_ms=2000, screenshot=None, screenshot_target='main')",
      "Replay a recorded operation sequence as real mouse / key events and optionally save a PNG of the result. Stops with an error naming the event whose widget cannot be found.",
      "path:str=''; recording:dict=null; speed:float=1.0; max_gap_ms:int=2000; settle_ms:int=100; timeout_ms:int=120000; coords:str='auto'[auto|pixel|relative]; shortcuts:bool=true; screenshot:str=''; screenshot_target:str='main'; check:bool=true",
      "app.gui_replay('ops.json', speed=0, screenshot='after.png')" },
    { "gui.tree", "gui",
      "Session.gui_tree(*, target=None, window=None, visible_only=True, max_depth=8, max_nodes=400, text_contains=None, name_contains=None, class_name=None)",
      "Inspect the Qt widget hierarchy, top-level windows, objectNames, texts, rects, and GuiEventRecorder target descriptors.",
      "target:dict=null; window:str=''; visible_only:bool=true; max_depth:int=8; max_nodes:int=400; text_contains:str=''; name_contains:str=''; class_name:str=''",
      "app.gui_tree(name_contains='Ribbon')" },
    { "gui.click", "gui",
      "Session.gui_click(*, target=None, object_name=None, text=None, window=None, button='left', double_click=False, mods=None, x=None, y=None, settle_ms=80)",
      "Synthesize a real user mouse click or double-click on a Qt widget resolved by target descriptor, objectName, or display text.",
      "target:dict=null; object_name:str=''; text:str=''; window:str=''; button:str='left'[left|right|middle]; double_click:bool=false; mods:list=[]; x:float=null; y:float=null; settle_ms:int=80; timeout_ms:int=10000",
      "app.gui_click(object_name='RibbonQuickGuideBtn')" },
    { "gui.key", "gui",
      "Session.gui_key(*, key=None, shortcut=None, text=None, mods=None, target=None, object_name=None, settle_ms=50)",
      "Synthesize real key presses, shortcuts, or typed text into the focused or targeted Qt widget.",
      "key:str=''; shortcut:str=''; text:str=''; mods:list=[]; target:dict=null; object_name:str=''; window:str=''; settle_ms:int=50; timeout_ms:int=10000",
      "app.gui_key(shortcut='Ctrl+Z')" },
    { "gui.screenshot", "gui",
      "Session.gui_screenshot(path, *, target='main', widget_target=None)",
      "Capture a PNG screenshot of the main window, active window, screen, project window, objectName widget, or GuiEventRecorder target.",
      "path:str*; target:str='main'; widget_target:dict=null",
      "app.gui_screenshot('ui.png', target='main')" },
    { "gui.layout_lint", "gui",
      "Session.gui_layout_lint(graph=None, *, auto_adjust=False)",
      "Run LayoutLint text-clipping/overlap/outside-page checks on a graph page and optionally auto-adjust margins.",
      "graph:str=''; auto_adjust:bool=false",
      "app.gui_layout_lint(auto_adjust=True)" },
    { "gui.ui_lint", "gui",
      "Session.gui_ui_lint(window=None, *, check_mnemonics=True)",
      "Audit visible Qt widgets for toolbar overflow, clipped combo/button text, and duplicate menu mnemonics.",
      "window:str=''; check_mnemonics:bool=true; check_context_menus:bool=true",
      "app.gui_ui_lint()" },

    // 1b. Workbooks (several worksheets as sheet tabs of one window)
    { "workbook.create", "workbook", "Session.new_workbook(name=None, sheets=1, *, tables=None)",
      "Create a workbook with new empty sheets, or group existing worksheets (tables) into one.",
      "name:str=''; sheets:int=1; tables:list=[]", "wb = app.new_workbook('Specimens', sheets=3)" },
    { "workbook.list", "workbook", "Session.list_workbooks()",
      "List workbooks with their sheets (table names, tab labels) and the visible sheet.", "",
      "app.list_workbooks()" },
    { "workbook.add_sheet", "workbook", "WorkbookProxy.add_sheet(name=None, *, index=-1)",
      "Add a new empty sheet (worksheet table '<book>_<name>') to a workbook.",
      "book:str*; name:str=''; index:int=-1; activate:bool=true", "t = wb.add_sheet('S2')" },
    { "workbook.attach_sheet", "workbook", "WorkbookProxy.attach(table, *, index=-1)",
      "Move an existing stand-alone worksheet of the same folder into a workbook.",
      "book:str*; table:str*; index:int=-1", "wb.attach('Table1')" },
    { "workbook.detach_sheet", "workbook", "Session.call('workbook.detach_sheet', table=...)",
      "Take a sheet out of its workbook; it becomes a stand-alone worksheet.",
      "table:str*", "app.call('workbook.detach_sheet', table='Book1_Sheet2')" },
    { "workbook.set_current", "workbook", "WorkbookProxy.set_current(table)",
      "Show the given sheet in the workbook window (the sheet tab is selected).", "table:str*",
      "wb.set_current('Book1_Sheet2')" },
    { "workbook.move_sheet", "workbook", "WorkbookProxy.move_sheet(table, index)",
      "Move a sheet tab to a new position (0 = first).", "table:str*; index:int*",
      "wb.move_sheet('Book1_Sheet3', 0)" },
    { "workbook.rename_sheet", "workbook", "WorkbookProxy.rename_sheet(table, name)",
      "Rename a sheet (graphs and column formulas follow the new table name).",
      "table:str*; name:str*", "wb.rename_sheet('Book1_Sheet1', 'Raw')" },
    { "workbook.rename", "workbook", "WorkbookProxy.rename(new_name)",
      "Rename a workbook (the sheets keep their table names, so references stay valid).", "book:str*; new_name:str*",
      "wb.rename('Specimens')" },
    { "workbook.delete_sheet", "workbook", "Session.call('workbook.delete_sheet', table=...)",
      "Delete a sheet (worksheet table) from its workbook.",
      "table:str*", "app.call('workbook.delete_sheet', table='Book1_Sheet2')" },
    { "workbook.ungroup", "workbook", "WorkbookProxy.ungroup()",
      "Dissolve a workbook: every sheet becomes a stand-alone worksheet.", "book:str*",
      "wb.ungroup()" },

    // 2. Worksheet (table.*)
    { "table.create", "table", "Session.create_table(rows=30, cols=2, *, name=None, columns=None)",
      "Create a new worksheet Table (numeric columns default to 'g' 6-digit display; non-ASCII names preserved in windowLabel).",
      "rows:int=30; cols:int=2; name:str=''; columns:list=[]; designations:list|dict=null",
      "tbl = app.create_table(rows=20, cols=2, name='Tensile')" },
    { "table.get_info", "table", "TableProxy.info()",
      "Return worksheet dimensions, column names, modes, plot designations, long names, and units.",
      "table:str=''", "tbl.info()" },
    { "table.resize", "table", "TableProxy.resize(rows=None, cols=None)",
      "Resize worksheet row count and/or column count.",
      "table:str=''; rows:int=null; cols:int=null", "tbl.resize(rows=100, cols=4)" },
    { "table.add_column", "table",
      "TableProxy.add_column(name=None, *, plot_designation='Y', mode='numeric', units=None, long_name=None, data=None)",
      "Append a new column with optional metadata and initial values.",
      "table:str=''; name:str=''; plot_designation:str='Y'[X|Y|Z|xErr|yErr|Label|None]; mode:str='numeric'[numeric|text|datetime]; units:str=''; long_name:str=''; data:list=null; comment:str=''; numeric_format:str=null; precision:int=null",
      "tbl.add_column('TrueStress', units='MPa', data=[100.0, 210.0])" },
    { "table.remove_column", "table", "TableProxy.remove_column(col)",
      "Remove a column by 0-based index or name.", "table:str=''; col:int|str*",
      "tbl.remove_column('TempCol')" },
    { "table.set_column_data", "table",
      "TableProxy.set_column(col, data, *, mode=None, units=None, long_name=None, plot_designation=None)",
      "Write an array of numeric or text values (None/NaN stored as invalid cells) and optional metadata.",
      "table:str=''; col:int|str*; data:list*; mode:str=''; units:str=''; long_name:str=''; plot_designation:str=''; name:str=null; comment:str=null; numeric_format:str=null; precision:int=null",
      "tbl.set_column('Strain', [0.0, 0.2, 0.5], units='%', plot_designation='X')" },
    { "table.get_column_data", "table",
      "TableProxy.get_column(col, *, compact=False, include_masked=True)",
      "Read column values (null for invalid/NaN cells) and sparse/dense row mask metadata. With include_masked=false masked cells are null as well.",
      "table:str=''; col:int|str*; compact:bool=false; include_masked:bool=true; start_row:int=0; end_row:int=null",
      "vals = tbl.get_column('Stress')" },
    { "table.set_data_dict", "table",
      "TableProxy.set_data_dict(data, *, units=None, long_names=None, designations=None, comments=None)",
      "Populate multiple named columns in one call with units, long_names, and plot designations.",
      "table:str=''; data:dict*; units:dict=null; long_names:dict=null; comments:dict=null; designations:dict=null; column_order:list=null; meta:dict=null; name:str=''",
      "tbl.set_data_dict({'Strain': [0, 1], 'Stress': [0, 210]}, units={'Strain': '%', 'Stress': 'MPa'})" },
    { "table.paste_tsv", "table",
      "TableProxy.paste_tsv(text=None, *, header=None, separator=None, units_row=None, start_row=0, start_col=0)",
      "Paste TSV/CSV text (or system clipboard) into a worksheet with automatic separator, 2-row [Name, Units], and 'Name (Unit)' header promotion. Without header, the first row names the columns if start_row is 0 and it is not a row of numbers.",
      "table:str=''; text:str=''; tsv:str=''; header:bool|null=null; separator:str=''; units_row:int|bool|null=null; start_row:int=0; start_col:int=0; name:str=''; create_table:bool=false; encoding:str=''; numeric:bool=true",
      "tbl.paste_tsv('Strain (%)\\tStress (MPa)\\n0.0\\t0.0\\n0.2\\t410.0')" },
    { "table.set_cell", "table", "TableProxy.set_cell(row, col, value)",
      "Set a single cell value (None/'NaN'/'' on a numeric column clears the cell to NaN without flipping column mode to text).",
      "table:str=''; row:int*; col:int|str*; value:float|str|null*",
      "tbl.set_cell(0, 'Stress', 412.5)" },
    { "table.get_cell", "table", "TableProxy.get_cell(row, col)",
      "Read a single cell's value, formatted text, invalid flag, and mask state.",
      "table:str=''; row:int*; col:int|str*", "tbl.get_cell(0, 'Stress')" },
    { "table.set_column_meta", "table",
      "TableProxy.set_meta(col, *, name=None, long_name=None, units=None, comment=None, plot_designation=None, mode=None)",
      "Update column name, Long Name, Units, Comment, plot designation, mode, or numeric format.",
      "table:str=''; col:int|str*; name:str=''; long_name:str=''; units:str=''; comment:str=''; plot_designation:str=''; mode:str=''; numeric_format:str=null; precision:int=null",
      "tbl.set_meta('Stress', long_name='Engineering Stress', units='MPa')" },
    { "table.set_col_metadata", "table",
      "TableProxy.set_meta(col, *, long_name=None, units=None)",
      "Alias of table.set_column_meta.",
      "table:str=''; col:int|str*; name:str=''; long_name:str=''; units:str=''; comment:str=''; plot_designation:str=''; mode:str=''; numeric_format:str=null; precision:int=null",
      "tbl.set_meta(1, units='MPa')" },
    { "table.get_column_meta", "table", "TableProxy.get_meta(col)",
      "Return column metadata (name, mode, plot_designation, long_name, units, comment, formula).",
      "table:str=''; col:int|str*", "tbl.get_meta('Stress')" },
    { "table.set_formula", "table", "TableProxy.set_formula(col, formula, *, recalculate=True)",
      "Assign a muParser column formula (e.g. 'col(\"Stress\")*(1+col(\"Strain\")/100)') and evaluate it.",
      "table:str=''; col:int|str*; formula:str*; recalculate:bool=true",
      "tbl.set_formula('TrueStress', 'col(\"Stress\")*(1+col(\"Strain\")/100)')" },
    { "table.recalculate", "table", "TableProxy.recalculate(col=None)",
      "Recalculate one or all formula columns in the worksheet.",
      "table:str=''; col:int|str=null", "tbl.recalculate()" },
    { "table.mask_rows", "table", "TableProxy.mask_rows(rows=None, *, col=None, start_row=None, end_row=None)",
      "Mask outlier rows so fits and statistics exclude them without deleting data.",
      "table:str=''; rows:list[int]=null; col:int|str=null; start_row:int=null; end_row:int=null",
      "tbl.mask_rows([5, 6], col='Stress')" },
    { "table.unmask_rows", "table", "TableProxy.unmask_rows(rows=None, *, col=None)",
      "Unmask specified rows (or all rows if omitted).",
      "table:str=''; rows:list[int]=null; col:int|str=null; start_row:int=null; end_row:int=null",
      "tbl.unmask_rows()" },
    { "table.clear_masks", "table", "TableProxy.clear_masks(col=None)",
      "Clear all row masks on one column or the entire table.",
      "table:str=''; col:int|str=null", "tbl.clear_masks()" },
    { "table.get_masked_rows", "table", "TableProxy.get_masked_rows(col=None)",
      "Return 0-based indices of masked rows in a column.",
      "table:str=''; col:int|str=null", "tbl.get_masked_rows('Stress')" },
    { "table.sort", "table", "TableProxy.sort(by_col=0, *, ascending=True, only_column=False)",
      "Sort the entire worksheet (or a single column) by a leading column.",
      "table:str=''; by:int|str=0; ascending:bool=true; only_column:bool=false",
      "tbl.sort('Strain', ascending=True)" },
    { "table.column_stats", "table", "TableProxy.stats(col=None, *, ignore_masked=True)",
      "Compute descriptive statistics (n, mean, sd, se, min, q1, median, q3, iqr, max, sum) per column.",
      "table:str=''; col:int|str=null; ignore_masked:bool=true", "tbl.stats('Stress')" },
    { "table.row_stats", "table",
      "TableProxy.row_stats(rows=None, *, start_row=None, end_row=None)",
      "Compute descriptive statistics across numeric columns for each row.",
      "table:str=''; rows:list[int]=null; start_row:int=null; end_row:int=null",
      "tbl.row_stats([0, 1, 2])" },
    { "table.export_csv", "table", "TableProxy.export_csv(path, *, separator=',', header=True, with_comments=False)",
      "Export worksheet contents to an RFC 4180 UTF-8 CSV or TSV file.",
      "table:str=''; path:str*; separator:str=','; header:bool=true; with_comments:bool=false",
      "tbl.export_csv('results.csv')" },
    { "table.to_matrix", "table", "TableProxy.to_matrix(name=None)",
      "Convert numeric worksheet cells into a Matrix window (preserving invalid cells as NaN).",
      "table:str=''; name:str=''", "m = tbl.to_matrix('GridMat')" },

    // 3. Matrix (matrix.*)
    { "matrix.create", "matrix",
      "Session.create_matrix(rows=32, cols=32, *, name=None, x_min=0.0, x_max=1.0, y_min=0.0, y_max=1.0)",
      "Create a 2D numeric Matrix window with optional physical X/Y coordinate bounds.",
      "rows:int=32; cols:int=32; name:str=''; x_min:float=null; x_max:float=null; y_min:float=null; y_max:float=null",
      "m = app.create_matrix(64, 64, name='Field', x_min=-1, x_max=1, y_min=-1, y_max=1)" },
    { "matrix.get_info", "matrix", "MatrixProxy.info()",
      "Return matrix dimensions, physical coordinate bounds, and value range.",
      "matrix:str=''", "m.info()" },
    { "matrix.set_coordinates", "matrix", "MatrixProxy.set_coordinates(x_min, x_max, y_min, y_max)",
      "Set physical X and Y coordinate bounds of the matrix.",
      "matrix:str=''; x_min:float*; x_max:float*; y_min:float*; y_max:float*",
      "m.set_coordinates(0.0, 10.0, 0.0, 10.0)" },
    { "matrix.set_data", "matrix", "MatrixProxy.set_data(rows_2d)",
      "Populate matrix cells from a 2D row-major array (null/NaN preserved as quiet_NaN).",
      "matrix:str=''; data:list[list[float]]*", "m.set_data([[1.0, 2.0], [3.0, 4.0]])" },
    { "matrix.get_data", "matrix", "MatrixProxy.get_data()",
      "Read matrix cells as a 2D row-major array (null for NaN).", "matrix:str=''",
      "grid = m.get_data()" },
    { "matrix.set_formula", "matrix", "MatrixProxy.set_formula(formula)",
      "Evaluate a muParser expression f(x, y, i, j) over all matrix cells.",
      "matrix:str=''; formula:str*", "m.set_formula('exp(-(x*x+y*y))')" },
    { "matrix.transpose", "matrix", "MatrixProxy.transpose()", "Transpose the matrix in-place.",
      "matrix:str=''", "m.transpose()" },
    { "matrix.invert", "matrix", "MatrixProxy.invert()",
      "Invert a square non-singular finite matrix in-place (throws -32602 if non-square or NaN/Inf).",
      "matrix:str=''", "m.invert()" },
    { "matrix.determinant", "matrix", "MatrixProxy.determinant()",
      "Compute the determinant of a square finite matrix (throws -32602 if non-square or NaN/Inf).",
      "matrix:str=''", "det = m.determinant()" },
    { "matrix.flip", "matrix", "MatrixProxy.flip(mode='h')",
      "Mirror or rotate matrix ('h', 'v', 'rot90_cw', 'rot90_ccw').",
      "matrix:str=''; mode:str*[h|v|rot90_cw|rot90_ccw]", "m.flip('h')" },
    { "matrix.fft2d", "matrix", "MatrixProxy.fft2d(*, inverse=False, shift_center=True)",
      "Compute 2D FFT (or inverse 2D FFT) into a new Matrix; 'name' in the result is its name.",
      "matrix:str=''; inverse:bool=false; shift_center:bool=true", "spec = app.matrix(m.fft2d()['name'])" },
    { "matrix.filter2d", "matrix",
      "MatrixProxy.filter2d(method='gaussian', *, sigma=1.2, radius=1, in_place=True, plot_heatmap=False)",
      "Apply 2D image/surface filter ('gaussian', 'median', 'laplacian', 'sobel', 'planar_tilt'). 'laplacian' sharpens: each value becomes z + sigma * (z - mean of its 4 neighbours). The SDK method overwrites the matrix unless in_place=False; the RPC makes a new matrix unless in_place is true.",
      "matrix:str=''; method:str='gaussian'[gaussian|median|laplacian|sobel|planar_tilt]; sigma:float=1.5; radius:int=1; in_place:bool=false; plot_heatmap:bool=false",
      "m.filter2d('gaussian', sigma=1.2, in_place=True)" },
    { "matrix.analyze_2d_peaks", "matrix",
      "MatrixProxy.analyze_2d_peaks(*, max_peaks=10, prominence=0.1, graph=None)",
      "Find 2D local maxima and fit 2D Gaussian centers, amplitudes, FWHMs, and volumes. prominence is a fraction (0 to 1) of the Z range.",
      "matrix:str=''; max_peaks:int=10; prominence:float=0.1; graph:str=''; layer:int=null",
      "pks = m.analyze_2d_peaks(max_peaks=5)" },
    { "matrix.to_table", "matrix", "MatrixProxy.to_table(name=None)",
      "Convert matrix into a numeric worksheet Table (preserving NaN cells as invalid).",
      "matrix:str=''; name:str=''", "tbl = m.to_table('FromMat')" },

    // 4. Plotting (plot.*)
    { "plot.xy", "plot",
      "Session.plot_xy(table=None, x_col=None, y_cols=None, *, style='line_symbol', y_err_cols=None, graph_name=None, title=None, xlabel=None, ylabel=None, xlim=None, ylim=None, color=None, lw=None, ls=None, marker=None, ms=None, symbol_skip=None)",
      "Create a 2D XY plot (line, scatter, line_symbol, spline, area, vertical_bars, steps, stem; auto-applies category labels when X column is text) with optional per-series error bars and inline curve styling.",
      "table:str=''; x_col:int|str=null; y_cols:list|str=null; y_err_col:int|str=null; y_err_cols:list=null; style:str='line_symbol'[line|scatter|line_symbol|spline|vertical_bars|horizontal_bars|area|vertical_steps|horizontal_steps|drop_lines]; bar_gap:int=null; graph_name:str=''; title:str=''; xlabel:str=''; ylabel:str=''; xlim:list[float]=null; ylim:list[float]=null; color:str=''; lw:float=null; ls:str=''; marker:str=''; ms:int=null; symbol_skip:int=null; x_err_col:int|str=null; horizontal:bool=false; percent_100:bool=false; bar_offset:int=0; legend:bool=true; alpha:float=null; label:str=null; symbol_hollow:bool=null",
      "g = app.plot_xy(tbl, 'Strain', ['Stress'], style='line', lw=2.0, color='#0072B2')" },
    { "plot.stacked_bars", "plot",
      "Session.plot_stacked_bars(table=None, x_col=None, y_cols=None, *, horizontal=False, percent_100=False, legend=True)",
      "Create a stacked vertical or horizontal bar/column chart (supports text category X columns). percent_100=True draws the shares on an axis of exactly 0..100 % with the legend outside the frame; legend=False hides the legend. y_err_cols: one error column (or null) per series, drawn at the end of its part.",
      "table:str=''; x_col:int|str=null; y_cols:list=null; horizontal:bool=false; percent_100:bool=false; bar_gap:int=25; bar_offset:int=0; legend:bool=true; graph_name:str=''; y_err_col:int|str=null; y_err_cols:list=null; title:str=null; xlabel:str=null; ylabel:str=null; xlim:list[float]=null; ylim:list[float]=null",
      "g = app.plot_stacked_bars(tbl, 'Sample', ['PhaseA', 'PhaseB'], percent_100=True)" },
    { "plot.add_curve", "plot",
      "GraphProxy.add_curve(table, y_col, *, x_col=None, style='line_symbol', layer=None, right_axis=False, color=None, lw=None, ls=None, marker=None, ms=None, symbol_skip=None)",
      "Add a data curve onto an existing graph layer (supports inline matplotlib style kwargs).",
      "graph:str=''; table:str=''; y_col:int|str*; x_col:int|str=null; style:str='line_symbol'; layer:int=null; right_axis:bool=false; color:str=''; lw:float=null; ls:str=''; marker:str=''; ms:int=null; symbol_skip:int=null; symbol_hollow:bool=null; alpha:float=null; label:str=null",
      "g.add_curve(tbl, 'Stress_300C', x_col='Strain', ls='--', color='#D55E00')" },
    { "plot.remove_curve", "plot", "GraphProxy.remove_curve(curve=0, *, layer=None)",
      "Remove a curve from a graph layer by title or 0-based index.",
      "graph:str=''; curve:int|str=0; layer:int=null", "g.remove_curve(0)" },
    { "plot.add_error_bars", "plot",
      "GraphProxy.add_error_bars(err_col, *, curve=None, table=None, direction='y', layer=None)",
      "Attach X or Y error bars from a worksheet column to an existing curve. Without table, err_col is taken from the curve's own worksheet.",
      "graph:str=''; err_col:int|str*; curve:int|str=null; table:str=''; direction:str='y'[x|y]; layer:int=null; color:str=null; width:int=1; cap:int=8",
      "g.add_error_bars('Stress_SD', curve='Stress')" },
    { "plot.double_y", "plot",
      "Session.plot_double_y(table=None, x_col=None, y_left_col=None, y_right_col=None, *, graph_name=None)",
      "Create a dual-Y-axis plot with left and right Y curves.",
      "table:str=''; x_col:int|str=null; y_left_col:int|str=null; y_right_col:int|str=null; graph_name:str=''; title:str=null; xlabel:str=null; ylabel:str=null; xlim:list[float]=null; ylim:list[float]=null",
      "g = app.plot_double_y(tbl, 'Time', 'Temp', 'Load')" },
    { "plot.waterfall", "plot",
      "Session.plot_waterfall(table=None, *, x_col=None, y_cols=None, offset_x=0.0, offset_y=15.0)",
      "Create an offset waterfall multi-curve plot (e.g. XRD / Raman temperature series, top-to-bottom legend order).",
      "table:str=''; x_col:int|str=null; y_cols:list=null; offset_x:float=0.0; offset_y:float=15.0; x_offset_pct:float=0.0; y_offset_pct:float=15.0; normalize:bool=false; graph_name:str=''; title:str=null; xlabel:str=null; ylabel:str=null; xlim:list[float]=null; ylim:list[float]=null",
      "g = app.plot_waterfall(tbl, x_col='TwoTheta', y_cols=['300K', '500K', '700K'])" },
    { "plot.histogram", "plot",
      "Session.plot_histogram(table=None, col=None, *, bins=None, bin_size=None, stacked=False, overlay_pdf=False, graph_name=None)",
      "Plot a frequency histogram from one or more numeric columns with optional custom bins, stacked panels, and Normal PDF overlay.",
      "table:str=''; col:int|str=null; cols:list=null; bins:int=null; bin_size:float=null; bin_min:float=null; bin_max:float=null; stacked:bool=false; overlay_pdf:bool|str=false; graph_name:str=''; legend:bool=null; title:str=null; xlabel:str=null; ylabel:str=null; xlim:list[float]=null; ylim:list[float]=null",
      "g = app.plot_histogram(tbl, 'GrainSize_um', bins=20, overlay_pdf=True)" },
    { "plot.box", "plot",
      "Session.plot_box(table=None, cols=None, *, notched=False, whisker_mode='1.5iqr', show_points=False, graph_name=None)",
      "Create a statistical box-and-whisker plot across one or more columns.",
      "table:str=''; cols:list=null; notched:bool=false; whisker_mode:str='1.5iqr'[1.5iqr|sd|se|minmax|p5_95|p10_90|p1_99]; show_points:bool=false; graph_name:str=''; graph:str=''; layer:int=null; legend:bool=null; title:str=null; xlabel:str=null; ylabel:str=null; xlim:list[float]=null; ylim:list[float]=null",
      "g = app.plot_box(tbl, ['BatchA', 'BatchB'])" },
    { "plot.violin", "plot",
      "Session.plot_violin(table=None, cols=None, *, show_points=True, graph_name=None)",
      "Create a kernel-density violin plot across numeric columns.",
      "table:str=''; cols:list=null; show_points:bool=true; graph_name:str=''; graph:str=''; layer:int=null; legend:bool=null; title:str=null; xlabel:str=null; ylabel:str=null; xlim:list[float]=null; ylim:list[float]=null",
      "g = app.plot_violin(tbl, ['BatchA', 'BatchB'])" },
    { "plot.pareto", "plot",
      "Session.plot_pareto(table=None, category_col=None, value_col=None, *, graph_name=None)",
      "Create a sorted Pareto bar + cumulative percentage curve chart with category X labels.",
      "table:str=''; category_col:int|str=null; value_col:int|str=null; graph_name:str=''; show_80_line:bool=true; title:str=null; xlabel:str=null; ylabel:str=null; xlim:list[float]=null; ylim:list[float]=null",
      "g = app.plot_pareto(tbl, 'DefectType', 'Count')" },
    { "plot.qq", "plot", "Session.plot_qq(table=None, col=None, *, graph_name=None)",
      "Create a Normal Q-Q probability plot for a numeric column.",
      "table:str=''; col:int|str=null; graph_name:str=''; title:str=null; xlabel:str=null; ylabel:str=null; xlim:list[float]=null; ylim:list[float]=null",
      "g = app.plot_qq(tbl, 'Strength')" },
    { "plot.pie", "plot", "Session.plot_pie(table=None, col=None, *, label_col=None, graph_name=None)",
      "Create a 2D pie chart from positive numeric values.",
      "table:str=''; col:int|str=null; label_col:int|str=null; graph_name:str=''; legend:bool=null; title:str=null; xlabel:str=null; ylabel:str=null; xlim:list[float]=null; ylim:list[float]=null",
      "g = app.plot_pie(tbl, 'Fraction')" },
    { "plot.vectors", "plot",
      "Session.plot_vectors(table=None, x_col=None, y_col=None, u_col=None, v_col=None, *, mode='xyxy')",
      "Create a 2D vector field plot ('xyxy' endpoints or 'xyam' angle/magnitude).",
      "table:str=''; x_col:int|str=null; y_col:int|str=null; u_col:int|str=null; v_col:int|str=null; mode:str='xyxy'[xyxy|xyam]; color:str=''; lw:float=null; head_length:int=null; head_angle:int=null; graph_name:str=''; title:str=null; xlabel:str=null; ylabel:str=null; xlim:list[float]=null; ylim:list[float]=null",
      "g = app.plot_vectors(tbl, 'X', 'Y', 'X2', 'Y2', mode='xyxy')" },
    { "plot.ternary", "plot",
      "Session.plot_ternary(table, a_col=0, b_col=1, c_col=2, *, graph_name=None)",
      "Create a ternary composition plot from three columns (A + B + C).",
      "table:str=''; a_col:int|str=null; b_col:int|str=null; c_col:int|str=null; graph_name:str=''",
      "g = app.plot_ternary(tbl, 'Fe', 'Cr', 'Ni')" },
    { "plot.polar", "plot",
      "Session.plot_polar(table=None, theta_col=0, r_cols=None, *, theta_in_radians=False, graph_name=None)",
      "Create a 2D polar coordinate plot (theta, r) with circular radial & angular grid rings.",
      "table:str=''; theta_col:int|str=null; r_col:int|str=null; r_cols:list=null; theta:list[float]=null; r:list[float]=null; theta_in_radians:bool=false; radians:bool=false; style:str='line'[line|scatter|line_symbol]; color:str=''; lw:float=null; graph_name:str=''; ls:str|int=null; marker:str|int=null; ms:float=null; symbol_skip:int=null; symbol_hollow:bool=null; alpha:float=null; label:str=null; title:str=null; xlabel:str=null; ylabel:str=null; xlim:list[float]=null; ylim:list[float]=null",
      "g = app.plot_polar(tbl, 'Angle_deg', 'Gain')" },
    { "plot.function", "plot",
      "Session.plot_function(formula, *, x_min=0.0, x_max=10.0, points=200, type='normal')",
      "Plot an analytical 2D function f(x), parametric [x(t), y(t)], or polar r(t).",
      "formula:str|list*; x_min:float=0.0; x_max:float=10.0; points:int=200; type:str='normal'[normal|parametric|polar]; variable:str='x'; graph:str=''; graph_name:str=''; layer:int=null; color:str=null; lw:float=null; ls:str|int=null; marker:str|int=null; ms:float=null; symbol_skip:int=null; symbol_hollow:bool=null; alpha:float=null; label:str=null; title:str=null; xlabel:str=null; ylabel:str=null; xlim:list[float]=null; ylim:list[float]=null",
      "g = app.plot_function('sin(x)/x', x_min=0.1, x_max=20.0)" },
    { "plot.matrix", "plot",
      "Session.plot_matrix(matrix=None, *, style='colormap', palette='viridis', colormap=None, levels=None)",
      "Plot a 2D Matrix as a colormap heatmap, contour map, or grayscale image.",
      "matrix:str=''; style:str='colormap'[colormap|contour|grayscale]; palette:str='viridis'; colormap:str=''; levels:int=null; use_colormap_pen:bool=null; show_colorbar:bool=true; colorbar_title:str=''; graph_name:str=''; reverse:bool=null; graph:str=''; layer:int=null; title:str=null; xlabel:str=null; ylabel:str=null; xlim:list[float]=null; ylim:list[float]=null",
      "g = app.plot_matrix(m, style='colormap', palette='viridis')" },
    { "plot.3d_matrix", "plot", "Session.plot_3d_matrix(matrix=None, *, style='surface')",
      "Create an interactive 3D surface/mesh/bars plot from a Matrix.",
      "matrix:str=''; style:str='surface'[surface|wireframe|hidden_line|bars|scatter]; graph_name:str=''",
      "g3 = app.plot_3d_matrix(m, style='surface')" },
    { "plot.3d_xyz", "plot",
      "Session.plot_3d_xyz(table, x_col=0, y_col=1, z_col=2, *, style='scatter')",
      "Create a 3D XYZ scatter, trajectory, bar, or ribbon plot from worksheet columns. "
      "A ribbon is a band of constant width that shows z_col against x_col; y_col is not used.",
      "table:str=''; x_col:int|str=null; y_col:int|str=null; z_col:int|str=null; style:str='scatter'[scatter|trajectory|bars|ribbon]; graph_name:str=''",
      "g3 = app.plot_3d_xyz(tbl, 'X', 'Y', 'Z')" },
    { "plot.3d_function", "plot",
      "Session.plot_3d_function(formula, *, x_min=-5, x_max=5, y_min=-5, y_max=5, z_min=None, z_max=None)",
      "Create a 3D analytical surface z = f(x, y). An omitted z_min / z_max is the range of f "
      "on the surface grid (widened a little when f is constant), so the surface is not clipped; "
      "a given bound clips the surface there.",
      "formula:str*; x_min:float=-5; x_max:float=5; y_min:float=-5; y_max:float=5; "
      "z_min:float=null; z_max:float=null; graph_name:str=''",
      "g3 = app.plot_3d_function('sin(x)*cos(y)')" },

    // 5. Graph Layout, Inspection, Styling & Export (graph.*)
    { "graph.get_info", "graph", "GraphProxy.info()",
      "Return semantic summary of graph page, layers, axes, curves, spectrograms, and reference lines.",
      "graph:str=''", "g.info()" },
    { "graph.inspect", "graph", "GraphProxy.inspect(*, include_ticks=True, diagnose=True)",
      "Return full semantic + pixel geometry state (layer/canvas/legend/marker bboxes, rendered ticks, curve bounds/clipping, symbol_skip) and 7 deterministic layout warnings.",
      "graph:str=''; include_ticks:bool=true; diagnose:bool=true",
      "snap = g.inspect(); print(snap['warnings'])" },
    { "graph.add_layer", "graph", "GraphProxy.add_layer(*, x=0, y=0, width=0, height=0)",
      "Add a new 2D plot layer to a MultiLayer graph window (returns 0-based layer index).",
      "graph:str=''; x:int=0; y:int=0; width:int=0; height:int=0; arrange:bool=true",
      "idx = g.add_layer()" },
    { "graph.remove_layer", "graph", "GraphProxy.remove_layer(layer)",
      "Remove a 0-based layer from a MultiLayer graph (requires >= 2 layers).",
      "graph:str=''; layer:int*", "g.remove_layer(1)" },
    { "graph.add_linked_layer", "graph",
      "GraphProxy.add_linked_layer(*, parent_layer=0, link_x=True, link_y=False, x_formula='x', y_formula='y')",
      "Add a transparent linked secondary-axis overlay layer (e.g. top-X Celsius / 1000/T).",
      "graph:str=''; parent_layer:int=0; link_x:bool=true; link_y:bool=false; x_formula:str='x'; y_formula:str='y'",
      "g.add_linked_layer(link_x=True, x_formula='1000/x - 273.15')" },
    { "graph.add_inset_layer", "graph",
      "GraphProxy.add_inset(*, source_layer=0, x_min=None, x_max=None, y_min=None, y_max=None, rel_x=None, rel_y=None, rel_w=None, rel_h=None, show_connectors=True)",
      "Add a zoomed inset layer over a parent ROI while keeping parent active_layer intact. Without rel_x .. rel_h (fractions of the parent frame) a free place is looked for; when only some are given the others are 0.54, 0.08, 0.38 and 0.38.",
      "graph:str=''; source_layer:int=0; x_min:float=null; x_max:float=null; y_min:float=null; y_max:float=null; rel_x:float=null; rel_y:float=null; rel_w:float=null; rel_h:float=null; show_connectors:bool=true; rect:list=null",
      "g.add_inset(x_min=0.0, x_max=0.5, y_min=0.0, y_max=450.0, show_connectors=True)" },
    { "graph.add_inset", "graph",
      "GraphProxy.add_inset(*, source_layer=0, x_min=None, x_max=None, y_min=None, y_max=None, show_connectors=True)",
      "Alias of graph.add_inset_layer.",
      "graph:str=''; source_layer:int=0; x_min:float=null; x_max:float=null; y_min:float=null; y_max:float=null; show_connectors:bool=true; rect:list=null; rel_x:float=null; rel_y:float=null; rel_w:float=null; rel_h:float=null",
      "g.add_inset(x_min=0.0, x_max=0.5)" },
    { "graph.arrange_layers", "graph",
      "GraphProxy.arrange_layers(rows=None, cols=None, *, row_spacing=None, col_spacing=None, share_x=False, share_y=False)",
      "Arrange primary layers into a rows x cols multi-panel grid (rows and cols keep their current value when left out).",
      "graph:str=''; rows:int=null; cols:int=null; row_spacing:int=null; col_spacing:int=null; left_margin:int=null; right_margin:int=null; top_margin:int=null; bottom_margin:int=null; share_x:bool=false; share_y:bool=false; fit:bool=false; margin:int=null",
      "g.arrange_layers(rows=2, cols=2)" },
    { "graph.merge_graphs", "graph",
      "Session.merge_graphs(graphs, *, rows=0, cols=0, name=None, panel_labels=True)",
      "Combine multiple open 2D MultiLayer graphs into a single multi-panel figure preserving linked overlays.",
      "graphs:list[str]*; rows:int=0; cols:int=0; name:str=''; panel_labels:bool=true; close_sources:bool=false; width_mm:float=null; height_mm:float=null; dpi:int=null; preset:str=''; hide_inner_axes:bool=false; panel_placement:str='outside_top_left'",
      "merged = app.merge_graphs([g1, g2], rows=1, cols=2)" },
    { "graph.set_page_size", "graph",
      "GraphProxy.set_page_size(width, height, unit='mm', dpi=300, *, page_view=None, zoom=None, frame_width=None, frame_height=None)",
      "Set physical journal figure dimensions (mm, cm, inch, or px) and export DPI. Settings that are left out in the RPC keep their current value. frame_width and frame_height fix the size of the plot frame (the area enclosed by the axes) in mm.",
      "graph:str=''; width:float*; height:float*; unit:str=null[mm|cm|inch|px]; dpi:int=null; page_view:bool=null; zoom:float=null; background_color:str=null; fit_layers:bool=true; frame_width:float=null; frame_height:float=null",
      "g.set_page_size(85, 65, unit='mm', dpi=600)" },
    { "graph.fit_page_to_layers", "graph", "GraphProxy.fit_page_to_layers(margin_px=14)",
      "Resize the page to tightly wrap all layers.", "graph:str=''; margin_px:int=14",
      "g.fit_page_to_layers()" },
    { "graph.fit_layers_to_page", "graph", "GraphProxy.fit_layers_to_page()",
      "Refit all primary layers into the current physical page dimensions.", "graph:str=''",
      "g.fit_layers_to_page()" },
    { "graph.apply_style_preset", "graph", "GraphProxy.apply_style_preset(preset)",
      "Apply one-click journal/slide typography & sizing preset ('isij_85mm', 'lab_slide_83mm', 'slide_28pt', 'journal_2col_175mm', or custom user preset).",
      "graph:str=''; preset:str='isij_85mm'[isij_85mm|lab_slide_83mm|slide_28pt|journal_2col_175mm]",
      "g.apply_style_preset('isij_85mm')" },
    { "graph.apply_frame_preset", "graph", "GraphProxy.apply_frame_preset(preset='box_inward', *, layer=None)",
      "Apply 4-wall box + inward ticks ('box_inward'/'box'), plain box ('box_plain'), open L-axes ('open_l'/'top_right_off'), or origin-crossed ('zero_crossed').",
      "graph:str=''; preset:str='box_inward'[box_inward|box|box_plain|open_l|top_right_off|zero_crossed]; layer:int=null",
      "g.apply_frame_preset('box_inward')" },
    { "graph.set_aspect_ratio", "graph", "GraphProxy.set_aspect_ratio(ratio=1.0, *, keep=True)",
      "Lock or set target canvas width/height aspect ratio.",
      "graph:str=''; ratio:float=1.0; keep:bool=true", "g.set_aspect_ratio(1.0, keep=True)" },
    { "graph.copy_format", "graph", "GraphProxy.copy_format(layer=None)",
      "Copy page, axis, frame, font, and curve style formatting to the format clipboard. layer=N copies that layer's format only (pasted onto every layer of the target, or onto paste_format's layer); without layer, every layer.",
      "graph:str=''; layer:int=null", "g.copy_format()" },
    { "graph.paste_format", "graph", "GraphProxy.paste_format(layer=None, scopes=None)",
      "Paste copied graph formatting onto another graph window; layer=N pastes onto that layer only.",
      "graph:str=''; layer:int=null; scopes:list|str=null",
      "g2.paste_format()" },
    { "graph.batch_clone", "graph", "GraphProxy.batch_clone(tables, *, x_col=None, y_cols=None)",
      "Clone a formatted template graph across multiple data tables. A curve takes the column with the same name, long name or place, or those given as x_col and y_cols (in the order of the Y columns of the graph). Curves without a column, and fits and other results of the original data, are left out and named in 'warnings'. A graph that shows only such results (stacked bars, Q-Q plot, FFT, ...) or a matrix is not cloned: make that plot from the other table itself.",
      "graph:str=''; tables:list[str]*; x_col:int|str=null; y_cols:list=null",
      "g.batch_clone(['Tbl2', 'Tbl3'])" },
    { "graph.set_title", "graph", "GraphProxy.set_title(title='', *, font_size=None, color=None, layer=None)",
      "Set or clear the layer plot title (enforcing non-bold Arial).",
      "graph:str=''; title:str=''; font_size:float=null; color:str=''; layer:int=null",
      "g.set_title('SUS304 Room-Temperature Tensile')" },
    { "graph.set_axis", "graph",
      "GraphProxy.set_axis(axis='x', *, title=None, min=None, max=None, lim=None, step=None, scale=None, title_font_size=None, numbers_font_size=None, show_labels=None, show_ticks=None, ticks_inward=None, unit_format=None, tick_format=None, precision=None, label_rotation=None, categories=None, layer=None)",
      "Configure axis title, limits (min/max or lim), linear/log10 scale, title/tick font sizes, tick/label visibility, unit format ('paren'|'slash'|'bracket'), numeric tick format, precision (digits; tick_format 'auto' chooses them by itself), rotation, and category labels.",
      "graph:str=''; axis:str='x'[x|y|top|right]; title:str=null; min:float=null; max:float=null; lim:list[float]=null; step:float=null; minor_ticks:int=null; scale:str=null[linear|log10]; inverted:bool=null; enabled:bool=null; backbone_visible:bool=null; show_backbone:bool=null; color:str=null; axis_color:str=null; title_color:str=null; numbers_color:str=null; font_family:str=null; font_size:float=null; title_font_size:float=null; tick_font_size:float=null; numbers_font_size:float=null; show_labels:bool=null; show_ticks:bool=null; ticks_inward:bool=null; unit_format:str=null[paren|slash|bracket]; tick_format:str|int=null[auto|f|e|superscript]; precision:int=null; label_rotation:float=null; rotation:float=null; categories:list[str]=null; layer:int=null; divide_by:float=null; prefix:str=null; suffix:str=null; axes_linewidth:int=null; ticks_linewidth:int=null",
      "g.set_axis('x', title='Strain (%)', lim=[0, 25], unit_format='paren')" },
    { "graph.set_category_labels", "graph",
      "GraphProxy.set_category_labels(labels, *, axis='x', layer=None)",
      "Assign discrete text category tick labels at integer coordinates 1..N on a graph axis.",
      "graph:str=''; axis:str='x'[x|y|top|right]; labels:list[str]*; layer:int=null; rotation:int=null",
      "g.set_category_labels(['SUS304', 'DP980', 'Ti-6Al-4V'], axis='x')" },
    { "graph.sync_axis_color", "graph", "GraphProxy.sync_axis_color(axis='right', *, curve=None, reset=False, layer=None)",
      "Colorize an axis backbone, ticks, numbers, and title to match a curve (typical for double-Y plots).",
      "graph:str=''; axis:str='right'[x|y|top|right]; curve:int|str=null; reset:bool=false; layer:int=null",
      "g.sync_axis_color('right', curve=1)" },
    { "graph.set_axis_break", "graph",
      "GraphProxy.set_axis_break(axis='x', *, enabled=True, start=None, end=None, position_pct=0.5, log_before=None, log_after=None, layer=None)",
      "Enable or disable a discontinuous scale break on an axis.",
      "graph:str=''; axis:str='x'[x|y|top|right]; enabled:bool=true; start:float=null; end:float=null; position_pct:float=0.5; log_before:bool=null; log_after:bool=null; layer:int=null; step_before:float=null; step_after:float=null",
      "g.set_axis_break('x', start=5.0, end=45.0)" },
    { "graph.step_zoom_history", "graph", "GraphProxy.step_zoom_history(direction='back', *, layer=None)",
      "Step backward or forward through interactive/RPC axis zoom history.",
      "graph:str=''; direction:str='back'[back|forward]; layer:int=null",
      "g.step_zoom_history('back')" },
    { "graph.add_reference_line", "graph",
      "GraphProxy.add_reference_line(*, orientation='horizontal', value=0.0, label='', color='#1E66B8', style='dash', width=1.5, layer=None)",
      "Add a horizontal or vertical constant/statistical reference line. With a stat_mode other than constant the line follows the first visible curve and value is not used.",
      "graph:str=''; orientation:str='horizontal'[horizontal|vertical]; value:float=0.0; stat_mode:str=''[constant|mean|median|mean+sd|mean-sd|sd|min|max]; label:str=''; color:str='#1E66B8'; style:str='dash'[solid|dash|dot|dashdot]; width:float=1.5; layer:int=null; fill_to_axis:bool=false; fill_color:str=''",
      "g.add_reference_line(orientation='horizontal', value=410.0, label='0.2% Proof Stress')" },
    { "graph.remove_reference_line", "graph", "GraphProxy.remove_reference_line(index, *, layer=None)",
      "Remove a single reference line by 0-based index from a layer.",
      "graph:str=''; index:int*; layer:int=null", "g.remove_reference_line(0)" },
    { "graph.clear_reference_lines", "graph", "GraphProxy.clear_reference_lines(*, layer=None)",
      "Clear all reference lines on a graph layer.",
      "graph:str=''; layer:int=null; include_bands:bool=false",
      "g.clear_reference_lines()" },
    { "graph.add_shaded_band", "graph",
      "GraphProxy.add_shaded_band(x, y_low, y_high, *, color='#1E66B8', alpha=55, label='', layer=None)",
      "Add a translucent shaded confidence/tolerance band polygon.",
      "graph:str=''; x:list[float]*; y_low:list[float]*; y_high:list[float]*; color:str='#1E66B8'; alpha:float=55; label:str=''; layer:int=null; x_min:float=null; x_max:float=null; y_min:float=null; y_max:float=null",
      "g.add_shaded_band([0, 10], [95, 95], [105, 105], label='95% CI')" },
    { "graph.set_grid", "graph", "GraphProxy.set_grid(*, x_major=False, y_major=False, x_minor=False, y_minor=False, layer=None)",
      "Configure major and minor X/Y grid lines.",
      "graph:str=''; x_major:bool=false; y_major:bool=false; x_minor:bool=false; y_minor:bool=false; color:str=''; layer:int=null; enabled:bool=null; style:str|int=null; width:float=null; minor_color:str=null; minor_style:str|int=null; minor_width:float=null; zero_x:bool=null; zero_y:bool=null",
      "g.set_grid(x_major=True, y_major=True)" },
    { "graph.set_curve_style", "graph",
      "GraphProxy.set_curve_style(curve=0, *, color=None, line_width=None, lw=None, line_style=None, ls=None, symbol_style=None, marker=None, symbol_size=None, ms=None, symbol_hollow=None, symbol_skip=None, alpha=None, layer=None)",
      "Set curve color, line width/style ('-','--',':','-.'), marker shape ('o','s','^','v','D','x','+','none'), size, hollow fill, and N-th symbol decimation (symbol_skip). fill_area / fill_color fill the area under a curve or its bars.",
      "graph:str=''; curve:int|str=0; color:str=''; line_width:float=null; lw:float=null; line_style:str|int=null[-|--|:|-.|solid|dash|dot|dashdot|none]; ls:str|int=null; symbol_style:str|int=null[o|s|^|v|<|>|D|x|+|*|h|none]; marker:str|int=null; symbol_size:float=null; ms:float=null; symbol_hollow:bool=null; symbol_skip:int=null; alpha:float=null; layer:int=null; label:str=null; visible:bool=null; y_axis:str=null; fill_area:bool=null; fill_color:str=null; bar_gap:int=null; bar_offset:int=null; head_length:int=null; head_angle:int=null",
      "g.set_curve_style(0, color='#0072B2', lw=2.0, ls='-', marker='o', ms=6, symbol_skip=10)" },
    { "graph.set_curve_visible", "graph", "GraphProxy.set_curve_visible(curve, visible=True, *, layer=None)",
      "Show or hide a curve without deleting it.",
      "graph:str=''; curve:int|str*; visible:bool=true; layer:int=null",
      "g.set_curve_visible(0, False)" },
    { "graph.move_curve", "graph", "GraphProxy.move_curve(curve, direction='up', *, layer=None)",
      "Reorder curve Z-order (index 0 is drawn first, at the bottom). A curve moves together with its error bars: 'up' / 'down' swap it with the neighbouring curve, 'top' / 'bottom' put it above / below all curves; other curves keep their order. The result's to_index is the index the curve has afterwards and moved tells whether the order changed (ok true, moved false: nowhere to move, e.g. 'up' on the top curve); curve numbers are the indices graph.get_info lists.",
      "graph:str=''; curve:int|str*; direction:str='up'[up|down|top|bottom]; layer:int=null; to_index:int=null",
      "g.move_curve(1, 'top')" },
    { "graph.set_stack_offsets", "graph", "GraphProxy.set_stack_offsets(mode=None, y_offset_pct=15.0, x_offset_pct=0.0, normalize=False, layer=None, *, y_offset=None, x_offset=None, auto_waterfall=None, reset=False)",
      "Offset the curves of a layer from each other (XRD / spectroscopy stack). The offsets are percentages, not data units. "
      "Waterfall is the default (mode 1, also when auto_waterfall is left out): each curve sits above the previous one with a gap of y_offset % of the mean y span of the curves. "
      "auto_waterfall=false or mode=0 / 'uniform' moves curve k up by k x (1 + y_offset/100) x that span; an explicit mode wins over auto_waterfall. "
      "x_offset moves curve k right by k x x_offset % of the widest x span. normalize scales each curve to 0..1 first; reset=true (or mode 'none') removes the offsets.",
      "graph:str=''; mode:int|str=1; y_offset:float=15.0; x_offset:float=0.0; auto_waterfall:bool=true; normalize:bool=false; reset:bool=false; layer:int=null",
      "g.set_stack_offsets(y_offset_pct=10)" },
    { "graph.apply_series_scheme", "graph", "GraphProxy.apply_series_scheme(scheme='bw_hollow_filled', layer=None, *, group_size=None)",
      "Apply multi-curve publication styling scheme ('okabe_ito', 'bw_hollow_filled', 'blue_red_hollow', 'muted_categorical', 'cool_to_warm', 'viridis', 'origin_classic').",
      "graph:str=''; scheme:str='bw_hollow_filled'[okabe_ito|bw_hollow_filled|blue_red_hollow|muted_categorical|cool_to_warm|viridis|origin_classic]; group_size:int=null; layer:int=null; lw:float=null; ls:str|int=null; marker:str|int=null; ms:float=null; symbol_skip:int=null; symbol_hollow:bool=null; alpha:float=null",
      "g.apply_series_scheme('okabe_ito')" },
    { "graph.apply_palette", "graph",
      "GraphProxy.apply_palette(palette='okabe_ito', *, sequential=False, apply_to_symbols=True, layer=None)",
      "Apply a named colorblind-safe or journal color palette across curves.",
      "graph:str=''; palette:str='okabe_ito'[okabe_ito|Okabe-Ito|Paul Tol Bright|Paul Tol Muted|ISIJ Monochrome|Nature NPG|Science AAAS|Viridis|Plasma|Inferno|Cividis|CoolWarm]; sequential:bool=false; apply_to_symbols:bool=true; layer:int=null; colors:list=null",
      "g.apply_palette('okabe_ito')" },
    { "graph.set_colorbar", "graph",
      "GraphProxy.set_colorbar(*, palette='viridis', reverse=None, z_min=None, z_max=None, title=None, levels=None, show_contour_lines=None, use_colormap_pen=None, log=None, cell_blocks=None, layer=None)",
      "Configure spectrogram colormap, log color scale, discrete cell blocks, Z range, contour levels, colormap contour pen, and colorbar title.",
      "graph:str=''; palette:str='viridis'[viridis|plasma|inferno|magma|cividis|jet|coolwarm|bwr|grayscale]; reverse:bool=null; z_min:float=null; z_max:float=null; title:str=null; levels:int=null; show_contour_lines:bool=null; use_colormap_pen:bool=null; log:bool=null; cell_blocks:bool=null; layer:int=null; visible:bool=null",
      "g.set_colorbar(palette='viridis', title='Intensity (a.u.)')" },
    { "graph.set_legend", "graph",
      "GraphProxy.set_legend(*, visible=None, position=None, columns=None, font_size=None, frame=None, framed=None, text=None, layer=None)",
      "Configure legend visibility, anchor ('auto', 'top_right', 'top_left', 'bottom_right', 'bottom_left', 'outside_right'), columns, font size, and frame. On a narrow page 'outside_right' widens the page of a single graph instead of squeezing the plot.",
      "graph:str=''; visible:bool=null; position:str=null[auto|avoid_data|top_right|top_left|bottom_right|bottom_left|top_center|bottom_center|outside_right]; columns:int=null; font_size:float=null; frame:bool|int=null; framed:bool|int=null; x:float=null; y:float=null; text:str=null; layer:int=null; font_family:str=null; background_color:str=null; background_alpha:float=null; margin_px:int=12; reconstruct:bool=false",
      "g.set_legend(position='auto', frame=False)" },
    { "graph.auto_place_legend", "graph", "GraphProxy.auto_place_legend(layer=None)",
      "Automatically place the legend at the lowest-density anchor avoiding plotted curves.",
      "graph:str=''; layer:int=null; position:str=null; margin_px:int=12", "g.auto_place_legend()" },
    { "graph.set_panel_labels", "graph",
      "GraphProxy.set_panel_labels(enabled=True, *, placement='outside_top_left', pattern='(%a)', font_pt=0)",
      "Enable or configure automatic multi-panel labels (a), (b), (c)...",
      "graph:str=''; enabled:bool=true; placement:str='outside_top_left'[outside_top_left|inside_top_left]; pattern:str='(%a)'; font_pt:int=0",
      "g.set_panel_labels(True, pattern='(%a)')" },
    { "graph.apply_square_frame", "graph", "GraphProxy.apply_square_frame()",
      "Normalize primary plot canvases to the clean 70% square journal frame.",
      "graph:str=''; layer:int=null",
      "g.apply_square_frame()" },
    { "graph.drop_columns", "graph", "Session.drop_columns(graph, table, cols, *, layer=None)",
      "Plot worksheet columns onto an existing graph layer (equivalent to Explorer drag-and-drop).",
      "graph:str=''; table:str=''; cols:list*; layer:int=null; x_col:int|str=null; right_y:bool=false; replace:bool=false",
      "app.drop_columns(g, tbl, ['Stress_2'])" },
    { "graph.add_text", "graph",
      "GraphProxy.add_text(text, x, y, *, font_size=11, color='#000000', frame=0, angle=0, layer=None)",
      "Add an Arial text callout/annotation at data coordinates (x, y) returning marker id. "
      "'angle' turns the text counterclockwise, in degrees; (x, y) is the top left corner of the box around the turned text.",
      "graph:str=''; text:str*; x:float=0.0; y:float=0.0; font_size:float=11; color:str='#000000'; frame:bool|int=0; angle:float=0; layer:int=null; font_family:str='Arial'; bold:bool=false; background_color:str=''",
      "m = g.add_text('Yield Point', x=0.22, y=415.0)" },
    { "graph.add_arrow", "graph",
      "GraphProxy.add_arrow(x1, y1, x2, y2, *, color='#000000', width=1.0, end_arrow=True, start_arrow=False, head_length=9, head_angle=28, layer=None)",
      "Add a line/arrow marker between data coordinates (x1, y1) and (x2, y2) returning marker id.",
      "graph:str=''; x1:float*; y1:float*; x2:float*; y2:float*; color:str='#000000'; width:float=1.0; style:str='solid'; end_arrow:bool=true; start_arrow:bool=false; head_length:int=9; head_angle:int=28; layer:int=null; filled:bool=true",
      "a = g.add_arrow(0.5, 450, 0.22, 412)" },
    { "graph.remove_marker", "graph",
      "GraphProxy.remove_marker(marker_id=None, *, kind=None, index=None, clear_all=False, layer=None)",
      "Remove a text or arrow marker by marker_id, 0-based index (+ kind='text'|'arrow'|'line'|'all'), or clear_all=True.",
      "graph:str=''; marker_id:int=null; kind:str=null[text|arrow|line|all]; index:int=null; all:bool=false; layer:int=null",
      "g.remove_marker(m['id'])" },
    { "graph.mask_region", "graph",
      "GraphProxy.mask_region(x_min, x_max, *, y_min=None, y_max=None, curve=None, unmask=False, layer=None)",
      "Mask (or unmask) data points falling inside a rectangular data ROI (optional y_min/y_max default to full Y span).",
      "graph:str=''; x_min:float*; x_max:float*; y_min:float=null; y_max:float=null; curve:int|str=null; unmask:bool=false; layer:int=null",
      "g.mask_region(4.8, 5.2)" },
    { "graph.clear_masks", "graph", "GraphProxy.clear_masks(curve=None, *, layer=None)",
      "Clear all masked points on one curve or all curves on a layer.",
      "graph:str=''; curve:int|str=null; layer:int=null", "g.clear_masks()" },
    { "graph.export", "graph", "GraphProxy.export(path, dpi=None, transparent=False, *, format=None, quality=None)",
      "Export 2D or 3D graph to PDF, SVG, EMF, PNG, TIFF, JPEG or BMP. The format follows the extension of path unless format is given; dpi is the page dpi of the graph when left out (3D graphs: 72 to 600 dpi, at most 3200 pixels on the longer side, with a warning when that is not dpi). EPS / PS cannot be written: such a request gives a PDF at path + '.pdf' and a warning.",
      "graph:str=''; path:str*; dpi:int=null; transparent:bool=false; format:str=''[pdf|svg|emf|png|tif|tiff|jpg|jpeg|bmp]; quality:int=100",
      "g.export('figure1.pdf', dpi=600)" },
    { "graph.copy_image", "graph", "GraphProxy.copy_image(dpi=300)",
      "Copy rendered graph raster image to the system clipboard.", "graph:str=''; dpi:int=300",
      "g.copy_image(dpi=300)" },
    { "graph.copy_ole", "graph", "GraphProxy.copy_ole(*, preset=None, active_layer_only=False)",
      "Place editable ToriGraph OLE object + vector EMF on Windows clipboard for Word/PowerPoint.",
      "graph:str=''; preset:str=''; active_layer_only:bool=false", "g.copy_ole()" },
    { "graph.export_ole", "graph",
      "GraphProxy.export_ole(*, emf_path=None, ole_path=None, dpi=300, preset=None, active_layer_only=False, include_base64=True, skip_project_stream=False, embed_scope='graph')",
      "Export editable ToriGraph OLE Compound Document (.bin), crisp vector EMF preview, .sciprj XML, and physical dimensions (mm/hm) for zero-COM PowerPoint (.pptx) embedding.",
      "graph:str=''; emf_path:str=''; ole_path:str=''; dpi:int=300; preset:str=''; active_layer_only:bool=false; include_base64:bool=true; skip_project_stream:bool=false; embed_scope:str='graph'[graph|project]",
      "pkg = g.export_ole(dpi=300)" },
    { "graph.auto_layout", "graph",
      "GraphProxy.auto_layout(*, pad_fraction=0.05, allow_page_resize=True, allow_tick_rotation=True, allow_outside_legend=True, max_passes=3, dry_run=False)",
      "Deterministic 5-stage self-healing layout solver fixing disabled axes, clipped curves, multi-panel canvas mismatch, tick collisions, and legend/callout overlaps. An axis range set by the user is kept as long as it shows a part of the data; no room for the legend or a callout is added to it.",
      "graph:str=''; pad_fraction:float=0.05; allow_page_resize:bool=true; allow_tick_rotation:bool=true; allow_outside_legend:bool=true; max_passes:int=3; dry_run:bool=false",
      "res = g.auto_layout()" },
    { "graph.fix_layout", "graph",
      "GraphProxy.auto_layout(*, pad_fraction=0.05, allow_page_resize=True, allow_tick_rotation=True, allow_outside_legend=True, max_passes=3, dry_run=False)",
      "Alias of graph.auto_layout.",
      "graph:str=''; pad_fraction:float=0.05; allow_page_resize:bool=true; allow_tick_rotation:bool=true; allow_outside_legend:bool=true; max_passes:int=3; dry_run:bool=false",
      "res = g.auto_layout()" },
    { "graph.to_python", "graph",
      "GraphProxy.to_python_script(path=None, *, embed_data='inline', standalone=True)",
      "Generate a clean, runnable 'import torigraph as tg' Python script reproducing the target graph's data, styles, axes, layers, insets, reference lines, and annotations.",
      "graph:str=''; embed_data:str='inline'[inline|csv|reference]; standalone:bool=true; path:str=''",
      "code = g.to_python_script(embed_data='inline', standalone=True)" },
    { "graph.set_3d_options", "graph",
      "GraphProxy.set_3d_options(*, title=None, x_rotation=None, y_rotation=None, z_rotation=None, zoom=None, orthogonal=None)",
      "Configure 3D Graph camera angles, zoom, projection, resolution, and axes labels. "
      "x_range, y_range and z_range: [min, max] stays when the data change, 'auto' follows them (and has 0 for bars, which start there).",
      "graph:str=''; title:str=null; x_rotation:float=null; y_rotation:float=null; z_rotation:float=null; zoom:float=null; orthogonal:bool=null; resolution:int=null; title_color:str=null; title_font_size:int=null; style:str=null; coord_style:str=null; axes_labels:list=null; colormap:str=''; reverse_colormap:bool=null; from_color:str=null; to_color:str=null; scale:list=null; x_scale:float=null; y_scale:float=null; z_scale:float=null; x_range:list|str=null; y_range:list|str=null; z_range:list|str=null; legend:bool=null; transparency:float=null; mesh_line_width:int=null; smooth_mesh:bool=null",
      "g3.set_3d_options(x_rotation=30, z_rotation=45)" },

    // 6. Curve Fitting & Peak Analysis (analysis.*)
    { "analysis.list_fit_models", "analysis", "Session.list_fit_models(category=None)",
      "List built-in Origin-class nonlinear fit models, formulas, and parameter names.",
      "category:str=''", "app.list_fit_models()" },
    { "analysis.fit_linear", "analysis",
      "Session.fit_linear(*, graph=None, curve=None, table=None, x_col=None, y_col=None, x_min=None, x_max=None, plot_curve=True, fit_label=None, weighting=None, scale_errors=None, apparent=None, weight_col=None)",
      "Perform weighted/unweighted linear regression returning slope, intercept, errors, R2, Pearson r, and ANOVA p-value. Without 'weighting', a curve with Y error bars is fitted with instrumental 1/sigma^2 weights and unscaled errors (scale_errors=false), otherwise unweighted; 'weighting' and 'errors_scaled' in the result tell which. weight_col needs 'weighting'; conf_level is between 0 and 1. Text columns of a 'table': the numbers written in them are used, other cells are left out and named in 'warnings'.",
      "graph:str=''; curve:int|str=null; table:str=''; x_col:int|str=null; y_col:int|str=null; x_min:float=null; x_max:float=null; plot_curve:bool=true; fit_label:str=''; weighting:str=null[none|instrumental|direct|statistical|proportional|variance|dataset]; weight_col:int|str=null; scale_errors:bool=null; apparent:bool=false; conf_band:bool=false; pred_band:bool=false; conf_level:float=0.95; layer:int=null; new_graph:bool=false",
      "res = app.fit_linear(graph=g, x_min=0.0, x_max=0.2)" },
    { "analysis.fit_york", "analysis",
      "Session.fit_york(table=None, x_col=None, y_col=None, x_err_col=None, y_err_col=None)",
      "Perform York bivariate errors-in-variables linear regression.",
      "graph:str=''; curve:int|str=null; table:str=''; x_col:int|str=null; y_col:int|str=null; x_err_col:int|str=''; y_err_col:int|str=''; plot_curve:bool=true; fit_label:str=''; layer:int=null; new_graph:bool=false",
      "app.fit_york(tbl, 'X', 'Y', 'sX', 'sY')" },
    { "analysis.fit_polynomial", "analysis",
      "Session.fit_polynomial(order=2, *, weighting=None, weight_col=None, scale_errors=None, graph=None, curve=None, table=None, x_col=None, y_col=None, plot_curve=True, show_legend=False, fit_label=None)",
      "Fit an N-th order polynomial returning coefficients, errors, R2, and optional fit curve. show_legend=True also puts a text box with the fitted equation on the graph. Weighting defaults as in analysis.fit_linear; 'weighting' and 'errors_scaled' in the result tell which was used.",
      "order:int=2; graph:str=''; curve:int|str=null; table:str=''; x_col:int|str=null; y_col:int|str=null; plot_curve:bool=true; show_legend:bool=false; fit_label:str=''; weighting:str=null[none|instrumental|direct|statistical|proportional|variance|dataset]; weight_col:int|str=null; scale_errors:bool=null; conf_band:bool=false; pred_band:bool=false; conf_level:float=0.95; layer:int=null; new_graph:bool=false",
      "res = app.fit_polynomial(graph=g, order=3)" },
    { "analysis.fit_nonlinear", "analysis",
      "Session.fit_nonlinear(*, model=None, formula=None, graph=None, curve=None, init_params=None, bounds=None, fixed=None, max_iter=1000, plot_curve=True, fit_label=None)",
      "Fit a built-in nonlinear model ('Gauss'/'Gaussian', 'GaussAmp', 'Lorentz'/'Lorentzian', 'PseudoVoigt1', 'Boltzmann', 'Arrhenius', 'Hollomon', 'Voce') or custom muParser formula. Weighting defaults as in analysis.fit_linear; 'weighting' and 'errors_scaled' in the result tell which was used. The curve is drawn with 'points' points, or more where a narrow peak needs them.",
      "model:str=''; formula:str=''; param_names:list=null; graph:str=''; curve:int|str=null; table:str=''; x_col:int|str=null; y_col:int|str=null; init_params:dict=null; bounds:dict=null; fixed:list|dict=null; constraints:str=''; x_min:float=null; x_max:float=null; max_iter:int=1000; tolerance:float=1e-7; points:int=100; plot_curve:bool=true; fit_label:str=''; weighting:str=null[none|instrumental|direct|statistical|proportional|variance|dataset]; weight_col:int|str=null; scale_errors:bool=null; algorithm:str=''[lm|lm_unscaled|simplex]; conf_band:bool=false; pred_band:bool=false; conf_level:float=0.95; bootstrap:int=0; layer:int=null; new_graph:bool=false",
      "res = app.fit_nonlinear(graph=g, model='Gaussian')" },
    { "analysis.fit_global", "analysis",
      "Session.fit_global(*, graph=None, curves=None, model=None, formula=None, shared_params=None, max_iter=200)",
      "Simultaneously fit multiple curves sharing global physical parameters.",
      "graph:str=''; curves:list=null; model:str=''; formula:str=''; param_names:list=null; shared_params:list=null; max_iter:int=200; tolerance:float=0.0001; layer:int=null",
      "app.fit_global(graph=g, model='Arrhenius', shared_params=['Ea'])" },
    { "analysis.fit_piecewise", "analysis", "Session.fit_piecewise(*, segments=2, graph=None, curve=None)",
      "Fit continuous piecewise-linear segments with automatic breakpoint optimization.",
      "segments:int=2; graph:str=''; curve:int|str=null; table:str=''; x_col:int|str=null; y_col:int|str=null; annotate:bool=true; layer:int=null; new_graph:bool=false",
      "app.fit_piecewise(graph=g, segments=2)" },
    { "analysis.fit_robust", "analysis", "Session.fit_robust(*, method='bisquare', graph=None, curve=None)",
      "Perform outlier-resistant linear regression ('huber', 'bisquare', 'theil_sen', 'siegel').",
      "method:str='bisquare'[huber|bisquare|theil_sen|siegel]; graph:str=''; curve:int|str=null; table:str=''; x_col:int|str=null; y_col:int|str=null; plot_curve:bool=true; annotate:bool=true; layer:int=null; new_graph:bool=false",
      "app.fit_robust(graph=g, method='theil_sen')" },
    { "analysis.fit_quantile", "analysis", "Session.fit_quantile(*, tau=0.5, graph=None, curve=None)",
      "Perform quantile regression for conditional quantile tau in (0, 1).",
      "tau:float=0.5; graph:str=''; curve:int|str=null; table:str=''; x_col:int|str=null; y_col:int|str=null; plot_curve:bool=true; annotate:bool=null; layer:int=null; new_graph:bool=false",
      "app.fit_quantile(graph=g, tau=0.5)" },
    { "analysis.fit_logistic", "analysis", "Session.fit_logistic(table=None, x_col=None, y_col=None)",
      "Fit binary logistic regression P(Y=1|X) returning odds ratio, AUC, and p-values.",
      "table:str=''; x_col:int|str=null; x_cols:list=null; y_col:int|str*; plot:bool=true", "app.fit_logistic(tbl, 'Dose', 'Response')" },
    { "analysis.fit_mlr", "analysis", "Session.fit_mlr(table=None, x_cols=None, y_col=None)",
      "Fit multiple linear regression across multiple predictor columns with VIF diagnostics.",
      "table:str=''; x_cols:list=null; y_col:int|str*; plot_diagnostics:bool=false", "app.fit_mlr(tbl, ['C_pct', 'Mn_pct'], 'UTS')" },
    { "analysis.fit_implicit_odr", "analysis",
      "Session.fit_implicit_odr(table=None, x_col=None, y_col=None, *, model='circle')",
      "Fit implicit geometric orthogonal distance regression ('circle', 'ellipse', or custom F(x,y)=0).",
      "graph:str=''; curve:int|str=null; table:str=''; x_col:int|str=null; y_col:int|str=null; model:str='circle'[circle|ellipse|superellipse|custom]; formula:str=''; param_names:list=null; initial_values:list|dict=null; max_iter:int=150; tolerance:float=1e-6; plot_curve:bool=true; layer:int=null; new_graph:bool=false",
      "app.fit_implicit_odr(tbl, 'X', 'Y', model='circle')" },
    { "analysis.fit_surface_3d", "analysis", "Session.fit_surface_3d(*, matrix=None, model='gaussian2d')",
      "Fit a 3D surface z = f(x, y) ('plane', 'paraboloid', 'gaussian2d', 'lorentzian2d', or custom).",
      "matrix:str=''; table:str=''; x_col:int|str=null; y_col:int|str=null; z_col:int|str=null; model:str='gaussian2d'[plane|paraboloid|gaussian2d|lorentzian2d|custom]; formula:str=''; grid_side:int=40",
      "app.fit_surface_3d(matrix=m, model='gaussian2d')" },
    { "analysis.compare_models", "analysis",
      "Session.compare_models(*, models=None, graph=None, curve=None)",
      "Rank candidate nonlinear models by AICc, BIC, and F-test.",
      "models:list=null; graph:str=''; curve:int|str=null; table:str=''; x_col:int|str=null; y_col:int|str=null; layer:int=null; new_graph:bool=false",
      "app.compare_models(graph=g, models=['Gauss', 'Lorentz', 'PseudoVoigt1'])" },
    { "analysis.compare_datasets", "analysis", "Session.compare_datasets(*, graph=None, model='ExpDec1')",
      "Test parameter invariance across multiple curves using nested global F-test.",
      "graph:str=''; model:str='ExpDec1'; curves:list=null; layer:int=null",
      "app.compare_datasets(graph=g, model='Gauss')" },
    { "analysis.analyze_peaks", "analysis",
      "Session.analyze_peaks(*, graph=None, curve=None, profile='Gauss', peak_count=None, baseline='linear', voigt_mu=None, pearson_m=None, tail_tau=None, plot_components=True)",
      "Baseline-subtract and deconvolve multi-peak spectra (XRD, XPS, Raman, TDS) with baseline-aware component & envelope curves. "
      "voigt_mu (Lorentz fraction of PseudoVoigt / Voigt, 0..1) and pearson_m (exponent of PearsonVII) fix the peak shape; "
      "the shape, one for all peaks, is fitted when they are not given. The result has shape_param and shape_fixed. "
      "The curves are drawn with 'points' points, or more where a narrow peak needs them.",
      "graph:str=''; curve:int|str=null; table:str=''; x_col:int|str=null; y_col:int|str=null; profile:str='Gauss'[Gauss|GaussAmp|Lorentz|PseudoVoigt|Voigt|PearsonVII|BiGaussian|EMG|LogNormal|DoniachSunjic]; peak_count:int=null; baseline:str='linear'[none|constant|linear|als|anchors]; voigt_mu:float=null; pearson_m:float=null; tail_tau:float=null; asymmetry:float=null; centers:list=null; doublets:list=null; max_peaks:int=10; prominence:float=0.08; use_second_derivative:bool=false; sg_window:int=9; allow_negative:bool=false; baseline_anchors:list=null; anchor_spline:bool=true; subtract_baseline:bool=null; integrate:bool=false; points:int=300; plot_components:bool=true; plot_curve:bool=true; plot_baseline:bool=false; create_summary:bool=false; create_residuals:bool=false; fit_label:str=''; layer:int=null; new_graph:bool=false",
      "res = app.analyze_peaks(graph=g, profile='PseudoVoigt', baseline='als')" },
    { "analysis.batch_peaks", "analysis",
      "Session.batch_peaks(table=None, x_col=None, y_cols=None, *, profile='Gauss', baseline='linear')",
      "Run automated peak deconvolution across a batch of Y columns. A column without a peak has one row with empty values.",
      "graph:str=''; table:str=''; x_col:int|str=null; y_cols:list=null; profile:str='Gauss'; baseline:str='linear'; allow_negative:bool=false; layer:int=null",
      "app.batch_peaks(tbl, 'TwoTheta', ['S1', 'S2', 'S3'])" },

    // 7. Interactive Gadgets (gadget.*)
    { "gadget.attach", "gadget", "Session.attach_gadget(graph=None, gadget_type='roi_stats', *, x_min=None, x_max=None)",
      "Attach a live ROI/cursor gadget ('roi_stats', 'quick_fit', 'quick_peaks', 'integrate', 'delta_cursor', 'vertical_cursor', 'image_profile'). "
      "One X limit alone reaches to the end of the data; without y_min / y_max every point in the X range counts.",
      "graph:str=''; type:str='roi_stats'; curve:int|str=null; x_min:float=null; x_max:float=null; y_min:float=null; y_max:float=null; x1:float=null; x2:float=null; x:float=null; y:float=null; sync_layers:bool=true; layer:int=null",
      "app.attach_gadget(g, 'roi_stats', x_min=1.0, x_max=5.0)" },
    { "gadget.set_roi", "gadget", "Session.set_gadget_roi(graph=None, *, x_min=None, x_max=None)",
      "Move an active gadget's ROI or cursor coordinates and recalculate. What is not given stays where it is.",
      "graph:str=''; x_min:float=null; x_max:float=null; x1:float=null; x2:float=null; y_min:float=null; y_max:float=null; x:float=null; y:float=null; layer:int=null",
      "app.set_gadget_roi(g, x_min=2.0, x_max=6.0)" },
    { "gadget.query", "gadget", "Session.query_gadget(graph=None, *, create_table=False)",
      "Read live metrics from the active gadget on a graph.",
      "graph:str=''; create_table:bool=false; plot:bool=false; layer:int=null",
      "app.query_gadget(g)" },
    { "gadget.clear", "gadget", "Session.clear_gadgets(graph=None)",
      "Detach and remove the active gadget from a graph.",
      "graph:str=''; type:str=''; layer:int=null", "app.clear_gadgets(g)" },

    // 8. Signal Processing (signal.*)
    { "signal.smooth", "signal", "Session.smooth(*, method='savgol', window=7, poly_order=2, graph=None, curve=None)",
      "Smooth noisy curve data ('savgol', 'fft', 'average', 'median', 'lowess', 'whittaker', 'gaussian'). "
      "'gaussian': sigma in points; without window the kernel reaches 4 sigma to each side.",
      "method:str='savgol'[savgol|fft|average|median|lowess|whittaker|gaussian]; window:int=7; poly_order:int=2; span:float=0.2; lambda:float=100.0; sigma:float=null; graph:str=''; curve:int|str=null; left_points:int=null; right_points:int=null; table:str=''; x_col:int|str=null; y_col:int|str=null; layer:int=null; new_graph:bool=false",
      "app.smooth(graph=g, method='savgol', window=9, poly_order=3)" },
    { "signal.savgol_derivative", "signal", "Session.savgol_derivative(*, order=1, window=9, poly_order=3, graph=None)",
      "Compute regularized Savitzky-Golay 1st/2nd/3rd derivative curve.",
      "order:int=1; window:int=9; poly_order:int=3; graph:str=''; curve:int|str=null; table:str=''; x_col:int|str=null; y_col:int|str=null; layer:int=null; new_graph:bool=false",
      "app.savgol_derivative(graph=g, order=1, window=11)" },
    { "signal.fft", "signal", "Session.fft(*, graph=None, table=None, sampling=None, inverse=False)",
      "Compute 1D forward or inverse Fast Fourier Transform. With 'table', real_col (or curve, a Y column) is transformed; x_col gives the sampling interval, otherwise the X column of real_col does.",
      "graph:str=''; curve:int|str=null; table:str=''; real_col:int|str=null; imag_col:int|str=null; sampling:float=null; inverse:bool=false; normalize:bool=true; shift:bool=false; x_col:int|str=null; layer:int=null; new_graph:bool=false",
      "app.fft(graph=g)" },
    { "signal.fft_filter", "signal", "Session.fft_filter(*, filter_type='lowpass', cutoff=1.0, graph=None)",
      "Apply FFT frequency-domain filter ('lowpass', 'highpass', 'bandpass', 'bandblock'). Cutoffs in 1/(X unit): Hz for X in s, kHz for ms, 1/d for dates.",
      "filter_type:str='lowpass'[lowpass|highpass|bandpass|bandblock]; cutoff:float=1.0; high_cutoff:float=null; graph:str=''; keep_dc:bool=true; curve:int|str=null; table:str=''; x_col:int|str=null; y_col:int|str=null; layer:int=null; new_graph:bool=false",
      "app.fft_filter(graph=g, filter_type='lowpass', cutoff=50.0)" },
    { "signal.iir_filter", "signal", "Session.iir_filter(*, design='butterworth', mode='lowpass', cutoff=10.0, cutoff_high=None, order=4, graph=None)",
      "Apply zero-phase forward-backward IIR digital filter (Butterworth/Bessel/Chebyshev). Cutoffs in 1/(X unit) (Hz for X in s, kHz for ms, 1/d for dates), from 1e-6 of the sampling rate up to just below the Nyquist frequency; others are refused.",
      "design:str='butterworth'[butterworth|chebyshev1|bessel]; mode:str='lowpass'[lowpass|highpass|bandpass|bandstop]; order:int=4; cutoff:float=10.0; cutoff_high:float=null; high_cutoff:float=null; zero_phase:bool=true; ripple_db:float=1.0; graph:str=''; curve:int|str=null; table:str=''; x_col:int|str=null; y_col:int|str=null; layer:int=null; new_graph:bool=false",
      "app.iir_filter(graph=g, cutoff=25.0, order=4)" },
    { "signal.stft", "signal", "Session.stft(*, window_size=64, overlap=None, hop_size=None, graph=None)",
      "Compute Short-Time Fourier Transform spectrogram matrix. Without overlap and hop_size the hop is window_size / 4 (75% overlap).",
      "window_size:int=64; overlap:int=null; hop_size:int=null; graph:str=''; plot:bool=true; curve:int|str=null; table:str=''; x_col:int|str=null; y_col:int|str=null; layer:int=null; new_graph:bool=false",
      "app.stft(graph=g, window_size=128)" },
    { "signal.envelope", "signal", "Session.envelope(*, graph=None, curve=None)",
      "Compute upper/lower Hilbert analytic signal envelope.",
      "graph:str=''; curve:int|str=null; method:str='hilbert'[hilbert|peak]; min_dist:int=3; plot_lower:bool=false; table:str=''; x_col:int|str=null; y_col:int|str=null; layer:int=null; new_graph:bool=false",
      "app.envelope(graph=g)" },
    { "signal.wavelet_cwt", "signal", "Session.wavelet_cwt(*, scales=32, graph=None)",
      "Compute Morlet Continuous Wavelet Transform scalogram.",
      "scales:int=32; wavelet:str='morlet'[morlet|ricker]; graph:str=''; plot:bool=true; curve:int|str=null; table:str=''; x_col:int|str=null; y_col:int|str=null; layer:int=null; new_graph:bool=false",
      "app.wavelet_cwt(graph=g, scales=32)" },
    { "signal.wavelet_denoise", "signal", "Session.wavelet_denoise(*, levels=4, graph=None)",
      "Perform Haar/Daubechies wavelet soft-threshold denoising.",
      "levels:int=4; graph:str=''; wavelet:str='db4'[db4|haar]; soft:bool=true; threshold_scale:float=1; curve:int|str=null; table:str=''; x_col:int|str=null; y_col:int|str=null; layer:int=null; new_graph:bool=false",
      "app.wavelet_denoise(graph=g, levels=4)" },
    { "signal.welch_psd", "signal", "Session.welch_psd(*, segment_len=128, graph=None)",
      "Estimate power spectral density via Welch overlapped periodograms.",
      "segment_len:int=128; graph:str=''; plot:bool=true; curve:int|str=null; table:str=''; x_col:int|str=null; y_col:int|str=null; layer:int=null; new_graph:bool=false",
      "app.welch_psd(graph=g)" },
    { "signal.coherence", "signal",
      "Session.coherence(table=None, x_col=None, y1_col=None, y2_col=None, *, graph=None, curve_a=None, curve_b=None, segment_len=128)",
      "Compute cross-correlation and magnitude-squared coherence between two signals (from table columns or graph curves).",
      "table:str=''; x_col:int|str=null; y1_col:int|str=null; y2_col:int|str=null; graph:str=''; curve_a:int|str=null; curve_b:int|str=null; segment_len:int=128; plot:bool=true; layer:int=null",
      "app.coherence(tbl, 'Time', 'Sig1', 'Sig2')" },
    { "signal.decimate", "signal", "Session.decimate(*, factor=4, graph=None)",
      "Anti-aliased signal downsampling/decimation by an integer factor.",
      "factor:int=4; graph:str=''; anti_alias:bool=true; curve:int|str=null; table:str=''; x_col:int|str=null; y_col:int|str=null; layer:int=null; new_graph:bool=false",
      "app.decimate(graph=g, factor=5)" },
    { "signal.fsd", "signal", "Session.fsd(*, gamma=5.0, k=1.8, smoothing=None, graph=None)",
      "Resolution-enhancing Fourier Self-Deconvolution for overlapping IR/Raman bands. gamma is the Lorentzian FWHM to remove, > 0, in units of X; k is the narrowing factor, 1 to 4; smoothing (0 to 1) sets it as k = 1 / smoothing (at most 4) instead. The result returns the gamma and k that were used.",
      "gamma:float=5.0; k:float=1.8; smoothing:float=null; graph:str=''; apodization:str='bessel'[bessel|gaussian]; curve:int|str=null; table:str=''; x_col:int|str=null; y_col:int|str=null; layer:int=null; new_graph:bool=false",
      "app.fsd(graph=g, gamma=2.5)" },

    // 9. Curve Math & Materials Science (curvemath.*)
    { "curvemath.eval", "curvemath", "Session.curve_eval(graph=None, curve_a=0, curve_b=1, *, op='sub')",
      "Binary math (+, -, *, /) between two curves interpolated onto a common X grid.",
      "graph:str=''; curve_a:int|str=0; curve_b:int|str=1; op:str='sub'[add|sub|mul|div]; union_grid:bool=false; layer:int=null",
      "app.curve_eval(g, 'Sample', 'Blank', op='sub')" },
    { "curvemath.average_curves", "curvemath", "Session.average_curves(graph=None, *, curves=None, points=200)",
      "Compute mean curve and +/- SD shaded band across replicate curves.",
      "graph:str=''; curves:list=null; points:int=200; sd_band:bool=true; layer:int=null",
      "app.average_curves(g)" },
    { "curvemath.normalize", "curvemath", "Session.normalize_curve(*, mode='minmax', graph=None, curve=None)",
      "Normalize curve intensities ('max', 'minmax', 'area', 'zscore', 'ref_x').",
      "mode:str='minmax'[max|minmax|area|zscore|ref_x]; ref_x:float=0.0; graph:str=''; curve:int|str=null; table:str=''; x_col:int|str=null; y_col:int|str=null; layer:int=null; new_graph:bool=false",
      "app.normalize_curve(graph=g, mode='max')" },
    { "curvemath.integrate", "curvemath",
      "Session.integrate_curve(*, graph=None, curve=None, x_min=None, x_max=None, method='linear', plot_curve=False)",
      "Numerically integrate curve area over [x_min, x_max] (strictly distinct X; optional cumulative integral curve when plot_curve=True).",
      "graph:str=''; curve:int|str=null; x_min:float=null; x_max:float=null; method:str='linear'[linear|cubic|akima]; plot_curve:bool=false; table:str=''; x_col:int|str=null; y_col:int|str=null; layer:int=null; new_graph:bool=false",
      "res = app.integrate_curve(graph=g, x_min=0.0, x_max=10.0)" },
    { "curvemath.differentiate", "curvemath", "Session.differentiate_curve(*, graph=None, curve=None, x_min=None, x_max=None)",
      "Compute central-difference derivative dY/dX (>= 4 valid points) returning new graph, table, and output_curve.",
      "graph:str=''; curve:int|str=null; x_min:float=null; x_max:float=null; table:str=''; x_col:int|str=null; y_col:int|str=null; layer:int=null; new_graph:bool=false",
      "res = app.differentiate_curve(graph=g)" },
    { "curvemath.interpolate", "curvemath",
      "Session.interpolate_curve(*, method='linear', points=200, x_min=None, x_max=None, graph=None, curve=None)",
      "Interpolate curve onto a uniform grid ('linear' >=2 pts, 'spline'/'cubic' >=4 pts, 'akima' >=5 pts).",
      "method:str='linear'[linear|cubic|spline|akima]; points:int=200; x_min:float=null; x_max:float=null; graph:str=''; curve:int|str=null; table:str=''; x_col:int|str=null; y_col:int|str=null; layer:int=null; new_graph:bool=false",
      "app.interpolate_curve(graph=g, method='akima', points=300)" },
    { "curvemath.subtract_line", "curvemath",
      "Session.subtract_line(*, x1=0.0, y1=0.0, x2=1.0, y2=0.0, graph=None)",
      "Subtract a two-point linear baseline from a curve.",
      "x1:float*; y1:float*; x2:float*; y2:float*; graph:str=''; curve:int|str=null; in_place:bool=false; table:str=''; x_col:int|str=null; y_col:int|str=null; layer:int=null; new_graph:bool=false",
      "app.subtract_line(graph=g, x1=0, y1=10, x2=100, y2=15)" },
    { "curvemath.intersections", "curvemath", "Session.intersections(graph=None, curve_a=0, curve_b=1)",
      "Find all (x, y) intersection points between two curves.",
      "graph:str=''; curve_a:int|str=0; curve_b:int|str=1; mark:bool=true; layer:int=null",
      "pts = app.intersections(g, 0, 1)" },
    { "curvemath.lookup_xy", "curvemath", "Session.lookup_xy(*, x=None, y=None, graph=None, curve=None)",
      "Interpolate Y at given X (or solve all X roots where curve crosses Y).",
      "x:float=null; y:float=null; graph:str=''; curve:int|str=null; table:str=''; x_col:int|str=null; y_col:int|str=null; layer:int=null; new_graph:bool=false",
      "app.lookup_xy(graph=g, x=0.2)" },
    { "curvemath.polygon_area", "curvemath", "Session.polygon_area(*, graph=None, curve=None)",
      "Compute enclosed hysteresis/cyclic loop polygon area via Shoelace theorem.",
      "graph:str=''; curve:int|str=null; signed:bool=false; table:str=''; x_col:int|str=null; y_col:int|str=null; layer:int=null; new_graph:bool=false",
      "app.polygon_area(graph=g)" },
    { "curvemath.fill_between", "curvemath",
      "Session.fill_between(graph=None, curve_a=0, curve_b=1, *, color='#1E66B8', alpha=55)",
      "Shade the region between two curves on a graph layer.",
      "graph:str=''; curve_a:int|str=0; curve_b:int|str=1; color:str='#1E66B8'; alpha:float=55; layer:int=null",
      "app.fill_between(g, 0, 1)" },
    { "curvemath.offset_yield", "curvemath",
      "Session.analyze_tensile(graph=None, curve=None, *, offset=0.002, strain_in_percent=None, elastic_min=None, elastic_max=None, plot_construction=True, add_callout=True, create_true_stress_table=False)",
      "Materials science tensile test analyzer: Young's modulus E, elastic R2, 0.2% offset proof stress (sigma_0.2), UTS, fracture point, dashed offset construction line, and optional true stress-strain table. offset is a strain fraction (0.002 = 0.2 %) also for strain in %; elastic_min and elastic_max are in the units of the X column.",
      "graph:str=''; curve:int|str=null; table:str=''; x_col:int|str=null; y_col:int|str=null; offset:float=0.002; strain_in_percent:bool|null=null; elastic_min:float=null; elastic_max:float=null; plot_construction:bool=true; add_callout:bool=true; create_true_stress_table:bool=false; layer:int=null; new_graph:bool=false",
      "res = g.analyze_tensile(offset=0.002, plot_construction=True)" },
    { "curvemath.arrhenius", "curvemath",
      "Session.arrhenius(table=None, temp_col=0, rate_col=1, *, temp_in_celsius=None)",
      "Build an Arrhenius plot (ln k vs 1000/T with linked top-T axis) and extract activation energy Ea. temp_in_celsius=null takes the unit of the temperature column (kelvin if it has none, with a warning); the result says which was used.",
      "table:str=''; temp_col:int|str=0; rate_col:int|str=1; temp_in_celsius:bool|null=null; use_1000_over_t:bool=true; sigma_times_t:bool=false",
      "res = app.arrhenius(tbl, 'Temp_K', 'Rate_k')" },
    { "curvemath.tauc", "curvemath",
      "Session.tauc(table=None, x_col=0, y_col=1, *, direct=True, x_is_wavelength_nm=True)",
      "Construct a Tauc optical bandgap plot and extrapolate Eg in eV.",
      "table:str=''; x_col:int|str=0; y_col:int|str=1; direct:bool=true; x_is_wavelength_nm:bool=true",
      "res = app.tauc(tbl, 'Energy_eV', 'Alpha', direct=True, x_is_wavelength_nm=False)" },
    { "curvemath.eis_fit", "curvemath",
      "Session.eis_fit(table=None, freq_col=0, z_re_col=1, z_im_col=2, *, model='Randles_CPE', z_imag_negated=False)",
      "Fit electrochemical impedance Nyquist & Bode data to Randles or Randles-CPE equivalent circuits (set z_imag_negated=True if z_im_col holds -Im(Z)).",
      "table:str=''; freq_col:int|str=0; z_re_col:int|str=1; z_im_col:int|str=2; model:str='Randles_CPE'[Randles|Randles_CPE]; z_imag_negated:bool=false",
      "res = app.eis_fit(tbl, 'Freq', 'Z_re', 'Z_im')" },
    { "curvemath.kissinger", "curvemath",
      "Session.analyze_kissinger(table=None, rate_col=None, temp_col=None, *, heating_rates=None, peak_temps=None, rate_in_k_per_hour=False, temp_in_celsius=None, top_axis_in_celsius=True, temp_min=None, temp_max=None)",
      "Kissinger DSC/TDS thermal activation analysis (ln(beta/Tp^2) vs 1000/Tp with linked top Celsius axis and optional [temp_min, temp_max] peak window) returning Ea in kJ/mol and eV. temp_in_celsius=null takes the unit of the temperature column (degrees Celsius if it has none, with a warning, and for peak_temps).",
      "heating_rates:list[float]=null; peak_temps:list[float]=null; y_cols:list=null; table:str=''; rate_col:int|str=0; temp_col:int|str|list=1; rate_in_k_per_hour:bool=false; temp_in_celsius:bool|null=null; top_axis_in_celsius:bool=true; top_axis_celsius:bool=true; temp_min:float=null; temp_max:float=null; plot:bool=true",
      "res = app.analyze_kissinger(heating_rates=[5, 10, 20, 40], peak_temps=[285, 298, 312, 327])" },
    { "curvemath.kocks_mecking", "curvemath",
      "Session.analyze_work_hardening(*, graph=None, curve=None, table=None, smooth_window=11, create_plot=True, plot_mode='considere')",
      "Kocks-Mecking work-hardening rate (theta = d_sigma_t / d_epsilon_t vs true strain or Stage-III true stress), Considere necking instability, Hollomon (K, n), and Voce saturation stress.",
      "graph:str=''; curve:int|str=null; table:str=''; x_col:int|str=null; y_col:int|str=null; smooth_window:int=11; create_plot:bool=true; plot_mode:str='considere'[considere|kocks_mecking]; offset:float=0.002; strain_in_percent:bool|null=null; elastic_min:float=null; elastic_max:float=null; layer:int=null; new_graph:bool=false",
      "res = app.analyze_work_hardening(graph=g, smooth_window=11)" },
    { "curvemath.xrd_analyze", "curvemath",
      "Session.analyze_xrd(*, graph=None, curve=None, wavelength=1.540598, crystal_system='fcc', c_over_a=1.633, strip_kalpha2=False)",
      "Automated powder XRD analyzer: Rachinger K-alpha2 stripping, Scherrer crystallite size, Williamson-Hall microstrain, FCC/BCC/SC/HCP (hkl) indexing, lattice parameter a (and c), and linked top d-spacing axis.",
      "graph:str=''; curve:int|str=null; table:str=''; x_col:int|str=null; y_col:int|str=null; wavelength:float=1.540598; xray_energy_kev:float=null; radiation:str=''; instr_fwhm:float=0.05; scherrer_k:float=0.90; crystal_system:str='fcc'[fcc|bcc|sc|hcp|none]; c_over_a:float=1.633; strip_kalpha2:bool=false; add_top_d_axis:bool=true; create_wh_plot:bool=true; layer:int=null; new_graph:bool=false",
      "res = app.analyze_xrd(graph=g, crystal_system='fcc')" },
    { "curvemath.bragg_convert", "curvemath",
      "Session.bragg_convert(*, mode='d_spacing', wavelength=1.540598, values=None, table=None, col=0, graph=None)",
      "Convert diffraction coordinates between 2theta (deg), d-spacing (Angstrom), and scattering vector q (Angstrom^-1) on arrays, worksheet columns, or linked top axes.",
      "mode:str='2theta_to_d'[2theta_to_d|d_to_2theta|2theta_to_q|q_to_2theta|d_to_q|q_to_d]; wavelength:float=1.540598; xray_energy_kev:float=null; radiation:str=''; values:list[float]=null; table:str=''; col:int|str=0; out_col:str=''; graph:str=''; add_top_axis:bool=false; layer:int=null",
      "res = app.bragg_convert(mode='2theta_to_d', values=[43.32, 50.45, 74.13])" },
    { "curvemath.vasp_dos", "curvemath",
      "Session.plot_vasp_dos(table=None, energy_col=0, dos_cols=None, *, doscar_path=None, down_dos_cols=None, fermi_energy=0.0, vertical_energy=False)",
      "Plot spin-resolved or total VASP electronic Density of States (E - E_F, Fermi reference line, bandgap & d-band center).",
      "table:str=''; doscar_path:str=''; energy_col:int|str=0; dos_cols:list=null; down_dos_cols:list=null; fermi_energy:float=0.0; vertical_energy:bool=false",
      "res = app.plot_vasp_dos(tbl, 'Energy', ['TDOS'], fermi_energy=5.42)" },
    { "curvemath.vasp_bands", "curvemath",
      "Session.plot_vasp_bands(table=None, k_col=0, band_cols=None, *, eigenval_path=None, k_ticks=None, k_labels=None, fermi_energy=0.0, e_min=-6.0, e_max=6.0)",
      "Plot VASP electronic band structure with high-symmetry k-point dividers, Gamma symbol formatting, Fermi level, and bandgap extraction.",
      "table:str=''; eigenval_path:str=''; k_col:int|str=0; band_cols:list=null; k_ticks:list[float]=null; k_labels:list[str]=null; fermi_energy:float=0.0; e_min:float=-6.0; e_max:float=6.0",
      "res = app.plot_vasp_bands(tbl, 'k_dist', k_ticks=[0.0, 1.0, 1.8], k_labels=['L', 'G', 'X'])" },
    { "curvemath.vasp_band_dos", "curvemath",
      "Session.plot_vasp_band_dos(band_table=None, dos_table=None, *, eigenval_path=None, doscar_path=None, k_col=0, band_cols=None, energy_col=0, dos_cols=None, down_dos_cols=None, k_ticks=None, k_labels=None, fermi_energy=0.0, e_min=-6.0, e_max=6.0)",
      "Plot coupled 2-panel VASP Band Structure (left) + vertical-energy Density of States (right) sharing the E - E_F energy axis.",
      "band_table:str=''; dos_table:str=''; eigenval_path:str=''; doscar_path:str=''; k_col:int|str=0; band_cols:list=null; energy_col:int|str=0; dos_cols:list=null; down_dos_cols:list=null; k_ticks:list[float]=null; k_labels:list[str]=null; fermi_energy:float=0.0; e_min:float=-6.0; e_max:float=6.0",
      "res = app.plot_vasp_band_dos(band_table=t_band, dos_table=t_dos, fermi_energy=5.42)" },

    // 10. Statistical Analysis (stats.*)
    { "stats.normality", "stats", "Session.normality(table=None, col=0)",
      "Run Shapiro-Wilk / Anderson-Darling / Kolmogorov-Smirnov normality tests. Above 5000 values shapiro_wilk_p is approximate and is_normal follows anderson_darling_p ('notice' says so).",
      "table:str=''; col:int|str=0; graph:str=''; layer:int=null", "app.normality(tbl, 'Strength')" },
    { "stats.outlier", "stats",
      "Session.outlier(table=None, col=0, *, method='grubbs', alpha=0.05, mask_outliers=False)",
      "Run Grubbs / GESD / Dixon Q outlier detection with optional automatic row masking.",
      "table:str=''; col:int|str=0; method:str='grubbs'[grubbs|gesd|dixon]; alpha:float=0.05; max_outliers:int=5; mask_outliers:bool=false",
      "app.outlier(tbl, 'Strength', mask_outliers=True)" },
    { "stats.anova_oneway", "stats", "Session.anova_oneway(table=None, cols=None, *, posthoc='holm', graph=None, add_brackets=None)",
      "Run one-way ANOVA with Tukey HSD / Holm / Bonferroni / Games-Howell / Dunnett pairwise comparisons and optional significance brackets. A statistic that is infinite (no variation within the groups) is null, with a 'notice'.",
      "table:str=''; cols:list=null; posthoc:str='holm'[holm|bonferroni|tukey|games_howell|dunnett]; control:int|str=null; graph:str=''; add_brackets:bool=null; layer:int=null",
      "app.anova_oneway(tbl, ['A', 'B', 'C'])" },
    { "stats.anova_twoway", "stats",
      "Session.anova_twoway(table=None, factor_a_col=0, factor_b_col=1, response_col=2, *, plot=True)",
      "Run balanced/unbalanced two-way ANOVA with interaction effect.",
      "table:str=''; factor_a_col:int|str=0; factor_b_col:int|str=1; response_col:int|str=2; plot:bool=true",
      "app.anova_twoway(tbl, 'Alloy', 'Temp', 'Yield')" },
    { "stats.nonparametric", "stats",
      "Session.nonparametric(table=None, cols=None, *, test='auto', graph=None, add_brackets=None)",
      "Run Mann-Whitney U, Wilcoxon signed-rank, Kruskal-Wallis (+ Dunn post-hoc brackets), or Friedman test. test='auto' checks normality first and may run a parametric test (Welch t-test, or ANOVA + Tukey for 3 or more groups); 'test' in the result names the one used.",
      "table:str=''; cols:list=null; test:str='auto'[auto|mann_whitney|wilcoxon|kruskal_wallis|friedman]; graph:str=''; add_brackets:bool=null; layer:int=null",
      "app.nonparametric(tbl, ['Before', 'After'], test='wilcoxon')" },
    { "stats.paired_plot", "stats", "Session.paired_plot(table=None, col_a=0, col_b=1)",
      "Create a before-after plot of paired samples: a line per pair, the means with their standard error and the p value of the paired test on a bracket.",
      "table:str=''; col_a:int|str=0; col_b:int|str=1; wilcoxon:bool=false",
      "app.paired_plot(tbl, 'Pre', 'Post')" },
    { "stats.bland_altman", "stats", "Session.bland_altman(table=None, col_a=0, col_b=1)",
      "Create a Bland-Altman method-agreement plot with bias and +/-1.96 SD limits of agreement.",
      "table:str=''; col_a:int|str=0; col_b:int|str=1", "app.bland_altman(tbl, 'MethodA', 'MethodB')" },
    { "stats.passing_bablok", "stats", "Session.passing_bablok(table=None, x_col=0, y_col=1)",
      "Run Passing-Bablok / Deming method-comparison regression (at most 10000 rows: every pair of points is used). lambda (Deming) is the error variance of x divided by that of y.",
      "table:str=''; x_col:int|str=0; y_col:int|str=1; lambda:float=1.0; plot:bool=true",
      "app.passing_bablok(tbl, 'Ref', 'Test')" },
    { "stats.weibull", "stats", "Session.weibull(table=None, col=0, *, censor_col=None, three_param=False, mle=False, plot=True)",
      "Fit 2-parameter or 3-parameter Weibull modulus/strength distribution via rank regression or right-censored MLE (censor_coding: 0 => 1=event/0=censored, 1 => 0=event/1=censored). beta_se / eta_se of the rank regression are the errors of the regression line only; the sampling error is that of the MLE fit (mle_beta_se).",
      "table:str=''; col:int|str=0; censor_col:int|str=null; censor_coding:int=0[0|1]; three_param:bool=false; mle:bool=false; plot:bool=true",
      "app.weibull(tbl, 'FractureMPa', three_param=True)" },
    { "stats.probability_plot", "stats",
      "Session.probability_plot(table=None, col=0, *, distribution='lognormal', position=None, return_period=0, plot=True)",
      "Lognormal or Gumbel (largest extreme value) probability plot by rank plotting positions with a least-squares line (e.g. CT maximum defect size).",
      "table:str=''; col:int|str=0; distribution:str='lognormal'[lognormal|gumbel]; position:str=''[median|mean|hazen|blom]; return_period:float=0; plot:bool=true",
      "app.probability_plot(tbl, 'sqrt_area_max', distribution='gumbel', return_period=500)" },
    { "plot.color_scatter", "plot",
      "Session.plot_color_scatter(table=None, x=0, y=1, z=2, *, size=None, palette='viridis', reverse=False)",
      "Scatter plot whose symbol colour follows a Z column (optionally size from a 4th column) with a colour bar on the right axis.",
      "table:str=''; x:int|str=0; y:int|str=1; z:int|str=2; size:int|str=null; palette:str='viridis'; reverse:bool=false; z_min:float=null; z_max:float=null; show_colorbar:bool=null; colorbar_title:str=null; graph:str=''; layer:int=null; graph_name:str=''",
      "g = app.plot_color_scatter(tbl, 'x', 'y', 'strain')" },
    { "plot.histogram_cumulative", "plot",
      "Session.plot_histogram_cumulative(table=None, col=0, *, bin_width=0, begin=None)",
      "Frequency histogram with the cumulative percentage (0-100 %) on the right axis.",
      "table:str=''; col:int|str=0; bin_width:float=0; begin:float=null; graph_name:str=''",
      "app.plot_histogram_cumulative(tbl, 'DefectSize', bin_width=5)" },
    { "graph.add_error_band", "graph",
      "GraphProxy.add_error_band(curve, err, *, err_minus=None, table=None, alpha=64, layer=None)",
      "Shade Y - error ... Y + error of a data curve from error column(s) (asymmetric with err_minus); saved with the project.",
      "graph:str=''; curve:int|str*; err:int|str*; err_minus:int|str=null; table:str=''; alpha:float=64; layer:int=null",
      "g.add_error_band('Mean', 'SD')" },
    { "plot.density2d", "plot",
      "Session.plot_density2d(table=None, x=0, y=1, *, bins_x=0, bins_y=0, width_x=0, width_y=0, log=False, palette='viridis', plot=True)",
      "2D density (2D histogram): count X-Y points on a grid, keep the count matrix and show it as a heat map with a colour bar (fast for 100,000+ points).",
      "table:str=''; x:int|str=0; y:int|str=1; bins_x:int=0; bins_y:int=0; width_x:float=0; width_y:float=0; log:bool=false; palette:str='viridis'; plot:bool=true; graph_name:str=''",
      "app.plot_density2d(tbl, 'x_um', 'y_um', width_x=5, width_y=5, log=True)" },
    { "graph.rebuild_density2d", "graph",
      "GraphProxy.rebuild_density2d()",
      "Re-count a 2D density graph from its recorded source columns and bin settings.",
      "graph:str=''; layer:int=null",
      "g.rebuild_density2d()" },
    { "plot.pole_figure", "plot",
      "Session.plot_pole_figure(table=None, alpha=0, beta=1, intensity=2, *, matrix=None, projection='schmidt', mrd=True, alpha_from_rim=False, beta_zero_top=False, clockwise=False, rd='top', grid=201, levels=8, palette='viridis', label='', plot=True)",
      "XRD pole figure from alpha (tilt), beta (rotation), intensity columns or an alpha x beta matrix: equal-area (Schmidt) or equal-angle (Wulff) projection, contours, colour bar and MRD normalisation.",
      "table:str=''; alpha:int|str=0; beta:int|str=1; intensity:int|str=2; matrix:str=''; projection:str='schmidt'[schmidt|wulff|equal-area|equal-angle]; mrd:bool=true; alpha_from_rim:bool=false; beta_zero_top:bool=false; clockwise:bool=false; rd:str='top'[top|right]; grid:int=201; levels:int=8; palette:str='viridis'; label:str=''; plot:bool=true; axis1_label:str=''; axis2_label:str=''; tilt_circles:bool=false; graph:str=''; layer:int=null; graph_name:str=''",
      "app.plot_pole_figure(tbl, 'alpha', 'beta', 'I', projection='schmidt', label='(111)')" },
    { "stats.kaplan_meier", "stats",
      "Session.kaplan_meier(table=None, time_col=0, event_col=1, *, group_col=None)",
      "Compute Kaplan-Meier survival curves and log-rank test (log_rank_p is null with a single group).",
      "table:str=''; time_col:int|str=0; event_col:int|str=1; group_col:int|str=null",
      "app.kaplan_meier(tbl, 'Cycles', 'Failed')" },
    { "stats.roc", "stats",
      "Session.roc(table=None, state_col=0, score_cols=None, *, plot=True)",
      "Compute ROC curve, AUC, Hanley-McNeil SE, and Youden optimal threshold.",
      "table:str=''; state_col:int|str=0; score_cols:list=null; score_col:int|str=null; plot:bool=true",
      "app.roc(tbl, 'Class', ['Score'])" },
    { "stats.pca", "stats", "Session.pca(table=None, cols=None, *, standardize=True, biplot=True)",
      "Run Principal Component Analysis returning eigenvalues, explained variance, loadings, and scores.",
      "table:str=''; cols:list=null; standardize:bool=true; biplot:bool=true",
      "app.pca(tbl, ['F1', 'F2', 'F3', 'F4'])" },
    { "stats.correlation", "stats",
      "Session.correlation(table=None, cols=None, *, method='pearson', plot_heatmap=True)",
      "Compute Pearson or Spearman correlation & p-value matrix.",
      "table:str=''; cols:list=null; method:str='pearson'[pearson|spearman]; plot_heatmap:bool=true",
      "app.correlation(tbl, method='pearson')" },
    { "stats.clustering", "stats",
      "Session.clustering(table=None, cols=None, *, k=3, method='kmeans', linkage='ward')",
      "Perform K-Means or hierarchical clustering across numeric columns.",
      "table:str=''; cols:list=null; k:int=3; method:str='kmeans'[kmeans|hierarchical]; linkage:str='ward'[ward|complete|average]; plot:bool=true",
      "app.clustering(tbl, ['X', 'Y'], k=3)" },
    { "stats.confidence_ellipse", "stats",
      "Session.confidence_ellipse(graph=None, *, curve=None, level=0.95, prediction=False)",
      "Add a bivariate covariance confidence/prediction ellipse onto a 2D scatter plot.",
      "graph:str=''; curve:int|str=null; level:float=0.95; prediction:bool=false; layer:int=null",
      "app.confidence_ellipse(g, level=0.95)" },

    // 11. Plot Digitizer (digitizer.*)
    { "digitizer.extract", "digitizer",
      "Session.digitize(image_path, *, cal_points=None, color='#DC1E1E', tolerance=50, mode='auto_curve')",
      "Calibrate axes on a bitmap figure image (4 axis points, 3 L-axis points [Origin, X2, Y2], or 2 corners) and extract calibrated (X, Y) curve data.",
      "image_path:str*; cal_points:list=null; color:str='#DC1E1E'; tolerance:int=50; samples:int=100; mode:str='auto_curve'; plot:bool=false; table_name:str=''; roi:list=null; px_x1:float=null; py_x1:float=null; val_x1:float=0; px_x2:float=null; py_x2:float=null; val_x2:float=1; px_y1:float=null; py_y1:float=null; val_y1:float=0; px_y2:float=null; py_y2:float=null; val_y2:float=1; log_x:bool=false; log_y:bool=false",
      "app.digitize('paper_fig.png', cal_points=[[50, 350, 0.0], [450, 350, 10.0], [50, 350, 0.0], [50, 50, 100.0]])" }
};

extern const int kApiCatalogCount =
        static_cast<int>(sizeof(kApiCatalogSpecs) / sizeof(kApiCatalogSpecs[0]));

// Other names that the handlers accept for documented parameters. Three hold for every method
// ("!name" = not here): 'window' for 'graph', 'table' and 'matrix', 'graph_name' for 'graph' and
// 'curve_index' for 'curve'.
static const struct
{
    const char *method;
    const char *names;
} kParamAliases[] = {
    { "analysis.analyze_peaks", "baseline_mode label num_peaks peaks plot_peaks" },
    { "analysis.batch_peaks", "baseline_mode" },
    { "analysis.fit_global", "shared" },
    { "analysis.fit_implicit_odr", "shape" },
    { "analysis.fit_linear", "label" },
    { "analysis.fit_nonlinear", "bootstrap_samples initial_values label" },
    { "analysis.fit_polynomial", "label" },
    { "analysis.fit_york", "label" },
    { "app.activate_window", "window" },
    { "app.batch", "steps" },
    { "app.check_updates", "url" },
    { "app.clone_window", "graph_name window" },
    { "app.close_window", "window" },
    { "app.import_csv", "comments" },
    { "app.load_sample_dataset", "dataset name plot" },
    { "app.rename_window", "window" },
    { "app.window_info", "window" },
    { "curvemath.arrhenius", "celsius" },
    { "curvemath.average_curves", "add_sd_band" },
    { "curvemath.eis_fit", "circuit fit_cpe z_imag_col z_real_col" },
    { "curvemath.interpolate", "kind" },
    { "curvemath.kissinger", "celsius k_per_hour rates spectrum_cols temps x_col" },
    { "curvemath.kocks_mecking", "kocks_mecking_plot offset_percent plot" },
    { "curvemath.offset_yield", "elastic_x_max elastic_x_min offset_percent" },
    { "curvemath.tauc", "alpha_col energy_ev wavelength_nm" },
    { "curvemath.vasp_band_dos",
      "band_path bands_table dos_path down_cols e_fermi table up_cols window y_cols" },
    { "curvemath.vasp_bands", "e_fermi path x_col y_cols" },
    { "curvemath.vasp_dos", "down_cols e_fermi path up_cols" },
    { "curvemath.xrd_analyze", "wh_plot" },
    { "digitizer.extract", "color_tol n_points path points target_color" },
    { "graph.add_arrow", "fill_head line_style line_width" },
    { "graph.add_inset", "norm_rect zoom_rect" },
    { "graph.add_inset_layer", "norm_rect zoom_rect" },
    { "graph.add_linked_layer", "right_y x_expr y_expr" },
    { "graph.add_reference_line", "axis line_style line_width" },
    { "graph.add_shaded_band", "title" },
    { "graph.add_text", "bg_color rotation" },
    { "graph.apply_palette", "gradient name" },
    { "graph.apply_series_scheme",
      "line_style line_width linestyle linewidth markersize symbol_fill symbol_size "
      "symbol_style symbol_type" },
    { "graph.arrange_layers", "col_gap hide_inner_axes row_gap" },
    { "graph.batch_clone", "table" },
    { "graph.drop_columns", "columns x_column" },
    { "graph.export_ole", "path" },
    { "graph.mask_region", "mask" },
    { "graph.merge_graphs", "graph_name" },
    { "graph.move_curve", "delta from_index" },
    { "graph.remove_marker", "clear_all id" },
    { "graph.set_3d_options", "alpha colorbar palette !graph_name" },
    { "graph.set_aspect_ratio", "enabled" },
    { "graph.set_axis", "frame_line_width" },
    { "graph.set_axis_break", "from to" },
    { "graph.set_category_labels", "categories label_rotation" },
    { "graph.set_colorbar", "cmap colormap log_scale" },
    { "graph.set_curve_style", "linestyle linewidth markersize symbol_fill symbol_type" },
    { "graph.set_grid", "line_style line_width major_x major_y minor_x minor_y" },
    { "graph.set_legend", "bg_alpha bg_color" },
    { "graph.set_page_size", "bg_color" },
    { "graph.set_panel_labels", "position" },
    { "graph.set_stack_offsets", "x_gap_pct x_offset_pct y_gap_pct y_offset_pct" },
    { "graph.set_title", "text" },
    { "graph.step_zoom_history", "delta" },
    { "graph.to_python", "output_path !graph_name" },
    { "matrix.analyze_2d_peaks", "min_prominence" },
    { "matrix.fft2d", "shift" },
    { "matrix.filter2d", "param" },
    { "matrix.flip", "direction" },
    { "plot.3d_function", "name" },
    { "plot.3d_matrix", "name" },
    { "plot.3d_xyz", "name" },
    { "plot.add_curve",
      "line_style line_width linestyle linewidth markersize symbol_fill symbol_size "
      "symbol_style symbol_type" },
    { "plot.box", "col name x_title y_cols y_title" },
    { "plot.color_scatter", "name" },
    { "plot.density2d", "name" },
    { "plot.double_y", "name x x_title y1_col y2_col y_left y_right y_title" },
    { "plot.function",
      "formulas from line_style line_width linestyle linewidth markersize name symbol_fill "
      "symbol_size symbol_style symbol_type to x_title y_formula y_title" },
    { "plot.histogram", "max min name x_title y_cols y_title" },
    { "plot.histogram_cumulative", "name" },
    { "plot.matrix", "cmap name x_title y_title" },
    { "plot.pareto", "col label_col name x_col x_title y_title" },
    { "plot.pie", "category_col name value_col x_title y_title" },
    { "plot.polar",
      "degrees line_style line_width linestyle linewidth markersize name symbol_fill "
      "symbol_size symbol_style symbol_type units x_col x_title y_col y_cols y_title" },
    { "plot.pole_figure", "name" },
    { "plot.qq", "name x_title y_title" },
    { "plot.stacked_bars", "name normalize_100 percent x_title y_col y_title" },
    { "plot.ternary", "cols name" },
    { "plot.vectors", "cols dx_col dy_col line_width name width x_title y_title" },
    { "plot.violin", "col name x_title y_cols y_title" },
    { "plot.waterfall", "name x_title y_title" },
    { "plot.xy",
      "line_style line_width linestyle linewidth markersize name normalize_100 percent "
      "symbol_fill symbol_size symbol_style symbol_type x_title y_col y_title" },
    { "signal.coherence", "col_a col_b nperseg" },
    { "signal.fft", "dt y_col" },
    { "signal.fft_filter", "cutoff_high cutoff_low high_freq low_freq pass_type type" },
    { "signal.fsd", "fwhm" },
    { "signal.iir_filter", "filter_type pass_type type" },
    { "signal.savgol_derivative", "deriv_order" },
    { "signal.smooth", "lambda_val order points" },
    { "signal.welch_psd", "nperseg" },
    { "stats.anova_oneway", "control_col control_group method post_hoc" },
    { "stats.anova_twoway", "factor_a factor_b response" },
    { "stats.confidence_ellipse", "conf_level" },
    { "stats.correlation", "spearman" },
    { "stats.nonparametric", "method" },
    { "stats.paired_plot", "after_col before_col" },
    { "stats.passing_bablok", "col_a col_b" },
    { "stats.weibull", "use_mle" },
    { "table.add_column", "values" },
    { "table.create", "col_names" },
    { "table.export_csv", "with_labels" },
    { "table.set_column_data", "values" },
    { "table.sort", "by_col col separately" },
};

static QStringList documentedParams(const QString &method)
{
    static const QHash<QString, QStringList> s_params = []() {
        QHash<QString, QStringList> out;
        for (int i = 0; i < kApiCatalogCount; ++i) {
            QStringList names;
            for (const QJsonValue &v : parseCompactParamsSignature(kApiCatalogSpecs[i].paramsSig))
                names << v.toObject().value(QStringLiteral("name")).toString();
            out.insert(QString::fromUtf8(kApiCatalogSpecs[i].method), names);
        }
        return out;
    }();
    return s_params.value(method);
}

static QStringList paramAliases(const QString &method)
{
    static const QHash<QString, QStringList> s_aliases = []() {
        QHash<QString, QStringList> out;
        for (const auto &row : kParamAliases)
            out.insert(QString::fromUtf8(row.method),
                       QString::fromUtf8(row.names).split(QLatin1Char(' ')));
        return out;
    }();
    const QStringList known = documentedParams(method);
    QStringList out = s_aliases.value(method);
    const auto general = [&](const QString &alias, const QStringList &documented) {
        if (out.removeAll(QLatin1Char('!') + alias) || known.contains(alias) || out.contains(alias))
            return;
        for (const QString &d : documented) {
            if (known.contains(d)) {
                out << alias;
                return;
            }
        }
    };
    general(QStringLiteral("window"), { QStringLiteral("graph"), QStringLiteral("table"),
                                        QStringLiteral("matrix") });
    general(QStringLiteral("graph_name"), { QStringLiteral("graph") });
    general(QStringLiteral("curve_index"), { QStringLiteral("curve"), QStringLiteral("curve_a") });
    out.sort();
    return out;
}

static QStringList s_answer_warnings;

void warnInAnswer(const QString &message)
{
    if (!s_answer_warnings.contains(message))
        s_answer_warnings << message;
}

void requireNumbersInTextColumn(Table *t, int colIdx)
{
    const Column *col = t && colIdx >= 0 ? t->column(colIdx) : nullptr;
    if (!col || col->columnMode() != SciDAVis::ColumnMode::Text)
        return;
    if (countUnmaskedNumbersInTableColumn(t, colIdx) == 0) {
        throwInvalidParams(QStringLiteral("Column '%1' of '%2' is a text column without any number, "
                                          "so it cannot be analysed. For dates call set_meta('%1', "
                                          "mode='datetime') on the table first.")
                                   .arg(t->colLabel(colIdx), t->name()));
    }
    int leftOut = 0;
    QString first;
    for (int r = 0; r < t->numRows(); ++r) {
        const QString text = col->isInvalid(r) || col->isMasked(r) ? QString()
                                                                   : col->textAt(r).trimmed();
        if (text.isEmpty() || std::isfinite(t->exactCellValue(r, colIdx)))
            continue;
        if (++leftOut == 1)
            first = QStringLiteral("'%1' in row %2").arg(text, QString::number(r + 1));
    }
    if (leftOut > 0) {
        warnInAnswer(QStringLiteral("Column '%1' of '%2' is text: %3 cell(s) without a number were "
                                    "left out (first: %4).")
                             .arg(t->colLabel(colIdx), t->name(), QString::number(leftOut), first));
    }
}

void requireNumbersInCurve(Graph *g, const QString &curveTitle)
{
    const int ci = g ? g->curveIndex(curveTitle) : -1;
    const auto *dc = ci >= 0 ? dynamic_cast<const DataCurve *>(g->curve(ci)) : nullptr;
    Table *t = dc ? dc->table() : nullptr;
    const int type = ci >= 0 ? g->curveType(ci) : -1;
    if (!t || type == Graph::ErrorBars || type == Graph::Histogram || type == Graph::Box
        || type == Graph::Pie || type == Graph::VectXYXY || type == Graph::VectXYAM)
        return;
    const int xIdx = t->colIndex(dc->xColumnName()), yIdx = t->colIndex(dc->yColumnName());
    if (dc->numbersInText()) {
        requireNumbersInTextColumn(t, xIdx);
        requireNumbersInTextColumn(t, yIdx);
        return;
    }
    for (int c : { yIdx, xIdx }) {
        const Column *col = c >= 0 ? t->column(c) : nullptr;
        if (!col || col->columnMode() != SciDAVis::ColumnMode::Text)
            continue;
        const int numbers = countUnmaskedNumbersInTableColumn(t, c);
        int texts = 0;
        for (int r = 0; r < t->numRows(); ++r)
            texts += !col->isInvalid(r) && !col->isMasked(r) && !col->textAt(r).trimmed().isEmpty();
        // sample names of which some are numbers ("Control", "10", "20") are categories
        if (c == yIdx || 2 * numbers > texts) {
            throwInvalidParams(QStringLiteral("Curve '%1' draws the text column '%2' at its row "
                                              "numbers 1, 2, 3, ..., not at the numbers written in "
                                              "it. Name the table and its columns (table, x_col, "
                                              "y_col) instead of the graph, or call set_meta('%2', "
                                              "mode='numeric') on the table before plotting.")
                                       .arg(curveTitle, t->colLabel(c)));
        }
        warnInAnswer(QStringLiteral("The X column '%1' of curve '%2' is text: the positions 1, 2, 3, "
                                    "... of its categories were used as X.")
                             .arg(t->colLabel(c), curveTitle));
    }
}

RpcAnswer::RpcAnswer(ApplicationWindow *app, const QString &method, const QJsonObject &params)
    : d_app(app), d_method(method), d_log_length(app ? app->logInfo.size() : 0)
{
    s_answer_warnings.clear(); // of a request that failed
    static const QStringList s_methods = PythonAutomationServer::supportedMethods();
    if (!s_methods.contains(method))
        return;
    const QStringList known = documentedParams(method), aliases = paramAliases(method);
    for (auto it = params.constBegin(); it != params.constEnd(); ++it) {
        if (it.value().isNull() || known.contains(it.key()) || aliases.contains(it.key()))
            continue;
        const QString message = known.isEmpty()
                ? QStringLiteral("'%1' was ignored: %2 has no parameters.").arg(it.key(), method)
                : QStringLiteral("'%1' was ignored: it is not a parameter of %2 (parameters: %3).")
                          .arg(it.key(), method, known.join(QStringLiteral(", ")));
        d_param_warnings.append(message);
        if (torigraphIgnoredParamsForTesting)
            torigraphIgnoredParamsForTesting->append(message);
    }
}

// What a method needs when it gives no result and its handler does not say why
static QString missingResultReason(const QString &method)
{
    static const QHash<QString, QString> s_needs {
        { "analysis.fit_piecewise", "at least 2 valid points with different x per segment" },
        { "analysis.fit_quantile", "a curve with at least 2 valid points with different x" },
        { "analysis.fit_robust", "a curve with at least 2 valid points with different x" },
        { "curvemath.average_curves", "curves with at least 2 valid points with different x" },
        { "curvemath.eis_fit", "at least 4 rows with a positive frequency and an impedance" },
        { "curvemath.lookup_xy", "a value within the range of the curve" },
        { "curvemath.tauc", "at least 4 rows with a positive wavelength or energy and an "
                            "absorption that rises above zero" },
        { "digitizer.extract", "pixels of the given color (within the tolerance) in the image" },
        { "stats.anova_twoway", "at least 2 levels of each factor and more rows than combinations "
                                "of the levels" },
        { "stats.bland_altman", "at least 2 rows with a value in both columns" },
        { "stats.correlation", "at least 2 numeric columns" },
        { "stats.kaplan_meier", "at least 2 rows with a time (0 or more) and a status" },
        { "stats.outlier", "at least 3 valid values that are not all equal" },
        { "stats.paired_plot", "at least 2 rows with a value in both columns" },
        { "stats.passing_bablok", "at least 3 rows with a value in both columns and different x" },
        { "stats.pca", "at least 2 numeric columns and 3 rows without gaps" },
        { "stats.roc", "scores of both positive and negative cases in the state column" },
    };
    const auto it = s_needs.constFind(method);
    if (it != s_needs.constEnd())
        return QStringLiteral("No result: %1 needs %2.").arg(method, it.value());
    if (method == QLatin1String("graph.step_zoom_history"))
        return QStringLiteral("There is no further zoom step in that direction.");
    if (method == QLatin1String("graph.copy_image") || method == QLatin1String("graph.copy_ole"))
        return QStringLiteral("The graph could not be put on the clipboard.");
    if (method.startsWith(QLatin1String("signal.")) || method.startsWith(QLatin1String("curvemath.")))
        return QStringLiteral("No result: %1 needs a curve with enough valid points with different x.")
                .arg(method);
    return QStringLiteral("%1 could not be carried out with these data and settings.").arg(method);
}

void RpcAnswer::complete(QJsonObject &result) const
{
    if (!result.contains(QStringLiteral("ok")))
        result[QStringLiteral("ok")] = true;
    if (!d_param_warnings.isEmpty()) {
        QJsonArray all = d_param_warnings;
        for (const QJsonValue &v : result.value(QStringLiteral("param_warnings")).toArray())
            all.append(v); // of the commands of app.batch
        result[QStringLiteral("param_warnings")] = all;
    }
    if (!s_answer_warnings.isEmpty()) {
        QJsonArray all = result.value(QStringLiteral("warnings")).toArray();
        for (const QString &message : qAsConst(s_answer_warnings))
            all.append(message);
        result[QStringLiteral("warnings")] = all;
        s_answer_warnings.clear();
    }
    if (result.value(QStringLiteral("ok")).toBool(true))
        return;
    for (const char *key : { "error", "message", "reason", "notice", "convergence_message",
                             "formula_error", "formula_errors", "diagnostic_error" }) {
        const QJsonValue v = result.value(QLatin1String(key));
        if (!v.toString().isEmpty() || v.isObject() || !v.toArray().isEmpty())
            return;
    }
    // what the call wrote into the results log, as for the user of the menus
    QString why = d_app ? d_app->logInfo.mid(d_log_length).trimmed() : QString();
    if (why.size() > 400)
        why = why.section(QLatin1Char('\n'), -1);
    result[QStringLiteral("error")] = why.isEmpty() ? missingResultReason(d_method) : why;
}

QJsonObject serializeCatalogRow(const ApiMethodCatalogRow &row)
{
    QJsonObject m;
    m[QStringLiteral("method")] = QString::fromUtf8(row.method);
    m[QStringLiteral("domain")] = QString::fromUtf8(row.domain);
    m[QStringLiteral("sdk_method")] = QString::fromUtf8(row.sdkMethod);
    m[QStringLiteral("summary")] = QString::fromUtf8(row.summary);
    m[QStringLiteral("params")] = parseCompactParamsSignature(row.paramsSig);
    m[QStringLiteral("aliases")] = toJsonArray(paramAliases(QString::fromUtf8(row.method)));
    m[QStringLiteral("example")] = QString::fromUtf8(row.example);
    return m;
}

void validateParamsAgainstCatalogSchema(const QString &method, const QJsonObject &params)
{
    if (params.isEmpty())
        return;

    static const QHash<QString, QHash<QString, QString>> s_schemaMap = []() {
        QHash<QString, QHash<QString, QString>> out;
        out.reserve(kApiCatalogCount);
        for (int i = 0; i < kApiCatalogCount; ++i) {
            const QString mName = QString::fromUtf8(kApiCatalogSpecs[i].method);
            const QJsonArray pArr = parseCompactParamsSignature(kApiCatalogSpecs[i].paramsSig);
            QHash<QString, QString> pMap;
            for (const QJsonValue &pv : pArr) {
                const QJsonObject po = pv.toObject();
                const QString pn = po.value(QStringLiteral("name")).toString();
                const QString pt = po.value(QStringLiteral("type")).toString().trimmed().toLower();
                if (!pn.isEmpty() && !pt.isEmpty())
                    pMap.insert(pn, pt);
            }
            out.insert(mName, pMap);
        }
        return out;
    }();

    const auto mIt = s_schemaMap.constFind(method);
    if (mIt == s_schemaMap.constEnd())
        return;
    const QHash<QString, QString> &methodParams = mIt.value();

    auto isBoolLiteralWord = [](const QString &raw) -> bool {
        const QString s = raw.trimmed().toLower();
        return s == QStringLiteral("true") || s == QStringLiteral("1")
                || s == QStringLiteral("yes") || s == QStringLiteral("on")
                || s == QStringLiteral("false") || s == QStringLiteral("0")
                || s == QStringLiteral("no") || s == QStringLiteral("off");
    };

    auto isColorParamName = [](const QString &pn) -> bool {
        return pn == QStringLiteral("color") || pn.endsWith(QStringLiteral("_color"));
    };

    auto isSingleStringListShorthand = [](const QString &pn) -> bool {
        return pn == QStringLiteral("cols") || pn == QStringLiteral("y_cols")
                || pn == QStringLiteral("x_cols") || pn == QStringLiteral("r_cols")
                || pn == QStringLiteral("dos_cols") || pn == QStringLiteral("down_dos_cols")
                || pn == QStringLiteral("band_cols") || pn == QStringLiteral("score_cols")
                || pn == QStringLiteral("curves") || pn == QStringLiteral("models")
                || pn == QStringLiteral("tables") || pn == QStringLiteral("graphs")
                || pn == QStringLiteral("shared_params");
    };

    auto isSingleIntIndexListShorthand = [](const QString &pn) -> bool {
        return pn == QStringLiteral("cols") || pn == QStringLiteral("y_cols")
                || pn == QStringLiteral("x_cols") || pn == QStringLiteral("r_cols")
                || pn == QStringLiteral("dos_cols") || pn == QStringLiteral("down_dos_cols")
                || pn == QStringLiteral("band_cols") || pn == QStringLiteral("score_cols")
                || pn == QStringLiteral("curves");
    };

    auto isJsonExactInt = [](const QJsonValue &v) -> bool {
        if (!v.isDouble() || v.isBool())
            return false;
        const double d = v.toDouble();
        return std::isfinite(d) && std::floor(d) == d
                && d >= double(std::numeric_limits<int>::min())
                && d <= double(std::numeric_limits<int>::max());
    };

    for (auto it = params.constBegin(); it != params.constEnd(); ++it) {
        const QJsonValue &val = it.value();
        if (val.isNull() || val.isUndefined())
            continue;
        const QString &pName = it.key();
        const auto pIt = methodParams.constFind(pName);
        if (pIt == methodParams.constEnd())
            continue;
        const QString &typeSpec = pIt.value();
        if (typeSpec.isEmpty() || typeSpec.contains(QStringLiteral("any")))
            continue;

        const QStringList tokens = typeSpec.split(QLatin1Char('|'), Qt::SkipEmptyParts);
        const bool unionHasInt = typeSpec.contains(QStringLiteral("int"));
        const bool unionHasStr = typeSpec.contains(QStringLiteral("str"));
        bool matched = false;
        for (const QString &rawTok : tokens) {
            const QString tok = rawTok.trimmed();
            if (tok == QStringLiteral("null")) {
                if (val.isNull()) {
                    matched = true;
                    break;
                }
            } else if (tok == QStringLiteral("str") || tok == QStringLiteral("string")) {
                if (val.isString()) {
                    matched = true;
                    break;
                }
                if (isColorParamName(pName) && val.isArray()) {
                    const QJsonArray ca = val.toArray();
                    if (ca.size() >= 3 && ca.size() <= 4) {
                        matched = true;
                        break;
                    }
                }
            } else if (tok == QStringLiteral("bool") || tok == QStringLiteral("boolean")) {
                if (val.isBool()) {
                    matched = true;
                    break;
                }
                if (!unionHasInt && val.isDouble() && !val.isBool()) {
                    const double d = val.toDouble();
                    if (d == 0.0 || d == 1.0) {
                        matched = true;
                        break;
                    }
                }
                if (!unionHasStr && val.isString() && isBoolLiteralWord(val.toString())) {
                    matched = true;
                    break;
                }
            } else if (tok == QStringLiteral("int") || tok == QStringLiteral("integer")) {
                if (val.isDouble() && !val.isBool()) {
                    const double d = val.toDouble();
                    if (std::isfinite(d) && std::floor(d) == d
                        && d >= double(std::numeric_limits<int>::min())
                        && d <= double(std::numeric_limits<int>::max())) {
                        matched = true;
                        break;
                    }
                }
            } else if (tok == QStringLiteral("float") || tok == QStringLiteral("number")
                       || tok == QStringLiteral("double")) {
                if (val.isDouble() && !val.isBool() && std::isfinite(val.toDouble())) {
                    matched = true;
                    break;
                }
            } else if (tok.startsWith(QStringLiteral("list"))
                       || tok.startsWith(QStringLiteral("array"))) {
                if (val.isArray()
                    || (isSingleStringListShorthand(pName) && val.isString())
                    || (isSingleIntIndexListShorthand(pName) && isJsonExactInt(val))) {
                    matched = true;
                    break;
                }
            } else if (tok.startsWith(QStringLiteral("dict"))
                       || tok.startsWith(QStringLiteral("object"))) {
                if (val.isObject()) {
                    matched = true;
                    break;
                }
            }
        }

        if (!matched) {
            throwInvalidParams(
                    QStringLiteral("Invalid type for parameter '%1' in '%2' (expected %3).")
                            .arg(pName, method, typeSpec));
        }
    }

    // table.get_info(name="Table1"): 'name' is no parameter of it, and without 'table' the call
    // would answer for the active worksheet, which can be another one.
    const QString target = method.section(QLatin1Char('.'), 0, 0);
    if ((target == QLatin1String("table") || target == QLatin1String("matrix")
         || target == QLatin1String("graph"))
        && methodParams.contains(target)
        && params.value(target).toString().trimmed().isEmpty()
        && params.value(QStringLiteral("window")).toString().trimmed().isEmpty()) {
        for (const char *key : { "name", "table", "matrix", "graph" }) {
            const QString wrong = QLatin1String(key);
            if (methodParams.contains(wrong) || params.value(wrong).toString().trimmed().isEmpty())
                continue;
            // (accepted by graph.apply_palette for 'palette')
            if (wrong == QLatin1String("name") && methodParams.contains(QStringLiteral("palette")))
                continue;
            throwInvalidParams(QStringLiteral("'%1' is not a parameter of '%2'; name the window "
                                              "with '%3'.")
                                       .arg(wrong, method, target));
        }
    }
}

QString generatePythonScriptInternal(ApplicationWindow *app, MyWidget *window, bool standalone,
                                     const QString &embedDataRaw, const QString &csvSidecarDir,
                                     QStringList *outTables, QStringList *outMatrices)
{
    if (outTables)
        outTables->clear();
    if (outMatrices)
        outMatrices->clear();
    if (!app || !window)
        return QString();

    QString embedMode = embedDataRaw.trimmed().toLower();
    if (embedMode.isEmpty())
        embedMode = QStringLiteral("inline");

    QVector<Table *> refTables;
    QVector<Matrix *> refMatrices;
    auto addTableRef = [&](Table *t) {
        if (t && !refTables.contains(t)) {
            refTables.append(t);
            if (outTables)
                outTables->append(t->name());
        }
    };
    auto addMatrixRef = [&](Matrix *m) {
        if (m && !refMatrices.contains(m)) {
            refMatrices.append(m);
            if (outMatrices)
                outMatrices->append(m->name());
        }
    };

    auto parseXmlTagAttrs = [](const QString &tag) -> QMap<QString, QString> {
        QMap<QString, QString> out;
        static const QRegularExpression rxAttr(QStringLiteral("([A-Za-z0-9_]+)=\"([^\"]*)\""));
        auto it = rxAttr.globalMatch(tag);
        while (it.hasNext()) {
            const auto m = it.next();
            const QString raw = m.captured(2);
            QString val;
            if (!raw.contains(QLatin1Char('&'))) {
                val = raw;
            } else {
                val.reserve(raw.size());
                for (int i = 0; i < raw.size(); ++i) {
                    if (raw.at(i) == QLatin1Char('&')) {
                        const int semi = raw.indexOf(QLatin1Char(';'), i + 1);
                        if (semi > i + 1 && semi - i <= 12) {
                            const QString ent = raw.mid(i + 1, semi - i - 1);
                            if (ent == QLatin1String("amp")) {
                                val += QLatin1Char('&');
                                i = semi;
                                continue;
                            }
                            if (ent == QLatin1String("quot")) {
                                val += QLatin1Char('"');
                                i = semi;
                                continue;
                            }
                            if (ent == QLatin1String("apos")) {
                                val += QLatin1Char('\'');
                                i = semi;
                                continue;
                            }
                            if (ent == QLatin1String("lt")) {
                                val += QLatin1Char('<');
                                i = semi;
                                continue;
                            }
                            if (ent == QLatin1String("gt")) {
                                val += QLatin1Char('>');
                                i = semi;
                                continue;
                            }
                            if (ent.startsWith(QLatin1Char('#'))) {
                                bool okNum = false;
                                uint code = 0;
                                if (ent.size() > 2
                                    && (ent.at(1) == QLatin1Char('x')
                                        || ent.at(1) == QLatin1Char('X'))) {
                                    code = ent.mid(2).toUInt(&okNum, 16);
                                } else if (ent.size() > 1) {
                                    code = ent.mid(1).toUInt(&okNum, 10);
                                }
                                if (okNum && code > 0 && code <= 0x10FFFFu) {
                                    if (code <= 0xFFFFu) {
                                        val += QChar(static_cast<ushort>(code));
                                    } else {
                                        val += QChar(QChar::highSurrogate(code));
                                        val += QChar(QChar::lowSurrogate(code));
                                    }
                                    i = semi;
                                    continue;
                                }
                            }
                        }
                    }
                    val += raw.at(i);
                }
            }
            out.insert(m.captured(1), val);
        }
        return out;
    };

    if (window->inherits("Table")) {
        addTableRef(static_cast<Table *>(window));
    } else if (window->inherits("Matrix")) {
        addMatrixRef(static_cast<Matrix *>(window));
    } else if (window->inherits("Graph3D")) {
        auto *g3d = static_cast<Graph3D *>(window);
        if (g3d->matrix())
            addMatrixRef(g3d->matrix());
        if (g3d->getTable())
            addTableRef(g3d->getTable());
    } else if (window->inherits("MultiLayer")) {
        auto *ml = static_cast<MultiLayer *>(window);
        for (Graph *lg : ml->layersList()) {
            if (!lg)
                continue;
            bool poleHasSource = false;
            if (lg->isPoleFigurePlot()) {
                const QString pfTag =
                        ExtraPlotTypes::graphTag(lg, QStringLiteral("ToriPoleFigure"));
                if (!pfTag.isEmpty()) {
                    const QMap<QString, QString> pfa = parseXmlTagAttrs(pfTag);
                    if (Table *pt = app->table(pfa.value(QStringLiteral("table")))) {
                        if (pt->colIndex(pfa.value(QStringLiteral("a"))) >= 0
                            && pt->colIndex(pfa.value(QStringLiteral("b"))) >= 0
                            && pt->colIndex(pfa.value(QStringLiteral("i"))) >= 0) {
                            addTableRef(pt);
                            poleHasSource = true;
                        }
                    } else if (Matrix *pm =
                                       app->matrix(pfa.value(QStringLiteral("sourceMatrix")))) {
                        addMatrixRef(pm);
                        poleHasSource = true;
                    }
                }
            }
            for (int ci = 0; ci < lg->curves(); ++ci) {
                if (auto *dc = dynamic_cast<DataCurve *>(lg->curve(ci))) {
                    addTableRef(dc->table());
                    for (DataCurve *eb : dc->errorBarsList()) {
                        if (eb)
                            addTableRef(eb->table());
                    }
                }
            }
            if (!poleHasSource && lg->plotWidget()) {
                for (QwtPlotItem *it : lg->plotWidget()->itemList()) {
                    if (it && it->rtti() == QwtPlotItem::Rtti_PlotSpectrogram) {
                        if (auto *sp = dynamic_cast<Spectrogram *>(it))
                            addMatrixRef(sp->matrix());
                    }
                }
            }
        }
    }

    const bool useJa = app && app->appLanguage.startsWith(QLatin1String("ja"), Qt::CaseInsensitive);
    auto pyTr = [useJa](const char *enText) -> QString {
        if (!useJa)
            return QString::fromUtf8(enText);
        return QObject::tr(enText);
    };

    auto sanitizePyCommentText = [](const QString &raw) -> QString {
        const QString s = sanitizeUtf16Surrogates(raw);
        QString out;
        out.reserve(s.size());
        for (int i = 0; i < s.size(); ++i) {
            const QChar ch = s.at(i);
            const ushort u = ch.unicode();
            if (u == '\r' || u == '\n' || u == '\v' || u == '\f' || u == 0x0085
                || u == 0x2028 || u == 0x2029) {
                if (u == '\n' && i > 0 && s.at(i - 1) == QLatin1Char('\r'))
                    continue;
                out.append(QLatin1Char(' '));
            } else if (u < 0x20 || u == 0x7F || (u >= 0x80 && u <= 0x9F)) {
                if (u == '\t')
                    out.append(QLatin1Char(' '));
            } else {
                out.append(ch);
            }
        }
        return out;
    };

    QStringList lines;
    lines << QStringLiteral("# ") + sanitizePyCommentText(pyTr("Auto-generated reproducible ToriGraph script"));
    lines << QStringLiteral("# ")
                    + sanitizePyCommentText(pyTr("Reproduces the visual appearance (data, curves, axes, annotations). Analysis and fit computations are not re-run."));
    lines << QStringLiteral("import torigraph as tg");
    lines << QString();
    // Elements this generator cannot (yet) rebuild are listed as "# Not reproduced: ..." / "# 未再現: ..." comments
    // right after the import line, so the reader sees them before running the script.
    QStringList unreproduced;
    auto noteUnreproduced = [&unreproduced, &pyTr, &sanitizePyCommentText](const QString &what) {
        const QString body = sanitizePyCommentText(pyTr("Not reproduced: %1").arg(sanitizePyCommentText(what)));
        const QString ln = QStringLiteral("# ") + body;
        if (!unreproduced.contains(ln))
            unreproduced << ln;
    };
    auto finishScript = [&lines, &unreproduced, &pyTr, &sanitizePyCommentText]() -> QString {
        QStringList out = lines;
        if (!unreproduced.isEmpty()) {
            QStringList block;
            block << QStringLiteral("# ")
                            + sanitizePyCommentText(pyTr("Warning: the following elements are not reproduced by this script (adjust their appearance manually)."));
            block << unreproduced;
            block << QString();
            for (int i = 0; i < block.size(); ++i)
                out.insert(4 + i, block.at(i));
        }
        return out.join(QLatin1Char('\n')) + QLatin1Char('\n');
    };
    auto noteFormula = [&](const QString &what) {
        noteUnreproduced(pyTr("formula of %1 (its values are written as numbers)").arg(what));
    };
    if (standalone) {
        lines << QStringLiteral("app = tg.connect_or_launch()");
        lines << QString();
    }

    if (embedMode == QStringLiteral("csv") && !refTables.isEmpty()) {
        lines << QStringLiteral("import os");
        lines << QStringLiteral(
                "_script_dir = os.path.dirname(os.path.abspath(__file__)) if '__file__' in globals() else '.'");
        lines << QString();
    }

    Table::AsciiExportOptions scriptCsv;
    scriptCsv.forImport = true;
    auto plotDesigPyStr = [](Table *t, int c) -> QString {
        const SciDAVis::PlotDesignation pd = t->colPlotDesignation(c);
        if (pd == SciDAVis::X)
            return QStringLiteral("X");
        if (pd == SciDAVis::Y)
            return QStringLiteral("Y");
        if (pd == SciDAVis::Z)
            return QStringLiteral("Z");
        if (pd == SciDAVis::xErr)
            return QStringLiteral("xErr");
        if (pd == SciDAVis::yErr)
            return QStringLiteral("yErr");
        if (pd == SciDAVis::noDesignation) {
            return t->column(c)->property("_tg_label_role").toBool() ? QStringLiteral("Label")
                                                                     : QStringLiteral("None");
        }
        return QString();
    };
    auto colModePyStr = [](SciDAVis::ColumnMode m) -> QString {
        switch (m) {
        case SciDAVis::ColumnMode::DateTime:
            return QStringLiteral("datetime");
        case SciDAVis::ColumnMode::Month:
            return QStringLiteral("month");
        case SciDAVis::ColumnMode::Day:
            return QStringLiteral("day");
        case SciDAVis::ColumnMode::Text:
            return QStringLiteral("text");
        default:
            return QStringLiteral("numeric");
        }
    };

    QHash<Table *, QString> tblVarMap;
    QSet<QString> usedCsvNames;
    QStringList formulaLines; // after all worksheets, as a formula may read another one of them
    for (int ti = 0; ti < refTables.size(); ++ti) {
        Table *t = refTables[ti];
        const QString varName =
                (refTables.size() == 1) ? QStringLiteral("tbl")
                                        : QStringLiteral("tbl_%1").arg(ti + 1);
        tblVarMap.insert(t, varName);

        if (embedMode == QStringLiteral("reference")) {
            lines << QStringLiteral("%1 = app.table(%2)").arg(varName, pyEscapeStr(t->name()));
            continue;
        }
        if (embedMode == QStringLiteral("csv")) {
            QString safeStem = t->name();
            safeStem.remove(QLatin1Char('/'));
            safeStem.remove(QLatin1Char('\\'));
            safeStem.remove(QLatin1Char(':'));
            while (safeStem.contains(QStringLiteral("..")))
                safeStem.remove(QStringLiteral(".."));
            safeStem = QFileInfo(safeStem).fileName().trimmed();
            if (safeStem.isEmpty() || safeStem == QStringLiteral(".")
                || safeStem == QStringLiteral("..")) {
                safeStem = QStringLiteral("table_%1").arg(ti + 1);
            }
            const int dotIdx = safeStem.indexOf(QLatin1Char('.'));
            QString devStem = (dotIdx >= 0) ? safeStem.left(dotIdx) : safeStem;
            while (devStem.endsWith(QLatin1Char(' ')))
                devStem.chop(1);
            const QString devUpper = devStem.toUpper();
            bool isWinReserved = (devUpper == QLatin1String("CON")
                                  || devUpper == QLatin1String("PRN")
                                  || devUpper == QLatin1String("AUX")
                                  || devUpper == QLatin1String("NUL"));
            if (!isWinReserved && devUpper.size() == 4
                && (devUpper.startsWith(QLatin1String("COM"))
                    || devUpper.startsWith(QLatin1String("LPT")))) {
                const QChar d = devUpper.at(3);
                if (d >= QLatin1Char('1') && d <= QLatin1Char('9'))
                    isWinReserved = true;
            }
            if (isWinReserved)
                safeStem.prepend(QLatin1Char('_'));
            QString csvName = QStringLiteral("%1.csv").arg(safeStem);
            if (usedCsvNames.contains(csvName.toLower())) {
                int suffix = 2;
                do {
                    csvName = QStringLiteral("%1_%2.csv").arg(safeStem).arg(suffix);
                    ++suffix;
                } while (usedCsvNames.contains(csvName.toLower()));
            }
            usedCsvNames.insert(csvName.toLower());
            if (!csvSidecarDir.isEmpty()) {
                const QDir baseDir(QFileInfo(csvSidecarDir).absoluteFilePath());
                const QString fullCsv = QDir::cleanPath(baseDir.filePath(csvName));
                const QString relCheck = baseDir.relativeFilePath(fullCsv);
                const QString baseCanon = QFileInfo(baseDir.absolutePath()).canonicalFilePath();
                const QString parentCanon =
                        QFileInfo(QFileInfo(fullCsv).absolutePath()).canonicalFilePath();
                const bool canonMatch = baseCanon.isEmpty() || parentCanon.isEmpty()
                        || (QString::compare(baseCanon, parentCanon,
#ifdef Q_OS_WIN
                                             Qt::CaseInsensitive
#else
                                             Qt::CaseSensitive
#endif
                                             )
                            == 0);
                const bool insideDir = !relCheck.isEmpty() && !QDir::isAbsolutePath(relCheck)
                        && relCheck != QStringLiteral("..")
                        && !relCheck.startsWith(QStringLiteral("../"))
                        && !relCheck.startsWith(QStringLiteral("..\\"))
                        && !relCheck.contains(QLatin1Char('/'))
                        && !relCheck.contains(QLatin1Char('\\')) && canonMatch;
                if (!insideDir) {
                    noteUnreproduced(pyTr(
                            "CSV file (%1) resolved outside output directory and was not written")
                                             .arg(csvName));
                } else if (!t->exportASCII(fullCsv, QStringLiteral(","), true, false,
                                           scriptCsv)) {
                    const QString expErr = t->lastExportError().trimmed();
                    noteUnreproduced(expErr.isEmpty()
                                             ? pyTr("Failed to write CSV file (%1)").arg(csvName)
                                             : pyTr("Failed to write CSV file (%1): %2")
                                                       .arg(csvName, expErr));
                }
            } else {
                noteUnreproduced(pyTr(
                        "embed_data='csv' requires an output directory; CSV file (%1) was not written")
                                         .arg(csvName));
            }
            // the first line holds the names and the second one is data, whatever they look like
            lines << QStringLiteral("%1 = app.import_csv(os.path.join(_script_dir, %2), "
                                    "separator=',', header=True, units_row=False, name=%3)")
                             .arg(varName, pyEscapeStr(csvName), pyEscapeStr(t->name()));
            // The import takes "Strain (%)" or "Stress / MPa" apart into a name and a unit.
            const QStringList colNames = t->colNames();
            bool renamed = colNames.filter(QRegularExpression(QStringLiteral("\\D"))).isEmpty();
            QStringList qColNames;
            for (const QString &cn : colNames) {
                QString shortName, longName, units;
                AsciiTableImportFilter::splitHeaderNameAndUnits(cn, shortName, longName, units);
                renamed = renamed || !units.isEmpty() || cn.trimmed().isEmpty();
                qColNames << pyEscapeStr(cn);
            }
            if (renamed) {
                lines << QStringLiteral("_names = [%1]").arg(qColNames.join(QStringLiteral(", ")));
                lines << QStringLiteral("for _i in range(len(_names)):  # no name is taken then");
                lines << QStringLiteral("    %1.set_meta(_i, name='_column_%d' % _i)").arg(varName);
                lines << QStringLiteral("for _i, _name in enumerate(_names):");
                lines << QStringLiteral("    %1.set_meta(_i, name=_name, long_name='', units='')")
                                 .arg(varName);
            }
            for (int c = 0; c < t->numCols(); ++c) {
                Column *col = t->column(c);
                if (!col)
                    continue;
                const QString cLbl = t->colLabel(c);
                QStringList metaArgs;
                const SciDAVis::ColumnMode cMode = col->columnMode();
                bool restoreTextCol = false;
                if (cMode == SciDAVis::ColumnMode::Text) {
                    int nonEmptyCount = 0;
                    int validNum = 0;
                    int strayNonNum = 0;
                    bool outerBlanks = false; // the import cuts them off
                    for (int r = 0; r < t->numRows(); ++r) {
                        if (col->isInvalid(r))
                            continue;
                        const QString s = col->textAt(r).trimmed();
                        outerBlanks = outerBlanks || s.size() != col->textAt(r).size();
                        if (s.isEmpty())
                            continue;
                        ++nonEmptyCount;
                        if (s.compare(QStringLiteral("nan"), Qt::CaseInsensitive) == 0
                            || s.compare(QStringLiteral("na"), Qt::CaseInsensitive) == 0
                            || s.compare(QStringLiteral("n/a"), Qt::CaseInsensitive) == 0
                            || s.compare(QStringLiteral("null"), Qt::CaseInsensitive) == 0
                            || s.compare(QStringLiteral("none"), Qt::CaseInsensitive) == 0
                            || s == QStringLiteral("-")
                            || AsciiTableImportFilter::isMissingDataToken(s)
                            || AsciiTableImportFilter::isOverflowNumberToken(s)) {
                            continue;
                        }
                        bool okNum = false;
                        double num = s.toDouble(&okNum);
                        if (okNum || AsciiTableImportFilter::parseNumberToken(s, num))
                            ++validNum;
                        else
                            ++strayNonNum;
                    }
                    // app.import_csv (numeric=True) parses a column as Numeric when all non-missing
                    // cells parse as numbers (or >=5 and >=90% do), stripping leading zeros,
                    // trailing decimals, or high-precision digits from numeric-looking Text columns.
                    restoreTextCol = outerBlanks
                            || ((nonEmptyCount > 0)
                                && (strayNonNum == 0
                                    || (validNum >= 5
                                        && qint64(validNum) * 10
                                                >= qint64(validNum + strayNonNum) * 9)));
                }
                if (restoreTextCol) {
                    QStringList rawVals;
                    rawVals.reserve(t->numRows());
                    for (int r = 0; r < t->numRows(); ++r) {
                        if (col->isInvalid(r))
                            rawVals << QStringLiteral("None");
                        else
                            rawVals << pyEscapeStr(col->textAt(r));
                    }
                    lines << QStringLiteral("%1.set_column(%2, [%3], mode='text')")
                                     .arg(varName, pyEscapeStr(cLbl),
                                          rawVals.join(QStringLiteral(", ")));
                } else if (cMode != SciDAVis::ColumnMode::Numeric
                           || !future::Table::mixedCellTextsMap(col).isEmpty()) {
                    metaArgs << QStringLiteral("mode=%1")
                                        .arg(pyEscapeStr(colModePyStr(cMode)));
                }
                if (!t->colUnits(c).trimmed().isEmpty()) {
                    metaArgs << QStringLiteral("units=%1")
                                        .arg(pyEscapeStr(t->colUnits(c).trimmed()));
                }
                if (!t->colLongName(c).trimmed().isEmpty()) {
                    metaArgs << QStringLiteral("long_name=%1")
                                        .arg(pyEscapeStr(t->colLongName(c).trimmed()));
                }
                if (!t->colComment(c).trimmed().isEmpty()) {
                    metaArgs << QStringLiteral("comment=%1")
                                        .arg(pyEscapeStr(t->colComment(c).trimmed()));
                }
                const SciDAVis::PlotDesignation pd = t->colPlotDesignation(c);
                const SciDAVis::PlotDesignation defPd = (c == 0) ? SciDAVis::X : SciDAVis::Y;
                const QString pdStr = plotDesigPyStr(t, c);
                if (!pdStr.isEmpty() && pd != defPd) {
                    metaArgs << QStringLiteral("plot_designation=%1")
                                        .arg(pyEscapeStr(pdStr));
                }
                if (!metaArgs.isEmpty()) {
                    lines << QStringLiteral("%1.set_meta(%2, %3)")
                                     .arg(varName, pyEscapeStr(cLbl),
                                          metaArgs.join(QStringLiteral(", ")));
                }
            }
        } else {
            // Inline data emission
            // set_data_dict() takes a column "B" for the "B" (or "2") every new worksheet has,
            // wherever that is: such names are given first.
            static const QRegularExpression rxDefaultName(QStringLiteral("^([A-Z]+|\\d+)$"));
            const QStringList colNames = t->colNames();
            QString columnsKw;
            if (!colNames.filter(rxDefaultName).isEmpty()) {
                QStringList qColNames;
                for (const QString &cn : colNames)
                    qColNames << pyEscapeStr(cn);
                columnsKw = QStringLiteral(", columns=[%1]")
                                    .arg(qColNames.join(QStringLiteral(", ")));
            }
            lines << QStringLiteral("%1 = app.create_table(rows=%2, cols=%3, name=%4%5)")
                             .arg(varName)
                             .arg(t->numRows())
                             .arg(t->numCols())
                             .arg(pyEscapeStr(t->name()), columnsKw);
            QStringList dataEntries, metaEntries, unitEntries, longEntries, desigEntries;
            for (int c = 0; c < t->numCols(); ++c) {
                Column *col = t->column(c);
                const QString cLbl = t->colLabel(c);
                const SciDAVis::ColumnMode cMode =
                        col ? col->columnMode() : SciDAVis::ColumnMode::Numeric;
                QStringList vals;
                const int nR = t->numRows();
                for (int r = 0; r < nR; ++r) {
                    if (!col || col->isInvalid(r)) {
                        vals << QStringLiteral("None");
                    } else if (cMode == SciDAVis::ColumnMode::Numeric) {
                        vals << pyFormatNum(col->valueAt(r));
                    } else if (cMode == SciDAVis::ColumnMode::Text) {
                        vals << pyEscapeStr(col->textAt(r));
                    } else if (cMode == SciDAVis::ColumnMode::DateTime) {
                        const QDateTime dt = col->dateTimeAt(r);
                        const QString dtStr = dt.isValid()
                                ? dt.toString(QStringLiteral("yyyy-MM-dd hh:mm:ss.zzz"))
                                : col->asStringColumn()->textAt(r);
                        vals << pyEscapeStr(dtStr);
                    } else {
                        // Month / Day columns
                        vals << pyEscapeStr(col->asStringColumn()->textAt(r));
                    }
                }
                dataEntries << QStringLiteral("        %1: [%2]").arg(
                        pyEscapeStr(cLbl), vals.join(QStringLiteral(", ")));
                if (cMode != SciDAVis::ColumnMode::Numeric) {
                    metaEntries << QStringLiteral("%1: {'mode': %2}")
                                           .arg(pyEscapeStr(cLbl),
                                                pyEscapeStr(colModePyStr(cMode)));
                }
                if (!t->colUnits(c).trimmed().isEmpty()) {
                    unitEntries << QStringLiteral("%1: %2").arg(
                            pyEscapeStr(cLbl), pyEscapeStr(t->colUnits(c).trimmed()));
                }
                if (!t->colLongName(c).trimmed().isEmpty()) {
                    longEntries << QStringLiteral("%1: %2").arg(
                            pyEscapeStr(cLbl), pyEscapeStr(t->colLongName(c).trimmed()));
                }
                const QString pdStr = plotDesigPyStr(t, c);
                if (!pdStr.isEmpty())
                    desigEntries << QStringLiteral("%1: %2").arg(pyEscapeStr(cLbl),
                                                                 pyEscapeStr(pdStr));
            }
            lines << QStringLiteral("%1.set_data_dict(").arg(varName);
            lines << QStringLiteral("    {\n%1\n    },")
                             .arg(dataEntries.join(QStringLiteral(",\n")));
            if (!metaEntries.isEmpty()) {
                lines << QStringLiteral("    meta={%1},")
                                 .arg(metaEntries.join(QStringLiteral(", ")));
            }
            if (!unitEntries.isEmpty())
                lines << QStringLiteral("    units={%1},")
                                 .arg(unitEntries.join(QStringLiteral(", ")));
            if (!longEntries.isEmpty()) {
                lines << QStringLiteral("    long_names={%1},")
                                 .arg(longEntries.join(QStringLiteral(", ")));
            }
            if (!desigEntries.isEmpty()) {
                lines << QStringLiteral("    designations={%1},")
                                 .arg(desigEntries.join(QStringLiteral(", ")));
            }
            lines << QStringLiteral(")");
        }

        for (int c = 0; c < t->numCols(); ++c) {
            Column *col = t->column(c);
            if (!col)
                continue;
            if (t->formulaGivesValues(c, refTables)) {
                formulaLines << QStringLiteral("%1.set_formula(%2, %3)")
                                        .arg(varName, pyEscapeStr(t->colLabel(c)),
                                             pyEscapeStr(col->formula(0).trimmed()));
            } else if (!col->formulaIntervals().isEmpty()) {
                noteFormula(t->name() + QStringLiteral(" / ") + t->colLabel(c));
            }
            QStringList maskedIdx;
            for (int r = 0; r < t->numRows(); ++r) {
                if (col->isMasked(r))
                    maskedIdx << QString::number(r);
            }
            if (!maskedIdx.isEmpty()) {
                lines << QStringLiteral("%1.mask_rows([%2], col=%3)")
                                 .arg(varName, maskedIdx.join(QStringLiteral(", ")),
                                      pyEscapeStr(t->colLabel(c)));
            }
        }
        lines << QString();
    }
    if (!formulaLines.isEmpty())
        lines << formulaLines << QString();

    QHash<Matrix *, QString> matVarMap;
    for (int mi = 0; mi < refMatrices.size(); ++mi) {
        Matrix *m = refMatrices[mi];
        const QString varName =
                (refMatrices.size() == 1) ? QStringLiteral("mat")
                                          : QStringLiteral("mat_%1").arg(mi + 1);
        matVarMap.insert(m, varName);
        if (embedMode == QStringLiteral("reference")) {
            lines << QStringLiteral("%1 = app.matrix(%2)").arg(varName, pyEscapeStr(m->name()));
            continue;
        }
        lines << QStringLiteral(
                         "%1 = app.create_matrix(rows=%2, cols=%3, name=%4, x_min=%5, x_max=%6, y_min=%7, y_max=%8)")
                         .arg(varName)
                         .arg(m->numRows())
                         .arg(m->numCols())
                         .arg(pyEscapeStr(m->name()))
                         .arg(pyFormatNum(m->xStart()))
                         .arg(pyFormatNum(m->xEnd()))
                         .arg(pyFormatNum(m->yStart()))
                         .arg(pyFormatNum(m->yEnd()));
        const bool hasFormula = !m->formula().trimmed().isEmpty();
        if (hasFormula && m->formulaGivesValues()) {
            lines << QStringLiteral("%1.set_formula(%2)")
                             .arg(varName, pyEscapeStr(m->formula().trimmed()));
        } else {
            if (hasFormula)
                noteFormula(m->name());
            QStringList rowLiterals;
            for (int r = 0; r < m->numRows(); ++r) {
                QStringList cellLiterals;
                for (int c = 0; c < m->numCols(); ++c)
                    cellLiterals << pyFormatNum(m->cell(r, c));
                rowLiterals << QStringLiteral("    [%1]").arg(
                        cellLiterals.join(QStringLiteral(", ")));
            }
            lines << QStringLiteral("%1.set_data([\n%2\n])")
                             .arg(varName, rowLiterals.join(QStringLiteral(",\n")));
        }
        lines << QString();
    }

    if (window->inherits("Graph3D")) {
        auto *g3d = static_cast<Graph3D *>(window);
        bool emittedG3 = false;
        if (g3d->matrix() && matVarMap.contains(g3d->matrix())) {
            QString style = QStringLiteral("surface");
            if (g3d->pointType() == Graph3D::VerticalBars)
                style = QStringLiteral("bars");
            else if (g3d->pointType() != Graph3D::None)
                style = QStringLiteral("scatter");
            else if (g3d->plotStyle() == Qwt3D::WIREFRAME)
                style = QStringLiteral("wireframe");
            else if (g3d->plotStyle() == Qwt3D::HIDDENLINE)
                style = QStringLiteral("hidden_line");
            lines << QStringLiteral("g3 = app.plot_3d_matrix(%1.name, style='%2')")
                             .arg(matVarMap.value(g3d->matrix()), style);
            emittedG3 = true;
        } else if (g3d->getTable() && tblVarMap.contains(g3d->getTable())) {
            Table *t3 = g3d->getTable();
            int xCol = -1, yCol = -1, zCol = -1;
            if (g3d->plottedColumns(xCol, yCol, zCol)) {
                QString style = QStringLiteral("scatter");
                if (yCol < 0)
                    style = QStringLiteral("ribbon");
                else if (g3d->pointType() == Graph3D::VerticalBars)
                    style = QStringLiteral("bars");
                else if (g3d->pointType() == Graph3D::None)
                    style = QStringLiteral("trajectory");
                lines << QStringLiteral("g3 = app.plot_3d_xyz(%1.name, %2, %3, %4, style='%5')")
                                 .arg(tblVarMap.value(t3), pyEscapeStr(t3->colLabel(xCol)),
                                      pyEscapeStr(t3->colLabel(yCol < 0 ? xCol : yCol)),
                                      pyEscapeStr(t3->colLabel(zCol)), style);
                emittedG3 = true;
            }
        } else if (!g3d->formula().trimmed().isEmpty()) {
            lines << QStringLiteral(
                             "g3 = app.plot_3d_function(%1, x_min=%2, x_max=%3, y_min=%4, "
                             "y_max=%5, z_min=%6, z_max=%7)")
                             .arg(pyEscapeStr(g3d->formula().trimmed()),
                                  pyFormatNum(g3d->xStart()), pyFormatNum(g3d->xStop()),
                                  pyFormatNum(g3d->yStart()), pyFormatNum(g3d->yStop()),
                                  pyFormatNum(g3d->zStart()), pyFormatNum(g3d->zStop()));
            emittedG3 = true;
        }
        if (!emittedG3) {
            noteUnreproduced(pyTr(
                    "3D graph data source (could not identify Matrix, Table, or formula; 3D graph cannot be reproduced)"));
            return finishScript();
        }
        lines << QStringLiteral(
                         "g3.set_3d_options(title=%1, x_rotation=%2, y_rotation=%3, z_rotation=%4, orthogonal=%5)")
                         .arg(pyEscapeStr(g3d->plotTitle()), pyFormatNum(g3d->xRotation()),
                              pyFormatNum(g3d->yRotation()), pyFormatNum(g3d->zRotation()),
                              g3d->isOrthogonal() ? QStringLiteral("True")
                                                  : QStringLiteral("False"));
        noteUnreproduced(pyTr(
                "3D graph colors (colormap), axis ranges, zoom, and details of the drawing style (only title, rotation, projection, and plot type are reproduced)"));
        return finishScript();
    }

    if (!window->inherits("MultiLayer"))
        return finishScript();

    auto *ml = static_cast<MultiLayer *>(window);
    const QList<Graph *> layers = ml->layersList();
    if (layers.isEmpty())
        return finishScript();

    auto curveStyleStr = [](Graph *lg, int ci) -> QString {
        const int ct = lg->curveType(ci);
        if (ct == Graph::Line)
            return QStringLiteral("line");
        if (ct == Graph::Scatter)
            return QStringLiteral("scatter");
        if (ct == Graph::Spline)
            return QStringLiteral("spline");
        if (ct == Graph::VerticalBars)
            return QStringLiteral("vertical_bars");
        if (ct == Graph::HorizontalBars)
            return QStringLiteral("horizontal_bars");
        if (ct == Graph::Area)
            return QStringLiteral("area");
        if (ct == Graph::VerticalSteps)
            return QStringLiteral("vertical_steps");
        if (ct == Graph::HorizontalSteps)
            return QStringLiteral("horizontal_steps");
        if (ct == Graph::VerticalDropLines)
            return QStringLiteral("drop_lines");
        return QStringLiteral("line_symbol");
    };

    auto penStyleStr = [](Qt::PenStyle ps) -> QString {
        if (ps == Qt::NoPen)
            return QStringLiteral("none");
        if (ps == Qt::DashLine)
            return QStringLiteral("--");
        if (ps == Qt::DotLine)
            return QStringLiteral(":");
        if (ps == Qt::DashDotLine)
            return QStringLiteral("-.");
        if (ps == Qt::DashDotDotLine)
            return QStringLiteral("-..");
        return QStringLiteral("-");
    };

    auto pyBool = [](bool on) -> QString {
        return on ? QStringLiteral("True") : QStringLiteral("False");
    };
    // '#RRGGBB', or '#AARRGGBB' when the color is not opaque
    auto pyColor = [](const QColor &c) -> QString {
        return pyEscapeStr(c.name(c.alpha() < 255 ? QColor::HexArgb : QColor::HexRgb));
    };

    auto symStyleStr = [](QwtSymbol::Style st) -> QString {
        switch (st) {
        case QwtSymbol::Ellipse:
            return QStringLiteral("o");
        case QwtSymbol::Rect:
            return QStringLiteral("s");
        case QwtSymbol::UTriangle:
        case QwtSymbol::Triangle:
            return QStringLiteral("^");
        case QwtSymbol::DTriangle:
            return QStringLiteral("v");
        case QwtSymbol::LTriangle:
            return QStringLiteral("<");
        case QwtSymbol::RTriangle:
            return QStringLiteral(">");
        case QwtSymbol::Diamond:
            return QStringLiteral("D");
        case QwtSymbol::Cross:
            return QStringLiteral("+");
        case QwtSymbol::XCross:
            return QStringLiteral("x");
        case QwtSymbol::Star1:
        case QwtSymbol::Star2:
            return QStringLiteral("*");
        case QwtSymbol::Hexagon:
            return QStringLiteral("h");
        default:
            return QStringLiteral("none");
        }
    };

    auto colorMapPresetPyName = [](int presetInt) -> QString {
        switch (static_cast<Spectrogram::ColorMapPreset>(presetInt)) {
        case Spectrogram::PresetGrayScale:
            return QStringLiteral("grayscale");
        case Spectrogram::PresetViridis:
            return QStringLiteral("viridis");
        case Spectrogram::PresetMagma:
            return QStringLiteral("magma");
        case Spectrogram::PresetInferno:
            return QStringLiteral("inferno");
        case Spectrogram::PresetPlasma:
            return QStringLiteral("plasma");
        case Spectrogram::PresetCividis:
            return QStringLiteral("cividis");
        case Spectrogram::PresetJet:
            return QStringLiteral("jet");
        case Spectrogram::PresetBlueWhiteRed:
            return QStringLiteral("bwr");
        case Spectrogram::PresetCoolWarm:
            return QStringLiteral("coolwarm");
        default:
            return QString();
        }
    };

    auto spectrogramStyleStr = [](Spectrogram *sp) -> QString {
        if (!sp)
            return QStringLiteral("colormap");
        if (!sp->testDisplayMode(QwtPlotSpectrogram::ImageMode)
            && sp->testDisplayMode(QwtPlotSpectrogram::ContourMode))
            return QStringLiteral("contour");
        if (sp->colorMapPreset() == Spectrogram::PresetGrayScale)
            return QStringLiteral("grayscale");
        return QStringLiteral("colormap");
    };

    auto emitSpectrogramColorbar = [&](Spectrogram *sp, const QString &layerKw) {
        if (!sp)
            return;
        QStringList cbArgs;
        const QString palName = colorMapPresetPyName(int(sp->colorMapPreset()));
        if (!palName.isEmpty())
            cbArgs << QStringLiteral("palette=%1").arg(pyEscapeStr(palName));
        else if (sp->colorMapPreset() == Spectrogram::PresetCustom)
            noteUnreproduced(pyTr("custom colormap palette (defaults to the standard palette)"));
        if (sp->reversePalette())
            cbArgs << QStringLiteral("reverse=True");
        const QwtDoubleInterval zInt = sp->colorAxisRange();
        if (std::isfinite(zInt.minValue()) && std::isfinite(zInt.maxValue())
            && zInt.maxValue() > zInt.minValue()) {
            cbArgs << QStringLiteral("z_min=%1").arg(pyFormatNum(zInt.minValue()));
            cbArgs << QStringLiteral("z_max=%1").arg(pyFormatNum(zInt.maxValue()));
        }
        cbArgs << QStringLiteral("title=%1").arg(pyEscapeStr(sp->colorBarTitle()));
        if (sp->levels() >= 2) // a matrix of equal cells has one, which set_colorbar() refuses
            cbArgs << QStringLiteral("levels=%1").arg(sp->levels());
        const bool showContours = sp->testDisplayMode(QwtPlotSpectrogram::ContourMode);
        cbArgs << QStringLiteral("show_contour_lines=%1")
                          .arg(showContours ? QStringLiteral("True") : QStringLiteral("False"));
        if (showContours && sp->defaultContourPen().style() == Qt::NoPen)
            cbArgs << QStringLiteral("use_colormap_pen=True");
        if (sp->logColorScale())
            cbArgs << QStringLiteral("log=True");
        if (sp->cellBlocks())
            cbArgs << QStringLiteral("cell_blocks=True");
        if (!sp->hasColorScale())
            cbArgs << QStringLiteral("visible=False");
        lines << QStringLiteral("g.set_colorbar(%1%2)")
                         .arg(cbArgs.join(QStringLiteral(", ")), layerKw);
    };

    auto boxWhiskerExtra = [](BoxCurve *bc) -> QString {
        if (!bc)
            return QString();
        const int wType = bc->whiskersRangeType();
        if (wType == BoxCurve::Tukey15IQR)
            return QStringLiteral(", whisker_mode='1.5iqr'");
        if (wType == BoxCurve::MinMax)
            return QStringLiteral(", whisker_mode='minmax'");
        if (wType == BoxCurve::SD)
            return QStringLiteral(", whisker_mode='sd'");
        if (wType == BoxCurve::SE)
            return QStringLiteral(", whisker_mode='se'");
        if (wType == BoxCurve::r5_95)
            return QStringLiteral(", whisker_mode='p5_95'");
        if (wType == BoxCurve::r10_90)
            return QStringLiteral(", whisker_mode='p10_90'");
        if (wType == BoxCurve::r1_99)
            return QStringLiteral(", whisker_mode='p1_99'");
        return QString();
    };

    auto firstSpectrogramOn = [](Graph *lg) -> Spectrogram * {
        if (!lg || !lg->plotWidget())
            return nullptr;
        for (QwtPlotItem *it : lg->plotWidget()->itemList()) {
            if (it && it->rtti() == QwtPlotItem::Rtti_PlotSpectrogram) {
                if (auto *sp = dynamic_cast<Spectrogram *>(it))
                    return sp;
            }
        }
        return nullptr;
    };

    auto emitPoleFigureForLayer = [&](Graph *lg, int li, bool isBaseLayer,
                                      const QString &layerKw) -> bool {
        if (!lg || !lg->isPoleFigurePlot())
            return false;
        const QString pfTag = ExtraPlotTypes::graphTag(lg, QStringLiteral("ToriPoleFigure"));
        if (pfTag.isEmpty())
            return false;
        const QMap<QString, QString> pfa = parseXmlTagAttrs(pfTag);
        Spectrogram *sp = firstSpectrogramOn(lg);

        QStringList args;
        bool hasSrc = false;
        if (Table *pt = app->table(pfa.value(QStringLiteral("table")))) {
            const int aIdx = pt->colIndex(pfa.value(QStringLiteral("a")));
            const int bIdx = pt->colIndex(pfa.value(QStringLiteral("b")));
            const int iIdx = pt->colIndex(pfa.value(QStringLiteral("i")));
            if (tblVarMap.contains(pt) && aIdx >= 0 && bIdx >= 0 && iIdx >= 0) {
                args << QStringLiteral("table=%1.name").arg(tblVarMap.value(pt));
                args << QStringLiteral("alpha=%1").arg(pyEscapeStr(pt->colLabel(aIdx)));
                args << QStringLiteral("beta=%1").arg(pyEscapeStr(pt->colLabel(bIdx)));
                args << QStringLiteral("intensity=%1").arg(pyEscapeStr(pt->colLabel(iIdx)));
                hasSrc = true;
            }
        }
        if (!hasSrc) {
            if (Matrix *pm = app->matrix(pfa.value(QStringLiteral("sourceMatrix")))) {
                if (matVarMap.contains(pm)) {
                    args << QStringLiteral("matrix=%1.name").arg(matVarMap.value(pm));
                    hasSrc = true;
                }
            }
        }
        if (!hasSrc) {
            noteUnreproduced(pyTr(
                    "pole figure stereographic frame (source data not found; reproduced as a matrix heatmap)"));
            return false;
        }
        const QString projStr =
                (pfa.value(QStringLiteral("proj")).toInt() == int(ExtraPlotTypes::EqualAngle))
                ? QStringLiteral("wulff")
                : QStringLiteral("schmidt");
        args << QStringLiteral("projection=%1").arg(pyEscapeStr(projStr));
        args << QStringLiteral("mrd=%1")
                        .arg(pfa.value(QStringLiteral("mrd"), QStringLiteral("1")).toInt() != 0
                                     ? QStringLiteral("True")
                                     : QStringLiteral("False"));
        args << QStringLiteral("alpha_from_rim=%1")
                        .arg(pfa.value(QStringLiteral("rim"), QStringLiteral("0")).toInt() != 0
                                     ? QStringLiteral("True")
                                     : QStringLiteral("False"));
        args << QStringLiteral("beta_zero_top=%1")
                        .arg(pfa.value(QStringLiteral("zeroTop"), QStringLiteral("0")).toInt() != 0
                                     ? QStringLiteral("True")
                                     : QStringLiteral("False"));
        args << QStringLiteral("clockwise=%1")
                        .arg(pfa.value(QStringLiteral("cw"), QStringLiteral("0")).toInt() != 0
                                     ? QStringLiteral("True")
                                     : QStringLiteral("False"));
        args << QStringLiteral("rd=%1")
                        .arg(pyEscapeStr(
                                pfa.value(QStringLiteral("rdTop"), QStringLiteral("1")).toInt() != 0
                                        ? QStringLiteral("top")
                                        : QStringLiteral("right")));
        if (sp) {
            args << QStringLiteral("levels=%1").arg(sp->levels());
            const QString palName = colorMapPresetPyName(int(sp->colorMapPreset()));
            if (!palName.isEmpty())
                args << QStringLiteral("palette=%1").arg(pyEscapeStr(palName));
        }
        const QString lbl = pfa.value(QStringLiteral("label")).trimmed();
        if (!lbl.isEmpty())
            args << QStringLiteral("label=%1").arg(pyEscapeStr(lbl));
        const QString ax1 = pfa.value(QStringLiteral("ax1")).trimmed();
        if (!ax1.isEmpty())
            args << QStringLiteral("axis1_label=%1").arg(pyEscapeStr(ax1));
        const QString ax2 = pfa.value(QStringLiteral("ax2")).trimmed();
        if (!ax2.isEmpty())
            args << QStringLiteral("axis2_label=%1").arg(pyEscapeStr(ax2));
        if (pfa.value(QStringLiteral("rings")).toInt() != 0)
            args << QStringLiteral("tilt_circles=True");

        if (isBaseLayer) {
            args << QStringLiteral("graph_name=%1").arg(pyEscapeStr(ml->name()));
            lines << QStringLiteral("g = app.plot_pole_figure(%1)")
                             .arg(args.join(QStringLiteral(", ")));
        } else {
            lines << QStringLiteral("app.call('plot.pole_figure', graph=g.name, layer=%1, %2)")
                             .arg(li)
                             .arg(args.join(QStringLiteral(", ")));
        }
        if (sp)
            emitSpectrogramColorbar(sp, layerKw);
        return true;
    };

    auto emitColorScatterCurve = [&](DataCurve *dc, int li, bool isBaseLayer) -> bool {
        if (!dc || !dc->hasPointColorMap() || !dc->table() || !tblVarMap.contains(dc->table()))
            return false;
        Table *ct = dc->table();
        const DataCurve::PointColorMap &pm = dc->pointColorMap();
        const int xIdx = ct->colIndex(dc->xColumnName());
        const int yIdx = ct->colIndex(dc->yColumnName());
        const int zIdx = ct->colIndex(pm.zColumn);
        if (xIdx < 0 || yIdx < 0 || zIdx < 0)
            return false;
        const int sIdx = pm.sizeColumn.isEmpty() ? -1 : ct->colIndex(pm.sizeColumn);
        QStringList args;
        args << QStringLiteral("x=%1").arg(pyEscapeStr(ct->colLabel(xIdx)));
        args << QStringLiteral("y=%1").arg(pyEscapeStr(ct->colLabel(yIdx)));
        args << QStringLiteral("z=%1").arg(pyEscapeStr(ct->colLabel(zIdx)));
        if (sIdx >= 0)
            args << QStringLiteral("size=%1").arg(pyEscapeStr(ct->colLabel(sIdx)));
        const QString palName = colorMapPresetPyName(pm.preset);
        if (!palName.isEmpty())
            args << QStringLiteral("palette=%1").arg(pyEscapeStr(palName));
        if (pm.reverse)
            args << QStringLiteral("reverse=True");
        if (!pm.autoRange && std::isfinite(pm.zMin) && std::isfinite(pm.zMax) && pm.zMax > pm.zMin) {
            args << QStringLiteral("z_min=%1").arg(pyFormatNum(pm.zMin));
            args << QStringLiteral("z_max=%1").arg(pyFormatNum(pm.zMax));
        }
        if (!pm.colorBarTitle.isEmpty())
            args << QStringLiteral("colorbar_title=%1").arg(pyEscapeStr(pm.colorBarTitle));
        if (!pm.showColorBar)
            args << QStringLiteral("show_colorbar=False");
        if (isBaseLayer) {
            lines << QStringLiteral("g = app.plot_color_scatter(%1.name, %2, graph_name=%3)")
                             .arg(tblVarMap.value(ct), args.join(QStringLiteral(", ")),
                                  pyEscapeStr(ml->name()));
        } else {
            lines << QStringLiteral(
                             "app.call('plot.color_scatter', graph=g.name, layer=%1, table=%2.name, %3)")
                             .arg(li)
                             .arg(tblVarMap.value(ct), args.join(QStringLiteral(", ")));
        }
        return true;
    };

    // Emit Layer 0 base plot
    Graph *g0 = layers.first();
    bool emittedBasePlot = false;
    bool l0HandledAllCurves = false;
    int firstEmittedCurveOnL0 = -1;
    const QwtPlotItem *l0EmittedSpectrogram = nullptr; // heatmap made by the base plot of layer 0
    QSet<int> preCreatedPrimaryLayers;
    QSet<QPair<int, int>> preHandledLayerCurves;
    const QString l0LayerKw =
            (layers.size() > 1) ? QStringLiteral(", layer=0") : QString();
    if (g0 && g0->isPoleFigurePlot()) {
        if (emitPoleFigureForLayer(g0, 0, true, l0LayerKw)) {
            emittedBasePlot = true;
            l0HandledAllCurves = true;
        }
    }
    if (!emittedBasePlot && g0) {
        if (Spectrogram *sp = firstSpectrogramOn(g0)) {
            if (sp->matrix() && matVarMap.contains(sp->matrix())) {
                lines << QStringLiteral("g = app.plot_matrix(%1.name, style=%2, graph_name=%3)")
                                 .arg(matVarMap.value(sp->matrix()),
                                      pyEscapeStr(spectrogramStyleStr(sp)),
                                      pyEscapeStr(ml->name()));
                emitSpectrogramColorbar(sp, l0LayerKw);
                emittedBasePlot = true;
                l0EmittedSpectrogram = sp;
            }
        }
    }
    if (!emittedBasePlot && g0 && g0->isTernaryPlot()) {
        QString lblA = QStringLiteral("A");
        QString lblB = QStringLiteral("B");
        QString lblC = QStringLiteral("C");
        {
            const QString savedG0 = g0->saveToString();
            static const QRegularExpression rxAttrT(
                    QStringLiteral("([A-Za-z0-9_]+)=\"([^\"]*)\""));
            for (const QString &rawLn : savedG0.split(QLatin1Char('\n'))) {
                const QString ln = rawLn.trimmed();
                if (!ln.startsWith(QStringLiteral("<ToriTernary")))
                    continue;
                auto ait = rxAttrT.globalMatch(ln);
                while (ait.hasNext()) {
                    const auto m = ait.next();
                    if (m.captured(1) == QStringLiteral("a") && !m.captured(2).isEmpty())
                        lblA = m.captured(2);
                    else if (m.captured(1) == QStringLiteral("b") && !m.captured(2).isEmpty())
                        lblB = m.captured(2);
                    else if (m.captured(1) == QStringLiteral("c") && !m.captured(2).isEmpty())
                        lblC = m.captured(2);
                }
            }
            if (lblB == lblA)
                lblB = lblB + QStringLiteral("_B");
            if (lblC == lblA || lblC == lblB)
                lblC = lblC + QStringLiteral("_C");
        }
        QStringList aVals, bVals, cVals;
        const double invH = 2.0 / std::sqrt(3.0);
        for (int ci = 0; ci < g0->curves(); ++ci) {
            QwtPlotCurve *c = g0->curve(ci);
            if (!c || g0->curveType(ci) == Graph::ErrorBars)
                continue;
            auto *dc = dynamic_cast<DataCurve *>(c);
            const bool checkMasksT = (dc != nullptr) && dc->hasAnyMaskedPoints();
            Column *maskXColT = nullptr;
            Column *maskYColT = nullptr;
            if (checkMasksT)
                dc->resolveColumns(maskXColT, maskYColT);
            for (int k = 0; k < static_cast<int>(c->dataSize()); ++k) {
                if (checkMasksT && dc->isPointMaskedFast(k, maskXColT, maskYColT))
                    continue;
                const double xv = c->x(k);
                const double yv = c->y(k);
                if (!std::isfinite(xv) || !std::isfinite(yv))
                    continue;
                const double cn = yv * invH;
                const double bn = xv - 0.5 * cn;
                const double an = 1.0 - bn - cn;
                aVals << pyFormatCalculated(100.0 * an);
                bVals << pyFormatCalculated(100.0 * bn);
                cVals << pyFormatCalculated(100.0 * cn);
            }
            break;
        }
        if (!aVals.isEmpty()) {
            lines << QStringLiteral("_tbl_tern = app.create_table(rows=%1, cols=3, name='TernaryComp')")
                             .arg(aVals.size());
            lines << QStringLiteral("_tbl_tern.set_data_dict({%1: [%2], %3: [%4], %5: [%6]})")
                             .arg(pyEscapeStr(lblA), aVals.join(QStringLiteral(", ")),
                                  pyEscapeStr(lblB), bVals.join(QStringLiteral(", ")),
                                  pyEscapeStr(lblC), cVals.join(QStringLiteral(", ")));
            lines << QStringLiteral("g = app.plot_ternary(_tbl_tern.name, %1, %2, %3, graph_name=%4)")
                             .arg(pyEscapeStr(lblA), pyEscapeStr(lblB), pyEscapeStr(lblC),
                                  pyEscapeStr(ml->name()));
            emittedBasePlot = true;
            l0HandledAllCurves = true;
        }
    }
    if (!emittedBasePlot && g0 && invokeGraphIsPolarPlot(g0)) {
        // Check if Curve 0 is an analytical FunctionCurve::Polar first
        FunctionCurve *fc0 = (g0->curves() > 0) ? dynamic_cast<FunctionCurve *>(g0->curve(0))
                                                : nullptr;
        if (!fc0) {
            QStringList thVals;
            QStringList rColEntries;
            QStringList rColNames;
            QString polarStyle;
            int maxLen = 0;
            constexpr double kRadToDeg = 180.0 / 3.14159265358979323846;
            for (int ci = 0; ci < g0->curves(); ++ci) {
                QwtPlotCurve *c = g0->curve(ci);
                if (!c || g0->curveType(ci) == Graph::ErrorBars)
                    continue;
                if (polarStyle.isEmpty()) {
                    polarStyle = c->symbol().style() == QwtSymbol::NoSymbol
                            ? QStringLiteral("line")
                            : (c->style() == QwtPlotCurve::NoCurve ? QStringLiteral("scatter")
                                                                  : QStringLiteral("line_symbol"));
                }
                QStringList curR, curTh;
                for (int k = 0; k < static_cast<int>(c->dataSize()); ++k) {
                    const double xv = c->x(k);
                    const double yv = c->y(k);
                    if (!std::isfinite(xv) || !std::isfinite(yv))
                        continue;
                    const double rv = std::hypot(xv, yv);
                    double deg = std::atan2(yv, xv) * kRadToDeg;
                    if (deg < -1e-9)
                        deg += 360.0;
                    curTh << pyFormatCalculated(deg);
                    curR << pyFormatCalculated(rv);
                }
                if (curR.isEmpty())
                    continue;
                if (thVals.isEmpty()) {
                    thVals = curTh;
                    maxLen = thVals.size();
                } else {
                    while (curR.size() < maxLen)
                        curR << QStringLiteral("None");
                    while (curR.size() > maxLen)
                        curR.removeLast();
                }
                QString rName = c->title().text().trimmed();
                if (rName.isEmpty() || rName == QStringLiteral("Theta")
                    || rColNames.contains(rName)) {
                    rName = QStringLiteral("R_%1").arg(rColNames.size() + 1);
                }
                rColNames << rName;
                rColEntries << QStringLiteral("%1: [%2]").arg(
                        pyEscapeStr(rName), curR.join(QStringLiteral(", ")));
            }
            if (!thVals.isEmpty() && !rColNames.isEmpty()) {
                QStringList qRNames;
                for (const QString &rn : rColNames)
                    qRNames << pyEscapeStr(rn);
                lines << QStringLiteral("_tbl_polar = app.create_table(rows=%1, cols=%2, name='PolarData')")
                                 .arg(maxLen)
                                 .arg(1 + rColNames.size());
                lines << QStringLiteral("_tbl_polar.set_data_dict({'Theta': [%1], %2})")
                                 .arg(thVals.join(QStringLiteral(", ")),
                                      rColEntries.join(QStringLiteral(", ")));
                lines << QStringLiteral(
                                 "g = app.plot_polar(_tbl_polar.name, theta_col='Theta', r_cols=[%1], theta_in_radians=False, style='%2', graph_name=%3)")
                                 .arg(qRNames.join(QStringLiteral(", ")), polarStyle,
                                      pyEscapeStr(ml->name()));
                emittedBasePlot = true;
                l0HandledAllCurves = true;
            }
        }
    }
    if (!emittedBasePlot && g0 && g0->isPiePlot()) {
        for (int ci = 0; ci < g0->curves(); ++ci) {
            auto *dc = dynamic_cast<DataCurve *>(g0->curve(ci));
            Table *ct = dc ? dc->table() : nullptr;
            const int yIdx = ct ? ct->colIndex(dc->yColumnName()) : -1;
            if (ct && tblVarMap.contains(ct) && yIdx >= 0) {
                int lblIdx = -1;
                for (int c = 0; c < ct->numCols(); ++c) {
                    if (c != yIdx && ct->column(c)
                        && ct->column(c)->columnMode() == SciDAVis::ColumnMode::Text) {
                        lblIdx = c;
                        break;
                    }
                }
                const QString lblKw = (lblIdx >= 0)
                        ? QStringLiteral(", label_col=%1").arg(pyEscapeStr(ct->colLabel(lblIdx)))
                        : QString();
                lines << QStringLiteral("g = app.plot_pie(%1.name, col=%2%3, graph_name=%4)")
                                 .arg(tblVarMap.value(ct), pyEscapeStr(ct->colLabel(yIdx)), lblKw,
                                      pyEscapeStr(ml->name()));
                emittedBasePlot = true;
                l0HandledAllCurves = true;
                break;
            }
        }
    }
    if (!emittedBasePlot && g0) {
        BoxCurve *bc0 = nullptr;
        for (int ci = 0; ci < g0->curves(); ++ci) {
            if (auto *bc = dynamic_cast<BoxCurve *>(g0->curve(ci))) {
                bc0 = bc;
                break;
            }
        }
        Table *ctBox = bc0 ? bc0->table() : nullptr;
        if (bc0 && ctBox && tblVarMap.contains(ctBox)) {
            QStringList qBoxCols;
            for (int ci = 0; ci < g0->curves(); ++ci) {
                if (auto *bc = dynamic_cast<BoxCurve *>(g0->curve(ci))) {
                    if (bc->table() == ctBox) {
                        const int yIdx = ctBox->colIndex(bc->yColumnName());
                        if (yIdx >= 0)
                            qBoxCols << pyEscapeStr(ctBox->colLabel(yIdx));
                    }
                }
            }
            if (!qBoxCols.isEmpty()) {
                if (bc0->violinMode()) {
                    lines << QStringLiteral(
                                     "g = app.plot_violin(%1.name, cols=[%2], show_points=%3, graph_name=%4)")
                                     .arg(tblVarMap.value(ctBox),
                                          qBoxCols.join(QStringLiteral(", ")),
                                          bc0->showDataPoints() ? QStringLiteral("True")
                                                                : QStringLiteral("False"),
                                          pyEscapeStr(ml->name()));
                } else {
                    const QString wExtra = boxWhiskerExtra(bc0);
                    lines << QStringLiteral(
                                     "g = app.plot_box(%1.name, cols=[%2], notched=%3, show_points=%4%5, graph_name=%6)")
                                     .arg(tblVarMap.value(ctBox),
                                          qBoxCols.join(QStringLiteral(", ")),
                                          (bc0->boxStyle() == BoxCurve::Notch)
                                                  ? QStringLiteral("True")
                                                  : QStringLiteral("False"),
                                          bc0->showDataPoints() ? QStringLiteral("True")
                                                                : QStringLiteral("False"),
                                          wExtra, pyEscapeStr(ml->name()));
                }
                emittedBasePlot = true;
                l0HandledAllCurves = true;
            }
        }
    }
    if (!emittedBasePlot && g0) {
        QwtHistogram *hc0 = nullptr;
        for (int ci = 0; ci < g0->curves(); ++ci) {
            if (auto *hc = dynamic_cast<QwtHistogram *>(g0->curve(ci))) {
                hc0 = hc;
                break;
            }
        }
        Table *ctHist = hc0 ? hc0->table() : nullptr;
        if (hc0 && ctHist && tblVarMap.contains(ctHist)) {
            QVector<int> primLayerIdxs;
            for (int li = 0; li < layers.size(); ++li) {
                Graph *lg = layers[li];
                if (lg && !ml->isInsetLayer(lg) && !lg->linkedParentLayer())
                    primLayerIdxs.append(li);
            }
            int l0HistCount = 0;
            for (int ci = 0; ci < g0->curves(); ++ci) {
                if (dynamic_cast<QwtHistogram *>(g0->curve(ci)))
                    ++l0HistCount;
            }
            bool isMultiPanelStackedHist = (primLayerIdxs.size() >= 2 && l0HistCount == 1);
            QStringList stackedHistCols;
            QVector<QPair<int, int>> stackedHistPairs;
            for (int pLi : primLayerIdxs) {
                if (!isMultiPanelStackedHist)
                    break;
                Graph *pLg = layers[pLi];
                int panelHists = 0;
                int panelHistCi = -1;
                QwtHistogram *panelHc = nullptr;
                for (int ci = 0; ci < pLg->curves(); ++ci) {
                    if (auto *hc = dynamic_cast<QwtHistogram *>(pLg->curve(ci))) {
                        ++panelHists;
                        panelHistCi = ci;
                        panelHc = hc;
                    }
                }
                const int yIdx = (panelHists == 1 && panelHc && panelHc->table() == ctHist)
                        ? ctHist->colIndex(panelHc->yColumnName())
                        : -1;
                if (yIdx < 0) {
                    isMultiPanelStackedHist = false;
                    break;
                }
                stackedHistCols << pyEscapeStr(ctHist->colLabel(yIdx));
                stackedHistPairs.append(qMakePair(pLi, panelHistCi));
            }
            QString binKw;
            if (!hc0->autoBinning() && hc0->binSize() > 0.0 && std::isfinite(hc0->binSize())) {
                binKw = QStringLiteral(", bin_size=%1, bin_min=%2, bin_max=%3")
                                .arg(pyFormatNum(hc0->binSize()), pyFormatNum(hc0->begin()),
                                     pyFormatNum(hc0->end()));
            }
            if (isMultiPanelStackedHist && stackedHistCols.size() >= 2) {
                lines << QStringLiteral(
                                 "g = app.plot_histogram(%1.name, cols=[%2], stacked=True%3, graph_name=%4)")
                                 .arg(tblVarMap.value(ctHist),
                                      stackedHistCols.join(QStringLiteral(", ")), binKw,
                                      pyEscapeStr(ml->name()));
                for (int pLi : primLayerIdxs)
                    preCreatedPrimaryLayers.insert(pLi);
                for (const auto &pr : stackedHistPairs)
                    preHandledLayerCurves.insert(pr);
                emittedBasePlot = true;
            } else {
                QStringList qHistCols;
                for (int ci = 0; ci < g0->curves(); ++ci) {
                    if (auto *hc = dynamic_cast<QwtHistogram *>(g0->curve(ci))) {
                        if (hc->table() == ctHist) {
                            const int yIdx = ctHist->colIndex(hc->yColumnName());
                            if (yIdx >= 0) {
                                qHistCols << pyEscapeStr(ctHist->colLabel(yIdx));
                                preHandledLayerCurves.insert(qMakePair(0, ci));
                            }
                        }
                    }
                }
                if (!qHistCols.isEmpty()) {
                    const QString colsArg = (qHistCols.size() == 1)
                            ? qHistCols.first()
                            : QStringLiteral("[%1]").arg(qHistCols.join(QStringLiteral(", ")));
                    lines << QStringLiteral("g = app.plot_histogram(%1.name, cols=%2%3, graph_name=%4)")
                                     .arg(tblVarMap.value(ctHist), colsArg, binKw,
                                          pyEscapeStr(ml->name()));
                    emittedBasePlot = true;
                }
            }
        }
    }
    if (!emittedBasePlot && g0) {
        if (DataCurve *cmDc = g0->pointColorMapCurve()) {
            if (emitColorScatterCurve(cmDc, 0, true)) {
                emittedBasePlot = true;
                for (int ci = 0; ci < g0->curves(); ++ci) {
                    if (g0->curve(ci) == cmDc) {
                        firstEmittedCurveOnL0 = ci;
                        break;
                    }
                }
            }
        }
    }
    if (!emittedBasePlot && g0) {
        for (int ci = 0; ci < g0->curves(); ++ci) {
            if (g0->curveType(ci) == Graph::ErrorBars)
                continue;
            if (auto *dc = dynamic_cast<DataCurve *>(g0->curve(ci))) {
                if (emitColorScatterCurve(dc, 0, true)) { // a hidden one is not found above
                    emittedBasePlot = true;
                    firstEmittedCurveOnL0 = ci;
                    break;
                }
                Table *ct = dc->table();
                const int xIdx = ct ? ct->colIndex(dc->xColumnName()) : -1;
                const int yIdx = ct ? ct->colIndex(dc->yColumnName()) : -1;
                if (ct && tblVarMap.contains(ct) && xIdx >= 0 && yIdx >= 0) {
                    const QString xLbl = ct->colLabel(xIdx);
                    const QString yLbl = ct->colLabel(yIdx);
                    lines << QStringLiteral(
                                     "g = app.plot_xy(%1.name, x_col=%2, y_cols=[%3], style=%4, graph_name=%5)")
                                     .arg(tblVarMap.value(ct), pyEscapeStr(xLbl),
                                          pyEscapeStr(yLbl), pyEscapeStr(curveStyleStr(g0, ci)),
                                          pyEscapeStr(ml->name()));
                    emittedBasePlot = true;
                    firstEmittedCurveOnL0 = ci;
                    break;
                }
            } else if (auto *fc = dynamic_cast<FunctionCurve *>(g0->curve(ci))) {
                const QStringList fList = fc->formulas();
                if (!fList.isEmpty()) {
                    const QString tStr = (fc->functionType() == FunctionCurve::Polar)
                            ? QStringLiteral("polar")
                            : ((fc->functionType() == FunctionCurve::Parametric)
                                       ? QStringLiteral("parametric")
                                       : QStringLiteral("normal"));
                    QString fArg = (fList.size() == 1)
                            ? pyEscapeStr(fList.first())
                            : QStringLiteral("[%1, %2]").arg(pyEscapeStr(fList[0]),
                                                             pyEscapeStr(fList[1]));
                    const QString vStr = fc->variable().trimmed().isEmpty()
                            ? QStringLiteral("x")
                            : fc->variable().trimmed();
                    lines << QStringLiteral(
                                     "g = app.plot_function(%1, x_min=%2, x_max=%3, points=%4, type=%5, variable=%6, graph_name=%7)")
                                     .arg(fArg, pyFormatNum(fc->startRange()),
                                          pyFormatNum(fc->endRange()))
                                     .arg(std::max(2, static_cast<int>(fc->dataSize())))
                                     .arg(pyEscapeStr(tStr), pyEscapeStr(vStr),
                                          pyEscapeStr(ml->name()));
                    emittedBasePlot = true;
                    firstEmittedCurveOnL0 = ci;
                    break;
                }
            }
        }
    }
    if (!emittedBasePlot) {
        noteUnreproduced(pyTr(
                "base plot of layer 1 could not be reconstructed; emitting an empty graph"));
        lines << QStringLiteral("g = app.plot_function('0', x_min=0.0, x_max=1.0, graph_name=%1)")
                         .arg(pyEscapeStr(ml->name()));
        lines << QStringLiteral("g.remove_curve(0)");
    }

    bool wantStackedHistSquareFrame = false;
    if (preCreatedPrimaryLayers.size() >= 2) {
        bool allSquarePanels =
                (ml->keepAspectRatio() && std::abs(ml->targetAspectRatio() - 1.0) <= 0.05);
        if (!allSquarePanels) {
            allSquarePanels = true;
            for (int pLi : preCreatedPrimaryLayers) {
                Graph *pLg = (pLi >= 0 && pLi < layers.size()) ? layers[pLi] : nullptr;
                Plot *pPlt = pLg ? pLg->plotWidget() : nullptr;
                if (!pPlt || !pPlt->plotLayout()) {
                    allSquarePanels = false;
                    break;
                }
                pPlt->updateLayout();
                const QRect cr = pPlt->plotLayout()->canvasRect();
                if (cr.width() < 20 || cr.height() < 20
                    || std::abs(cr.width() - cr.height()) > 4) {
                    allSquarePanels = false;
                    break;
                }
            }
        }
        wantStackedHistSquareFrame = allSquarePanels;
    }

    // Always: a new graph takes the page of the last one, and merged graphs make their own.
    const QColor pageBg = ml->pageBackgroundColor();
    const bool hasPageBg = pageBg.isValid() && pageBg.alpha() > 0;
    const QSizeF pageSize = ml->currentPageSize();
    const QString pageSizeLine =
            QStringLiteral("g.set_page_size(%1, %2, unit=%3, dpi=%4, page_view=%5%6)")
                    .arg(pyFormatNum(pageSize.width()), pyFormatNum(pageSize.height()),
                         pyEscapeStr(pageUnitToString(ml->pageUnit())))
                    .arg(ml->pageDpi())
                    .arg(pyBool(ml->pageViewMode()),
                         hasPageBg ? QStringLiteral(", background_color=%1").arg(pyColor(pageBg))
                                   : QString());
    lines << pageSizeLine;
    if (wantStackedHistSquareFrame)
        lines << QStringLiteral("g.apply_square_frame()");

    auto emitInsetLayer = [&](Graph *lg) {
        const int srcIdx = std::max(0, layers.indexOf(ml->insetSourceLayer(lg)));
        const QRectF nr = ml->insetNormGeo(lg);
        const QRectF zr = ml->insetZoomDataRect(lg);
        if (zr.isValid() && zr.width() > 0.0 && zr.height() > 0.0) {
            lines << QStringLiteral(
                             "g.add_inset(source_layer=%1, x_min=%2, x_max=%3, y_min=%4, y_max=%5, rel_x=%6, rel_y=%7, rel_w=%8, rel_h=%9, show_connectors=%10)")
                             .arg(srcIdx)
                             .arg(pyFormatNum(zr.left()), pyFormatNum(zr.right()),
                                  pyFormatNum(zr.top()), pyFormatNum(zr.bottom()),
                                  pyFormatNum(nr.x()), pyFormatNum(nr.y()),
                                  pyFormatNum(nr.width()), pyFormatNum(nr.height()),
                                  pyBool(ml->insetShowConnectors(lg)));
        } else {
            lines << QStringLiteral(
                             "g.add_inset(source_layer=%1, rel_x=%2, rel_y=%3, rel_w=%4, rel_h=%5, show_connectors=%6)")
                             .arg(srcIdx)
                             .arg(pyFormatNum(nr.x()), pyFormatNum(nr.y()),
                                  pyFormatNum(nr.width()), pyFormatNum(nr.height()),
                                  pyBool(ml->insetShowConnectors(lg)));
        }
    };
    // add_inset copies the curves its source layer has at that moment. Trailing insets are
    // therefore made after their source layer is complete (in the per-layer pass below); an inset
    // followed by another layer has to be made here to keep the layer numbers.
    int firstLateInset = layers.size();
    while (firstLateInset > 1 && layers[firstLateInset - 1]
           && ml->isInsetLayer(layers[firstLateInset - 1]))
        --firstLateInset;

    // Create additional layers (primary, linked, inset)
    int nPrimaryLayers = 0;
    for (int li = 0; li < layers.size(); ++li) {
        Graph *lg = layers[li];
        if (!lg)
            continue;
        const bool isInset = ml->isInsetLayer(lg);
        const bool isLinked = (!isInset && lg->linkedParentLayer() != nullptr);
        if (!isInset && !isLinked)
            ++nPrimaryLayers;
        if (li == 0)
            continue;
        if (isLinked) {
            const int pIdx = std::max(0, layers.indexOf(lg->linkedParentLayer()));
            lines << QStringLiteral(
                             "g.add_linked_layer(parent_layer=%1, link_x=%2, link_y=%3, x_formula=%4, y_formula=%5)")
                             .arg(pIdx)
                             .arg(lg->xLinkMode() != 0 ? QStringLiteral("True")
                                                       : QStringLiteral("False"))
                             .arg(lg->yLinkMode() != 0 ? QStringLiteral("True")
                                                       : QStringLiteral("False"))
                             .arg(pyEscapeStr(lg->xLinkExpr()), pyEscapeStr(lg->yLinkExpr()));
        } else if (isInset) {
            if (li < firstLateInset)
                emitInsetLayer(lg);
        } else if (!preCreatedPrimaryLayers.contains(li)) {
            lines << QStringLiteral("g.add_layer()");
        }
    }

    // Panels placed by hand: a script can only leave them where new layers are made (panels on top
    // of each other) or line them up in a grid.
    bool panelsOverlap = false;
    bool panelsOffGrid = false;
    {
        QList<QRect> frames;
        for (Graph *lg : layers) {
            if (!lg || ml->isInsetLayer(lg) || lg->linkedParentLayer() || !lg->plotWidget())
                continue;
            lg->plotWidget()->updateLayout();
            frames << lg->plotWidget()->plotLayout()->canvasRect().translated(lg->pos());
        }
        const int nCols = std::max(1, ml->getCols());
        for (int i = 0; i < frames.size(); ++i) {
            for (int k = 0; k < i; ++k)
                panelsOverlap = panelsOverlap || frames[i].intersects(frames[k]);
            const int row0 = i - i % nCols, col0 = i % nCols; // first panels of the row and column
            if (std::abs(frames[i].top() - frames[row0].top()) > 4
                || std::abs(frames[i].left() - frames[col0].left()) > 4)
                panelsOffGrid = true;
        }
        if (panelsOverlap || panelsOffGrid)
            noteUnreproduced(pyTr("positions of the panels set by hand"));
    }
    // Margins and spacing between the panels (5 px each unless changed)
    QString arrangeExtra;
    if (ml->rowsSpacing() != 5 || ml->colsSpacing() != 5)
        arrangeExtra += QStringLiteral(", row_spacing=%1, col_spacing=%2")
                                .arg(ml->rowsSpacing())
                                .arg(ml->colsSpacing());
    if (ml->leftMargin() != 5 || ml->rightMargin() != 5 || ml->topMargin() != 5
        || ml->bottomMargin() != 5) {
        arrangeExtra += QStringLiteral(
                                ", left_margin=%1, right_margin=%2, top_margin=%3, bottom_margin=%4")
                                .arg(ml->leftMargin())
                                .arg(ml->rightMargin())
                                .arg(ml->topMargin())
                                .arg(ml->bottomMargin());
    }
    bool panelsArranged = false;
    if ((nPrimaryLayers >= 2 && preCreatedPrimaryLayers.size() < nPrimaryLayers && !panelsOverlap)
        || !arrangeExtra.isEmpty()) {
        lines << QStringLiteral("g.arrange_layers(rows=%1, cols=%2, fit=False%3)")
                         .arg(std::max(1, ml->getRows()))
                         .arg(std::max(1, ml->getCols()))
                         .arg(arrangeExtra);
        panelsArranged = true;
    }
    if (ml->hasPanelLabels()) {
        const QString plStr = (ml->panelLabelPlacement() == MultiLayer::PanelInsideTopLeft)
                ? QStringLiteral("inside_top_left")
                : QStringLiteral("outside_top_left");
        const QString plPt = (ml->panelLabelFontPt() > 0)
                ? QStringLiteral(", font_pt=%1").arg(ml->panelLabelFontPt())
                : QString();
        lines << QStringLiteral("g.set_panel_labels(True, placement=%1, pattern=%2%3)")
                         .arg(pyEscapeStr(plStr), pyEscapeStr(ml->panelLabelPattern()), plPt);
    }

    // Style preset: applied once all layers exist, as the base look; the explicit page,
    // axis, curve and legend settings emitted afterwards keep the graph's current values.
    const QString stylePresetId = ml->property("toriAppliedStylePreset").toString().trimmed();
    if (!stylePresetId.isEmpty()) {
        MultiLayer::GraphStylePresetSpec presetSpec;
        if (MultiLayer::findStylePreset(stylePresetId, &presetSpec)) {
            lines << QStringLiteral("g.apply_style_preset(%1)").arg(pyEscapeStr(stylePresetId));
            lines << pageSizeLine;
        } else {
            noteUnreproduced(pyTr("style preset '%1' (not found on this PC)")
                                     .arg(sanitizePyCommentText(stylePresetId)));
        }
    }

    // Detect what the per-layer pass below cannot rebuild.
    for (int li = 0; li < layers.size(); ++li) {
        Graph *lg = layers[li];
        if (!lg)
            continue;
        if (!lg->fitCurvesList().isEmpty())
            noteUnreproduced(pyTr(
                    "fit curve (reproduced as numeric data, but fit conditions and fitted parameters are not reproduced)"));
        if (DataCurve *cmDc = lg->pointColorMapCurve()) {
            Table *ct = cmDc->table();
            const DataCurve::PointColorMap &pm = cmDc->pointColorMap();
            const bool canReproduce = ct && tblVarMap.contains(ct)
                    && ct->colIndex(cmDc->xColumnName()) >= 0
                    && ct->colIndex(cmDc->yColumnName()) >= 0
                    && ct->colIndex(pm.zColumn) >= 0;
            if (!canReproduce)
                noteUnreproduced(pyTr("value-mapped scatter coloring and colorbar"));
        }
        for (int ax = 0; ax < QwtPlot::axisCnt; ++ax) {
            if (lg->hasWeibullProbabilityAxis(ax) || lg->hasCustomTickLabels(ax)) {
                noteUnreproduced(pyTr(
                        "custom or probability tick labels (probability plots fall back to standard ticks)"));
            }
        }
        bool hasStackOffset = false;
        // (these layers are written with the points as they are drawn)
        const bool pointsWritten = invokeGraphIsPolarPlot(lg) || lg->isTernaryPlot();
        for (int ci = 0; ci < lg->curves(); ++ci) {
            QwtPlotCurve *c = lg->curve(ci);
            if (!c)
                continue;
            if (auto *dc = dynamic_cast<DataCurve *>(c)) {
                if (!pointsWritten && dc->table() && !dc->isFullRange())
                    noteUnreproduced(pyTr("row range of a curve (all rows are drawn)"));
                if (dc->numbersInText())
                    noteUnreproduced(pyTr("numbers read from a text column (its rows are drawn as "
                                          "categories)"));
            }
            const int ct = lg->curveType(ci);
            if (ct == Graph::VectXYXY || ct == Graph::VectXYAM)
                noteUnreproduced(pyTr("vector plot arrows (drawn as connected line segments instead)"));
            if (auto *bar = dynamic_cast<QwtBarCurve *>(c)) {
                if (bar->isStacked())
                    noteUnreproduced(pyTr(
                            "stacked bar stacking (bars overlap; recreate with app.plot_stacked_bars)"));
            }
            if (auto *pc = dynamic_cast<PlotCurve *>(c)) {
                if (pc->stackOffsetX() != 0.0 || pc->stackOffsetY() != 0.0 || pc->stackNormalize01())
                    hasStackOffset = true;
            }
            if (li == 0 && ci == firstEmittedCurveOnL0 && c->yAxis() == QwtPlot::yRight)
                noteUnreproduced(pyTr(
                        "first curve assigned to right Y axis (drawn on left Y axis)"));
        }
        if (hasStackOffset)
            noteUnreproduced(pyTr(
                    "stack offset / waterfall curve offsets (re-apply with g.set_stack_offsets)"));
    }

    // Per-layer curves, styles, error bars, axes, reference lines, shaded bands, annotations
    QHash<int, QList<const QwtPlotItem *>> layerReplayItems;
    for (int li = 0; li < layers.size(); ++li) {
        Graph *lg = layers[li];
        Plot *plt = lg ? lg->plotWidget() : nullptr;
        if (!lg || !plt)
            continue;
        const bool isInset = ml->isInsetLayer(lg);
        const bool isNonCartesianLayer = invokeGraphIsPolarPlot(lg) || lg->isTernaryPlot()
                || lg->isPiePlot() || lg->isPoleFigurePlot();
        const QString layerKw =
                (layers.size() > 1) ? QStringLiteral(", layer=%1").arg(li) : QString();

        if (isInset && li >= firstLateInset)
            emitInsetLayer(lg);
        const QwtPlotItem *emittedSpectrogram = (li == 0) ? l0EmittedSpectrogram : nullptr;
        // Non-L0 PoleFigure / Spectrogram / BoxCurve / Violin reproduction
        if (li >= 1 && !isInset) {
            bool layerHandledSpec = false;
            if (lg->isPoleFigurePlot()) {
                layerHandledSpec = emitPoleFigureForLayer(lg, li, false, layerKw);
            }
            if (!layerHandledSpec) {
                if (Spectrogram *sp = firstSpectrogramOn(lg)) {
                    if (sp->matrix() && matVarMap.contains(sp->matrix())) {
                        lines << QStringLiteral(
                                         "app.call('plot.matrix', matrix=%1.name, style=%2, graph=g.name, layer=%3)")
                                         .arg(matVarMap.value(sp->matrix()),
                                              pyEscapeStr(spectrogramStyleStr(sp)))
                                         .arg(li);
                        emitSpectrogramColorbar(sp, layerKw);
                        emittedSpectrogram = sp;
                    }
                }
            }
            // Group any unhandled BoxCurve / Violin curves on this layer by source table.
            for (int ci = 0; ci < lg->curves(); ++ci) {
                if (preHandledLayerCurves.contains(qMakePair(li, ci)))
                    continue;
                auto *bc0 = dynamic_cast<BoxCurve *>(lg->curve(ci));
                Table *ctBox = bc0 ? bc0->table() : nullptr;
                if (!bc0 || !ctBox || !tblVarMap.contains(ctBox))
                    continue;
                const bool wantViolin = bc0->violinMode();
                QStringList qBoxCols;
                for (int cj = ci; cj < lg->curves(); ++cj) {
                    if (preHandledLayerCurves.contains(qMakePair(li, cj)))
                        continue;
                    if (auto *bc = dynamic_cast<BoxCurve *>(lg->curve(cj))) {
                        if (bc->table() == ctBox && bc->violinMode() == wantViolin) {
                            const int yIdx = ctBox->colIndex(bc->yColumnName());
                            if (yIdx >= 0) {
                                qBoxCols << pyEscapeStr(ctBox->colLabel(yIdx));
                                preHandledLayerCurves.insert(qMakePair(li, cj));
                            }
                        }
                    }
                }
                if (!qBoxCols.isEmpty()) {
                    if (wantViolin) {
                        lines << QStringLiteral(
                                         "app.call('plot.violin', graph=g.name, layer=%1, table=%2.name, cols=[%3], show_points=%4)")
                                         .arg(li)
                                         .arg(tblVarMap.value(ctBox),
                                              qBoxCols.join(QStringLiteral(", ")),
                                              bc0->showDataPoints() ? QStringLiteral("True")
                                                                    : QStringLiteral("False"));
                    } else {
                        lines << QStringLiteral(
                                         "app.call('plot.box', graph=g.name, layer=%1, table=%2.name, cols=[%3], notched=%4, show_points=%5%6)")
                                         .arg(li)
                                         .arg(tblVarMap.value(ctBox),
                                              qBoxCols.join(QStringLiteral(", ")),
                                              (bc0->boxStyle() == BoxCurve::Notch)
                                                      ? QStringLiteral("True")
                                                      : QStringLiteral("False"),
                                              bc0->showDataPoints() ? QStringLiteral("True")
                                                                    : QStringLiteral("False"),
                                              boxWhiskerExtra(bc0));
                    }
                }
            }
        }

        // Additional curves on this layer
        //
        // The curve numbers of the emitted calls are the indices the curves have in the replayed
        // layer (graph.get_info's index, which the RPCs take): the heatmap made by the base plot
        // is item 0, then the curves the base plot made, then each curve added below followed by
        // the error bands / error bars added for it. replayItems follows that order. (The number
        // used to skip heatmaps and error bars, so on a heatmap layer or after a curve with error
        // bars the replayed script styled another curve or put the error bars on it.)
        QList<const QwtPlotItem *> replayItems;
        if (emittedSpectrogram) {
            replayItems << emittedSpectrogram;
            if (!emittedSpectrogram->isVisible())
                lines << QStringLiteral("g.set_curve_visible(0, False%1)").arg(layerKw);
        }
        auto madeByBasePlot = [&](int layerIdx, int ci) {
            return (layerIdx == 0 && (ci == firstEmittedCurveOnL0 || l0HandledAllCurves))
                    || preHandledLayerCurves.contains(qMakePair(layerIdx, ci));
        };
        // Items add_inset copied from the source layer (curves first, then the error bars whose
        // curve was copied); a copy that has no counterpart on this inset any more is removed.
        QSet<const QwtPlotItem *> clonedItems;
        if (isInset) {
            const int srcIdx = std::max(0, layers.indexOf(ml->insetSourceLayer(lg)));
            Graph *srcG = layers[srcIdx];
            QList<const QwtPlotItem *> clones;
            for (int pass = 0; srcG && pass < 2; ++pass) {
                for (int si = 0; si < srcG->curves(); ++si) {
                    QwtPlotCurve *sc = srcG->curve(si);
                    const int sType = srcG->curveType(si);
                    const bool isErr = (sType == Graph::ErrorBars);
                    if (!sc || isErr != (pass == 1) || sType == Graph::Pie || sType == Graph::Box
                        || (li >= firstLateInset ? !layerReplayItems.value(srcIdx).contains(sc)
                                                 : !madeByBasePlot(srcIdx, si)))
                        continue;
                    const QwtPlotItem *match = nullptr;
                    for (int ci = 0; ci < lg->curves() && !match; ++ci) {
                        QwtPlotCurve *c = lg->curve(ci);
                        if (!c || clonedItems.contains(c)
                            || (lg->curveType(ci) == Graph::ErrorBars) != isErr
                            || c->title().text() != sc->title().text())
                            continue;
                        auto *a = dynamic_cast<DataCurve *>(c);
                        auto *b = dynamic_cast<DataCurve *>(sc);
                        if ((a ? a->xColumnName() : QString()) == (b ? b->xColumnName() : QString()))
                            match = c;
                    }
                    if (match)
                        clonedItems.insert(match);
                    clones << match;
                }
            }
            for (int k = clones.size() - 1; k >= 0; --k) {
                if (!clones[k]) {
                    lines << QStringLiteral("g.remove_curve(%1%2)").arg(k).arg(layerKw);
                    clones.removeAt(k);
                }
            }
            replayItems = clones;
        }
        auto presentBeforeLoop = [&](int ci) {
            return madeByBasePlot(li, ci) || clonedItems.contains(lg->curve(ci));
        };
        for (int ci = 0; !isInset && ci < lg->curves(); ++ci) {
            QwtPlotCurve *c = lg->curve(ci);
            if (c && lg->curveType(ci) != Graph::ErrorBars
                && !dynamic_cast<QwtErrorPlotCurve *>(c) && presentBeforeLoop(ci))
                replayItems << c;
        }
        // Bars side by side: the offsets follow from the number of bars, so they are set last.
        QStringList barSpacingLines;
        {
            for (int ci = 0; ci < lg->curves(); ++ci) {
                QwtPlotCurve *c = lg->curve(ci);
                if (!c || lg->curveType(ci) == Graph::ErrorBars
                    || dynamic_cast<QwtErrorPlotCurve *>(c) != nullptr) {
                    continue;
                }
                auto *boxC = dynamic_cast<BoxCurve *>(c);
                auto *barC = dynamic_cast<QwtBarCurve *>(c); // histograms as well
                auto *dc = dynamic_cast<DataCurve *>(c);
                auto *fc = dynamic_cast<FunctionCurve *>(c);
                auto *pc = dynamic_cast<PlotCurve *>(c);
                bool curvePresent = presentBeforeLoop(ci);
                const bool addedHere = !curvePresent;
                if (!curvePresent) {
                    if (dc && dc->hasPointColorMap() && emitColorScatterCurve(dc, li, false)) {
                        curvePresent = true;
                    } else if (dc && dc->table() && tblVarMap.contains(dc->table())) {
                        Table *ct = dc->table();
                        const int xIdx = ct->colIndex(dc->xColumnName());
                        const int yIdx = ct->colIndex(dc->yColumnName());
                        if (xIdx >= 0 && yIdx >= 0) {
                            const QString xLbl = ct->colLabel(xIdx);
                            const QString yLbl = ct->colLabel(yIdx);
                            const bool rightY = (c->yAxis() == QwtPlot::yRight);
                            lines << QStringLiteral(
                                             "g.add_curve(%1.name, %2, x_col=%3, style=%4, right_axis=%5%6)")
                                             .arg(tblVarMap.value(ct), pyEscapeStr(yLbl),
                                                  pyEscapeStr(xLbl),
                                                  pyEscapeStr(curveStyleStr(lg, ci)),
                                                  rightY ? QStringLiteral("True")
                                                         : QStringLiteral("False"),
                                                  layerKw);
                            curvePresent = true;
                        }
                    } else if (fc && !fc->formulas().isEmpty()) {
                        const QStringList fList = fc->formulas();
                        const QString tStr = (fc->functionType() == FunctionCurve::Polar)
                                ? QStringLiteral("polar")
                                : ((fc->functionType() == FunctionCurve::Parametric)
                                           ? QStringLiteral("parametric")
                                           : QStringLiteral("normal"));
                        const QString fArg = (fList.size() == 1)
                                ? pyEscapeStr(fList.first())
                                : QStringLiteral("[%1, %2]").arg(pyEscapeStr(fList[0]),
                                                                 pyEscapeStr(fList[1]));
                        const QString vStr = fc->variable().trimmed().isEmpty()
                                ? QStringLiteral("x")
                                : fc->variable().trimmed();
                        lines << QStringLiteral(
                                         "app.call('plot.function', graph=g.name, layer=%1, formula=%2, variable=%3, x_min=%4, x_max=%5, points=%6, type=%7)")
                                         .arg(li)
                                         .arg(fArg, pyEscapeStr(vStr),
                                              pyFormatNum(fc->startRange()),
                                              pyFormatNum(fc->endRange()))
                                         .arg(std::max(2, static_cast<int>(fc->dataSize())))
                                         .arg(pyEscapeStr(tStr));
                        curvePresent = true;
                    }
                }
                if (!curvePresent)
                    continue;
                if (addedHere)
                    replayItems << c;
                // this curve's index in the replayed layer
                const int replayIdx = std::max(0, int(replayItems.indexOf(c)));
                if (lg->isPiePlot() || lg->curveType(ci) == Graph::Pie
                    || dynamic_cast<QwtPieCurve *>(c) != nullptr) {
                    const QString pieLabel = lg->curveCustomLabel(ci);
                    lines << QStringLiteral("g.set_curve_style(%1, color=%2, lw=%3, ls=%4%5%6)")
                                     .arg(replayIdx)
                                     .arg(pyColor(c->pen().color()), pyFormatNum(c->pen().widthF()),
                                          pyEscapeStr(penStyleStr(c->pen().style())),
                                          pieLabel.trimmed().isEmpty()
                                                  ? QString()
                                                  : QStringLiteral(", label=%1")
                                                            .arg(pyEscapeStr(pieLabel)),
                                          layerKw);
                    if (!lg->isCurveVisible(ci))
                        lines << QStringLiteral("g.set_curve_visible(%1, False%2)")
                                         .arg(replayIdx)
                                         .arg(layerKw);
                    continue;
                }
                if (lg->hasCurveLabelSpec(ci) && lg->curveLabelSpec(ci).enabled)
                    noteUnreproduced(pyTr("data labels of the points of a curve"));

                const double lw = c->pen().widthF() > 0.0 ? c->pen().widthF()
                                                          : double(std::max(1, c->pen().width()));
                const int skip = pc ? std::max(1, pc->symbolSkip()) : 1;
                QString styleExtra;
                if (c->pen().color().alpha() < 255)
                    styleExtra += QStringLiteral(", alpha=%1")
                                          .arg(QString::number(c->pen().color().alphaF(), 'f', 3));
                if (c->brush().style() != Qt::NoBrush) {
                    styleExtra += QStringLiteral(", fill_area=True, fill_color=%1")
                                          .arg(pyColor(c->brush().color()));
                    if (c->brush().style() != Qt::SolidPattern)
                        noteUnreproduced(pyTr("fill pattern (drawn as a solid fill)"));
                } else if (boxC || barC || lg->curveType(ci) == Graph::Area) {
                    styleExtra += QStringLiteral(", fill_area=False");
                }
                // The user's own label; a function has no column and keeps it as its title.
                const QString ownLabel = fc ? c->title().text() : lg->curveCustomLabel(ci);
                const QString labelExtra = ownLabel.trimmed().isEmpty()
                        ? QString()
                        : QStringLiteral(", label=%1").arg(pyEscapeStr(ownLabel));
                styleExtra += labelExtra;
                if (barC
                    && (barC->offset() != 0 || dynamic_cast<QwtHistogram *>(c) == nullptr)) {
                    barSpacingLines << QStringLiteral(
                                               "g.set_curve_style(%1, bar_gap=%2, bar_offset=%3%4)")
                                               .arg(replayIdx)
                                               .arg(barC->gap())
                                               .arg(barC->offset())
                                               .arg(layerKw);
                }
                if (!boxC && !barC && !(dc && dc->hasPointColorMap())
                    && c->symbol().style() != QwtSymbol::NoSymbol
                    && (c->symbol().pen().color() != c->pen().color()
                        || (!Graph::isSymbolWhiteHollow(c->symbol())
                            && (c->symbol().brush().style() == Qt::NoBrush
                                || c->symbol().brush().color() != c->pen().color()))))
                    noteUnreproduced(pyTr("symbol colors that differ from the line color"));
                if (boxC || barC) {
                    if (c->pen().style() != Qt::SolidLine)
                        styleExtra += QStringLiteral(", ls=%1")
                                              .arg(pyEscapeStr(penStyleStr(c->pen().style())));
                    if (boxC && c->symbol().style() != QwtSymbol::NoSymbol) { // data points, outliers
                        styleExtra += QStringLiteral(", marker=%1, ms=%2, symbol_hollow=%3")
                                              .arg(pyEscapeStr(symStyleStr(c->symbol().style())))
                                              .arg(std::max(1, c->symbol().size().width()))
                                              .arg(pyBool(Graph::isSymbolWhiteHollow(c->symbol())));
                    }
                    lines << QStringLiteral("g.set_curve_style(%1, color=%2, lw=%3%4%5)")
                                     .arg(replayIdx)
                                     .arg(pyEscapeStr(c->pen().color().name(QColor::HexRgb)),
                                          pyFormatNum(lw), styleExtra, layerKw);
                } else if (dc && dc->hasPointColorMap()) {
                    lines << QStringLiteral(
                                     "g.set_curve_style(%1, marker=%2, ms=%3, symbol_skip=%4%5%6)")
                                     .arg(replayIdx)
                                     .arg(pyEscapeStr(symStyleStr(c->symbol().style())))
                                     .arg(std::max(1, c->symbol().size().width()))
                                     .arg(skip)
                                     .arg(labelExtra, layerKw);
                } else {
                    lines << QStringLiteral(
                                     "g.set_curve_style(%1, color=%2, lw=%3, ls=%4, marker=%5, ms=%6, symbol_hollow=%7, symbol_skip=%8%9%10)")
                                     .arg(replayIdx)
                                     .arg(pyEscapeStr(c->pen().color().name(QColor::HexRgb)),
                                          pyFormatNum(lw), pyEscapeStr(penStyleStr(c->pen().style())),
                                          pyEscapeStr(symStyleStr(c->symbol().style())))
                                     .arg(std::max(1, c->symbol().size().width()))
                                     .arg(pyBool(Graph::isSymbolWhiteHollow(c->symbol())))
                                     .arg(skip)
                                     .arg(styleExtra, layerKw);
                }
                if (!lg->isCurveVisible(ci)) {
                    lines << QStringLiteral("g.set_curve_visible(%1, False%2)")
                                     .arg(replayIdx)
                                     .arg(layerKw);
                }
                if (dc) {
                    // Error bands (E11): one symmetric band curve, or a plus-only and a
                    // minus-only band curve together (asymmetric band).
                    QString bandPlus, bandMinus, bandBoth;
                    Table *bandTable = nullptr;
                    int bandAlpha = 64;
                    QList<const QwtPlotItem *> bandItems;
                    for (DataCurve *ebBase : dc->errorBarsList()) {
                        auto *ec = dynamic_cast<QwtErrorPlotCurve *>(ebBase);
                        if (!ec || clonedItems.contains(ec) || !ec->isBand() || !ec->table()
                            || !tblVarMap.contains(ec->table()))
                            continue;
                        const int eIdx = ec->table()->colIndex(ec->yColumnName());
                        if (eIdx < 0)
                            continue;
                        const QString eLbl = ec->table()->colLabel(eIdx);
                        bandTable = ec->table();
                        bandAlpha = ec->bandAlpha();
                        bandItems << ec;
                        if (ec->plusSide() && !ec->minusSide())
                            bandPlus = eLbl;
                        else if (ec->minusSide() && !ec->plusSide())
                            bandMinus = eLbl;
                        else
                            bandBoth = eLbl;
                    }
                    // graph.add_error_band's 'curve' is the curve index, like add_error_bars
                    if (bandTable && dc->table()) {
                        const QString bandTblArg = tblVarMap.value(bandTable);
                        if (!bandBoth.isEmpty()) {
                            lines << QStringLiteral(
                                             "g.add_error_band(%1, %2, table=%3.name, alpha=%4%5)")
                                             .arg(replayIdx)
                                             .arg(pyEscapeStr(bandBoth), bandTblArg)
                                             .arg(bandAlpha)
                                             .arg(layerKw);
                        }
                        if (!bandPlus.isEmpty() || !bandMinus.isEmpty()) {
                            const QString plusLbl = bandPlus.isEmpty() ? bandMinus : bandPlus;
                            const QString minusLbl = bandMinus.isEmpty() ? bandPlus : bandMinus;
                            lines << QStringLiteral(
                                             "g.add_error_band(%1, %2, err_minus=%3, table=%4.name, alpha=%5%6)")
                                             .arg(replayIdx)
                                             .arg(pyEscapeStr(plusLbl), pyEscapeStr(minusLbl),
                                                  bandTblArg)
                                             .arg(bandAlpha)
                                             .arg(layerKw);
                        }
                        replayItems << bandItems;
                    }
                    for (DataCurve *ebBase : dc->errorBarsList()) {
                        if (auto *ec = dynamic_cast<QwtErrorPlotCurve *>(ebBase)) {
                            if (ec->isBand() || clonedItems.contains(ec))
                                continue;
                            if (ec->table() && tblVarMap.contains(ec->table())) {
                                Table *et = ec->table();
                                const int eIdx = et->colIndex(ec->yColumnName());
                                if (eIdx >= 0) {
                                    const QString eLbl = et->colLabel(eIdx);
                                    const QString dir = ec->xErrors() ? QStringLiteral("x")
                                                                      : QStringLiteral("y");
                                    lines << QStringLiteral(
                                                     "g.add_error_bars(%1, curve=%2, table=%3.name, direction=%4, color=%5, width=%6, cap=%7%8)")
                                                     .arg(pyEscapeStr(eLbl))
                                                     .arg(replayIdx)
                                                     .arg(tblVarMap.value(et), pyEscapeStr(dir),
                                                          pyColor(ec->color()))
                                                     .arg(std::max(1, ec->width()))
                                                     .arg(ec->capLength())
                                                     .arg(layerKw);
                                    if (!ec->plusSide() || !ec->minusSide())
                                        noteUnreproduced(pyTr(
                                                "one-sided error bars (drawn on both sides)"));
                                    replayItems << ec;
                                }
                            }
                        }
                    }
                }
            }
        }

        lines << barSpacingLines;
        layerReplayItems.insert(li, replayItems);

        if (lg->canvasFrameWidth() > 0
            || (plt->canvasBackground().alpha() > 0 && plt->canvasBackground() != QColor(Qt::white))
            || (plt->paletteBackgroundColor().alpha() > 0
                && plt->paletteBackgroundColor() != QColor(Qt::white)))
            noteUnreproduced(pyTr("background color or outer frame of the graph"));
        // Fonts: the setters below take a family and a size only.
        auto noteFontStyle = [&](const QFont &f) {
            if (f.bold() || f.italic() || f.underline() || f.strikeOut())
                noteUnreproduced(pyTr("bold, italic or underlined text"));
        };
        if (!plt->title().text().trimmed().isEmpty()) {
            const QColor titleCol = plt->title().color();
            lines << QStringLiteral("g.set_title(%1, font_size=%2%3%4)")
                             .arg(pyEscapeStr(plt->title().text()))
                             .arg(fontPtPy(plt->title().font(), 4.0))
                             .arg(titleCol == QColor(Qt::black)
                                          ? QString()
                                          : QStringLiteral(", color=%1").arg(pyColor(titleCol)))
                             .arg(layerKw);
            noteFontStyle(plt->title().font());
            if (!plt->property("_toriPlotTitleShift").toPointF().isNull())
                noteUnreproduced(pyTr("titles or axes moved by hand"));
            if (plt->title().font().family() != QLatin1String("Arial"))
                noteUnreproduced(pyTr("font family of the graph title (Arial is used)"));
        }

        // Axes & category labels & breaks (skip hidden Cartesian scaffolding on Polar/Ternary/Pie)
        // Pass 1: emit all g.set_axis(...) and g.set_category_labels(...) calls BEFORE Pass 2
        // (g.set_axis_break(...)), so g.set_axis('right', ...) / g.set_axis('top', ...) never
        // clobbers a synced opposite-axis PiecewiseBreakScaleEngine.
        static const int kAxes[4] = { QwtPlot::xBottom, QwtPlot::yLeft, QwtPlot::xTop,
                                      QwtPlot::yRight };
        static const char *const kAxNames[4] = { "x", "y", "top", "right" };
        const QList<int> majTickStyles = plt->getMajorTicksType();
        const QList<int> minTickStyles = plt->getMinorTicksType();
        const QStringList axFormulas = lg->getAxesFormulas();
        bool hasRightCurve = false;
        for (int ci = 0; ci < lg->curves(); ++ci) {
            if (const QwtPlotCurve *c = lg->curve(ci))
                hasRightCurve = hasRightCurve || c->yAxis() == QwtPlot::yRight;
        }
        bool frameWidthEmitted = false;
        for (int ai = 0; !isNonCartesianLayer && ai < 4; ++ai) {
            const int ax = kAxes[ai];
            const bool enabled = plt->axisEnabled(ax);
            const bool isOpposite = (ax == QwtPlot::xTop || ax == QwtPlot::yRight);
            if (!enabled && isOpposite) {
                // a new graph has all four axes
                lines << QStringLiteral("g.set_axis(%1, enabled=False%2%3)")
                                 .arg(pyEscapeStr(QLatin1String(kAxNames[ai])),
                                      lg->isAxisBackboneVisible(ax)
                                              ? QString()
                                              : QStringLiteral(", show_backbone=False"),
                                      layerKw);
                continue;
            }
            const QwtScaleDiv *sdiv = plt->axisScaleDiv(ax);
            if (!sdiv)
                continue;
            const double rawLo = sdiv->lowerBound();
            const double rawHi = sdiv->upperBound();
            const double lo = std::min(rawLo, rawHi);
            const double hi = std::max(rawLo, rawHi);
            if (!std::isfinite(hi - lo) || hi <= lo)
                continue;
            const Graph::AxisBreakSpec brk = lg->axisBreak(ax);
            const bool isLog = brk.enabled
                    ? (brk.log10Before && brk.log10After)
                    : (dynamic_cast<const QwtLog10ScaleEngine *>(plt->axisScaleEngine(ax)) != nullptr);
            const bool inv = (rawLo > rawHi);
            const QStringList cats = invokeGraphCategoryLabels(lg, ax);
            QString axArgs = QStringLiteral("min=%1, max=%2, scale=%3, enabled=%4")
                                     .arg(pyFormatNum(lo), pyFormatNum(hi),
                                          pyEscapeStr(isLog ? QStringLiteral("log10")
                                                            : QStringLiteral("linear")),
                                          enabled ? QStringLiteral("True")
                                                  : QStringLiteral("False"));
            if (inv)
                axArgs += QStringLiteral(", inverted=True");
            double effStep = lg->axisStep(ax);
            if (effStep <= 0.0 && !isLog && !brk.enabled && cats.isEmpty()
                && !lg->hasWeibullProbabilityAxis(ax)) {
                const QwtValueList majTicks = sdiv->ticks(QwtScaleDiv::MajorTick);
                if (majTicks.size() >= 2) {
                    const double d0 = std::abs(majTicks[1] - majTicks[0]);
                    bool uniform = (d0 > 0.0 && std::isfinite(d0) && (hi - lo) / d0 <= 200.0);
                    for (int ti = 2; uniform && ti < majTicks.size(); ++ti) {
                        const double di = std::abs(majTicks[ti] - majTicks[ti - 1]);
                        if (std::abs(di - d0) > 1e-4 * std::max(1.0, d0))
                            uniform = false;
                    }
                    // The difference carries the rounding error of the ticks (0.0499999998 between
                    // dates): the shortest number within that error. Where the error counts, as
                    // between milliseconds of a time stamp, a given step would leave out the first
                    // or last tick; the automatic one is right there.
                    const double err = 4.0 * std::numeric_limits<double>::epsilon()
                            * std::max(std::abs(lo), std::abs(hi));
                    uniform = uniform && err < 1e-6 * d0;
                    for (int digits = 1; uniform && digits <= 12; ++digits) {
                        effStep = QString::number(d0, 'g', digits).toDouble();
                        if (std::abs(effStep - d0) <= err)
                            break;
                    }
                }
            }
            if (effStep > 0.0)
                axArgs += QStringLiteral(", step=%1").arg(pyFormatNum(effStep));
            const int maxMinor = plt->axisMaxMinor(ax);
            if (maxMinor >= 0 && maxMinor <= 32)
                axArgs += QStringLiteral(", minor_ticks=%1").arg(maxMinor);
            const QString tTxt = lg->axisTitle(ax);
            if (!tTxt.isEmpty() || !isOpposite || hasRightCurve)
                axArgs += QStringLiteral(", title=%1").arg(pyEscapeStr(tTxt));
            const QFont titleFnt = lg->axisTitleFont(ax);
            if (titleFnt.pointSizeF() >= 4.0)
                axArgs += QStringLiteral(", title_font_size=%1").arg(fontPtPy(titleFnt, 4.0));
            const QFont tickFnt = plt->axisFont(ax);
            if (tickFnt.pointSizeF() >= 4.0)
                axArgs += QStringLiteral(", tick_font_size=%1").arg(fontPtPy(tickFnt, 4.0));
            if (titleFnt.family() == tickFnt.family()) {
                if (titleFnt.family() != QLatin1String("Arial"))
                    axArgs += QStringLiteral(", font_family=%1").arg(pyEscapeStr(titleFnt.family()));
            } else {
                noteUnreproduced(pyTr("different fonts for the axis title and the tick labels"));
            }
            if (enabled) {
                noteFontStyle(tickFnt);
                if (!tTxt.isEmpty())
                    noteFontStyle(titleFnt);
            }
            const int tickFmt = plt->axisLabelFormat(ax);
            const int tickPrec = plt->axisLabelPrecision(ax);
            if (tickFmt != 0 || tickPrec != 4) {
                static const char *const kFmtNames[4] = { "auto", "f", "e", "superscript" };
                axArgs += QStringLiteral(", tick_format=%1, precision=%2")
                                  .arg(pyEscapeStr(QLatin1String(kFmtNames[std::clamp(tickFmt, 0, 3)])))
                                  .arg(std::clamp(tickPrec, 0, 15));
            }
            if (lg->tickDivideFactor(ax) != 1.0 || !lg->tickPrefix(ax).isEmpty()
                || !lg->tickSuffix(ax).isEmpty()) {
                axArgs += QStringLiteral(", divide_by=%1, prefix=%2, suffix=%3")
                                  .arg(pyFormatNum(lg->tickDivideFactor(ax)),
                                       pyEscapeStr(lg->tickPrefix(ax)),
                                       pyEscapeStr(lg->tickSuffix(ax)));
            }
            if (enabled && plt->axisWidget(ax)
                && (!plt->axisWidget(ax)->property("_toriAxisTitleShift").toPointF().isNull()
                    || plt->axisWidget(ax)->property("_toriAxisNormalShift").toDouble() != 0.0
                    || plt->axisWidget(ax)->property("_toriAxisParallelShift").toDouble() != 0.0))
                noteUnreproduced(pyTr("titles or axes moved by hand"));
            if (!axFormulas.value(ax).trimmed().isEmpty())
                noteUnreproduced(pyTr("formula of the tick labels"));
            if (enabled && (isOpposite || !lg->hasTickLabelsOnAxis(ax)))
                axArgs += QStringLiteral(", show_labels=%1")
                                  .arg(pyBool(lg->hasTickLabelsOnAxis(ax)));
            const int majStyle = majTickStyles.value(ax, int(ScaleDraw::Out));
            if (majStyle == int(ScaleDraw::None)) {
                axArgs += QStringLiteral(", show_ticks=False");
            } else {
                axArgs += QStringLiteral(", ticks_inward=%1")
                                  .arg(majStyle == int(ScaleDraw::In) ? QStringLiteral("True")
                                                                      : QStringLiteral("False"));
            }
            // Categories and colour scales (that of a hidden map too) have no minor ticks here.
            Spectrogram *axisMap = firstSpectrogramOn(lg);
            bool colorAxis = lg->hasColorScaleOnAxis(ax)
                    || (axisMap && axisMap->colorScaleAxis() == ax);
            for (int ci = 0; ax == QwtPlot::yRight && !colorAxis && ci < lg->curves(); ++ci) {
                const auto *dc = dynamic_cast<DataCurve *>(lg->curve(ci));
                colorAxis = dc && dc->hasPointColorMap();
            }
            if (enabled && cats.isEmpty() && !colorAxis
                && (majStyle == int(ScaleDraw::Both)
                    || minTickStyles.value(ax, majStyle) != majStyle))
                noteUnreproduced(pyTr("ticks on both sides of an axis, or minor ticks drawn "
                                      "differently from the major ticks"));
            if (lg->labelsRotation(ax) != 0
                || (!cats.isEmpty() && lg->labelAngle(ax) == Graph::LabelAngle::User))
                axArgs += QStringLiteral(", label_rotation=%1").arg(lg->labelsRotation(ax));
            if (!lg->isAxisBackboneVisible(ax) || !stylePresetId.isEmpty())
                axArgs += QStringLiteral(", show_backbone=%1")
                                  .arg(pyBool(lg->isAxisBackboneVisible(ax)));
            const QColor axCol = lg->axisColor(ax);
            const QColor numCol = lg->axisNumbersColor(ax);
            const QColor axTitleCol = lg->axisTitleColor(ax);
            const QColor black(Qt::black);
            if (axCol != black || numCol != black || axTitleCol != black || hasRightCurve
                || !stylePresetId.isEmpty()) {
                axArgs += QStringLiteral(", axis_color=%1").arg(pyColor(axCol));
                if (numCol != axCol)
                    axArgs += QStringLiteral(", numbers_color=%1").arg(pyColor(numCol));
                if (axTitleCol != axCol)
                    axArgs += QStringLiteral(", title_color=%1").arg(pyColor(axTitleCol));
            }
            if (!frameWidthEmitted) { // one width for the whole frame
                frameWidthEmitted = true;
                axArgs += QStringLiteral(", axes_linewidth=%1").arg(plt->axesLinewidth());
                if (lg->hasOwnTicksLinewidth())
                    axArgs += QStringLiteral(", ticks_linewidth=%1").arg(lg->ticksLinewidth());
            }
            // Before set_axis: the labels alone show all categories, whatever range was chosen.
            if (!cats.isEmpty()) {
                QStringList qCats;
                for (const QString &cs : cats)
                    qCats << pyEscapeStr(cs);
                lines << QStringLiteral("g.set_category_labels([%1], axis=%2%3)")
                                 .arg(qCats.join(QStringLiteral(", ")),
                                      pyEscapeStr(QLatin1String(kAxNames[ai])), layerKw);
            }
            lines << QStringLiteral("g.set_axis(%1, %2%3)")
                             .arg(pyEscapeStr(QLatin1String(kAxNames[ai])), axArgs, layerKw);
        }
        // Pass 2: emit axis breaks AFTER all g.set_axis(...) calls
        for (int ai = 0; !isNonCartesianLayer && ai < 4; ++ai) {
            const int ax = kAxes[ai];
            const Graph::AxisBreakSpec brk = lg->axisBreak(ax);
            if (brk.enabled) {
                lines << QStringLiteral(
                                 "g.set_axis_break(%1, enabled=True, start=%2, end=%3, position_pct=%4, log_before=%5, log_after=%6%7)")
                                 .arg(pyEscapeStr(QLatin1String(kAxNames[ai])),
                                      pyFormatNum(brk.breakFrom), pyFormatNum(brk.breakTo),
                                      pyFormatCalculated(brk.positionPct * 100.0),
                                      brk.log10Before ? QStringLiteral("True")
                                                      : QStringLiteral("False"),
                                      brk.log10After ? QStringLiteral("True")
                                                     : QStringLiteral("False"),
                                      layerKw);
            }
        }

        if (Grid *grid = lg->grid()) {
            const bool major = grid->xEnabled() || grid->yEnabled();
            const bool minor = grid->xMinEnabled() || grid->yMinEnabled();
            const bool zero = grid->xZeroLineEnabled() || grid->yZeroLineEnabled();
            if (!isNonCartesianLayer && (major || minor || zero)) {
                QString gridExtra;
                if (zero)
                    gridExtra += QStringLiteral(", zero_x=%1, zero_y=%2")
                                         .arg(pyBool(grid->xZeroLineEnabled()),
                                              pyBool(grid->yZeroLineEnabled()));
                // graph.set_grid gives the X and Y lines the same pen.
                const Grid newGrid;
                auto penArgs = [&](bool xOn, bool yOn, const QPen &xPen, const QPen &yPen,
                                   const QString &prefix) {
                    if (!xOn && !yOn)
                        return;
                    if (xOn && yOn
                        && (xPen.color() != yPen.color() || xPen.style() != yPen.style()
                            || xPen.widthF() != yPen.widthF()))
                        noteUnreproduced(pyTr("grid lines that look different for X and Y "
                                              "(both are drawn like those of X)"));
                    const QPen &p = xOn ? xPen : yPen;
                    const QPen unset = prefix.isEmpty() ? newGrid.majPenY() : newGrid.minPenY();
                    if (stylePresetId.isEmpty() && p.color() == unset.color()
                        && p.style() == unset.style() && p.widthF() == unset.widthF())
                        return;
                    gridExtra += QStringLiteral(", %1color=%2, %1style=%3")
                                         .arg(prefix, pyColor(p.color()),
                                              pyEscapeStr(penStyleStr(p.style())));
                    // a new grid has hairlines (width 0), which set_grid cannot ask for
                    if (!stylePresetId.isEmpty() || p.widthF() != unset.widthF())
                        gridExtra += QStringLiteral(", %1width=%2")
                                             .arg(prefix, pyFormatNum(p.widthF()));
                };
                penArgs(grid->xEnabled(), grid->yEnabled(), grid->majPenX(), grid->majPenY(),
                        QString());
                penArgs(grid->xMinEnabled(), grid->yMinEnabled(), grid->minPenX(),
                        grid->minPenY(), QStringLiteral("minor_"));
                lines << QStringLiteral(
                                 "g.set_grid(x_major=%1, y_major=%2, x_minor=%3, y_minor=%4%5%6)")
                                 .arg(pyBool(grid->xEnabled()), pyBool(grid->yEnabled()),
                                      pyBool(grid->xMinEnabled()), pyBool(grid->yMinEnabled()),
                                      gridExtra, layerKw);
            }
        }

        // Reference lines
        for (const Graph::ReferenceLineSpec &rs : lg->referenceLines()) {
            if (!rs.visible)
                continue;
            const QString orient = (rs.orientation == 1) ? QStringLiteral("vertical")
                                                         : QStringLiteral("horizontal");
            QString refExtra;
            if (!rs.statMode.isEmpty())
                refExtra += QStringLiteral(", stat_mode=%1").arg(pyEscapeStr(rs.statMode));
            if (rs.fillToAxis)
                refExtra += QStringLiteral(", fill_to_axis=True, fill_color=%1")
                                    // always with its alpha: without one the fill is translucent
                                    .arg(pyEscapeStr(rs.fillColor.name(QColor::HexArgb)));
            lines << QStringLiteral(
                             "g.add_reference_line(orientation=%1, value=%2, label=%3, color=%4, width=%5, style=%6%7%8)")
                             .arg(pyEscapeStr(orient), pyFormatNum(rs.value),
                                  pyEscapeStr(rs.label), pyColor(rs.color),
                                  pyFormatNum(rs.width), pyEscapeStr(penStyleStr(rs.style)),
                                  refExtra, layerKw);
        }

        // Shaded bands (parsed cleanly from Graph::saveToString line-anchored <ToriRefLine kind="band">)
        {
            const QString savedG = lg->saveToString();
            for (const QString &rawLn : savedG.split(QLatin1Char('\n'))) {
                const QString ln = rawLn.trimmed();
                if (!ln.startsWith(QStringLiteral("<ToriRefLine"))
                    || !ln.contains(QStringLiteral("kind=\"band\""))) {
                    continue;
                }
                const QMap<QString, QString> am = parseXmlTagAttrs(ln);
                if (am.value(QStringLiteral("kind")) != QStringLiteral("band"))
                    continue;
                if (am.value(QStringLiteral("horizontal")).toInt() != 0) {
                    noteUnreproduced(pyTr("horizontal shaded band"));
                    continue;
                }
                const QString xCsv = am.value(QStringLiteral("x"));
                const QString y1Csv = am.contains(QStringLiteral("yLow"))
                        ? am.value(QStringLiteral("yLow"))
                        : am.value(QStringLiteral("y1"));
                const QString y2Csv = am.contains(QStringLiteral("yHigh"))
                        ? am.value(QStringLiteral("yHigh"))
                        : am.value(QStringLiteral("y2"));
                auto sanitizeBandNumCsv = [](const QString &rawCsv, QString *outPyList) -> bool {
                    const QStringList parts =
                            rawCsv.split(QLatin1Char(','), Qt::SkipEmptyParts);
                    if (parts.isEmpty())
                        return false;
                    QStringList formatted;
                    formatted.reserve(parts.size());
                    for (const QString &tok : parts) {
                        bool ok = false;
                        const double v = tok.trimmed().toDouble(&ok);
                        if (!ok || !std::isfinite(v))
                            return false;
                        formatted << pyFormatNum(v);
                    }
                    *outPyList = formatted.join(QStringLiteral(", "));
                    return true;
                };
                QString xSafe, y1Safe, y2Safe;
                if (sanitizeBandNumCsv(xCsv, &xSafe) && sanitizeBandNumCsv(y1Csv, &y1Safe)
                    && sanitizeBandNumCsv(y2Csv, &y2Safe)) {
                    const QColor bc(am.value(QStringLiteral("color")));
                    lines << QStringLiteral(
                                     "g.add_shaded_band([%1], [%2], [%3], color=%4, alpha=%5, label=%6%7)")
                                     .arg(xSafe, y1Safe, y2Safe,
                                          pyEscapeStr(bc.isValid() ? bc.name(QColor::HexRgb)
                                                                   : QStringLiteral("#4C78A8")))
                                     .arg(bc.isValid() ? bc.alpha() : 55)
                                     .arg(pyEscapeStr(am.value(QStringLiteral("title"))), layerKw);
                } else if (!xCsv.isEmpty() || !y1Csv.isEmpty() || !y2Csv.isEmpty()) {
                    noteUnreproduced(pyTr("shaded band numeric data (skipped because of non-numeric entries)"));
                }
            }
        }

        // Legend visibility & styling
        Legend *leg = lg->legend();
        if (!lg->isLegendVisible() && (lg->curves() > 0 || lg->hasLegend())) {
            lines << QStringLiteral("g.set_legend(visible=False%1)").arg(layerKw);
        } else if (leg) {
            const QString legPt = fontPtPy(leg->font(), 6.0);
            QString legExtra;
            if (leg->font().family() != QLatin1String("Arial"))
                legExtra += QStringLiteral(", font_family=%1")
                                    .arg(pyEscapeStr(leg->font().family()));
            noteFontStyle(leg->font());
            const QColor legBg = leg->backgroundColor();
            if (leg->textColor() != QColor(Qt::black)
                || (legBg.alpha() > 0 && legBg != QColor(Qt::white)))
                noteUnreproduced(pyTr("text color or background color of the legend"));
            if (leg->numColumns() > 1)
                legExtra += QStringLiteral(", columns=%1").arg(leg->numColumns());
            if (plt->property("_outsideRightMargin").toInt() > 0) {
                legExtra += QStringLiteral(", position='outside_right'");
            } else if (lg->isPiePlot()) {
                legExtra += QStringLiteral(", position='top_center'");
            } else if (invokeGraphIsPolarPlot(lg)) {
                legExtra += QStringLiteral(", position='top_right'");
            } else if (std::isfinite(leg->xValue()) && std::isfinite(leg->yValue())) {
                legExtra += QStringLiteral(", x=%1, y=%2")
                                    .arg(pyFormatNum(leg->xValue()), pyFormatNum(leg->yValue()));
            }
            // The text as shown, with the curve numbers (\c{n}) of the replayed layer
            QString legText;
            {
                static const QRegularExpression rxCurveRef(
                        QStringLiteral("(\\\\c\\{|%\\()(\\d+)(?=[})])"));
                const QString src = leg->text();
                int done = 0;
                auto it = rxCurveRef.globalMatch(src);
                while (it.hasNext()) {
                    const auto m = it.next();
                    const int ci = m.captured(2).toInt() - 1;
                    const int ri = (ci >= 0 && ci < lg->curves())
                            ? int(replayItems.indexOf(lg->plotItem(ci)))
                            : -1;
                    legText += src.mid(done, m.capturedStart() - done) + m.captured(1)
                            + (ri >= 0 ? QString::number(ri + 1) : m.captured(2));
                    done = m.capturedEnd();
                }
                legText += src.mid(done);
            }
            if (!legText.trimmed().isEmpty())
                legExtra += QStringLiteral(", text=%1").arg(pyEscapeStr(legText));
            const QString legFrame = (leg->frameStyle() <= 1) ? pyBool(leg->frameStyle() == 1)
                                                              : QString::number(leg->frameStyle());
            lines << QStringLiteral("g.set_legend(visible=True, font_size=%1, framed=%2%3%4)")
                             .arg(legPt, legFrame, legExtra, layerKw);
        }

        if (!lg->imageMarkerKeys().isEmpty())
            noteUnreproduced(pyTr("image pasted on the graph"));

        // Text callouts & arrows
        for (int tid : lg->textMarkerKeys()) {
            Legend *tm = lg->textMarker(tid);
            if (!tm || tm == leg || tm->text().trimmed().isEmpty())
                continue;
            double textX = tm->xValue(), textY = tm->yValue();
            QFont textFont = tm->font();
            if (tm->isCellLabel() && lg->plotWidget()) {
                // add_text() places the frame of the text, 9 x 6 px outside it, by its top left.
                const QPoint p = tm->rect().topLeft() - QPoint(9, 6);
                textX = lg->plotWidget()->invTransform(tm->xAxis(), p.x());
                textY = lg->plotWidget()->invTransform(tm->yAxis(), p.y());
                textFont = tm->cellLabelFont();
            } else if (tm->isAnchored() && lg->plotWidget()) {
                const QPoint p = tm->rect().topLeft();
                textX = lg->plotWidget()->invTransform(tm->xAxis(), p.x());
                textY = lg->plotWidget()->invTransform(tm->yAxis(), p.y());
            }
            QString txtExtra;
            const QFont txtFont = textFont;
            if (txtFont.family() != QLatin1String("Arial"))
                txtExtra += QStringLiteral(", font_family=%1").arg(pyEscapeStr(txtFont.family()));
            if (txtFont.bold())
                txtExtra += QStringLiteral(", bold=True");
            if (txtFont.italic() || txtFont.underline() || txtFont.strikeOut())
                noteUnreproduced(pyTr("bold, italic or underlined text"));
            if (tm->backgroundColor().alpha() > 0)
                txtExtra += QStringLiteral(", background_color=%1")
                                    .arg(pyColor(tm->backgroundColor()));
            lines << QStringLiteral(
                             "g.add_text(%1, %2, %3, font_size=%4, color=%5, frame=%6, angle=%7%8%9)")
                             .arg(pyEscapeStr(tm->text()), pyFormatNum(textX),
                                  pyFormatNum(textY))
                             .arg(fontPtPy(textFont, 6.0))
                             .arg(pyColor(tm->textColor()))
                             .arg(tm->frameStyle())
                             .arg(tm->angle())
                             .arg(txtExtra, layerKw);
        }
        for (int aid : lg->lineMarkerKeys()) {
            ArrowMarker *am = lg->arrow(aid);
            if (!am)
                continue;
            const QwtDoublePoint p1 = am->startPointCoord();
            const QwtDoublePoint p2 = am->endPointCoord();
            lines << QStringLiteral(
                             "g.add_arrow(%1, %2, %3, %4, color=%5, width=%6, end_arrow=%7, start_arrow=%8, style=%9, head_length=%10, head_angle=%11, filled=%12%13)")
                             .arg(pyFormatNum(p1.x()), pyFormatNum(p1.y()), pyFormatNum(p2.x()),
                                  pyFormatNum(p2.y()), pyColor(am->color()))
                             .arg(pyFormatNum(am->widthF()))
                             .arg(pyBool(am->hasEndArrow()), pyBool(am->hasStartArrow()),
                                  pyEscapeStr(penStyleStr(am->style())))
                             .arg(am->headLength())
                             .arg(am->headAngle())
                             .arg(pyBool(am->filledArrowHead()), layerKw);
        }
    }
    if (wantStackedHistSquareFrame)
        lines << QStringLiteral("g.apply_square_frame()");
    if (!ml->keepAspectRatio() || std::abs(ml->targetAspectRatio() - 1.0) > 1e-9)
        lines << QStringLiteral("g.set_aspect_ratio(%1, %2)")
                         .arg(pyBool(ml->keepAspectRatio()), pyFormatNum(ml->targetAspectRatio()));
    // The panels were lined up without their curves and with other fonts, which may even have
    // enlarged the page: once more with everything in place.
    if (ml->hasFixedFrameSize()) {
        // The size of the frame is a setting of its own, which no page size or preset tells.
        const QSizeF frame = ml->frameSizeMm();
        lines << QStringLiteral("%1, frame_width=%2, frame_height=%3)")
                         .arg(pageSizeLine.left(pageSizeLine.size() - 1),
                              pyFormatNum(frame.width()), pyFormatNum(frame.height()));
    } else if (panelsArranged && !wantStackedHistSquareFrame) {
        lines << pageSizeLine;
    }

    return finishScript();
}

bool dispatchCoreAndGraphMethod(PythonAutomationServer *server, ApplicationWindow *d_app,
                                bool &focusHudFallback, QString &workspaceModeFallback,
                                QString &lastUndoDomain, QString &lastUndoGraph,
                                const QString &method, const QJsonObject &params,
                                QJsonObject &outResult)
{
    if (dispatchAppTableMatrixMethod(server, d_app, focusHudFallback, workspaceModeFallback,
                                     lastUndoDomain, lastUndoGraph, method, params, outResult)) {
        return true;
    }
    if (dispatchPlotAndLayerMethod(d_app, method, params, outResult))
        return true;
    if (dispatchGraphDetailAndExportMethod(d_app, method, params, outResult))
        return true;
    return false;
}

bool dispatchAnalysisAndScienceMethod(ApplicationWindow *d_app, const QString &method,
                                      const QJsonObject &params, QJsonObject &outResult)
{
    if (dispatchAnalysisAndSignalMethod(d_app, method, params, outResult))
        return true;
    if (dispatchCurveMathAndStatsMethod(d_app, method, params, outResult))
        return true;
    return false;
}

} // namespace rpc_internal

// ============================================================================
// PythonAutomationServer — Transports & JSON-RPC 2.0 Framing
// ============================================================================

namespace {

QString generateRandom256BitHexToken()
{
    QByteArray rawBytes;
    rawBytes.reserve(32);
    for (int i = 0; i < 8; ++i) {
        const quint32 v = QRandomGenerator::system()->generate();
        rawBytes.append(static_cast<char>((v >> 24) & 0xFF));
        rawBytes.append(static_cast<char>((v >> 16) & 0xFF));
        rawBytes.append(static_cast<char>((v >> 8) & 0xFF));
        rawBytes.append(static_cast<char>(v & 0xFF));
    }
    return QString::fromLatin1(rawBytes.toHex()).toLower();
}

bool constantTimeTokenEquals(const QString &provided, const QString &expected)
{
    const QByteArray a = provided.toUtf8();
    const QByteArray b = expected.toUtf8();
    if (b.isEmpty())
        return false;
    const int lenA = a.size();
    const int lenB = b.size();
    volatile unsigned int diff = static_cast<unsigned int>(lenA ^ lenB);
    const int n = std::max(lenA, lenB);
    for (int i = 0; i < n; ++i) {
        const unsigned char ca = (i < lenA) ? static_cast<unsigned char>(a.at(i)) : 0u;
        const unsigned char cb = (i < lenB) ? static_cast<unsigned char>(b.at(i)) : 0u;
        diff |= static_cast<unsigned int>(ca ^ cb);
    }
    return diff == 0u;
}

QString rpcTokenDirectoryPath()
{
    QString base = qEnvironmentVariable("LOCALAPPDATA").trimmed();
    if (base.isEmpty())
        base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (base.isEmpty())
        base = QDir::tempPath();
    return QDir(base).filePath(QStringLiteral("ToriGraph/rpc"));
}

#ifndef Q_OS_WIN
// The token directory must be a real directory (not a symlink) owned by us. Another local user
// can pre-create <tmp>/ToriGraph/rpc in the QDir::tempPath() fallback, or the ToriGraph parent
// above it, and would then be able to read or swap the token file, so such a directory is refused.
// The rpc directory itself is created 0700 and tightened to 0700 when it already exists.
bool ensurePrivateRpcTokenDirectory(const QString &rpcDir)
{
    const uid_t me = geteuid();
    const QString parentDir = QFileInfo(rpcDir).absolutePath();
    if (!QDir().mkpath(parentDir))
        return false;
    struct stat pst {};
    if (lstat(QFile::encodeName(parentDir).constData(), &pst) != 0 || !S_ISDIR(pst.st_mode)
        || (pst.st_uid != me && pst.st_uid != 0))
        return false;
    // a world-writable parent without the sticky bit lets anyone rename our rpc dir away
    if ((pst.st_mode & S_IWOTH) && !(pst.st_mode & S_ISVTX))
        return false;
    const QByteArray leaf = QFile::encodeName(rpcDir);
    if (::mkdir(leaf.constData(), S_IRWXU) != 0 && errno != EEXIST)
        return false;
    struct stat st {};
    if (lstat(leaf.constData(), &st) != 0 || !S_ISDIR(st.st_mode) || st.st_uid != me)
        return false;
    if ((st.st_mode & (S_IRWXG | S_IRWXO)) != 0 && ::chmod(leaf.constData(), S_IRWXU) != 0)
        return false;
    return true;
}
#endif

#ifdef Q_OS_WIN
bool lockDownWindowsOwnerOnlyAcl(const QString &targetPath)
{
    (void)QFile::setPermissions(targetPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    QString userSidClause;
    HANDLE hTok = nullptr;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hTok) && hTok) {
        DWORD needed = 0;
        GetTokenInformation(hTok, TokenUser, nullptr, 0, &needed);
        if (needed > 0) {
            std::vector<BYTE> tokBuf(needed, 0);
            if (GetTokenInformation(hTok, TokenUser, tokBuf.data(), needed, &needed)) {
                auto *tu = reinterpret_cast<TOKEN_USER *>(tokBuf.data());
                LPWSTR sidStr = nullptr;
                if (tu->User.Sid && ConvertSidToStringSidW(tu->User.Sid, &sidStr) && sidStr) {
                    userSidClause = QStringLiteral("(A;;FA;;;%1)")
                                            .arg(QString::fromWCharArray(sidStr));
                    LocalFree(sidStr);
                }
            }
        }
        CloseHandle(hTok);
    }

    const QString sddl = QStringLiteral("D:P(A;;FA;;;SY)(A;;FA;;;OW)") + userSidClause;
    const std::wstring wSddl = sddl.toStdWString();
    PSECURITY_DESCRIPTOR pSD = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
                wSddl.c_str(), SDDL_REVISION_1, &pSD, nullptr)) {
        // Fallback to strict D:P(A;;FA;;;SY)(A;;FA;;;OW)
        if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
                    L"D:P(A;;FA;;;SY)(A;;FA;;;OW)", SDDL_REVISION_1, &pSD, nullptr)) {
            return false;
        }
    }
    bool ok = false;
    PACL pDacl = nullptr;
    BOOL daclPresent = FALSE;
    BOOL daclDefaulted = FALSE;
    if (GetSecurityDescriptorDacl(pSD, &daclPresent, &pDacl, &daclDefaulted) && daclPresent
        && pDacl) {
        std::wstring wPath = QDir::toNativeSeparators(targetPath).toStdWString();
        const DWORD rc = SetNamedSecurityInfoW(
                wPath.data(), SE_FILE_OBJECT,
                DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, nullptr, nullptr,
                pDacl, nullptr);
        ok = (rc == ERROR_SUCCESS);
    }
    LocalFree(pSD);
    return ok;
}
#endif

} // namespace

PythonAutomationServer::PythonAutomationServer(ApplicationWindow *app, QObject *parent)
    : QObject(parent), d_app(app)
{
    gsl_set_error_handler_off();
}

PythonAutomationServer::~PythonAutomationServer()
{
    stop();
}

void PythonAutomationServer::setTcpAuthToken(const QString &token)
{
    d_tcp_auth_token = token.trimmed();
    if (isTcpListening() && d_tcp_port > 0 && !d_tcp_auth_token.isEmpty())
        writeTcpTokenFile(d_tcp_port);
}

QString PythonAutomationServer::tcpAuthToken() const
{
    return d_tcp_auth_token;
}

void PythonAutomationServer::writeTcpTokenFile(quint16 port)
{
    if (port == 0 || d_tcp_auth_token.isEmpty())
        return;
    const QString rpcDir = rpcTokenDirectoryPath();
#ifdef Q_OS_WIN
    QDir().mkpath(rpcDir);
#else
    if (!ensurePrivateRpcTokenDirectory(rpcDir)) {
        qWarning("ToriGraph RPC: refusing to write the TCP token file into '%s' (not a private "
                 "directory owned by the current user).",
                 qPrintable(QDir::toNativeSeparators(rpcDir)));
        return;
    }
#endif
    const QString filePath =
            QDir(rpcDir).filePath(QStringLiteral("tcp_%1.token").arg(port));
    if (!d_tcp_token_file_path.isEmpty() && d_tcp_token_file_path != filePath)
        removeTcpTokenFile();

#ifdef Q_OS_WIN
    QFile tf(filePath);
    if (!tf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        qWarning("ToriGraph RPC: failed to open TCP token file '%s' for writing: %s",
                 qPrintable(QDir::toNativeSeparators(filePath)), qPrintable(tf.errorString()));
        return;
    }
    if (!lockDownWindowsOwnerOnlyAcl(filePath)) {
        tf.close();
        QFile::remove(filePath);
        qWarning("ToriGraph RPC: failed to lock down ACL on TCP token file '%s'.",
                 qPrintable(QDir::toNativeSeparators(filePath)));
        return;
    }
    const QByteArray tok = d_tcp_auth_token.toUtf8();
    if (tf.write(tok) != tok.size() || !tf.flush()) {
        const QString err = tf.errorString();
        tf.close();
        QFile::remove(filePath);
        qWarning("ToriGraph RPC: failed to write TCP token file '%s': %s",
                 qPrintable(QDir::toNativeSeparators(filePath)), qPrintable(err));
        return;
    }
    tf.close();
    d_tcp_token_file_path = filePath;
#else
    // The file is written to a temporary in the 0700 directory that is made owner-only *before*
    // the token is written, then renamed over the old file (which also replaces, rather than
    // follows, a symlink planted at the target path). The previous code wrote the token with
    // umask permissions (typically 0644) and only tightened them afterwards.
    QSaveFile tf(filePath);
    if (!tf.open(QIODevice::WriteOnly))
        return;
    if (!tf.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)) {
        tf.cancelWriting(); // the temporary file is discarded, the old token file kept
        return;
    }
    const QByteArray tok = d_tcp_auth_token.toUtf8();
    if (tf.write(tok) != tok.size()) {
        tf.cancelWriting(); // the temporary file is discarded, the old token file kept
        return;
    }
    if (tf.flush() && tf.commit())
        d_tcp_token_file_path = filePath;
#endif
}

void PythonAutomationServer::removeTcpTokenFile()
{
    if (!d_tcp_token_file_path.isEmpty()) {
        QFile::remove(d_tcp_token_file_path);
        d_tcp_token_file_path.clear();
    }
}

bool PythonAutomationServer::startTcp(quint16 port, const QHostAddress &bindAddress)
{
    if (d_tcp_server) {
        if (d_tcp_server->isListening()
            && (port == 0 || d_tcp_server->serverPort() == port)
            && d_bind_address == bindAddress) {
            d_tcp_port = d_tcp_server->serverPort();
            if (d_tcp_auth_token.isEmpty())
                d_tcp_auth_token = generateRandom256BitHexToken();
            writeTcpTokenFile(d_tcp_port);
            d_prefer_local_pipe = false;
            return true;
        }
        for (auto it = d_tcp_buffers.begin(); it != d_tcp_buffers.end(); ++it) {
            if (it.key()) {
                it.key()->disconnect(this);
                it.key()->disconnectFromHost();
                if (it.key()->property("_tg_rpc_in_flight_depth").toInt() > 0
                    || it.key()->property("_tg_rpc_in_flight").toBool()) {
                    it.key()->setParent(nullptr);
                    it.key()->setProperty("_tg_rpc_delete_pending", true);
                } else {
                    it.key()->deleteLater();
                }
            }
        }
        d_tcp_buffers.clear();
        d_authed_tcp_sockets.clear();
        removeTcpTokenFile();
        d_tcp_server->close();
        delete d_tcp_server;
        d_tcp_server = nullptr;
        d_tcp_port = 0;
    }

    if (d_tcp_auth_token.isEmpty())
        d_tcp_auth_token = generateRandom256BitHexToken();

    d_tcp_server = new QTcpServer(this);
    connect(d_tcp_server, &QTcpServer::newConnection, this,
            &PythonAutomationServer::onNewTcpConnection);

    if (!d_tcp_server->listen(bindAddress, port)) {
        delete d_tcp_server;
        d_tcp_server = nullptr;
        d_tcp_port = 0;
        return false;
    }

    d_bind_address = bindAddress;
    d_tcp_port = d_tcp_server->serverPort();
    writeTcpTokenFile(d_tcp_port);
    d_prefer_local_pipe = false;
    return true;
}

quint16 PythonAutomationServer::tcpPort() const
{
    return (d_tcp_server && d_tcp_server->isListening()) ? d_tcp_server->serverPort() : d_tcp_port;
}

bool PythonAutomationServer::isTcpListening() const
{
    return d_tcp_server && d_tcp_server->isListening();
}

#ifdef Q_OS_WIN
//! Whether a server already waits for clients on this pipe. QLocalServer::listen() does not say so:
//! Windows lets several servers of one user share a name, and the clients reach the oldest one.
static bool isPipeServed(const QString &name)
{
    const QString prefix = QStringLiteral("\\\\.\\pipe\\");
    const std::wstring path = (name.startsWith(prefix) ? name : prefix + name).toStdWString();
    return WaitNamedPipeW(path.c_str(), 50) != 0;
}
#endif

bool PythonAutomationServer::startLocalPipe(const QString &pipeName)
{
    QString targetName = pipeName.trimmed();
    if (targetName.isEmpty()) {
        targetName = QStringLiteral("torigraph_rpc_%1")
                             .arg(QCoreApplication::applicationPid());
    }

    if (d_local_server) {
        if (d_local_server->isListening() && d_local_pipe_name == targetName) {
            d_prefer_local_pipe = true;
            return true;
        }
        for (auto it = d_local_buffers.begin(); it != d_local_buffers.end(); ++it) {
            if (it.key()) {
                it.key()->disconnect(this);
                it.key()->disconnectFromServer();
                if (it.key()->property("_tg_rpc_in_flight_depth").toInt() > 0
                    || it.key()->property("_tg_rpc_in_flight").toBool()) {
                    it.key()->setParent(nullptr);
                    it.key()->setProperty("_tg_rpc_delete_pending", true);
                } else {
                    it.key()->deleteLater();
                }
            }
        }
        d_local_buffers.clear();
        d_local_server->close();
        delete d_local_server;
        d_local_server = nullptr;
        d_local_pipe_name.clear();
    }

#ifdef Q_OS_WIN
    if (pipeName.trimmed().isEmpty()) { // another window of this process may have the usual name
        const QString usual = targetName;
        for (int n = 2; isPipeServed(targetName); ++n)
            targetName = QStringLiteral("%1_%2").arg(usual).arg(n);
    } else if (isPipeServed(targetName)) {
        return false;
    }
#endif
    QLocalServer::removeServer(targetName);
    d_local_server = new QLocalServer(this);
    d_local_server->setSocketOptions(QLocalServer::UserAccessOption);
    connect(d_local_server, &QLocalServer::newConnection, this,
            &PythonAutomationServer::onNewLocalConnection);

    if (!d_local_server->listen(targetName)) {
        delete d_local_server;
        d_local_server = nullptr;
        return false;
    }

    d_local_pipe_name = targetName;
    d_prefer_local_pipe = true;
    return true;
}

QString PythonAutomationServer::localPipeName() const
{
    return d_local_pipe_name;
}

bool PythonAutomationServer::isLocalPipeListening() const
{
    return d_local_server && d_local_server->isListening();
}

void PythonAutomationServer::stop()
{
    if (d_tcp_server) {
        for (auto it = d_tcp_buffers.begin(); it != d_tcp_buffers.end(); ++it) {
            if (it.key()) {
                it.key()->disconnect(this);
                it.key()->close();
                if (it.key()->property("_tg_rpc_in_flight_depth").toInt() > 0
                    || it.key()->property("_tg_rpc_in_flight").toBool()) {
                    it.key()->setParent(nullptr);
                    it.key()->setProperty("_tg_rpc_delete_pending", true);
                } else {
                    it.key()->deleteLater();
                }
            }
        }
        d_tcp_buffers.clear();
        d_authed_tcp_sockets.clear();
        d_tcp_server->close();
        delete d_tcp_server;
        d_tcp_server = nullptr;
        d_tcp_port = 0;
    }
    removeTcpTokenFile();
    d_tcp_auth_token.clear();

    if (d_local_server) {
        for (auto it = d_local_buffers.begin(); it != d_local_buffers.end(); ++it) {
            if (it.key()) {
                it.key()->disconnect(this);
                it.key()->close();
                if (it.key()->property("_tg_rpc_in_flight_depth").toInt() > 0
                    || it.key()->property("_tg_rpc_in_flight").toBool()) {
                    it.key()->setParent(nullptr);
                    it.key()->setProperty("_tg_rpc_delete_pending", true);
                } else {
                    it.key()->deleteLater();
                }
            }
        }
        d_local_buffers.clear();
        const QString savedName = d_local_pipe_name;
        d_local_server->close();
        delete d_local_server;
        d_local_server = nullptr;
        d_local_pipe_name.clear();
        if (!savedName.isEmpty())
            QLocalServer::removeServer(savedName);
    }
    d_prefer_local_pipe = false;
}

QString PythonAutomationServer::endpointString() const
{
    if (d_prefer_local_pipe && d_local_server && d_local_server->isListening()) {
        return QStringLiteral("pipe://%1").arg(d_local_pipe_name);
    }
    if (d_tcp_server && d_tcp_server->isListening()) {
        QString host = d_bind_address.toString();
        if (host.isEmpty() || d_bind_address == QHostAddress::Any
            || d_bind_address == QHostAddress::AnyIPv4) {
            host = QStringLiteral("127.0.0.1");
        }
        return QStringLiteral("tcp://%1:%2").arg(host).arg(d_tcp_server->serverPort());
    }
    if (d_local_server && d_local_server->isListening()) {
        return QStringLiteral("pipe://%1").arg(d_local_pipe_name);
    }
    return QString();
}

bool PythonAutomationServer::writeEndpointPortFile(const QString &filePath) const
{
    const QString ep = endpointString();
    if (filePath.trimmed().isEmpty() || ep.isEmpty())
        return false;
    QFileInfo fi(filePath);
    if (fi.dir().exists() == false)
        QDir().mkpath(fi.dir().absolutePath());

    QSaveFile sf(filePath);
    if (!sf.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;
    const QByteArray payload = (ep + QStringLiteral("\n")).toUtf8();
    if (sf.write(payload) != payload.size())
        return false;
    return sf.flush() && sf.commit();
}

void PythonAutomationServer::setCustomCommandHook(CustomCommandHook hook)
{
    d_custom_hook = std::move(hook);
}

namespace {
constexpr const char kRpcInFlightDepthProp[] = "_tg_rpc_in_flight_depth";
constexpr const char kRpcInFlightProp[] = "_tg_rpc_in_flight";
constexpr const char kRpcDeletePendingProp[] = "_tg_rpc_delete_pending";
constexpr const char kRpcDrainQueuedProp[] = "_tg_rpc_drain_queued";
constexpr const char kRpcDrainingProp[] = "_tg_rpc_draining";

bool isRpcSocketInFlight(const QObject *sock)
{
    return sock
            && (sock->property(kRpcInFlightDepthProp).toInt() > 0
                || sock->property(kRpcInFlightProp).toBool());
}

void scheduleRpcSocketDeleteLater(QObject *sock)
{
    if (!sock)
        return;
    if (isRpcSocketInFlight(sock)) {
        sock->setProperty(kRpcDeletePendingProp, true);
        return;
    }
    sock->deleteLater();
}

struct ScopedRpcInFlightGuard
{
    QPointer<QObject> s;
    explicit ScopedRpcInFlightGuard(QObject *ptr) : s(ptr)
    {
        if (s) {
            const int depth = s->property(kRpcInFlightDepthProp).toInt() + 1;
            s->setProperty(kRpcInFlightDepthProp, depth);
            s->setProperty(kRpcInFlightProp, true);
        }
    }
    ~ScopedRpcInFlightGuard()
    {
        if (!s)
            return;
        const int depth = qMax(0, s->property(kRpcInFlightDepthProp).toInt() - 1);
        s->setProperty(kRpcInFlightDepthProp, depth);
        if (depth == 0) {
            s->setProperty(kRpcInFlightProp, false);
            if (s->property(kRpcDeletePendingProp).toBool()) {
                s->setProperty(kRpcDeletePendingProp, false);
                s->deleteLater();
            }
        }
    }
};

struct ScopedRpcDrainingGuard
{
    QPointer<QObject> s;
    explicit ScopedRpcDrainingGuard(QObject *ptr) : s(ptr)
    {
        if (s)
            s->setProperty(kRpcDrainingProp, true);
    }
    ~ScopedRpcDrainingGuard()
    {
        if (s)
            s->setProperty(kRpcDrainingProp, false);
    }
};

template <typename SocketT, typename MapT, typename StateT>
bool writeSocketFrameAndFlush(const QPointer<SocketT> &sockGuard, const MapT &buffers,
                              StateT connectedState, QByteArray payload)
{
    if (!sockGuard || !buffers.contains(sockGuard.data())
        || sockGuard->state() != connectedState || !sockGuard->isWritable()) {
        return false;
    }
    if (!payload.endsWith('\n'))
        payload.append('\n');
    const qint64 written = sockGuard->write(payload);
    if (written < 0)
        return false;
    if (!sockGuard || !buffers.contains(sockGuard.data())
        || sockGuard->state() != connectedState) {
        return false;
    }
    sockGuard->flush();
    return !sockGuard.isNull() && buffers.contains(sockGuard.data());
}

template <typename SocketT, typename MapT, typename StateT, typename DisconnectFn>
bool appendIncomingRpcBytes(const QPointer<SocketT> &sockGuard, MapT &buffers,
                            StateT connectedState, const QByteArray &incoming, int maxFrameBytes,
                            DisconnectFn &&disconnectFn)
{
    auto it = buffers.find(sockGuard.data());
    if (it == buffers.end())
        return false;
    if (qint64(it.value().size()) + qint64(incoming.size()) > maxFrameBytes) {
        it.value().clear();
        QJsonObject errObj;
        errObj[QStringLiteral("code")] = -32600;
        errObj[QStringLiteral("message")] =
                QStringLiteral("Invalid Request: JSON-RPC frame exceeds 64 MiB limit.");
        QJsonObject resp;
        resp[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
        resp[QStringLiteral("id")] = QJsonValue::Null;
        resp[QStringLiteral("error")] = errObj;
        writeSocketFrameAndFlush(sockGuard, buffers, connectedState,
                                 QJsonDocument(resp).toJson(QJsonDocument::Compact));
        if (sockGuard && buffers.contains(sockGuard.data())
            && sockGuard->state() == connectedState) {
            disconnectFn(sockGuard.data());
        }
        return false;
    }
    it.value().append(incoming);
    return true;
}

template <typename SocketT, typename MapT, typename ProcessLineFn>
void drainSocketLines(QPointer<PythonAutomationServer> selfGuard, QPointer<SocketT> sockGuard,
                      MapT &buffers, ProcessLineFn &&processLine)
{
    if (!selfGuard || !sockGuard)
        return;
    sockGuard->setProperty(kRpcDrainQueuedProp, false);
    if (!buffers.contains(sockGuard.data()))
        return;
    if (sockGuard->property(kRpcDrainingProp).toBool())
        return;

    // Order matters: inFlightGuard outlives drainingGuard so deferred deleteLater()
    // fires only after both _tg_rpc_draining and _tg_rpc_in_flight_depth unwind.
    ScopedRpcInFlightGuard inFlightGuard(sockGuard.data());
    ScopedRpcDrainingGuard drainingGuard(sockGuard.data());

    while (selfGuard && sockGuard) {
        auto bufIt = buffers.find(sockGuard.data());
        if (bufIt == buffers.end())
            break;
        const int nlPos = bufIt.value().indexOf('\n');
        if (nlPos < 0)
            break;
        QByteArray line = bufIt.value().left(nlPos);
        bufIt.value().remove(0, nlPos + 1);
        if (line.endsWith('\r'))
            line.chop(1);
        if (line.trimmed().isEmpty())
            continue;

        if (!processLine(line))
            break;
    }
}

template <typename SocketT, typename MapT, typename DrainFn>
void scheduleSocketDrain(PythonAutomationServer *server, QPointer<SocketT> &sockGuard,
                         const MapT &buffers, DrainFn &&drainFn)
{
    if (!server || !sockGuard)
        return;
    auto it = buffers.constFind(sockGuard.data());
    if (it == buffers.constEnd() || !it.value().contains('\n'))
        return;
    if (sockGuard->property(kRpcDrainingProp).toBool()
        || sockGuard->property(kRpcDrainQueuedProp).toBool()) {
        return;
    }
    sockGuard->setProperty(kRpcDrainQueuedProp, true);
    QMetaObject::invokeMethod(server, std::forward<DrainFn>(drainFn), Qt::QueuedConnection);
}
} // namespace

void PythonAutomationServer::onNewTcpConnection()
{
    if (!d_tcp_server)
        return;
    while (QTcpSocket *sock = d_tcp_server->nextPendingConnection()) {
        // Connections that have not authenticated are limited in number (and in total), so that
        // another local process cannot hold an unbounded number of sockets and buffers open.
        const int pending = d_tcp_buffers.size() - d_authed_tcp_sockets.size();
        if (d_tcp_buffers.size() >= kMaxTcpConnections || pending >= kMaxTcpPendingAuthConnections) {
            sock->abort();
            sock->deleteLater();
            continue;
        }
        // Before rpc.auth, Qt itself buffers at most two request lines' worth of data.
        sock->setReadBufferSize(2 * qint64(kMaxTcpPreAuthLineBytes));
        d_tcp_buffers.insert(sock, QByteArray());
        connect(sock, &QTcpSocket::readyRead, this, &PythonAutomationServer::onTcpReadyRead);
        connect(sock, &QTcpSocket::disconnected, this, &PythonAutomationServer::onTcpDisconnected);
        connect(sock, &QObject::destroyed, this, [this, sock]() {
            d_tcp_buffers.remove(sock);
            d_authed_tcp_sockets.remove(sock);
        });
        // rpc.auth must arrive within the timeout; the timer dies with the socket.
        QPointer<PythonAutomationServer> selfGuard(this);
        QTimer::singleShot(d_tcp_auth_timeout_ms, sock, [selfGuard, sock]() {
            if (selfGuard && selfGuard->d_tcp_buffers.contains(sock)
                && !selfGuard->d_authed_tcp_sockets.contains(sock)) {
                selfGuard->dropTcpSocket(sock);
            }
        });
    }
}

void PythonAutomationServer::dropTcpSocket(QTcpSocket *sock)
{
    if (!sock)
        return;
    sock->disconnect(this);
    d_tcp_buffers.remove(sock);
    d_authed_tcp_sockets.remove(sock);
    sock->abort();
    if (isRpcSocketInFlight(sock))
        sock->setParent(nullptr);
    scheduleRpcSocketDeleteLater(sock);
}

void PythonAutomationServer::rejectUnauthenticatedTcpLine(QTcpSocket *sock)
{
    QPointer<QTcpSocket> sockGuard(sock);
    if (!sockGuard || !d_tcp_buffers.contains(sockGuard.data()))
        return;
    d_tcp_buffers[sockGuard.data()].clear();
    emit rpcRequestHandled(QStringLiteral("rpc.auth"), false);
    if (!sockGuard || !d_tcp_buffers.contains(sockGuard.data()))
        return;
    QJsonObject errObj;
    errObj[QStringLiteral("code")] = -32600;
    errObj[QStringLiteral("message")] =
            QStringLiteral("Invalid Request: a request line before rpc.auth exceeds %1 KiB.")
                    .arg(kMaxTcpPreAuthLineBytes / 1024);
    QJsonObject resp;
    resp[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    resp[QStringLiteral("id")] = QJsonValue::Null;
    resp[QStringLiteral("error")] = errObj;
    writeSocketFrameAndFlush(sockGuard, d_tcp_buffers, QAbstractSocket::ConnectedState,
                             QJsonDocument(resp).toJson(QJsonDocument::Compact));
    // Stop buffering anything else from this peer: the socket leaves the tables now and is
    // closed once the error reply is out (abort() would discard it).
    if (!sockGuard)
        return;
    sockGuard->disconnect(this);
    d_tcp_buffers.remove(sockGuard.data());
    d_authed_tcp_sockets.remove(sockGuard.data());
    QTcpSocket *s = sockGuard.data();
    connect(s, &QTcpSocket::disconnected, s, [s]() { scheduleRpcSocketDeleteLater(s); });
    if (s->state() == QAbstractSocket::ConnectedState) {
        s->disconnectFromHost();
        // If the peer never reads the reply, do not wait for it for ever.
        QTimer::singleShot(2000, s, [s]() {
            s->abort();
            scheduleRpcSocketDeleteLater(s);
        });
    } else {
        scheduleRpcSocketDeleteLater(s);
    }
}

void PythonAutomationServer::onTcpReadyRead()
{
    static constexpr int kMaxRpcFrameBytes = 64 * 1024 * 1024;
    auto *sock = qobject_cast<QTcpSocket *>(sender());
    if (!sock || !d_tcp_buffers.contains(sock))
        return;

    QPointer<QTcpSocket> sockGuard(sock);
    ScopedRpcInFlightGuard readyReadGuard(sockGuard.data());
    const QByteArray incoming = sockGuard->readAll();
    if (!sockGuard || !d_tcp_buffers.contains(sockGuard.data()))
        return;
    {
        auto it = d_tcp_buffers.find(sockGuard.data());
        if (it == d_tcp_buffers.end())
            return;
        if (!d_authed_tcp_sockets.contains(sockGuard.data())) {
            // Before rpc.auth, total buffered bytes on an unauthenticated socket must never exceed
            // 8 KiB (even across pipelined data after a newline).
            const QByteArray &buf = it.value();
            const qint64 maxPreAuthBytes = std::min<qint64>(kMaxTcpPreAuthLineBytes, 8192);
            if (qint64(buf.size()) + qint64(incoming.size()) > maxPreAuthBytes) {
                rejectUnauthenticatedTcpLine(sockGuard.data());
                return;
            }
        }
        if (!appendIncomingRpcBytes(sockGuard, d_tcp_buffers, QAbstractSocket::ConnectedState,
                                    incoming, kMaxRpcFrameBytes,
                                    [](QTcpSocket *s) { s->disconnectFromHost(); })) {
            return;
        }
    }

    // Decouple synchronous RPC execution (which may pump nested processEvents()) from
    // QIODevice::readyRead so socket objects and Qt I/O stack frames are never live during
    // a mid-call client disconnect.
    QPointer<PythonAutomationServer> selfGuard(this);
    scheduleSocketDrain(this, sockGuard, d_tcp_buffers, [this, selfGuard, sockGuard]() {
        drainSocketLines(selfGuard, sockGuard, d_tcp_buffers, [&](const QByteArray &line) -> bool {
            if (!selfGuard || !sockGuard)
                return false;
            if (!d_authed_tcp_sockets.contains(sockGuard.data())) {
                QJsonParseError authParseErr;
                const QJsonDocument authDoc = QJsonDocument::fromJson(line, &authParseErr);
                QJsonValue idVal = QJsonValue::Null;
                bool authOk = false;
                bool hasId = false;
                QString authMethod;

                if (authParseErr.error == QJsonParseError::NoError && authDoc.isObject()) {
                    const QJsonObject reqObj = authDoc.object();
                    hasId = reqObj.contains(QStringLiteral("id"));
                    if (hasId) {
                        const QJsonValue rawId = reqObj.value(QStringLiteral("id"));
                        if (rawId.isNull() || rawId.isString()
                            || (rawId.isDouble() && !rawId.isBool()
                                && std::isfinite(rawId.toDouble()))) {
                            idVal = rawId.isString()
                                    ? QJsonValue(sanitizeUtf16Surrogates(rawId.toString()))
                                    : rawId;
                        }
                    }
                    authMethod = reqObj.value(QStringLiteral("method")).toString().trimmed();
                    if (authMethod == QStringLiteral("rpc.auth")
                        || authMethod == QStringLiteral("auth")) {
                        const QJsonObject paramsObj =
                                reqObj.value(QStringLiteral("params")).toObject();
                        const QString providedToken =
                                paramsObj.value(QStringLiteral("token")).toString().trimmed();
                        if (constantTimeTokenEquals(providedToken, d_tcp_auth_token))
                            authOk = true;
                    }
                }

                if (!authOk) {
                    if (auto clearIt = d_tcp_buffers.find(sockGuard.data());
                        clearIt != d_tcp_buffers.end()) {
                        clearIt.value().clear();
                    }
                    emit rpcRequestHandled(
                            authMethod.isEmpty() ? QStringLiteral("rpc.auth") : authMethod, false);
                    if (!selfGuard || !sockGuard || !d_tcp_buffers.contains(sockGuard.data()))
                        return false;
                    QJsonObject errObj;
                    errObj[QStringLiteral("code")] = -32001;
                    errObj[QStringLiteral("message")] =
                            QStringLiteral("Unauthorized: rpc.auth required");
                    QJsonObject errResp;
                    errResp[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
                    errResp[QStringLiteral("id")] = idVal;
                    errResp[QStringLiteral("error")] = errObj;
                    writeSocketFrameAndFlush(sockGuard, d_tcp_buffers,
                                             QAbstractSocket::ConnectedState,
                                             QJsonDocument(errResp).toJson(QJsonDocument::Compact));
                    if (selfGuard && sockGuard && d_tcp_buffers.contains(sockGuard.data())
                        && sockGuard->state() == QAbstractSocket::ConnectedState) {
                        sockGuard->disconnectFromHost();
                    }
                    return false;
                }

                d_authed_tcp_sockets.insert(sockGuard.data());
                // Authenticated: lift the pre-auth read buffer cap (frames up to 64 MiB again).
                sockGuard->setReadBufferSize(0);
                emit rpcRequestHandled(authMethod, true);
                if (!selfGuard || !sockGuard)
                    return false;
                if (hasId && d_tcp_buffers.contains(sockGuard.data())) {
                    QJsonObject resObj;
                    resObj[QStringLiteral("ok")] = true;
                    resObj[QStringLiteral("authenticated")] = true;
                    QJsonObject okResp;
                    okResp[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
                    okResp[QStringLiteral("id")] = idVal;
                    okResp[QStringLiteral("result")] = resObj;
                    writeSocketFrameAndFlush(sockGuard, d_tcp_buffers,
                                             QAbstractSocket::ConnectedState,
                                             QJsonDocument(okResp).toJson(QJsonDocument::Compact));
                }
                return true;
            }

            QByteArray resp = handleRpcLine(line);
            if (!selfGuard || !sockGuard)
                return false;
            if (!resp.isEmpty()) {
                writeSocketFrameAndFlush(sockGuard, d_tcp_buffers, QAbstractSocket::ConnectedState,
                                         std::move(resp));
            }
            return true;
        });
    });
}

void PythonAutomationServer::onTcpDisconnected()
{
    auto *sock = qobject_cast<QTcpSocket *>(sender());
    if (!sock)
        return;
    d_tcp_buffers.remove(sock);
    d_authed_tcp_sockets.remove(sock);
    scheduleRpcSocketDeleteLater(sock);
}

void PythonAutomationServer::onNewLocalConnection()
{
    if (!d_local_server)
        return;
    while (QLocalSocket *sock = d_local_server->nextPendingConnection()) {
        d_local_buffers.insert(sock, QByteArray());
        connect(sock, &QLocalSocket::readyRead, this, &PythonAutomationServer::onLocalReadyRead);
        connect(sock, &QLocalSocket::disconnected, this,
                &PythonAutomationServer::onLocalDisconnected);
        connect(sock, &QObject::destroyed, this,
                [this, sock]() { d_local_buffers.remove(sock); });
    }
}

void PythonAutomationServer::onLocalReadyRead()
{
    static constexpr int kMaxRpcFrameBytes = 64 * 1024 * 1024;
    auto *sock = qobject_cast<QLocalSocket *>(sender());
    if (!sock || !d_local_buffers.contains(sock))
        return;

    QPointer<QLocalSocket> sockGuard(sock);
    ScopedRpcInFlightGuard readyReadGuard(sockGuard.data());
    const QByteArray incoming = sockGuard->readAll();
    if (!sockGuard || !d_local_buffers.contains(sockGuard.data()))
        return;
    if (!appendIncomingRpcBytes(sockGuard, d_local_buffers, QLocalSocket::ConnectedState, incoming,
                                kMaxRpcFrameBytes,
                                [](QLocalSocket *s) { s->disconnectFromServer(); })) {
        return;
    }

    QPointer<PythonAutomationServer> selfGuard(this);
    scheduleSocketDrain(this, sockGuard, d_local_buffers, [this, selfGuard, sockGuard]() {
        drainSocketLines(selfGuard, sockGuard, d_local_buffers, [&](const QByteArray &line) -> bool {
            if (!selfGuard || !sockGuard)
                return false;
            QByteArray resp = handleRpcLine(line);
            if (!selfGuard || !sockGuard)
                return false;
            if (!resp.isEmpty()) {
                writeSocketFrameAndFlush(sockGuard, d_local_buffers, QLocalSocket::ConnectedState,
                                         std::move(resp));
            }
            return true;
        });
    });
}

void PythonAutomationServer::onLocalDisconnected()
{
    auto *sock = qobject_cast<QLocalSocket *>(sender());
    if (!sock)
        return;
    d_local_buffers.remove(sock);
    scheduleRpcSocketDeleteLater(sock);
}

QByteArray PythonAutomationServer::handleRpcLine(const QByteArray &line)
{
    static constexpr int kMaxRpcFrameBytes = 64 * 1024 * 1024;
    if (line.size() > kMaxRpcFrameBytes) {
        QJsonObject errObj;
        errObj[QStringLiteral("code")] = -32600;
        errObj[QStringLiteral("message")] =
                QStringLiteral("Invalid Request: JSON-RPC frame exceeds 64 MiB limit.");
        QJsonObject resp;
        resp[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
        resp[QStringLiteral("id")] = QJsonValue::Null;
        resp[QStringLiteral("error")] = errObj;
        return QJsonDocument(resp).toJson(QJsonDocument::Compact) + "\n";
    }
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(line, &parseErr);
    if (parseErr.error != QJsonParseError::NoError) {
        QJsonObject errObj;
        errObj[QStringLiteral("code")] = -32700;
        errObj[QStringLiteral("message")] =
                QStringLiteral("Parse error: %1").arg(parseErr.errorString());

        QJsonObject resp;
        resp[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
        resp[QStringLiteral("id")] = QJsonValue::Null;
        resp[QStringLiteral("error")] = errObj;
        return QJsonDocument(resp).toJson(QJsonDocument::Compact) + "\n";
    }

    if (doc.isArray()) {
        auto makeBatchError = [](const QString &message) -> QByteArray {
            QJsonObject errObj;
            errObj[QStringLiteral("code")] = -32600;
            errObj[QStringLiteral("message")] = message;
            QJsonObject resp;
            resp[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
            resp[QStringLiteral("id")] = QJsonValue::Null;
            resp[QStringLiteral("error")] = errObj;
            return QJsonDocument(resp).toJson(QJsonDocument::Compact) + "\n";
        };
        const QJsonArray reqArr = doc.array();
        if (reqArr.isEmpty()) {
            return makeBatchError(QStringLiteral("Invalid Request: empty batch."));
        }
        static constexpr int kMaxJsonRpcBatchItems = 1000;
        if (reqArr.size() > kMaxJsonRpcBatchItems) {
            return makeBatchError(
                    QStringLiteral("Invalid Request: batch exceeds maximum item count."));
        }
        static constexpr qint64 kMaxBatchResponseBytes = 60LL * 1024 * 1024;
        QPointer<PythonAutomationServer> selfGuard(this);
        QJsonArray respArr;
        qint64 respBytes = 3; // '[', ']', '\n'
        auto makeBatchLimitError = [](const QJsonValue &reqItem,
                                      const QString &message) -> QJsonObject {
            QJsonValue errId = QJsonValue::Null;
            if (reqItem.isObject()) {
                const QJsonObject reqObj = reqItem.toObject();
                if (reqObj.contains(QStringLiteral("id"))) {
                    const QJsonValue candidate = reqObj.value(QStringLiteral("id"));
                    if (candidate.isNull()) {
                        errId = QJsonValue::Null;
                    } else if (candidate.isDouble() && !candidate.isBool()
                               && std::isfinite(candidate.toDouble())) {
                        errId = candidate;
                    } else if (candidate.isString()) {
                        const QString idStr = candidate.toString();
                        if (idStr.size() <= 256)
                            errId = sanitizeUtf16Surrogates(idStr);
                    }
                }
            }
            QJsonObject errObj;
            errObj[QStringLiteral("code")] = -32603;
            errObj[QStringLiteral("message")] = message;
            QJsonObject limitResp;
            limitResp[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
            limitResp[QStringLiteral("id")] = errId;
            limitResp[QStringLiteral("error")] = errObj;
            return limitResp;
        };
        for (const QJsonValue &item : reqArr) {
            if (!selfGuard)
                return QByteArray();
            if (respBytes >= kMaxBatchResponseBytes)
                break;
            QJsonObject r;
            if (!item.isObject()) {
                QJsonObject errObj;
                errObj[QStringLiteral("code")] = -32600;
                errObj[QStringLiteral("message")] = QStringLiteral("Invalid Request");
                r[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
                r[QStringLiteral("id")] = QJsonValue::Null;
                r[QStringLiteral("error")] = errObj;
            } else {
                r = handleRpcRequest(item.toObject());
                if (!selfGuard)
                    return QByteArray();
            }
            if (!r.isEmpty()) {
                const qint64 itemBytes =
                        static_cast<qint64>(QJsonDocument(r).toJson(QJsonDocument::Compact).size())
                        + (respArr.isEmpty() ? 0 : 1);
                if (respBytes + itemBytes > kMaxBatchResponseBytes) {
                    respArr.append(makeBatchLimitError(
                            item,
                            QStringLiteral(
                                    "Internal error: batch response exceeded 60 MiB limit after "
                                    "executing this request; its result was omitted and remaining "
                                    "requests were not executed.")));
                    break;
                }
                respBytes += itemBytes;
                respArr.append(r);
            }
        }
        if (respArr.isEmpty())
            return QByteArray();
        return QJsonDocument(respArr).toJson(QJsonDocument::Compact) + "\n";
    }

    if (!doc.isObject()) {
        QJsonObject errObj;
        errObj[QStringLiteral("code")] = -32600;
        errObj[QStringLiteral("message")] = QStringLiteral("Invalid Request: root must be object.");
        QJsonObject resp;
        resp[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
        resp[QStringLiteral("id")] = QJsonValue::Null;
        resp[QStringLiteral("error")] = errObj;
        return QJsonDocument(resp).toJson(QJsonDocument::Compact) + "\n";
    }

    const QJsonObject resp = handleRpcRequest(doc.object());
    if (resp.isEmpty())
        return QByteArray();
    return QJsonDocument(resp).toJson(QJsonDocument::Compact) + "\n";
}

QJsonObject PythonAutomationServer::handleRpcRequest(const QJsonObject &req)
{
    const bool hasId = req.contains(QStringLiteral("id"));
    QJsonValue idVal = hasId ? req.value(QStringLiteral("id")) : QJsonValue::Null;
    bool validId = true;
    if (hasId) {
        if (idVal.isNull()) {
            validId = true;
        } else if (idVal.isString()) {
            idVal = sanitizeUtf16Surrogates(idVal.toString());
        } else if (idVal.isDouble() && !idVal.isBool() && std::isfinite(idVal.toDouble())) {
            validId = true;
        } else {
            validId = false;
            idVal = QJsonValue::Null;
        }
    }

    auto makeError = [&](int code, const QString &message,
                         const QJsonValue &errData = QJsonValue()) -> QJsonObject {
        QJsonObject errObj;
        errObj[QStringLiteral("code")] = code;
        errObj[QStringLiteral("message")] = message;
        if (!errData.isUndefined() && !errData.isNull())
            errObj[QStringLiteral("data")] = errData;

        QJsonObject resp;
        resp[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
        resp[QStringLiteral("id")] = idVal;
        resp[QStringLiteral("error")] = errObj;
        return resp;
    };

    if (!validId) {
        return makeError(-32600,
                         QStringLiteral("Invalid Request: 'id' must be string, number, or null."));
    }

    if (req.contains(QStringLiteral("jsonrpc"))) {
        const QJsonValue jv = req.value(QStringLiteral("jsonrpc"));
        if (!jv.isString() || jv.toString() != QStringLiteral("2.0")) {
            return makeError(-32600,
                             QStringLiteral("Invalid Request: 'jsonrpc' must be '2.0'."));
        }
    }

    if (!req.value(QStringLiteral("method")).isString()) {
        return makeError(-32600, QStringLiteral("Invalid Request: missing string 'method'."));
    }

    const QString method =
            sanitizeUtf16Surrogates(req.value(QStringLiteral("method")).toString()).trimmed();
    if (method.isEmpty()) {
        return makeError(-32600, QStringLiteral("Invalid Request: empty 'method'."));
    }

    QJsonObject params;
    if (req.contains(QStringLiteral("params")) && !req.value(QStringLiteral("params")).isNull()) {
        const QJsonValue pv = req.value(QStringLiteral("params"));
        if (pv.isObject()) {
            params = sanitizeJsonValueSurrogates(pv).toObject();
        } else {
            return makeError(-32602, QStringLiteral("Invalid params: params must be a JSON object."));
        }
    }

    QPointer<PythonAutomationServer> selfGuard(this);
    try {
        const QJsonObject result = dispatchMethod(method, params);
        if (selfGuard)
            emit selfGuard->rpcRequestHandled(method, true);
        if (!hasId)
            return QJsonObject(); // JSON-RPC 2.0 notification

        QJsonObject resp;
        resp[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
        resp[QStringLiteral("id")] = idVal;
        resp[QStringLiteral("result")] = result;
        return resp;
    } catch (const RpcDispatchException &ex) {
        if (selfGuard)
            emit selfGuard->rpcRequestHandled(method, false);
        if (!hasId)
            return QJsonObject();
        return makeError(ex.code, QString::fromUtf8(ex.what()), ex.data);
    } catch (const std::exception &ex) {
        if (selfGuard)
            emit selfGuard->rpcRequestHandled(method, false);
        if (!hasId)
            return QJsonObject();
        return makeError(-32000, QString::fromUtf8(ex.what()));
    } catch (...) {
        if (selfGuard)
            emit selfGuard->rpcRequestHandled(method, false);
        if (!hasId)
            return QJsonObject();
        return makeError(-32603, QStringLiteral("Internal error during RPC execution."));
    }
}

QString PythonAutomationServer::resolvePythonExecutable(bool *explicitInvalidOut)
{
    if (explicitInvalidOut)
        *explicitInvalidOut = false;

    const QString envPy = qEnvironmentVariable("TORIGRAPH_PYTHON_EXECUTABLE").trimmed();
    if (!envPy.isEmpty()) {
        if (QFileInfo::exists(envPy))
            return envPy;
        const QString foundEnv = QStandardPaths::findExecutable(envPy);
        if (!foundEnv.isEmpty())
            return foundEnv;
        if (explicitInvalidOut)
            *explicitInvalidOut = true;
        return envPy;
    }

    // Search PATH ourselves so that Microsoft Store "WindowsApps" app-execution-alias stubs
    // (python.exe / python3.exe that only open the Store) are skipped. On Windows the "py"
    // launcher (always started with -3, see pythonLauncherPrefixArgs()) is preferred.
    auto findOnPathSkippingStubs = [](const QString &name) -> QString {
        const QStringList dirs =
                qEnvironmentVariable("PATH").split(QDir::listSeparator(), Qt::SkipEmptyParts);
        for (const QString &dir : dirs) {
            const QString hit = QStandardPaths::findExecutable(name, QStringList() << dir);
            if (hit.isEmpty())
                continue;
            if (hit.contains(QStringLiteral("WindowsApps"), Qt::CaseInsensitive)
                && name != QStringLiteral("py"))
                continue;
            // The Python launcher is never in the Scripts folder of an environment: micromamba
            // turns the "py.test" command of pytest into a "py.exe" there that cannot start.
            if (name == QStringLiteral("py")
                && QDir(dir).dirName().compare(QStringLiteral("Scripts"), Qt::CaseInsensitive) == 0)
                continue;
            return hit;
        }
        return QString();
    };

    QStringList order;
#ifdef Q_OS_WIN
    order << QStringLiteral("py") << QStringLiteral("python") << QStringLiteral("python3");
#else
    order << QStringLiteral("python3") << QStringLiteral("python") << QStringLiteral("py");
#endif
    for (const QString &name : order) {
        const QString found = findOnPathSkippingStubs(name);
        if (!found.isEmpty())
            return found;
    }
#ifdef Q_OS_WIN
    {
        const QString winDir = qEnvironmentVariable("WINDIR", QStringLiteral("C:\\Windows"));
        const QString pyLauncher = QDir(winDir).filePath(QStringLiteral("py.exe"));
        if (QFileInfo(pyLauncher).isExecutable())
            return pyLauncher;
    }
#endif
    return QStringLiteral("python");
}

QStringList PythonAutomationServer::pythonLauncherPrefixArgs(const QString &exe)
{
    const QString base = QFileInfo(exe).completeBaseName().toLower();
    if (base == QStringLiteral("py"))
        return QStringList() << QStringLiteral("-3");
    return QStringList();
}

QString PythonAutomationServer::resolvePythonExecutable()
{
    return resolvePythonExecutable(nullptr);
}

QString PythonAutomationServer::resolvePythonSdkDir()
{
    const QString appDir = QCoreApplication::applicationDirPath();
    QStringList candidates;
    candidates << QDir(appDir).filePath(QStringLiteral("python"))
               << QDir(appDir).filePath(QStringLiteral("../python"))
               << QDir(appDir).filePath(QStringLiteral("../../python"))
               << QDir(appDir).filePath(QStringLiteral("../../../python"))
               << QDir::current().filePath(QStringLiteral("python"));

    for (const QString &cand : candidates) {
        QFileInfo fi(QDir(cand).filePath(QStringLiteral("torigraph/__init__.py")));
        if (fi.exists())
            return QFileInfo(cand).canonicalFilePath();
    }
    return QFileInfo(QDir(appDir).filePath(QStringLiteral("python"))).absoluteFilePath();
}

namespace {

QProcess *startPythonScriptProcessImpl(PythonAutomationServer *server, const QString &scriptPath,
                                       const QStringList &extraArgs, QObject *parent,
                                       const QString &workingDir,
                                       const std::function<void(QProcess *)> &beforeStart)
{
    if (!server)
        return nullptr;
    if (!server->isTcpListening() && !server->isLocalPipeListening()) {
        if (!server->startLocalPipe())
            server->startTcp(0, QHostAddress::LocalHost);
    }

    auto *proc = new QProcess(parent ? parent : static_cast<QObject *>(server));
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("TORIGRAPH_RPC_ENDPOINT"), server->endpointString());
    if (server->isTcpListening() && !server->tcpAuthToken().isEmpty())
        env.insert(QStringLiteral("TORIGRAPH_RPC_TOKEN"), server->tcpAuthToken());
    env.insert(QStringLiteral("PYTHONIOENCODING"), QStringLiteral("utf-8"));
    env.insert(QStringLiteral("PYTHONUTF8"), QStringLiteral("1"));

    const QString sdkDir = PythonAutomationServer::resolvePythonSdkDir();
    const QString sep =
#ifdef Q_OS_WIN
            QStringLiteral(";");
#else
            QStringLiteral(":");
#endif
    const QString existingPyPath = env.value(QStringLiteral("PYTHONPATH"));
    const QString newPyPath = existingPyPath.isEmpty()
            ? sdkDir
            : (sdkDir + sep + existingPyPath);
    env.insert(QStringLiteral("PYTHONPATH"), newPyPath);
    proc->setProcessEnvironment(env);

    // The working directory and signal connections must be set before start().
    const QFileInfo wdi(workingDir);
    if (!workingDir.isEmpty() && wdi.isDir()) {
        proc->setWorkingDirectory(wdi.absoluteFilePath());
    } else {
        const QFileInfo sfi(scriptPath);
        if (sfi.exists())
            proc->setWorkingDirectory(sfi.absolutePath());
    }

    if (beforeStart)
        beforeStart(proc);

    const QString pyExe = PythonAutomationServer::resolvePythonExecutable();
    QStringList args = PythonAutomationServer::pythonLauncherPrefixArgs(pyExe);
    args << QStringLiteral("-u") << scriptPath;
    args.append(extraArgs);
    proc->start(pyExe, args);
    return proc;
}

} // namespace

QProcess *PythonAutomationServer::startPythonScriptProcess(const QString &scriptPath,
                                                           const QStringList &extraArgs,
                                                           QObject *parent,
                                                           const QString &workingDir)
{
    return startPythonScriptProcessImpl(
            this, scriptPath, extraArgs, parent, workingDir, [](QProcess *proc) {
                // input() reads what ToriGraph itself was given. Through the pipe that QProcess
                // makes otherwise, it waits for ever.
                bool hasInput = true;
#ifdef Q_OS_WIN
                const HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
                hasInput = in && in != INVALID_HANDLE_VALUE && GetFileType(in) != FILE_TYPE_UNKNOWN;
#endif
                if (hasInput)
                    proc->setInputChannelMode(QProcess::ForwardedInputChannel);
                else
                    proc->setStandardInputFile(QProcess::nullDevice());
            });
}

QStringList PythonAutomationServer::supportedMethods()
{
    QStringList out;
    out.reserve(kApiCatalogCount);
    for (int i = 0; i < kApiCatalogCount; ++i)
        out.append(QString::fromUtf8(kApiCatalogSpecs[i].method));
    return out;
}

//! Whether a request can delete windows, layers or gadgets that exist already.
static bool rpcDeletesExistingObjects(const QString &method, const QJsonObject &params)
{
    static const QSet<QString> always = {
        QStringLiteral("app.new_project"),    QStringLiteral("app.close_window"),
        QStringLiteral("app.undo"),           QStringLiteral("app.redo"),
        QStringLiteral("app.batch"), // a failed batch puts the whole project back
        QStringLiteral("workbook.delete_sheet"), QStringLiteral("graph.remove_layer"),
        QStringLiteral("gadget.attach"),      QStringLiteral("gadget.clear"),
    };
    if (always.contains(method))
        return true;
    if (method == QStringLiteral("app.open_project"))
        return !params.value(QStringLiteral("append")).toBool(false);
    if (method == QStringLiteral("graph.merge_graphs"))
        return params.value(QStringLiteral("close_sources")).toBool(false);
    if (method == QStringLiteral("graph.auto_layout") || method == QStringLiteral("graph.fix_layout"))
        return params.value(QStringLiteral("dry_run")).toBool(false); // rebuilds the layers
    return false;
}

QJsonObject PythonAutomationServer::dispatchMethod(const QString &method,
                                                   const QJsonObject &params)
{
    // Re-entrancy guard: nested event loops (e.g. app.check_updates waiting on the network,
    // modal dialogs opened by a handler) can deliver another socket request while a handler is
    // still running. Executing it would interleave two handlers on the UI thread.
    if (d_rpc_dispatching) {
        throw RpcDispatchException(
                -32003,
                QStringLiteral("Server busy (re-entrant RPC): another RPC request is still being "
                               "processed. Retry after the previous call completes."));
    }
    if (d_app && d_app->isRpcHeld()) {
        throw RpcDispatchException(
                -32003,
                QStringLiteral("Server busy: ToriGraph is sending graphs to PowerPoint. Retry '%1' "
                               "when the export has finished.")
                        .arg(method));
    }
    // A dialog or context menu the user has open waits in the middle of a command that goes on
    // with its window afterwards; so does an import that shows its progress.
    if (rpcDeletesExistingObjects(method, params)) {
        const QWidget *modal = QApplication::activeModalWidget();
        if (modal || qobject_cast<QMenu *>(QApplication::activePopupWidget())) {
            const QString what = modal
                    ? QStringLiteral("the dialog '%1'").arg(modal->windowTitle())
                    : QStringLiteral("a menu");
            throw RpcDispatchException(
                    -32003,
                    QStringLiteral("Server busy: %1 is open in ToriGraph, and '%2' could delete the "
                                   "window it works on. Close it and retry.")
                            .arg(what, method));
        }
        if (d_app && d_app->isProcessingStatusEvents()) {
            throw RpcDispatchException(
                    -32003,
                    QStringLiteral("Server busy: ToriGraph is importing a file. Retry '%1' when the "
                                   "import has finished.")
                            .arg(method));
        }
    }
    QPointer<PythonAutomationServer> selfGuard(this);
    struct ScopedDispatchFlag
    {
        QPointer<PythonAutomationServer> server;
        explicit ScopedDispatchFlag(QPointer<PythonAutomationServer> s) : server(s)
        {
            if (server)
                server->d_rpc_dispatching = true;
        }
        ~ScopedDispatchFlag()
        {
            if (server)
                server->d_rpc_dispatching = false;
        }
    } dispatchFlag(selfGuard);

    struct ScopedCallerInteractiveTracker
    {
        QPointer<PythonAutomationServer> server;
        bool prev;
        ScopedCallerInteractiveTracker(QPointer<PythonAutomationServer> s, bool cur)
            : server(s), prev(s ? s->d_caller_noninteractive : false)
        {
            if (server)
                server->d_caller_noninteractive = cur;
        }
        ~ScopedCallerInteractiveTracker()
        {
            if (server)
                server->d_caller_noninteractive = prev;
        }
    } callerInteractiveGuard(selfGuard, ApplicationWindow::isNonInteractiveContext(d_app));

    // torigraph_noninteractive is application-global; it is only forced to true for the
    // duration of this call and handlers that spin a nested event loop must restore the
    // previous value around it (see RpcInteractiveWindow).
    struct ScopedNonInteractiveGuard
    {
        QCoreApplication *appInstance;
        QVariant prevProp;
        explicit ScopedNonInteractiveGuard(QCoreApplication *qa)
            : appInstance(qa),
              prevProp(qa ? qa->property("torigraph_noninteractive") : QVariant())
        {
            rpcPrevNonInteractiveSlot() = prevProp;
            if (appInstance)
                appInstance->setProperty("torigraph_noninteractive", true);
        }
        ~ScopedNonInteractiveGuard()
        {
            if (appInstance)
                appInstance->setProperty("torigraph_noninteractive", prevProp);
            rpcPrevNonInteractiveSlot() = QVariant();
        }
    } nonInteractiveGuard(QCoreApplication::instance());

    validateParamsAgainstCatalogSchema(method, params);
    const RpcAnswer answer(d_app, method, params);

    if (d_custom_hook) {
        bool handled = false;
        QJsonObject hookedRes = d_custom_hook(method, params, &handled);
        if (handled) {
            answer.complete(hookedRes);
            return hookedRes;
        }
    }

    // Undo routing for app.undo / app.redo without a target: remember which undo stack (one
    // graph's, or the project's shared by tables and matrices) this RPC actually changed. RPCs
    // that change nothing (reads, copy_format, ...) keep the previous target, and graph RPCs do
    // not make their graph the MDI active window, so the active window is not a usable guide.
    // indexChanged is also emitted when a pushed command merges into the previous one.
    // The steps themselves go into a log across all stacks (one entry per Undo step an RPC
    // pushed, oldest first), so that app.undo without a target can go back through the steps in
    // the order they were made, from one stack to another (two graphs edited in turn), and
    // app.redo forward again. Undoing a step (with or without a target) moves its entry to the
    // redo log, redoing moves it back; a new change ends the redo log.
    struct UndoTargetWatch
    {
        QPointer<PythonAutomationServer> server;
        QPointer<ApplicationWindow> app;
        const QString &method;
        QUndoStack *projStack = nullptr;
        QUndoStack *firstStack = nullptr;
        QUndoStack *lastStack = nullptr;
        QPointer<MultiLayer> firstGraph, lastGraph;
        QSet<MultiLayer *> graphsBefore;
        QVector<QMetaObject::Connection> conns;
        QHash<QUndoStack *, int> indexBefore;
        QVector<QPointer<QUndoStack>> moved; // in the order they first moved
        bool succeeded = false;
        bool resetUndoHistory = false;

        UndoTargetWatch(QPointer<PythonAutomationServer> s, ApplicationWindow *a, const QString &m)
            : server(s), app(a), method(m)
        {
            if (!app)
                return;
            projStack = app->project() ? app->project()->undoStack() : nullptr;
            watch(projStack, nullptr);
            for (MyWidget *w : app->windowsList()) {
                if (auto *ml = qobject_cast<MultiLayer *>(w)) {
                    graphsBefore.insert(ml);
                    watch(ml->undoStack(), ml);
                }
            }
        }
        void watch(QUndoStack *us, MultiLayer *ml)
        {
            if (!us)
                return;
            indexBefore.insert(us, us->index());
            QPointer<MultiLayer> mlp(ml);
            conns.append(QObject::connect(us, &QUndoStack::indexChanged, [this, us, mlp](int) {
                if (!firstStack) {
                    firstStack = us;
                    firstGraph = mlp;
                }
                lastStack = us;
                lastGraph = mlp;
                bool seen = false;
                for (const QPointer<QUndoStack> &p : moved)
                    seen = seen || p.data() == us;
                if (!seen)
                    moved.append(QPointer<QUndoStack>(us));
            }));
        }
        // takes the last entry of us out of log (false if there is none)
        static bool takeLast(QList<QPointer<QUndoStack>> &log, QUndoStack *us)
        {
            for (int i = log.size() - 1; i >= 0; --i) {
                if (log.at(i).data() == us) {
                    log.removeAt(i);
                    return true;
                }
            }
            return false;
        }
        static void removeAllEntries(QList<QPointer<QUndoStack>> &log, QUndoStack *us)
        {
            for (int i = log.size() - 1; i >= 0; --i) {
                if (log.at(i).data() == us)
                    log.removeAt(i);
            }
        }
        void updateLogs()
        {
            if (!server)
                return;
            QList<QPointer<QUndoStack>> &undoLog = server->d_undo_log;
            QList<QPointer<QUndoStack>> &redoLog = server->d_redo_log;
            bool &windowChosen = server->d_undo_window_chosen;
            const bool redoCall = method == QStringLiteral("app.redo");
            const bool stepCall = redoCall || method == QStringLiteral("app.undo");
            bool newChange = false;
            for (const QPointer<QUndoStack> &p : moved) {
                QUndoStack *us = p.data();
                if (!us)
                    continue;
                const int delta = us->index() - indexBefore.value(us, us->index());
                if (succeeded && delta == 0 && !stepCall && us->index() > 0) {
                    // a new change merged into the stack's last step (e.g. a column set twice):
                    // that step is now the latest one
                    takeLast(undoLog, us);
                    undoLog.append(QPointer<QUndoStack>(us));
                    newChange = true;
                    continue;
                }
                if (delta < 0) {
                    if (stepCall || us->canRedo()) {
                        for (int k = 0; k < -delta; ++k) { // undone
                            takeLast(undoLog, us);
                            redoLog.append(QPointer<QUndoStack>(us));
                        }
                    } else {
                        // stack was cleared (e.g., reset/rollback), not undone
                        removeAllEntries(undoLog, us);
                        removeAllEntries(redoLog, us);
                    }
                }
                for (int k = 0; k < delta; ++k) { // redone, or a new step
                    // app.undo / app.redo only log the steps they redid (a stack that moved
                    // up as a side effect of refreshing the graphs is not a step of the user's)
                    if (redoCall) {
                        if (takeLast(redoLog, us))
                            undoLog.append(QPointer<QUndoStack>(us));
                    } else if (!stepCall) {
                        newChange = true;
                        undoLog.append(QPointer<QUndoStack>(us));
                    }
                }
            }
            // a graph created by this RPC that already holds Undo steps
            if (app) {
                for (MyWidget *w : app->windowsList()) {
                    auto *nml = qobject_cast<MultiLayer *>(w);
                    if (nml && !graphsBefore.contains(nml) && nml->undoStack()) {
                        for (int k = 0; k < nml->undoStack()->index(); ++k) {
                            undoLog.append(QPointer<QUndoStack>(nml->undoStack()));
                            newChange = true;
                        }
                    }
                }
            }
            if (newChange)
                redoLog.clear();
            // deleted stacks drop out; the log keeps the latest steps
            for (QList<QPointer<QUndoStack>> *log : { &undoLog, &redoLog }) {
                for (int i = log->size() - 1; i >= 0; --i) {
                    if (log->at(i).isNull())
                        log->removeAt(i);
                }
                while (log->size() > 5000)
                    log->removeFirst();
            }
            // app.activate_window chooses its window until the next new change (its own
            // app.undo / app.redo keep it)
            if (method == QStringLiteral("app.activate_window"))
                windowChosen = true;
            else if (succeeded && (!moved.isEmpty() || newChange) && !stepCall)
                windowChosen = false;
        }
        ~UndoTargetWatch()
        {
            for (const QMetaObject::Connection &c : conns)
                QObject::disconnect(c);
            if (!server)
                return;
            QString &domain = server->d_last_undo_domain;
            QString &graphName = server->d_last_undo_graph;
            QList<QPointer<QUndoStack>> &undoLog = server->d_undo_log;
            QList<QPointer<QUndoStack>> &redoLog = server->d_redo_log;
            bool &windowChosen = server->d_undo_window_chosen;
            if (resetUndoHistory) {
                domain.clear();
                graphName.clear();
                undoLog.clear();
                redoLog.clear();
                windowChosen = false;
                return;
            }
            if (!succeeded) {
                // Failed/rolled-back RPC before mutating undo stacks must not corrupt tracking;
                // if a partial rollback cleared stacks, updateLogs() drops cleared stacks cleanly.
                if (!moved.isEmpty())
                    updateLogs();
                return;
            }
            updateLogs();
            // app.undo / app.redo: the stack they stepped is the first one that moved (refreshing
            // the graphs afterwards must not redirect the next call).
            const bool stepCall =
                    method == QStringLiteral("app.undo") || method == QStringLiteral("app.redo");
            QUndoStack *us = stepCall ? firstStack : lastStack;
            MultiLayer *ml = stepCall ? firstGraph.data() : lastGraph.data();
            if (us && ml) {
                domain = QStringLiteral("graph");
                graphName = ml->name();
                return;
            }
            if (us && us == projStack) {
                domain = QStringLiteral("project");
                return;
            }
            // a graph created by this RPC that already holds an Undo step
            if (!app)
                return;
            for (MyWidget *w : app->windowsList()) {
                auto *nml = qobject_cast<MultiLayer *>(w);
                if (nml && !graphsBefore.contains(nml) && nml->undoStack()
                    && nml->undoStack()->count() > 0) {
                    domain = QStringLiteral("graph");
                    graphName = nml->name();
                }
            }
        }
        UndoTargetWatch(const UndoTargetWatch &) = delete;
        UndoTargetWatch &operator=(const UndoTargetWatch &) = delete;
    } undoTargetWatch(selfGuard, d_app, method);

    auto markWatchCompleted = [&](const QJsonObject &res) {
        for (MyWidget *w : d_app->windowsList()) { // the next call sees the finished layout
            if (auto *ml = qobject_cast<MultiLayer *>(w))
                ml->settleFrames(false);
        }
        const bool batchRolledBack = (method == QStringLiteral("app.batch")
                                      && !res.value(QStringLiteral("ok")).toBool(true)
                                      && res.value(QStringLiteral("rolled_back")).toBool(false));
        undoTargetWatch.succeeded = !batchRolledBack;
        if (method == QStringLiteral("app.new_project")
            || (method == QStringLiteral("app.open_project")
                && !res.value(QStringLiteral("appended")).toBool(false))
            || (method == QStringLiteral("app.batch")
                && res.value(QStringLiteral("undo_history_cleared")).toBool(false))) {
            undoTargetWatch.resetUndoHistory = true;
        }
    };

    // One request, one Undo step for all it does to the sheets (app.batch: one per command)
    const bool ownUndoStep = method != QStringLiteral("app.undo")
            && method != QStringLiteral("app.redo") && method != QStringLiteral("app.batch");
    const ScopedProjectUndoStep oneStep(ownUndoStep && d_app ? d_app->project() : nullptr);

    QJsonObject result;
    if (dispatchCoreAndGraphMethod(this, d_app, d_focus_hud_fallback, d_workspace_mode_fallback,
                                   d_last_undo_domain, d_last_undo_graph, method, params,
                                   result)) {
        answer.complete(result);
        markWatchCompleted(result);
        return result;
    }
    if (dispatchAnalysisAndScienceMethod(d_app, method, params, result)) {
        answer.complete(result);
        markWatchCompleted(result);
        return result;
    }

    if (dispatchGuiReplayMethod(d_app, method, params, result)) {
        answer.complete(result);
        markWatchCompleted(result);
        return result;
    }

    QJsonObject errData;
    errData[QStringLiteral("available")] = toJsonArray(supportedMethods());
    throw RpcDispatchException(-32601, QStringLiteral("Method not found: %1").arg(method), errData);
}

QString PythonAutomationServer::generatePythonScriptForWindow(ApplicationWindow *app,
                                                              MyWidget *window, bool standalone,
                                                              const QString &embedData)
{
    if (!app)
        return QString();
    MyWidget *target = window;
    if (!target) {
        if (QWidget *actW = app->d_workspace.activeSubWindow())
            target = qobject_cast<MyWidget *>(actW);
        if (!target) {
            for (MyWidget *w : app->windowsList()) {
                if (w && (w->inherits("MultiLayer") || w->inherits("Graph3D")))
                    target = w;
            }
        }
    }
    if (!target)
        return QString();
    return generatePythonScriptInternal(app, target, standalone, embedData, QString(), nullptr,
                                        nullptr);
}


// ============================================================================
// In-App Modeless Python Automation Console (PythonConsoleDialog)
// ============================================================================

QPointer<PythonConsoleDialog> PythonConsoleDialog::s_instance;

PythonConsoleDialog::PythonConsoleDialog(ApplicationWindow *app, PythonAutomationServer *server,
                                         QWidget *parent)
    : QDialog(parent ? parent : reinterpret_cast<QWidget *>(app)), d_app(app), d_server(server)
{
    setObjectName(QStringLiteral("PythonConsoleDialog"));
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
    setWindowModality(Qt::NonModal);
    setAttribute(Qt::WA_DeleteOnClose, false);
    resize(840, 640);

    buildUi();
    retranslateUi();
    refreshEndpointDisplay();
}

PythonConsoleDialog::~PythonConsoleDialog()
{
    stopRunningScript();
    cleanupTempScript();
    delete d_stdout_decoder;
    d_stdout_decoder = nullptr;
    delete d_stderr_decoder;
    d_stderr_decoder = nullptr;
}

void PythonConsoleDialog::resetStreamDecoders()
{
    delete d_stdout_decoder;
    d_stdout_decoder = nullptr;
    delete d_stderr_decoder;
    d_stderr_decoder = nullptr;
    if (QTextCodec *utf8 = QTextCodec::codecForName("UTF-8")) {
        d_stdout_decoder = utf8->makeDecoder(QTextCodec::IgnoreHeader);
        d_stderr_decoder = utf8->makeDecoder(QTextCodec::IgnoreHeader);
    }
}

void PythonConsoleDialog::closeEvent(QCloseEvent *event)
{
    stopRunningScript();
    QDialog::closeEvent(event);
}

void PythonConsoleDialog::reject()
{
    stopRunningScript();
    QDialog::reject();
}

PythonConsoleDialog *PythonConsoleDialog::showDialog(ApplicationWindow *app,
                                                     PythonAutomationServer *server)
{
    if (server && !server->isTcpListening() && !server->isLocalPipeListening()) {
        if (!server->startLocalPipe())
            server->startTcp(0, QHostAddress::LocalHost);
    }

    if (!s_instance) {
        s_instance = new PythonConsoleDialog(app, server, reinterpret_cast<QWidget *>(app));
    } else {
        s_instance->d_app = app;
        s_instance->d_server = server;
        s_instance->retranslateUi();
        s_instance->refreshEndpointDisplay();
    }

    s_instance->show();
    s_instance->raise();
    s_instance->activateWindow();
    return s_instance.data();
}

void PythonConsoleDialog::buildUi()
{
    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(12, 12, 12, 12);
    rootLayout->setSpacing(8);

    QFont monoFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    monoFont.setPointSize(10);

    // Top row: Endpoint + Example Selector
    auto *topRow = new QHBoxLayout();
    topRow->setSpacing(8);

    d_endpoint_label = new QLabel(this);
    d_endpoint_edit = new QLineEdit(this);
    d_endpoint_edit->setReadOnly(true);
    d_endpoint_edit->setFont(monoFont);
    d_endpoint_edit->setMinimumWidth(210);

    d_example_label = new QLabel(this);
    d_example_combo = new QComboBox(this);
    for (int i = 0; i < 7; ++i)
        d_example_combo->addItem(QString());
    d_example_combo->setMinimumWidth(260);

    topRow->addWidget(d_endpoint_label);
    topRow->addWidget(d_endpoint_edit, 1);
    topRow->addSpacing(8);
    topRow->addWidget(d_example_label);
    topRow->addWidget(d_example_combo, 1);
    rootLayout->addLayout(topRow);

    // Button bar
    auto *btnRow = new QHBoxLayout();
    btnRow->setSpacing(6);

    d_run_btn = new QPushButton(this);
    d_run_btn->setDefault(true);
    d_stop_btn = new QPushButton(this);
    d_stop_btn->setEnabled(false);
    d_open_btn = new QPushButton(this);
    d_save_btn = new QPushButton(this);
    d_clear_btn = new QPushButton(this);
    d_close_btn = new QPushButton(this);

    btnRow->addWidget(d_run_btn);
    btnRow->addWidget(d_stop_btn);
    btnRow->addSpacing(8);
    btnRow->addWidget(d_open_btn);
    btnRow->addWidget(d_save_btn);
    btnRow->addWidget(d_clear_btn);
    btnRow->addStretch(1);
    btnRow->addWidget(d_close_btn);
    rootLayout->addLayout(btnRow);

    // Vertical splitter: Editor (top) + Output (bottom)
    auto *splitter = new QSplitter(Qt::Vertical, this);
    splitter->setChildrenCollapsible(false);

    auto *editorPane = new QWidget(splitter);
    auto *editorLayout = new QVBoxLayout(editorPane);
    editorLayout->setContentsMargins(0, 0, 0, 0);
    editorLayout->setSpacing(4);
    d_editor_label = new QLabel(editorPane);
    d_editor = new QPlainTextEdit(editorPane);
    d_editor->setFont(monoFont);
    d_editor->setLineWrapMode(QPlainTextEdit::NoWrap);
#if QT_VERSION >= QT_VERSION_CHECK(5, 10, 0)
    d_editor->setTabStopDistance(32.0);
#endif
    d_editor->setPlainText(exampleScriptCode(1));
    editorLayout->addWidget(d_editor_label);
    editorLayout->addWidget(d_editor, 1);

    auto *outputPane = new QWidget(splitter);
    auto *outputLayout = new QVBoxLayout(outputPane);
    outputLayout->setContentsMargins(0, 0, 0, 0);
    outputLayout->setSpacing(4);
    d_output_label = new QLabel(outputPane);
    d_output = new QPlainTextEdit(outputPane);
    d_output->setReadOnly(true);
    d_output->setFont(monoFont);
    outputLayout->addWidget(d_output_label);
    outputLayout->addWidget(d_output, 1);

    splitter->addWidget(editorPane);
    splitter->addWidget(outputPane);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);
    rootLayout->addWidget(splitter, 1);

    // Connections
    connect(d_run_btn, &QPushButton::clicked, this, &PythonConsoleDialog::runCurrentScript);
    connect(d_stop_btn, &QPushButton::clicked, this, &PythonConsoleDialog::stopRunningScript);
    connect(d_open_btn, &QPushButton::clicked, this, &PythonConsoleDialog::openScriptDialog);
    connect(d_save_btn, &QPushButton::clicked, this, &PythonConsoleDialog::saveScriptDialog);
    connect(d_clear_btn, &QPushButton::clicked, this, &PythonConsoleDialog::clearOutput);
    connect(d_close_btn, &QPushButton::clicked, this, &QDialog::close);
    connect(d_example_combo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            &PythonConsoleDialog::onExampleSelected);

    auto *scReturn = new QShortcut(QKeySequence(Qt::CTRL + Qt::Key_Return), this);
    connect(scReturn, &QShortcut::activated, this, &PythonConsoleDialog::runCurrentScript);
    auto *scEnter = new QShortcut(QKeySequence(Qt::CTRL + Qt::Key_Enter), this);
    connect(scEnter, &QShortcut::activated, this, &PythonConsoleDialog::runCurrentScript);
}

void PythonConsoleDialog::retranslateUi()
{
    setWindowTitle(tr("Python Automation Console"));

    if (d_endpoint_label)
        d_endpoint_label->setText(tr("RPC Endpoint:"));
    if (d_endpoint_edit) {
        d_endpoint_edit->setToolTip(
                tr("Active loopback JSON-RPC 2.0 endpoint used by torigraph.connect()"));
    }
    if (d_example_label)
        d_example_label->setText(tr("Examples:"));

    if (d_example_combo && d_example_combo->count() >= 7) {
        const bool oldBlock = d_example_combo->blockSignals(true);
        d_example_combo->setItemText(0, tr("Select Example Workflow..."));
        d_example_combo->setItemText(1, tr("1. ISIJ 85mm Stress-Strain Plot"));
        d_example_combo->setItemText(2, tr("2. Pseudo-Voigt TDS Peak Deconvolution"));
        d_example_combo->setItemText(3, tr("3. EIS Randles Nyquist Fit"));
        d_example_combo->setItemText(4, tr("4. Weibull 3P Reliability & ANOVA"));
        d_example_combo->setItemText(5, tr("5. 2D Matrix Filter & Heatmap"));
        d_example_combo->setItemText(6, tr("6. Lab Slide (18pt) & PowerPoint Export"));
        d_example_combo->blockSignals(oldBlock);
    }

    if (d_run_btn) {
        d_run_btn->setText(tr("Run (Ctrl+Enter)"));
        d_run_btn->setToolTip(tr("Execute the Python script against this ToriGraph instance"));
    }
    if (d_stop_btn) {
        d_stop_btn->setText(tr("Stop"));
        d_stop_btn->setToolTip(tr("Terminate the currently running Python script"));
    }
    if (d_open_btn)
        d_open_btn->setText(tr("Open .py..."));
    if (d_save_btn)
        d_save_btn->setText(tr("Save .py..."));
    if (d_clear_btn)
        d_clear_btn->setText(tr("Clear Output"));
    if (d_close_btn)
        d_close_btn->setText(tr("Close"));

    if (d_editor_label)
        d_editor_label->setText(tr("Python Script (import torigraph as tg):"));
    if (d_output_label)
        d_output_label->setText(tr("Output (stdout / stderr):"));

    if (d_editor) {
        d_editor->setPlaceholderText(tr(
                "Write Python code using 'import torigraph as tg' and press Ctrl+Enter to run..."));
    }
    if (d_output)
        d_output->setPlaceholderText(tr("Script output will appear here."));

    refreshEndpointDisplay();
}

void PythonConsoleDialog::changeEvent(QEvent *event)
{
    if (event && event->type() == QEvent::LanguageChange)
        retranslateUi();
    QDialog::changeEvent(event);
}

void PythonConsoleDialog::refreshEndpointDisplay()
{
    if (!d_endpoint_edit)
        return;
    if (d_server && !d_server->endpointString().isEmpty())
        d_endpoint_edit->setText(d_server->endpointString());
    else
        d_endpoint_edit->setText(tr("Not listening"));
}

bool PythonConsoleDialog::loadScriptFile(const QString &pyFilePath)
{
    QFile f(pyFilePath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        appendOutput(tr("[Error] Failed to read script file: %1\n").arg(pyFilePath), true);
        return false;
    }
    const QString code = QString::fromUtf8(f.readAll());
    f.close();
    d_current_file_path = QFileInfo(pyFilePath).absoluteFilePath();
    if (d_editor)
        d_editor->setPlainText(code);
    return true;
}

bool PythonConsoleDialog::saveScriptFile(const QString &pyFilePath)
{
    QSaveFile f(pyFilePath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        appendOutput(tr("[Error] Failed to save script file: %1\n").arg(pyFilePath), true);
        return false;
    }
    const QByteArray bytes = d_editor ? d_editor->toPlainText().toUtf8() : QByteArray();
    f.write(bytes);
    if (!f.flush() || !f.commit()) {
        appendOutput(tr("[Error] Failed to save script file: %1\n").arg(pyFilePath), true);
        return false;
    }
    d_current_file_path = QFileInfo(pyFilePath).absoluteFilePath();
    appendOutput(tr("[Saved] %1\n").arg(d_current_file_path), false);
    return true;
}

void PythonConsoleDialog::loadAndRunScriptFile(const QString &pyFilePath)
{
    if (loadScriptFile(pyFilePath))
        runCurrentScript();
}

void PythonConsoleDialog::openScriptDialog()
{
    QPointer<PythonConsoleDialog> selfGuard(this);
    const QString startDir = d_current_file_path.isEmpty()
            ? QDir::homePath()
            : QFileInfo(d_current_file_path).absolutePath();
    const QString chosen = SafeModal::getOpenFileName(
            this, tr("Open Python Automation Script"), startDir,
            tr("Python Scripts (*.py);;All Files (*)"));
    if (!selfGuard || chosen.isEmpty())
        return;
    loadScriptFile(chosen);
}

void PythonConsoleDialog::saveScriptDialog()
{
    QPointer<PythonConsoleDialog> selfGuard(this);
    const QString startPath = d_current_file_path.isEmpty()
            ? QDir(QDir::homePath()).filePath(QStringLiteral("torigraph_script.py"))
            : d_current_file_path;
    const QString chosen = SafeModal::getSaveFileName(
            this, tr("Save Python Automation Script"), startPath,
            tr("Python Scripts (*.py);;All Files (*)"));
    if (!selfGuard || chosen.isEmpty())
        return;
    saveScriptFile(chosen);
}

void PythonConsoleDialog::clearOutput()
{
    if (d_output)
        d_output->clear();
}

void PythonConsoleDialog::runCurrentScript()
{
    if (d_process && d_process->state() != QProcess::NotRunning) {
        appendOutput(tr("[Info] A Python script is already running.\n"), false);
        return;
    }
    if (!d_server) {
        appendOutput(tr("[Error] PythonAutomationServer is not available.\n"), true);
        return;
    }
    if (!d_server->isTcpListening() && !d_server->isLocalPipeListening()) {
        if (!d_server->startLocalPipe() && !d_server->startTcp(0, QHostAddress::LocalHost)) {
            appendOutput(tr("[Error] Failed to start loopback RPC listener.\n"), true);
            return;
        }
    }
    refreshEndpointDisplay();
    cleanupTempScript();

    bool invalidEnvPy = false;
    const QString pyExe = PythonAutomationServer::resolvePythonExecutable(&invalidEnvPy);
    if (invalidEnvPy) {
        appendOutput(
                tr("[Process Error] Failed to start Python interpreter (%1). Set TORIGRAPH_PYTHON_EXECUTABLE if needed.\n")
                        .arg(pyExe),
                true);
        return;
    }

    QTemporaryFile tmp(QDir::temp().filePath(QStringLiteral("torigraph_console_XXXXXX.py")));
    tmp.setAutoRemove(false);
    if (!tmp.open()) {
        appendOutput(tr("[Error] Failed to create temporary Python script file.\n"), true);
        return;
    }
    d_temp_script_path = tmp.fileName();
    const QByteArray scriptBytes = d_editor ? d_editor->toPlainText().toUtf8() : QByteArray();
    if ((!scriptBytes.isEmpty() && tmp.write(scriptBytes) != scriptBytes.size()) || !tmp.flush()) {
        const QString errStr = tmp.errorString();
        tmp.close();
        cleanupTempScript();
        appendOutput(tr("[Error] Failed to write temporary Python script file: %1\n").arg(errStr),
                     true);
        return;
    }
    tmp.close();

    appendOutput(tr("[Running] %1 (Endpoint: %2)\n").arg(pyExe, d_server->endpointString()), false);

    if (d_run_btn)
        d_run_btn->setEnabled(false);
    if (d_stop_btn)
        d_stop_btn->setEnabled(true);

    if (d_process) {
        d_process->disconnect(this);
        d_process->deleteLater();
        d_process = nullptr;
    }

    resetStreamDecoders();
    // Working directory and signal connections must be set before QProcess::start();
    // unsaved scripts fall back to the application's working directory rather than %TEMP%.
    QString scriptDir;
    if (!d_current_file_path.isEmpty() && QFileInfo::exists(d_current_file_path))
        scriptDir = QFileInfo(d_current_file_path).absolutePath();
    else if (d_app && !d_app->workingDir.isEmpty() && QFileInfo(d_app->workingDir).isDir())
        scriptDir = QFileInfo(d_app->workingDir).absoluteFilePath();

    startPythonScriptProcessImpl(
            d_server.data(), d_temp_script_path, QStringList(), this, scriptDir,
            [this](QProcess *proc) {
                d_process = proc;
                proc->setStandardInputFile(QProcess::nullDevice()); // input() ends, not waits
                connect(proc, &QProcess::readyReadStandardOutput, this,
                        &PythonConsoleDialog::onProcessReadyReadStdout);
                connect(proc, &QProcess::readyReadStandardError, this,
                        &PythonConsoleDialog::onProcessReadyReadStderr);
                connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
                        [this](int code, QProcess::ExitStatus st) {
                            onProcessFinished(code, int(st));
                        });
                connect(proc, &QProcess::errorOccurred, this,
                        [this](QProcess::ProcessError err) { onProcessErrorOccurred(int(err)); });
            });
}

void PythonConsoleDialog::stopRunningScript()
{
    if (!d_process || d_process->state() == QProcess::NotRunning)
        return;

    d_process->disconnect(this);
    d_process->kill();
    d_process->waitForFinished(1500);
    d_process->deleteLater();
    d_process = nullptr;

    cleanupTempScript();
    if (d_run_btn)
        d_run_btn->setEnabled(true);
    if (d_stop_btn)
        d_stop_btn->setEnabled(false);
    appendOutput(tr("[Stopped] Python script terminated by user.\n"), true);
}

void PythonConsoleDialog::onExampleSelected(int index)
{
    if (index <= 0)
        return;
    const QString code = exampleScriptCode(index);
    if (!code.isEmpty() && d_editor)
        d_editor->setPlainText(code);
}

void PythonConsoleDialog::onProcessReadyReadStdout()
{
    if (!d_process)
        return;
    const QByteArray raw = d_process->readAllStandardOutput();
    if (!raw.isEmpty()) {
        const QString decoded = d_stdout_decoder ? d_stdout_decoder->toUnicode(raw)
                                                 : QString::fromUtf8(raw);
        appendOutput(decoded, false);
    }
}

void PythonConsoleDialog::onProcessReadyReadStderr()
{
    if (!d_process)
        return;
    const QByteArray raw = d_process->readAllStandardError();
    if (!raw.isEmpty()) {
        const QString decoded = d_stderr_decoder ? d_stderr_decoder->toUnicode(raw)
                                                 : QString::fromUtf8(raw);
        appendOutput(decoded, true);
    }
}

void PythonConsoleDialog::onProcessFinished(int exitCode, int exitStatus)
{
    onProcessReadyReadStdout();
    onProcessReadyReadStderr();
    cleanupTempScript();

    if (d_run_btn)
        d_run_btn->setEnabled(true);
    if (d_stop_btn)
        d_stop_btn->setEnabled(false);

    if (exitStatus == int(QProcess::NormalExit)) {
        appendOutput(tr("[Finished] Exit code: %1\n").arg(exitCode), exitCode != 0);
    } else {
        appendOutput(tr("[Crashed] Python process terminated abnormally (code %1).\n")
                             .arg(exitCode),
                     true);
    }
}

void PythonConsoleDialog::onProcessErrorOccurred(int processError)
{
    if (processError == int(QProcess::FailedToStart)) {
        cleanupTempScript();
        if (d_run_btn)
            d_run_btn->setEnabled(true);
        if (d_stop_btn)
            d_stop_btn->setEnabled(false);
        appendOutput(
                tr("[Process Error] Failed to start Python interpreter (%1). Set TORIGRAPH_PYTHON_EXECUTABLE if needed.\n")
                        .arg(PythonAutomationServer::resolvePythonExecutable()),
                true);
    } else {
        appendOutput(tr("[Process Error] Python process error (code %1).\n").arg(processError),
                     true);
    }
}

void PythonConsoleDialog::appendOutput(const QString &text, bool isError)
{
    if (!d_output || text.isEmpty())
        return;
    d_output->moveCursor(QTextCursor::End);
    QTextCursor cur = d_output->textCursor();
    QTextCharFormat fmt;
    if (isError) {
        // Pick a red that stays readable on both light and dark editor backgrounds.
        const bool darkBase = d_output->palette().base().color().lightness() < 128;
        fmt.setForeground(darkBase ? QColor(255, 120, 120) : QColor(200, 30, 30));
    } else {
        // Explicitly reset so a preceding error run does not bleed its colour.
        fmt.setForeground(d_output->palette().text());
    }
    cur.insertText(text, fmt);
    d_output->setTextCursor(cur);
    d_output->moveCursor(QTextCursor::End);
    if (QScrollBar *sb = d_output->verticalScrollBar())
        sb->setValue(sb->maximum());
}

void PythonConsoleDialog::cleanupTempScript()
{
    if (!d_temp_script_path.isEmpty()) {
        QFile::remove(d_temp_script_path);
        d_temp_script_path.clear();
    }
}

QString PythonConsoleDialog::exampleScriptCode(int index) const
{
    switch (index) {
    case 1:
        return QStringLiteral(
                "import torigraph as tg\n\n"
                "app = tg.connect()\n"
                "strain = [0.0005 * i for i in range(25)]\n"
                "stress = [205000.0 * e if e <= 0.002 else 410.0 + 18000.0 * (e - 0.002) for e in strain]\n\n"
                "tbl = app.create_table(rows=len(strain), cols=2, name='TensileSS')\n"
                "tbl.set_data_dict(\n"
                "    {'Strain': strain, 'Stress': stress},\n"
                "    units={'Strain': '-', 'Stress': 'MPa'},\n"
                "    long_names={'Strain': 'Engineering Strain', 'Stress': 'Engineering Stress'},\n"
                ")\n\n"
                "g = app.plot_xy(tbl.name, x_col='Strain', y_cols=['Stress'], style='line_symbol')\n"
                "g.apply_style_preset('isij_85mm')\n"
                "g.apply_frame_preset('box_inward')\n"
                "elastic = app.fit_linear(graph=g.name, x_min=0.0, x_max=0.002)\n"
                "print(f\"Young's Modulus E = {elastic['slope']:.1f} MPa (R2 = {elastic['r2']:.5f})\")\n");

    case 2:
        return QStringLiteral(
                "import math\n"
                "import torigraph as tg\n\n"
                "app = tg.connect()\n"
                "temp = [300.0 + 2.5 * i for i in range(161)]\n"
                "flux = [\n"
                "    0.04 + 0.0001 * (t - 300.0)\n"
                "    + 1.8 * math.exp(-((t - 420.0) / 24.0) ** 2)\n"
                "    + 1.1 / (1.0 + ((t - 535.0) / 20.0) ** 2)\n"
                "    for t in temp\n"
                "]\n\n"
                "tbl = app.create_table(rows=len(temp), cols=2, name='TDS_Data')\n"
                "tbl.set_data_dict({'Temp_K': temp, 'Desorption': flux}, units={'Temp_K': 'K', 'Desorption': 'arb. u.'})\n"
                "g = app.plot_xy(tbl.name, x_col='Temp_K', y_cols=['Desorption'], style='scatter')\n"
                "res = app.analyze_peaks(\n"
                "    graph=g.name, profile='PseudoVoigt', peak_count=2, baseline='linear', plot_components=True\n"
                ")\n"
                "for idx, pk in enumerate(res.get('peaks', []), 1):\n"
                "    print(f\"Peak {idx}: T_c = {pk['center']:.2f} K, Area = {pk['area']:.2f}, FWHM = {pk['fwhm']:.2f} K\")\n");

    case 3:
        return QStringLiteral(
                "import torigraph as tg\n\n"
                "app = tg.connect()\n"
                "rs, rct, cdl = 25.0, 480.0, 2.2e-5\n"
                "freqs = [10.0 ** (-1.0 + 0.25 * i) for i in range(25)]\n"
                "z_re, z_im = [], []\n"
                "for f in freqs:\n"
                "    w = 2.0 * 3.141592653589793 * f\n"
                "    denom = 1.0 + (w * rct * cdl) ** 2\n"
                "    z_re.append(rs + rct / denom)\n"
                "    z_im.append(-(w * (rct ** 2) * cdl) / denom)\n\n"
                "tbl = app.create_table(rows=len(freqs), cols=3, name='EIS_Randles')\n"
                "tbl.set_data_dict({'Freq': freqs, 'Z_re': z_re, 'Z_im': z_im})\n"
                "fit = app.eis_fit(table=tbl.name, freq_col='Freq', z_re_col='Z_re', z_im_col='Z_im', model='Randles')\n"
                "print('EIS Randles Fit:', fit.get('params', fit))\n");

    case 4:
        return QStringLiteral(
                "import torigraph as tg\n\n"
                "app = tg.connect()\n"
                "batch_a = [410.0, 435.0, 448.0, 462.0, 475.0, 489.0, 502.0, 518.0, 535.0, 558.0]\n"
                "batch_b = [465.0, 488.0, 504.0, 519.0, 532.0, 546.0, 561.0, 578.0, 595.0, 615.0]\n\n"
                "tbl = app.create_table(rows=len(batch_a), cols=2, name='CeramicsStrength')\n"
                "tbl.set_data_dict({'Batch_A': batch_a, 'Batch_B': batch_b}, units={'Batch_A': 'MPa', 'Batch_B': 'MPa'})\n"
                "anova = app.anova_oneway(table=tbl.name, cols=['Batch_A', 'Batch_B'])\n"
                "wb = app.weibull(table=tbl.name, col='Batch_A', three_param=True, plot=True)\n"
                "print(f\"ANOVA p = {anova['p_value']:.4e}, Weibull beta = {wb['beta']:.2f}, eta = {wb['eta']:.1f} MPa\")\n");

    case 5:
        return QStringLiteral(
                "import torigraph as tg\n\n"
                "app = tg.connect()\n"
                "m = app.create_matrix(rows=64, cols=64, name='BeamProfile', x_min=-2.0, x_max=2.0, y_min=-2.0, y_max=2.0)\n"
                "m.set_formula('exp(-(x*x + y*y)) + 0.55*exp(-((x-0.85)*(x-0.85) + (y+0.65)*(y+0.65))/0.18)')\n"
                "m.filter2d('gaussian', sigma=1.1, in_place=True)\n"
                "g = app.plot_matrix(m.name, style='colormap')\n"
                "g.set_colorbar(palette='viridis', show_contour_lines=True, levels=8, title='Intensity (a.u.)')\n"
                "pks = m.analyze_2d_peaks(prominence=0.15, max_peaks=4)\n"
                "print(f\"Detected {pks['peak_count']} 2D peaks on {g.name}\")\n");

    case 6:
        return QStringLiteral(
                "import torigraph as tg\n\n"
                "app = tg.connect()\n"
                "x = [0.0, 0.2, 0.4, 0.6, 0.8, 1.0]\n"
                "y = [0.0, 42.0, 86.0, 128.0, 165.0, 198.0]\n"
                "tbl = app.create_table({'Strain': x, 'Stress': y}, units={'Strain': '%', 'Stress': 'MPa'}, name='LabSlideData')\n"
                "g = app.plot_xy(tbl.name, x_col='Strain', y_cols=['Stress'], style='line_symbol')\n"
                "g.lab_slide_style()  # 83.3 mm / 12.9 pt -> placed at 140% (18 pt) in PPTX\n"
                "res = app.to_pptx('lab_slide_demo.pptx', [g], per_slide=2, overwrite=True,\n"
                "                  titles=['Al-Zn-Mg Tensile Response'])\n"
                "print('Exported PPTX:', res['path'], 'effective_scales:', res.get('effective_scales'))\n");

    default:
        return QString();
    }
}

QString PythonAutomationServer::matchPaletteName(const QString &raw, const QStringList &palettes,
                                                 QString *normalizedKey)
{
    auto normKey = [](QString s) -> QString {
        s = s.trimmed().toLower();
        s.remove(QLatin1Char('-'));
        s.remove(QLatin1Char('_'));
        s.remove(QLatin1Char(' '));
        return s;
    };
    QString wantNorm = normKey(raw);
    if (wantNorm == QStringLiteral("okabeito") || wantNorm == QStringLiteral("okabe"))
        wantNorm = QStringLiteral("okabeito");
    else if (wantNorm == QStringLiteral("npg") || wantNorm == QStringLiteral("naturenpg"))
        wantNorm = QStringLiteral("nature");
    else if (wantNorm == QStringLiteral("aaas") || wantNorm == QStringLiteral("scienceaaas"))
        wantNorm = QStringLiteral("science");
    else if (wantNorm == QStringLiteral("isij") || wantNorm == QStringLiteral("isijsteel")
             || wantNorm == QStringLiteral("default") || wantNorm == QStringLiteral("origin"))
        wantNorm = QStringLiteral("isij");
    else if (wantNorm == QStringLiteral("tolbright") || wantNorm == QStringLiteral("paultolbright"))
        wantNorm = QStringLiteral("tolbright");
    else if (wantNorm == QStringLiteral("tolmuted") || wantNorm == QStringLiteral("paultolmuted"))
        wantNorm = QStringLiteral("tolmuted");
    else if (wantNorm == QStringLiteral("grayscale") || wantNorm == QStringLiteral("grey")
             || wantNorm == QStringLiteral("gray") || wantNorm == QStringLiteral("monochrome"))
        wantNorm = QStringLiteral("monochrome");
    if (normalizedKey)
        *normalizedKey = wantNorm;
    if (wantNorm.isEmpty())
        return QString();

    // Strongest match first, so a short key such as "orig" is not caught by a palette that
    // merely contains it ("ToriGraph Standard"): exact name, alias, prefix, word prefix,
    // and only then a substring.
    for (const QString &cand : palettes) {
        if (cand.compare(raw.trimmed(), Qt::CaseInsensitive) == 0 || normKey(cand) == wantNorm)
            return cand;
    }
    const QString canon = Graph::canonicalPaletteName(raw);
    for (const QString &cand : palettes) {
        if (cand == canon)
            return cand;
    }
    for (const QString &cand : palettes) {
        if (normKey(cand).startsWith(wantNorm))
            return cand;
    }
    static const QRegularExpression kWordSplit(QStringLiteral("[^A-Za-z0-9]+"));
    for (const QString &cand : palettes) {
        // word prefix: "tab" -> "Matplotlib (tab10)", "colorblind" -> "Okabe-Ito (Colorblind ...)"
        const QStringList words = cand.split(kWordSplit, Qt::SkipEmptyParts);
        for (int w = 0; w < words.size(); ++w) {
            QString tail;
            for (int k = w; k < words.size(); ++k)
                tail += words.at(k).toLower();
            if (tail.startsWith(wantNorm))
                return cand;
        }
    }
    if (wantNorm.size() >= 4) {
        for (const QString &cand : palettes) {
            if (normKey(cand).contains(wantNorm))
                return cand;
        }
    }
    return QString();
}
