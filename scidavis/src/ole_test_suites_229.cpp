/***************************************************************************
    File                 : ole_test_suites_229.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 229: OLE server, PPTX export and JSON-RPC server.
                           One lettered block per fixed defect (229a, 229b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "I18nJapanese.h"
#include "PptxExport.h"
#include "PythonAutomationServer.h"
#include "Table.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QLockFile>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>

#include <cmath>

// =============================================================================
// Suite 229: OLE server, PPTX export and JSON-RPC server
//   229a A rolled-back atomic app.batch, and a failed app.open_project, keep the open project
//        as it was: modified state, project file lock and read-only state (opened while another
//        process holds the lock).
//   229b Every message of the PowerPoint export has a Japanese translation.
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

} // namespace

int runSuite229ReviewOleRpc(ApplicationWindow *mw)
{
    g229Failures = 0;
    if (!mw)
        return 1;

    rollbackKeepsProjectState229();
    pptxMessagesTranslated229();

    if (g229Failures == 0)
        std::cout << "[PASS] Suite 229 passed.\n";
    return g229Failures == 0 ? 0 : 1;
}
