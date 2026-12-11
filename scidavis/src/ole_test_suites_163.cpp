// Suite 163: regressions found by the 2026-11-28 Linux ASan+UBSan fuzzing campaign
// (scripts/fuzz/gen_corpus.py + rpc_fuzz.py).
//
//   163a every tab-separated line of the graph / 3D sections of test/testProject.sciprj and
//        test/3dplot.sciprj cut to its keyword or given INT_MIN in its first numeric field
//        (scripts/fuzz/gen_corpus.py also tries one field and 99999): loading must not crash or trip UBSan (Grid::load, enableAxes,
//        setAxesColors/NumColors, setAxesTitlesAlignment, setLabelsNumericFormat,
//        SymbolBox::style, CurveStyle / CaptionPolicy / TicksStyle enums, layout overflow,
//        axis baseline, 3D mesh line width)
//   163b ArrowMarker starts without a start arrow head (d_start_arrow was uninitialized) and
//        keeps finite pixel positions on a tiny axis range
//   163c plot.xy of 300 columns: one auto axis title / updatePlot per bulk insert (was O(N^3))
//   163d app.import_opj of test/Histo.opj fills its sheets without a formula recalculation per
//        cell (took minutes); a truncated copy with an empty project tree imports without
//        reading the tree's sentinel node
#include "ole_test_common.h"

#include "ArrowMarker.h"

namespace {

int g163Failures = 0;

#define CHECK163(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] " << msg << " (line " << __LINE__ << ")" << std::endl;            \
            ++g163Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractiveGuard163
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractiveGuard163()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractiveGuard163()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppWinGuard163
{
    ApplicationWindow *win = nullptr;
    explicit AppWinGuard163(ApplicationWindow *w) : win(w)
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
    ~AppWinGuard163()
    {
        if (win) {
            win->savedProject();
            win->setOleEmbeddedMode(true);
            delete win;
            QCoreApplication::processEvents();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        }
    }
    ApplicationWindow *operator->() const { return win; }
    operator ApplicationWindow *() const { return win; }
};

struct Rpc163
{
    PythonAutomationServer *srv = nullptr;
    int id = 16300;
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
    static bool ok(const QJsonObject &r) { return !r.contains(QStringLiteral("error")); }
    static QJsonObject result(const QJsonObject &r) { return r.value(QStringLiteral("result")).toObject(); }
};

QString sourceFile163(const QString &rel)
{
#ifdef TORIGRAPH_SOURCE_DIR
    return QDir(QStringLiteral(TORIGRAPH_SOURCE_DIR)).filePath(rel);
#else
    const QStringList bases = {
        QCoreApplication::applicationDirPath() + QStringLiteral("/../.."),
        QCoreApplication::applicationDirPath() + QStringLiteral("/../../.."),
        QDir::currentPath(),
        QDir::currentPath() + QStringLiteral("/.."),
    };
    for (const QString &base : bases) {
        const QString cand = QDir(base).filePath(rel);
        if (QFileInfo::exists(cand))
            return cand;
    }
    return QDir(QCoreApplication::applicationDirPath() + QStringLiteral("/../..")).filePath(rel);
#endif
}

// Line variants like scripts/fuzz/gen_corpus.py gen_project_line_sweep().
QList<QPair<QString, QString>> lineSweep163(const QString &text)
{
    QList<QPair<QString, QString>> out;
    const QStringList lines = text.split(QLatin1Char('\n'));
    QSet<QString> seen;
    bool inWindow = false;
    for (int i = 0; i < lines.size(); ++i) {
        const QString &ln = lines.at(i);
        if (ln.startsWith(QLatin1String("<multiLayer>")) || ln.startsWith(QLatin1String("<SurfacePlot>"))
            || ln.startsWith(QLatin1String("<matrix>")) || ln.startsWith(QLatin1String("<note>")))
            inWindow = true;
        if (!inWindow || !ln.contains(QLatin1Char('\t')) || ln.startsWith(QLatin1String("<table")))
            continue;
        const QStringList f = ln.split(QLatin1Char('\t'));
        const QString key = f.first();
        if (seen.contains(key))
            continue;
        seen.insert(key);
        QList<QPair<QString, QString>> vars;
        vars << qMakePair(QStringLiteral("cut1"), f.first());
        for (int k = 1; k < f.size(); ++k) {
            bool isInt = false;
            f.at(k).toLongLong(&isInt);
            if (!isInt)
                continue;
            for (const QString &v : { QStringLiteral("-2147483648") }) {
                QStringList g = f;
                g[k] = v;
                vars << qMakePair(v, g.join(QLatin1Char('\t')));
            }
            break;
        }
        for (const auto &v : vars) {
            QStringList m = lines;
            m[i] = v.second;
            out << qMakePair(key + QLatin1Char('/') + v.first, m.join(QLatin1Char('\n')));
        }
    }
    return out;
}

} // namespace

