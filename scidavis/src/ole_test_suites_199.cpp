/***************************************************************************
    File                 : ole_test_suites_199.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 199 (#678):
                           199a: LayoutLint GraphTitle horizontal overflow &
                                 strictTitle detection (plain & rich text
                                 without clamping width to avail).
                           199b: XRD-CJK-ZoomInset (isij_85mm + add_inset +
                                 set_title + auto_layout): healthy == true,
                                 LayoutLint clean, >= reqOuterClear clearance,
                                 0 border ink px at 300/600 DPI PNG + PDF.
                           199c: BodeCJK_AllEdges (plot_double_y + long CJK
                                 x/y/right + set_title + isij_style +
                                 auto_layout): 0 AXIS_TITLE_CLIPPED /
                                 GRAPH_TITLE_CLIPPED, healthy == true,
                                 LayoutLint clean, right color preserved,
                                 0 border ink px at 300/600 DPI PNG + PDF.
                           199d: Short English labels under isij_85mm stay
                                 single-line at original font size.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Graph.h"
#include "LayoutLint.h"
#include "MultiLayer.h"
#include "PythonAutomationServer.h"
#include "Table.h"

#include <QApplication>
#include <QCoreApplication>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <qwt_plot.h>
#include <qwt_text.h>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>

namespace {

int g199Failures = 0;

#define CHECK199(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 199" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g199Failures;                                                                        \
        }                                                                                          \
    } while (false)

struct NonInteractive199
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractive199()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractive199()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppOwner199
{
    ApplicationWindow *win = nullptr;
    explicit AppOwner199(ApplicationWindow *w) : win(w)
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
    ~AppOwner199()
    {
        win->savedProject();
        win->setOleEmbeddedMode(true);
        delete win;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    AppOwner199(const AppOwner199 &) = delete;
    AppOwner199 &operator=(const AppOwner199 &) = delete;
};

struct Rpc199
{
    PythonAutomationServer *srv = nullptr;
    int id = 19900;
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

std::string compact199(const QJsonObject &o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

QString graphName199(const QJsonObject &resp)
{
    const QJsonObject r = resp.value(QStringLiteral("result")).toObject();
    const QString g = r.value(QStringLiteral("graph")).toString();
    return !g.isEmpty() ? g : r.value(QStringLiteral("name")).toString();
}

bool hasWarningCode199(const QJsonArray &warnings, const QString &code)
{
    for (const QJsonValue &wv : warnings) {
        if (wv.toObject().value(QStringLiteral("code")).toString() == code)
            return true;
    }
    return false;
}

MultiLayer *findMultiLayer199(ApplicationWindow *win, const QString &name)
{
    for (MyWidget *mw : win->windowsList()) {
        if (mw && mw->name() == name && mw->inherits("MultiLayer"))
            return static_cast<MultiLayer *>(mw);
    }
    return nullptr;
}

int countOuterBorderInkPixels199(const QImage &img)
{
    if (img.isNull() || img.width() < 4 || img.height() < 4)
        return -1;
    const QImage rgb = img.convertToFormat(QImage::Format_RGB32);
    int ink = 0;
    auto isInk = [](QRgb px) {
        return qRed(px) < 245 || qGreen(px) < 245 || qBlue(px) < 245;
    };
    const QRgb *topLine = reinterpret_cast<const QRgb *>(rgb.constScanLine(0));
    const QRgb *botLine = reinterpret_cast<const QRgb *>(rgb.constScanLine(rgb.height() - 1));
    for (int x = 0; x < rgb.width(); ++x) {
        if (isInk(topLine[x]))
            ++ink;
        if (isInk(botLine[x]))
            ++ink;
    }
    for (int y = 1; y + 1 < rgb.height(); ++y) {
        const QRgb *row = reinterpret_cast<const QRgb *>(rgb.constScanLine(y));
        if (isInk(row[0]))
            ++ink;
        if (isInk(row[rgb.width() - 1]))
            ++ink;
    }
    return ink;
}

} // namespace

int runSuite199R8LayoutAndGraphTitleFixes(ApplicationWindow * /*mw*/)
{
    std::cout << "[INFO] Running Suite 199: R8 CJK GraphTitle & 4-edge Double-Y auto_layout fixes...\n";
    g199Failures = 0;

    NonInteractive199 ni;
    QTemporaryDir tmpDir;
    CHECK199(tmpDir.isValid(), ": temp dir invalid");
    if (!tmpDir.isValid())
        return 1;

    AppOwner199 app(new ApplicationWindow());
    PythonAutomationServer srv(app.win);
    Rpc199 rpc{ &srv };

    // -------------------------------------------------------------------------
    // 199a: Unclamped measureWrappedTextExtent + strictTitle GraphTitle detection
    // -------------------------------------------------------------------------
    {
        QFont f(QStringLiteral("Arial"), 12);
        f.setHintingPreference(QFont::PreferNoHinting);
        QwtText richUnbreakable(
                QStringLiteral("<b>SuperLongUnbreakableRichToken_0123456789_ABCDEFGHIJKLMNOPQRSTUVWXYZ</b>"),
                QwtText::RichText);
        richUnbreakable.setRenderFlags(Qt::AlignCenter | Qt::TextWordWrap);
        richUnbreakable.setFont(f);
        const QSize measuredRich = LayoutLint::measureWrappedTextExtent(richUnbreakable, f, 120, true);
        CHECK199(measuredRich.width() > 120,
                 "a: measureWrappedTextExtent clamped unbreakable rich text to avail ("
                         << measuredRich.width() << ")");

        QwtText plainUnbreakable(
                QStringLiteral("SuperLongUnbreakablePlainToken_0123456789_ABCDEFGHIJKLMNOPQRSTUVWXYZ"),
                QwtText::PlainText);
        plainUnbreakable.setRenderFlags(Qt::AlignCenter | Qt::TextWordWrap);
        plainUnbreakable.setFont(f);
        const QSize measuredPlain = LayoutLint::measureWrappedTextExtent(plainUnbreakable, f, 120, true);
        CHECK199(measuredPlain.width() > 120,
                 "a: measureWrappedTextExtent clamped unbreakable plain text to avail ("
                         << measuredPlain.width() << ")");

        Table *tDet = app.win->newTable(QStringLiteral("DetTbl199"), 20, 2);
        tDet->setColName(0, QStringLiteral("X"));
        tDet->setColName(1, QStringLiteral("Y"));
        for (int r = 0; r < 20; ++r) {
            tDet->setCell(r, 0, double(r));
            tDet->setCell(r, 1, double(r) * 1.5);
        }
        const QJsonObject pDet = rpc.call(
                QStringLiteral("plot.xy"),
                QJsonObject{ { QStringLiteral("table"), tDet->name() },
                             { QStringLiteral("x_col"), QStringLiteral("X") },
                             { QStringLiteral("y_col"), QStringLiteral("Y") } });
        const QString detGraph = graphName199(pDet);
        CHECK199(!detGraph.isEmpty(), "a: det graph created");
        if (!detGraph.isEmpty()) {
            rpc.call(QStringLiteral("graph.apply_style_preset"),
                     QJsonObject{ { QStringLiteral("graph"), detGraph },
                                  { QStringLiteral("preset"), QStringLiteral("isij_85mm") } });
            rpc.call(QStringLiteral("graph.set_title"),
                     QJsonObject{
                             { QStringLiteral("graph"), detGraph },
                             { QStringLiteral("title"),
                               QStringLiteral("多結晶薄膜のX線回折パターン解析 (Cu-Kα線・室温測定)") },
                             { QStringLiteral("font_size"), 14.0 } });
            MultiLayer *mlDet = findMultiLayer199(app.win, detGraph);
            CHECK199(mlDet && mlDet->activeGraph(), "a: mlDet resolved");
            if (mlDet && mlDet->activeGraph()) {
                Graph *gDet = mlDet->activeGraph();
                // Push graph flush to top/left border -> LayoutLint + inspect must catch GraphTitle!
                const QRect savedFrame = MultiLayer::layerFrameRect(gDet);
                MultiLayer::setLayerFrameRect(
                        gDet, QRect(savedFrame.x(), 2, savedFrame.width(), savedFrame.height()));
                gDet->replot();
                QCoreApplication::processEvents();

                const LayoutLint::Report flushLint = LayoutLint::check(mlDet);
                bool sawGraphTitleProb = false;
                for (const LayoutLint::Problem &pr : flushLint.problems) {
                    if (pr.element.kind == LayoutLint::ElementKind::GraphTitle
                        && (pr.kind == LayoutLint::ProblemKind::OutsidePage
                            || pr.kind == LayoutLint::ProblemKind::Clipped)) {
                        sawGraphTitleProb = true;
                        break;
                    }
                }
                CHECK199(sawGraphTitleProb,
                         "a: flush/overflowing GraphTitle went undetected by LayoutLint: "
                                 << flushLint.logLines().join(QStringLiteral(" | ")).toStdString());

                const QJsonObject flushInsp =
                        rpc.call(QStringLiteral("graph.inspect"),
                                 QJsonObject{ { QStringLiteral("graph"), detGraph } })
                                .value(QStringLiteral("result"))
                                .toObject();
                CHECK199(hasWarningCode199(flushInsp.value(QStringLiteral("warnings")).toArray(),
                                          QStringLiteral("GRAPH_TITLE_CLIPPED")),
                         "a: flush/overflowing GraphTitle did not emit GRAPH_TITLE_CLIPPED");
            }
        }
    }

    // -------------------------------------------------------------------------
    // 199b: XRD-CJK-ZoomInset (isij_85mm + add_inset + long CJK set_title + auto_layout)
    // -------------------------------------------------------------------------
    {
        Table *tXrd = app.win->newTable(QStringLiteral("XrdTbl199"), 200, 2);
        CHECK199(tXrd != nullptr, "b: XRD table created");
        if (tXrd) {
            tXrd->setColName(0, QStringLiteral("TwoTheta"));
            tXrd->setColName(1, QStringLiteral("Intensity"));
            for (int r = 0; r < 200; ++r) {
                const double x = 0.5 + 0.3 * double(r);
                const double y = 4.0 + 18.0 * std::exp(-std::pow((x - 4.0) / 0.5, 2.0))
                        + 180.0 * std::exp(-std::pow((x - 28.0) / 0.4, 2.0))
                        + 95.0 * std::exp(-std::pow((x - 47.0) / 0.4, 2.0));
                tXrd->setCell(r, 0, x);
                tXrd->setCell(r, 1, y);
            }
            const QJsonObject pXrd = rpc.call(
                    QStringLiteral("plot.xy"),
                    QJsonObject{ { QStringLiteral("table"), tXrd->name() },
                                 { QStringLiteral("x_col"), QStringLiteral("TwoTheta") },
                                 { QStringLiteral("y_col"), QStringLiteral("Intensity") } });
            const QString xrdGraph = graphName199(pXrd);
            CHECK199(!xrdGraph.isEmpty(), "b: XRD graph created");
            if (!xrdGraph.isEmpty()) {
                MultiLayer *mlXrd = findMultiLayer199(app.win, xrdGraph);
                CHECK199(mlXrd && mlXrd->activeGraph(), "b: mlXrd resolved");
                if (mlXrd && mlXrd->activeGraph()) {
                    Graph *gXrd = mlXrd->activeGraph();
                    gXrd->setXAxisTitle(QStringLiteral(
                            "回折角度 2<i>θ</i> / deg (微小ピーク拡大クリップ検証)"));
                    gXrd->setYAxisTitle(QStringLiteral(
                            "回折強度 <i>I</i> / kcps (日本語回転+90°重なり検証)"));
                    rpc.call(QStringLiteral("graph.add_inset"),
                             QJsonObject{ { QStringLiteral("graph"), xrdGraph },
                                          { QStringLiteral("x_min"), 2.0 },
                                          { QStringLiteral("x_max"), 6.0 },
                                          { QStringLiteral("y_min"), 0.0 },
                                          { QStringLiteral("y_max"), 30.0 } });
                    rpc.call(QStringLiteral("graph.apply_style_preset"),
                             QJsonObject{ { QStringLiteral("graph"), xrdGraph },
                                          { QStringLiteral("preset"), QStringLiteral("isij_85mm") } });
                    rpc.call(QStringLiteral("graph.set_title"),
                             QJsonObject{
                                     { QStringLiteral("graph"), xrdGraph },
                                     { QStringLiteral("title"),
                                       QStringLiteral("多結晶薄膜のX線回折パターン解析 (Cu-Kα線・室温測定)") } });

                    const QJsonObject al = rpc.call(QStringLiteral("graph.auto_layout"),
                                                    QJsonObject{ { QStringLiteral("graph"), xrdGraph } });
                    const QJsonObject alRes = al.value(QStringLiteral("result")).toObject();
                    CHECK199(alRes.value(QStringLiteral("healthy")).toBool(),
                             "b: XRD auto_layout not healthy: " << compact199(alRes));

                    const QJsonObject insp =
                            rpc.call(QStringLiteral("graph.inspect"),
                                     QJsonObject{ { QStringLiteral("graph"), xrdGraph } })
                                    .value(QStringLiteral("result"))
                                    .toObject();
                    CHECK199(insp.value(QStringLiteral("healthy")).toBool(),
                             "b: XRD inspect not healthy: "
                                     << QJsonDocument(insp.value(QStringLiteral("warnings")).toArray())
                                                .toJson(QJsonDocument::Compact)
                                                .toStdString());

                    const LayoutLint::Report postLint = LayoutLint::check(mlXrd);
                    CHECK199(postLint.isClean(),
                             "b: XRD LayoutLint not clean: "
                                     << postLint.logLines().join(QStringLiteral(" | ")).toStdString());

                    const int unzoomComp = (mlXrd->pageZoom() > 1.0 + 1e-4)
                            ? qRound((mlXrd->pageZoom() - 1.0) * 10.0)
                            : 0;
                    const int reqOuter =
                            std::max(4, qRound(4.0 * std::max(0.25, mlXrd->pageZoom()))) + unzoomComp;
                    bool foundTitleEl = false;
                    for (const LayoutLint::TextElement &el : postLint.elements) {
                        if (el.kind != LayoutLint::ElementKind::GraphTitle || el.layer != 1)
                            continue;
                        foundTitleEl = true;
                        CHECK199(el.rect.left() >= postLint.page.left() + reqOuter,
                                 "b: GraphTitle left clearance < " << reqOuter);
                        CHECK199(el.rect.right() <= postLint.page.right() - reqOuter,
                                 "b: GraphTitle right clearance < " << reqOuter);
                        CHECK199(el.rect.top() >= postLint.page.top() + reqOuter,
                                 "b: GraphTitle top clearance < " << reqOuter);
                    }
                    CHECK199(foundTitleEl, "b: GraphTitle element missing from LayoutLint report");

                    const QString png300 = tmpDir.filePath(QStringLiteral("199b_xrd_300.png"));
                    const QString png600 = tmpDir.filePath(QStringLiteral("199b_xrd_600.png"));
                    const QString pdfPath = tmpDir.filePath(QStringLiteral("199b_xrd.pdf"));
                    rpc.call(QStringLiteral("graph.export"),
                             QJsonObject{ { QStringLiteral("graph"), xrdGraph },
                                          { QStringLiteral("path"), png300 },
                                          { QStringLiteral("dpi"), 300 } });
                    rpc.call(QStringLiteral("graph.export"),
                             QJsonObject{ { QStringLiteral("graph"), xrdGraph },
                                          { QStringLiteral("path"), png600 },
                                          { QStringLiteral("dpi"), 600 } });
                    rpc.call(QStringLiteral("graph.export"),
                             QJsonObject{ { QStringLiteral("graph"), xrdGraph },
                                          { QStringLiteral("path"), pdfPath } });
                    CHECK199(countOuterBorderInkPixels199(QImage(png300)) == 0,
                             "b: 300dpi XRD PNG has outer border ink");
                    CHECK199(countOuterBorderInkPixels199(QImage(png600)) == 0,
                             "b: 600dpi XRD PNG has outer border ink");
                    CHECK199(QFileInfo(pdfPath).size() > 1024, "b: XRD PDF export failed/empty");
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 199c: BodeCJK_AllEdges (Double-Y + long CJK x/y/right + set_title + isij_85mm)
    // -------------------------------------------------------------------------
    {
        Table *tBode = app.win->newTable(QStringLiteral("BodeTbl199"), 15, 3);
        CHECK199(tBode != nullptr, "c: Bode table created");
        if (tBode) {
            tBode->setColName(0, QStringLiteral("Freq"));
            tBode->setColName(1, QStringLiteral("Z_mag"));
            tBode->setColName(2, QStringLiteral("Phase_deg"));
            for (int i = 0; i < 15; ++i) {
                const double f = 0.3 * std::pow(10.0, double(i) / 2.0);
                const double z = 250.0 / std::sqrt(1.0 + std::pow(f / 100.0, 2.0)) + 15.0;
                const double ph = 65.0 * (f / 300.0) / (1.0 + std::pow(f / 300.0, 2.0)) * 2.0;
                tBode->setCell(i, 0, f);
                tBode->setCell(i, 1, z);
                tBode->setCell(i, 2, ph);
            }
            const QJsonObject pBode = rpc.call(
                    QStringLiteral("plot.double_y"),
                    QJsonObject{ { QStringLiteral("table"), tBode->name() },
                                 { QStringLiteral("x_col"), QStringLiteral("Freq") },
                                 { QStringLiteral("y1_col"), QStringLiteral("Z_mag") },
                                 { QStringLiteral("y2_col"), QStringLiteral("Phase_deg") } });
            const QString bodeGraph = graphName199(pBode);
            CHECK199(!bodeGraph.isEmpty(), "c: Bode double-y graph created");
            if (!bodeGraph.isEmpty()) {
                rpc.call(QStringLiteral("graph.set_axis"),
                         QJsonObject{
                                 { QStringLiteral("graph"), bodeGraph },
                                 { QStringLiteral("axis"), QStringLiteral("x") },
                                 { QStringLiteral("scale"), QStringLiteral("log10") },
                                 { QStringLiteral("title"),
                                   QStringLiteral("交流周波数 <i>f</i> / Hz (対数スケール全辺余白検証)") } });
                rpc.call(QStringLiteral("graph.set_axis"),
                         QJsonObject{
                                 { QStringLiteral("graph"), bodeGraph },
                                 { QStringLiteral("axis"), QStringLiteral("y") },
                                 { QStringLiteral("scale"), QStringLiteral("log10") },
                                 { QStringLiteral("title"),
                                   QStringLiteral("インピーダンス絶対値 |Z| / Ω (左軸外縁クリアランス)") } });
                rpc.call(QStringLiteral("graph.set_axis"),
                         QJsonObject{
                                 { QStringLiteral("graph"), bodeGraph },
                                 { QStringLiteral("axis"), QStringLiteral("right") },
                                 { QStringLiteral("title"),
                                   QStringLiteral("位相角 <i>θ</i> / deg (右軸+90°回転タイトル外縁検証)") } });
                rpc.call(QStringLiteral("graph.set_title"),
                         QJsonObject{
                                 { QStringLiteral("graph"), bodeGraph },
                                 { QStringLiteral("title"),
                                   QStringLiteral("電気化学インピーダンス分光 (EIS) ボード線図の統合検証") } });
                rpc.call(QStringLiteral("graph.apply_style_preset"),
                         QJsonObject{ { QStringLiteral("graph"), bodeGraph },
                                      { QStringLiteral("preset"), QStringLiteral("isij_85mm") } });

                const QJsonObject al = rpc.call(QStringLiteral("graph.auto_layout"),
                                                QJsonObject{ { QStringLiteral("graph"), bodeGraph } });
                const QJsonObject alRes = al.value(QStringLiteral("result")).toObject();
                CHECK199(alRes.value(QStringLiteral("healthy")).toBool(),
                         "c: Bode auto_layout not healthy: " << compact199(alRes));

                const QJsonObject insp =
                        rpc.call(QStringLiteral("graph.inspect"),
                                 QJsonObject{ { QStringLiteral("graph"), bodeGraph } })
                                .value(QStringLiteral("result"))
                                .toObject();
                CHECK199(insp.value(QStringLiteral("healthy")).toBool(),
                         "c: Bode inspect not healthy: "
                                 << QJsonDocument(insp.value(QStringLiteral("warnings")).toArray())
                                            .toJson(QJsonDocument::Compact)
                                            .toStdString());
                CHECK199(!hasWarningCode199(insp.value(QStringLiteral("warnings")).toArray(),
                                           QStringLiteral("AXIS_TITLE_CLIPPED")),
                         "c: AXIS_TITLE_CLIPPED persisted after auto_layout");
                CHECK199(!hasWarningCode199(insp.value(QStringLiteral("warnings")).toArray(),
                                           QStringLiteral("GRAPH_TITLE_CLIPPED")),
                         "c: GRAPH_TITLE_CLIPPED persisted after auto_layout");

                // Right axis title color (#d55e00) must be preserved across wrapping!
                const QString rightColor = insp.value(QStringLiteral("layers"))
                                                   .toArray()
                                                   .at(0)
                                                   .toObject()
                                                   .value(QStringLiteral("axes"))
                                                   .toObject()
                                                   .value(QStringLiteral("right"))
                                                   .toObject()
                                                   .value(QStringLiteral("title_color"))
                                                   .toString();
                CHECK199(rightColor.compare(QStringLiteral("#d55e00"), Qt::CaseInsensitive) == 0,
                         "c: right axis title color changed to " << rightColor.toStdString());

                MultiLayer *mlBode = findMultiLayer199(app.win, bodeGraph);
                CHECK199(mlBode != nullptr, "c: mlBode resolved");
                if (mlBode) {
                    const LayoutLint::Report postLint = LayoutLint::check(mlBode);
                    CHECK199(postLint.isClean(),
                             "c: Bode LayoutLint not clean: "
                                     << postLint.logLines().join(QStringLiteral(" | ")).toStdString());
                }

                const QString png300 = tmpDir.filePath(QStringLiteral("199c_bode_300.png"));
                const QString png600 = tmpDir.filePath(QStringLiteral("199c_bode_600.png"));
                const QString pdfPath = tmpDir.filePath(QStringLiteral("199c_bode.pdf"));
                rpc.call(QStringLiteral("graph.export"),
                         QJsonObject{ { QStringLiteral("graph"), bodeGraph },
                                      { QStringLiteral("path"), png300 },
                                      { QStringLiteral("dpi"), 300 } });
                rpc.call(QStringLiteral("graph.export"),
                         QJsonObject{ { QStringLiteral("graph"), bodeGraph },
                                      { QStringLiteral("path"), png600 },
                                      { QStringLiteral("dpi"), 600 } });
                rpc.call(QStringLiteral("graph.export"),
                         QJsonObject{ { QStringLiteral("graph"), bodeGraph },
                                      { QStringLiteral("path"), pdfPath } });
                CHECK199(countOuterBorderInkPixels199(QImage(png300)) == 0,
                         "c: 300dpi Bode PNG has outer border ink");
                CHECK199(countOuterBorderInkPixels199(QImage(png600)) == 0,
                         "c: 600dpi Bode PNG has outer border ink");
                CHECK199(QFileInfo(pdfPath).size() > 1024, "c: Bode PDF export failed/empty");
            }
        }
    }

    // -------------------------------------------------------------------------
    // 199d: Short English labels stay single-line and keep preset font sizes
    // -------------------------------------------------------------------------
    {
        Table *tEn = app.win->newTable(QStringLiteral("EnTbl199"), 20, 2);
        CHECK199(tEn != nullptr, "d: EN table created");
        if (tEn) {
            tEn->setColName(0, QStringLiteral("Angle"));
            tEn->setColName(1, QStringLiteral("Counts"));
            for (int r = 0; r < 20; ++r) {
                tEn->setCell(r, 0, 10.0 + double(r) * 2.0);
                tEn->setCell(r, 1, 5.0 + double(r) * 4.0);
            }
            const QJsonObject pEn = rpc.call(
                    QStringLiteral("plot.xy"),
                    QJsonObject{ { QStringLiteral("table"), tEn->name() },
                                 { QStringLiteral("x_col"), QStringLiteral("Angle") },
                                 { QStringLiteral("y_col"), QStringLiteral("Counts") } });
            const QString enGraph = graphName199(pEn);
            CHECK199(!enGraph.isEmpty(), "d: EN graph created");
            if (!enGraph.isEmpty()) {
                rpc.call(QStringLiteral("graph.set_axis"),
                         QJsonObject{ { QStringLiteral("graph"), enGraph },
                                      { QStringLiteral("axis"), QStringLiteral("x") },
                                      { QStringLiteral("title"), QStringLiteral("2θ / deg") } });
                rpc.call(QStringLiteral("graph.set_axis"),
                         QJsonObject{ { QStringLiteral("graph"), enGraph },
                                      { QStringLiteral("axis"), QStringLiteral("y") },
                                      { QStringLiteral("title"), QStringLiteral("Intensity / a.u.") } });
                rpc.call(QStringLiteral("graph.apply_style_preset"),
                         QJsonObject{ { QStringLiteral("graph"), enGraph },
                                      { QStringLiteral("preset"), QStringLiteral("isij_85mm") } });
                rpc.call(QStringLiteral("graph.set_title"),
                         QJsonObject{ { QStringLiteral("graph"), enGraph },
                                      { QStringLiteral("title"), QStringLiteral("Room-Temperature XRD") } });
                const QJsonObject al = rpc.call(QStringLiteral("graph.auto_layout"),
                                                QJsonObject{ { QStringLiteral("graph"), enGraph } });
                const QJsonObject alRes = al.value(QStringLiteral("result")).toObject();
                CHECK199(alRes.value(QStringLiteral("healthy")).toBool(),
                         "d: EN auto_layout not healthy: " << compact199(alRes));

                MultiLayer *mlEn = findMultiLayer199(app.win, enGraph);
                CHECK199(mlEn && mlEn->activeGraph(), "d: mlEn resolved");
                if (mlEn && mlEn->activeGraph()) {
                    Graph *gEn = mlEn->activeGraph();
                    CHECK199(!gEn->axisTitle(QwtPlot::xBottom).contains(QLatin1Char('\n'))
                                     && !gEn->axisTitle(QwtPlot::xBottom)
                                                 .contains(QLatin1String("<br"), Qt::CaseInsensitive),
                             "d: short EN x-title was unexpectedly wrapped");
                    CHECK199(std::abs(gEn->axisTitleFont(QwtPlot::xBottom).pointSizeF() - 11.0)
                                     < 0.05,
                             "d: short EN x-title font size unexpectedly changed");
                }
            }
        }
    }

    return g199Failures == 0 ? 0 : 1;
}
