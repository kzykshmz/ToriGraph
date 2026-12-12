/***************************************************************************
    File                 : ole_test_suites_168.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 168 (G1-01..G1-05):
                           168a  embedded (clipboard) image marker survives copy / paste
                                 and project save / reload;
                           168b  stacked-bar error bars follow the live stack after another
                                 series is edited, hidden, moved to another axis or removed;
                           168c  stacked-bar data labels show the bar's own value;
                           168d  graph duplication keeps curve-label settings on the same
                                 curve although error bars are rebuilt last;
                           168e  style presets leave a hand-placed legend, a user's framed
                                 note and a user-fixed Y range alone, while the program's own
                                 fit callout is still marked and placed clear of the data;
                           168f  (R2B-01) a fit callout the user dragged and a user note
                                 reading "E = 70 ± 2 GPa" stay put under a preset, also after
                                 undo / redo, duplication and save / reload; an untouched
                                 callout is still re-placed; a project without the saved mark
                                 falls back to the text test;
                           168g  (R2B-02) a Y range typed into the inline axis-end editor or
                                 given as plot.xy ylim is not widened by a preset;
                           168h  (R2B-03) zoom history back / forward restores the
                                 user-range mark with the range.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ImageMarker.h"
#include "PolynomialFit.h"
#include "PythonAutomationServer.h"
#include "QwtBarCurve.h"
#include "QwtErrorPlotCurve.h"
#include "ScalePicker.h"

#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QLineEdit>
#include <QPixmap>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QWheelEvent>
#include <cmath>
#include <iostream>
#include <memory>

namespace {

int g168Failures = 0;

#define CHECK168(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 168" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g168Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct AppGuard168
{
    ApplicationWindow *win = nullptr;
    QVariant prevNi;
    bool prevQuitOnLast = true;

    AppGuard168()
        : prevNi(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
        win = new ApplicationWindow();
        win->setHeadlessMode(true);
        win->applyUserSettings();
        win->confirmCloseTable = false;
        win->confirmCloseMatrix = false;
        win->confirmClosePlot2D = false;
        win->confirmClosePlot3D = false;
        win->confirmCloseFolder = false;
        win->confirmCloseNotes = false;
    }
    ~AppGuard168()
    {
        if (win) {
            win->savedProject();
            win->setOleEmbeddedMode(true);
            delete win;
            QCoreApplication::processEvents();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        }
        qApp->setProperty("torigraph_noninteractive", prevNi);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
    ApplicationWindow *operator->() const { return win; }
    operator ApplicationWindow *() const { return win; }
};

void pump168(int rounds = 6)
{
    for (int i = 0; i < rounds; ++i) {
        QCoreApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
}

std::unique_ptr<ApplicationWindow> loadBytes168(const QByteArray &bytes, const QString &tag)
{
    const QString tmpPath = QDir::tempPath()
            + QStringLiteral("/torigraph_suite168_%1_%2.sciprj")
                      .arg(tag)
                      .arg(QCoreApplication::applicationPid());
    QFile f(tmpPath);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(bytes);
        f.close();
    }
    auto *r = new ApplicationWindow();
    r->setHeadlessMode(true);
    r->applyUserSettings();
    r->confirmCloseTable = false;
    r->confirmCloseMatrix = false;
    r->confirmClosePlot2D = false;
    r->confirmClosePlot3D = false;
    r->confirmCloseFolder = false;
    r->confirmCloseNotes = false;
    const bool ok = r->loadProject(tmpPath);
    CHECK168(ok, ": reload of the saved project failed (" << tag.toStdString() << ")");
    QFile::remove(tmpPath);
    return std::unique_ptr<ApplicationWindow>(r);
}

std::unique_ptr<ApplicationWindow> saveAndReload168(ApplicationWindow *writer, const QString &tag)
{
    return loadBytes168(writer->saveProjectToByteArray(), tag);
}

// The text box of a layer whose text equals `text` (the one placed last if several do).
Legend *textBoxByText168(Graph *g, const QString &text)
{
    Legend *found = nullptr;
    if (!g)
        return nullptr;
    for (int k : g->textMarkerKeys()) {
        Legend *m = g->textMarker(k);
        if (m && m != g->legend() && m->text() == text)
            found = m;
    }
    return found;
}

// Data points of curve `ci` whose pixel falls inside the (padded) box.
int dataHits168(Graph *g, Legend *box, int ci = 0)
{
    const QwtPlotCurve *cv = g ? g->curve(ci) : nullptr;
    if (!cv || !box)
        return -1;
    const QRect padBox = box->rect().adjusted(-3, -3, 3, 3);
    const QwtScaleMap xMap = g->plotWidget()->canvasMap(cv->xAxis());
    const QwtScaleMap yMap = g->plotWidget()->canvasMap(cv->yAxis());
    int hits = 0;
    for (int pi = 0; pi < cv->dataSize(); ++pi) {
        if (padBox.contains(QPoint(xMap.transform(cv->x(pi)), yMap.transform(cv->y(pi)))))
            ++hits;
    }
    return hits;
}

void sendMouse168(QWidget *target, QEvent::Type type, const QPoint &pos, Qt::MouseButton button,
                  Qt::MouseButtons buttons)
{
    QMouseEvent ev(type, pos, target->mapToGlobal(pos), button, buttons, Qt::NoModifier);
    QCoreApplication::sendEvent(target, &ev);
}

// Drags a text box with the mouse as a user does: select it, then press / move / release on
// the selection frame. Returns false when the frame could not be found.
bool dragTextBox168(Graph *g, Legend *box, const QPoint &delta)
{
    long key = -1;
    for (int k : g->textMarkerKeys()) {
        if (g->textMarker(k) == box)
            key = k;
    }
    if (key < 0)
        return false;
    g->setSelectedMarker(key, false);
    pump168(2);
    SelectionMoveResizer *sel =
            g->plotWidget()->canvas()->findChild<SelectionMoveResizer *>();
    if (!sel)
        return false;
    const QPoint p0 = box->rect().center();
    sendMouse168(sel, QEvent::MouseButtonPress, p0, Qt::LeftButton, Qt::LeftButton);
    sendMouse168(sel, QEvent::MouseMove, p0 + delta / 2, Qt::NoButton, Qt::LeftButton);
    sendMouse168(sel, QEvent::MouseMove, p0 + delta, Qt::NoButton, Qt::LeftButton);
    sendMouse168(sel, QEvent::MouseButtonRelease, p0 + delta, Qt::LeftButton, Qt::NoButton);
    pump168(2);
    g->deselectMarker();
    pump168(2);
    return true;
}

// A sent key press leaves its modifiers in QGuiApplication::keyboardModifiers() (a sent
// release does not clear them); a press without modifiers on a throwaway widget puts the state
// back so that later suites see no key held.
void releaseModifiers168()
{
    QWidget keyReset;
    QKeyEvent resetKey(QEvent::KeyPress, Qt::Key_unknown, Qt::NoModifier);
    QCoreApplication::sendEvent(&keyReset, &resetKey);
}

struct Rpc168
{
    PythonAutomationServer *srv = nullptr;
    int id = 16800;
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
    static bool ok(const QJsonObject &resp) { return !resp.contains(QStringLiteral("error")); }
};

// A line+symbol curve plus a grid of points over the whole 0..10 x 0..10 canvas: no box can
// avoid the data, so a preset that may widen the Y range does.
MultiLayer *makeCrowdedGraph168(ApplicationWindow *w, const QString &name)
{
    Table *t = w->newTable(name, 11, 2);
    for (int r = 0; r < 11; ++r) {
        t->setCell(r, 0, double(r));
        t->setCell(r, 1, double(r));
    }
    MultiLayer *ml = w->multilayerPlot(t, QStringList { name + QStringLiteral("_2") },
                                       Graph::LineSymbols);
    if (!ml || !ml->activeGraph())
        return nullptr;
    ml->resize(620, 480);
    ml->show();
    pump168();
    Table *grid = w->newTable(name + QStringLiteral("G"), 21 * 21, 2);
    for (int r = 0; r < 21 * 21; ++r) {
        grid->setCell(r, 0, 0.5 * double(r % 21));
        grid->setCell(r, 1, 0.5 * double(r / 21));
    }
    Graph *g = ml->activeGraph();
    if (!g->insertCurve(grid, name + QStringLiteral("G_2"), Graph::Scatter))
        return nullptr;
    g->setScale(QwtPlot::xBottom, 0.0, 10.0);
    g->replot();
    pump168(2);
    return ml;
}

void closeReader168(std::unique_ptr<ApplicationWindow> &r)
{
    if (r) {
        r->savedProject();
        r->setOleEmbeddedMode(true);
        r.reset();
        pump168(4);
    }
}

bool near168(double a, double b, double tol = 1e-6)
{
    return std::isfinite(a) && std::isfinite(b) && std::fabs(a - b) <= tol;
}

int curveIndexByTitle168(Graph *g, const QString &title)
{
    for (int i = 0; i < g->curves(); ++i) {
        QwtPlotCurve *c = g->curve(i);
        if (c && c->title().text() == title && g->curveType(i) != Graph::ErrorBars)
            return i;
    }
    return -1;
}

QStringList svgTexts168(const QString &path)
{
    QStringList out;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return out;
    const QString svg = QString::fromUtf8(f.readAll());
    static const QRegularExpression rx(QStringLiteral("<text[^>]*>([^<]*)</text>"));
    auto it = rx.globalMatch(svg);
    while (it.hasNext())
        out << it.next().captured(1).trimmed();
    return out;
}

} // namespace

int runSuite168StackedBarsMarkersPresets(ApplicationWindow * /*mw*/)
{
    g168Failures = 0;
    std::cout << "[INFO] Running Suite 168: embedded image paste, stacked error bars / labels, "
                 "graph copy labels, preset placement...\n";

    // -------------------------------------------------------------------------
    // 168a (G1-01): an embedded image (no file name) keeps its pixels through copy / paste
    // -------------------------------------------------------------------------
    {
        AppGuard168 w;
        Table *t = w->newTable("T168_A", 5, 2);
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, double(2 * r + 1));
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList { "T168_A_2" }, Graph::LineSymbols);
        CHECK168(ml && ml->activeGraph(), "a: failed to create plot");
        if (ml && ml->activeGraph()) {
            ml->resize(600, 450);
            ml->show();
            pump168();
            Graph *g = ml->activeGraph();
            QImage img(40, 30, QImage::Format_ARGB32);
            img.fill(QColor(200, 30, 30));
            ImageMarker *src = g->addImage(img);
            CHECK168(src && !src->pixmap().isNull() && src->fileName().isEmpty(),
                     "a: clipboard-style image marker was not embedded");
            const QVector<int> imgKeys = g->imageMarkerKeys();
            CHECK168(imgKeys.size() == 1, "a: expected one image marker after addImage");
            if (src && imgKeys.size() == 1) {
                g->setSelectedMarker(imgKeys[0]);
                const QVector<Graph::MarkerCopySpec> specs = g->captureSelectedMarkers();
                CHECK168(specs.size() == 1, "a: captureSelectedMarkers did not capture the image");
                const QList<long> pasted = g->pasteCopiedMarkers(specs);
                CHECK168(pasted.size() == 1, "a: pasteCopiedMarkers did not paste one marker");
                if (pasted.size() == 1) {
                    ImageMarker *dst = g->imageMarker(pasted[0]);
                    CHECK168(dst && !dst->pixmap().isNull(),
                             "a: pasted embedded image has a null pixmap (drawn empty)");
                    CHECK168(dst && dst->pixmap().size() == QSize(40, 30)
                                     && dst->pixmap().toImage().pixelColor(5, 5)
                                             == QColor(200, 30, 30),
                             "a: pasted embedded image lost its pixels");
                }

                // Older single-marker path: copyMarker() / pasteMarker()
                g->setSelectedMarker(imgKeys[0]);
                g->copyMarker();
                g->setCopiedMarkerType(Graph::Image);
                g->pasteMarker();
                const QVector<int> afterLegacy = g->imageMarkerKeys();
                CHECK168(afterLegacy.size() == 3, "a: pasteMarker did not add an image marker");
                if (afterLegacy.size() == 3) {
                    ImageMarker *legacy = g->imageMarker(afterLegacy.last());
                    CHECK168(legacy && !legacy->pixmap().isNull(),
                             "a: pasteMarker made an empty copy of the embedded image");
                }

                // Save / reload: every copy is written with its Base64 pixels
                std::unique_ptr<ApplicationWindow> rd = saveAndReload168(w, QStringLiteral("img"));
                MultiLayer *mlR =
                        rd ? qobject_cast<MultiLayer *>(rd->window(ml->objectName())) : nullptr;
                CHECK168(mlR && mlR->activeGraph(), "a: reloaded graph missing");
                if (mlR && mlR->activeGraph()) {
                    Graph *gR = mlR->activeGraph();
                    int nonNull = 0;
                    for (int k : gR->imageMarkerKeys()) {
                        ImageMarker *im = gR->imageMarker(k);
                        if (im && !im->pixmap().isNull())
                            ++nonNull;
                    }
                    CHECK168(gR->imageMarkerKeys().size() == 3 && nonNull == 3,
                             "a: pasted embedded images lost on reload (images="
                                     << gR->imageMarkerKeys().size() << ", with pixels=" << nonNull
                                     << ")");
                }
                closeReader168(rd);
            }
        }
    }

    // -------------------------------------------------------------------------
    // 168b (G1-02): error bars on a stacked bar sit on the live top of the stack
    // -------------------------------------------------------------------------
    {
        AppGuard168 w;
        Table *t = w->newTable("T168_B", 3, 4);
        t->setColName(0, "X");
        t->setColName(1, "A");
        t->setColName(2, "B");
        t->setColName(3, "BErr");
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        t->setColPlotDesignation(2, SciDAVis::Y);
        t->setColPlotDesignation(3, SciDAVis::yErr);
        for (int r = 0; r < 3; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, 2.0);
            t->setCell(r, 2, 3.0);
            t->setCell(r, 3, 1.0);
        }
        MultiLayer *ml =
                w->multilayerPlot(t, QStringList { "T168_B_A", "T168_B_B" }, Graph::VerticalBars);
        CHECK168(ml && ml->activeGraph(), "b: failed to create bar plot");
        if (ml && ml->activeGraph()) {
            ml->resize(600, 450);
            ml->show();
            pump168();
            Graph *g = ml->activeGraph();
            auto *bcA = dynamic_cast<QwtBarCurve *>(g->curve(0));
            auto *bcB = dynamic_cast<QwtBarCurve *>(g->curve(1));
            CHECK168(bcA && bcB, "b: bar curves missing");
            if (bcA && bcB) {
                bcA->setStackMode(QwtBarCurve::StackCumulative);
                bcB->setStackMode(QwtBarCurve::StackCumulative);
                const bool added = g->addErrorBars("T168_B_X", "T168_B_B", t, "T168_B_BErr");
                auto *er = added ? dynamic_cast<QwtErrorPlotCurve *>(g->curve(g->curves() - 1))
                                 : nullptr;
                CHECK168(er, "b: addErrorBars failed");
                if (er) {
                    g->replot();
                    CHECK168(near168(er->y(0), 5.0) && near168(er->errorValue(0), 1.0),
                             "b: initial stacked error bar not at top 2+3=5 (y=" << er->y(0)
                                                                                 << ")");

                    // Edit the lower series' value
                    t->setCell(0, 1, 7.0);
                    g->updateCurvesData(t, "T168_B_A");
                    g->replot();
                    CHECK168(near168(er->y(0), 10.0),
                             "b: after editing the lower series the error bar stayed at y="
                                     << er->y(0) << " (expected new top 7+3=10)");

                    // Hide the lower series: B stands alone
                    g->showCurve(0, false);
                    g->replot();
                    CHECK168(near168(er->y(0), 3.0),
                             "b: after hiding the lower series the error bar stayed at y="
                                     << er->y(0) << " (expected 3)");
                    g->showCurve(0, true);
                    g->replot();
                    CHECK168(near168(er->y(0), 10.0),
                             "b: after showing the lower series again y=" << er->y(0));

                    // Move the lower series to the right Y axis: it leaves B's stack
                    g->enableAxis(QwtPlot::yRight, true);
                    g->setCurveAxes(0, QwtPlot::xBottom, QwtPlot::yRight);
                    g->replot();
                    CHECK168(near168(er->y(0), 3.0),
                             "b: after moving the lower series to another axis y="
                                     << er->y(0) << " (expected 3)");
                    g->setCurveAxes(0, QwtPlot::xBottom, QwtPlot::yLeft);
                    g->replot();
                    CHECK168(near168(er->y(0), 10.0),
                             "b: after moving the lower series back y=" << er->y(0));

                    // 100 % stack: the error length follows the category total
                    bcA->setStackMode(QwtBarCurve::StackPercent100);
                    bcB->setStackMode(QwtBarCurve::StackPercent100);
                    g->replot();
                    CHECK168(near168(er->y(0), 100.0) && near168(er->errorValue(0), 10.0),
                             "b: 100% stack error bar y=" << er->y(0)
                                                          << " err=" << er->errorValue(0)
                                                          << " (expected 100 +/- 10)");
                    t->setCell(0, 1, 2.0); // total 5 -> 1 * 100 / 5 = 20
                    g->updateCurvesData(t, "T168_B_A");
                    g->replot();
                    CHECK168(near168(er->y(0), 100.0) && near168(er->errorValue(0), 20.0),
                             "b: 100% stack after edit y=" << er->y(0)
                                                           << " err=" << er->errorValue(0)
                                                           << " (expected 100 +/- 20)");

                    // Remove the lower series: B alone -> 1 * 100 / 3
                    g->removeCurve(0);
                    g->replot();
                    CHECK168(near168(er->y(0), 100.0)
                                     && near168(er->errorValue(0), 100.0 / 3.0, 1e-6),
                             "b: 100% stack after removing the lower series err="
                                     << er->errorValue(0) << " (expected 33.333)");
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 168c (G1-03): data labels on stacked bars show the bar's own value
    // -------------------------------------------------------------------------
    {
        AppGuard168 w;
        Table *t = w->newTable("T168_C", 2, 3);
        t->setColName(0, "X");
        t->setColName(1, "A");
        t->setColName(2, "B");
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        t->setColPlotDesignation(2, SciDAVis::Y);
        for (int r = 0; r < 2; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, 3.7); // 100 %: 37 % and the top at 100 %
            t->setCell(r, 2, 6.3);
        }
        MultiLayer *ml =
                w->multilayerPlot(t, QStringList { "T168_C_A", "T168_C_B" }, Graph::VerticalBars);
        CHECK168(ml && ml->activeGraph(), "c: failed to create bar plot");
        QTemporaryDir tmp;
        if (ml && ml->activeGraph() && tmp.isValid()) {
            ml->resize(640, 480);
            ml->show();
            pump168();
            Graph *g = ml->activeGraph();
            for (int i = 0; i < 2; ++i) {
                if (auto *bc = dynamic_cast<QwtBarCurve *>(g->curve(i)))
                    bc->setStackMode(QwtBarCurve::StackPercent100);
                Graph::CurveLabelSpec spec;
                spec.enabled = true;
                spec.format = 0;
                spec.position = Graph::CurveLabelSpec::PosCenter;
                g->setCurveLabelSpec(i, spec);
            }
            g->replot();
            const QString svgPath = tmp.filePath(QStringLiteral("stack_labels.svg"));
            QString err;
            CHECK168(g->exportSVGChecked(svgPath, &err),
                     "c: SVG export failed: " << err.toStdString());
            const QStringList texts = svgTexts168(svgPath);
            CHECK168(texts.contains(QStringLiteral("3.7")) && texts.contains(QStringLiteral("6.3")),
                     "c: stacked bar labels do not show the bars' own values; texts="
                             << texts.join(QStringLiteral("|")).toStdString());
            CHECK168(!texts.contains(QStringLiteral("37")),
                     "c: a stacked bar label shows its cumulative 100% position (37)");
            CHECK168(texts.count(QStringLiteral("100")) <= 1,
                     "c: the top stacked bar label shows the stack total 100");
        }
    }

    // -------------------------------------------------------------------------
    // 168d (G1-04): graph duplication keeps curve-label settings on the same curve
    // -------------------------------------------------------------------------
    {
        AppGuard168 w;
        Table *t = w->newTable("T168_D", 5, 4);
        t->setColName(0, "X");
        t->setColName(1, "A");
        t->setColName(2, "AErr");
        t->setColName(3, "B");
        t->setColPlotDesignation(0, SciDAVis::X);
        t->setColPlotDesignation(1, SciDAVis::Y);
        t->setColPlotDesignation(2, SciDAVis::yErr);
        t->setColPlotDesignation(3, SciDAVis::Y);
        for (int r = 0; r < 5; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, double(r + 2));
            t->setCell(r, 2, 0.3);
            t->setCell(r, 3, double(10 - r));
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList { "T168_D_A" }, Graph::LineSymbols);
        CHECK168(ml && ml->activeGraph(), "d: failed to create plot");
        if (ml && ml->activeGraph()) {
            ml->resize(600, 450);
            ml->show();
            pump168();
            Graph *g = ml->activeGraph();
            // Source order [A, errA, B]
            CHECK168(g->addErrorBars("T168_D_X", "T168_D_A", t, "T168_D_AErr"),
                     "d: addErrorBars failed");
            CHECK168(g->insertCurve(t, "T168_D_B", Graph::LineSymbols), "d: insertCurve B failed");
            const int idxB = curveIndexByTitle168(g, "T168_D_B");
            CHECK168(g->curves() == 3 && idxB == 2 && g->curveType(1) == Graph::ErrorBars,
                     "d: source curve order is not [A, errA, B]");
            if (idxB == 2) {
                Graph::CurveLabelSpec spec;
                spec.enabled = true;
                spec.format = 2;
                spec.fontSize = 13;
                g->setCurveLabelSpec(idxB, spec);

                MultiLayer *dup = qobject_cast<MultiLayer *>(w->clone(ml));
                CHECK168(dup && dup->activeGraph(), "d: duplicating the graph failed");
                if (dup && dup->activeGraph()) {
                    Graph *gd = dup->activeGraph();
                    const int dB = curveIndexByTitle168(gd, "T168_D_B");
                    const int dA = curveIndexByTitle168(gd, "T168_D_A");
                    CHECK168(dB >= 0 && gd->hasCurveLabelSpec(dB) && gd->curveLabelSpec(dB).enabled
                                     && gd->curveLabelSpec(dB).fontSize == 13,
                             "d: the copy lost the label settings of curve B");
                    int labelled = 0;
                    for (int i = 0; i < gd->curves(); ++i) {
                        if (gd->hasCurveLabelSpec(i) && gd->curveLabelSpec(i).enabled) {
                            ++labelled;
                            CHECK168(i == dB,
                                     "d: the copy put B's label settings on curve "
                                             << i << " (type " << gd->curveType(i) << ")");
                        }
                    }
                    CHECK168(labelled == 1 && dA >= 0 && !gd->hasCurveLabelSpec(dA),
                             "d: label settings in the copy are not only on B (count=" << labelled
                                                                                       << ")");
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 168e (G1-05): presets leave the user's legend / framed note / fixed Y range alone
    // -------------------------------------------------------------------------
    {
        AppGuard168 w;
        Table *t = w->newTable("T168_E", 11, 2);
        for (int r = 0; r < 11; ++r) {
            t->setCell(r, 0, double(r));
            t->setCell(r, 1, double(r));
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList { "T168_E_2" }, Graph::LineSymbols);
        CHECK168(ml && ml->activeGraph(), "e: failed to create plot");
        if (ml && ml->activeGraph()) {
            ml->resize(620, 480);
            ml->show();
            pump168();
            Graph *g = ml->activeGraph();
            Plot *pl = g->plotWidget();
            // A grid of points over the whole canvas: no box can avoid the data, so the old code
            // widened the Y range to make room.
            Table *grid = w->newTable("T168_G", 21 * 21, 2);
            for (int r = 0; r < 21 * 21; ++r) {
                grid->setCell(r, 0, 0.5 * double(r % 21));
                grid->setCell(r, 1, 0.5 * double(r / 21));
            }
            CHECK168(g->insertCurve(grid, "T168_G_2", Graph::Scatter), "e: grid curve failed");
            g->setScale(QwtPlot::xBottom, 0.0, 10.0);
            g->setScale(QwtPlot::yLeft, 0.0, 10.0);
            g->setAxisRangeUserFixed(QwtPlot::yLeft, true); // as the axis dialog does
            CHECK168(g->isAxisRangeUserFixed(QwtPlot::yLeft)
                             && !g->isAxisRangeUserFixed(QwtPlot::xBottom),
                     "e: only the Y range chosen by the user may count as user-fixed");
            g->replot();
            pump168(2);

            const QwtScaleMap xMap = pl->canvasMap(QwtPlot::xBottom);
            const QwtScaleMap yMap = pl->canvasMap(QwtPlot::yLeft);
            // Legend dragged by hand onto the middle of the data line (anchor cleared as a drag
            // does)
            Legend *leg = g->legend();
            CHECK168(leg != nullptr, "e: graph has no legend");
            // User's framed note on the data line too
            Legend *note = g->newLegend(QStringLiteral("aged 2 h"));
            CHECK168(note != nullptr, "e: newLegend failed");
            if (leg && note) {
                leg->setOrigin(QPoint(xMap.transform(5.6), yMap.transform(7.2)));
                pl->setProperty("_toriLegendAnchor", QVariant());
                note->setFrameStyle(Legend::Line);
                QFont nf = note->font();
                nf.setBold(true);
                nf.setPointSizeF(10.0); // small enough to stay inside the smaller preset canvas
                note->setFont(nf);
                note->setOrigin(QPoint(xMap.transform(1.0), yMap.transform(2.6)));
                CHECK168(!note->isAutoCallout(), "e: a user note must not be an auto callout");
                g->replot();

                const double legX = leg->xValue(), legY = leg->yValue();
                const double noteX = note->xValue(), noteY = note->yValue();
                const QwtScaleDiv *ysd0 = pl->axisScaleDiv(QwtPlot::yLeft);
                const double yLo0 = ysd0->lowerBound(), yHi0 = ysd0->upperBound();

                ml->applyStylePreset(MultiLayer::StyleISIJJournal85mm);
                pump168(4);

                const QwtScaleDiv *ysd1 = pl->axisScaleDiv(QwtPlot::yLeft);
                CHECK168(near168(ysd1->lowerBound(), yLo0, 1e-9)
                                 && near168(ysd1->upperBound(), yHi0, 1e-9),
                         "e: preset widened the user-fixed Y range ["
                                 << yLo0 << ", " << yHi0 << "] -> [" << ysd1->lowerBound() << ", "
                                 << ysd1->upperBound() << "]");
                CHECK168(near168(note->xValue(), noteX, 1e-6)
                                 && near168(note->yValue(), noteY, 1e-6),
                         "e: preset moved the user's framed note ("
                                 << noteX << ", " << noteY << ") -> (" << note->xValue() << ", "
                                 << note->yValue() << ")");
                CHECK168(g->legend() == leg && near168(leg->xValue(), legX, 1e-6)
                                 && near168(leg->yValue(), legY, 1e-6),
                         "e: preset moved the hand-placed legend ("
                                 << legX << ", " << legY << ") -> (" << leg->xValue() << ", "
                                 << leg->yValue() << ")");

                std::unique_ptr<ApplicationWindow> rd =
                        saveAndReload168(w, QStringLiteral("range"));
                MultiLayer *mlR =
                        rd ? qobject_cast<MultiLayer *>(rd->window(ml->objectName())) : nullptr;
                CHECK168(mlR && mlR->activeGraph()
                                 && mlR->activeGraph()->isAxisRangeUserFixed(QwtPlot::yLeft)
                                 && !mlR->activeGraph()->isAxisRangeUserFixed(QwtPlot::xBottom),
                         "e: the user-fixed Y range mark was not kept across save / reload");
                closeReader168(rd);
            }
        }
    }

    // 168e-2: the program's own fit callout is still marked and kept clear of the data
    {
        AppGuard168 w;
        Table *t = w->newTable("T168_F", 10, 2);
        for (int r = 0; r < 10; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, 2.0 * double(r + 1) + 1.0);
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList { "T168_F_2" }, Graph::Scatter);
        CHECK168(ml && ml->activeGraph(), "e2: failed to create plot");
        if (ml && ml->activeGraph()) {
            ml->resize(620, 460);
            ml->show();
            pump168();
            Graph *g = ml->activeGraph();
            LinearFit fit(w, g, g->curve(0)->title().text());
            fit.fit();
            Legend *callout = fit.insertFitSummaryBoxOnGraph();
            CHECK168(callout && callout->isAutoCallout(),
                     "e2: the fit summary callout is not marked as an auto callout");
            if (callout) {
                ml->applyStylePreset(MultiLayer::StyleISIJJournal85mm);
                pump168(4);
                const QRect padBox = callout->rect().adjusted(-3, -3, 3, 3);
                const QwtPlotCurve *cv = g->curve(0);
                const QwtScaleMap xMap = g->plotWidget()->canvasMap(cv->xAxis());
                const QwtScaleMap yMap = g->plotWidget()->canvasMap(cv->yAxis());
                int hits = 0;
                for (int pi = 0; pi < cv->dataSize(); ++pi) {
                    if (padBox.contains(
                                QPoint(xMap.transform(cv->x(pi)), yMap.transform(cv->y(pi)))))
                        ++hits;
                }
                CHECK168(hits == 0,
                         "e2: after the preset the fit callout overlaps " << hits
                                                                          << " data points");
                CHECK168(callout->isAutoCallout(), "e2: the preset cleared the auto-callout mark");
            }
        }
    }

    // -------------------------------------------------------------------------
    // 168f (R2B-01): a dragged fit callout and a user's "E = 70 ± 2 GPa" note stay put
    // -------------------------------------------------------------------------
    {
        AppGuard168 w;
        // A falling line (top left to bottom right), dense enough that a box put on it covers
        // points, while a box in the upper left still fits the smaller canvas of the preset
        // (which keeps every box inside the canvas).
        Table *t = w->newTable("T168_H", 19, 2);
        for (int r = 0; r < 19; ++r) {
            t->setCell(r, 0, 1.0 + 0.5 * double(r));
            t->setCell(r, 1, 21.0 - 2.0 * (1.0 + 0.5 * double(r)));
        }
        MultiLayer *ml = w->multilayerPlot(t, QStringList { "T168_H_2" }, Graph::Scatter);
        // A second graph whose fit callout nobody touches: the program may still re-place it.
        MultiLayer *mlAuto = w->multilayerPlot(t, QStringList { "T168_H_2" }, Graph::Scatter);
        CHECK168(ml && ml->activeGraph() && mlAuto && mlAuto->activeGraph() && ml->undoStack(),
                 "f: failed to create plots");
        if (ml && ml->activeGraph() && mlAuto && mlAuto->activeGraph() && ml->undoStack()) {
            ml->resize(620, 460);
            ml->show();
            mlAuto->resize(620, 460);
            mlAuto->show();
            pump168();
            Graph *gA = mlAuto->activeGraph();
            LinearFit fitA(w, gA, gA->curve(0)->title().text());
            fitA.fit();
            Legend *autoBox = fitA.insertFitSummaryBoxOnGraph();
            CHECK168(autoBox && autoBox->isAutoCallout(), "f: auto callout not marked");

            Graph *g = ml->activeGraph();
            LinearFit fit(w, g, g->curve(0)->title().text());
            fit.fit();
            Legend *callout = fit.insertFitSummaryBoxOnGraph();
            CHECK168(callout && callout->isAutoCallout(), "f: fit callout not marked");
            const QString noteText = QStringLiteral("E = 70 ± 2 GPa");
            Legend *note = g->newLegend(noteText);
            CHECK168(note && !note->isAutoCallout(), "f: user note missing or marked automatic");
            if (callout && note && autoBox) {
                const QString calloutText = callout->text();
                Plot *pl = g->plotWidget();
                QwtScaleMap xMap = pl->canvasMap(QwtPlot::xBottom);
                QwtScaleMap yMap = pl->canvasMap(QwtPlot::yLeft);
                // The note sits on the data line (the point x = 3.5, y = 14 just inside its top
                // left corner), where only a re-placement would move it from.
                note->setOrigin(QPoint(xMap.transform(3.5), yMap.transform(14.0)) - QPoint(8, 8));
                g->replot();
                pump168(2);

                // Drag the callout by hand onto the data (the point x = 2, y = 17 inside its top
                // left corner).
                const QPoint target =
                        QPoint(xMap.transform(2.0), yMap.transform(17.0)) - QPoint(8, 8);
                CHECK168(dragTextBox168(g, callout, target - callout->rect().topLeft()),
                         "f: could not drag the callout with the mouse");
                CHECK168(!callout->isAutoCallout()
                                 && callout->autoCalloutMark() == Legend::AutoCalloutMark::User,
                         "f: dragging the callout by hand did not make it the user's");
                CHECK168((callout->rect().topLeft() - target).manhattanLength() <= 4,
                         "f: the drag did not move the callout onto the data");
                CHECK168(dataHits168(g, callout) > 0 && dataHits168(g, note) > 0,
                         "f: test setup: callout / note are expected to cover data points");

                const double cx = callout->xValue(), cy = callout->yValue();
                const double nx = note->xValue(), ny = note->yValue();
                const int undo0 = ml->undoStack()->count();
                ml->applyStylePreset(MultiLayer::StyleISIJJournal85mm);
                pump168(4);
                CHECK168(near168(callout->xValue(), cx) && near168(callout->yValue(), cy),
                         "f: preset moved the callout the user dragged (" << cx << ", " << cy
                                 << ") -> (" << callout->xValue() << ", " << callout->yValue()
                                 << ")");
                CHECK168(near168(note->xValue(), nx) && near168(note->yValue(), ny),
                         "f: preset moved the user's '± ' note (" << nx << ", " << ny << ") -> ("
                                 << note->xValue() << ", " << note->yValue() << ")");
                CHECK168(ml->undoStack()->count() == undo0 + 1, "f: preset did not push one undo");

                // Undo the preset, then the drag: the program's mark comes back with the drag.
                ml->undoStack()->undo();
                pump168(4);
                g = ml->activeGraph();
                Legend *c1 = textBoxByText168(g, calloutText);
                CHECK168(c1 && c1->autoCalloutMark() == Legend::AutoCalloutMark::User,
                         "f: after undoing the preset the dragged callout is not the user's");
                ml->undoStack()->undo();
                pump168(4);
                g = ml->activeGraph();
                Legend *c2 = textBoxByText168(g, calloutText);
                CHECK168(c2 && c2->isAutoCallout(),
                         "f: undoing the drag did not give the callout back its auto mark");
                ml->undoStack()->redo();
                pump168(4);
                g = ml->activeGraph();
                Legend *c3 = textBoxByText168(g, calloutText);
                CHECK168(c3 && c3->autoCalloutMark() == Legend::AutoCalloutMark::User
                                 && near168(c3->xValue(), cx) && near168(c3->yValue(), cy),
                         "f: redoing the drag did not restore the user's callout");
                ml->undoStack()->redo();
                pump168(4);
                g = ml->activeGraph();

                // Duplicate: the copy keeps who placed each box.
                MultiLayer *dup = qobject_cast<MultiLayer *>(w->clone(ml));
                CHECK168(dup && dup->activeGraph(), "f: duplicating the graph failed");
                if (dup && dup->activeGraph()) {
                    Legend *dc = textBoxByText168(dup->activeGraph(), calloutText);
                    Legend *dn = textBoxByText168(dup->activeGraph(), noteText);
                    CHECK168(dc && dn && dc->autoCalloutMark() == Legend::AutoCalloutMark::User
                                     && dn->autoCalloutMark() == Legend::AutoCalloutMark::User,
                             "f: the duplicate lost the user mark of the callout / note");
                }

                // Save / reload: marks survive; the preset leaves the user's boxes alone and
                // still re-places the untouched callout.
                const QByteArray bytes = w->saveProjectToByteArray();
                std::unique_ptr<ApplicationWindow> rd = loadBytes168(bytes, QStringLiteral("mark"));
                MultiLayer *mlR =
                        rd ? qobject_cast<MultiLayer *>(rd->window(ml->objectName())) : nullptr;
                MultiLayer *mlAR =
                        rd ? qobject_cast<MultiLayer *>(rd->window(mlAuto->objectName())) : nullptr;
                CHECK168(mlR && mlR->activeGraph() && mlAR && mlAR->activeGraph(),
                         "f: reloaded graphs missing");
                if (mlR && mlR->activeGraph() && mlAR && mlAR->activeGraph()) {
                    Graph *gR = mlR->activeGraph();
                    Legend *cR = textBoxByText168(gR, calloutText);
                    Legend *nR = textBoxByText168(gR, noteText);
                    CHECK168(cR && nR && cR->autoCalloutMark() == Legend::AutoCalloutMark::User
                                     && nR->autoCalloutMark() == Legend::AutoCalloutMark::User,
                             "f: after reload the callout / note are not marked as the user's");
                    if (cR && nR) {
                        const double rcx = cR->xValue(), rcy = cR->yValue();
                        const double rnx = nR->xValue(), rny = nR->yValue();
                        mlR->applyStylePreset(MultiLayer::StyleISIJJournal85mm);
                        pump168(4);
                        CHECK168(near168(cR->xValue(), rcx) && near168(cR->yValue(), rcy)
                                         && near168(nR->xValue(), rnx)
                                         && near168(nR->yValue(), rny),
                                 "f: after reload a preset moved the user's callout / note");
                    }
                    Graph *gAR = mlAR->activeGraph();
                    Legend *aR = textBoxByText168(gAR, autoBox->text());
                    CHECK168(aR && aR->isAutoCallout(),
                             "f: the untouched callout lost its auto mark on reload");
                    if (aR) {
                        // Put it on the data (as an older layout could have): the preset must
                        // still move it clear.
                        const QwtScaleMap axm = gAR->plotWidget()->canvasMap(QwtPlot::xBottom);
                        const QwtScaleMap aym = gAR->plotWidget()->canvasMap(QwtPlot::yLeft);
                        aR->setOrigin(QPoint(axm.transform(5.0), aym.transform(11.0))
                                      - QPoint(8, 8));
                        gAR->replot();
                        pump168(2);
                        CHECK168(dataHits168(gAR, aR) > 0,
                                 "f: test setup: the auto callout is expected on the data");
                        mlAR->applyStylePreset(MultiLayer::StyleISIJJournal85mm);
                        pump168(4);
                        CHECK168(dataHits168(gAR, aR) == 0,
                                 "f: the preset no longer re-places the program's callout ("
                                         << dataHits168(gAR, aR) << " points covered)");
                    }
                }
                closeReader168(rd);

                // A project saved before the mark existed: the boxes are of unknown origin and
                // the fit text decides, as before.
                QString legacy = QString::fromUtf8(bytes);
                legacy.remove(QRegularExpression(QStringLiteral(" textAuto=\"[^\"]*\"")));
                CHECK168(!legacy.contains(QLatin1String("textAuto=")),
                         "f: test setup: could not strip the saved marks");
                std::unique_ptr<ApplicationWindow> rl =
                        loadBytes168(legacy.toUtf8(), QStringLiteral("legacy"));
                MultiLayer *mlL =
                        rl ? qobject_cast<MultiLayer *>(rl->window(ml->objectName())) : nullptr;
                CHECK168(mlL && mlL->activeGraph(), "f: legacy reload missing");
                if (mlL && mlL->activeGraph()) {
                    Graph *gL = mlL->activeGraph();
                    Legend *cL = textBoxByText168(gL, calloutText);
                    CHECK168(cL && cL->autoCalloutMark() == Legend::AutoCalloutMark::Unknown,
                             "f: a box from a project without marks is not of unknown origin");
                    if (cL) {
                        CHECK168(dataHits168(gL, cL) > 0,
                                 "f: test setup: legacy callout expected on the data");
                        // Where the user left it (the same place as in the marked project,
                        // which the preset kept): an unknown fit box is re-placed instead.
                        const double lx = cL->xValue(), ly = cL->yValue();
                        mlL->applyStylePreset(MultiLayer::StyleISIJJournal85mm);
                        pump168(4);
                        CHECK168(std::fabs(cL->xValue() - lx) > 0.05
                                         || std::fabs(cL->yValue() - ly) > 0.05,
                                 "f: a fit callout from an older project was not re-placed");
                    }
                }
                closeReader168(rl);
            }
        }
    }

    // -------------------------------------------------------------------------
    // 168g (R2B-02): ranges from the inline axis-end editor and plot.xy ylim are the user's
    // -------------------------------------------------------------------------
    {
        AppGuard168 w;
        // The inline editor commits only on a graph that is on screen.
        w->setHeadlessMode(false);
        w->resize(1280, 860);
        w->show();
        pump168();
        MultiLayer *ml = makeCrowdedGraph168(w, QStringLiteral("T168_I"));
        CHECK168(ml && ml->activeGraph(), "g: failed to create crowded plot");
        if (ml && ml->activeGraph()) {
            Graph *g = ml->activeGraph();
            Plot *pl = g->plotWidget();
            g->setScale(QwtPlot::yLeft, 0.0, 12.0); // the program's range
            g->replot();
            pump168(2);
            CHECK168(!g->isAxisRangeUserFixed(QwtPlot::yLeft),
                     "g: a range set by the program counts as user-fixed");
            // Double-click the top end of the Y axis and type the new maximum. The press of a
            // real double-click activates the graph's window first. Without that the window of
            // the grid table made last is the active one, and the focus the editor takes
            // activates the graph's window, which gives the focus back to its canvas and closes
            // the still unchanged editor. That happened only where the test window really is
            // the foreground window (the CI runner): QWidget::isActiveWindow() then asks
            // Windows, so QApplication::setActiveWindow(nullptr) did not keep focus events away.
            w->activateSubWindow(ml);
            pump168(4);
            QwtScaleWidget *yw = pl->axisWidget(QwtPlot::yLeft);
            QLineEdit *ed = nullptr;
            if (yw && g->scalePicker) {
                const QRect rc = g->scalePicker->scaleRect(yw);
                const int topPx = yw->scaleDraw() ? int(yw->scaleDraw()->pos().y()) : rc.top();
                const QPoint at(rc.center().x(), topPx + 6);
                // Without an active window focus changes send no events: the test process'
                // window would otherwise hand the focus back to the canvas, which closes the
                // still unchanged editor before anything can be typed.
                QApplication::setActiveWindow(nullptr);
                QMouseEvent dbl(QEvent::MouseButtonDblClick, at, yw->mapToGlobal(at),
                                Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                QCoreApplication::sendEvent(yw, &dbl);
                // Typed at once: a headless window may take the focus away (and close the
                // unchanged editor) as soon as events are processed.
                ed = yw->findChild<QLineEdit *>(QStringLiteral("InlineAxisScaleEdit"));
            }
            if (!(ed != nullptr && ed->isVisible()))
                std::cerr << "[DEBUG 168g] editor " << (ed ? "hidden" : "missing")
                          << ", graph visible " << g->isVisible() << ", window visible "
                          << ml->isVisible() << " status " << int(ml->status())
                          << ", main visible " << w->isVisible() << ", "
                          << oleTestKeyboardStateText() << "\n";
            CHECK168(ed != nullptr && ed->isVisible(), "g: the inline axis-end editor did not open");
            if (ed) {
                ed->setText(QStringLiteral("10"));
                QKeyEvent ret(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
                QCoreApplication::sendEvent(ed, &ret);
                pump168(4);
                const QwtScaleDiv *sd = pl->axisScaleDiv(QwtPlot::yLeft);
                CHECK168(near168(std::max(sd->lowerBound(), sd->upperBound()), 10.0, 1e-9),
                         "g: the inline editor did not set the Y maximum to 10");
                CHECK168(g->isAxisRangeUserFixed(QwtPlot::yLeft),
                         "g: a Y range typed into the inline editor is not marked as the user's");
                ml->applyStylePreset(MultiLayer::StyleISIJJournal85mm);
                pump168(4);
                const QwtScaleDiv *sd1 = pl->axisScaleDiv(QwtPlot::yLeft);
                CHECK168(near168(std::min(sd1->lowerBound(), sd1->upperBound()), 0.0, 1e-9)
                                 && near168(std::max(sd1->lowerBound(), sd1->upperBound()),
                                            10.0, 1e-9),
                         "g: preset widened the inline-edited Y range to ["
                                 << sd1->lowerBound() << ", " << sd1->upperBound() << "]");
            }
        }

        // plot.xy ylim
        Rpc168 rpc;
        rpc.srv = w->pythonAutomationServer();
        CHECK168(rpc.srv != nullptr, "g: pythonAutomationServer null");
        if (rpc.srv) {
            QJsonArray xs, ys;
            for (int r = 0; r < 21 * 21; ++r) {
                xs.append(0.5 * double(r % 21));
                ys.append(0.5 * double(r / 21));
            }
            const bool made =
                    Rpc168::ok(rpc.call(QStringLiteral("table.create"),
                                        QJsonObject { { "rows", 21 * 21 },
                                                      { "cols", 2 },
                                                      { "name", "T168_J" },
                                                      { "col_names", QJsonArray { "x", "y" } } }))
                    && Rpc168::ok(rpc.call(
                            QStringLiteral("table.set_data_dict"),
                            QJsonObject { { "table", "T168_J" },
                                          { "data", QJsonObject { { "x", xs }, { "y", ys } } },
                                          { "column_order", QJsonArray { "x", "y" } } }));
            CHECK168(made, "g: RPC table failed");
            const bool plotted = made
                    && Rpc168::ok(rpc.call(QStringLiteral("plot.xy"),
                                           QJsonObject { { "table", "T168_J" },
                                                         { "x_col", "x" },
                                                         { "y_cols", QJsonArray { "y" } },
                                                         { "graph_name", "G168J" },
                                                         { "xlim", QJsonArray { 0.0, 10.0 } },
                                                         { "ylim", QJsonArray { 0.0, 10.0 } } }));
            CHECK168(plotted, "g: plot.xy with ylim failed");
            MultiLayer *mlP = plotted ? qobject_cast<MultiLayer *>(w->window("G168J")) : nullptr;
            CHECK168(mlP && mlP->activeGraph(), "g: plot.xy graph not found");
            if (mlP && mlP->activeGraph()) {
                mlP->resize(620, 480);
                mlP->show();
                pump168();
                Graph *g = mlP->activeGraph();
                CHECK168(g->isAxisRangeUserFixed(QwtPlot::yLeft)
                                 && g->isAxisRangeUserFixed(QwtPlot::xBottom),
                         "g: plot.xy xlim / ylim are not marked as the user's range");
                // A fit callout that cannot avoid the data asks the preset for headroom.
                LinearFit fit(w, g, g->curve(0)->title().text());
                fit.fit();
                fit.insertFitSummaryBoxOnGraph();
                pump168(2);
                const QwtScaleDiv *sd0 = g->plotWidget()->axisScaleDiv(QwtPlot::yLeft);
                const double lo0 = sd0->lowerBound(), hi0 = sd0->upperBound();
                mlP->applyStylePreset(MultiLayer::StyleISIJJournal85mm);
                pump168(4);
                const QwtScaleDiv *sd1 = g->plotWidget()->axisScaleDiv(QwtPlot::yLeft);
                CHECK168(near168(sd1->lowerBound(), lo0, 1e-9)
                                 && near168(sd1->upperBound(), hi0, 1e-9),
                         "g: preset widened the plot.xy ylim [" << lo0 << ", " << hi0 << "] -> ["
                                 << sd1->lowerBound() << ", " << sd1->upperBound() << "]");
            }
        }
    }

    // -------------------------------------------------------------------------
    // 168h (R2B-03): zoom history back / forward restores the user-range mark
    // -------------------------------------------------------------------------
    {
        AppGuard168 w;
        Table *t = w->newTable("T168_K", 10, 2);
        for (int r = 0; r < 10; ++r) {
            t->setCell(r, 0, double(r + 1));
            t->setCell(r, 1, double(3 * r + 2));
        }
        // case 0: the automatic range; case 1: a range the program set (locked, not the user's)
        for (int kase = 0; kase < 2; ++kase) {
            MultiLayer *ml =
                    w->multilayerPlot(t, QStringList { "T168_K_2" }, Graph::LineSymbols);
            CHECK168(ml && ml->activeGraph(), "h" << kase << ": failed to create plot");
            if (!ml || !ml->activeGraph())
                continue;
            ml->resize(600, 450);
            ml->show();
            pump168();
            Graph *g = ml->activeGraph();
            Plot *pl = g->plotWidget();
            QwtScaleWidget *yw = pl->axisWidget(QwtPlot::yLeft);
            if (!yw || !g->scalePicker) {
                CHECK168(false, "h" << kase << ": no Y scale widget / scale picker");
                continue;
            }
            if (kase == 1) {
                g->setScale(QwtPlot::yLeft, 0.0, 40.0);
                pump168(2);
                CHECK168(g->isAxisUserLocked(QwtPlot::yLeft),
                         "h1: setup: the program's range is expected to lock the axis");
            }
            CHECK168(!g->isAxisRangeUserFixed(QwtPlot::yLeft),
                     "h" << kase << ": setup: the Y range is already marked as the user's");
            const QwtScaleDiv *sd0 = pl->axisScaleDiv(QwtPlot::yLeft);
            const double lo0 = sd0->lowerBound(), hi0 = sd0->upperBound();

            // Shift+wheel over the Y axis zooms it (the user's range)
            const QPoint at = g->scalePicker->scaleRect(yw).center();
            QWheelEvent we(QPointF(at), QPointF(yw->mapToGlobal(at)), QPoint(), QPoint(0, 120),
                           Qt::NoButton, Qt::ShiftModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(yw, &we);
            g->scalePicker->flushPendingWheelUndo();
            releaseModifiers168();
            pump168(2);
            CHECK168(g->isAxisRangeUserFixed(QwtPlot::yLeft),
                     "h" << kase << ": Shift+wheel zoom did not mark the Y range as the user's");

            CHECK168(g->stepZoomHistory(-1), "h" << kase << ": zoom back failed");
            const QwtScaleDiv *sd1 = pl->axisScaleDiv(QwtPlot::yLeft);
            CHECK168(near168(sd1->lowerBound(), lo0, 1e-9) && near168(sd1->upperBound(), hi0, 1e-9),
                     "h" << kase << ": zoom back did not return to the range before the zoom");
            CHECK168(!g->isAxisRangeUserFixed(QwtPlot::yLeft),
                     "h" << kase << ": zoom back kept the user-range mark of the zoom");
            CHECK168(g->stepZoomHistory(1), "h" << kase << ": zoom forward failed");
            CHECK168(g->isAxisRangeUserFixed(QwtPlot::yLeft),
                     "h" << kase << ": zoom forward to the zoomed range lost the user-range mark");
        }
    }

    CHECK168(QGuiApplication::keyboardModifiers() == Qt::NoModifier,
             ": a modifier key is still reported as held at the end of the suite");

    if (g168Failures > 0) {
        std::cerr << "[FAIL] Suite 168 completed with " << g168Failures << " failure(s).\n";
        return 1;
    }
    std::cout << "[PASS] Suite 168 passed.\n";
    return 0;
}
