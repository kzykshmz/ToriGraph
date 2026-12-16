/***************************************************************************
    File                 : ole_test_suites_220.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 220: axis titles never word-wrap, so long
                           Japanese axis titles cannot collapse the canvas.
                           220a: every axis title of a new Double-Y graph is free of
                                 Qt::TextWordWrap, also after graph.set_axis on the right
                                 and top axes (QwtScaleWidget turns it on by default and
                                 only yLeft/xBottom used to lose it).
                           220b: Plot::setAxisTitle drops Qt::TextWordWrap from a title
                                 that carries it (alignment flags from an old project).
                           220c: lab_slide_83mm Double-Y graph with long CJK titles on all
                                 four axes keeps a non-empty canvas before auto_layout.
                                 With wrapping right/top titles QwtPlotLayout's line-break
                                 expansion fed back until the canvas rect was negative
                                 (the BIZ UDPGothic / no-BIZ-UDPGothic difference in
                                 Suites 165/217 only moved the tipping point).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Graph.h"
#include "MultiLayer.h"
#include "Plot.h"
#include "PythonAutomationServer.h"
#include "Table.h"

#include <QApplication>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <qwt_plot.h>
#include <qwt_plot_layout.h>
#include <qwt_text.h>

#include <cmath>
#include <iostream>
#include <string>

namespace {

int g220Failures = 0;

#define CHECK220(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 220" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g220Failures;                                                                        \
        }                                                                                          \
    } while (false)

void pump220(int ms = 30)
{
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    } while (t.elapsed() < ms);
}

struct AppOwner220
{
    ApplicationWindow *win = nullptr;
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    explicit AppOwner220(ApplicationWindow *w)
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
            pump220(25);
        }
    }
    ~AppOwner220()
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
    AppOwner220(const AppOwner220 &) = delete;
    AppOwner220 &operator=(const AppOwner220 &) = delete;
};

struct Rpc220
{
    PythonAutomationServer *srv = nullptr;
    int id = 22000;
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

std::string compact220(const QJsonObject &o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

const char *axisName220(int axis)
{
    switch (axis) {
    case QwtPlot::yLeft:
        return "yLeft";
    case QwtPlot::yRight:
        return "yRight";
    case QwtPlot::xBottom:
        return "xBottom";
    default:
        return "xTop";
    }
}

MultiLayer *findMultiLayer220(ApplicationWindow *win, const QString &name)
{
    for (MyWidget *mw : win->windowsList()) {
        if (mw && mw->name() == name && mw->inherits("MultiLayer"))
            return static_cast<MultiLayer *>(mw);
    }
    return nullptr;
}

QString newBodeGraph220(Rpc220 &rpc, ApplicationWindow *win, const QString &tblName)
{
    Table *t = win->newTable(tblName, 20, 3);
    CHECK220(t != nullptr, ": table creation failed");
    if (!t)
        return QString();
    t->setColName(0, QStringLiteral("Freq"));
    t->setColName(1, QStringLiteral("Z_mag"));
    t->setColName(2, QStringLiteral("Phase_deg"));
    for (int i = 0; i < 20; ++i) {
        const double f = 0.3 * std::pow(10.0, double(i) / 3.0);
        t->setCell(i, 0, f);
        t->setCell(i, 1, 1000.0 / std::sqrt(1.0 + std::pow(f / 100.0, 2.0)) + 10.0);
        t->setCell(i, 2, -std::atan(f / 100.0) * 180.0 / 3.14159265358979323846);
    }
    const QJsonObject resp = rpc.call(
            QStringLiteral("plot.double_y"),
            QJsonObject{ { QStringLiteral("table"), t->name() },
                         { QStringLiteral("x_col"), QStringLiteral("Freq") },
                         { QStringLiteral("y1_col"), QStringLiteral("Z_mag") },
                         { QStringLiteral("y2_col"), QStringLiteral("Phase_deg") } });
    const QJsonObject r = resp.value(QStringLiteral("result")).toObject();
    const QString g = r.value(QStringLiteral("graph")).toString();
    const QString name = !g.isEmpty() ? g : r.value(QStringLiteral("name")).toString();
    CHECK220(!name.isEmpty(), ": plot.double_y failed: " << compact220(resp));
    return name;
}

void setAxisTitle220(Rpc220 &rpc, const QString &gName, const QString &axis, const QString &title)
{
    const QJsonObject resp = rpc.call(QStringLiteral("graph.set_axis"),
                                      QJsonObject{ { QStringLiteral("graph"), gName },
                                                   { QStringLiteral("axis"), axis },
                                                   { QStringLiteral("title"), title } });
    CHECK220(!resp.contains(QStringLiteral("error")),
             ": graph.set_axis(" << axis.toStdString() << ") failed: " << compact220(resp));
}

void checkNoWordWrap220(Plot *plt, const char *tag)
{
    for (int axis = 0; axis < QwtPlot::axisCnt; ++axis) {
        const int flags = plt->axisTitle(axis).renderFlags();
        CHECK220(!(flags & Qt::TextWordWrap),
                 tag << ": " << axisName220(axis) << " axis title word-wraps (flags 0x" << std::hex
                     << flags << std::dec << ")");
    }
}

} // namespace

int runSuite220AxisTitlesNoWordWrap(ApplicationWindow * /*mw*/)
{
    g220Failures = 0;

    AppOwner220 app(new ApplicationWindow());
    PythonAutomationServer srv(app.win);
    Rpc220 rpc{ &srv };

    // 220a: a new Double-Y graph and its right/top titles set through graph.set_axis
    {
        const QString gName = newBodeGraph220(rpc, app.win, QStringLiteral("Wrap220a"));
        MultiLayer *ml = findMultiLayer220(app.win, gName);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK220(g && g->plotWidget(), "a: MultiLayer/Graph missing");
        if (g && g->plotWidget()) {
            checkNoWordWrap220(g->plotWidget(), "a(new graph)");
            setAxisTitle220(rpc, gName, QStringLiteral("right"),
                            QStringLiteral("位相角 <i>θ</i> / deg"));
            setAxisTitle220(rpc, gName, QStringLiteral("top"),
                            QStringLiteral("上部補助軸のタイトル"));
            checkNoWordWrap220(g->plotWidget(), "a(after set_axis)");
        }
    }

    // 220b: alignment flags with Qt::TextWordWrap (as saved by older projects) are dropped
    {
        const QString gName = newBodeGraph220(rpc, app.win, QStringLiteral("Wrap220b"));
        MultiLayer *ml = findMultiLayer220(app.win, gName);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK220(g && g->plotWidget(), "b: MultiLayer/Graph missing");
        if (g && g->plotWidget()) {
            const int oldFlags = Qt::AlignHCenter | Qt::TextExpandTabs | Qt::TextWordWrap;
            g->setRightAxisTitleAlignment(oldFlags);
            g->setTopAxisTitleAlignment(oldFlags);
            g->setXAxisTitleAlignment(oldFlags);
            g->setYAxisTitleAlignment(oldFlags);
            checkNoWordWrap220(g->plotWidget(), "b(old alignment flags)");
            const int rightFlags = g->plotWidget()->axisTitle(QwtPlot::yRight).renderFlags();
            CHECK220((rightFlags & Qt::AlignHCenter) && (rightFlags & Qt::TextExpandTabs),
                     "b: alignment bits other than word wrap were lost (flags 0x"
                             << std::hex << rightFlags << std::dec << ")");
        }
    }

    // 220c: long CJK titles on all four axes of a lab_slide_83mm Double-Y graph
    {
        const QString gName = newBodeGraph220(rpc, app.win, QStringLiteral("Wrap220c"));
        setAxisTitle220(rpc, gName, QStringLiteral("x"),
                        QStringLiteral("交流周波数 <i>f</i> / Hz (対数スケール全辺余白検証)"));
        setAxisTitle220(rpc, gName, QStringLiteral("y"),
                        QStringLiteral("インピーダンス絶対値 |Z| / Ω (左軸外縁クリアランス)"));
        setAxisTitle220(rpc, gName, QStringLiteral("right"),
                        QStringLiteral("位相角 <i>θ</i> / deg (右軸+90°回転タイトル外縁検証)"));
        setAxisTitle220(rpc, gName, QStringLiteral("top"),
                        QStringLiteral("上部補助軸の長い日本語タイトル配置クリアランス検証"));
        rpc.call(QStringLiteral("graph.set_title"),
                 QJsonObject{ { QStringLiteral("graph"), gName },
                              { QStringLiteral("title"),
                                QStringLiteral("電気化学インピーダンス分光 (EIS) ボード線図:\n"
                                               "複数行日本語グラフタイトルおよび全辺軸タイトル検証") } });
        rpc.call(QStringLiteral("graph.apply_style_preset"),
                 QJsonObject{ { QStringLiteral("graph"), gName },
                              { QStringLiteral("preset"), QStringLiteral("lab_slide_83mm") } });

        MultiLayer *ml = findMultiLayer220(app.win, gName);
        Graph *g = ml ? ml->activeGraph() : nullptr;
        Plot *plt = g ? g->plotWidget() : nullptr;
        CHECK220(plt && plt->plotLayout(), "c: MultiLayer/Graph missing");
        if (plt && plt->plotLayout()) {
            g->replot();
            plt->updateLayout();
            const QRect cr = plt->plotLayout()->canvasRect();
            // Before the fix the top chrome (wrapped graph/top-axis titles) was taller than the
            // whole plot (canvas rect about -210 x -650 px at the top of a 347 px plot).
            CHECK220(cr.width() > 0 && cr.height() > 0,
                     "c: canvas collapsed before auto_layout: " << cr.width() << "x"
                                                                << cr.height());
            CHECK220(cr.top() < plt->height() / 2,
                     "c: title chrome above the canvas takes " << cr.top() << " of "
                                                               << plt->height() << " px");
            checkNoWordWrap220(plt, "c");
        }
    }

    if (g220Failures == 0)
        std::cout << "[PASS] Suite 220 passed.\n";
    return (g220Failures == 0) ? 0 : 1;
}