int runSuite163FuzzCampaignRegressions(ApplicationWindow *mw)
{
    std::cout << "[INFO] Suite 163: runSuite163FuzzCampaignRegressions\n";
    (void)mw;
    g163Failures = 0;
    NonInteractiveGuard163 niGuard;
    QTemporaryDir tmp;
    CHECK163(tmp.isValid(), "163: temp dir");

    // ---------------- 163a: damaged project lines ----------------
    {
        int loaded = 0;
        for (const QString &seed : { QStringLiteral("test/testProject.sciprj"),
                                     QStringLiteral("test/3dplot.sciprj") }) {
            QFile f(sourceFile163(seed));
            CHECK163(f.open(QIODevice::ReadOnly), "163a: cannot read " << seed.toStdString());
            if (!f.isOpen())
                continue;
            const QString text = QString::fromUtf8(f.readAll());
            const auto variants = lineSweep163(text);
            CHECK163(variants.size() >= 10, "163a: too few line variants for " << seed.toStdString());
            for (const auto &v : variants) {
                const QString path = tmp.filePath(QStringLiteral("sweep163.sciprj"));
                QFile out(path);
                if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
                    continue;
                out.write(v.second.toUtf8());
                out.close();
                AppWinGuard163 app(new ApplicationWindow());
                app->loadProject(path); // any result; a crash / UBSan report ends the run
                for (MyWidget *w : app->windowsList()) {
                    if (auto *ml = qobject_cast<MultiLayer *>(w)) {
                        for (Graph *g : ml->layersList())
                            g->replot();
                    }
                }
                QCoreApplication::processEvents();
                ++loaded;
            }
        }
        std::cout << "[INFO] 163a: " << loaded << " damaged-line projects loaded without a crash\n";
    }

    // ---------------- 163b: ArrowMarker ----------------
    {
        ArrowMarker a;
        CHECK163(!a.hasStartArrow(), "163b: a new arrow must not draw a start arrow head");
        CHECK163(a.hasEndArrow(), "163b: a new arrow draws its end arrow head");

        AppWinGuard163 app(new ApplicationWindow());
        MultiLayer *ml = app->newGraph(QStringLiteral("G163b"));
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK163(g != nullptr, "163b: graph");
        if (g) {
            g->setScale(QwtPlot::xBottom, 0.0, 1e-16);
            g->setScale(QwtPlot::yLeft, 0.0, 1e-16);
            auto *arrow = new ArrowMarker();
            arrow->drawEndArrow(false);
            g->addArrow(arrow); // takes a copy
            QCoreApplication::processEvents();
            // a far-away line on a 1e-16 wide scale: pixel positions overflowed int (UB)
            auto *farArrow = new ArrowMarker();
            farArrow->setBoundingRect(0.0, 0.0, 1.0, 1.0); // 1e16 canvas widths away
            g->addArrow(farArrow);
            delete arrow;
            delete farArrow;
            g->replot();
        }
    }

    // ---------------- 163c: bulk plot ----------------
    {
        AppWinGuard163 app(new ApplicationWindow());
        const int n = 300;
        Table *t = app->newTable(QStringLiteral("T163c"), 3, n);
        CHECK163(t != nullptr, "163c: table");
        if (t) {
            for (int c = 0; c < n; ++c) {
                for (int r = 0; r < 3; ++r)
                    t->setCell(r, c, double(r + c));
            }
            QStringList ys;
            for (int c = 1; c < n; ++c)
                ys << t->colName(c);
            QElapsedTimer timer;
            timer.start();
            MultiLayer *ml = app->multilayerPlot(t, ys, Graph::LineSymbols);
            const qint64 ms = timer.elapsed();
            std::cout << "[INFO] 163c: plotting " << ys.size() << " curves took " << ms << " ms\n";
            Graph *g = ml ? ml->activeGraph() : nullptr;
            CHECK163(g && g->curves() == n - 1, "163c: expected " << n - 1 << " curves");
            CHECK163(ms < 8000 * kTestTimingScale, "163c: plotting " << n - 1 << " curves took " << ms << " ms");
            if (g) {
                // The X title follows the X column once the bulk insert is done (with several Y
                // columns the Y title stays empty, as before the change).
                CHECK163(!g->axisTitle(QwtPlot::xBottom).trimmed().isEmpty(),
                         "163c: auto X axis title missing after the bulk insert");
            }
        }
    }

    // ---------------- 163d: Origin .opj import speed ----------------
#ifdef ORIGIN_IMPORT
    {
        const QString histo = sourceFile163(QStringLiteral("test/Histo.opj"));
        if (QFileInfo::exists(histo)) {
            AppWinGuard163 app(new ApplicationWindow());
            PythonAutomationServer srv(app);
            Rpc163 rpc{ &srv };
            QElapsedTimer timer;
            timer.start();
            const QJsonObject r = rpc.call(QStringLiteral("app.import_opj"),
                                           QJsonObject{ { "path", histo } });
            const qint64 ms = timer.elapsed();
            std::cout << "[INFO] 163d: importing Histo.opj took " << ms << " ms\n";
            CHECK163(Rpc163::ok(r) && Rpc163::result(r).value(QStringLiteral("ok")).toBool(),
                     "163d: import_opj failed: "
                             << QString::fromUtf8(QJsonDocument(r).toJson(QJsonDocument::Compact)).toStdString());
            // Guards against the old multi-minute import; a loaded machine took 7.7 s in the
            // release build, so the limit leaves room for that (x kTestTimingScale under ASan).
            const qint64 limit163d = 20000LL * kTestTimingScale;
            CHECK163(ms < limit163d, "163d: importing Histo.opj took " << ms << " ms");

            // Truncated to 70 %: the project tree has no folder below the top node; the import
            // read the tree's sentinel node (SEGV in decodeMbcs).
            QFile in(histo);
            if (in.open(QIODevice::ReadOnly)) {
                const QByteArray all = in.readAll();
                const QString cut = tmp.filePath(QStringLiteral("histo_trunc70.opj"));
                QFile out(cut);
                if (out.open(QIODevice::WriteOnly)) {
                    out.write(all.left(all.size() * 7 / 10));
                    out.close();
                    AppWinGuard163 app2(new ApplicationWindow());
                    PythonAutomationServer srv2(app2);
                    Rpc163 rpc2{ &srv2 };
                    rpc2.call(QStringLiteral("app.import_opj"), QJsonObject{ { "path", cut } });
                    std::cout << "[INFO] 163d: truncated Histo.opj import returned\n";
                }
            }
        }
    }
#endif

    if (g163Failures) {
        std::cerr << "[FAIL] Suite 163: " << g163Failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "[PASS] Suite 163\n";
    return 0;
}
