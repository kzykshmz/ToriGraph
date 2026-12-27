/***************************************************************************
    File                 : ole_test_suites_229.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 229: OLE server, PPTX export and JSON-RPC server.
                           One lettered block per fixed defect (229a, 229b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "BoxCurve.h"
#include "ExtraPlotTypes.h"
#include "FirstRunGuide.h"
#include "Graph.h"
#include "I18nJapanese.h"
#include "Matrix.h"
#include "ModernRibbonAndHud.h"
#include "MultiLayer.h"
#include "PptxExport.h"
#include "PythonAutomationServer.h"
#include "ShortcutManager.h"
#include "SmoothCurveDialog.h"
#include "Table.h"
#include "core/Project.h"

#include <QElapsedTimer>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLockFile>
#include <QMenu>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QStatusBar>
#include <QTabBar>
#include <QTableView>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QtMath>
#include <QToolButton>
#include <QUndoStack>

#include <cmath>
#include <limits>

// =============================================================================
// Suite 229: OLE server, PPTX export and JSON-RPC server
//   229a A rolled-back atomic app.batch, and a failed app.open_project, keep the open project
//        as it was: modified state, project file lock and read-only state (opened while another
//        process holds the lock).
//   229b Every message of the PowerPoint export has a Japanese translation.
//   229c "Violin Plot" on a box plot is one undo step; on a line graph it says what it needs.
//   229d Ribbon and menu commands that do not suit the active window leave a message.
//   229e Ribbon "Savitzky-Golay Smooth" opens the smoothing dialog, "Savitzky-Golay Derivative"
//        the derivative dialog.
//   229f The row numbers of a matrix fit into its rows in both interface styles.
//   229g The tabs of the Welch PSD dialog are not cut off.
//   229h graph.set_axis unit_format also rewrites an axis title that was typed in.
//   229i The in-app texts about Ctrl+Wheel, and the name of the Object Manager in the View menu,
//        follow the interface style.
//   229j Every analysis or plot command is one Undo step for the tables and one for the graph, and
//        work can go on after its sheets were undone.
// =============================================================================

namespace {
int g229Failures = 0;

[[maybe_unused]] void check229(bool ok, const char *what)
{
    if (ok)
        return;
    ++g229Failures;
    std::cerr << "Suite 229 FAIL: " << what << std::endl;
}
struct AppWinGuard229
{
    ApplicationWindow *win = nullptr;
    QVariant prevNonInteractive;
    AppWinGuard229() : prevNonInteractive(qApp->property("torigraph_noninteractive"))
    {
        qApp->setProperty("torigraph_noninteractive", true);
        win = new ApplicationWindow;
        win->setHeadlessMode(true);
        win->applyUserSettings();
    }
    ~AppWinGuard229()
    {
        win->savedProject();
        win->releaseProjectFileLock();
        win->setOleEmbeddedMode(true);
        delete win;
        QCoreApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
    }
    AppWinGuard229(const AppWinGuard229 &) = delete;
    AppWinGuard229 &operator=(const AppWinGuard229 &) = delete;
};

QJsonObject call229(PythonAutomationServer &srv, const QString &method, const QJsonObject &params)
{
    return srv.handleRpcRequest(QJsonObject { { "jsonrpc", "2.0" },
                                              { "id", 229 },
                                              { "method", method },
                                              { "params", params } });
}

// {"method": method, "params": params}
QJsonObject step229(const char *method, const QJsonObject &params)
{
    return QJsonObject { { "method", method }, { "params", params } };
}

// Runs `first` and then a step that fails; true when the batch was rolled back.
bool failedBatch229(PythonAutomationServer &srv, const QJsonObject &first)
{
    const QJsonArray cmds { first,
                            step229("table.get_info", QJsonObject { { "table", "no such" } }) };
    const QJsonObject res = call229(srv, QStringLiteral("app.batch"),
                                    QJsonObject { { "commands", cmds } })
                                    .value(QStringLiteral("result"))
                                    .toObject();
    return !res.value(QStringLiteral("ok")).toBool(true)
            && res.value(QStringLiteral("rolled_back")).toBool();
}

bool lockHeld229(ApplicationWindow *app, const QString &project)
{
    QLockFile probe(app->projectLockFilePath(project));
    probe.setStaleLockTime(0);
    return !probe.tryLock(20);
}

QByteArray fileBytes229(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

void rollbackKeepsProjectState229()
{
    QTemporaryDir tmp;
    check229(tmp.isValid(), "229a: temp dir");
    const QString path = tmp.filePath(QStringLiteral("project229.sciprj"));
    const QString other = tmp.filePath(QStringLiteral("other229.sciprj"));
    const QJsonObject setCell = step229(
            "table.set_cell",
            QJsonObject { { "table", "T229" }, { "row", 0 }, { "col", 0 }, { "value", 5.0 } });

    AppWinGuard229 app;
    PythonAutomationServer srv(app.win);
    Table *t = app.win->newTable(QStringLiteral("T229"), 3, 2);
    t->setCell(0, 0, 42.0);
    app.win->modifiedProject();

    check229(failedBatch229(srv, setCell), "229a: untitled: batch rolled back");
    check229(!app.win->saved, "229a: untitled project with unsaved data stays modified");

    call229(srv, QStringLiteral("app.save_project"), QJsonObject { { "path", path } });
    check229(app.win->saved && lockHeld229(app.win, path), "229a: saved project holds its lock");
    check229(failedBatch229(srv, setCell), "229a: saved project: batch rolled back");
    check229(app.win->saved, "229a: saved project stays unmodified");
    check229(!app.win->windowTitle().endsWith(QLatin1Char('*')), "229a: title without marker");
    check229(lockHeld229(app.win, path), "229a: the lock of the open project is kept");

    // a step that makes another file the current project
    check229(failedBatch229(srv, step229("app.save_project", QJsonObject { { "path", other } })),
             "229a: save_project step: batch rolled back");
    check229(app.win->projectname == path && lockHeld229(app.win, path)
                     && !lockHeld229(app.win, other),
             "229a: name and lock return to the project that was open before the batch");
    check229(failedBatch229(srv, step229("app.new_project", QJsonObject { { "force", true } })),
             "229a: new_project step: batch rolled back");
    check229(app.win->projectname == path && lockHeld229(app.win, path),
             "229a: lock taken again after a new_project step");


    // a step that saves changed data over the project file: the restored project differs from it
    QThread::msleep(20);
    const QJsonArray saveOver { setCell, step229("app.save_project", QJsonObject {}),
                                step229("table.get_info", QJsonObject { { "table", "no such" } }) };
    call229(srv, QStringLiteral("app.batch"), QJsonObject { { "commands", saveOver } });
    Table *restored = app.win->table(QStringLiteral("T229"));
    check229(restored && std::abs(restored->cell(0, 0) - 42.0) < 1e-12 && !app.win->saved,
             "229a: modified when a rolled-back step has overwritten the project file");

#ifdef Q_OS_WIN
    // Another (living) process holds the lock and the user chose "Open Read-Only".
    app.win->releaseProjectFileLock();
    QProcess holder;
    holder.start(QStringLiteral("ping"),
                 { QStringLiteral("-n"), QStringLiteral("60"), QStringLiteral("127.0.0.1") });
    check229(holder.waitForStarted(10000), "229a: lock holder process started");
    {
        QFile lock(app.win->projectLockFilePath(path));
        check229(lock.open(QIODevice::WriteOnly | QIODevice::Truncate), "229a: foreign lock file");
        wchar_t image[MAX_PATH] = {};
        DWORD len = MAX_PATH;
        HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE,
                               static_cast<DWORD>(holder.processId()));
        check229(h && QueryFullProcessImageNameW(h, 0, image, &len), "229a: name of the process");
        if (h)
            CloseHandle(h);
        // QLockFile format: pid, application name, host name
        const QString appName = QFileInfo(QString::fromWCharArray(image)).completeBaseName();
        lock.write(QByteArray::number(holder.processId()) + '\n' + appName.toUtf8() + '\n'
                   + QSysInfo::machineHostName().toLocal8Bit() + "\n");
    }
    check229(app.win->isProjectFileLockedByOther(path), "229a: the project is locked by another");
    QTimer clicker;
    QObject::connect(&clicker, &QTimer::timeout, []() {
        for (QWidget *w : QApplication::topLevelWidgets()) {
            auto *box = qobject_cast<QMessageBox *>(w);
            if (!box || !box->isVisible())
                continue;
            for (QAbstractButton *b : box->buttons()) {
                if (box->buttonRole(b) == QMessageBox::AcceptRole) {
                    b->click();
                    return;
                }
            }
        }
    });
    clicker.start(20);
    check229(app.win->acquireProjectFileLock(path, true), "229a: opened read-only");
    clicker.stop();

    const QByteArray onDisk = fileBytes229(path);
    app.win->table(QStringLiteral("T229"))->setCell(0, 0, 43.0);
    app.win->modifiedProject();
    check229(!app.win->saveProject() && fileBytes229(path) == onDisk,
             "229a: a read-only project is not saved over the other process's file");
    check229(failedBatch229(srv, setCell), "229a: read-only: batch rolled back");
    check229(!app.win->saved, "229a: read-only: modified state kept");
    check229(!app.win->saveProject() && fileBytes229(path) == onDisk,
             "229a: still read-only after a rolled-back batch");
    check229(failedBatch229(srv, step229("app.new_project", QJsonObject { { "force", true } })),
             "229a: read-only, new_project step: batch rolled back");
    check229(!app.win->saveProject() && fileBytes229(path) == onDisk,
             "229a: still read-only after a rolled-back new_project step");
    {
        QFile bad(other);
        check229(bad.open(QIODevice::WriteOnly | QIODevice::Truncate), "229a: truncated project");
        bad.write("ToriGraph 020000 PROJECT FILE\n<scripting-lang>\tmuParser\n"
                  "<windows>\t3\n<table>\n");
    }
    check229(call229(srv, QStringLiteral("app.open_project"),
                     QJsonObject { { "path", other }, { "force", true } })
                     .contains(QStringLiteral("error")),
             "229a: the truncated project is refused");
    check229(!app.win->saveProject() && fileBytes229(path) == onDisk,
             "229a: still read-only after a failed app.open_project");
    Table *kept = app.win->table(QStringLiteral("T229"));
    check229(kept && std::abs(kept->cell(0, 0) - 43.0) < 1e-12, "229a: data kept");
    holder.kill();
    holder.waitForFinished(10000);
#endif
}

void pptxMessagesTranslated229()
{
    ToriGraphPptx::registerTranslations();
    for (const char *en :
         { "The existing PowerPoint file contains too many archive entries.",
           "The existing PowerPoint file exceeds the maximum allowed decompressed size (256 MB).",
           "The graph window was closed during export.", "The graph window was closed or deleted.",
           "Application window was closed during PowerPoint export." }) {
        const QString ja = ToriGraphFullJapaneseTranslator::lookupJapaneseInContext(
                QStringLiteral("ToriGraphPptx"), QString::fromUtf8(en));
        check229(!ja.isEmpty() && ja != QString::fromUtf8(en), en);
    }
}

// A visible (never on screen), interactive main window; dialogs are closed by the caller's timer.
struct InteractiveApp229
{
    ApplicationWindow *win = nullptr;
    QVariant prevNonInteractive;
    QString prevLanguage;
    explicit InteractiveApp229(const char *style)
        : prevNonInteractive(qApp->property("torigraph_noninteractive"))
    {
        qApp->setProperty("torigraph_noninteractive", false);
        win = new ApplicationWindow;
        win->setAttribute(Qt::WA_DontShowOnScreen, true);
        win->applyUserSettings();
        prevLanguage = win->appLanguage;
        win->setUiStyleByName(QString::fromLatin1(style), false);
        win->confirmCloseTable = win->confirmCloseMatrix = win->confirmClosePlot2D = false;
        win->confirmClosePlot3D = win->confirmCloseFolder = win->confirmCloseNotes = false;
        win->resize(1600, 900);
        win->show();
        pump(60);
    }
    ~InteractiveApp229()
    {
        if (win->appLanguage != prevLanguage)
            win->switchToLanguage(prevLanguage);
        win->savedProject();
        win->setOleEmbeddedMode(true);
        delete win;
        QCoreApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
    }
    InteractiveApp229(const InteractiveApp229 &) = delete;
    InteractiveApp229 &operator=(const InteractiveApp229 &) = delete;

    static void pump(int ms)
    {
        QElapsedTimer t;
        t.start();
        do {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        } while (t.elapsed() < ms);
    }
    void activate(MyWidget *w)
    {
        win->d_workspace.setActiveSubWindow(w);
        pump(30);
    }
    // Clicks the ribbon button or ribbon menu entry with this (English) text.
    bool ribbon(const char *text)
    {
        ModernRibbonBar *bar = win->modernRibbonBar();
        const QString wanted = QString::fromUtf8(text);
        QList<QAction *> entries;
        for (QMenu *m : bar->findChildren<QMenu *>())
            entries += m->actions();
        for (QAction *a : entries) {
            if (a->text().remove(QLatin1Char('&')) == wanted && !a->menu()) {
                a->trigger();
                return true;
            }
        }
        for (QToolButton *b : bar->findChildren<QToolButton *>()) {
            if (b->text().remove(QLatin1Char('&')) == wanted && !b->menu()) {
                b->click();
                return true;
            }
        }
        return false;
    }
};

Table *data229(ApplicationWindow *app)
{
    Table *t = app->newTable(QStringLiteral("D229"), 30, 3);
    for (int i = 0; i < 30; ++i) {
        t->setCell(i, 0, i + 1);
        t->setCell(i, 1, 5.0 + std::sin(i * 0.4));
        t->setCell(i, 2, 2.0 + 0.3 * i);
    }
    return t;
}

int violins229(Graph *g)
{
    int n = 0;
    for (int i = 0; i < g->curves(); ++i) {
        if (auto *bc = dynamic_cast<BoxCurve *>(g->curve(i)))
            n += bc->violinMode() ? 1 : 0;
    }
    return n;
}

void violinUndo229()
{
    AppWinGuard229 app;
    Table *t = data229(app.win);
    const QStringList cols { t->colName(1), t->colName(2) };
    MultiLayer *box = app.win->multilayerPlot(t, cols, Graph::Box);
    check229(box && box->activeGraph() && box->activeGraph()->curves() == 2, "229c: box plot");
    if (!box)
        return;
    app.win->d_workspace.setActiveSubWindow(box);
    const int before = box->undoStack()->count();
    app.win->plotViolin();
    check229(violins229(box->activeGraph()) == 2, "229c: both boxes became violins");
    check229(box->undoStack()->count() == before + 1, "229c: one undo step");
    box->undoStack()->undo();
    check229(violins229(box->activeGraph()) == 0, "229c: undo restores the box plot");
    box->undoStack()->redo();
    check229(violins229(box->activeGraph()) == 2, "229c: redo");

    MultiLayer *line = app.win->multilayerPlot(t, cols, Graph::Line);
    app.win->d_workspace.setActiveSubWindow(line);
    app.win->statusBar()->clearMessage();
    const int lineBefore = line->undoStack()->count();
    app.win->plotViolin();
    check229(!app.win->statusBar()->currentMessage().isEmpty(), "229c: line graph: message");
    check229(line->undoStack()->count() == lineBefore, "229c: line graph: no undo step");
}

void commandsLeaveMessage229()
{
    InteractiveApp229 app("torigraph");
    ApplicationWindow *w = app.win;
    w->switchToEnglish();
    QStringList dialogs;
    QTimer closer;
    QObject::connect(&closer, &QTimer::timeout, [&dialogs]() {
        if (QWidget *m = QApplication::activeModalWidget()) {
            dialogs << m->windowTitle();
            m->close();
        }
    });
    closer.start(20);
    const auto expectMessage = [&](const char *context, const std::vector<const char *> &commands) {
        for (const char *cmd : commands) {
            const std::string what = std::string("229d: ") + context + ": " + cmd;
            w->statusBar()->clearMessage();
            dialogs.clear();
            const int windows = w->windowsList().size();
            check229(app.ribbon(cmd), (what + " (command not found)").c_str());
            check229(!w->statusBar()->currentMessage().isEmpty(), what.c_str());
            check229(dialogs.isEmpty() && w->windowsList().size() == windows,
                     (what + " (only a message)").c_str());
        }
    };
    const std::vector<const char *> graphTools {
        "Pointer", "Zoom", "Text", "Arrow", "Legend", "Add/Remove Curve", "Add Image",
        "Add Error Bars...", "Polar / Function Plot..."
    };
    expectMessage("no window", graphTools);
    expectMessage("no window",
                  { "Savitzky-Golay Smooth", "FFT Spectrum", "Group ANOVA (Parametric)",
                    "Nonparametric (Mann-Whitney / Kruskal-Wallis)", "Two-Way ANOVA",
                    "Normality Test", "Outlier Test", "Paired Plot", "PCA Biplot", "Correlation",
                    "Clustering", "Set Z", "Clear Role", "Weibull", "Pole Figure", "Violin Plot",
                    "Histogram + Cumulative %", "Color-Mapped Scatter (Z)", "Waterfall / Y-Stack",
                    "Vector Field (XYXY)", "2D Density (2D Histogram)", "Vertical 2 Layers",
                    "4 Layers", "Export PDF" });
    Table *t = data229(w);
    app.activate(t);
    expectMessage("worksheet", graphTools);
    expectMessage("worksheet", { "Fill Down" });

    // commands of the GUI 1.0.0 menus
    const auto expectSlotMessage = [&](QObject *target, const std::vector<const char *> &slots_) {
        for (const char *slot : slots_) {
            w->statusBar()->clearMessage();
            dialogs.clear();
            check229(QMetaObject::invokeMethod(target, slot, Qt::DirectConnection), slot);
            check229(!w->statusBar()->currentMessage().isEmpty() && dialogs.isEmpty(),
                     (std::string("229d: slot ") + slot).c_str());
        }
    };
    const int columns = t->numCols();
    const int undoCount = t->d_future_table->undoStack()->count();
    expectSlotMessage(t->d_future_table,
                      { "setSelectedColumnsAsY", "addColumns", "insertEmptyColumns",
                        "removeSelectedColumns", "clearSelectedColumns", "normalizeSelectedColumns",
                        "sortSelectedColumns", "fillSelectedCellsWithRowNumbers" });
    check229(t->numCols() == columns && t->d_future_table->undoStack()->count() == undoCount,
             "229d: no undo step without a selected column");
    expectSlotMessage(w, { "translateCurveVert", "translateCurveHor", "fitAutoPeakGauss" });

    MultiLayer *line = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
    app.activate(line);
    expectSlotMessage(w, { "alignObjectsLeft", "bringSelectedObjectToFront" });
    expectMessage("line graph", { "Violin Plot", "Vector Field (XYXY)", "Vertical 2 Layers",
                                  "4 Layers", "Set Z", "Clear Role" });

    app.activate(w->newMatrix(QStringLiteral("M229"), 5, 5));
    expectMessage("matrix", graphTools);
    expectMessage("matrix", { "Violin Plot", "Vector Field (XYXY)", "Double-Y", "FFT Spectrum",
                              "Waterfall / Y-Stack", "4 Layers" });
}

void savGolEntries229()
{
    InteractiveApp229 app("torigraph");
    ApplicationWindow *w = app.win;
    w->switchToEnglish();
    Table *t = data229(w);
    app.activate(w->multilayerPlot(t, { t->colName(1) }, Graph::Line));
    bool smooth = false;
    QString title;
    QTimer closer;
    QObject::connect(&closer, &QTimer::timeout, [&]() {
        if (QWidget *m = QApplication::activeModalWidget()) {
            smooth = qobject_cast<SmoothCurveDialog *>(m) != nullptr;
            title = m->windowTitle();
            m->close();
        }
    });
    closer.start(20);
    check229(app.ribbon("Savitzky-Golay Smooth") && smooth, "229e: smoothing dialog");
    title.clear();
    check229(app.ribbon("Savitzky-Golay Derivative")
                     && title == QLatin1String("Savitzky-Golay Derivative"),
             "229e: derivative dialog");
}

// Height in pixels of the text drawn in one section of a vertical header.
int inkRows229(QHeaderView *h, int section)
{
    const QRect r(0, h->sectionViewportPosition(section), h->viewport()->width(),
                  h->sectionSize(section));
    const QImage img = h->viewport()->grab(r).toImage().convertToFormat(QImage::Format_RGB32);
    const qreal dpr = img.devicePixelRatio();
    const int border = qCeil(2 * dpr);
    int rows = 0;
    for (int y = border; y < img.height() - border; ++y) {
        bool ink = false;
        for (int x = border; x < img.width() - border && !ink; ++x)
            ink = qGray(img.pixel(x, y)) < 140;
        rows += ink ? 1 : 0;
    }
    return rows;
}

void matrixRowHeader229(const char *style)
{
    InteractiveApp229 app(style);
    Matrix *m = app.win->newMatrix(QStringLiteral("M229"), 12, 6);
    app.activate(m);
    bool found = false;
    for (QTableView *v : m->findChildren<QTableView *>()) {
        QHeaderView *h = v->verticalHeader();
        if (!h || h->count() < 12)
            continue;
        found = true;
        // the row number is drawn as tall as in a row with plenty of room
        const int drawn = inkRows229(h, 7);
        h->resizeSection(7, 48);
        const int full = inkRows229(h, 7);
        check229(full > 4 && drawn == full,
                 (std::string("229f: row number cut off (") + style + "): "
                  + std::to_string(drawn) + " of " + std::to_string(full) + " px")
                         .c_str());
    }
    check229(found, "229f: matrix view");
}

void welchTabs229(bool japanese)
{
    InteractiveApp229 app("torigraph");
    ApplicationWindow *w = app.win;
    if (japanese)
        w->switchToJapanese();
    else
        w->switchToEnglish();
    Table *t = data229(w);
    app.activate(w->multilayerPlot(t, { t->colName(1), t->colName(2) }, Graph::Line));
    int bars = 0;
    QTimer closer;
    QObject::connect(&closer, &QTimer::timeout, [&]() {
        QWidget *m = QApplication::activeModalWidget();
        if (!m)
            return;
        for (QTabBar *b : m->findChildren<QTabBar *>()) {
            ++bars;
            check229(b->tabRect(b->count() - 1).right() < b->width(),
                     japanese ? "229g: last tab is cut off (ja)" : "229g: last tab is cut off (en)");
        }
        m->close();
    });
    closer.start(100);
    w->showWelchPsdCoherenceDialog();
    check229(bars > 0, "229g: dialog with tabs opened");
}

void unitFormatOfTypedTitle229()
{
    AppWinGuard229 app;
    PythonAutomationServer srv(app.win);
    Table *t = data229(app.win);
    t->setColName(1, QStringLiteral("Stress"));
    MultiLayer *ml = app.win->multilayerPlot(t, { t->colName(1) }, Graph::Line);
    Graph *g = ml->activeGraph();
    const auto set = [&](QJsonObject p) {
        p.insert(QStringLiteral("graph"), ml->name());
        p.insert(QStringLiteral("axis"), QStringLiteral("left"));
        const QJsonObject res = call229(srv, QStringLiteral("graph.set_axis"), p);
        check229(!res.contains(QStringLiteral("error")), "229h: set_axis accepted");
        return g->axisTitle(QwtPlot::yLeft);
    };
    set({ { "title", "Stress (MPa)" } });
    check229(set({ { "unit_format", "slash" } }) == QLatin1String("Stress / MPa"), "229h: slash");
    check229(set({ { "unit_format", "bracket" } }) == QLatin1String("Stress [MPa]"),
             "229h: bracket");
    check229(set({ { "unit_format", "paren" } }) == QLatin1String("Stress (MPa)"), "229h: paren");
    check229(set({ { "title", "Strain (%)" }, { "unit_format", "slash" } })
                     == QLatin1String("Strain / %"),
             "229h: title and unit_format in one call");
    check229(set({ { "title", "Count" }, { "unit_format", "slash" } }) == QLatin1String("Count"),
             "229h: a title without a unit stays");
}

void wheelTextsFollowStyle229()
{
    for (const char *style : { "originpro", "torigraph" }) {
        const bool origin = qstrcmp(style, "originpro") == 0;
        InteractiveApp229 app(style);
        ApplicationWindow *w = app.win;
        w->switchToEnglish();
        Table *t = data229(w);
        MultiLayer *ml = w->multilayerPlot(t, { t->colName(1) }, Graph::Line);
        app.activate(ml);
        FirstRunGuideCard card(ml);
        QString text;
        for (QLabel *l : card.findChildren<QLabel *>())
            text += l->text();
        check229(text.contains(QLatin1String("Ctrl+Wheel")), "229i: tip about Ctrl+Wheel");
        check229(text.contains(QLatin1String("zooms the axes")) == origin,
                 "229i: Ctrl+Wheel inside the frame zooms the axes only in GUI 1.0.0");
        const QString action = w->findChild<QAction *>(QStringLiteral("actionToggleGraphInspector"))->text().remove(QLatin1Char('&'));
        check229(action.startsWith(QLatin1String("Object Manager")) == origin,
                 "229i: View menu names the panel like its title");
    }
    AppWinGuard229 app;
    int wheelRows = 0;
    for (const ToriShortcuts::Entry &e : ToriShortcuts::collectEntries(app.win)) {
        wheelRows += e.shortcut.contains(QLatin1String("Ctrl+Wheel"))
                        || e.shortcut.contains(QStringLiteral("Ctrl+\u30db\u30a4\u30fc\u30eb"))
                ? 1
                : 0;
    }
    check229(wheelRows == 2, "229i: shortcut list: Ctrl+Wheel outside and inside the frame");
}

// Closes whatever dialogs an action opens with their main button.
struct DialogAccepter229
{
    QTimer timer;
    QPointer<QDialog> last;
    DialogAccepter229()
    {
        QObject::connect(&timer, &QTimer::timeout, [this]() {
            auto *d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!d)
                return;
            if (d == last) { // a tool that stays open after its work
                d->reject();
                return;
            }
            last = d;
            if (!press(d))
                d->accept();
        });
        timer.start(30);
    }
    static bool press(QDialog *d)
    {
        static const QStringList names { "OK", "Fit", "Smooth", "Interpolate", "Run Peak Fit" };
        QPushButton *main = nullptr;
        for (QPushButton *b : d->findChildren<QPushButton *>()) {
            const QString text = b->text().remove(QLatin1Char('&'));
            if (b->isEnabled()
                && (names.contains(text, Qt::CaseInsensitive) || (!main && b->isDefault())))
                main = b;
        }
        if (main)
            main->click();
        return main != nullptr;
    }
    static void pressModeless(InteractiveApp229 &app)
    {
        QList<QPointer<QDialog>> dialogs;
        for (QWidget *w : QApplication::topLevelWidgets()) {
            if (auto *d = qobject_cast<QDialog *>(w))
                dialogs << d;
        }
        for (const QPointer<QDialog> &d : dialogs) {
            if (d && d->isVisible() && !d->isModal())
                press(d);
            app.pump(30);
            if (d && d->isVisible())
                d->close();
        }
    }
};

void oneUndoStep229(const char *style)
{
    enum Window { OnTable, OnGraph, OnMatrix };
    static const struct
    {
        const char *action;
        Window window;
    } kActions[] = {
        { "Duplicate", OnTable },
        { "Statistics on Columns", OnTable },
        { "Statistics on Rows", OnTable },
        { "Fit Polynomial ...", OnTable },
        { "LOWESS Smooth...", OnTable },
        { "Interpolate ...", OnTable },
        { "Principal Component Analysis (PCA Biplot)...", OnTable },
        { "Low Pass...", OnGraph },
        { "Differentiate", OnTable },
        { "Peak Analyzer...", OnGraph },
        { "Batch Peak Analysis (All Curves)...", OnGraph },
        { "Repeat Linear Fit for All Curves", OnGraph },
        { "Repeat Normalization for All Curves", OnGraph },
        { "Kissinger / Thermal Desorption (TDS)...", OnMatrix },
        { "VASP Electronic Band  DOS Plotter...", OnMatrix },
        { "Moving Window Average...", OnMatrix },
        { "3D Surface Fit (XYZ / Matrix)...", OnMatrix },
    };
    InteractiveApp229 app(style);
    ApplicationWindow *w = app.win;
    w->switchToEnglish();
    Table *t = data229(w);
    MultiLayer *ml = w->multilayerPlot(t, { t->colName(1), t->colName(2) }, Graph::LineSymbols);
    Matrix *m = w->newMatrix(QStringLiteral("M229"), 12, 12);
    for (int i = 0; i < 12; ++i)
        for (int j = 0; j < 12; ++j)
            m->setCell(i, j, 5.0 + std::sin(i * 0.7) * std::cos(j * 0.5));
    QUndoStack *tables = w->project()->undoStack(), *graph = ml->undoStack();
    DialogAccepter229 dialogs;
    for (const auto &c : kActions) {
        const QByteArray what = QByteArray("229j: one undo step: ") + c.action;
        app.activate(c.window == OnTable ? static_cast<MyWidget *>(t)
                             : c.window == OnGraph ? static_cast<MyWidget *>(ml)
                                                   : static_cast<MyWidget *>(m));
        t->setCellsSelected(0, 1, 29, 1, true);
        QAction *action = nullptr;
        for (QAction *a : w->findChildren<QAction *>()) {
            if (!action && !a->menu() && a->isEnabled()
                && a->text().remove(QLatin1Char('&')) == QLatin1String(c.action))
                action = a;
        }
        check229(action != nullptr, what.constData());
        if (!action)
            continue;
        const QList<MyWidget *> before = w->windowsList();
        tables->clear();
        graph->clear();
        dialogs.last = nullptr;
        action->trigger();
        DialogAccepter229::pressModeless(app);
        const int nTables = tables->count(), nGraph = graph->count();
        if (nTables > 1 || nGraph > 1 || nTables + nGraph == 0)
            std::cerr << "[FAIL] " << what.constData() << ": " << nTables << " + " << nGraph
                      << " steps\n";
        check229(nTables <= 1 && nGraph <= 1 && nTables + nGraph > 0, what.constData());
        while (tables->canUndo())
            tables->undo();
        while (graph->canUndo())
            graph->undo();
        for (MyWidget *x : w->windowsList()) {
            if (!before.contains(x)) {
                x->askOnCloseEvent(false);
                w->closeWindow(x);
            }
        }
        // ends the redo history with the sheets that Undo took away
        t->setCell(0, 0, 1.0);
    }
    tables->clear();
    const auto res = ExtraPlotTypes::plotHistogramCumulative(w, t, t->colName(1), 0.0,
                                                             std::numeric_limits<double>::quiet_NaN());
    check229(res.error.isEmpty() && tables->count() == 1, "229j: cumulative histogram: one step");
    tables->undo();
}

} // namespace

int runSuite229ReviewOleRpc(ApplicationWindow *mw)
{
    g229Failures = 0;
    if (!mw)
        return 1;

    rollbackKeepsProjectState229();
    pptxMessagesTranslated229();
    violinUndo229();
    commandsLeaveMessage229();
    savGolEntries229();
    matrixRowHeader229("torigraph");
    matrixRowHeader229("originpro");
    welchTabs229(true);
    welchTabs229(false);
    unitFormatOfTypedTitle229();
    wheelTextsFollowStyle229();
    oneUndoStep229("torigraph");
    oneUndoStep229("originpro");

    if (g229Failures == 0)
        std::cout << "[PASS] Suite 229 passed.\n";
    return g229Failures == 0 ? 0 : 1;
}
