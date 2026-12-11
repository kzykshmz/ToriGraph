/***************************************************************************
    File                 : ole_test_suites_176.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 176: a project file cut exactly
                           at a window / folder boundary is reported as
                           truncated instead of being opened partly (R6F-01).
 ***************************************************************************/

// R6F-01: every block of a .sciprj was checked for its own end line, but nothing checked that the
// file went on to its end. A file cut right after "</table>", "</matrix>", "</multiLayer>",
// "</note>", "<folder>..." or "</folder>" (or after the first three lines) opened "successfully"
// with only the windows before the cut: loadProject() returned true, app.open_project answered
// ok:true (with and without append), and offerBackupIfPresent() was never reached, so the next
// save replaced the complete "<fn>~" with the cut copy.
//
// 176a A project with a table, a matrix, a two-layer graph, a note and a folder (holding a table
//      and a note) is saved; a copy cut after the header and after each window / folder boundary
//      line is rejected by loadProject(), openProject(), appendProject() and by app.open_project
//      with append false and true. A copy whose header lost the ToriGraph formula_log_base marker
//      (what an older writer looks like) is still rejected while windows are missing.
// 176b The complete file opens with every window (loadProject, openProject, appendProject and
//      app.open_project with append false / true). Legacy files are not rejected wrongly: a
//      hand-written file without the <log> trailer whose windows are all there opens, and so
//      does a file with the trailer whose "<windows>" count is larger than its real windows.
// 176c With "<fn>~" next to a cut file, an interactive loadProject() and appendProject() ask
//      whether to open the backup copy (answered No here) before reporting the error.

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Folder.h"
#include "Graph.h"
#include "Matrix.h"
#include "MultiLayer.h"
#include "Note.h"
#include "PythonAutomationServer.h"
#include "Table.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonObject>
#include <QMessageBox>
#include <QPointer>
#include <QTemporaryDir>
#include <QTimer>

#include <iostream>
#include <vector>

namespace {

int g176Failures = 0;

#define CHECK176(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 176" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g176Failures;                                                                        \
        }                                                                                          \
    } while (0)

void pump176(int ms = 25)
{
    QCoreApplication::processEvents(QEventLoop::AllEvents, ms);
}

void configure176(ApplicationWindow *app, bool headless)
{
    if (!app)
        return;
    if (headless)
        app->setHeadlessMode(true);
    app->applyUserSettings();
    app->confirmCloseTable = false;
    app->confirmCloseMatrix = false;
    app->confirmClosePlot2D = false;
    app->confirmClosePlot3D = false;
    app->confirmCloseFolder = false;
    app->confirmCloseNotes = false;
}

void dispose176(ApplicationWindow *app)
{
    if (!app)
        return;
    app->savedProject();
    app->setOleEmbeddedMode(true);
    delete app;
    QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

struct NonInteractive176
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractive176()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractive176()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppOwner176
{
    ApplicationWindow *app = nullptr;
    explicit AppOwner176(ApplicationWindow *w = nullptr) : app(w) { }
    ~AppOwner176() { dispose176(app); }
    void reset(ApplicationWindow *w = nullptr)
    {
        if (app != w)
            dispose176(app);
        app = w;
    }
    ApplicationWindow *operator->() const { return app; }
    ApplicationWindow *get() const { return app; }
};

bool writeBytes176(const QString &path, const QByteArray &bytes)
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    const bool ok = f.write(bytes) == bytes.size();
    f.close();
    return ok;
}

QByteArray readBytes176(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();
}

int windowsInTree176(ApplicationWindow *app)
{
    return app && app->projectFolder() ? app->projectFolder()->windowCount(true) : -1;
}

QJsonObject openRpc176(ApplicationWindow *app, const QString &path, bool append)
{
    QJsonObject req;
    req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    req[QStringLiteral("id")] = 17601;
    req[QStringLiteral("method")] = QStringLiteral("app.open_project");
    req[QStringLiteral("params")] = QJsonObject{ { QStringLiteral("path"), path },
                                                 { QStringLiteral("append"), append },
                                                 { QStringLiteral("force"), true } };
    PythonAutomationServer *srv = app ? app->pythonAutomationServer() : nullptr;
    if (!srv)
        return QJsonObject{ { QStringLiteral("error"), QStringLiteral("no server") } };
    return srv->handleRpcRequest(req);
}

