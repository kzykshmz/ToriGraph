/***************************************************************************
    File                 : ole_test_suites_226.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 226: project I/O, importers, settings and updater.
                           One lettered block per fixed defect (226a, 226b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Note.h"
#include "SettingsTransfer.h"
#include "future/lib/IntervalAttribute.h"

#include <QJsonObject>
#include <QSettings>

namespace {
int g226Failures = 0;

[[maybe_unused]] void check226(bool ok, const char *what)
{
    if (ok)
        return;
    ++g226Failures;
    std::cerr << "Suite 226 FAIL: " << what << std::endl;
}

void close226(MyWidget *w)
{
    if (!w)
        return;
    w->askOnCloseEvent(false);
    w->close();
}

QByteArray readAll226(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

bool writeAll226(const QString &path, const QByteArray &data)
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}

//! x, two y columns; the second curve is not moved to the right axis yet.
Graph *twoCurves226(ApplicationWindow *mw, const QString &name, Table **tableOut)
{
    Table *t = mw->newTable(name, 5, 3);
    for (int r = 0; r < 5; ++r) {
        t->setCell(r, 0, double(r));
        t->setCell(r, 1, double(r + 1));
        t->setCell(r, 2, double((r + 1) * 100));
    }
    *tableOut = t;
    MultiLayer *ml = mw->multilayerPlot(t, QStringList() << t->colName(1) << t->colName(2),
                                        Graph::LineSymbols);
    return ml ? ml->activeGraph() : nullptr;
}

//! Settings export writes the file and leaves nothing else in the folder.
void exportSettings226()
{
    QTemporaryDir dir;
    QSettings src(dir.filePath("user.ini"), QSettings::IniFormat);
    src.setValue("Graph/Width", 123);
    src.sync();
    const QString out = dir.filePath("sub/export.ini");
    QString err;
    check226(SettingsTransfer::exportToIni(src, out, &err) == 1, "226a: settings export failed");
    check226(QDir(dir.filePath("sub")).entryList(QDir::Files) == QStringList("export.ini"),
             "226a: export.ini missing or a temporary file was left behind");
    check226(QSettings(out, QSettings::IniFormat).value("Graph/Width").toInt() == 123,
             "226a: exported value");
}

//! Line breaks and typed markup in titles survive undo / save; files of 1.1.0 stay readable.
void titleLineBreaks226(ApplicationWindow *mw)
{
    Table *t = nullptr;
    Graph *g = twoCurves226(mw, QStringLiteral("T226b"), &t);
    MultiLayer *ml = nullptr;
    for (QWidget *p = g ? g->parentWidget() : nullptr; p && !ml; p = p->parentWidget())
        ml = qobject_cast<MultiLayer *>(p);
    check226(ml != nullptr, "226b: no graph");
    if (!ml)
        return;
    const QStringList titles = { QStringLiteral("T <-- 5\nz"), QStringLiteral("Al<5%\nZn"),
                                 QStringLiteral("d<sub>50</sub>\nsecond"),
                                 QStringLiteral("a<b<br>c\nd"),
                                 QStringLiteral("d<sub>50</sub><br>typed"),
                                 QStringLiteral("one\ntwo\n\nfour") };
    for (const QString &title : titles) {
        g->setTitle(title);
        g->setAxisTitleAuto(QwtPlot::xBottom, false);
        g->setAxisTitle(QwtPlot::xBottom, title);
        const QString snap = ml->captureUndoSnapshot();
        g->setTitle(QStringLiteral("other"));
        g->setAxisTitle(QwtPlot::xBottom, QStringLiteral("other"));
        check226(ml->restoreSnapshotInPlace(mw, snap), "226b: restore");
        g = ml->activeGraph();
        if (g->plotWidget()->title().text() != title
            || g->axisTitle(QwtPlot::xBottom) != title) {
            std::cerr << "226b: '" << title.toStdString() << "' became '"
                      << g->plotWidget()->title().text().toStdString() << "' / '"
                      << g->axisTitle(QwtPlot::xBottom).toStdString() << "'\n";
            check226(false, "226b: title changed by save and restore");
        }
    }
    // 1.1.0 wrote a line break as "<br>": a plain title gets it back, markup is left alone.
    const QList<QPair<QString, QString>> legacy = {
        { QStringLiteral("Al<5%<br>Zn"), QStringLiteral("Al<5%\nZn") },
        { QStringLiteral("d<sub>50</sub><br>second"), QStringLiteral("d<sub>50</sub><br>second") }
    };
    for (const auto &l : legacy) {
        g->setTitle(QStringLiteral("MARK226"));
        QString snap = ml->captureUndoSnapshot();
        snap.replace(QStringLiteral("MARK226"), l.first);
        check226(ml->restoreSnapshotInPlace(mw, snap), "226b: restore of an older title");
        g = ml->activeGraph();
        check226(g->plotWidget()->title().text() == l.second, "226b: title of an older file");
    }
    close226(ml);
    close226(t);
}

//! The right axis keeps its colours on restore and when a worksheet changes; moving a curve
//! there with the GUI command still turns the colour tracking on.
void rightAxisColor226(ApplicationWindow *mw)
{
    Table *t = nullptr;
    Graph *g = twoCurves226(mw, QStringLiteral("T226c"), &t);
    MultiLayer *ml = nullptr;
    for (QWidget *p = g ? g->parentWidget() : nullptr; p && !ml; p = p->parentWidget())
        ml = qobject_cast<MultiLayer *>(p);
    check226(ml != nullptr, "226c: no graph");
    if (!ml)
        return;
    const QColor red(255, 0, 0), black(Qt::black);
    auto rightIs = [](Graph *gr, const QColor &c) {
        return gr->axisColor(QwtPlot::yRight) == c && gr->axisNumbersColor(QwtPlot::yRight) == c
                && gr->axisTitleColor(QwtPlot::yRight) == c;
    };
    g->setCurvePen(1, QPen(red, 1.5));
    g->curve(1)->setYAxis(QwtPlot::yRight); // as graph.set_curve_style(y_axis='right') does
    g->enableAxis(QwtPlot::yRight, true);
    check226(rightIs(g, black), "226c: right axis is not black at the start");
    t->setColComment(1, QStringLiteral("changed"));
    mw->refreshAllGraphsAutoAxisTitles();
    check226(rightIs(g, black), "226c: a worksheet change recoloured the right axis");
    check226(ml->restoreSnapshotInPlace(mw, ml->captureUndoSnapshot()), "226c: restore");
    g = ml->activeGraph();
    check226(rightIs(g, black), "226c: save and restore recoloured the right axis");

    g->setCurveAxes(1, QwtPlot::xBottom, QwtPlot::yLeft);
    g->setCurveAxes(1, QwtPlot::xBottom, QwtPlot::yRight);
    check226(g->isAxisColorAuto(QwtPlot::yRight) && rightIs(g, red),
             "226c: the right axis does not follow the curve moved to it");
    check226(ml->restoreSnapshotInPlace(mw, ml->captureUndoSnapshot()), "226c: 2nd restore");
    g = ml->activeGraph();
    check226(g->isAxisColorAuto(QwtPlot::yRight) && rightIs(g, red),
             "226c: colour tracking lost by save and restore");
    close226(ml);
    close226(t);
}

//! After "Restore unsaved work?", Save must not silently overwrite a project file that another
//! program changed in the meantime.
void restoredProjectGuard226()
{
    const QVariant prevNonInteractive = qApp->property("torigraph_noninteractive");
    qApp->setProperty("torigraph_noninteractive", QVariant());
    QTemporaryDir dir;
    ApplicationWindow::setRecoveryDirPathOverride(dir.filePath("recovery"));
    const QString recDir = ApplicationWindow::recoveryDirPath();
    QDir().mkpath(recDir);
    ApplicationWindow *host = new ApplicationWindow();
    host->applyUserSettings();
    if (ApplicationWindow::isNonInteractiveContext(host)) {
        std::cout << "[INFO] Suite 226d: window is non-interactive, check skipped\n";
    } else {
        const QString prj = dir.filePath("orig226.sciprj");
        host->newTable("Rec226", 3, 2);
        check226(host->saveFolder(host->projectFolder(), prj), "226d: save project");
        check226(QFile::copy(prj, QDir(recDir).filePath("copy226.sciprj")), "226d: copy");
        QJsonObject meta;
        meta["project"] = prj;
        meta["pid"] = 2147483000.0; // a process that does not exist
        meta["saved_at"] = QDateTime::currentDateTime().addSecs(-3600).toString(Qt::ISODate);
        check226(writeAll226(QDir(recDir).filePath("copy226.json"),
                             QJsonDocument(meta).toJson(QJsonDocument::Compact)),
                 "226d: meta");
        host->projectname = QStringLiteral("host226.sciprj"); // keeps this window open
        ApplicationWindow::setCrashRecoveryEnabled(true);
        ApplicationWindow::setCrashRecoveryPromptOverride(
                [](const QString &) { return ApplicationWindow::RecoveryRestore; });
        host->checkCrashRecovery();
        ApplicationWindow::setCrashRecoveryPromptOverride(nullptr);
        QPointer<ApplicationWindow> restored;
        for (QWidget *tl : QApplication::topLevelWidgets()) {
            auto *cand = qobject_cast<ApplicationWindow *>(tl);
            if (cand && cand != host && cand->projectname == prj)
                restored = cand;
        }
        check226(restored != nullptr, "226d: restored window not found");
        if (restored) {
            check226(QFileInfo::exists(restored->projectLockFilePath(prj)),
                     "226d: the restored window holds no lock on its project file");
            const QByteArray foreign = readAll226(prj) + "\n<!-- changed by another program -->\n";
            check226(writeAll226(prj, foreign), "226d: change the project file");
            // Answer the question of Save with its Cancel button.
            int boxes = 0;
            QTimer answer;
            answer.setInterval(30);
            QObject::connect(&answer, &QTimer::timeout, [&]() {
                auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                if (!box)
                    return;
                for (QAbstractButton *b : box->buttons()) {
                    if (box->buttonRole(b) == QMessageBox::RejectRole) {
                        ++boxes;
                        b->click();
                        return;
                    }
                }
            });
            answer.start();
            restored->saveProject();
            answer.stop();
            check226(boxes == 1, "226d: Save did not ask about the file changed on disk");
            check226(readAll226(prj) == foreign, "226d: the changed project file was overwritten");
        }
        if (restored) {
            restored->savedProject();
            restored->setOleEmbeddedMode(true);
            delete restored.data();
        }
        ApplicationWindow::setCrashRecoveryEnabled(false);
    }
    host->savedProject();
    host->setOleEmbeddedMode(true);
    delete host;
    ApplicationWindow::setRecoveryDirPathOverride(QString());
    qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
}

//! IntervalAttribute<bool> (empty and masked rows) against a plain list of flags.
void intervalAttribute226()
{
    const int rows = 60;
    quint32 seed = 226;
    auto rnd = [&seed](int n) {
        seed = seed * 1664525u + 1013904223u;
        return int((seed >> 8) % quint32(n));
    };
    IntervalAttribute<bool> attr;
    QVector<bool> model(rows, false);
    for (int step = 0; step < 4000; ++step) {
        const int first = rnd(rows);
        const int last = qMin(rows - 1, first + rnd(6));
        const int op = rnd(10);
        if (op < 7) {
            const bool on = op < 4;
            attr.setValue(Interval<int>(first, last), on);
            for (int r = first; r <= last; ++r)
                model[r] = on;
        } else if (op == 7) {
            attr.insertRows(first, last - first + 1);
            model.insert(first, last - first + 1, false);
            model.resize(rows);
            attr.removeRows(rows, 6);
        } else if (op == 8) {
            attr.removeRows(first, last - first + 1);
            model.remove(first, last - first + 1);
            model.resize(rows);
        } else {
            const int extra = rnd(rows);
            attr.setValues({ Interval<int>(first, last), Interval<int>(extra, extra) });
            for (int r = first; r <= last; ++r)
                model[r] = true;
            model[extra] = true;
        }
        bool same = true;
        for (int r = 0; r < rows; ++r)
            same = same && attr.isSet(r) == model.at(r);
        const QList<Interval<int>> runs = attr.intervals();
        for (int k = 1; k < runs.size(); ++k)
            same = same && runs.at(k).start() > runs.at(k - 1).end();
        if (!same) {
            std::cerr << "226e: step " << step << " op " << op << std::endl;
            check226(false, "226e: IntervalAttribute differs from the plain flags");
            return;
        }
    }
}

//! A note comes back with its indentation and blank lines, however often it is saved.
void noteText226(ApplicationWindow *mw)
{
    for (const QString &text : { QStringLiteral("    a\tb\n    c  \n\n"),
                                 QStringLiteral("\n\n  x"), QString(), QStringLiteral("one") }) {
        QString now = text;
        for (int pass = 0; pass < 2; ++pass) {
            Note *a = mw->newNote();
            a->setText(now);
            const QStringList lines = a->saveToString(QStringLiteral("geometry\n"))
                                              .split(QLatin1Char('\n'));
            Note *b = mw->newNote();
            // as the project reader passes them: from AutoExec to </content>
            const int from = lines.indexOf(QStringLiteral("AutoExec\t0"));
            b->restore(lines.mid(from, lines.indexOf(QStringLiteral("</note>")) - from));
            now = b->text();
            close226(a);
            close226(b);
        }
        check226(now == text, "226f: note text changed by save and restore");
    }
}

//! A formula reads the rows above it in its own column, as calculated, in any column type.
void ownColumnFormula226(ApplicationWindow *mw)
{
    Table *t = mw->newTable(QStringLiteral("T226g"), 4, 2);
    for (int r = 0; r < 4; ++r) {
        t->setCell(r, 0, double(r + 1));
        t->setCell(r, 1, 7.0);
    }
    const QString own = t->colLabel(1), a = t->colLabel(0);
    t->setCommand(1, QStringLiteral("if(i==1,%1,%2[i-1]+%1)").arg(a, own));
    for (int pass = 0; pass < 3; ++pass) {
        t->recalculate(1, false);
        for (int r = 0; r < 4; ++r)
            check226(t->cell(r, 1) == (r + 1) * (r + 2) / 2.0, "226g: running sum");
    }
    check226(t->column(1)->formulaError().isEmpty(), "226g: running sum reports an error");
    t->setCell(1, 1, 100.0);
    t->setCommand(1, QStringLiteral("if(i==1,%1,%2[i-1]+%1)").arg(a, own));
    t->recalculate(1, false);
    check226(t->cell(3, 1) == 10.0, "226g: running sum after an edit");

    t->setCommand(1, QStringLiteral("%1[i+1]+1").arg(own));
    t->recalculate(1, false);
    check226(!t->column(1)->formulaError().isEmpty(), "226g: forward reference without error");
    check226(t->cell(3, 1) == 10.0 && t->cell(0, 1) == 1.0,
             "226g: a circular formula changed the values");
    close226(t);
}

} // namespace

int runSuite226ReviewProjectIo(ApplicationWindow *mw)
{
    g226Failures = 0;
    if (!mw)
        return 1;

    exportSettings226();
    titleLineBreaks226(mw);
    rightAxisColor226(mw);
    restoredProjectGuard226();
    intervalAttribute226();
    noteText226(mw);
    ownColumnFormula226(mw);
    if (g226Failures == 0)
        std::cout << "[PASS] Suite 226 passed.\n";
    return g226Failures == 0 ? 0 : 1;
}
