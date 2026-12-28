/***************************************************************************
    File                 : ole_test_suites_189.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 189: SVG <clipPath> clipping,
                           PDF rotated CJK glyph scaling, Double-Y isij_85mm
                           auto_layout() clearance/balance, and QPointer<Graph3D>
                           guards across processEvents (#574 / #578).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Graph.h"
#include "Graph3D.h"
#include "LayoutLint.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "Plot.h"
#include "PptxExport.h"
#include "PythonAutomationServer.h"
#include "Table.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTimer>

#include <cmath>
#include <iostream>
#include <string>

namespace {

int g189Failures = 0;

#define CHECK189(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 189" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g189Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractive189
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractive189()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractive189()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppOwner189
{
    ApplicationWindow *win = nullptr;
    explicit AppOwner189(ApplicationWindow *w) : win(w)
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
    ~AppOwner189()
    {
        win->savedProject();
        win->setOleEmbeddedMode(true);
        delete win;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    AppOwner189(const AppOwner189 &) = delete;
    AppOwner189 &operator=(const AppOwner189 &) = delete;
    ApplicationWindow *operator->() const { return win; }
};

struct Rpc189
{
    PythonAutomationServer *srv = nullptr;
    int id = 18900;
    QJsonObject call(const QString &method, const QJsonObject &params)
    {
        QJsonObject req;
        req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
        req[QStringLiteral("id")] = ++id;
        req[QStringLiteral("method")] = method;
        req[QStringLiteral("params")] = params;
        const QJsonObject resp = srv->handleRpcRequest(req);
        QCoreApplication::processEvents();
        return resp;
    }
};

std::string compact189(const QJsonObject &o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

QByteArray inflate189(const QByteArray &zdata)
{
    if (zdata.size() < 2 || static_cast<unsigned char>(zdata.at(0)) != 0x78)
        return QByteArray();
    const quint32 guess = static_cast<quint32>(qMin(zdata.size() * 8, 64 * 1024 * 1024));
    QByteArray in;
    in.reserve(zdata.size() + 4);
    in.append(char((guess >> 24) & 0xff));
    in.append(char((guess >> 16) & 0xff));
    in.append(char((guess >> 8) & 0xff));
    in.append(char(guess & 0xff));
    in.append(zdata);
    return qUncompress(in);
}

QList<QByteArray> pdfStreams189(const QByteArray &pdf)
{
    QList<QByteArray> out;
    int pos = 0;
    while (true) {
        int s = pdf.indexOf("stream", pos);
        if (s < 0)
            break;
        if (s >= 3 && pdf.mid(s - 3, 3) == "end") {
            pos = s + 6;
            continue;
        }
        int dataStart = s + 6;
        if (dataStart < pdf.size() && pdf.at(dataStart) == '\r')
            ++dataStart;
        if (dataStart < pdf.size() && pdf.at(dataStart) == '\n')
            ++dataStart;
        const int e = pdf.indexOf("endstream", dataStart);
        if (e < 0)
            break;
        int dataEnd = e;
        if (dataEnd > dataStart && pdf.at(dataEnd - 1) == '\n')
            --dataEnd;
        if (dataEnd > dataStart && pdf.at(dataEnd - 1) == '\r')
            --dataEnd;
        const QByteArray raw = pdf.mid(dataStart, dataEnd - dataStart);
        const QByteArray inf = inflate189(raw);
        out.append(inf.isEmpty() ? raw : inf);
        pos = e + 9;
    }
    return out;
}

} // namespace

int runSuite189RenderSvgPdfAndQPointer(ApplicationWindow * /*mw*/)
{
    g189Failures = 0;
    NonInteractive189 ni;
    QTemporaryDir tmpDir;
    CHECK189(tmpDir.isValid(), ": QTemporaryDir creation failed");
    const QDir dir(tmpDir.path());

    AppOwner189 app(new ApplicationWindow());
    PythonAutomationServer server(app.win);
    Rpc189 rpc { &server };

    // -------------------------------------------------------------------------
    // 189a: SVG export emits SVG 1.1 + <clipPath> for main plot & zoom inset
    //       without leaving sentinel groups or breaking outside legends
    // -------------------------------------------------------------------------
    {
        Table *tSvg = app->newTable(QStringLiteral("T189_SvgClip"), 40, 2);
        CHECK189(tSvg != nullptr, "a: newTable failed");
        if (tSvg) {
            tSvg->setColName(0, QStringLiteral("X"));
            tSvg->setColName(1, QStringLiteral("Y"));
            tSvg->setColPlotDesignation(0, SciDAVis::X);
            tSvg->setColPlotDesignation(1, SciDAVis::Y);
            QJsonArray xs, ys;
            for (int i = 0; i < 40; ++i) {
                const double x = double(i) * 0.5;
                xs.append(x);
                ys.append(10.0 * std::sin(x) + 12.0);
            }
            rpc.call(QStringLiteral("table.set_column_data"),
                     QJsonObject { { QStringLiteral("table"), tSvg->name() },
                                   { QStringLiteral("col"), QStringLiteral("X") },
                                   { QStringLiteral("data"), xs } });
            rpc.call(QStringLiteral("table.set_column_data"),
                     QJsonObject { { QStringLiteral("table"), tSvg->name() },
                                   { QStringLiteral("col"), QStringLiteral("Y") },
                                   { QStringLiteral("data"), ys } });

            const QJsonObject pSvg = rpc.call(
                    QStringLiteral("plot.xy"),
                    QJsonObject { { QStringLiteral("table"), tSvg->name() },
                                  { QStringLiteral("x_col"), QStringLiteral("X") },
                                  { QStringLiteral("y_cols"), QJsonArray { QStringLiteral("Y") } },
                                  { QStringLiteral("graph_name"), QStringLiteral("G189SvgClip") } });
            CHECK189(!pSvg.contains(QStringLiteral("error")),
                     "a: plot.xy failed: " << compact189(pSvg));

            // Set tight Y bounds so curve exceeds top/bottom spines, and add zoom inset
            rpc.call(QStringLiteral("graph.set_axis"),
                     QJsonObject { { QStringLiteral("graph"), QStringLiteral("G189SvgClip") },
                                   { QStringLiteral("axis"), QStringLiteral("y") },
                                   { QStringLiteral("min"), 5.0 },
                                   { QStringLiteral("max"), 18.0 } });
            rpc.call(QStringLiteral("graph.set_legend"),
                     QJsonObject { { QStringLiteral("graph"), QStringLiteral("G189SvgClip") },
                                   { QStringLiteral("position"), QStringLiteral("outside_right") } });
            const QJsonObject insetResp = rpc.call(
                    QStringLiteral("graph.add_inset"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G189SvgClip") },
                                  { QStringLiteral("x_min"), 4.0 },
                                  { QStringLiteral("x_max"), 10.0 },
                                  { QStringLiteral("y_min"), 8.0 },
                                  { QStringLiteral("y_max"), 16.0 } });
            CHECK189(!insetResp.contains(QStringLiteral("error")),
                     "a: add_inset failed: " << compact189(insetResp));

            const QString svgPath = dir.filePath(QStringLiteral("g189_clip.svg"));
            const QJsonObject expSvg = rpc.call(
                    QStringLiteral("graph.export"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G189SvgClip") },
                                  { QStringLiteral("path"), svgPath },
                                  { QStringLiteral("format"), QStringLiteral("svg") } });
            CHECK189(!expSvg.contains(QStringLiteral("error")),
                     "a: svg export failed: " << compact189(expSvg));

            QFile sf(svgPath);
            CHECK189(sf.open(QIODevice::ReadOnly), "a: failed to read exported SVG");
            const QString svgXml = QString::fromUtf8(sf.readAll());
            sf.close();

            CHECK189(svgXml.contains(QStringLiteral("version=\"1.1\""))
                             && !svgXml.contains(QStringLiteral("baseProfile=\"tiny\"")),
                     "a: SVG should be upgraded to version=\"1.1\" without baseProfile=\"tiny\"");
            const int clipPathCount =
                    svgXml.count(QRegularExpression(QStringLiteral("<clipPath\\s+id=\"tg_plot_clip_")));
            CHECK189(clipPathCount >= 2,
                     "a: expected >= 2 <clipPath> definitions (main + inset), got " << clipPathCount);
            CHECK189(svgXml.contains(QStringLiteral("clip-path=\"url(#tg_plot_clip_0)\"")),
                     "a: missing clip-path=\"url(#tg_plot_clip_0)\"");
            CHECK189(svgXml.contains(QStringLiteral("clip-path=\"url(#tg_plot_clip_1)\"")),
                     "a: missing clip-path=\"url(#tg_plot_clip_1)\"");
            CHECK189(!svgXml.contains(QStringLiteral("#010203"))
                             && !svgXml.contains(QStringLiteral("#010204")),
                     "a: leftover sentinel colors found in SVG");
            CHECK189(svgXml.count(QStringLiteral("<g")) == svgXml.count(QStringLiteral("</g>")),
                     "a: unbalanced <g>/</g> tags in SVG");

            // Also verify Graph::exportSVGChecked directly
            MultiLayer *mlSvg =
                    qobject_cast<MultiLayer *>(app->window(QStringLiteral("G189SvgClip")));
            Graph *gLayer0 = mlSvg ? mlSvg->layer(1) : nullptr;
            CHECK189(gLayer0 != nullptr, "a: layer 1 missing");
            if (gLayer0) {
                const QString gSvgPath = dir.filePath(QStringLiteral("g189_single.svg"));
                QString gErr;
                CHECK189(gLayer0->exportSVGChecked(gSvgPath, &gErr),
                         "a: Graph::exportSVGChecked failed: " << gErr.toStdString());
                QFile gsf(gSvgPath);
                CHECK189(gsf.open(QIODevice::ReadOnly), "a: failed to open single-layer SVG");
                const QString gXml = QString::fromUtf8(gsf.readAll());
                CHECK189(gXml.contains(QStringLiteral("<clipPath id=\"tg_plot_clip_0\">")),
                         "a: single-layer SVG missing <clipPath>");
                CHECK189(!gXml.contains(QStringLiteral("#010203"))
                                 && !gXml.contains(QStringLiteral("#010204")),
                         "a: single-layer SVG has leftover sentinels");
            }
        }
    }

    // -------------------------------------------------------------------------
    // 189b & 189c: Double-Y isij_85mm with rotated CJK yRight title ->
    //              auto_layout() healthy == True, layout_lint clean == True,
    //              both yLeft & yRight stay 11.0 pt, AND PDF CJK Tf is scaled
    //              without glyph overlap while preserving /ToUnicode; plus
    //              contour colorbar rotated CJK PDF scaling.
    // -------------------------------------------------------------------------
    {
        Table *tDy = app->newTable(QStringLiteral("T189_DoubleY"), 25, 3);
        CHECK189(tDy != nullptr, "c: newTable failed");
        if (tDy) {
            tDy->setColName(0, QStringLiteral("Freq"));
            tDy->setColName(1, QStringLiteral("Zmod"));
            tDy->setColName(2, QStringLiteral("Phase"));
            tDy->setColPlotDesignation(0, SciDAVis::X);
            tDy->setColPlotDesignation(1, SciDAVis::Y);
            tDy->setColPlotDesignation(2, SciDAVis::Y);
            QJsonArray fArr, zArr, pArr;
            for (int i = 0; i < 25; ++i) {
                const double logF = -1.0 + 7.0 * double(i) / 24.0;
                const double f = std::pow(10.0, logF);
                const double w = 2.0 * 3.14159265358979323846 * f;
                const double rct = 250.0, rs = 12.0, cdl = 1e-4;
                const double denom = 1.0 + std::pow(w * rct * cdl, 2.0);
                const double zr = rs + rct / denom;
                const double zi = -(rct * w * rct * cdl) / denom;
                fArr.append(f);
                zArr.append(std::hypot(zr, zi));
                pArr.append(std::atan2(zi, zr) * 180.0 / 3.14159265358979323846);
            }
            rpc.call(QStringLiteral("table.set_column_data"),
                     QJsonObject { { QStringLiteral("table"), tDy->name() },
                                   { QStringLiteral("col"), QStringLiteral("Freq") },
                                   { QStringLiteral("data"), fArr } });
            rpc.call(QStringLiteral("table.set_column_data"),
                     QJsonObject { { QStringLiteral("table"), tDy->name() },
                                   { QStringLiteral("col"), QStringLiteral("Zmod") },
                                   { QStringLiteral("data"), zArr } });
            rpc.call(QStringLiteral("table.set_column_data"),
                     QJsonObject { { QStringLiteral("table"), tDy->name() },
                                   { QStringLiteral("col"), QStringLiteral("Phase") },
                                   { QStringLiteral("data"), pArr } });

            const QJsonObject pDy = rpc.call(
                    QStringLiteral("plot.double_y"),
                    QJsonObject { { QStringLiteral("table"), tDy->name() },
                                  { QStringLiteral("x_col"), QStringLiteral("Freq") },
                                  { QStringLiteral("y_left_col"), QStringLiteral("Zmod") },
                                  { QStringLiteral("y_right_col"), QStringLiteral("Phase") },
                                  { QStringLiteral("graph_name"), QStringLiteral("G189DoubleY") } });
            CHECK189(!pDy.contains(QStringLiteral("error")),
                     "c: plot.double_y failed: " << compact189(pDy));

            rpc.call(QStringLiteral("graph.set_axis"),
                     QJsonObject { { QStringLiteral("graph"), QStringLiteral("G189DoubleY") },
                                   { QStringLiteral("axis"), QStringLiteral("x") },
                                   { QStringLiteral("scale"), QStringLiteral("log10") },
                                   { QStringLiteral("title"),
                                     QStringLiteral("Frequency <i>f</i> / Hz") } });
            rpc.call(QStringLiteral("graph.set_axis"),
                     QJsonObject { { QStringLiteral("graph"), QStringLiteral("G189DoubleY") },
                                   { QStringLiteral("axis"), QStringLiteral("y") },
                                   { QStringLiteral("scale"), QStringLiteral("log10") },
                                   { QStringLiteral("title"),
                                     QStringLiteral("|Z| / \u03A9\u00B7cm<sup>2</sup>") } });
            const QJsonObject rightDy = rpc.call(
                    QStringLiteral("graph.set_axis"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G189DoubleY") },
                                  { QStringLiteral("axis"), QStringLiteral("right") },
                                  { QStringLiteral("min"), -100.0 },
                                  { QStringLiteral("max"), 0.0 },
                                  { QStringLiteral("title"),
                                    QString::fromUtf8("Phase Angle <i>\xCE\xB8</i> / deg (\xE4\xBD\x8D\xE7\x9B\xB8\xE8\xA7\x92)") } });
            CHECK189(!rightDy.contains(QStringLiteral("error")),
                     "c: title of the right axis failed: " << compact189(rightDy));

            rpc.call(QStringLiteral("graph.apply_style_preset"),
                     QJsonObject { { QStringLiteral("graph"), QStringLiteral("G189DoubleY") },
                                   { QStringLiteral("preset"), QStringLiteral("isij_85mm") } });

            const QJsonObject alDy = rpc.call(
                    QStringLiteral("graph.auto_layout"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G189DoubleY") } });
            CHECK189(!alDy.contains(QStringLiteral("error")),
                     "c: auto_layout failed: " << compact189(alDy));
            const QJsonObject alDyRes = alDy.value(QStringLiteral("result")).toObject();
            CHECK189(alDyRes.value(QStringLiteral("healthy")).toBool(false),
                     "c: Double-Y auto_layout not healthy: " << compact189(alDyRes));

            const QJsonObject inspDy = rpc.call(
                    QStringLiteral("graph.inspect"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G189DoubleY") } })
                                               .value(QStringLiteral("result"))
                                               .toObject();
            CHECK189(inspDy.value(QStringLiteral("healthy")).toBool(false)
                             && inspDy.value(QStringLiteral("warnings")).toArray().isEmpty(),
                     "c: Double-Y inspect warnings remain: " << compact189(inspDy));

            const QJsonObject lintDy = rpc.call(
                    QStringLiteral("gui.layout_lint"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G189DoubleY") },
                                  { QStringLiteral("auto_adjust"), false } })
                                               .value(QStringLiteral("result"))
                                               .toObject();
            CHECK189(lintDy.value(QStringLiteral("clean")).toBool(false),
                     "c: Double-Y layout_lint not clean: " << compact189(lintDy));

            MultiLayer *mlDy =
                    qobject_cast<MultiLayer *>(app->window(QStringLiteral("G189DoubleY")));
            CHECK189(mlDy != nullptr && mlDy->layers() >= 1, "c: MultiLayer layer missing");
            if (mlDy && mlDy->layers() >= 1) {
                Graph *gLeft = mlDy->layer(1);
                Graph *gRight = (mlDy->layers() >= 2) ? mlDy->layer(2) : gLeft;
                const double ptLeft = gLeft ? gLeft->axisTitleFont(QwtPlot::yLeft).pointSizeF() : 0.0;
                const double ptRight =
                        gRight ? gRight->axisTitleFont(QwtPlot::yRight).pointSizeF() : 0.0;
                CHECK189(std::abs(ptLeft - 11.0) < 0.25 && std::abs(ptRight - 11.0) < 0.25,
                         "c: expected balanced 11pt titles, got left=" << ptLeft
                                                                      << " right=" << ptRight);
                CHECK189(std::abs(mlDy->pageWidthPhysical() - 85.0) < 0.1
                                 && std::abs(mlDy->pageHeightPhysical() - 85.0) < 0.1,
                         "c: page size changed from 85x85 mm");
            }

            // Export Double-Y to PDF and verify CJK font Tf scaling & ToUnicode
            const QString dyPdfPath = dir.filePath(QStringLiteral("g189_double_y.pdf"));
            const QJsonObject expDyPdf = rpc.call(
                    QStringLiteral("graph.export"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G189DoubleY") },
                                  { QStringLiteral("path"), dyPdfPath },
                                  { QStringLiteral("format"), QStringLiteral("pdf") } });
            CHECK189(!expDyPdf.contains(QStringLiteral("error")),
                     "b: Double-Y PDF export failed: " << compact189(expDyPdf));

            QFile pf(dyPdfPath);
            CHECK189(pf.open(QIODevice::ReadOnly), "b: failed to open Double-Y PDF");
            const QByteArray pdfBytes = pf.readAll();
            pf.close();
            CHECK189(pdfBytes.startsWith("%PDF-"), "b: invalid PDF header");

            const bool bizD = pdfBytes.contains("BIZUDP");
            CHECK189(bizD != ModernUiTheme::japaneseUiFamily().isEmpty(),
                     "b: Double-Y PDF without the Japanese font");
            if (bizD) {
                const QList<QByteArray> streams = pdfStreams189(pdfBytes);
                bool sawToUnicode = false;
                bool sawScaledTf = false;
                for (const QByteArray &st : streams) {
                    if (st.contains("beginbfchar") || st.contains("beginbfrange")) {
                        if (st.contains("<4F4D>") || st.contains("<76F8>") || st.contains("<89D2>"))
                            sawToUnicode = true;
                    }
                    if (st.contains(" Tf")) {
                        static const QRegularExpression kFracTfRx(
                                QStringLiteral("/F\\d+\\s+\\d+\\.\\d{3,6}\\s+Tf"));
                        if (kFracTfRx.match(QString::fromLatin1(st)).hasMatch())
                            sawScaledTf = true;
                    }
                }
                CHECK189(sawToUnicode, "b: Double-Y PDF lost CJK ToUnicode entries");
                CHECK189(sawScaledTf, "b: Double-Y PDF missing scaled fractional Tf for CJK font");
            }
        }

        // Contour + colorbar rotated CJK PDF export
        Matrix *mCb = app->newMatrix(QStringLiteral("M189_Contour"), 10, 10);
        CHECK189(mCb != nullptr, "b: newMatrix failed");
        if (mCb) {
            mCb->setCoordinates(-1.0, 1.0, -1.0, 1.0);
            for (int r = 0; r < 10; ++r) {
                for (int c = 0; c < 10; ++c) {
                    const double x = -1.0 + 2.0 * double(c) / 9.0;
                    const double y = -1.0 + 2.0 * double(r) / 9.0;
                    mCb->setCell(r, c, std::exp(-(x * x + y * y)));
                }
            }
            const QJsonObject pm = rpc.call(
                    QStringLiteral("plot.matrix"),
                    QJsonObject { { QStringLiteral("matrix"), mCb->name() },
                                  { QStringLiteral("style"), QStringLiteral("contour") },
                                  { QStringLiteral("palette"), QStringLiteral("viridis") },
                                  { QStringLiteral("show_colorbar"), true },
                                  { QStringLiteral("colorbar_title"),
                                    QString::fromUtf8("<i>I</i> / a.u. (\xE5\xBC\xB7\xE5\xBA\xA6)") },
                                  { QStringLiteral("graph_name"), QStringLiteral("G189Contour") } });
            CHECK189(!pm.contains(QStringLiteral("error")),
                     "b: plot.matrix failed: " << compact189(pm));
            const QString cbPdfPath = dir.filePath(QStringLiteral("g189_contour.pdf"));
            const QJsonObject expCbPdf = rpc.call(
                    QStringLiteral("graph.export"),
                    QJsonObject { { QStringLiteral("graph"), QStringLiteral("G189Contour") },
                                  { QStringLiteral("path"), cbPdfPath },
                                  { QStringLiteral("format"), QStringLiteral("pdf") } });
            CHECK189(!expCbPdf.contains(QStringLiteral("error")),
                     "b: contour PDF export failed: " << compact189(expCbPdf));
            QFile cf(cbPdfPath);
            CHECK189(cf.open(QIODevice::ReadOnly), "b: failed to open contour PDF");
            const QByteArray cPdfBytes = cf.readAll();
            cf.close();
            const bool bizC = cPdfBytes.contains("BIZUDP");
            CHECK189(bizC != ModernUiTheme::japaneseUiFamily().isEmpty(),
                     "b: contour PDF without the Japanese font");
            if (bizC) {
                const QList<QByteArray> streams = pdfStreams189(cPdfBytes);
                bool sawCbToUnicode = false;
                bool sawCbScaledTf = false;
                for (const QByteArray &st : streams) {
                    if (st.contains("<5F37>") || st.contains("<5EA6>"))
                        sawCbToUnicode = true;
                    if (st.contains(" Tf")) {
                        static const QRegularExpression kFracTfRx(
                                QStringLiteral("/F\\d+\\s+\\d+\\.\\d{3,6}\\s+Tf"));
                        if (kFracTfRx.match(QString::fromLatin1(st)).hasMatch())
                            sawCbScaledTf = true;
                    }
                }
                CHECK189(sawCbToUnicode, "b: contour PDF lost colorbar CJK ToUnicode entries");
                CHECK189(sawCbScaledTf, "b: contour PDF missing scaled Tf for colorbar CJK font");
            }
        }
    }

    // -------------------------------------------------------------------------
    // 189d: QPointer<Graph3D> / QPointer<MyWidget> guards abort safely when
    //       Graph3D is deleted during processEvents(ExcludeUserInputEvents)
    // -------------------------------------------------------------------------
    {
        Matrix *m3d = app->newMatrix(QStringLiteral("M189_3D"), 8, 8);
        CHECK189(m3d != nullptr, "d: newMatrix failed");
        if (m3d) {
            m3d->setCoordinates(-1.0, 1.0, -1.0, 1.0);
            for (int r = 0; r < 8; ++r)
                for (int c = 0; c < 8; ++c)
                    m3d->setCell(r, c, double(r + c) * 0.25);

            // 1. Guard in PptxExport::buildSlideItem / captureGraph3D
            const QJsonObject p3a = rpc.call(
                    QStringLiteral("plot.3d_matrix"),
                    QJsonObject { { QStringLiteral("matrix"), m3d->name() },
                                  { QStringLiteral("style"), QStringLiteral("surface") },
                                  { QStringLiteral("graph_name"), QStringLiteral("G1893DPptx") } });
            CHECK189(!p3a.contains(QStringLiteral("error")),
                     "d: plot.3d_matrix (pptx) failed: " << compact189(p3a));
            const QString g3dPptxName =
                    p3a.value(QStringLiteral("result")).toObject().value(QStringLiteral("name")).toString();
            QPointer<Graph3D> g3dPptx = qobject_cast<Graph3D *>(app->window(g3dPptxName));
            CHECK189(!g3dPptx.isNull(), "d: G1893DPptx missing: " << g3dPptxName.toStdString());
            if (g3dPptx) {
                QTimer::singleShot(0, app.win, [appPtr = app.win, g3dPptx]() {
                    if (g3dPptx) {
                        g3dPptx->askOnCloseEvent(false);
                        appPtr->closeWindow(g3dPptx.data());
                        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
                    }
                });
                ToriGraphPptx::SlideItem item;
                QString slideErr;
                const bool built =
                        ToriGraphPptx::buildSlideItem(app.win, g3dPptx.data(), &item, &slideErr);
                CHECK189(!built, "d: buildSlideItem unexpectedly succeeded after Graph3D deletion");
                CHECK189(g3dPptx.isNull(), "d: expected G1893DPptx to be deleted during test");
            }

            // 2. Guard in PythonAutomationServer_Graph graph.export 3D block
            const QJsonObject p3b = rpc.call(
                    QStringLiteral("plot.3d_matrix"),
                    QJsonObject { { QStringLiteral("matrix"), m3d->name() },
                                  { QStringLiteral("style"), QStringLiteral("surface") },
                                  { QStringLiteral("graph_name"), QStringLiteral("G1893DRpc") } });
            CHECK189(!p3b.contains(QStringLiteral("error")),
                     "d: plot.3d_matrix (rpc) failed: " << compact189(p3b));
            const QString g3dRpcName =
                    p3b.value(QStringLiteral("result")).toObject().value(QStringLiteral("name")).toString();
            QPointer<Graph3D> g3dRpc = qobject_cast<Graph3D *>(app->window(g3dRpcName));
            CHECK189(!g3dRpc.isNull(), "d: G1893DRpc missing: " << g3dRpcName.toStdString());
            if (g3dRpc) {
                QTimer::singleShot(0, app.win, [appPtr = app.win, g3dRpc]() {
                    if (g3dRpc) {
                        g3dRpc->askOnCloseEvent(false);
                        appPtr->closeWindow(g3dRpc.data());
                        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
                    }
                });
                const QString emfPath = dir.filePath(QStringLiteral("deleted_3d.emf"));
                const QJsonObject expErr = rpc.call(
                        QStringLiteral("graph.export"),
                        QJsonObject { { QStringLiteral("graph"), g3dRpcName },
                                      { QStringLiteral("path"), emfPath },
                                      { QStringLiteral("format"), QStringLiteral("emf") } });
                CHECK189(expErr.contains(QStringLiteral("error")),
                         "d: expected RPC error when Graph3D deleted during processEvents: "
                                 << compact189(expErr));
                CHECK189(g3dRpc.isNull(), "d: expected G1893DRpc to be deleted during test");
            }
        }
    }

    return g189Failures ? 1 : 0;
}