bool rpcOk176(const QJsonObject &resp)
{
    return !resp.contains(QStringLiteral("error"))
            && resp.value(QStringLiteral("result")).toObject().value(QStringLiteral("ok")).toBool();
}

struct Cut176
{
    QString label; // the line the copy ends with
    QByteArray bytes; // the copy, ending with that line and its newline
    int windowsBefore = 0; // window blocks completely inside the copy
};

bool isWindowBlockStart176(const QByteArray &line)
{
    return line == "<table>" || line == "<matrix>" || line == "<note>" || line == "<multiLayer>"
            || line == "<SurfacePlot>" || line.startsWith("<TableStatistics>");
}

//! Copies of `full` cut right after the "<windows>" line and after every window / folder /
//! workbook boundary line before the "<log>" trailer.
std::vector<Cut176> boundaryCuts176(const QByteArray &full)
{
    std::vector<Cut176> cuts;
    int pos = 0;
    int windows = 0;
    int depthInWindow = 0; // inside a window block: only its own end line counts as a boundary
    while (pos < full.size()) {
        int nl = full.indexOf('\n', pos);
        if (nl < 0)
            nl = full.size() - 1;
        QByteArray line = full.mid(pos, nl - pos);
        if (line.endsWith('\r'))
            line.chop(1);
        const int end = nl + 1;
        pos = end;
        if (line.startsWith("<log>"))
            break;
        bool boundary = false;
        if (depthInWindow == 0 && isWindowBlockStart176(line)) {
            depthInWindow = 1;
            continue;
        }
        if (depthInWindow == 1) {
            if (line == "</table>" || line == "</matrix>" || line == "</note>"
                || line == "</multiLayer>" || line == "</SurfacePlot>"
                || line == "</TableStatistics>") {
                // A table's XML payload is length-prefixed and may itself hold "</table>"-like
                // lines; it does not matter here, because any cut before <log> must be rejected.
                depthInWindow = 0;
                ++windows;
                boundary = true;
            }
        } else if (line.startsWith("<windows>\t") || line.startsWith("<folder>\t")
                   || line == "</folder>" || line.startsWith("<workbook>\t")) {
            boundary = true;
        }
        if (boundary) {
            Cut176 c;
            c.label = QString::fromUtf8(line.left(40));
            c.bytes = full.left(end);
            c.windowsBefore = windows;
            cuts.push_back(c);
        }
    }
    return cuts;
}

QByteArray withoutToriGraphMarker176(QByteArray bytes)
{
    const int nl = bytes.indexOf('\n');
    QByteArray header = bytes.left(nl);
    header.replace(" formula_log_base=\"10\"", "");
    return header + bytes.mid(nl);
}

//! Answers every QMessageBox shown while `body` runs: the "open the backup copy?" question with
//! No, any other box with its default button. Records what was asked.
struct BoxAnswerer176
{
    int questions = 0; // boxes with Yes and No buttons naming `fileName`
    int others = 0;
    QString fileName;
    template<typename F>
    void run(F body)
    {
        QTimer probe;
        int ticks = 0;
        QObject::connect(&probe, &QTimer::timeout, [&]() {
            if (++ticks > 1500) { // 30 s
                probe.stop();
                return;
            }
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (!box)
                return;
            if (box->button(QMessageBox::Yes) && box->button(QMessageBox::No)
                && box->text().contains(fileName)) {
                ++questions;
                box->button(QMessageBox::No)->click();
                return;
            }
            ++others;
            if (QAbstractButton *b = box->defaultButton())
                b->click();
            else if (!box->buttons().isEmpty())
                box->buttons().first()->click();
            else
                box->reject();
        });
        probe.start(20);
        body();
        probe.stop();
    }
};

} // namespace

