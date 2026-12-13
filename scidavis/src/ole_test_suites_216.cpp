/***************************************************************************
    File                 : ole_test_suites_216.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 216 (#922):
                           1) LayoutLint::check and graph.inspect detect touching
                              or sub-3px-gap horizontal tick labels (including
                              linked xTop layers such as Arrhenius 1000 & 700).
                           2) 2x2 isij_175mm merge (AA7075 + KocksMecking +
                              Arrhenius + WeibullMLE) and solo isij_85mm /
                              lab_slide_83mm prune crowded linked xTop ticks
                              while preserving FormulaLinkedScaleEngine and
                              exporting clean 300-DPI PNGs.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "CurveMathTools.h"
#include "Graph.h"
#include "LayoutLint.h"
#include "MultiLayer.h"
#include "Plot.h"
#include "PythonAutomationServer.h"
#include "Table.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QResizeEvent>
#include <QTemporaryDir>
#include <qwt_plot.h>
#include <qwt_scale_div.h>
#include <qwt_scale_draw.h>
#include <qwt_scale_widget.h>
#include <qwt_text.h>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

namespace {

int g216Failures = 0;

#define CHECK216(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 216" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g216Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump216(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

struct AppOwner216
{
    ApplicationWindow *win = nullptr;
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    explicit AppOwner216(ApplicationWindow *w)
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
            win->resize(1600, 1100);
            win->show();
            pump216(25);
        }
    }
    ~AppOwner216()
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
    AppOwner216(const AppOwner216 &) = delete;
    AppOwner216 &operator=(const AppOwner216 &) = delete;
};

struct Rpc216
{
    PythonAutomationServer *srv = nullptr;
    int id = 21600;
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

std::string compact216(const QJsonObject &o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

bool hasWarnCode216(const QJsonArray &warnings, const QString &code,
                    const QString &axisFilter = QString())
{
    for (const QJsonValue &wv : warnings) {
        const QJsonObject wo = wv.toObject();
        if (wo.value(QStringLiteral("code")).toString() != code)
            continue;
        if (axisFilter.isEmpty()
            || wo.value(QStringLiteral("details"))
                       .toObject()
                       .value(QStringLiteral("axis"))
                       .toString()
                    == axisFilter) {
            return true;
        }
    }
    return false;
}

double minHorizTickGapPx216(Graph *g, int ax, int *tickCountOut = nullptr)
{
    if (!g || !g->plotWidget())
        return 1e9;
    Plot *plt = g->plotWidget();
    plt->updateLayout();
    if (QwtScaleWidget *sw = plt->axisWidget(ax)) {
        QResizeEvent re(sw->size(), sw->size());
        QCoreApplication::sendEvent(sw, &re);
    }
    const QwtScaleDiv *sdiv = plt->axisScaleDiv(ax);
    const QwtScaleDraw *sd = plt->axisScaleDraw(ax);
    if (!sdiv || !sd)
        return 1e9;
    const QwtScaleWidget *sw = plt->axisWidget(ax);
    const QFont fnt = sw ? sw->font() : plt->displayFont(g->axisFont(ax));
    const double lo = std::min(sdiv->lowerBound(), sdiv->upperBound());
    const double hi = std::max(sdiv->lowerBound(), sdiv->upperBound());
    const double eps = std::max(1e-12, 1e-7 * (hi - lo));

    struct Box
    {
        double px;
        double hw;
    };
    QVector<Box> boxes;
    for (double v : sdiv->ticks(QwtScaleDiv::MajorTick)) {
        if (!std::isfinite(v) || v < lo - eps || v > hi + eps)
            continue;
        const QwtText lbl = sd->label(v);
        if (lbl.text().trimmed().isEmpty())
            continue;
        const double px = double(plt->transform(ax, v));
        const QSizeF lsz = lbl.textSize(fnt);
        const double w = Qt::mightBeRichText(lbl.text()) ? std::max(1.0, lsz.width() - 8.0)
                                                         : lsz.width();
        boxes.append({ px, 0.5 * w });
    }
    if (tickCountOut)
        *tickCountOut = boxes.size();
    if (boxes.size() < 2)
        return 1e9;
    std::sort(boxes.begin(), boxes.end(),
              [](const Box &a, const Box &b) { return a.px < b.px; });
    double minGap = 1e9;
    for (int i = 0; i + 1 < boxes.size(); ++i) {
        const double gap = (boxes[i + 1].px - boxes[i + 1].hw) - (boxes[i].px + boxes[i].hw);
        minGap = std::min(minGap, gap);
    }
    return minGap;
}

int countNonWhitePixels216(const QImage &img)
{
    if (img.isNull() || img.width() <= 0 || img.height() <= 0)
        return 0;
    const QImage rgba = img.convertToFormat(QImage::Format_ARGB32);
    int count = 0;
    for (int y = 0; y < rgba.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(rgba.constScanLine(y));
        for (int x = 0; x < rgba.width(); ++x) {
            const QRgb px = line[x];
            if (qAlpha(px) > 16 && (qRed(px) < 245 || qGreen(px) < 245 || qBlue(px) < 245))
                ++count;
        }
    }
    return count;
}

} // namespace

int runSuite216ArrheniusTopTickSpacingAndLint(ApplicationWindow * /*mw*/)
{
    g216Failures = 0;
    QTemporaryDir tmpDir;
    CHECK216(tmpDir.isValid(), ": QTemporaryDir creation failed");
    const QDir dir(tmpDir.path());

    AppOwner216 app(new ApplicationWindow());
    PythonAutomationServer server(app.win);
    Rpc216 rpc{ &server };

    // Build Celsius Arrhenius dataset (300..1000 C) that triggered 1000/700 touching on 2x2 isij_175mm
    const std::vector<double> tempsC = { 300.0, 400.0, 500.0, 600.0, 750.0, 900.0, 1000.0 };
    Table *tArrC = app.win->newTable(QStringLiteral("T216_ArrC"), int(tempsC.size()), 2);
    CHECK216(tArrC != nullptr, "a: newTable T216_ArrC failed");
    if (tArrC) {
        tArrC->setColName(0, QStringLiteral("TempC"));
        tArrC->setColName(1, QStringLiteral("Rate"));
        tArrC->setColPlotDesignation(0, SciDAVis::X);
        tArrC->setColPlotDesignation(1, SciDAVis::Y);
        for (int r = 0; r < int(tempsC.size()); ++r) {
            const double tc = tempsC[size_t(r)];
            tArrC->setCell(r, 0, tc);
            tArrC->setCell(r, 1, 1e6 * std::exp(-55000.0 / (8.314462618 * (tc + 273.15))));
        }
    }

    // -------------------------------------------------------------------------
    // 216a: Negative detection test - touching / sub-3px gap on linked xTop
    //       must be flagged by BOTH LayoutLint::check() and graph.inspect().
    // -------------------------------------------------------------------------
    {
        const QJsonObject arrResp = rpc.call(
                QStringLiteral("curvemath.arrhenius"),
                QJsonObject{ { QStringLiteral("table"), tArrC->name() },
                             { QStringLiteral("temp_col"), QStringLiteral("TempC") },
                             { QStringLiteral("rate_col"), QStringLiteral("Rate") },
                             { QStringLiteral("temp_in_celsius"), true } });
        CHECK216(!arrResp.contains(QStringLiteral("error")),
                 "a: curvemath.arrhenius failed: " << compact216(arrResp));
        const QString arrName =
                arrResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("graph")).toString();
        MultiLayer *mlNeg = qobject_cast<MultiLayer *>(app.win->window(arrName));
        CHECK216(mlNeg != nullptr && mlNeg->layers() >= 2, "a: Arrhenius linked MultiLayer missing");
        if (mlNeg && mlNeg->layers() >= 2) {
            Graph *topG = mlNeg->layer(2);
            CHECK216(topG != nullptr && topG->linkedParentLayer() != nullptr,
                     "a: linked top layer missing");
            if (topG && topG->plotWidget()) {
                Plot *topPlt = topG->plotWidget();
                topPlt->updateLayout();
                if (QwtScaleWidget *sw = topPlt->axisWidget(QwtPlot::xTop)) {
                    QResizeEvent re(sw->size(), sw->size());
                    QCoreApplication::sendEvent(sw, &re);
                }
                const QwtScaleDiv *curDiv = topPlt->axisScaleDiv(QwtPlot::xTop);
                const QwtScaleDraw *curSd = topPlt->axisScaleDraw(QwtPlot::xTop);
                CHECK216(curDiv != nullptr && curSd != nullptr, "a: top scale div/draw missing");
                if (curDiv && curSd) {
                    // Pick a second tick value whose label sits ~1 px away from 1000 (sub-3px gap, non-overlapping)
                    const QwtScaleWidget *sw = topPlt->axisWidget(QwtPlot::xTop);
                    const QFont fnt = sw ? sw->font() : topPlt->displayFont(topG->axisFont(QwtPlot::xTop));
                    const double w1000 = curSd->label(1000.0).textSize(fnt).width();
                    const double w700 = curSd->label(700.0).textSize(fnt).width();
                    const double px1000 = double(topPlt->transform(QwtPlot::xTop, 1000.0));
                    const double targetPx = px1000 + 0.5 * (w1000 + w700) + 1.0; // +1 px gap (< 3 px)
                    const double closeVal = topPlt->invTransform(QwtPlot::xTop, targetPx);

                    QwtValueList forcedTicks[QwtScaleDiv::NTickTypes];
                    forcedTicks[QwtScaleDiv::MajorTick] << 1000.0 << closeVal << 500.0 << 300.0;
                    QwtScaleDiv forcedDiv(curDiv->lowerBound(), curDiv->upperBound(), forcedTicks);
                    topPlt->setAxisScaleDiv(QwtPlot::xTop, forcedDiv);
                    topPlt->replot();

                    const LayoutLint::Report negLint = LayoutLint::check(mlNeg);
                    bool foundTopTickOverlap = false;
                    for (const LayoutLint::Problem &p : negLint.problems) {
                        if (p.kind == LayoutLint::ProblemKind::Overlap
                            && p.element.kind == LayoutLint::ElementKind::TickLabel
                            && p.other.kind == LayoutLint::ElementKind::TickLabel
                            && p.element.axis == QwtPlot::xTop) {
                            foundTopTickOverlap = true;
                            break;
                        }
                    }
                    CHECK216(!negLint.isClean() && foundTopTickOverlap,
                             "a: LayoutLint::check missed 1 px sub-threshold xTop tick gap");

                    const QJsonObject negInsp = rpc.call(
                            QStringLiteral("graph.inspect"),
                            QJsonObject{ { QStringLiteral("graph"), arrName } })
                                                        .value(QStringLiteral("result"))
                                                        .toObject();
                    CHECK216(!negInsp.value(QStringLiteral("healthy")).toBool(true)
                                     && hasWarnCode216(negInsp.value(QStringLiteral("warnings")).toArray(),
                                                       QStringLiteral("TICK_LABEL_COLLISION"),
                                                       QStringLiteral("top")),
                             "a: graph.inspect missed 1 px sub-threshold xTop tick gap: "
                                     << compact216(negInsp));
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 216b: 2x2 isij_175mm merge ([AA7075, KocksMecking, Arrhenius(C), WeibullMLE])
    //       and Kelvin sample (arrhenius_diffusion) -> healthy, layout_lint clean,
    //       xTop tick gap >= 6 px, FormulaLinkedScaleEngine preserved, PNG clean.
    // -------------------------------------------------------------------------
    {
        const QJsonObject s1 = rpc.call(
                QStringLiteral("app.load_sample_dataset"),
                QJsonObject{ { QStringLiteral("dataset"), QStringLiteral("tensile_alznmg") } });
        const QString g1 =
                s1.value(QStringLiteral("result")).toObject().value(QStringLiteral("graph")).toString();
        const QJsonObject km = rpc.call(
                QStringLiteral("curvemath.kocks_mecking"),
                QJsonObject{ { QStringLiteral("graph"), g1 } });
        const QString g2 =
                km.value(QStringLiteral("result")).toObject().value(QStringLiteral("graph")).toString();
        const QJsonObject arC = rpc.call(
                QStringLiteral("curvemath.arrhenius"),
                QJsonObject{ { QStringLiteral("table"), tArrC->name() },
                             { QStringLiteral("temp_col"), QStringLiteral("TempC") },
                             { QStringLiteral("rate_col"), QStringLiteral("Rate") },
                             { QStringLiteral("temp_in_celsius"), true } });
        const QString g3C =
                arC.value(QStringLiteral("result")).toObject().value(QStringLiteral("graph")).toString();
        const QJsonObject s4 = rpc.call(
                QStringLiteral("app.load_sample_dataset"),
                QJsonObject{ { QStringLiteral("dataset"), QStringLiteral("weibull_ceramics") } });
        const QString g4 =
                s4.value(QStringLiteral("result")).toObject().value(QStringLiteral("graph")).toString();

        CHECK216(!g1.isEmpty() && !g2.isEmpty() && !g3C.isEmpty() && !g4.isEmpty(),
                 "b: failed to build 4 source panels");

        const QJsonObject mergeResp = rpc.call(
                QStringLiteral("graph.merge_graphs"),
                QJsonObject{ { QStringLiteral("graphs"), QJsonArray{ g1, g2, g3C, g4 } },
                             { QStringLiteral("rows"), 2 },
                             { QStringLiteral("cols"), 2 },
                             { QStringLiteral("preset"), QStringLiteral("isij_175mm") },
                             { QStringLiteral("graph_name"), QStringLiteral("Merged216C") } });
        CHECK216(!mergeResp.contains(QStringLiteral("error")),
                 "b: merge_graphs C failed: " << compact216(mergeResp));
        const QString mergedName =
                mergeResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("name")).toString();
        CHECK216(!mergedName.isEmpty(), "b: merged graph name empty");

        const QJsonObject insp = rpc.call(
                QStringLiteral("graph.inspect"),
                QJsonObject{ { QStringLiteral("graph"), mergedName } })
                                         .value(QStringLiteral("result"))
                                         .toObject();
        CHECK216(insp.value(QStringLiteral("healthy")).toBool(false)
                         && insp.value(QStringLiteral("warnings")).toArray().isEmpty(),
                 "b: Merged216C inspect not healthy: " << compact216(insp));

        const QJsonObject lint = rpc.call(
                QStringLiteral("gui.layout_lint"),
                QJsonObject{ { QStringLiteral("graph"), mergedName } })
                                         .value(QStringLiteral("result"))
                                         .toObject();
        CHECK216(lint.value(QStringLiteral("clean")).toBool(false),
                 "b: Merged216C layout_lint not clean: " << compact216(lint));

        MultiLayer *mlMerged = qobject_cast<MultiLayer *>(app.win->window(mergedName));
        CHECK216(mlMerged != nullptr && mlMerged->layers() >= 4, "b: Merged216C MultiLayer missing");
        if (mlMerged) {
            Graph *arrTop = nullptr;
            for (Graph *lg : mlMerged->layersList()) {
                if (lg && lg->linkedParentLayer() && lg->plotWidget()
                    && lg->plotWidget()->axisEnabled(QwtPlot::xTop)
                    && lg->axisTitle(QwtPlot::xTop).contains(QStringLiteral("Temperature"))) {
                    arrTop = lg;
                    break;
                }
            }
            CHECK216(arrTop != nullptr, "b: Arrhenius linked xTop layer not found in Merged216C");
            if (arrTop) {
                int nTicks = 0;
                const double minGap = minHorizTickGapPx216(arrTop, QwtPlot::xTop, &nTicks);
                CHECK216(nTicks >= 2 && minGap >= 6.0 * std::max(0.25, mlMerged->pageZoom()) - 0.5,
                         "b: Merged216C xTop minGap=" << minGap << " nTicks=" << nTicks);
                // Verify FormulaLinkedScaleEngine was preserved (nonlinear reciprocal spacing)
                Plot *tp = arrTop->plotWidget();
                const double x1000 = double(tp->transform(QwtPlot::xTop, 1000.0));
                const double x500 = double(tp->transform(QwtPlot::xTop, 500.0));
                const double x300 = double(tp->transform(QwtPlot::xTop, 300.0));
                const double fracMid = (x500 - x1000) / std::max(1.0, x300 - x1000);
                // Linear mapping would put 500 at (1000-500)/(1000-300) = 0.714; reciprocal puts it ~0.53
                CHECK216(fracMid > 0.35 && fracMid < 0.62,
                         "b: xTop lost nonlinear reciprocal FormulaLinkedScaleEngine (fracMid="
                                 << fracMid << ")");
            }
        }

        const QString mergedPng = dir.filePath(QStringLiteral("merged216_c.png"));
        const QJsonObject expResp = rpc.call(
                QStringLiteral("graph.export"),
                QJsonObject{ { QStringLiteral("graph"), mergedName },
                             { QStringLiteral("path"), mergedPng },
                             { QStringLiteral("dpi"), 300 } });
        CHECK216(!expResp.contains(QStringLiteral("error")),
                 "b: graph.export Merged216C failed: " << compact216(expResp));
        const QImage imMerged(mergedPng);
        CHECK216(!imMerged.isNull() && countNonWhitePixels216(imMerged) > 5000,
                 "b: Merged216C PNG blank or missing");
    }

    // -------------------------------------------------------------------------
    // 216c: Solo Arrhenius under isij_85mm and lab_slide_83mm + ScopedUnzoomForExport
    //       + LayoutLint::autoAdjustMargins -> no xTop TICK_LABEL_COLLISION and
    //       zoomed scale division restored cleanly after export.
    // -------------------------------------------------------------------------
    for (const QString &presetId :
         { QStringLiteral("isij_85mm"), QStringLiteral("lab_slide_83mm") }) {
        const QJsonObject arSolo = rpc.call(
                QStringLiteral("curvemath.arrhenius"),
                QJsonObject{ { QStringLiteral("table"), tArrC->name() },
                             { QStringLiteral("temp_col"), QStringLiteral("TempC") },
                             { QStringLiteral("rate_col"), QStringLiteral("Rate") },
                             { QStringLiteral("temp_in_celsius"), true } });
        const QString soloName =
                arSolo.value(QStringLiteral("result")).toObject().value(QStringLiteral("graph")).toString();
        CHECK216(!soloName.isEmpty(), "c: solo arrhenius failed for " << presetId.toStdString());
        rpc.call(QStringLiteral("graph.apply_style_preset"),
                 QJsonObject{ { QStringLiteral("graph"), soloName },
                              { QStringLiteral("preset"), presetId } });
        const QJsonObject soloInsp = rpc.call(
                QStringLiteral("graph.inspect"),
                QJsonObject{ { QStringLiteral("graph"), soloName } })
                                             .value(QStringLiteral("result"))
                                             .toObject();
        CHECK216(!hasWarnCode216(soloInsp.value(QStringLiteral("warnings")).toArray(),
                                 QStringLiteral("TICK_LABEL_COLLISION"), QStringLiteral("top")),
                 "c: solo " << presetId.toStdString() << " emitted xTop TICK_LABEL_COLLISION: "
                            << compact216(soloInsp));

        MultiLayer *mlSolo = qobject_cast<MultiLayer *>(app.win->window(soloName));
        CHECK216(mlSolo != nullptr && mlSolo->layers() >= 2, "c: mlSolo missing");
        if (mlSolo && mlSolo->layers() >= 2) {
            Graph *topG = mlSolo->layer(2);
            const QwtScaleDiv preExportDiv = *topG->plotWidget()->axisScaleDiv(QwtPlot::xTop);
            const QString pngPath = dir.filePath(QStringLiteral("solo_%1.png").arg(presetId));
            const QJsonObject expSolo = rpc.call(
                    QStringLiteral("graph.export"),
                    QJsonObject{ { QStringLiteral("graph"), soloName },
                                 { QStringLiteral("path"), pngPath },
                                 { QStringLiteral("dpi"), 300 } });
            CHECK216(!expSolo.contains(QStringLiteral("error")),
                     "c: export solo " << presetId.toStdString() << " failed");
            const QImage imSolo(pngPath);
            CHECK216(!imSolo.isNull() && countNonWhitePixels216(imSolo) > 1000,
                     "c: solo PNG blank");
            const QwtScaleDiv postExportDiv = *topG->plotWidget()->axisScaleDiv(QwtPlot::xTop);
            CHECK216(postExportDiv.ticks(QwtScaleDiv::MajorTick)
                             == preExportDiv.ticks(QwtScaleDiv::MajorTick),
                     "c: ScopedUnzoomForExport altered screen xTop ticks for "
                             << presetId.toStdString());

            QString adjMsg;
            LayoutLint::autoAdjustMargins(mlSolo, &adjMsg);
            const double minGap = minHorizTickGapPx216(topG, QwtPlot::xTop);
            CHECK216(minGap >= 3.0 * std::max(1.0, mlSolo->pageZoom()),
                     "c: autoAdjustMargins left crowded xTop ticks (minGap=" << minGap << ")");
        }
    }

    if (g216Failures == 0)
        std::cout << "[PASS] Suite 216 passed.\n";
    return (g216Failures == 0) ? 0 : 1;
}
