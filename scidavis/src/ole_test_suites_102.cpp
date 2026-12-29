#include "ole_test_common.h"
#include "PythonAutomationServer.h"
#include "Graph3D.h"
#include "ScaleDraw.h"

#include <qwt_plot_canvas.h>
#include <qwt_plot_layout.h>
#include <qwt_scale_widget.h>

#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QLocale>
#include <QRegularExpression>

// =============================================================================
// Suite 102: graph creation, export and save -> reopen, round 2 of the data-driven tests.
//   102a plot.xy with a date/time X column keeps the date/time axis (no empty category axis)
//        and its range covers the data, also after reopen; month and weekday X columns plot
//        as month / weekday numbers on a month-name / weekday-name axis; a date/time Y column
//        can be plotted
//   102b the major ticks chosen by the lab_slide_83mm and slide_28pt presets stay the same
//        after clone_window, graph.export_ole and save -> reopen (isij_85mm as well), and
//        the user step stays unset
//   102c arrange_layers(1, 3) / (1, 4) keeps every panel on the page with a usable plot
//        area (the page is widened, with a warning); 1 x 2 and 2 x 2 keep the page size
//   102d plot.xy with many Y columns (automatic legend placement) stays fast
//   102e a colour-mapped scatter exports the same tick labels before saving and after
//        reopening, and while a zoomed page is rendered at 100 % its autoscaled axes keep the
//        ranges shown on screen
//   102f plot.3d_xyz accepts one column for X and Z
//   102g a function curve keeps its Function type across save -> reopen
//   102h appending a project whose table is renamed keeps the custom curve label
//   102i plot.xy / plot.double_y / plot.waterfall with x_col bind the curves to that column even
//        when another X column lies left of the Y column (a date/time Y as well), also after
//        reopen; without x_col the X still comes from the table's X designation
//   102j a linear axis with "10^x" (Superscripts) labels keeps them and its preset ticks
//        through undo / redo and save -> reopen (<ToriAxisTickStep> no longer resets them)
//   102c (page) only explicit layouts enlarge the page (arrange_layers, the Arrange Layers
//        dialog, merge_graphs, add_layer; each panel stays on the page with a usable plot
//        area): set_page_size(85 mm), the journal_2col_175mm preset and a short
//        aspect-locked 1 x 1 page keep their size
//   102b (canvas) the slide_28pt plot area and axis label gaps, and the exported PNG, stay the
//        same after save -> reopen
// Every check is evaluated (failures are counted) so one run reports all regressions.
// =============================================================================
namespace {

int g102Failures = 0;

#define CHECK102(cond, msg)                                                                     \
    do {                                                                                        \
        if (!(cond)) {                                                                          \
            std::cerr << "[FAIL] " << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g102Failures;                                                                     \
        }                                                                                       \
    } while (0)

struct NonInteractiveGuard102
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractiveGuard102()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractiveGuard102()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppWinGuard102
{
    ApplicationWindow *win = nullptr;
    explicit AppWinGuard102(ApplicationWindow *w = nullptr, bool headless = false) : win(w)
    {
        if (win) {
            if (headless)
                win->setHeadlessMode(true);
            win->applyUserSettings();
            win->confirmCloseTable = false;
            win->confirmCloseMatrix = false;
            win->confirmClosePlot2D = false;
            win->confirmClosePlot3D = false;
            win->confirmCloseFolder = false;
            win->confirmCloseNotes = false;
        }
    }
    ~AppWinGuard102() { reset(); }
    AppWinGuard102(const AppWinGuard102 &) = delete;
    AppWinGuard102 &operator=(const AppWinGuard102 &) = delete;
    void reset()
    {
        if (win) {
            win->savedProject();
            win->setOleEmbeddedMode(true);
            delete win;
            win = nullptr;
        }
        QApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    ApplicationWindow *operator->() const { return win; }
    operator ApplicationWindow *() const { return win; }
};

// JSON-RPC 2.0 calls on one application window (as Suite 82 / 97 do).
struct Rpc102
{
    PythonAutomationServer *srv = nullptr;
    int id = 10200;
    QJsonObject call(const QString &method, const QJsonObject &params)
    {
        QJsonObject req;
        req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
        req[QStringLiteral("id")] = ++id;
        req[QStringLiteral("method")] = method;
        req[QStringLiteral("params")] = params;
        const QJsonObject resp = srv->handleRpcRequest(req);
        QCoreApplication::processEvents();
        if (resp.contains(QStringLiteral("error")))
            std::cerr << "[INFO] 102: " << method.toStdString() << " error: "
                      << QJsonDocument(resp.value(QStringLiteral("error")).toObject())
                                 .toJson(QJsonDocument::Compact)
                                 .toStdString()
                      << "\n";
        return resp;
    }
    static bool ok(const QJsonObject &resp) { return !resp.contains(QStringLiteral("error")); }
    static QJsonObject result(const QJsonObject &resp)
    {
        return resp.value(QStringLiteral("result")).toObject();
    }
    bool makeTable(const QString &name, const QStringList &cols, const QList<QJsonArray> &data)
    {
        const int rows = data.isEmpty() ? 0 : data.first().size();
        QJsonArray colNames;
        QJsonObject dict;
        for (int i = 0; i < cols.size(); ++i) {
            colNames.append(cols[i]);
            dict.insert(cols[i], data.value(i));
        }
        if (!ok(call(QStringLiteral("table.create"),
                     QJsonObject{ { "rows", rows },
                                  { "cols", cols.size() },
                                  { "name", name },
                                  { "col_names", colNames } })))
            return false;
        return ok(call(QStringLiteral("table.set_data_dict"),
                       QJsonObject{ { "table", name },
                                    { "data", dict },
                                    { "column_order", colNames } }));
    }
};

MyWidget *findWindow102(ApplicationWindow *app, const QString &name)
{
    if (!app)
        return nullptr;
    for (MyWidget *w : app->windowsList())
        if (w && w->name() == name)
            return w;
    return nullptr;
}

Graph *firstLayer102(ApplicationWindow *app, const QString &name)
{
    auto *ml = qobject_cast<MultiLayer *>(findWindow102(app, name));
    if (!ml || ml->layersList().isEmpty())
        return nullptr;
    return ml->layersList().first();
}

QList<double> majors102(Graph *g, int axis)
{
    QList<double> out;
    if (!g || !g->plotWidget())
        return out;
    if (const QwtScaleDiv *sd = g->plotWidget()->axisScaleDiv(axis))
        for (double v : sd->ticks(QwtScaleDiv::MajorTick))
            out << v;
    return out;
}

std::string str102(const QList<double> &v)
{
    QStringList t;
    for (double x : v)
        t << QString::number(x, 'g', 10);
    return ("{" + t.join(',') + "}").toStdString();
}

bool sameList102(const QList<double> &a, const QList<double> &b)
{
    if (a.size() != b.size())
        return false;
    for (int i = 0; i < a.size(); ++i)
        if (std::fabs(a[i] - b[i]) > 1e-9 * std::max(1.0, std::fabs(a[i])))
            return false;
    return true;
}

bool axisRange102(Graph *g, int axis, double *lo, double *hi)
{
    const QwtScaleDiv *sd = (g && g->plotWidget()) ? g->plotWidget()->axisScaleDiv(axis) : nullptr;
    if (!sd)
        return false;
    *lo = qMin(sd->lowerBound(), sd->upperBound());
    *hi = qMax(sd->lowerBound(), sd->upperBound());
    return true;
}

// Curve X (or Y) data range.
bool curveRange102(Graph *g, int idx, bool xData, double *lo, double *hi)
{
    QwtPlotCurve *c = (g && idx < g->curves()) ? g->curve(idx) : nullptr;
    if (!c || c->dataSize() <= 0)
        return false;
    *lo = 1e300;
    *hi = -1e300;
    for (int i = 0; i < c->dataSize(); ++i) {
        const double v = xData ? c->x(i) : c->y(i);
        *lo = qMin(*lo, v);
        *hi = qMax(*hi, v);
    }
    return true;
}

QString tickLabel102(Graph *g, int axis, double v)
{
    const QwtScaleDraw *sd = (g && g->plotWidget()) ? g->plotWidget()->axisScaleDraw(axis) : nullptr;
    return sd ? sd->label(v).text() : QString();
}

// Numbers drawn as text in an SVG (tick labels, colour-bar labels).
QStringList svgNumbers102(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return { QStringLiteral("<unreadable>") };
    const QString txt = QString::fromUtf8(f.readAll());
    QStringList out;
    QRegularExpression re(QStringLiteral(">\\s*([-\\x{2212}]?\\d+(?:\\.\\d+)?)\\s*</text>"));
    auto it = re.globalMatch(txt);
    while (it.hasNext())
        out << it.next().captured(1);
    return out;
}

struct PresetTicks102
{
    QString graph;
    QList<double> x, y;
    double xStep = 0.0, yStep = 0.0; // user steps (the preset sets none)
    QSize canvas;                    // plot area (layout canvas rect)
    QString png;                     // PNG exported before saving
};

struct FmtTicks102
{
    QString graph;
    QList<double> x, y; // major ticks with "10^x" labels on X and Y
};

// Plot area of a layer as laid out by Qwt (what graph.inspect reports as canvas_rect_px).
QSize canvasSize102(Graph *g)
{
    Plot *p = g ? g->plotWidget() : nullptr;
    if (!p)
        return QSize();
    if (p->plotLayout() && p->plotLayout()->canvasRect().isValid())
        return p->plotLayout()->canvasRect().size();
    return p->canvas() ? p->canvas()->size() : QSize();
}

std::string spacings102(Graph *g)
{
    QStringList t;
    for (int a = 0; a < QwtPlot::axisCnt; ++a) {
        const QwtScaleWidget *sw = (g && g->plotWidget()) ? g->plotWidget()->axisWidget(a) : nullptr;
        t << QString::number(sw ? sw->spacing() : -1);
    }
    return t.join(',').toStdString();
}

bool sameImage102(const QString &a, const QString &b)
{
    const QImage ia(a), ib(b);
    return !ia.isNull() && ia.size() == ib.size()
            && ia.convertToFormat(QImage::Format_ARGB32) == ib.convertToFormat(QImage::Format_ARGB32);
}

// X column bound to curve idx ("" if the curve is not a data curve).
QString curveXName102(Graph *g, int idx)
{
    auto *dc = (g && idx < g->curves()) ? dynamic_cast<DataCurve *>(g->curve(idx)) : nullptr;
    return dc ? dc->xColumnName() : QString();
}

} // namespace

int runSuite102PlotRound2(ApplicationWindow *mw)
{
    Q_UNUSED(mw);
    std::cout << "[INFO] Running Suite 102: graph creation/export/round-trip round 2 (date/time "
                 "axes, preset ticks, 1xN panels, many curves, colour scatter export, 3D XYZ, "
                 "function type, appended labels)...\n";
    g102Failures = 0;
    NonInteractiveGuard102 niGuard;

    QTemporaryDir tmp;
    CHECK_COND(tmp.isValid(), "102: temp dir creation failed");
    const QString prj = tmp.filePath(QStringLiteral("round2_102.sciprj"));
    const QString prjLabel = tmp.filePath(QStringLiteral("label_102.sciprj"));

    // Values recorded in the source session and compared after reopening.
    QList<PresetTicks102> presetTicks;
    QList<FmtTicks102> fmtTicks;
    QStringList cscatSvgBefore;
    QString cscatSvgAfterPath = tmp.filePath(QStringLiteral("cscat_after.svg"));

    {
        AppWinGuard102 w(new ApplicationWindow(), true);
        Rpc102 rpc;
        rpc.srv = w->pythonAutomationServer();
        CHECK_COND(rpc.srv != nullptr, "102: pythonAutomationServer null");

        // ---- 102a: date/time, month and weekday columns ---------------------------------------
        {
            CHECK_COND(rpc.makeTable(QStringLiteral("T102D"), { "T", "Y" },
                                     { QJsonArray{ 0, 0, 0, 0 }, QJsonArray{ 1.0, 2.0, 3.0, 5.0 } }),
                       "102a: creating T102D failed");
            CHECK102(Rpc102::ok(rpc.call(
                             QStringLiteral("table.set_column_data"),
                             QJsonObject{ { "table", "T102D" },
                                          { "col", "T" },
                                          { "mode", "datetime" },
                                          { "data",
                                            QJsonArray{ "2026-01-01 06:00:00", "2026-01-02 06:00:00",
                                                        "2026-01-03 06:00:00",
                                                        "2026-01-05 12:00:00" } } })),
                     "102a: datetime column data");
            CHECK102(Rpc102::ok(rpc.call(QStringLiteral("plot.xy"),
                                         QJsonObject{ { "table", "T102D" },
                                                      { "x_col", "T" },
                                                      { "y_cols", QJsonArray{ "Y" } },
                                                      { "graph_name", "G102DT" } })),
                     "102a: plot.xy with a datetime X column failed");
            Graph *g = firstLayer102(w, QStringLiteral("G102DT"));
            CHECK102(g && g->curves() == 1, "102a: datetime graph has no curve");
            if (g && g->curves() == 1) {
                CHECK102(g->axesType()[QwtPlot::xBottom] == Graph::AxisType::DateTime,
                         "102a: X axis type " << int(g->axesType()[QwtPlot::xBottom])
                                              << " (expected DateTime)");
                double lo = 0, hi = 0, cLo = 0, cHi = 0;
                axisRange102(g, QwtPlot::xBottom, &lo, &hi);
                curveRange102(g, 0, true, &cLo, &cHi);
                CHECK102(cLo > 2.4e6 && lo <= cLo && hi >= cHi,
                         "102a: X axis " << lo << ".." << hi << " does not cover the data " << cLo
                                         << ".." << cHi);
                const QList<double> mj = majors102(g, QwtPlot::xBottom);
                CHECK102(!mj.isEmpty() && !tickLabel102(g, QwtPlot::xBottom, mj.first()).isEmpty(),
                         "102a: datetime tick labels are blank");
            }
            // a datetime column as Y
            CHECK102(Rpc102::ok(rpc.call(QStringLiteral("plot.xy"),
                                         QJsonObject{ { "table", "T102D" },
                                                      { "x_col", "Y" },
                                                      { "y_cols", QJsonArray{ "T" } },
                                                      { "graph_name", "G102DTY" } })),
                     "102a: plot.xy with a datetime Y column was refused");
            Graph *gy = firstLayer102(w, QStringLiteral("G102DTY"));
            CHECK102(gy && gy->curves() == 1
                             && gy->axesType()[QwtPlot::yLeft] == Graph::AxisType::DateTime,
                     "102a: datetime Y graph lacks a date/time Y axis");

            // month and weekday columns (type conversion rule: January / Monday -> 1)
            CHECK_COND(rpc.makeTable(QStringLiteral("T102M"), { "M", "Y" },
                                     { QJsonArray{ 1, 2, 3, 4 }, QJsonArray{ 5.0, 6.0, 7.0, 8.0 } }),
                       "102a: creating T102M failed");
            CHECK102(Rpc102::ok(rpc.call(QStringLiteral("table.set_column_data"),
                                         QJsonObject{ { "table", "T102M" },
                                                      { "col", "M" },
                                                      { "mode", "month" },
                                                      { "data", QJsonArray{ 1, 2, 3, 4 } } })),
                     "102a: month column data");
            CHECK_COND(rpc.makeTable(QStringLiteral("T102W"), { "W", "Y" },
                                     { QJsonArray{ 1, 2, 3, 4 }, QJsonArray{ 5.0, 6.0, 7.0, 8.0 } }),
                       "102a: creating T102W failed");
            CHECK102(Rpc102::ok(rpc.call(QStringLiteral("table.set_column_data"),
                                         QJsonObject{ { "table", "T102W" },
                                                      { "col", "W" },
                                                      { "mode", "day" },
                                                      { "data", QJsonArray{ 1, 2, 3, 4 } } })),
                     "102a: weekday column data");
            const struct
            {
                const char *table, *xcol, *graph;
                Graph::AxisType type;
            } kinds[] = { { "T102M", "M", "G102MO", Graph::AxisType::Month },
                          { "T102W", "W", "G102WD", Graph::AxisType::Day },
                          { "T102M", "M", "G102MOen", Graph::AxisType::Month },
                          { "T102W", "W", "G102WDen", Graph::AxisType::Day } };
            const QLocale systemLocale;
            for (const auto &k : kinds) {
                // English names are longer: not every tick has room for one
                QLocale::setDefault(QByteArray(k.graph).endsWith("en")
                                            ? QLocale(QLocale::English, QLocale::UnitedStates)
                                            : systemLocale);
                CHECK102(Rpc102::ok(rpc.call(QStringLiteral("plot.xy"),
                                             QJsonObject{ { "table", k.table },
                                                          { "x_col", k.xcol },
                                                          { "y_cols", QJsonArray{ "Y" } },
                                                          { "graph_name", k.graph } })),
                         "102a: plot.xy " << k.graph);
                Graph *gm = firstLayer102(w, QString::fromLatin1(k.graph));
                CHECK102(gm && gm->curves() == 1, "102a: " << k.graph << " has no curve");
                if (!gm || gm->curves() != 1)
                    continue;
                CHECK102(gm->axesType()[QwtPlot::xBottom] == k.type,
                         "102a: " << k.graph << " X axis type "
                                  << int(gm->axesType()[QwtPlot::xBottom]));
                QwtPlotCurve *c = gm->curve(0);
                bool seq = c->dataSize() == 4;
                for (int i = 0; seq && i < 4; ++i)
                    seq = std::fabs(c->x(i) - double(i + 1)) < 1e-12;
                CHECK102(seq, "102a: " << k.graph << " X values are not 1..4 (first "
                                       << (c->dataSize() > 0 ? c->x(0) : -1.0) << ")");
                const QString want = (k.type == Graph::AxisType::Month)
                        ? QLocale().monthName(1, QLocale::ShortFormat)
                        : QLocale().dayName(1, QLocale::ShortFormat);
                CHECK102(tickLabel102(gm, QwtPlot::xBottom, 1.0) == want,
                         "102a: " << k.graph << " label of 1 is '"
                                  << tickLabel102(gm, QwtPlot::xBottom, 1.0).toStdString()
                                  << "', expected '" << want.toStdString() << "'");
                CHECK102(tickLabel102(gm, QwtPlot::xBottom, 1.5).isEmpty(),
                         "102a: " << k.graph << " has a name between two days or months");
            }
            QLocale::setDefault(systemLocale);
        }

        // ---- 102b: preset tick density -------------------------------------------------------
        {
            QJsonArray px, pa, pb;
            for (int i = 0; i < 50; ++i) {
                const double x = 0.1 + (10.0 - 0.1) * i / 49.0;
                px.append(x);
                pa.append(std::sin(x));
                pb.append(std::cos(x));
            }
            CHECK_COND(rpc.makeTable(QStringLiteral("T102P"), { "X", "A", "B" }, { px, pa, pb }),
                       "102b: creating T102P failed");
            for (const char *preset : { "isij_85mm", "lab_slide_83mm", "slide_28pt" }) {
                const QString gname = QStringLiteral("G102P%1").arg(QString::fromLatin1(preset).left(3));
                CHECK102(Rpc102::ok(rpc.call(QStringLiteral("plot.xy"),
                                             QJsonObject{ { "table", "T102P" },
                                                          { "x_col", "X" },
                                                          { "y_cols", QJsonArray{ "A", "B" } },
                                                          { "graph_name", gname } })),
                         "102b: plot.xy " << preset);
                CHECK102(Rpc102::ok(rpc.call(QStringLiteral("graph.apply_style_preset"),
                                             QJsonObject{ { "graph", gname }, { "preset", preset } })),
                         "102b: apply_style_preset " << preset);
                Graph *g = firstLayer102(w, gname);
                if (!g)
                    continue;
                PresetTicks102 pt{ gname, majors102(g, QwtPlot::xBottom),
                                   majors102(g, QwtPlot::yLeft), g->axisStep(QwtPlot::xBottom),
                                   g->axisStep(QwtPlot::yLeft) };
                presetTicks << pt;
                std::cout << "[INFO] 102b: " << preset << " x " << str102(pt.x) << " y "
                          << str102(pt.y) << "\n";

                const QJsonObject rc = rpc.call(QStringLiteral("app.clone_window"),
                                                QJsonObject{ { "name", gname },
                                                             { "new_name", gname + "C" } });
                CHECK102(Rpc102::ok(rc), "102b: clone_window " << preset);
                Graph *gc = firstLayer102(w, gname + "C");
                CHECK102(gc && sameList102(majors102(gc, QwtPlot::xBottom), pt.x)
                                 && sameList102(majors102(gc, QwtPlot::yLeft), pt.y),
                         "102b: " << preset << " clone ticks x "
                                  << str102(majors102(gc, QwtPlot::xBottom)) << " y "
                                  << str102(majors102(gc, QwtPlot::yLeft)));

                const QString emf = tmp.filePath(gname + QStringLiteral(".emf"));
                CHECK102(Rpc102::ok(rpc.call(QStringLiteral("graph.export_ole"),
                                             QJsonObject{ { "graph", gname },
                                                          { "emf_path", emf },
                                                          { "dpi", 150 },
                                                          { "include_base64", false } })),
                         "102b: export_ole " << preset);
                g = firstLayer102(w, gname);
                CHECK102(g && sameList102(majors102(g, QwtPlot::xBottom), pt.x)
                                 && sameList102(majors102(g, QwtPlot::yLeft), pt.y),
                         "102b: " << preset << " ticks changed by export_ole: x "
                                  << str102(majors102(g, QwtPlot::xBottom)) << " y "
                                  << str102(majors102(g, QwtPlot::yLeft)));
            }
        }

        // ---- 102c: 1 x N panels --------------------------------------------------------------
        {
            QJsonArray ax, a1, a2, a3, a4;
            for (int i = 0; i < 50; ++i) {
                const double x = 0.1 + (10.0 - 0.1) * i / 49.0;
                ax.append(x);
                a1.append(std::sin(x));
                a2.append(std::cos(x));
                a3.append(x * x);
                a4.append(x);
            }
            CHECK_COND(rpc.makeTable(QStringLiteral("T102L"), { "X", "A", "B", "C", "D" },
                                     { ax, a1, a2, a3, a4 }),
                       "102c: creating T102L failed");
            const struct
            {
                int rows, cols;
                bool mayGrow;
            } grids[] = { { 1, 2, false }, { 2, 2, false }, { 1, 3, true }, { 1, 4, true } };
            for (const auto &gr : grids) {
                const QString gname = QStringLiteral("G102A%1x%2").arg(gr.rows).arg(gr.cols);
                CHECK102(Rpc102::ok(rpc.call(QStringLiteral("plot.xy"),
                                             QJsonObject{ { "table", "T102L" },
                                                          { "x_col", "X" },
                                                          { "y_cols", QJsonArray{ "A" } },
                                                          { "graph_name", gname } })),
                         "102c: plot.xy " << gname.toStdString());
                const char *ys[] = { "B", "C", "D" };
                for (int i = 1; i < gr.rows * gr.cols; ++i) {
                    rpc.call(QStringLiteral("graph.add_layer"), QJsonObject{ { "graph", gname } });
                    rpc.call(QStringLiteral("plot.add_curve"),
                             QJsonObject{ { "graph", gname },
                                          { "table", "T102L" },
                                          { "x_col", "X" },
                                          { "y_col", ys[(i - 1) % 3] },
                                          { "layer", i } });
                }
                auto *ml = qobject_cast<MultiLayer *>(findWindow102(w, gname));
                CHECK102(ml && ml->layers() == gr.rows * gr.cols,
                         "102c: " << gname.toStdString() << " layers "
                                  << (ml ? ml->layers() : -1));
                if (!ml)
                    continue;
                const double pageW0 = ml->pageWidthPhysical();
                const double pageH0 = ml->pageHeightPhysical();
                const QJsonObject r = rpc.call(QStringLiteral("graph.arrange_layers"),
                                               QJsonObject{ { "graph", gname },
                                                            { "rows", gr.rows },
                                                            { "cols", gr.cols } });
                CHECK102(Rpc102::ok(r), "102c: arrange_layers " << gname.toStdString());
                const QJsonArray warns =
                        Rpc102::result(r).value(QStringLiteral("warnings")).toArray();
                const bool grown = ml->pageWidthPhysical() > pageW0 + 1e-6
                        || ml->pageHeightPhysical() > pageH0 + 1e-6;
                if (!gr.mayGrow) {
                    CHECK102(!grown && warns.isEmpty(),
                             "102c: " << gname.toStdString() << " page changed "
                                      << pageW0 << "x" << pageH0 << " -> "
                                      << ml->pageWidthPhysical() << "x"
                                      << ml->pageHeightPhysical());
                } else {
                    CHECK102(grown && !warns.isEmpty(),
                             "102c: " << gname.toStdString()
                                      << " page not widened / no warning (warnings "
                                      << warns.size() << ")");
                }
                const QRect page = ml->canvasWidget() ? ml->canvasWidget()->rect() : QRect();
                int minCanvas = 1 << 30;
                bool inside = true;
                for (Graph *lg : ml->layersList()) {
                    Plot *p = lg->plotWidget();
                    p->updateLayout();
                    const QRect cr = p->plotLayout()->canvasRect();
                    minCanvas = qMin(minCanvas, qMin(cr.width(), cr.height()));
                    if (!page.contains(lg->geometry()))
                        inside = false;
                }
                std::cout << "[INFO] 102c: " << gname.toStdString() << " page "
                          << ml->pageWidthPhysical() << "x" << ml->pageHeightPhysical()
                          << ", smallest plot area " << minCanvas << " px\n";
                CHECK102(inside, "102c: " << gname.toStdString() << " a panel lies off the page");
                CHECK102(minCanvas >= 60, "102c: " << gname.toStdString()
                                                   << " plot area squashed to " << minCanvas
                                                   << " px");
            }

            // Every layout the user asks for explicitly may enlarge the page as arrange_layers
            // does: the Arrange Layers dialog (without a fixed canvas size), the final layout of
            // graph.merge_graphs and graph.add_layer re-arranging the grid.
            auto checkPanels = [&](MultiLayer *ml, const std::string &label) {
                if (!ml)
                    return;
                const QRect page = ml->canvasWidget() ? ml->canvasWidget()->rect() : QRect();
                int minCanvas = 1 << 30;
                bool inside = true;
                for (Graph *lg : ml->layersList()) {
                    Plot *p = lg->plotWidget();
                    p->updateLayout();
                    const QRect cr = p->plotLayout()->canvasRect();
                    minCanvas = qMin(minCanvas, qMin(cr.width(), cr.height()));
                    if (!page.contains(lg->geometry()))
                        inside = false;
                }
                std::cout << "[INFO] 102c: " << label << " " << ml->getRows() << " x "
                          << ml->getCols() << " page " << ml->pageWidthPhysical() << "x"
                          << ml->pageHeightPhysical() << ", smallest plot area " << minCanvas
                          << " px\n";
                CHECK102(inside, "102c: " << label << " a panel lies off the page");
                CHECK102(minCanvas >= 60,
                         "102c: " << label << " plot area squashed to " << minCanvas << " px");
            };
            auto plotOne = [&](const QString &gname, const char *ycol) {
                return Rpc102::ok(rpc.call(QStringLiteral("plot.xy"),
                                           QJsonObject{ { "table", "T102L" },
                                                        { "x_col", "X" },
                                                        { "y_cols", QJsonArray{ ycol } },
                                                        { "graph_name", gname } }));
            };
            // (dialog) the Apply path of LayerDialog with a 1 x 3 grid, without showing it
            {
                CHECK102(plotOne(QStringLiteral("G102D1x3"), "A"), "102c: plot.xy G102D1x3");
                const char *dys[] = { "B", "C" };
                for (int i = 1; i < 3; ++i) {
                    rpc.call(QStringLiteral("graph.add_layer"),
                             QJsonObject{ { "graph", "G102D1x3" } });
                    rpc.call(QStringLiteral("plot.add_curve"),
                             QJsonObject{ { "graph", "G102D1x3" },
                                          { "table", "T102L" },
                                          { "x_col", "X" },
                                          { "y_col", dys[i - 1] },
                                          { "layer", i } });
                }
                auto *mld = qobject_cast<MultiLayer *>(findWindow102(w, QStringLiteral("G102D1x3")));
                CHECK102(mld && mld->layers() == 3, "102c: G102D1x3 layers");
                if (mld && mld->layers() == 3) {
                    const double pw0 = mld->pageWidthPhysical();
                    mld->setRows(1);
                    mld->setCols(3);
                    w->statusBar()->clearMessage();
                    {
                        LayerDialog dlg(w);
                        dlg.setMultiLayer(mld);
                        QMetaObject::invokeMethod(&dlg, "update", Qt::DirectConnection);
                        CHECK102(!dlg.property("lastUpdateAborted").toBool(),
                                 "102c: LayerDialog update aborted");
                    }
                    CHECK102(mld->getRows() == 1 && mld->getCols() == 3,
                             "102c: LayerDialog grid " << mld->getRows() << " x " << mld->getCols());
                    CHECK102(mld->pageWidthPhysical() > pw0 + 1e-6,
                             "102c: LayerDialog 1 x 3 did not widen the page (" << pw0 << ")");
                    CHECK102(!w->statusBar()->currentMessage().isEmpty(),
                             "102c: LayerDialog widened the page without a status bar message");
                    std::cout << "[INFO] 102c: LayerDialog status: "
                              << w->statusBar()->currentMessage().toStdString() << "\n";
                    CHECK102(!mld->allowPageGrowthForLayout(),
                             "102c: LayerDialog left page growth switched on");
                    checkPanels(mld, "LayerDialog G102D1x3");
                }
            }
            // (merge) graph.merge_graphs of three graphs lays them out 1 x 3
            {
                bool made = true;
                const char *ys[] = { "A", "B", "C" };
                QJsonArray srcs;
                for (int i = 0; i < 3; ++i) {
                    const QString gname = QStringLiteral("G102M%1").arg(i + 1);
                    made = plotOne(gname, ys[i]) && made;
                    srcs.append(gname);
                }
                CHECK102(made, "102c: plot.xy G102M*");
                const QJsonObject r = rpc.call(QStringLiteral("graph.merge_graphs"),
                                               QJsonObject{ { "graphs", srcs },
                                                            { "graph_name", "G102Merged" } });
                CHECK102(Rpc102::ok(r), "102c: merge_graphs");
                auto *mlm = qobject_cast<MultiLayer *>(findWindow102(w, QStringLiteral("G102Merged")));
                CHECK102(mlm && mlm->layers() == 3 && mlm->getRows() == 1 && mlm->getCols() == 3,
                         "102c: merged graph is not 1 x 3");
                const QJsonArray warns =
                        Rpc102::result(r).value(QStringLiteral("warnings")).toArray();
                CHECK102(!warns.isEmpty(), "102c: merge_graphs 1 x 3 gave no page warning");
                if (mlm) {
                    CHECK102(!mlm->allowPageGrowthForLayout(),
                             "102c: merge_graphs left page growth switched on");
                    checkPanels(mlm, "merge_graphs G102Merged");
                }
            }
            // (add_layer) graph.add_layer always re-arranges with the automatic grid (3 layers
            // -> 2 x 2, never 1 x 3), so a short 170 x 40 mm page is used to make the grid
            // overflow: adding the layers must enlarge the page and report it in warnings.
            {
                CHECK102(plotOne(QStringLiteral("G102L3"), "A"), "102c: plot.xy G102L3");
                CHECK102(Rpc102::ok(rpc.call(QStringLiteral("graph.set_page_size"),
                                             QJsonObject{ { "graph", "G102L3" },
                                                          { "width", 170 },
                                                          { "height", 40 },
                                                          { "unit", "mm" } })),
                         "102c: set_page_size G102L3");
                QJsonObject r;
                for (int i = 1; i < 3; ++i)
                    r = rpc.call(QStringLiteral("graph.add_layer"),
                                 QJsonObject{ { "graph", "G102L3" } });
                auto *mla = qobject_cast<MultiLayer *>(findWindow102(w, QStringLiteral("G102L3")));
                CHECK102(mla && mla->layers() == 3, "102c: G102L3 layers");
                if (mla) {
                    const bool grown = mla->pageWidthPhysical() > 170.0 + 1e-6
                            || mla->pageHeightPhysical() > 40.0 + 1e-6;
                    const QJsonArray warns =
                            Rpc102::result(r).value(QStringLiteral("warnings")).toArray();
                    CHECK102(grown && !warns.isEmpty(),
                             "102c: add_layer did not enlarge the 170 x 40 mm page / no warning "
                             "(warnings " << warns.size() << ")");
                    CHECK102(!mla->allowPageGrowthForLayout(),
                             "102c: add_layer left page growth switched on");
                    checkPanels(mla, "add_layer G102L3");
                }
            }

            // A page size, a preset with its own page size and a short 1 x 1 page with a locked
            // 3:1 aspect never enlarge the page: they keep the requested size.
            auto pageIs = [](MultiLayer *ml, double wv, double hv) {
                return ml && std::fabs(ml->pageWidthPhysical() - wv) < 1e-6
                        && std::fabs(ml->pageHeightPhysical() - hv) < 1e-6;
            };
            if (auto *ml3 = qobject_cast<MultiLayer *>(findWindow102(w, QStringLiteral("G102A1x3")))) {
                // set_page_size(85 x 60 mm) on the page arrange_layers widened for 1 x 3 gives
                // exactly 85 x 60 mm. The three panels then no longer fit (they are squashed to
                // the 50 px floor and the right one may run off the page): by design an explicit
                // page size wins over keeping every panel on the page, so that is not checked.
                CHECK102(Rpc102::ok(rpc.call(QStringLiteral("graph.set_page_size"),
                                             QJsonObject{ { "graph", "G102A1x3" },
                                                          { "width", 85 },
                                                          { "height", 60 },
                                                          { "unit", "mm" } })),
                         "102c: set_page_size 85 mm");
                CHECK102(pageIs(ml3, 85.0, 60.0),
                         "102c: 1 x 3 page after set_page_size(85 x 60 mm) is "
                                 << ml3->pageWidthPhysical() << " x " << ml3->pageHeightPhysical());
                CHECK102(Rpc102::ok(rpc.call(QStringLiteral("graph.apply_style_preset"),
                                             QJsonObject{ { "graph", "G102A1x3" },
                                                          { "preset", "journal_2col_175mm" } })),
                         "102c: journal_2col_175mm");
                CHECK102(std::fabs(ml3->pageWidthPhysical() - 175.0) < 1e-6,
                         "102c: 1 x 3 page after journal_2col_175mm is "
                                 << ml3->pageWidthPhysical() << " x " << ml3->pageHeightPhysical());
            }
            CHECK102(Rpc102::ok(rpc.call(QStringLiteral("plot.xy"),
                                         QJsonObject{ { "table", "T102L" },
                                                      { "x_col", "X" },
                                                      { "y_cols", QJsonArray{ "A" } },
                                                      { "graph_name", "G102A1x1" } })),
                     "102c: plot.xy G102A1x1");
            if (auto *ml1 = qobject_cast<MultiLayer *>(findWindow102(w, QStringLiteral("G102A1x1")))) {
                ml1->setKeepAspectRatio(true);
                ml1->setTargetAspectRatio(3.0);
                CHECK102(Rpc102::ok(rpc.call(QStringLiteral("graph.set_page_size"),
                                             QJsonObject{ { "graph", "G102A1x1" },
                                                          { "width", 85 },
                                                          { "height", 30 },
                                                          { "unit", "mm" } })),
                         "102c: set_page_size 85 x 30 mm");
                CHECK102(pageIs(ml1, 85.0, 30.0),
                         "102c: 1 x 1 page 85 x 30 mm became " << ml1->pageWidthPhysical() << " x "
                                                               << ml1->pageHeightPhysical());
                // rescaling an axis of an aspect-locked graph re-arranges the layers
                if (Graph *g1 = ml1->activeGraph())
                    g1->setScale(QwtPlot::xBottom, 0.0, 20.0);
                CHECK102(pageIs(ml1, 85.0, 30.0),
                         "102c: 1 x 1 page after setScale " << ml1->pageWidthPhysical() << " x "
                                                            << ml1->pageHeightPhysical());
            }
        }

        // ---- 102d: many Y columns ------------------------------------------------------------
        {
            const int nCurves = 60;
            QStringList cols{ QStringLiteral("X") };
            QList<QJsonArray> data;
            QJsonArray xs;
            for (int r = 0; r < 200; ++r)
                xs.append(10.0 * r / 199.0);
            data << xs;
            QJsonArray yNames;
            for (int k = 0; k < nCurves; ++k) {
                QJsonArray ys;
                for (int r = 0; r < 200; ++r)
                    ys.append(std::sin(10.0 * r / 199.0 + 0.1 * k) + 0.05 * k);
                cols << QStringLiteral("Y%1").arg(k);
                yNames.append(QStringLiteral("Y%1").arg(k));
                data << ys;
            }
            CHECK_COND(rpc.makeTable(QStringLiteral("T102N"), cols, data),
                       "102d: creating T102N failed");
            QElapsedTimer t;
            t.start();
            CHECK102(Rpc102::ok(rpc.call(QStringLiteral("plot.xy"),
                                         QJsonObject{ { "table", "T102N" },
                                                      { "x_col", "X" },
                                                      { "y_cols", yNames },
                                                      { "style", "line" },
                                                      { "graph_name", "G102N" } })),
                     "102d: plot.xy with " << nCurves << " curves failed");
            const qint64 ms = t.elapsed();
            std::cout << "[INFO] 102d: plot.xy with " << nCurves << " curves took " << ms
                      << " ms\n";
            // Before the fix this took about 100 s (and 20 curves ~10 s).
            CHECK102(ms < 20000 * kTestTimingScale, "102d: plot.xy with " << nCurves << " curves took " << ms
                                                       << " ms");
            Graph *g = firstLayer102(w, QStringLiteral("G102N"));
            CHECK102(g && g->curves() == nCurves && g->legend(), "102d: curves/legend missing");
        }

        // ---- 102e: colour-mapped scatter export --------------------------------------------------
        {
            // The data of the data-driven test that found the export range change
            // (numpy default_rng(1): normal(0, 1), normal(0, 2), random()).
            static const double kx[30] = { 0.345584192064786, 0.8216181435011584, 0.33043707618338714, -1.303157231604361, 0.9053558666731177, 0.4463745723640113, -0.5369532353602852, 0.5811181041963531, 0.36457239618607573, 0.294132496655526, 0.02842224131579679, 0.5467129866124469, -0.7364540870016669, -0.16290994799305278, -0.48211931267997826, 0.5988462126346276, 0.03972210748165899, -0.2924567509650886, -0.7819084623568421, -0.2571922406188707, 0.008142180518343508, -0.2756029052993704, 1.2940638143982073, 1.0067243153057943, -2.7111624789659685, -1.8890132459676727, -0.17477209205516195, -0.42219041157635356, 0.2136429974986111, 0.21732193102256359 };
            static const double ky[30] = { 4.2356775101020965, -2.2240415253845627, -0.7552100142539961, 4.085543214984661, 1.2934059924036938, 1.3261267447525233, -1.0280127433749258, -3.2961503417113054, 0.33492948844548226, 0.21802817564309507, -2.4547041084891483, -1.3664533235611245, -0.14408735945445486, -1.8895032461215548, -0.19653993570443454, 0.19096605493890867, 0.07117247411097143, -1.0125833166286295, 1.1874961435716456, 1.7823339085646568, 0.6416966091331274, -1.636460454780614, 1.4633045675708816, -1.0028800369341047, 1.7583212365759706, -2.1435748337548883, 1.8289344062575623, -0.04012690923096084, -2.497497780668831, -0.6277989439336955 };
            static const double kz[30] = { 0.007091828603166261, 0.6457208955749478, 0.719909383508693, 0.8355692165002742, 0.28187782736454214, 0.2152181671629736, 0.6393313800665879, 0.8050548331450097, 0.9636708728449709, 0.15052483042117748, 0.48221238819933654, 0.8947158621961735, 0.4227169069454373, 0.5895020620840481, 0.0244906774933632, 0.6734598871529389, 0.9190886196338225, 0.8268253295567211, 0.8855202667099468, 0.6603553805205233, 0.24555226724317758, 0.7685169988962544, 0.2116747426075105, 0.8312748346644612, 0.06271792257076825, 0.8254878133935558, 0.1645072664741013, 0.37514699649664185, 0.3167381665569643, 0.6913370352777413 };
            QJsonArray cx, cy, cz;
            for (int i = 0; i < 30; ++i) {
                cx.append(kx[i]);
                cy.append(ky[i]);
                cz.append(kz[i]);
            }
            CHECK_COND(rpc.makeTable(QStringLiteral("T102S"), { "x", "y", "z" }, { cx, cy, cz }),
                       "102e: creating T102S failed");
            CHECK102(Rpc102::ok(rpc.call(QStringLiteral("plot.color_scatter"),
                                         QJsonObject{ { "table", "T102S" },
                                                      { "x", "x" },
                                                      { "y", "y" },
                                                      { "z", "z" },
                                                      { "graph_name", "G102CS" } })),
                     "102e: plot.color_scatter failed");
            // The graph window shows the page zoomed (as in the GUI / a launched ToriGraph);
            // exporting renders it at 100 %.
            if (auto *mlz = qobject_cast<MultiLayer *>(findWindow102(w, QStringLiteral("G102CS"))))
                mlz->setPageZoom(1.4545454545454548);
            const QString svg = tmp.filePath(QStringLiteral("cscat_before.svg"));
            CHECK102(Rpc102::ok(rpc.call(QStringLiteral("graph.export"),
                                         QJsonObject{ { "graph", "G102CS" }, { "path", svg } })),
                     "102e: SVG export failed");
            cscatSvgBefore = svgNumbers102(svg);
        }

        // ---- 102f: plot.3d_xyz with one column for X and Z ------------------------------------
        {
            QJsonArray x3, y3, z3;
            for (int i = 0; i < 50; ++i) {
                x3.append(std::sin(0.3 * i));
                y3.append(std::cos(0.2 * i) * 2.0);
                z3.append(0.02 * i);
            }
            CHECK_COND(rpc.makeTable(QStringLiteral("T102X"), { "x", "y", "z" }, { x3, y3, z3 }),
                       "102f: creating T102X failed");
            CHECK102(Rpc102::ok(rpc.call(QStringLiteral("plot.3d_xyz"),
                                         QJsonObject{ { "table", "T102X" },
                                                      { "x_col", "x" },
                                                      { "y_col", "y" },
                                                      { "z_col", "x" },
                                                      { "graph_name", "G102XYZ" } })),
                     "102f: plot.3d_xyz with x as X and Z failed");
            CHECK102(qobject_cast<Graph3D *>(findWindow102(w, QStringLiteral("G102XYZ"))) != nullptr,
                     "102f: 3D graph missing");
            Table *t = w->table(QStringLiteral("T102X"));
            CHECK102(t && t->colPlotDesignation(0) == SciDAVis::X
                             && t->colPlotDesignation(1) == SciDAVis::Y,
                     "102f: designations x/y changed to "
                             << (t ? int(t->colPlotDesignation(0)) : -1) << "/"
                             << (t ? int(t->colPlotDesignation(1)) : -1));
            CHECK102(Rpc102::ok(rpc.call(QStringLiteral("plot.3d_xyz"),
                                         QJsonObject{ { "table", "T102X" },
                                                      { "x_col", "x" },
                                                      { "y_col", "y" },
                                                      { "z_col", "z" },
                                                      { "graph_name", "G102XYZ2" } })),
                     "102f: plot.3d_xyz x/y/z after the shared-column plot failed");
        }

        // ---- 102g: function curve type -------------------------------------------------------
        {
            CHECK102(Rpc102::ok(rpc.call(QStringLiteral("plot.function"),
                                         QJsonObject{ { "formula", "sin(x)" },
                                                      { "x_min", 0 },
                                                      { "x_max", 10 },
                                                      { "points", 100 },
                                                      { "graph_name", "G102FN" } })),
                     "102g: plot.function failed");
            Graph *g = firstLayer102(w, QStringLiteral("G102FN"));
            CHECK102(g && g->curves() == 1 && g->curveType(0) == Graph::Function,
                     "102g: new function curve type " << (g && g->curves() ? g->curveType(0) : -1));
        }

        // ---- 102i: plot.xy with x_col uses that column, not the X designation left of Y ------
        {
            // [X1 (X), A, B] and [A, X1 (X), B]: x_col = A, Y = B. In the second table the X
            // designation search from B finds X1 first.
            for (const char *tn : { "T102XA", "T102XB" }) {
                const bool xFirst = (QLatin1String(tn) == QLatin1String("T102XA"));
                const QStringList cols = xFirst ? QStringList{ "X1", "A", "B" }
                                                : QStringList{ "A", "X1", "B" };
                const QJsonArray x1{ 10.0, 20.0, 30.0 }, a{ 1.0, 2.0, 3.0 }, b{ 4.0, 5.0, 7.0 };
                CHECK_COND(rpc.makeTable(QString::fromLatin1(tn), cols,
                                         xFirst ? QList<QJsonArray>{ x1, a, b }
                                                : QList<QJsonArray>{ a, x1, b }),
                           "102i: creating " << tn << " failed");
                Table *t = qobject_cast<Table *>(findWindow102(w, QString::fromLatin1(tn)));
                CHECK_COND(t != nullptr, "102i: table " << tn << " missing");
                t->setColPlotDesignation(cols.indexOf(QStringLiteral("X1")), SciDAVis::X);
                const QString gname = QStringLiteral("G102I%1").arg(QLatin1Char(tn[5]));
                const QString wantX = QString::fromLatin1(tn) + QStringLiteral("_A");
                CHECK102(Rpc102::ok(rpc.call(QStringLiteral("plot.xy"),
                                             QJsonObject{ { "table", tn },
                                                          { "x_col", "A" },
                                                          { "y_cols", QJsonArray{ "B" } },
                                                          { "graph_name", gname } })),
                         "102i: plot.xy " << tn);
                Graph *g = firstLayer102(w, gname);
                CHECK102(g && g->curves() == 1, "102i: " << tn << " has no curve");
                if (g && g->curves() == 1) {
                    double lo = 0, hi = 0;
                    curveRange102(g, 0, true, &lo, &hi);
                    CHECK102(curveXName102(g, 0) == wantX && lo == 1.0 && hi == 3.0,
                             "102i: " << tn << " curve X is '"
                                      << curveXName102(g, 0).toStdString() << "' (" << lo << ".."
                                      << hi << "), expected " << tn << "_A (1..3)");
                }
            }
            // Without x_col the X still comes from the X designation (X1 left of B).
            CHECK102(Rpc102::ok(rpc.call(QStringLiteral("plot.xy"),
                                         QJsonObject{ { "table", "T102XB" },
                                                      { "y_cols", QJsonArray{ "B" } },
                                                      { "graph_name", "G102IN" } })),
                     "102i: plot.xy without x_col");
            Graph *gn = firstLayer102(w, QStringLiteral("G102IN"));
            CHECK102(gn && gn->curves() == 1 && curveXName102(gn, 0) == QLatin1String("T102XB_X1"),
                     "102i: without x_col the curve X is '"
                             << (gn ? curveXName102(gn, 0).toStdString() : std::string("<none>"))
                             << "', expected T102XB_X1");

            // The reported case: an empty X column "1" first, a date/time column T (X), a
            // numeric Y; plot Y as X and T as Y -> "0 plottable curves" before the fix.
            CHECK_COND(rpc.makeTable(QStringLiteral("T102XD"), { "1", "T", "Y" },
                                     { QJsonArray{ QJsonValue(), QJsonValue(), QJsonValue(),
                                                   QJsonValue() },
                                       QJsonArray{ 0, 0, 0, 0 },
                                       QJsonArray{ 1.0, 2.0, 3.0, 4.0 } }),
                       "102i: creating T102XD failed");
            CHECK102(Rpc102::ok(rpc.call(
                             QStringLiteral("table.set_column_data"),
                             QJsonObject{ { "table", "T102XD" },
                                          { "col", "T" },
                                          { "mode", "datetime" },
                                          { "data",
                                            QJsonArray{ "2024-03-01 00:00:00", "2024-03-02 00:00:00",
                                                        "2024-03-03 12:00:00",
                                                        "2024-03-05 00:00:00" } } })),
                     "102i: datetime column data");
            if (Table *t = qobject_cast<Table *>(findWindow102(w, QStringLiteral("T102XD")))) {
                t->setColPlotDesignation(0, SciDAVis::X);
                t->setColPlotDesignation(1, SciDAVis::X);
            }
            CHECK102(Rpc102::ok(rpc.call(QStringLiteral("plot.xy"),
                                         QJsonObject{ { "table", "T102XD" },
                                                      { "x_col", "Y" },
                                                      { "y_cols", QJsonArray{ "T" } },
                                                      { "graph_name", "G102ID" } })),
                     "102i: plot.xy with a datetime Y column and another X column was refused");
            Graph *gd = firstLayer102(w, QStringLiteral("G102ID"));
            CHECK102(gd && gd->curves() == 1 && curveXName102(gd, 0) == QLatin1String("T102XD_Y")
                             && gd->curve(0)->dataSize() == 4
                             && gd->axesType()[QwtPlot::yLeft] == Graph::AxisType::DateTime,
                     "102i: datetime Y graph X '"
                             << (gd ? curveXName102(gd, 0).toStdString() : std::string("<none>"))
                             << "', points "
                             << (gd && gd->curves() ? int(gd->curve(0)->dataSize()) : -1));

            // plot.double_y and plot.waterfall take x_col the same way.
            CHECK_COND(rpc.makeTable(QStringLiteral("T102XW"), { "A", "X1", "B", "C" },
                                     { QJsonArray{ 1.0, 2.0, 3.0 }, QJsonArray{ 10.0, 20.0, 30.0 },
                                       QJsonArray{ 4.0, 5.0, 7.0 }, QJsonArray{ 2.0, 1.0, 0.5 } }),
                       "102i: creating T102XW failed");
            if (Table *t = qobject_cast<Table *>(findWindow102(w, QStringLiteral("T102XW"))))
                t->setColPlotDesignation(1, SciDAVis::X);
            CHECK102(Rpc102::ok(rpc.call(QStringLiteral("plot.double_y"),
                                         QJsonObject{ { "table", "T102XW" },
                                                      { "x_col", "A" },
                                                      { "y_left_col", "B" },
                                                      { "y_right_col", "C" },
                                                      { "graph_name", "G102I2Y" } })),
                     "102i: plot.double_y");
            Graph *g2 = firstLayer102(w, QStringLiteral("G102I2Y"));
            CHECK102(g2 && g2->curves() == 2 && curveXName102(g2, 0) == QLatin1String("T102XW_A")
                             && curveXName102(g2, 1) == QLatin1String("T102XW_A"),
                     "102i: double_y curve X '"
                             << (g2 ? curveXName102(g2, 0).toStdString() : std::string("<none>"))
                             << "', '"
                             << (g2 ? curveXName102(g2, 1).toStdString() : std::string("<none>"))
                             << "'");
            CHECK102(Rpc102::ok(rpc.call(QStringLiteral("plot.waterfall"),
                                         QJsonObject{ { "table", "T102XW" },
                                                      { "x_col", "A" },
                                                      { "y_cols", QJsonArray{ "B", "C" } },
                                                      { "graph_name", "G102IWF" } })),
                     "102i: plot.waterfall");
            Graph *gw = firstLayer102(w, QStringLiteral("G102IWF"));
            bool wfX = gw && gw->curves() >= 2;
            for (int i = 0; wfX && i < gw->curves(); ++i)
                if (dynamic_cast<DataCurve *>(gw->curve(i)))
                    wfX = curveXName102(gw, i) == QLatin1String("T102XW_A");
            CHECK102(wfX, "102i: waterfall curve X '"
                                  << (gw && gw->curves() ? curveXName102(gw, 0).toStdString()
                                                         : std::string("<none>"))
                                  << "'");
        }

        // ---- 102j: "10^x" tick labels with preset ticks survive undo / redo ---------------
        {
            // Two curves: lab_slide_83mm then keeps its Y step with the legend headroom on a
            // fixed Y range, which is saved as <ToriAxisTickStep axis="0"> after LabelsFormat.
            QJsonArray jx, ja, jb;
            for (int i = 0; i < 50; ++i) {
                const double x = 0.1 + (10.0 - 0.1) * i / 49.0;
                jx.append(x);
                ja.append(20000.0 * std::sin(x));
                jb.append(20000.0 * std::cos(x));
            }
            CHECK_COND(rpc.makeTable(QStringLiteral("T102J"), { "X", "A", "B" }, { jx, ja, jb }),
                       "102j: creating T102J failed");
            for (const char *preset : { "lab_slide_83mm" }) {
                const QString gname = QStringLiteral("G102J%1").arg(QString::fromLatin1(preset).left(3));
                CHECK102(Rpc102::ok(rpc.call(QStringLiteral("plot.xy"),
                                             QJsonObject{ { "table", "T102J" },
                                                          { "x_col", "X" },
                                                          { "y_cols", QJsonArray{ "A", "B" } },
                                                          { "graph_name", gname } })),
                         "102j: plot.xy " << preset);
                // The square frame no longer lowers the Y tick count itself (グラフ操作改善 13),
                // which made these preset ticks reproducible from the range alone. A Y axis
                // capped at 4 major ticks keeps the stored-step case this test is about.
                if (Graph *g0 = firstLayer102(w, gname))
                    g0->plotWidget()->setAxisMaxMajor(QwtPlot::yLeft, 4);
                CHECK102(Rpc102::ok(rpc.call(QStringLiteral("graph.apply_style_preset"),
                                             QJsonObject{ { "graph", gname }, { "preset", preset } })),
                         "102j: apply_style_preset " << preset);
                auto *ml = qobject_cast<MultiLayer *>(findWindow102(w, gname));
                Graph *g = firstLayer102(w, gname);
                if (!ml || !g) {
                    CHECK102(false, "102j: " << gname.toStdString() << " missing");
                    continue;
                }
                for (int a : { int(QwtPlot::xBottom), int(QwtPlot::yLeft) })
                    g->setLabelsNumericFormat(a, Plot::Superscripts, 1, QString());
                g->replot();
                FmtTicks102 ft{ gname, majors102(g, QwtPlot::xBottom), majors102(g, QwtPlot::yLeft) };
                fmtTicks << ft;
                std::cout << "[INFO] 102j: " << preset << " x " << str102(ft.x) << " y "
                          << str102(ft.y) << "\n";
                const QString saved = g->saveToString();
                CHECK102(saved.contains(QStringLiteral("<ToriAxisTickStep axis=\"0\""))
                                 && saved.indexOf(QStringLiteral("<ToriAxisTickStep axis=\"0\""))
                                         > saved.indexOf(QStringLiteral("LabelsFormat")),
                         "102j: " << preset
                                  << " saves no <ToriAxisTickStep> for Y after LabelsFormat (test is vacuous)");
                auto same = [&](Graph *gg, const char *when) {
                    for (int a : { int(QwtPlot::xBottom), int(QwtPlot::yLeft) }) {
                        CHECK102(gg && gg->plotWidget()->axisLabelFormat(a) == Plot::Superscripts
                                         && gg->plotWidget()->axisLabelPrecision(a) == 1,
                                 "102j: " << preset << " " << when << ": axis " << a << " format "
                                          << (gg ? gg->plotWidget()->axisLabelFormat(a) : -1)
                                          << " precision "
                                          << (gg ? gg->plotWidget()->axisLabelPrecision(a) : -1)
                                          << " (expected Superscripts, 1)");
                    }
                    CHECK102(gg && sameList102(majors102(gg, QwtPlot::xBottom), ft.x)
                                     && sameList102(majors102(gg, QwtPlot::yLeft), ft.y),
                             "102j: " << preset << " " << when << ": ticks x " << str102(ft.x)
                                      << " -> " << str102(majors102(gg, QwtPlot::xBottom))
                                      << ", y " << str102(ft.y) << " -> "
                                      << str102(majors102(gg, QwtPlot::yLeft)));
                };
                const QString before = ml->captureUndoSnapshot();
                g->setAxisTitleAuto(QwtPlot::xBottom, false);
                g->setAxisTitle(QwtPlot::xBottom, QStringLiteral("Changed"));
                ml->pushUndoSnapshot(QStringLiteral("102j"), before);
                if (QUndoStack *us = ml->undoStack()) {
                    us->undo();
                    QCoreApplication::processEvents();
                    same(firstLayer102(w, gname), "after undo");
                    us->redo();
                    QCoreApplication::processEvents();
                    same(firstLayer102(w, gname), "after redo");
                } else {
                    CHECK102(false, "102j: no undo stack");
                }
            }
        }

        // 102b: plot area and PNG of the preset graphs as saved.
        for (PresetTicks102 &pt : presetTicks) {
            Graph *g = firstLayer102(w, pt.graph);
            pt.canvas = canvasSize102(g);
            pt.png = tmp.filePath(pt.graph + QStringLiteral("_before.png"));
            std::cout << "[INFO] 102b: " << pt.graph.toStdString() << " canvas "
                      << pt.canvas.width() << "x" << pt.canvas.height() << ", axis gaps "
                      << spacings102(g) << "\n";
            CHECK102(Rpc102::ok(rpc.call(QStringLiteral("graph.export"),
                                         QJsonObject{ { "graph", pt.graph },
                                                      { "path", pt.png },
                                                      { "dpi", 100 } })),
                     "102b: PNG export " << pt.graph.toStdString());
        }

        CHECK_COND(w->saveFolder(w->projectFolder(), prj), "102: saving the project failed");
    }

    // ---- reopen ----------------------------------------------------------------------------
    {
        AppWinGuard102 rd(new ApplicationWindow(), true);
        CHECK_COND(rd->loadProject(prj), "102: reopening the project failed");
        QCoreApplication::processEvents();
        Rpc102 rpc;
        rpc.srv = rd->pythonAutomationServer();
        CHECK_COND(rpc.srv != nullptr, "102: reopened pythonAutomationServer null");

        // 102a
        {
            Graph *g = firstLayer102(rd, QStringLiteral("G102DT"));
            CHECK102(g && g->curves() == 1
                             && g->axesType()[QwtPlot::xBottom] == Graph::AxisType::DateTime,
                     "102a-reopen: datetime X axis lost");
            if (g && g->curves() == 1) {
                double lo = 0, hi = 0, cLo = 0, cHi = 0;
                axisRange102(g, QwtPlot::xBottom, &lo, &hi);
                curveRange102(g, 0, true, &cLo, &cHi);
                CHECK102(lo <= cLo && hi >= cHi,
                         "102a-reopen: X axis " << lo << ".." << hi << " misses " << cLo << ".."
                                                << cHi);
            }
            Graph *gm = firstLayer102(rd, QStringLiteral("G102MO"));
            CHECK102(gm && gm->curves() == 1
                             && gm->axesType()[QwtPlot::xBottom] == Graph::AxisType::Month
                             && gm->curve(0)->dataSize() == 4
                             && std::fabs(gm->curve(0)->x(3) - 4.0) < 1e-12,
                     "102a-reopen: month graph changed");
            Graph *gy = firstLayer102(rd, QStringLiteral("G102DTY"));
            CHECK102(gy && gy->curves() == 1
                             && gy->axesType()[QwtPlot::yLeft] == Graph::AxisType::DateTime,
                     "102a-reopen: datetime Y graph changed");
        }
        // 102b
        for (const PresetTicks102 &pt : presetTicks) {
            Graph *g = firstLayer102(rd, pt.graph);
            CHECK102(g && sameList102(majors102(g, QwtPlot::xBottom), pt.x)
                             && sameList102(majors102(g, QwtPlot::yLeft), pt.y),
                     "102b-reopen: " << pt.graph.toStdString() << " ticks x " << str102(pt.x)
                                     << " -> " << str102(majors102(g, QwtPlot::xBottom)) << ", y "
                                     << str102(pt.y) << " -> "
                                     << str102(majors102(g, QwtPlot::yLeft)));
            // the ticks come back without turning into a user step
            CHECK102(g && g->axisStep(QwtPlot::xBottom) == pt.xStep
                             && g->axisStep(QwtPlot::yLeft) == pt.yStep,
                     "102b-reopen: " << pt.graph.toStdString() << " user step x " << pt.xStep
                                     << " -> " << (g ? g->axisStep(QwtPlot::xBottom) : -1.0)
                                     << ", y " << pt.yStep << " -> "
                                     << (g ? g->axisStep(QwtPlot::yLeft) : -1.0));
        }
        // 102e
        {
            if (auto *mlz = qobject_cast<MultiLayer *>(findWindow102(rd, QStringLiteral("G102CS"))))
                mlz->setPageZoom(1.4545454545454548);
            // While a zoomed page is rendered at 100 %, the autoscaled axes keep the ranges
            // shown on screen (the symbol margin is in pixels, so autoscaling the smaller
            // canvas could add a tick step).
            Graph *g = firstLayer102(rd, QStringLiteral("G102CS"));
            CHECK102(g != nullptr, "102e-reopen: colour scatter missing");
            if (g) {
                double xLo0 = 0, xHi0 = 0, yLo0 = 0, yHi0 = 0;
                axisRange102(g, QwtPlot::xBottom, &xLo0, &xHi0);
                axisRange102(g, QwtPlot::yLeft, &yLo0, &yHi0);
                double xLo1 = 0, xHi1 = 0, yLo1 = 0, yHi1 = 0;
                bool guardActive = false;
                {
                    ScopedUnzoomForExport guard(g->multiLayerParent());
                    guardActive = guard.isActive();
                    g->plotWidget()->resize(g->plotWidget()->size() * 0.5);
                    g->plotWidget()->updateLayout();
                    g->plotWidget()->replot();
                    axisRange102(g, QwtPlot::xBottom, &xLo1, &xHi1);
                    axisRange102(g, QwtPlot::yLeft, &yLo1, &yHi1);
                }
                CHECK102(guardActive, "102e-reopen: page not zoomed, export guard inactive");
                CHECK102(xLo1 == xLo0 && xHi1 == xHi0 && yLo1 == yLo0 && yHi1 == yHi0,
                         "102e-reopen: ranges at 100 % x " << xLo0 << ".." << xHi0 << " -> " << xLo1
                                                           << ".." << xHi1 << ", y " << yLo0
                                                           << ".." << yHi0 << " -> " << yLo1
                                                           << ".." << yHi1);
                double xLo2 = 0, xHi2 = 0;
                g->plotWidget()->replot();
                axisRange102(g, QwtPlot::xBottom, &xLo2, &xHi2);
                CHECK102(xLo2 == xLo0 && xHi2 == xHi0 && g->plotWidget()->axisAutoScale(QwtPlot::xBottom),
                         "102e-reopen: after the export X " << xLo2 << ".." << xHi2 << ", autoscale "
                                                            << g->plotWidget()->axisAutoScale(QwtPlot::xBottom));
            }
            CHECK102(Rpc102::ok(rpc.call(QStringLiteral("graph.export"),
                                         QJsonObject{ { "graph", "G102CS" },
                                                      { "path", cscatSvgAfterPath } })),
                     "102e-reopen: SVG export failed");
            const QStringList after = svgNumbers102(cscatSvgAfterPath);
            CHECK102(after == cscatSvgBefore,
                     "102e-reopen: exported labels " << cscatSvgBefore.join(' ').toStdString()
                                                     << " -> " << after.join(' ').toStdString());
        }
        // 102g
        {
            Graph *g = firstLayer102(rd, QStringLiteral("G102FN"));
            CHECK102(g && g->curves() == 1 && g->curveType(0) == Graph::Function,
                     "102g-reopen: function curve type "
                             << (g && g->curves() ? g->curveType(0) : -1));
        }
        // 102i
        {
            const struct
            {
                const char *graph, *x;
            } bound[] = { { "G102IA", "T102XA_A" },   { "G102IB", "T102XB_A" },
                          { "G102IN", "T102XB_X1" },  { "G102ID", "T102XD_Y" },
                          { "G102I2Y", "T102XW_A" } };
            for (const auto &b : bound) {
                Graph *g = firstLayer102(rd, QString::fromLatin1(b.graph));
                CHECK102(g && g->curves() >= 1 && curveXName102(g, 0) == QLatin1String(b.x)
                                 && g->curve(0)->dataSize() > 0,
                         "102i-reopen: " << b.graph << " curve X '"
                                         << (g && g->curves() ? curveXName102(g, 0).toStdString()
                                                              : std::string("<none>"))
                                         << "', expected " << b.x);
            }
            Graph *gb = firstLayer102(rd, QStringLiteral("G102IB"));
            double lo = 0, hi = 0;
            CHECK102(gb && curveRange102(gb, 0, true, &lo, &hi) && lo == 1.0 && hi == 3.0,
                     "102i-reopen: G102IB X range " << lo << ".." << hi);
        }
        // 102j: "10^x" labels and preset ticks after reopening, and after undo / redo there
        for (const FmtTicks102 &ft : fmtTicks) {
            auto check = [&](const char *when) {
                Graph *g = firstLayer102(rd, ft.graph);
                for (int a : { int(QwtPlot::xBottom), int(QwtPlot::yLeft) }) {
                    CHECK102(g && g->plotWidget()->axisLabelFormat(a) == Plot::Superscripts
                                     && g->plotWidget()->axisLabelPrecision(a) == 1,
                             "102j-reopen: " << ft.graph.toStdString() << " " << when << ": axis "
                                             << a << " format "
                                             << (g ? g->plotWidget()->axisLabelFormat(a) : -1)
                                             << " precision "
                                             << (g ? g->plotWidget()->axisLabelPrecision(a) : -1));
                }
                CHECK102(g && sameList102(majors102(g, QwtPlot::xBottom), ft.x)
                                 && sameList102(majors102(g, QwtPlot::yLeft), ft.y),
                         "102j-reopen: " << ft.graph.toStdString() << " " << when << ": ticks x "
                                         << str102(ft.x) << " -> "
                                         << str102(majors102(g, QwtPlot::xBottom)) << ", y "
                                         << str102(ft.y) << " -> "
                                         << str102(majors102(g, QwtPlot::yLeft)));
            };
            check("reopened");
            auto *ml = qobject_cast<MultiLayer *>(findWindow102(rd, ft.graph));
            Graph *g = firstLayer102(rd, ft.graph);
            if (ml && g && ml->undoStack()) {
                const QString before = ml->captureUndoSnapshot();
                g->setAxisTitleAuto(QwtPlot::yLeft, false);
                g->setAxisTitle(QwtPlot::yLeft, QStringLiteral("Changed"));
                ml->pushUndoSnapshot(QStringLiteral("102j"), before);
                ml->undoStack()->undo();
                QCoreApplication::processEvents();
                check("after undo");
                ml->undoStack()->redo();
                QCoreApplication::processEvents();
                check("after redo");
            }
        }
        // 102b: plot area, axis label gaps and PNG after reopening
        for (const PresetTicks102 &pt : presetTicks) {
            Graph *g = firstLayer102(rd, pt.graph);
            const QSize c = canvasSize102(g);
            std::cout << "[INFO] 102b-reopen: " << pt.graph.toStdString() << " canvas " << c.width()
                      << "x" << c.height() << ", axis gaps " << spacings102(g) << "\n";
            CHECK102(c == pt.canvas,
                     "102b-reopen: " << pt.graph.toStdString() << " plot area " << pt.canvas.width()
                                     << "x" << pt.canvas.height() << " -> " << c.width() << "x"
                                     << c.height());
            const QString png = tmp.filePath(pt.graph + QStringLiteral("_after.png"));
            CHECK102(Rpc102::ok(rpc.call(QStringLiteral("graph.export"),
                                         QJsonObject{ { "graph", pt.graph },
                                                      { "path", png },
                                                      { "dpi", 100 } })),
                     "102b-reopen: PNG export " << pt.graph.toStdString());
            CHECK102(sameImage102(pt.png, png),
                     "102b-reopen: " << pt.graph.toStdString() << " PNG differs after reopening");
        }
    }

    // ---- 102h: appendProject with a renamed table keeps the curve label -------------------
    {
        {
            AppWinGuard102 w(new ApplicationWindow(), true);
            Rpc102 rpc;
            rpc.srv = w->pythonAutomationServer();
            CHECK_COND(rpc.srv != nullptr, "102h: pythonAutomationServer null");
            CHECK_COND(rpc.makeTable(QStringLiteral("T102H"), { "x", "y" },
                                     { QJsonArray{ 1, 2, 3 }, QJsonArray{ 2, 4, 9 } }),
                       "102h: creating T102H failed");
            CHECK102(Rpc102::ok(rpc.call(QStringLiteral("plot.xy"),
                                         QJsonObject{ { "table", "T102H" },
                                                      { "x_col", "x" },
                                                      { "y_cols", QJsonArray{ "y" } },
                                                      { "graph_name", "G102H" } })),
                     "102h: plot.xy failed");
            CHECK102(Rpc102::ok(rpc.call(QStringLiteral("graph.set_curve_style"),
                                         QJsonObject{ { "graph", "G102H" },
                                                      { "curve", 0 },
                                                      { "label", "Sample H" } })),
                     "102h: label failed");
            CHECK_COND(w->saveFolder(w->projectFolder(), prjLabel), "102h: saving failed");
        }
        AppWinGuard102 ap(new ApplicationWindow(), true);
        Table *ex = ap->newTable(QStringLiteral("T102H"), 3, 2);
        CHECK_COND(ex != nullptr, "102h: existing table");
        ap->setProperty("torigraph_last_append_ok", QVariant());
        ap->appendProject(prjLabel);
        CHECK102(ap->property("torigraph_last_append_ok").toBool(), "102h: appendProject");
        Graph *found = nullptr;
        for (MyWidget *mw2 : ap->windowsList()) {
            auto *ml = qobject_cast<MultiLayer *>(mw2);
            if (!ml || ml->layersList().isEmpty())
                continue;
            Graph *g = ml->layersList().first();
            auto *dc = (g && g->curves() == 1) ? dynamic_cast<DataCurve *>(g->curve(0)) : nullptr;
            if (dc && dc->table() && dc->table() != ex)
                found = g;
        }
        CHECK102(found != nullptr, "102h: appended graph not bound to the renamed table");
        if (found) {
            auto *dc = dynamic_cast<DataCurve *>(found->curve(0));
            std::cout << "[INFO] 102h: appended curve " << dc->title().text().toStdString()
                      << ", label '" << found->curveCustomLabel(0).toStdString() << "'\n";
            CHECK102(found->curveCustomLabel(0) == QLatin1String("Sample H"),
                     "102h: label after append '" << found->curveCustomLabel(0).toStdString()
                                                  << "'");
            CHECK102(found->legend() && found->legend()->text().contains(QStringLiteral("Sample H")),
                     "102h: legend after append lacks the label");
        }
    }

    if (g102Failures > 0) {
        std::cerr << "[FAIL] Suite 102: " << g102Failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "[PASS] Suite 102 passed.\n";
    return 0;
}