int runSuite176ProjectCutAtWindowBoundary(ApplicationWindow *mw)
{
    Q_UNUSED(mw)
    g176Failures = 0;
    NonInteractive176 nonInteractive;

    QTemporaryDir tmp;
    CHECK176(tmp.isValid(), "a: temporary directory");
    const QDir dir(tmp.path());
    const QString fullPath = dir.filePath(QStringLiteral("full176.sciprj"));

    // ---- build and save the project ------------------------------------------------------
    int savedWindows = 0;
    {
        AppOwner176 w(new ApplicationWindow());
        configure176(w.get(), true);
        Folder *root = w->projectFolder();
        Table *t = w->newTable(QStringLiteral("T176"), 4, 2);
        CHECK176(t != nullptr, "a: table");
        if (t) {
            for (int r = 0; r < 4; ++r) {
                t->setCell(r, 0, r + 1);
                t->setCell(r, 1, 10.0 * (r + 1));
            }
        }
        Matrix *m = w->newMatrix(QStringLiteral("M176"), 3, 3);
        CHECK176(m != nullptr, "a: matrix");
        MultiLayer *ml = t ? w->multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols)
                           : nullptr;
        CHECK176(ml != nullptr, "a: graph");
        if (ml) {
            ml->addLayer();
            pump176();
            CHECK176(ml->layers() == 2, "a: graph has two layers (" << ml->layers() << ")");
        }
        Note *n = w->newNote(QStringLiteral("N176"));
        CHECK176(n != nullptr, "a: note");
        if (n)
            n->setText(QStringLiteral("note text 176\nsecond line"));
        w->addFolder();
        Folder *sub = w->currentFolder();
        CHECK176(sub && sub != root, "a: subfolder");
        Table *ts = w->newTable(QStringLiteral("T176Sub"), 3, 2);
        CHECK176(ts != nullptr, "a: table in the subfolder");
        Note *ns = w->newNote(QStringLiteral("N176Sub"));
        CHECK176(ns != nullptr, "a: note in the subfolder");
        w->changeFolder(root, true);
        pump176();
        savedWindows = windowsInTree176(w.get());
        CHECK176(savedWindows == 6, "a: six windows before saving (" << savedWindows << ")");
        CHECK176(w->writeProjectFile(root, fullPath), "a: writeProjectFile");
    }

    const QByteArray full = readBytes176(fullPath);
    CHECK176(full.contains(QByteArray("<windows>\t") + QByteArray::number(savedWindows) + "\n"),
             "a: header declares " << savedWindows << " windows");
    CHECK176(full.trimmed().endsWith("</log>"), "a: saved file ends with the <log> trailer");

    const std::vector<Cut176> cuts = boundaryCuts176(full);
    std::cout << "[INFO] 176a: " << cuts.size() << " boundary cuts of a " << full.size()
              << "-byte project with " << savedWindows << " windows" << std::endl;
    {
        int windowCuts = 0, folderCuts = 0;
        for (const Cut176 &c : cuts) {
            if (c.label.startsWith(QLatin1String("</")) && c.label != QLatin1String("</folder>"))
                ++windowCuts;
            if (c.label.contains(QLatin1String("folder>")))
                ++folderCuts;
        }
        CHECK176(windowCuts >= savedWindows, "a: one cut per window (" << windowCuts << ")");
        CHECK176(folderCuts >= 2, "a: cuts after <folder> and </folder> (" << folderCuts << ")");
        CHECK176(!cuts.empty() && cuts.front().label.startsWith(QLatin1String("<windows>")),
                 "a: first cut right after the first three lines");
    }

    // ---- 176a: every cut copy is rejected --------------------------------------------------
    {
        AppOwner176 host(new ApplicationWindow());
        configure176(host.get(), true);
        Table *keep = host->newTable(QStringLiteral("Keep176"), 2, 2);
        CHECK176(keep != nullptr, "a: host table");
        int k = 0;
        for (const Cut176 &c : cuts) {
            ++k;
            const std::string tag = " [cut " + std::to_string(k) + " after '"
                    + c.label.toStdString() + "', " + std::to_string(c.windowsBefore) + "/"
                    + std::to_string(savedWindows) + " windows]";
            const QString cutPath = dir.filePath(QStringLiteral("cut176_%1.sciprj").arg(k));
            CHECK176(writeBytes176(cutPath, c.bytes), "a: write cut copy" << tag);

            {
                AppOwner176 rd(new ApplicationWindow());
                configure176(rd.get(), true);
                CHECK176(!rd->loadProject(cutPath), "a: loadProject accepted a cut copy" << tag);
            }
            {
                ApplicationWindow *opened = host->openProject(cutPath);
                CHECK176(opened == nullptr, "a: openProject accepted a cut copy" << tag);
                if (opened && opened != host.get())
                    dispose176(opened);
            }
            {
                const int before = windowsInTree176(host.get());
                const int foldersBefore = host->projectFolder()->folders().size();
                host->appendProject(cutPath);
                CHECK176(!host->property("torigraph_last_append_ok").toBool(),
                         "a: appendProject accepted a cut copy" << tag);
                CHECK176(windowsInTree176(host.get()) == before
                                 && host->projectFolder()->folders().size() == foldersBefore,
                         "a: rejected appendProject left windows or folders behind" << tag);
            }
            for (bool append : { false, true }) {
                const int before = windowsInTree176(host.get());
                const QJsonObject resp = openRpc176(host.get(), cutPath, append);
                CHECK176(!rpcOk176(resp),
                         "a: app.open_project(append=" << append << ") answered ok" << tag);
                CHECK176(windowsInTree176(host.get()) == before
                                 && host->table(QStringLiteral("Keep176")) != nullptr,
                         "a: failed app.open_project(append=" << append
                                                              << ") changed the project" << tag);
            }

            // The same cut written by an older writer (no formula_log_base marker): rejected
            // while windows declared in its header are missing.
            if (c.windowsBefore < savedWindows) {
                const QString legacyPath =
                        dir.filePath(QStringLiteral("cut176_%1_legacy.sciprj").arg(k));
                CHECK176(writeBytes176(legacyPath, withoutToriGraphMarker176(c.bytes)),
                         "a: write legacy cut copy" << tag);
                AppOwner176 rd(new ApplicationWindow());
                configure176(rd.get(), true);
                CHECK176(!rd->loadProject(legacyPath),
                         "a: loadProject accepted a legacy-header cut copy" << tag);
                host->appendProject(legacyPath);
                CHECK176(!host->property("torigraph_last_append_ok").toBool(),
                         "a: appendProject accepted a legacy-header cut copy" << tag);
            }
        }
    }

    // ---- 176b: complete and legacy files still open ----------------------------------------
    {
        {
            AppOwner176 rd(new ApplicationWindow());
            configure176(rd.get(), true);
            CHECK176(rd->loadProject(fullPath), "b: loadProject of the complete file failed");
            CHECK176(windowsInTree176(rd.get()) == savedWindows,
                     "b: complete file opened with " << windowsInTree176(rd.get()) << " windows");
            for (const char *name : { "T176", "M176", "N176", "T176Sub", "N176Sub" })
                CHECK176(rd->window(QString::fromLatin1(name)) != nullptr,
                         "b: window " << name << " missing after loading the complete file");
            bool twoLayers = false;
            for (MyWidget *mw2 : rd->projectFolder()->windowsList())
                if (auto *ml = qobject_cast<MultiLayer *>(mw2))
                    twoLayers = ml->layers() == 2;
            CHECK176(twoLayers, "b: graph lost a layer");
        }
        AppOwner176 host(new ApplicationWindow());
        configure176(host.get(), true);
        {
            ApplicationWindow *opened = host->openProject(fullPath);
            CHECK176(opened != nullptr, "b: openProject of the complete file failed");
            if (opened && opened != host.get())
                dispose176(opened);
        }
        {
            const int before = windowsInTree176(host.get());
            host->appendProject(fullPath);
            CHECK176(host->property("torigraph_last_append_ok").toBool()
                             && windowsInTree176(host.get()) == before + savedWindows,
                     "b: appendProject of the complete file failed");
        }
        {
            const QJsonObject resp = openRpc176(host.get(), fullPath, false);
            CHECK176(rpcOk176(resp), "b: app.open_project of the complete file failed");
            CHECK176(windowsInTree176(host.get()) == savedWindows,
                     "b: app.open_project opened " << windowsInTree176(host.get()) << " windows");
            const QJsonObject resp2 = openRpc176(host.get(), fullPath, true);
            CHECK176(rpcOk176(resp2), "b: app.open_project(append) of the complete file failed");
            CHECK176(windowsInTree176(host.get()) == 2 * savedWindows,
                     "b: app.open_project(append) gave " << windowsInTree176(host.get())
                                                         << " windows");
        }

        // A legacy-header copy of the complete file opens too.
        const QString legacyFull = dir.filePath(QStringLiteral("full176_legacy.sciprj"));
        CHECK176(writeBytes176(legacyFull, withoutToriGraphMarker176(full)), "b: write legacy");
        {
            AppOwner176 rd(new ApplicationWindow());
            configure176(rd.get(), true);
            CHECK176(rd->loadProject(legacyFull), "b: legacy-header complete file rejected");
            CHECK176(windowsInTree176(rd.get()) == savedWindows,
                     "b: legacy-header complete file opened partly");
        }

        // Hand-written legacy file without the <log> trailer, all declared windows present.
        const QString noLog = dir.filePath(QStringLiteral("nolog176.sciprj"));
        CHECK176(writeBytes176(noLog,
                               "SciDAVis 0.1.4 project file\n<scripting-lang>\tmuParser\n"
                               "<windows>\t1\n<table>\nT176Legacy\t3\t2\t2024-01-01\n<data>\n"
                               "0\t1\t2\n2\t5\t6\n</data>\n</table>\n"),
                 "b: write legacy file without trailer");
        {
            AppOwner176 rd(new ApplicationWindow());
            configure176(rd.get(), true);
            CHECK176(rd->loadProject(noLog), "b: complete legacy file without <log> rejected");
            CHECK176(rd->table(QStringLiteral("T176Legacy")) != nullptr,
                     "b: legacy table missing");
        }
        {
            const QJsonObject resp = openRpc176(host.get(), noLog, true);
            CHECK176(rpcOk176(resp), "b: append of a complete legacy file without <log> failed");
        }

        // File with the trailer whose "<windows>" count is larger than its windows: complete
        // (an older writer may have counted differently), so it is not rejected on the count.
        const QString overCount = dir.filePath(QStringLiteral("overcount176.sciprj"));
        CHECK176(writeBytes176(overCount,
                               "SciDAVis 0.1.4 project file\n<scripting-lang>\tmuParser\n"
                               "<windows>\t5\n<table>\nT176Over\t3\t2\t2024-01-01\n<data>\n"
                               "0\t1\t2\n2\t5\t6\n</data>\n</table>\n<log>\n</log>"),
                 "b: write over-counted file");
        {
            AppOwner176 rd(new ApplicationWindow());
            configure176(rd.get(), true);
            CHECK176(rd->loadProject(overCount), "b: file with <log> rejected on its window count");
            CHECK176(rd->table(QStringLiteral("T176Over")) != nullptr, "b: over-count table");
        }
        {
            const QJsonObject resp = openRpc176(host.get(), overCount, true);
            CHECK176(rpcOk176(resp), "b: append of a file with <log> rejected on its count");
        }
    }

    // ---- 176c: interactive open of a cut file offers "<fn>~" -------------------------------
    if (!cuts.empty()) {
        // Cut after the first window of the root folder ("</table>").
        const Cut176 *pick = nullptr;
        for (const Cut176 &c : cuts)
            if (c.windowsBefore == 1) {
                pick = &c;
                break;
            }
        CHECK176(pick != nullptr, "c: no cut after the first window");
        if (pick) {
            const QString cutPath = dir.filePath(QStringLiteral("offer176.sciprj"));
            CHECK176(writeBytes176(cutPath, pick->bytes), "c: write cut copy");
            CHECK176(writeBytes176(cutPath + QLatin1Char('~'), full), "c: write backup copy");

            qApp->setProperty("torigraph_noninteractive", QVariant());
            {
                AppOwner176 rd(new ApplicationWindow());
                configure176(rd.get(), false);
                CHECK176(!rd->isNonInteractive(), "c: reader window is not interactive");
                BoxAnswerer176 boxes;
                boxes.fileName = QStringLiteral("offer176.sciprj");
                bool loaded = true;
                boxes.run([&]() { loaded = rd->loadProject(cutPath); });
                CHECK176(!loaded, "c: interactive loadProject accepted the cut copy");
                CHECK176(boxes.questions == 1,
                         "c: loadProject did not offer the backup copy (questions "
                                 << boxes.questions << ", other boxes " << boxes.others << ")");
            }
            {
                AppOwner176 host(new ApplicationWindow());
                configure176(host.get(), false);
                BoxAnswerer176 boxes;
                boxes.fileName = QStringLiteral("offer176.sciprj");
                boxes.run([&]() { host->appendProject(cutPath); });
                CHECK176(!host->property("torigraph_last_append_ok").toBool(),
                         "c: interactive appendProject accepted the cut copy");
                CHECK176(boxes.questions == 1,
                         "c: appendProject did not offer the backup copy (questions "
                                 << boxes.questions << ", other boxes " << boxes.others << ")");
            }
            qApp->setProperty("torigraph_noninteractive", true);
        }
    }

    if (g176Failures > 0) {
        std::cerr << "Suite 176 FAILED (" << g176Failures << " checks)" << std::endl;
        return 1;
    }
    std::cout << "Suite 176 PASS" << std::endl;
    return 0;
}
