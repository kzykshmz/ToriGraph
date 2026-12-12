/***************************************************************************
    File                 : ole_test_suites_177.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 177: weighting and error scaling
                           of analysis.fit_linear / fit_polynomial /
                           fit_nonlinear are honoured and reported (R7N-01).
 ***************************************************************************/

// R7N-01: on a curve with Y error bars the three fit RPCs silently fitted with instrumental
// 1/sigma^2 weights and unscaled standard errors, and nothing in the result said so (the SDK text
// claimed "weighting none (default)" and "scale_errors default True"). fit_polynomial dropped
// 'weighting' and 'scale_errors' (no way to get an unweighted polynomial on such a curve) and
// fit_nonlinear dropped 'scale_errors'.
//
// The defaults stay (error bars -> instrumental, errors not scaled; no error bars -> unweighted,
// errors scaled), explicit values now apply on all three RPCs, unknown values are errors, and
// every result carries 'weighting' and 'errors_scaled'.
//
// 177a Curve with Y error bars: no weighting / "none" / "instrumental" x scale_errors not given /
//      true / false, for fit_linear, fit_polynomial (order 2) and fit_nonlinear (model linear);
//      parameters and standard errors against numpy (np.polyfit with cov=True for the unweighted
//      fit, closed-form weighted least squares (X'WX)^-1 X'Wy for 1/sigma^2), and the reported
//      'weighting' / 'errors_scaled'.
// 177b Curve without error bars: defaults and "none" are unweighted with scaled errors (also
//      with scale_errors true / false); "instrumental" is an error.
// 177c Unknown 'weighting' ("bogus", a number) and a non-boolean 'scale_errors' are errors on all
//      three RPCs.

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "PythonAutomationServer.h"
#include "Table.h"

#include <QApplication>
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

