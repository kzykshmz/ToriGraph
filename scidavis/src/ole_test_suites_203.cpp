/***************************************************************************
    File                 : ole_test_suites_203.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 203 (#718 #1/#2/#3, #719 #1/#2, #722 #1):
                           203a (#718 #1): isij_85mm Bode Double-Y + long multi-line CJK
                                 GraphTitle & all-edge CJK axis titles -> detect unzoomed
                                 top overflow + auto_layout() clears completely (0 border ink).
                           203b (#718 #2): lab_slide_83mm LegendOutsideRight outside_page
                                 detection in graph.inspect() + auto_layout() fits legend inside page.
                           203c (#718 #3): lab_slide_83mm 49h DateTime (yyyy-MM-dd HH:mm) X-axis
                                 title clipping detected against QwtScaleWidget title bounds &
                                 healed cleanly by auto_layout().
                           203d (#719 #1/#2): Kissinger + CJK GraphTitle re-applying
                                 lab_slide_83mm does not collapse canvas_rect_px; isij_175mm alias
                                 matches journal_2col_175mm.
                           203e (#722 #1): FitDialog (ExpDec1 & Polynomial) with 95% CI/PI bands
                                 via app.save_project() -> app.open_project() -> mutate Y[0]=250
                                 preserves FunctionCurves with 0 RpcFitCurve* orphans.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "FitDialog.h"
#include "FunctionCurve.h"
#include "Graph.h"
#include "LayoutLint.h"
#include "MultiLayer.h"
#include "Plot.h"
#include "PlotCurve.h"
#include "PythonAutomationServer.h"
#include "RecalcEngine.h"
#include "Table.h"
#include "core/column/Column.h"
#include "future/table/future_Table.h"

#include <QApplication>
#include <QCheckBox>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QTemporaryDir>
#include <qwt_plot.h>
#include <qwt_plot_layout.h>
#include <qwt_scale_widget.h>
#include <qwt_text.h>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>

namespace {

int g203Failures = 0;

#define CHECK203(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 203" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g203Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump203(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

struct AppOwner203
{
    ApplicationWindow *win = nullptr;
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    explicit AppOwner203(ApplicationWindow *w)
        : win(w),
          prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        if (win) {
            win->setHeadlessMode(true);
            win->setAttribute(Qt::WA_DontShowOnScreen, true);
            win->applyUserSettings();
            win->switchToEnglish();
            win->confirmCloseTable = false;
            win->confirmCloseMatrix = false;
            win->confirmClosePlot2D = false;
            win->confirmClosePlot3D = false;
            win->confirmCloseFolder = false;
            win->confirmCloseNotes = false;
            win->resize(1024, 720);
            win->show();
            pump203(25);
        }
    }
    ~AppOwner203()
    {
        if (win) {
            win->savedProject();
            win->setOleEmbeddedMode(true);
            delete win;
            win = nullptr;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
    AppOwner203(const AppOwner203 &) = delete;
    AppOwner203 &operator=(const AppOwner203 &) = delete;
};

struct Rpc203
{
    PythonAutomationServer *srv = nullptr;
    int id = 20300;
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

std::string compact203(const QJsonObject &o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

QString graphName203(const QJsonObject &resp)
{
    const QJsonObject r = resp.value(QStringLiteral("result")).toObject();
    const QString g = r.value(QStringLiteral("graph")).toString();
    return !g.isEmpty() ? g : r.value(QStringLiteral("name")).toString();
}

bool hasWarningCode203(const QJsonArray &warnings, const QString &code,
                       const QString &reasonFilter = QString())
{
    for (const QJsonValue &wv : warnings) {
        const QJsonObject wo = wv.toObject();
        if (wo.value(QStringLiteral("code")).toString() != code)
            continue;
        if (reasonFilter.isEmpty())
            return true;
        if (wo.value(QStringLiteral("details")).toObject().value(QStringLiteral("reason")).toString()
            == reasonFilter) {
            return true;
        }
    }
    return false;
}

MultiLayer *findMultiLayer203(ApplicationWindow *win, const QString &name)
{
    for (MyWidget *mw : win->windowsList()) {
        if (mw && mw->name() == name && mw->inherits("MultiLayer"))
            return static_cast<MultiLayer *>(mw);
    }
    return nullptr;
}

int countOuterBorderInkPixels203(const QImage &img)
{
    if (img.isNull() || img.width() < 4 || img.height() < 4)
        return -1;
    const QImage rgb = img.convertToFormat(QImage::Format_RGB32);
    const int w = rgb.width();
    const int h = rgb.height();
    int ink = 0;
    auto isInk = [](QRgb px) {
        return qRed(px) < 245 || qGreen(px) < 245 || qBlue(px) < 245;
    };
    const QRgb *topRow = reinterpret_cast<const QRgb *>(rgb.constScanLine(0));
    const QRgb *botRow = reinterpret_cast<const QRgb *>(rgb.constScanLine(h - 1));
    for (int x = 0; x < w; ++x) {
        if (isInk(topRow[x]))
            ++ink;
        if (isInk(botRow[x]))
            ++ink;
    }
    for (int y = 1; y < h - 1; ++y) {
        const QRgb *row = reinterpret_cast<const QRgb *>(rgb.constScanLine(y));
        if (isInk(row[0]))
            ++ink;
        if (isInk(row[w - 1]))
            ++ink;
    }
    return ink;
}

bool verifyBandOrdering203(Graph *g, const QString &srcTitle, const QString &fitTitle)
{
    if (!g)
        return false;
    QwtPlotCurve *cFit = g->curve(fitTitle);
    QwtPlotCurve *cPredHi = g->curve(srcTitle + QStringLiteral("_PredUpper"));
    QwtPlotCurve *cPredLo = g->curve(srcTitle + QStringLiteral("_PredLower"));
    QwtPlotCurve *cConfHi = g->curve(srcTitle + QStringLiteral("_ConfUpper"));
    QwtPlotCurve *cConfLo = g->curve(srcTitle + QStringLiteral("_ConfLower"));
    if (!cFit || !cPredHi || !cPredLo || !cConfHi || !cConfLo)
        return false;
    const int n = cFit->dataSize();
    if (n < 2 || cPredHi->dataSize() != n || cPredLo->dataSize() != n || cConfHi->dataSize() != n
        || cConfLo->dataSize() != n)
        return false;
    for (int i = 0; i < n; ++i) {
        const double pl = cPredLo->y(i);
        const double cl = cConfLo->y(i);
        const double fy = cFit->y(i);
        const double cu = cConfHi->y(i);
        const double pu = cPredHi->y(i);
        if (!std::isfinite(pl) || !std::isfinite(cl) || !std::isfinite(fy) || !std::isfinite(cu)
            || !std::isfinite(pu))
            return false;
        if (!(pl <= cl + 1e-9 && cl <= fy + 1e-9 && fy <= cu + 1e-9 && cu <= pu + 1e-9))
            return false;
    }
    return true;
}

bool runFitDialogModel203(ApplicationWindow *app, Graph *g, const QString &modelName,
                          bool confBand, bool predBand, int polyOrder = -1)
{
    FitDialog dlg(app);
    dlg.setAttribute(Qt::WA_DontShowOnScreen, true);
    dlg.setGraph(g);
    if (!dlg.jumpToModel(modelName)) {
        const QList<QListWidget *> lists = dlg.findChildren<QListWidget *>();
        if (lists.size() < 2)
            return false;
        QListWidget *catList = lists.at(0);
        QListWidget *fnList = lists.at(1);
        catList->setCurrentRow(1);
        const QList<QListWidgetItem *> hits = fnList->findItems(modelName, Qt::MatchExactly);
        if (hits.isEmpty())
            return false;
        fnList->setCurrentItem(hits.first());
    }
    if (polyOrder > 0) {
        if (auto *orderSpin = dlg.findChild<QSpinBox *>(QStringLiteral("fitPolynomOrderSpin")))
            orderSpin->setValue(polyOrder);
    }
    dlg.showFitPage();
    if (auto *cbConf = dlg.findChild<QCheckBox *>(QStringLiteral("fitConfBandCheck")))
        cbConf->setChecked(confBand);
    else
        return false;
    if (auto *cbPred = dlg.findChild<QCheckBox *>(QStringLiteral("fitPredBandCheck")))
        cbPred->setChecked(predBand);
    else
        return false;
    if (auto *btnOk = dlg.findChild<QPushButton *>(QStringLiteral("fitConvergeButton")))
        btnOk->click();
    else
        dlg.accept();
    dlg.close();
    pump203(30);
    return true;
}

Table *createBodeTable203(ApplicationWindow *win, const QString &name, bool crossCorners)
{
    Table *t = win->newTable(name, 15, 3);
    if (!t)
        return nullptr;
    t->setColName(0, QStringLiteral("Freq"));
    t->setColName(1, QStringLiteral("Z_mag"));
    t->setColName(2, QStringLiteral("Phase_deg"));
    for (int i = 0; i < 15; ++i) {
        const double f = 0.3 * std::pow(10.0, double(i) / 2.0);
        double z = 100.0 / std::sqrt(1.0 + std::pow(f / 100.0, 2.0)) + 10.0;
        double ph = -std::atan(f / 100.0) * 180.0 / 3.14159265358979323846;
        if (crossCorners) {
            z = 10.0 + 900.0 * std::pow(double(14 - i) / 14.0, 2.0);
            if (i == 0)
                z = 1000.0;
            if (i == 14)
                z = 10.0;
            ph = -90.0 + 90.0 * (double(i) / 14.0);
        }
        t->setCell(i, 0, f);
        t->setCell(i, 1, z);
        t->setCell(i, 2, ph);
    }
    return t;
}

void run203aIsij85BodeAllEdgeCjk()
{
    QTemporaryDir tmpDir;
    CHECK203(tmpDir.isValid(), "a: temp dir");
    AppOwner203 app(new ApplicationWindow());
    if (app.win) {
        app.win->resize(1440, 1000);
        pump203(25);
    }
    PythonAutomationServer srv(app.win);
    Rpc203 rpc{ &srv };

    Table *t = createBodeTable203(app.win, QStringLiteral("Bode203a"), false);
    CHECK203(t != nullptr, "a: table");
    const QString gName = graphName203(rpc.call(
            QStringLiteral("plot.double_y"),
            QJsonObject{ { QStringLiteral("table"), t->name() },
                         { QStringLiteral("x_col"), QStringLiteral("Freq") },
                         { QStringLiteral("y1_col"), QStringLiteral("Z_mag") },
                         { QStringLiteral("y2_col"), QStringLiteral("Phase_deg") } }));
    CHECK203(!gName.isEmpty(), "a: plot.double_y");
    rpc.call(QStringLiteral("graph.set_axis"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("axis"), QStringLiteral("x") },
                          { QStringLiteral("scale"), QStringLiteral("log10") },
                          { QStringLiteral("title"),
                            QStringLiteral("交流周波数 <i>f</i> / Hz (対数スケール全辺余白検証)") } });
    rpc.call(QStringLiteral("graph.set_axis"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("axis"), QStringLiteral("y") },
                          { QStringLiteral("scale"), QStringLiteral("log10") },
                          { QStringLiteral("title"),
                            QStringLiteral("インピーダンス絶対値 |Z| / Ω (左軸外縁クリアランス)") } });
    rpc.call(QStringLiteral("graph.set_axis"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("axis"), QStringLiteral("right") },
                          { QStringLiteral("title"),
                            QStringLiteral("位相角 <i>θ</i> / deg (右軸+90°回転タイトル外縁検証)") } });
    rpc.call(QStringLiteral("graph.set_axis"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("axis"), QStringLiteral("top") },
                          { QStringLiteral("title"),
                            QStringLiteral("上部補助軸の長い日本語タイトル配置クリアランス検証") } });
    rpc.call(QStringLiteral("graph.set_title"),
             QJsonObject{
                     { QStringLiteral("graph"), gName },
                     { QStringLiteral("title"),
                       QStringLiteral("電気化学インピーダンス分光 (EIS) ボード線図:\n複数行日本語グラフタイトルおよび全辺軸タイトルの外縁クリアランス同時検証") } });
    rpc.call(QStringLiteral("graph.apply_style_preset"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("preset"), QStringLiteral("isij_85mm") } });

    MultiLayer *ml = findMultiLayer203(app.win, gName);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    CHECK203(ml && g, "a: MultiLayer/Graph");

    const QJsonObject al = rpc.call(QStringLiteral("graph.auto_layout"),
                                    QJsonObject{ { QStringLiteral("graph"), gName } });
    CHECK203(!al.contains(QStringLiteral("error")), "a: auto_layout error: " << compact203(al));
    const QJsonObject insp = rpc.call(QStringLiteral("graph.inspect"),
                                      QJsonObject{ { QStringLiteral("graph"), gName } })
                                     .value(QStringLiteral("result"))
                                     .toObject();
    CHECK203(insp.value(QStringLiteral("healthy")).toBool(false),
             "a: post-auto_layout inspect not healthy: " << compact203(insp));
    const LayoutLint::Report postLint = LayoutLint::check(ml);
    CHECK203(postLint.isClean(),
             "a: post-auto_layout LayoutLint not clean: "
                     << postLint.logLines().join(QStringLiteral(" | ")).toStdString());

    const QString png300 = tmpDir.filePath(QStringLiteral("203a_300.png"));
    const QString png600 = tmpDir.filePath(QStringLiteral("203a_600.png"));
    const QString pdfPath = tmpDir.filePath(QStringLiteral("203a.pdf"));
    rpc.call(QStringLiteral("graph.export"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("path"), png300 },
                          { QStringLiteral("dpi"), 300 } });
    rpc.call(QStringLiteral("graph.export"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("path"), png600 },
                          { QStringLiteral("dpi"), 600 } });
    rpc.call(QStringLiteral("graph.export"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("path"), pdfPath } });
    CHECK203(countOuterBorderInkPixels203(QImage(png300)) == 0, "a: 300dpi PNG border ink != 0");
    CHECK203(countOuterBorderInkPixels203(QImage(png600)) == 0, "a: 600dpi PNG border ink != 0");
    CHECK203(QFileInfo(pdfPath).size() > 1024, "a: PDF export failed/empty");

    // Verify LayoutLint + graph.inspect catch top-edge GraphTitle overflow and auto_layout() re-heals it
    if (ml && g) {
        const QRect healedFrame = MultiLayer::layerFrameRect(g);
        MultiLayer::setLayerFrameRect(g, healedFrame.translated(0, -45));
        g->replot();
        const LayoutLint::Report overLint = LayoutLint::check(ml);
        bool sawTitleOverflow = false;
        for (const LayoutLint::Problem &p : overLint.problems) {
            if (p.element.kind == LayoutLint::ElementKind::GraphTitle
                && (p.kind == LayoutLint::ProblemKind::OutsidePage
                    || p.kind == LayoutLint::ProblemKind::Clipped)) {
                sawTitleOverflow = true;
            }
        }
        CHECK203(sawTitleOverflow,
                 "a: expected LayoutLint to catch pushed-up GraphTitle overflow; logs="
                         << overLint.logLines().join(QStringLiteral(" | ")).toStdString());
        const QJsonObject overInsp = rpc.call(QStringLiteral("graph.inspect"),
                                              QJsonObject{ { QStringLiteral("graph"), gName } })
                                             .value(QStringLiteral("result"))
                                             .toObject();
        CHECK203(hasWarningCode203(overInsp.value(QStringLiteral("warnings")).toArray(),
                                   QStringLiteral("GRAPH_TITLE_CLIPPED")),
                 "a: expected graph.inspect to surface GRAPH_TITLE_CLIPPED");
        rpc.call(QStringLiteral("graph.auto_layout"),
                 QJsonObject{ { QStringLiteral("graph"), gName } });
        const QJsonObject rehealedInsp = rpc.call(QStringLiteral("graph.inspect"),
                                                  QJsonObject{ { QStringLiteral("graph"), gName } })
                                                 .value(QStringLiteral("result"))
                                                 .toObject();
        CHECK203(rehealedInsp.value(QStringLiteral("healthy")).toBool(false),
                 "a: rehealed inspect not healthy: " << compact203(rehealedInsp));
        CHECK203(LayoutLint::check(ml).isClean(), "a: rehealed LayoutLint not clean");
    }
}

void run203bLabSlideLegendOutsideRight()
{
    QTemporaryDir tmpDir;
    CHECK203(tmpDir.isValid(), "b: temp dir");
    AppOwner203 app(new ApplicationWindow());
    if (app.win) {
        app.win->resize(1440, 1000);
        pump203(25);
    }
    PythonAutomationServer srv(app.win);
    Rpc203 rpc{ &srv };

    Table *t = createBodeTable203(app.win, QStringLiteral("Bode203b"), true);
    CHECK203(t != nullptr, "b: table");
    // Long legend entries: the outside_right legend must be wider than what the 83.3 mm page
    // leaves beside the axes, so it really runs off the page. With the short "Z_mag" /
    // "Phase_deg" entries it fits once the axis titles no longer word-wrap (Plot::setAxisTitle);
    // before that the page overflow came from wrapped CJK axis titles collapsing the canvas.
    if (t) {
        t->setColName(1, QStringLiteral("Impedance_Magnitude_Ohm_Working_Electrode_A"));
        t->setColName(2, QStringLiteral("Phase_Angle_Degrees_Lag_Working_Electrode_A"));
    }
    const QString gName = graphName203(rpc.call(
            QStringLiteral("plot.double_y"),
            QJsonObject{ { QStringLiteral("table"), t ? t->name() : QString() },
                         { QStringLiteral("x_col"), QStringLiteral("Freq") },
                         { QStringLiteral("y1_col"), QStringLiteral("Impedance_Magnitude_Ohm_Working_Electrode_A") },
                         { QStringLiteral("y2_col"), QStringLiteral("Phase_Angle_Degrees_Lag_Working_Electrode_A") } }));
    CHECK203(!gName.isEmpty(), "b: plot.double_y");
    rpc.call(QStringLiteral("graph.set_axis"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("axis"), QStringLiteral("x") },
                          { QStringLiteral("scale"), QStringLiteral("log10") },
                          { QStringLiteral("title"),
                            QStringLiteral("交流周波数 <i>f</i> / Hz (対数スケール全辺余白検証)") } });
    rpc.call(QStringLiteral("graph.set_axis"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("axis"), QStringLiteral("y") },
                          { QStringLiteral("scale"), QStringLiteral("log10") },
                          { QStringLiteral("title"),
                            QStringLiteral("インピーダンス絶対値 |Z| / Ω (左軸外縁クリアランス)") } });
    rpc.call(QStringLiteral("graph.set_axis"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("axis"), QStringLiteral("right") },
                          { QStringLiteral("title"),
                            QStringLiteral("位相角 <i>θ</i> / deg (右軸+90°回転タイトル外縁検証)") } });
    rpc.call(QStringLiteral("graph.set_axis"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("axis"), QStringLiteral("top") },
                          { QStringLiteral("title"),
                            QStringLiteral("上部補助軸の長い日本語タイトル配置クリアランス検証") } });
    rpc.call(QStringLiteral("graph.set_title"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("title"),
                            QStringLiteral("電気化学インピーダンス分光 (EIS) ボード線図") } });
    rpc.call(QStringLiteral("graph.apply_style_preset"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("preset"), QStringLiteral("lab_slide_83mm") } });

    MultiLayer *ml = findMultiLayer203(app.win, gName);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    CHECK203(ml && g, "b: MultiLayer/Graph");
    if (ml && g) {
        // Force LegendOutsideRight on narrow 83.3 mm page to confirm graph.inspect() surfaces LEGEND_CLIPPED (outside_page)
        g->placeLegendAnchor(Graph::LegendOutsideRight);
        g->replot();
        const LayoutLint::Report preLint = LayoutLint::check(ml);
        bool lintOutsideLeg = false;
        for (const LayoutLint::Problem &p : preLint.problems) {
            if (p.element.kind == LayoutLint::ElementKind::Legend
                && p.kind == LayoutLint::ProblemKind::OutsidePage) {
                lintOutsideLeg = true;
            }
        }
        CHECK203(lintOutsideLeg, "b: expected LayoutLint to catch Legend OutsidePage");
        const QJsonObject preInsp = rpc.call(QStringLiteral("graph.inspect"),
                                             QJsonObject{ { QStringLiteral("graph"), gName } })
                                            .value(QStringLiteral("result"))
                                            .toObject();
        CHECK203(!preInsp.value(QStringLiteral("healthy")).toBool(true)
                         && hasWarningCode203(preInsp.value(QStringLiteral("warnings")).toArray(),
                                              QStringLiteral("LEGEND_CLIPPED"),
                                              QStringLiteral("outside_page")),
                 "b: graph.inspect missed LEGEND_CLIPPED outside_page: " << compact203(preInsp));
    }

    const QJsonObject al = rpc.call(QStringLiteral("graph.auto_layout"),
                                    QJsonObject{ { QStringLiteral("graph"), gName } });
    CHECK203(!al.contains(QStringLiteral("error")), "b: auto_layout error: " << compact203(al));
    const QJsonObject insp = rpc.call(QStringLiteral("graph.inspect"),
                                      QJsonObject{ { QStringLiteral("graph"), gName } })
                                     .value(QStringLiteral("result"))
                                     .toObject();
    CHECK203(insp.value(QStringLiteral("healthy")).toBool(false),
             "b: post-auto_layout inspect not healthy: " << compact203(insp));
    const LayoutLint::Report postLint = LayoutLint::check(ml);
    CHECK203(postLint.isClean(),
             "b: post-auto_layout LayoutLint not clean: "
                     << postLint.logLines().join(QStringLiteral(" | ")).toStdString());

    const QString png600 = tmpDir.filePath(QStringLiteral("203b_600.png"));
    rpc.call(QStringLiteral("graph.export"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("path"), png600 },
                          { QStringLiteral("dpi"), 600 } });
    CHECK203(countOuterBorderInkPixels203(QImage(png600)) == 0, "b: 600dpi PNG border ink != 0");
}

void run203cLabSlideDateTimeAxisTitleClip()
{
    QTemporaryDir tmpDir;
    CHECK203(tmpDir.isValid(), "c: temp dir");
    AppOwner203 app(new ApplicationWindow());
    if (app.win) {
        app.win->resize(1440, 1000);
        pump203(25);
    }
    PythonAutomationServer srv(app.win);
    Rpc203 rpc{ &srv };

    const QString tblName = QStringLiteral("Dt203c");
    rpc.call(QStringLiteral("table.create"),
             QJsonObject{ { QStringLiteral("name"), tblName },
                          { QStringLiteral("rows"), 50 },
                          { QStringLiteral("cols"), 2 },
                          { QStringLiteral("col_names"),
                            QJsonArray{ QStringLiteral("Time"), QStringLiteral("Temp") } } });
    QJsonArray times, temps;
    for (int i = 0; i < 50; ++i) {
        const int day = 1 + i / 24;
        const int hr = i % 24;
        times.append(QStringLiteral("2026-12-%1 %2:00")
                             .arg(day, 2, 10, QLatin1Char('0'))
                             .arg(hr, 2, 10, QLatin1Char('0')));
        temps.append(20.0 + 5.0 * std::sin(double(i) / 6.0));
    }
    rpc.call(QStringLiteral("table.set_column_data"),
             QJsonObject{ { QStringLiteral("table"), tblName },
                          { QStringLiteral("col"), QStringLiteral("Time") },
                          { QStringLiteral("data"), times },
                          { QStringLiteral("mode"), QStringLiteral("datetime") },
                          { QStringLiteral("format"), QStringLiteral("yyyy-MM-dd HH:mm") } });
    rpc.call(QStringLiteral("table.set_column_data"),
             QJsonObject{ { QStringLiteral("table"), tblName },
                          { QStringLiteral("col"), QStringLiteral("Temp") },
                          { QStringLiteral("data"), temps } });

    const QString gName = graphName203(rpc.call(
            QStringLiteral("plot.xy"),
            QJsonObject{ { QStringLiteral("table"), tblName },
                         { QStringLiteral("x_col"), QStringLiteral("Time") },
                         { QStringLiteral("y_cols"), QJsonArray{ QStringLiteral("Temp") } } }));
    CHECK203(!gName.isEmpty(), "c: plot.xy");
    rpc.call(QStringLiteral("graph.apply_style_preset"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("preset"), QStringLiteral("lab_slide_83mm") } });

    MultiLayer *ml = findMultiLayer203(app.win, gName);
    Graph *g = ml ? ml->activeGraph() : nullptr;
    CHECK203(ml && g, "c: MultiLayer/Graph");
    if (g) {
        g->setLabelsDateTimeFormat(
                QwtPlot::xBottom, Graph::AxisType::DateTime,
                g->axisFormatInfo(QwtPlot::xBottom).section(QLatin1Char(';'), 0, 0)
                        + QStringLiteral(";yyyy-MM-dd HH:mm"));
        g->replot();
    }
    const QString xTitle = QStringLiteral("測定日時 (yyyy-MM-dd HH:mm)");
    rpc.call(QStringLiteral("graph.set_axis"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("axis"), QStringLiteral("x") },
                          { QStringLiteral("title"), xTitle } });

    // Before auto_layout: unwrapped horizontal title overflows QwtScaleWidget titleRect and MUST be caught
    const LayoutLint::Report preLint = LayoutLint::check(ml);
    bool preLintAxisClip = false;
    for (const LayoutLint::Problem &p : preLint.problems) {
        if (p.element.kind == LayoutLint::ElementKind::AxisTitle && p.element.axis == QwtPlot::xBottom
            && p.kind == LayoutLint::ProblemKind::Clipped) {
            preLintAxisClip = true;
        }
    }
    CHECK203(preLintAxisClip, "c: LayoutLint failed to catch horizontal DateTime AxisTitle clipping");
    const QJsonObject preInsp = rpc.call(QStringLiteral("graph.inspect"),
                                         QJsonObject{ { QStringLiteral("graph"), gName } })
                                        .value(QStringLiteral("result"))
                                        .toObject();
    CHECK203(hasWarningCode203(preInsp.value(QStringLiteral("warnings")).toArray(),
                               QStringLiteral("AXIS_TITLE_CLIPPED")),
             "c: graph.inspect failed to catch AXIS_TITLE_CLIPPED before auto_layout");

    // After auto_layout: healed cleanly
    const QJsonObject al = rpc.call(QStringLiteral("graph.auto_layout"),
                                    QJsonObject{ { QStringLiteral("graph"), gName } });
    CHECK203(!al.contains(QStringLiteral("error")), "c: auto_layout error: " << compact203(al));
    const QJsonObject insp = rpc.call(QStringLiteral("graph.inspect"),
                                      QJsonObject{ { QStringLiteral("graph"), gName } })
                                     .value(QStringLiteral("result"))
                                     .toObject();
    CHECK203(insp.value(QStringLiteral("healthy")).toBool(false),
             "c: post-auto_layout inspect not healthy: " << compact203(insp));
    const LayoutLint::Report postLint = LayoutLint::check(ml);
    CHECK203(postLint.isClean(),
             "c: post-auto_layout LayoutLint not clean: "
                     << postLint.logLines().join(QStringLiteral(" | ")).toStdString());
    if (g && g->plotWidget()) {
        CHECK203(g->axisTitle(QwtPlot::xBottom) == xTitle,
                 "c: X-axis title altered unexpectedly: "
                         << g->axisTitle(QwtPlot::xBottom).toStdString());
    }

    const QString png600 = tmpDir.filePath(QStringLiteral("203c_600.png"));
    rpc.call(QStringLiteral("graph.export"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("path"), png600 },
                          { QStringLiteral("dpi"), 600 } });
    CHECK203(countOuterBorderInkPixels203(QImage(png600)) == 0, "c: 600dpi PNG border ink != 0");
}

void run203dKissingerPresetCollapseAndIsij175Alias()
{
    QTemporaryDir tmpDir;
    CHECK203(tmpDir.isValid(), "d: temp dir");
    AppOwner203 app(new ApplicationWindow());
    if (app.win) {
        app.win->resize(1440, 1000);
        pump203(25);
    }
    PythonAutomationServer srv(app.win);
    Rpc203 rpc{ &srv };

    Table *t = app.win->newTable(QStringLiteral("Kis203d"), 4, 2);
    CHECK203(t != nullptr, "d: table");
    t->setColName(0, QStringLiteral("Beta"));
    t->setColName(1, QStringLiteral("TpC"));
    const double betas[4] = { 2.0, 5.0, 10.0, 20.0 };
    const double tps[4] = { 215.0, 228.0, 239.0, 251.0 };
    for (int i = 0; i < 4; ++i) {
        t->setCell(i, 0, betas[i]);
        t->setCell(i, 1, tps[i]);
    }
    const QJsonObject kisResp = rpc.call(
            QStringLiteral("curvemath.kissinger"),
            QJsonObject{ { QStringLiteral("table"), t->name() },
                         { QStringLiteral("rate_col"), QStringLiteral("Beta") },
                         { QStringLiteral("temp_col"), QStringLiteral("TpC") },
                         { QStringLiteral("temp_in_celsius"), true } });
    const QString gName = graphName203(kisResp);
    CHECK203(!gName.isEmpty(), "d: curvemath.kissinger failed: " << compact203(kisResp));

    rpc.call(QStringLiteral("graph.apply_style_preset"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("preset"), QStringLiteral("lab_slide_83mm") } });
    rpc.call(QStringLiteral("graph.set_title"),
             QJsonObject{
                     { QStringLiteral("graph"), gName },
                     { QStringLiteral("title"),
                       QStringLiteral("Kissinger 法による結晶化活性化エネルギー解析 (10, 20, 40, 80 K/min)") } });
    rpc.call(QStringLiteral("graph.auto_layout"),
             QJsonObject{ { QStringLiteral("graph"), gName } });
    // Re-apply lab_slide_83mm just like pptx.py / preset re-application
    rpc.call(QStringLiteral("graph.apply_style_preset"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("preset"), QStringLiteral("lab_slide_83mm") } });

    const QJsonObject insp = rpc.call(QStringLiteral("graph.inspect"),
                                      QJsonObject{ { QStringLiteral("graph"), gName } })
                                     .value(QStringLiteral("result"))
                                     .toObject();
    const QJsonArray canvasArr =
            insp.value(QStringLiteral("layers")).toArray().at(0).toObject().value(QStringLiteral("canvas_rect_px")).toArray();
    CHECK203(canvasArr.size() == 4, "d: missing canvas_rect_px");
    if (canvasArr.size() == 4) {
        const int cw = canvasArr.at(2).toInt();
        const int ch = canvasArr.at(3).toInt();
        CHECK203(cw >= 180 && ch >= 180,
                 "d: Kissinger canvas collapsed after re-applying lab_slide_83mm: " << cw << "x"
                                                                                    << ch);
        CHECK203(std::abs(cw - ch) <= 2,
                 "d: Kissinger square canvas broken: " << cw << "x" << ch);
    }

    const QString png600 = tmpDir.filePath(QStringLiteral("203d_600.png"));
    rpc.call(QStringLiteral("graph.export"),
             QJsonObject{ { QStringLiteral("graph"), gName },
                          { QStringLiteral("path"), png600 },
                          { QStringLiteral("dpi"), 600 } });
    CHECK203(countOuterBorderInkPixels203(QImage(png600)) == 0, "d: 600dpi PNG border ink != 0");

    // #719 #2: "isij_175mm" alias in graph.apply_style_preset must resolve to journal_2col_175mm (175x85 mm, 600 dpi)
    const QJsonObject aliasResp = rpc.call(
            QStringLiteral("graph.apply_style_preset"),
            QJsonObject{ { QStringLiteral("graph"), gName },
                         { QStringLiteral("preset"), QStringLiteral("isij_175mm") } });
    CHECK203(!aliasResp.contains(QStringLiteral("error")),
             "d: apply_style_preset('isij_175mm') failed: " << compact203(aliasResp));
    const QJsonObject aliasInsp = rpc.call(QStringLiteral("graph.inspect"),
                                           QJsonObject{ { QStringLiteral("graph"), gName } })
                                          .value(QStringLiteral("result"))
                                          .toObject();
    const QJsonObject pageObj = aliasInsp.value(QStringLiteral("page")).toObject();
    CHECK203(std::abs(pageObj.value(QStringLiteral("width")).toDouble() - 175.0) < 0.2
                     && std::abs(pageObj.value(QStringLiteral("height")).toDouble() - 85.0) < 0.2
                     && pageObj.value(QStringLiteral("dpi")).toInt() == 600,
             "d: isij_175mm page mismatch: " << compact203(pageObj));
}

void run203eFitBandsRpcSaveOpenRecalc()
{
    QTemporaryDir tmpDir;
    CHECK203(tmpDir.isValid(), "e: temp dir");

    struct CaseSpec
    {
        QString tag;
        QString model;
        int polyOrder;
    };
    const QVector<CaseSpec> cases = {
        { QStringLiteral("expdec1"), QStringLiteral("ExpDec1"), -1 },
        { QStringLiteral("poly2"), QStringLiteral("Polynomial"), 2 },
    };

    for (const CaseSpec &cs : cases) {
        const QString prjPath = tmpDir.filePath(QStringLiteral("fit_203e_%1.sciprj").arg(cs.tag));
        const QString tblName = QStringLiteral("T203_%1").arg(cs.tag);
        const QString srcTitle = tblName + QStringLiteral("_Y");
        QString graphName;
        QString primaryFitTitle;

        {
            AppOwner203 app(new ApplicationWindow());
            PythonAutomationServer srv(app.win);
            Rpc203 rpc{ &srv };

            Table *t = app.win->newTable(tblName, 12, 2);
            t->setColName(0, QStringLiteral("X"));
            t->setColName(1, QStringLiteral("Y"));
            t->setColPlotDesignation(0, SciDAVis::X);
            t->setColPlotDesignation(1, SciDAVis::Y);
            for (int r = 0; r < 12; ++r) {
                const double x = double(r);
                const double y = (cs.polyOrder > 0)
                        ? (2.0 + 1.5 * x + 0.4 * x * x + ((r % 2 == 0) ? 0.3 : -0.3))
                        : (5.0 + 70.0 * std::exp(-x / 3.0) + ((r % 2 == 0) ? 0.4 : -0.4));
                t->setCell(r, 0, x);
                t->setCell(r, 1, y);
            }
            MultiLayer *ml = app.win->multilayerPlot(t, QStringList{ srcTitle }, Graph::Scatter);
            Graph *g = ml ? ml->activeGraph() : nullptr;
            CHECK203(ml && g && g->curves() == 1, "e(" << cs.tag.toStdString() << "): initial plot");
            if (!ml || !g)
                continue;
            graphName = ml->name();

            CHECK203(runFitDialogModel203(app.win, g, cs.model, true, true, cs.polyOrder),
                     "e(" << cs.tag.toStdString() << "): FitDialog failed");
            CHECK203(g->curves() == 6 && g->shadedBandCount() == 2,
                     "e(" << cs.tag.toStdString() << "): expected 6 curves / 2 bands, got "
                          << g->curves() << "/" << g->shadedBandCount());
            primaryFitTitle = g->curve(1) ? g->curve(1)->title().text() : QString();
            CHECK203(!primaryFitTitle.isEmpty(),
                     "e(" << cs.tag.toStdString() << "): missing primary fit curve");

            // Save via real RPC app.save_project (runs sanitizeGraphFunctionCurves!)
            const QJsonObject saveResp = rpc.call(QStringLiteral("app.save_project"),
                                                  QJsonObject{ { QStringLiteral("path"), prjPath } });
            CHECK203(!saveResp.contains(QStringLiteral("error")),
                     "e(" << cs.tag.toStdString()
                          << "): app.save_project failed: " << compact203(saveResp));

            // Confirm no RpcFitCurve* hidden tables or rewritten DataCurves were created
            int rpcFitTables = 0;
            for (MyWidget *mw : app.win->windowsList()) {
                if (mw && mw->name().startsWith(QLatin1String("RpcFitCurve")))
                    ++rpcFitTables;
            }
            CHECK203(rpcFitTables == 0,
                     "e(" << cs.tag.toStdString()
                          << "): sanitizeGraphFunctionCurves created RpcFitCurve* tables: "
                          << rpcFitTables);
            int fnCurves = 0;
            for (int ci = 0; ci < g->curves(); ++ci) {
                if (dynamic_cast<FunctionCurve *>(g->plotItem(ci)))
                    ++fnCurves;
            }
            CHECK203(fnCurves == 5,
                     "e(" << cs.tag.toStdString()
                          << "): expected 5 FunctionCurves preserved across app.save_project, got "
                          << fnCurves);
        }

        // Reopen in fresh ApplicationWindow via RPC app.open_project and mutate Y[0] = 250.0
        {
            AppOwner203 app2(new ApplicationWindow());
            PythonAutomationServer srv2(app2.win);
            Rpc203 rpc2{ &srv2 };

            const QJsonObject openResp = rpc2.call(QStringLiteral("app.open_project"),
                                                   QJsonObject{ { QStringLiteral("path"), prjPath } });
            CHECK203(!openResp.contains(QStringLiteral("error")),
                     "e(" << cs.tag.toStdString()
                          << "): app.open_project failed: " << compact203(openResp));

            MultiLayer *ml2 = findMultiLayer203(app2.win, graphName);
            Graph *g2 = ml2 ? ml2->activeGraph() : nullptr;
            Table *t2 = app2.win->table(tblName);
            CHECK203(t2 && g2 && g2->curves() == 6 && g2->shadedBandCount() == 2,
                     "e(" << cs.tag.toStdString()
                          << "): reopened state mismatch (curves=" << (g2 ? g2->curves() : -1)
                          << ")");
            if (!t2 || !g2)
                continue;

            int rpcFitTablesAfterOpen = 0;
            for (MyWidget *mw : app2.win->windowsList()) {
                if (mw && mw->name().startsWith(QLatin1String("RpcFitCurve")))
                    ++rpcFitTablesAfterOpen;
            }
            CHECK203(rpcFitTablesAfterOpen == 0,
                     "e(" << cs.tag.toStdString()
                          << "): reopened project had RpcFitCurve* tables: "
                          << rpcFitTablesAfterOpen);

            const double y0Before =
                    g2->curve(primaryFitTitle) ? g2->curve(primaryFitTitle)->y(0) : 0.0;
            const QJsonObject setResp = rpc2.call(QStringLiteral("table.set_cell"),
                                                  QJsonObject{ { QStringLiteral("table"), tblName },
                                                               { QStringLiteral("row"), 0 },
                                                               { QStringLiteral("col"),
                                                                 QStringLiteral("Y") },
                                                               { QStringLiteral("value"), 250.0 } });
            CHECK203(!setResp.contains(QStringLiteral("error")),
                     "e(" << cs.tag.toStdString()
                          << "): table.set_cell failed: " << compact203(setResp));
            pump203(50);

            CHECK203(g2->curves() == 6 && g2->shadedBandCount() == 2,
                     "e(" << cs.tag.toStdString()
                          << "): orphaned CI/PI curves after reload + Y[0]=250! curves="
                          << g2->curves() << ", bands=" << g2->shadedBandCount());
            QwtPlotCurve *cFitAfter = g2->curve(primaryFitTitle);
            CHECK203(cFitAfter && cFitAfter->y(0) > y0Before + 15.0,
                     "e(" << cs.tag.toStdString()
                          << "): primary fit curve did not update on Y[0]=250 (before="
                          << y0Before << ", after=" << (cFitAfter ? cFitAfter->y(0) : -1.0) << ")");
            CHECK203(verifyBandOrdering203(g2, srcTitle, primaryFitTitle),
                     "e(" << cs.tag.toStdString()
                          << "): CI/PI band ordering invalid after reload + Y[0]=250");
        }
    }
}

} // namespace

int runSuite203R10LayoutPresetAndFitSaveFixes(ApplicationWindow * /*mw*/)
{
    g203Failures = 0;
    std::cout << "[INFO] Running Suite 203: R10 LayoutLint, style presets, and Fit CI/PI save/reload fixes..."
              << std::endl;

    run203aIsij85BodeAllEdgeCjk();
    run203bLabSlideLegendOutsideRight();
    run203cLabSlideDateTimeAxisTitleClip();
    run203dKissingerPresetCollapseAndIsij175Alias();
    run203eFitBandsRpcSaveOpenRecalc();

    if (g203Failures == 0) {
        std::cout << "[PASS] Suite 203: All checks passed" << std::endl;
        return 0;
    }
    std::cerr << "[FAIL] Suite 203: " << g203Failures << " failure(s)" << std::endl;
    return 1;
}