namespace {

int g177Failures = 0;

#define CHECK177(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 177" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g177Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractive177
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractive177()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractive177()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppOwner177
{
    ApplicationWindow *win = nullptr;
    explicit AppOwner177(ApplicationWindow *w) : win(w)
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
    ~AppOwner177()
    {
        win->savedProject();
        win->setOleEmbeddedMode(true);
        delete win;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    AppOwner177(const AppOwner177 &) = delete;
    AppOwner177 &operator=(const AppOwner177 &) = delete;
    ApplicationWindow *operator->() const { return win; }
};

struct Rpc177
{
    PythonAutomationServer *srv = nullptr;
    int id = 17700;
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

// Data and numpy reference values (scratch script: x = 0..9, np.polyfit(x, y, deg, cov=True) for
// the unweighted fit, (X'WX)^-1 X'Wy with W = diag(1/s^2) for the weighted one; "abs" errors are
// sqrt(diag((X'WX)^-1)), "scaled" ones are multiplied by sqrt(chi2 / (n - p))).
const double kY177[10] = { 2.1, 2.4, 3.2, 3.4, 4.3, 4.4, 5.3, 5.4, 6.4, 6.3 };
const double kS177[10] = { 0.1, 0.2, 0.1, 0.3, 0.2, 0.4, 0.3, 0.5, 0.4, 0.6 };

struct Ref177
{
    std::vector<double> p;
    std::vector<double> se;
};

const Ref177 kLinUnw = { { 2.06727272727273, 0.500606060606061 },
                         { 0.134826692144399, 0.0252553533769874 } };
const Ref177 kLinWAbs = { { 2.09953039360603, 0.516322855485936 },
                          { 0.0801540326044384, 0.0285212408197236 } };
const Ref177 kLinWSc = { { 2.09953039360603, 0.516322855485936 },
                         { 0.0601589047011826, 0.0214063666253795 } };
const Ref177 kQuadUnw = { { 1.99909090909091, 0.551742424242424, -0.00568181818181822 },
                          { 0.188868292199894, 0.0977326544710989, 0.0104540356861726 } };
const Ref177 kQuadWAbs = { { 2.07616105432731, 0.548877535259976, -0.00494908991807422 },
                           { 0.0939455641472072, 0.0739798223580945, 0.0103772921083378 } };
const Ref177 kQuadWSc = { { 2.07616105432731, 0.548877535259976, -0.00494908991807422 },
                          { 0.0734515338590515, 0.0578412772987082, 0.00811350732288409 } };

enum Kind177 { Linear, Polynomial, Nonlinear };

const char *kindName177(Kind177 k)
{
    switch (k) {
    case Linear:
        return "fit_linear";
    case Polynomial:
        return "fit_polynomial";
    case Nonlinear:
        return "fit_nonlinear";
    }
    return "?";
}

QString methodOf177(Kind177 k)
{
    return QStringLiteral("analysis.") + QString::fromLatin1(kindName177(k));
}

QJsonObject baseParams177(Kind177 k, const QString &graph)
{
    QJsonObject p { { QStringLiteral("graph"), graph }, { QStringLiteral("plot_curve"), false } };
    if (k == Polynomial)
        p[QStringLiteral("order")] = 2;
    else if (k == Nonlinear)
        p[QStringLiteral("model")] = QStringLiteral("linear");
    return p;
}

std::string compact177(const QJsonObject &o)
{
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

bool close177(double a, double b, double rel)
{
    return std::isfinite(a) && std::fabs(a - b) <= rel * std::max(std::fabs(b), 1e-12);
}

// Parameters and standard errors as the RPC returns them, in the order a0, a1, ...
bool extract177(Kind177 k, const QJsonObject &r, std::vector<double> &p, std::vector<double> &se)
{
    p.clear();
    se.clear();
    if (k == Linear) {
        p = { r.value(QStringLiteral("intercept")).toDouble(NAN),
              r.value(QStringLiteral("slope")).toDouble(NAN) };
        se = { r.value(QStringLiteral("intercept_se")).toDouble(NAN),
               r.value(QStringLiteral("slope_se")).toDouble(NAN) };
        return true;
    }
    const QJsonArray pa = r.value(k == Polynomial ? QStringLiteral("params")
                                                  : QStringLiteral("param_values"))
                                  .toArray();
    const QJsonArray ea = r.value(k == Polynomial ? QStringLiteral("errors")
                                                  : QStringLiteral("error_values"))
                                  .toArray();
    for (const QJsonValue &v : pa)
        p.push_back(v.toDouble(NAN));
    for (const QJsonValue &v : ea)
        se.push_back(v.toDouble(NAN));
    return !p.empty() && p.size() == se.size();
}

struct Case177
{
    const char *tag;
    QJsonObject extra;
    int ref; // 0 unweighted, 1 weighted absolute, 2 weighted scaled
    const char *weighting;
    bool errorsScaled;
};

void runCase177(Rpc177 &rpc, Kind177 k, const QString &graph, const char *part, const Case177 &c)
{
    QJsonObject params = baseParams177(k, graph);
    for (auto it = c.extra.begin(); it != c.extra.end(); ++it)
        params[it.key()] = it.value();
    const QJsonObject resp = rpc.call(methodOf177(k), params);
    const std::string where =
            std::string(part) + ": " + kindName177(k) + " " + c.tag + " " + compact177(c.extra);
    if (resp.contains(QStringLiteral("error"))) {
        CHECK177(false, where << " failed: "
                              << compact177(resp.value(QStringLiteral("error")).toObject()));
        return;
    }
    const QJsonObject r = resp.value(QStringLiteral("result")).toObject();
    const bool quad = (k == Polynomial);
    const Ref177 &ref = c.ref == 0 ? (quad ? kQuadUnw : kLinUnw)
                                   : (c.ref == 1 ? (quad ? kQuadWAbs : kLinWAbs)
                                                 : (quad ? kQuadWSc : kLinWSc));
    // LM stops at its tolerance; the linear / polynomial solvers are exact.
    const double tol = (k == Nonlinear) ? 1e-5 : 1e-9;
    std::vector<double> p, se;
    const bool got = extract177(k, r, p, se);
    CHECK177(got && p.size() == ref.p.size(), where << " parameter count " << p.size());
    if (got && p.size() == ref.p.size()) {
        for (size_t i = 0; i < p.size(); ++i) {
            CHECK177(close177(p[i], ref.p[i], tol),
                     where << " a" << i << " = " << p[i] << ", numpy " << ref.p[i]);
            CHECK177(close177(se[i], ref.se[i], tol),
                     where << " se(a" << i << ") = " << se[i] << ", numpy " << ref.se[i]);
        }
    }
    CHECK177(r.value(QStringLiteral("weighting")).toString() == QLatin1String(c.weighting),
             where << " reports weighting '"
                   << r.value(QStringLiteral("weighting")).toString().toStdString() << "', want '"
                   << c.weighting << "'");
    CHECK177(r.value(QStringLiteral("errors_scaled")).isBool()
                     && r.value(QStringLiteral("errors_scaled")).toBool() == c.errorsScaled,
             where << " reports errors_scaled "
                   << compact177(QJsonObject { { QStringLiteral("v"),
                                                 r.value(QStringLiteral("errors_scaled")) } })
                   << ", want " << c.errorsScaled);
}

void expectError177(Rpc177 &rpc, Kind177 k, const QString &graph, const char *part,
                    const QJsonObject &extra)
{
    QJsonObject params = baseParams177(k, graph);
    for (auto it = extra.begin(); it != extra.end(); ++it)
        params[it.key()] = it.value();
    const QJsonObject resp = rpc.call(methodOf177(k), params);
    CHECK177(resp.contains(QStringLiteral("error")),
             part << ": " << kindName177(k) << " " << compact177(extra)
                  << " was accepted: " << compact177(resp.value(QStringLiteral("result")).toObject()));
}

QString makeGraph177(Rpc177 &rpc, ApplicationWindow *app, const QString &name, bool errorBars)
{
    Table *t = app->newTable(name, 10, 3);
    if (!t)
        return QString();
    t->setColName(0, QStringLiteral("X"));
    t->setColName(1, QStringLiteral("Y"));
    t->setColName(2, QStringLiteral("E"));
    t->setColPlotDesignation(0, SciDAVis::X);
    t->setColPlotDesignation(1, SciDAVis::Y);
    t->setColPlotDesignation(2, SciDAVis::yErr);
    for (int r = 0; r < 10; ++r) {
        t->setCell(r, 0, double(r));
        t->setCell(r, 1, kY177[r]);
        t->setCell(r, 2, kS177[r]);
    }
    QJsonObject p { { QStringLiteral("table"), t->name() },
                    { QStringLiteral("x_col"), 0 },
                    { QStringLiteral("y_cols"), QJsonArray { 1 } },
                    { QStringLiteral("style"), QStringLiteral("scatter") } };
    if (errorBars)
        p[QStringLiteral("y_err_col")] = 2;
    const QJsonObject resp = rpc.call(QStringLiteral("plot.xy"), p);
    const QJsonObject r = resp.value(QStringLiteral("result")).toObject();
    QString g = r.value(QStringLiteral("graph")).toString();
    if (g.isEmpty())
        g = r.value(QStringLiteral("name")).toString();
    return g;
}

} // namespace

int runSuite177FitWeightingAndErrorScaling(ApplicationWindow *mw)
{
    Q_UNUSED(mw)
    std::cout << "[INFO] Running Suite 177: fit weighting / scale_errors of fit_linear, "
                 "fit_polynomial and fit_nonlinear (R7N-01)...\n";
    g177Failures = 0;
    NonInteractive177 nonInteractive;

    {
        AppOwner177 w(new ApplicationWindow());
        Rpc177 rpc;
        rpc.srv = w->pythonAutomationServer();
        CHECK177(rpc.srv != nullptr, ": automation server");
        if (!rpc.srv)
            return 1;

        const QString gErr = makeGraph177(rpc, w.win, QStringLiteral("T177Err"), true);
        const QString gNo = makeGraph177(rpc, w.win, QStringLiteral("T177NoErr"), false);
        CHECK177(!gErr.isEmpty() && !gNo.isEmpty(), ": plot.xy for the two curves");
        if (gErr.isEmpty() || gNo.isEmpty())
            return 1;

        const QString kW = QStringLiteral("weighting");
        const QString kS = QStringLiteral("scale_errors");

        // ---- 177a: curve with Y error bars -----------------------------------------------------
        const std::vector<Case177> errCases = {
            { "default", QJsonObject {}, 1, "instrumental", false },
            { "scale false", QJsonObject { { kS, false } }, 1, "instrumental", false },
            { "scale true", QJsonObject { { kS, true } }, 2, "instrumental", true },
            { "none", QJsonObject { { kW, QStringLiteral("none") } }, 0, "none", true },
            { "none+scale false",
              QJsonObject { { kW, QStringLiteral("none") }, { kS, false } }, 0, "none", true },
            { "none+scale true",
              QJsonObject { { kW, QStringLiteral("none") }, { kS, true } }, 0, "none", true },
            { "instrumental", QJsonObject { { kW, QStringLiteral("instrumental") } }, 1,
              "instrumental", false },
            { "instrumental+scale false",
              QJsonObject { { kW, QStringLiteral("instrumental") }, { kS, false } }, 1,
              "instrumental", false },
            { "instrumental+scale true",
              QJsonObject { { kW, QStringLiteral("Instrumental") }, { kS, true } }, 2,
              "instrumental", true },
        };
        for (Kind177 k : { Linear, Polynomial, Nonlinear })
            for (const Case177 &c : errCases)
                runCase177(rpc, k, gErr, "a", c);

        // ---- 177b: curve without error bars ----------------------------------------------------
        const std::vector<Case177> noErrCases = {
            { "default", QJsonObject {}, 0, "none", true },
            { "scale false", QJsonObject { { kS, false } }, 0, "none", true },
            { "scale true", QJsonObject { { kS, true } }, 0, "none", true },
            { "none", QJsonObject { { kW, QStringLiteral("none") } }, 0, "none", true },
        };
        for (Kind177 k : { Linear, Polynomial, Nonlinear }) {
            for (const Case177 &c : noErrCases)
                runCase177(rpc, k, gNo, "b", c);
            expectError177(rpc, k, gNo, "b",
                           QJsonObject { { kW, QStringLiteral("instrumental") } });
        }

        // ---- 177c: values that are not understood ----------------------------------------------
        for (Kind177 k : { Linear, Polynomial, Nonlinear }) {
            expectError177(rpc, k, gErr, "c", QJsonObject { { kW, QStringLiteral("bogus") } });
            expectError177(rpc, k, gErr, "c", QJsonObject { { kW, 1 } });
            expectError177(rpc, k, gErr, "c", QJsonObject { { kS, QStringLiteral("maybe") } });
            expectError177(rpc, k, gErr, "c", QJsonObject { { kS, 2 } });
        }
    }

    if (g177Failures > 0) {
        std::cerr << "Suite 177 FAILED (" << g177Failures << " checks)" << std::endl;
        return 1;
    }
    std::cout << "Suite 177 PASS" << std::endl;
    return 0;
}
