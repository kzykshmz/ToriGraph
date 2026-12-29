/***************************************************************************
    File                 : ole_test_suites_226.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 226: project I/O, importers, settings and updater.
                           One lettered block per fixed defect (226a, 226b, ...).
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "Graph3D.h"
#include "Legend.h"
#include "Matrix.h"
#include "ModernRibbonAndHud.h"
#include "MultiLayer.h"
#include "Note.h"
#include "PythonAutomationServer.h"
#include "SettingsTransfer.h"
#include "future/core/datatypes/DateTime2StringFilter.h"
#include "future/core/datatypes/Double2StringFilter.h"
#include "future/lib/IntervalAttribute.h"
#include "future/table/AsciiTableImportFilter.h"

#include <QFileDialog>
#include <QJsonObject>
#include <QListWidget>
#include <QSettings>
#include <QTimer>

#include <functional>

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

//! An interactive main window with settings of its own; the test process is non-interactive.
struct InteractiveHost226
{
    QTemporaryDir dir;
    QByteArray prevIni = qgetenv("TORIGRAPH_SETTINGS_INI");
    QVariant prevFlag = qApp->property("torigraph_noninteractive");
    bool prevNoNative = QCoreApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
    ApplicationWindow *w = nullptr;
    InteractiveHost226()
    {
        qputenv("TORIGRAPH_SETTINGS_INI", dir.filePath("user.ini").toLocal8Bit());
        qApp->setProperty("torigraph_noninteractive", QVariant());
        QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true);
        w = new ApplicationWindow();
        w->applyUserSettings();
    }
    ~InteractiveHost226()
    {
        w->savedProject();
        w->setOleEmbeddedMode(true);
        delete w;
        QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, prevNoNative);
        qApp->setProperty("torigraph_noninteractive", prevFlag);
        qputenv("TORIGRAPH_SETTINGS_INI", prevIni);
    }
};

//! Runs \a action and passes every modal dialog that is open to \a answer once. A message box is
//! closed; it is a failure, or its text goes to \a messages.
void drive226(const char *what, const std::function<void()> &action,
              const std::function<void(QDialog *)> &answer, QStringList *messages = nullptr)
{
    QList<QPointer<QWidget>> seen;
    QTimer timer;
    timer.setInterval(20);
    QObject::connect(&timer, &QTimer::timeout, [&]() {
        auto *dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dlg || seen.contains(dlg))
            return;
        seen << dlg;
        if (auto *box = qobject_cast<QMessageBox *>(dlg)) {
            if (messages) {
                messages->append(box->text());
            } else {
                std::cerr << what << ": message '" << box->text().toStdString() << "'\n";
                check226(false, what);
            }
            box->reject();
            return;
        }
        answer(dlg);
    });
    timer.start();
    action();
}

void chooseFile226(QDialog *dlg, const QString &path)
{
    auto *edit = dlg->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"));
    check226(edit != nullptr, "file dialog without a name field");
    if (edit)
        edit->setText(QDir::toNativeSeparators(path));
    dlg->accept();
    if (dlg->isVisible())
        dlg->reject();
}

bool writeTemplate226(ApplicationWindow *app, MyWidget *w, const QString &path)
{
    return writeAll226(path, (SciDAVis::schemaVersion()
                              + " template file formula_log_base=\"10\"\n"
                              + w->saveAsTemplate(app->windowGeometryInfo(w)))
                                     .toUtf8());
}

QList<MultiLayer *> graphs226(ApplicationWindow *app)
{
    QList<MultiLayer *> out;
    for (MyWidget *w : app->windowsList()) {
        if (auto *ml = qobject_cast<MultiLayer *>(w))
            out << ml;
    }
    return out;
}

MultiLayer *page226(Graph *g)
{
    for (QWidget *p = g ? g->parentWidget() : nullptr; p; p = p->parentWidget()) {
        if (auto *ml = qobject_cast<MultiLayer *>(p))
            return ml;
    }
    return nullptr;
}

//! Batch plotting with a .qpt draws the data of every checked table / column in its styles.
void batchPlotTemplate226()
{
    InteractiveHost226 host;
    if (ApplicationWindow::isNonInteractiveContext(host.w)) {
        std::cout << "[INFO] Suite 226h: window is non-interactive, check skipped\n";
        return;
    }
    Table *t1 = nullptr, *t2 = nullptr;
    Graph *g = twoCurves226(host.w, QStringLiteral("B226a"), &t1);
    close226(page226(twoCurves226(host.w, QStringLiteral("B226b"), &t2)));
    QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    const QColor colors[2] = { QColor(200, 10, 20), QColor(10, 150, 30) };
    for (int i = 0; i < 2; ++i) {
        g->curve(i)->setPen(QPen(colors[i], 3 + i));
        g->curve(i)->setSymbol(QwtSymbol(QwtSymbol::Diamond, QBrush(colors[i]), QPen(colors[i]),
                                         QSize(12, 12)));
    }
    const QString qpt = host.dir.filePath("batch226.qpt");
    check226(writeTemplate226(host.w, page226(g), qpt), "226h: write the template");

    for (int tab = 0; tab < 2; ++tab) {
        const QList<MultiLayer *> before = graphs226(host.w);
        drive226("226h: batch plotting", [&]() { host.w->showBatchPlotDialog(); },
                 [&](QDialog *dlg) {
                     if (qobject_cast<QFileDialog *>(dlg)) {
                         chooseFile226(dlg, qpt);
                         return;
                     }
                     auto *tabs = dlg->findChild<QTabWidget *>();
                     tabs->setCurrentIndex(tab);
                     auto *list = tabs->widget(tab)->findChild<QListWidget *>();
                     for (int i = 0; i < list->count(); ++i)
                         list->item(i)->setCheckState(Qt::Checked);
                     for (QPushButton *b : dlg->findChildren<QPushButton *>()) {
                         if (b->text() == ApplicationWindow::tr("Browse .qpt...")) {
                             // The click returns when the file dialog is closed.
                             QTimer::singleShot(0, dlg, [b, dlg]() {
                                 b->click();
                                 dlg->accept();
                             });
                         }
                     }
                 });
        QStringList drawn;
        int made = 0;
        for (MultiLayer *ml : graphs226(host.w)) {
            if (before.contains(ml))
                continue;
            ++made;
            Graph *ng = ml->activeGraph();
            const int expected = (tab == 0) ? 2 : 1;
            check226(ng && ng->curves() == expected, "226h: number of curves");
            for (int i = 0; ng && i < ng->curves(); ++i) {
                auto *dc = dynamic_cast<DataCurve *>(ng->curve(i));
                check226(dc && dc->pen().color() == colors[i] && dc->pen().widthF() == 3 + i
                                 && dc->symbol().style() == QwtSymbol::Diamond
                                 && dc->symbol().size().width() == 12,
                         "226h: the curve has not the style of the template");
                if (dc)
                    drawn << dc->title().text();
            }
        }
        drawn.sort();
        const QStringList ofOne { t1->colName(1), t1->colName(2) };
        const QStringList ofBoth = ofOne + QStringList { t2->colName(1), t2->colName(2) };
        // Tab 1 lists the columns of one table: the one of the graph that was active.
        const QStringList ofOther = ofBoth.mid(2);
        const bool right = (tab == 0) ? (made == 2 && drawn == ofBoth)
                                      : (made == 2 && (drawn == ofOne || drawn == ofOther));
        if (!right)
            std::cerr << "226h: tab " << tab << " made " << made << " graphs with "
                      << drawn.join(", ").toStdString() << "\n";
        check226(right, "226h: a checked table or column is missing");
    }
}

//! A matrix made from a .qmt has the formula, coordinates, format and width of the original.
void matrixTemplate226()
{
    InteractiveHost226 host;
    if (ApplicationWindow::isNonInteractiveContext(host.w)) {
        std::cout << "[INFO] Suite 226i: window is non-interactive, check skipped\n";
        return;
    }
    Matrix *m = host.w->newMatrix(QStringLiteral("M226"), 3, 4);
    m->setCoordinates(0, 3, -1, 1);
    m->setTextFormat(QChar('e'), 3);
    m->setColumnsWidth(77);
    m->setFormula(QStringLiteral("x*\ny"));
    check226(m->recalculate(), "226i: formula of the original");
    auto openedFrom = [&](const QString &path) -> Matrix * {
        const QList<MyWidget *> before = host.w->windowsList();
        drive226("226i: open template", [&]() { host.w->openTemplate(); },
                 [&](QDialog *dlg) { chooseFile226(dlg, path); });
        for (MyWidget *w : host.w->windowsList()) {
            if (!before.contains(w))
                return qobject_cast<Matrix *>(w);
        }
        return nullptr;
    };
    const QString qmt = host.dir.filePath("m226.qmt");
    check226(writeTemplate226(host.w, m, qmt), "226i: write the template");
    Matrix *n = openedFrom(qmt);
    check226(n != nullptr, "226i: no matrix opened");
    if (n) {
        check226(n->numRows() == 3 && n->numCols() == 4, "226i: size");
        check226(n->formula() == m->formula(), "226i: formula lost");
        check226(n->xStart() == 0 && n->xEnd() == 3 && n->yStart() == -1 && n->yEnd() == 1,
                 "226i: coordinates lost");
        check226(n->textFormat() == QChar('e') && n->precision() == 3, "226i: number format lost");
        check226(n->columnWidth(0) == 77 && n->columnWidth(3) == 77, "226i: column width lost");
        bool same = true;
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 4; ++c)
                same = same && n->cell(r, c) == m->cell(r, c);
        }
        check226(same && n->cell(0, 3) == -3.0, "226i: the formula was not calculated");
    }
    // Before 1.0 log() was the natural logarithm; the header says which one is meant.
    QByteArray old = readAll226(qmt);
    old.replace(" formula_log_base=\"10\"", "").replace("x*\ny", "log(x+1)");
    const QString oldQmt = host.dir.filePath("old226.qmt");
    check226(writeAll226(oldQmt, old), "226i: write the old template");
    n = openedFrom(oldQmt);
    check226(n && n->formula() == QLatin1String("ln(x+1)")
                     && qAbs(n->cell(0, 1) - std::log(2.0)) < 1e-12,
             "226i: log() of an old template");
    // A matrix without a formula stays empty.
    m->setFormula(QString());
    check226(writeTemplate226(host.w, m, qmt), "226i: write the template without a formula");
    n = openedFrom(qmt);
    check226(n && n->formula().isEmpty() && n->xEnd() == 3, "226i: template without a formula");
}

//! A template of a double-Y graph puts the second curve on the right axis again.
void doubleYTemplate226()
{
    InteractiveHost226 host;
    if (ApplicationWindow::isNonInteractiveContext(host.w)) {
        std::cout << "[INFO] Suite 226j: window is non-interactive, check skipped\n";
        return;
    }
    Table *t = nullptr;
    Graph *g = twoCurves226(host.w, QStringLiteral("D226"), &t);
    g->setCurveAxes(1, QwtPlot::xBottom, QwtPlot::yRight);
    g->setScale(QwtPlot::yLeft, 1, 100, 0, 5, 9, 1);
    check226(Plot::isLog10ScaleEngine(g->plotWidget()->axisScaleEngine(QwtPlot::yLeft))
                     && !Plot::isLog10ScaleEngine(g->plotWidget()->axisScaleEngine(QwtPlot::yRight)),
             "226j: scales of the original");
    const QString qpt = host.dir.filePath("dy226.qpt");
    check226(writeTemplate226(host.w, page226(g), qpt), "226j: write the template");
    const QList<MultiLayer *> before = graphs226(host.w);
    host.w->activateSubWindow(t);
    drive226("226j: apply template", [&]() { host.w->applyTemplateToActiveTable(); },
             [&](QDialog *dlg) { chooseFile226(dlg, qpt); });
    Graph *n = nullptr;
    for (MultiLayer *ml : graphs226(host.w)) {
        if (!before.contains(ml))
            n = ml->activeGraph();
    }
    check226(n && n->curves() == 2, "226j: no graph with two curves");
    if (!n || n->curves() != 2)
        return;
    check226(n->curve(0)->yAxis() == QwtPlot::yLeft && n->curve(1)->yAxis() == QwtPlot::yRight,
             "226j: the second curve is not on the right axis");
    for (int a : { int(QwtPlot::yLeft), int(QwtPlot::yRight), int(QwtPlot::xBottom) }) {
        if (n->axisTitle(a) != g->axisTitle(a))
            std::cerr << "226j: axis " << a << " '" << n->axisTitle(a).toStdString()
                      << "' instead of '" << g->axisTitle(a).toStdString() << "'\n";
        check226(n->axisTitle(a) == g->axisTitle(a), "226j: axis title");
    }
    const QwtDoubleInterval right = n->plotWidget()->axisScaleDiv(QwtPlot::yRight)->interval();
    const QwtDoubleInterval left = n->plotWidget()->axisScaleDiv(QwtPlot::yLeft)->interval();
    check226(right.maxValue() >= 500 && left.maxValue() < 50, "226j: axis ranges");
    check226(Plot::isLog10ScaleEngine(n->plotWidget()->axisScaleEngine(QwtPlot::yLeft))
                     && !Plot::isLog10ScaleEngine(n->plotWidget()->axisScaleEngine(QwtPlot::yRight)),
             "226j: the logarithmic scale of the left axis went to the right one");
}

//! A project file marked read-only is left alone and the save fails.
void readOnlyProject226(ApplicationWindow *mw)
{
    QTemporaryDir dir;
    Table *t = mw->newTable(QStringLiteral("R226"), 2, 2);
    for (const char *name : { "ro226.sciprj", "ro226.sciprj.gz" }) {
        const QString prj = dir.filePath(name);
        check226(mw->writeProjectFile(mw->projectFolder(), prj), "226k: first save");
        const QByteArray content = readAll226(prj);
        const QStringList files = QDir(dir.path()).entryList(QDir::Files);
        QFile f(prj);
        check226(f.setPermissions(QFile::ReadOwner | QFile::ReadUser), "226k: mark read-only");
        QElapsedTimer time;
        time.start();
        bool saved = true;
        QStringList messages;
        drive226("226k: save", [&]() { saved = mw->writeProjectFile(mw->projectFolder(), prj); },
                 [](QDialog *dlg) { dlg->reject(); }, &messages);
        check226(!saved, "226k: saving to a read-only file reported success");
        check226(time.elapsed() < 1500, "226k: the refusal took seconds");
        check226(messages.size() <= 1
                         && (messages.isEmpty() ? ApplicationWindow::isNonInteractiveContext(mw)
                                                : messages[0].contains(name)),
                 "226k: message to the user");
        check226(readAll226(prj) == content && !QFileInfo(prj).isWritable(),
                 "226k: the read-only file was replaced");
        check226(QDir(dir.path()).entryList(QDir::Files) == files, "226k: files left behind");
        f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ReadUser
                         | QFile::WriteUser);
        check226(mw->writeProjectFile(mw->projectFolder(), prj), "226k: save again");
    }
    close226(t);
}

struct SettingsIni226
{
    QByteArray prevIni = qgetenv("TORIGRAPH_SETTINGS_INI");
    ~SettingsIni226() { qputenv("TORIGRAPH_SETTINGS_INI", prevIni); }
    static QSettings &use(const QString &path)
    {
        qputenv("TORIGRAPH_SETTINGS_INI", path.toLocal8Bit());
        return ApplicationWindow::getSettings();
    }
};

QStringList framePresets226()
{
    QStringList names;
    for (const Graph::UserFramePreset &p : Graph::listUserFramePresets())
        names << p.name;
    return names;
}

//! The user's axis frame presets travel with exported settings and lab defaults.
void framePresetsTransfer226()
{
    QTemporaryDir dir;
    SettingsIni226 ini;
    const QString exported = dir.filePath("export.ini");
    QSettings &pc1 = ini.use(dir.filePath("pc1.ini"));
    pc1.setValue("General/AutoSaveTime", 7);
    Graph::UserFramePreset frame;
    frame.name = QStringLiteral("My frame 226");
    frame.axesLineWidth = 3;
    check226(Graph::saveUserFramePreset(frame), "226l: save the preset");
    QString err;
    check226(SettingsTransfer::exportToIni(pc1, exported, &err) == 2, "226l: export");

    QSettings &pc2 = ini.use(dir.filePath("pc2.ini"));
    frame.name = QStringLiteral("Other 226");
    check226(framePresets226().isEmpty() && Graph::saveUserFramePreset(frame),
             "226l: second profile");
    check226(SettingsTransfer::importFromIni(pc2, exported, &err) == 2, "226l: import");
    check226(framePresets226() == QStringList("My frame 226"),
             "226l: the frame preset was not imported");
    check226(!pc2.contains("AxisFramePresets/JsonBase64"), "226l: raw key in the settings");
    SettingsTransfer::resetAll(pc2);
    check226(framePresets226().isEmpty(), "226l: reset keeps the frame presets");

    QSettings &pc3 = ini.use(dir.filePath("pc3.ini"));
    SettingsTransfer::applyLabDefaults(pc3, exported);
    check226(framePresets226() == QStringList("My frame 226"),
             "226l: lab defaults without the frame preset");
    // The user's own presets are never replaced by the lab file.
    check226(Graph::deleteUserFramePreset("My frame 226") && Graph::saveUserFramePreset(frame),
             "226l: own preset");
    SettingsTransfer::applyLabDefaults(pc3, exported);
    check226(framePresets226() == QStringList("Other 226"), "226l: own preset replaced");
}

//! The lab file also reaches users who started ToriGraph before it was there (saveSettings()
//! stores every built-in default at exit).
void labDefaultsAfterFirstRun226()
{
    InteractiveHost226 host;
    if (ApplicationWindow::isNonInteractiveContext(host.w)) {
        std::cout << "[INFO] Suite 226m: window is non-interactive, check skipped\n";
        return;
    }
    host.w->saveSettings();
    QSettings &user = ApplicationWindow::getSettings();
    user.sync();
    check226(user.contains("General/AutoSaveTime"), "226m: settings not saved");
    user.setValue("Fitting/Points", 321); // changed by the user
    const QString labIni = host.dir.filePath("lab.ini");
    QStringList keys;
    {
        QSettings lab(labIni, QSettings::IniFormat);
        for (const QString &key : user.allKeys()) {
            // Marks of finished migrations are not settings.
            if (SettingsTransfer::isPersonalKey(key) || key.contains("Migrated")
                || key.endsWith("FormulaLogBase") || key.endsWith("ToriGraphStyleVersion")
                || key.contains("DockWindows"))
                continue;
            keys << key;
            lab.setValue(key, QStringLiteral("lab226"));
        }
    }
    check226(keys.size() > 100, "226m: number of settings");
    SettingsTransfer::applyLabDefaults(user, labIni);
    for (const QString &key : keys) {
        const bool taken = user.value(key).toString() == QLatin1String("lab226");
        if (taken == (key == QLatin1String("Fitting/Points"))) {
            std::cerr << "226m: " << key.toStdString() << " = '"
                      << user.value(key).toStringList().join("|").toStdString() << "'\n";
            check226(false, taken ? "226m: a setting of the user was overwritten"
                                  : "226m: an unchanged setting does not follow the lab file");
        }
    }
    // Going back to the built-in value later is a choice of the user, too.
    user.setValue("Fitting/Points", 100);
    user.setValue("General/AutoSaveTime", 15);
    SettingsTransfer::applyLabDefaults(user, labIni);
    check226(user.value("Fitting/Points").toInt() == 100
                     && user.value("General/AutoSaveTime").toInt() == 15,
             "226m: a built-in value chosen by the user was overwritten");
}

//! A table made from a .qtt shows its numbers and dates like the original.
void tableTemplate226()
{
    InteractiveHost226 host;
    if (ApplicationWindow::isNonInteractiveContext(host.w)) {
        std::cout << "[INFO] Suite 226p: window is non-interactive, check skipped\n";
        return;
    }
    Table *t = host.w->newTable(QStringLiteral("Q226"), 3, 5);
    auto *num = qobject_cast<Double2StringFilter *>(t->column(0)->outputFilter());
    num->setNumericFormat('e');
    num->setNumDigits(3);
    num->setDisplayOptions(false, true, false);
    t->column(1)->setColumnMode(SciDAVis::ColumnMode::DateTime);
    qobject_cast<DateTime2StringFilter *>(t->column(1)->outputFilter())->setFormat("dd.MM.yyyy hh:mm");
    t->column(2)->setColumnMode(SciDAVis::ColumnMode::Text);
    t->column(2)->setProperty("_tg_label_role", true);
    t->column(3)->setColumnMode(SciDAVis::ColumnMode::Month);
    t->setColUnits(4, "mm");
    const QString qtt = host.dir.filePath("t226.qtt");
    check226(writeTemplate226(host.w, t, qtt), "226p: write the template");
    const QList<MyWidget *> before = host.w->windowsList();
    drive226("226p: open template", [&]() { host.w->openTemplate(); },
             [&](QDialog *dlg) { chooseFile226(dlg, qtt); });
    Table *n = nullptr;
    for (MyWidget *w : host.w->windowsList()) {
        if (!before.contains(w))
            n = qobject_cast<Table *>(w);
    }
    check226(n && n->numCols() == 5 && n->numRows() == 3, "226p: no table opened");
    if (!n || n->numCols() != 5)
        return;
    for (int c = 0; c < 5; ++c) {
        check226(n->column(c)->columnMode() == t->column(c)->columnMode()
                         && n->colUnits(c) == t->colUnits(c),
                 "226p: column type or unit");
        const auto *a = qobject_cast<Double2StringFilter *>(t->column(c)->outputFilter());
        const auto *b = qobject_cast<Double2StringFilter *>(n->column(c)->outputFilter());
        check226(!a == !b
                         && (!a
                             || (a->numericFormat() == b->numericFormat()
                                 && a->numDigits() == b->numDigits()
                                 && a->isEngineeringNotation() == b->isEngineeringNotation()
                                 && a->isDefaultFormat() == b->isDefaultFormat())),
                 "226p: number format lost");
        check226(n->columnFormat(c) == t->columnFormat(c), "226p: date format lost");
    }
    check226(n->column(2)->property("_tg_label_role").toBool(), "226p: label column lost");
}

std::unique_ptr<future::Table> uxd226(const QByteArray &text)
{
    return std::unique_ptr<future::Table>(AsciiTableImportFilter::importLabTextData(
            text, QStringLiteral("U226"), QStringLiteral("a226.uxd")));
}

//! A .uxd that lists only counts gets its angles from _START and _STEPSIZE.
void uxdCounts226()
{
    const QByteArray head = "; converted\n_FILEVERSION=2\n_SAMPLE='Al 7075'\n_DRIVE='COUPLED'\n"
                            "_STEPTIME=1.0\n_STEPSIZE=0.500000\n_STEPMODE='C'\n_START=10.000000\n"
                            "_THETA=5.0\n_2THETA=10.0\n; Data for range 1\n";
    // 20 counts, 8 per line, 1 per line and separated by commas
    QByteArray perLine[3];
    for (int i = 0; i < 20; ++i) {
        const QByteArray n = QByteArray::number(100 + i * i);
        perLine[0] += "      " + n + ((i % 8 == 7) ? "\n" : "");
        perLine[1] += n + "\r\n";
        perLine[2] += n + ((i % 8 == 7) ? "\n" : ", ");
    }
    for (const QByteArray &block : { "_COUNTS\n" + perLine[0], "_COUNTS\n" + perLine[1],
                                     "_CPS\n" + perLine[2] }) {
        const auto t = uxd226(head + block + "\n");
        check226(t && t->columnCount() == 2 && t->rowCount() == 20, "226n: size of the table");
        if (!t || t->columnCount() != 2 || t->rowCount() != 20)
            continue;
        bool same = true;
        for (int i = 0; i < 20; ++i)
            same = same && qAbs(t->column(0)->valueAt(i) - (10 + 0.5 * i)) < 1e-12
                    && t->column(1)->valueAt(i) == 100 + i * i;
        check226(same, "226n: angles or counts");
        check226(t->column(0)->units() == "deg" && t->column(0)->plotDesignation() == SciDAVis::X
                         && t->column(1)->plotDesignation() == SciDAVis::Y
                         && t->column(1)->units() == (block.startsWith("_CPS") ? "cps" : "counts"),
                 "226n: units or designations");
    }
    // Two ranges; the second one is a theta scan without a step of its own and has a bad value.
    auto t = uxd226(head + "_COUNTS\n1 2 3\n; Data for range 2\n_DRIVE='THETA'\n_START=30\n"
                           "_2THETA=99\n_COUNTS\n7 x\n; note\n9 11\n");
    check226(t && t->columnCount() == 4 && t->rowCount() == 4, "226n: two ranges");
    if (t && t->columnCount() == 4 && t->rowCount() == 4) {
        check226(t->column(1)->valueAt(2) == 3 && t->column(1)->isInvalid(3)
                         && t->column(2)->valueAt(3) == 31.5 && t->column(3)->isInvalid(1)
                         && t->column(3)->valueAt(3) == 11,
                 "226n: values of two ranges");
        check226(t->column(2)->longName() == QString::fromUtf8("\u03b8")
                         && t->column(0)->longName() == QString::fromUtf8("2\u03b8")
                         && t->column(2)->plotDesignation() == SciDAVis::X,
                 "226n: scan axis of the second range");
    }
    // Without the keys the angles are unknown.
    check226(!uxd226("_DRIVE='COUPLED'\n_START=10\n_COUNTS\n1 2 3\n4 5 6\n"),
             "226n: counts without a step were imported");
    check226(!AsciiTableImportFilter::lastImportReport().refusal.isEmpty(), "226n: no reason given");
    // Files with angles are read as before.
    t = uxd226(head + "_2THETACOUNTS\n 10.0 5\n 10.5 6\n 11.0 8\n");
    check226(t && t->columnCount() == 2 && t->rowCount() == 3 && t->column(0)->valueAt(1) == 10.5
                     && t->column(1)->valueAt(2) == 8,
             "226n: _2THETACOUNTS");
}

//! Saving a preset next to a damaged presets file does not destroy what is in that file.
void damagedPresets226()
{
    QTemporaryDir dir;
    SettingsIni226 ini;
    ini.use(dir.filePath("damaged.ini"));
    const QByteArray framePart = "{\"presets\": [{\"id\": \"a\", \"name\": \"Frame A226\"}, {\"id";
    const QByteArray stylePart = "{\"presets\": [{\"id\": \"b\", \"name\": \"Style B226\"}, {\"id";
    check226(writeAll226(Graph::userFramePresetsFilePath(), framePart)
                     && writeAll226(MultiLayer::userStylePresetsFilePath(), stylePart),
             "226o: write the damaged files");
    Graph::UserFramePreset frame;
    frame.name = QStringLiteral("New 226");
    MultiLayer::GraphStylePresetSpec style;
    style.id = QStringLiteral("new226");
    style.name = QStringLiteral("New 226");
    check226(Graph::saveUserFramePreset(frame) && MultiLayer::saveStylePreset(style),
             "226o: save next to a damaged file");
    check226(framePresets226() == QStringList("New 226") && MultiLayer::findStylePreset("new226", nullptr),
             "226o: the new presets are not readable");
    QByteArray all;
    for (const QFileInfo &fi : QDir(dir.path()).entryInfoList(QDir::Files))
        all += readAll226(fi.absoluteFilePath());
    check226(all.contains(framePart), "226o: the damaged frame presets are gone");
    check226(all.contains(stylePart), "226o: the damaged style presets are gone");
}

//! The files of "Export all tables" are separate also for names that Windows takes for the same.
void exportedNames226()
{
    InteractiveHost226 host;
    ApplicationWindow *w = host.w;
    const QStringList names { "Data", "data", "DATA", "data_2" };
    for (int i = 0; i < names.size(); ++i) {
        Table *t = w->newTable(QStringLiteral("Tmp%1").arg(i), 1, 1);
        t->setCell(0, 0, 100.0 + i);
        t->setName(names[i]);
        check226(t->name() == names[i], "226q: table name");
    }
    const QString out = host.dir.filePath("out");
    QDir().mkpath(out);
    qApp->setProperty("torigraph_noninteractive", true);
    check226(w->exportTablesToDirectory(out, ",", false, false), "226q: export");
    qApp->setProperty("torigraph_noninteractive", QVariant());
    QStringList values;
    for (const QFileInfo &fi : QDir(out).entryInfoList(QDir::Files))
        values << QString::fromUtf8(readAll226(fi.absoluteFilePath())).trimmed();
    values.sort();
    check226(values == QStringList({ "100", "101", "102", "103" }),
             "226q: a table is missing in the exported files");
}

//! File > Re-import Source Data is enabled as soon as a data file is open.
void reimportAction226()
{
    InteractiveHost226 host;
    ApplicationWindow *w = host.w;
    w->setUiStyle(ApplicationWindow::UiStyle::OriginPro, false);
    const QString csv = host.dir.filePath("a226.csv");
    check226(writeAll226(csv, "x,y\n1,2\n2,3\n"), "226r: write");
    Table *t0 = w->newTable(QStringLiteral("T0"), 2, 2);
    w->activateSubWindow(t0);
    QCoreApplication::processEvents();
    QAction *act = w->findChild<QAction *>(QStringLiteral("actionReimportData"));
    check226(act && !act->isEnabled(), "226r: enabled for a sheet without a file");
    check226(w->open(csv) != nullptr, "226r: open");
    Table *t = qobject_cast<Table *>(w->activeWindow());
    check226(t && t != t0 && t->hasImportSource(), "226r: the opened sheet is not active");
    check226(act && act->isEnabled(), "226r: disabled right after opening a file");
}

//! Ctrl+S on a QtiPlot project asks for a new name; ToriGraph cannot write that format.
void saveQti226()
{
    for (const char *name : { "old226.qti", "old226.qti.gz" }) {
        InteractiveHost226 host;
        const QString qti = host.dir.filePath(name);
        const QByteArray content = "QtiPlot 0.8.9 project file\n";
        check226(writeAll226(qti, content), "226s: write");
        host.w->newTable(QStringLiteral("T"), 2, 2);
        host.w->projectname = qti;
        host.w->modifiedProject();
        int asked = 0;
        drive226("226s: save", [&]() { host.w->saveProject(); },
                 [&](QDialog *dlg) {
                     ++asked;
                     dlg->reject();
                 });
        check226(asked == 1, "226s: Save did not ask for a name");
        check226(readAll226(qti) == content, "226s: the QtiPlot project was overwritten");
    }
}

//! A worksheet that a project could not be read with again is not saved, and the file stays.
void oversizedSheet226(ApplicationWindow *mw)
{
    check226(future::Table::fitsProjectFile(25000000, 1)
                     && !future::Table::fitsProjectFile(25000001, 1)
                     && future::Table::fitsProjectFile(1, 65536)
                     && !future::Table::fitsProjectFile(1, 65537)
                     && future::Table::fitsProjectFile(1000000, 25)
                     && !future::Table::fitsProjectFile(1000000, 26),
             "226t: limits");
    QTemporaryDir dir;
    const QString prj = dir.filePath("big226.sciprj");
    Table *t = mw->newTable(QStringLiteral("Big226"), 2, 1);
    check226(mw->writeProjectFile(mw->projectFolder(), prj), "226t: first save");
    const QByteArray content = readAll226(prj);
    check226(t->d_future_table->canGrowTo(25000000, 1)
                     && !t->d_future_table->canGrowTo(25000001, 1),
             "226t: growth");
    t->d_future_table->setRowCount(25000001);
    check226(!t->d_future_table->canGrowTo(25000001, 2)
                     && t->d_future_table->canGrowTo(25000001, 1),
             "226t: growth of a large sheet");
    t->addColByUser();
    check226(t->numCols() == 1, "226t: Add Column on a large sheet");
    bool saved = true;
    QStringList messages;
    drive226("226t: save", [&]() { saved = mw->writeProjectFile(mw->projectFolder(), prj); },
             [](QDialog *dlg) { dlg->reject(); }, &messages);
    check226(!saved, "226t: a sheet that cannot be opened was saved");
    check226(messages.isEmpty() ? ApplicationWindow::isNonInteractiveContext(mw)
                                : messages[0].contains("Big226"),
             "226t: message to the user");
    check226(readAll226(prj) == content, "226t: the project file was replaced");
    close226(t);
    check226(mw->writeProjectFile(mw->projectFolder(), prj), "226t: save again");
}

//! Whatever the texts of windows, folders, notes and the log are, the project opens again.
void textSweep226()
{
    QStringList texts { "a\tb",  "a\nb",    "</folder>",  "<folder>\tx",      "</note>",
                        "<log>", "</table>", "<b>&amp;]]>", "<open>1</open>", "<multiLayer>",
                        "  x ",  "</content>", QString::fromUtf8("\xf0\x9f\x98\x80"),
                        QString(200000, QLatin1Char('x')) };
    QString controls;
    for (int c = 0; c < 32; ++c)
        controls += QStringLiteral("a") + QChar(c);
    const int controlsAt = texts.size(); // from here on not all can be kept in XML
    texts << controls << QStringLiteral("a") + QChar(0xfffe) + QStringLiteral("b")
          << QStringLiteral("a") + QChar(0xd800) + QStringLiteral("b");
    InteractiveHost226 host, reader;
    qApp->setProperty("torigraph_noninteractive", true);
    ApplicationWindow *w = host.w;
    for (int i = 0; i < texts.size(); ++i) {
        Table *t = w->newTable(QStringLiteral("T%1").arg(i), 1, 1);
        t->setCell(0, 0, i + 0.5);
        t->setWindowLabel(texts[i]);
        w->newMatrix(QStringLiteral("M%1").arg(i), 1, 1)->setWindowLabel(texts[i]);
        w->newGraph(QStringLiteral("G%1").arg(i))->setWindowLabel(texts[i]);
        Note *n = w->newNote(QStringLiteral("N%1").arg(i));
        n->setWindowLabel(texts[i]);
        n->findChild<QTextEdit *>()->setPlainText(texts[i] + QStringLiteral("\nend"));
        w->logInfo += texts[i] + QStringLiteral("\n");
    }
    const int windows = w->projectFolder()->windowCount(true);
    for (const char *name : { "sweep226.sciprj", "sweep226.sciprj.gz" }) {
        const QString prj = host.dir.filePath(name);
        check226(w->writeProjectFile(w->projectFolder(), prj), "226u: save");
    }
    ApplicationWindow *r = reader.w;
    check226(r->loadProject(host.dir.filePath("sweep226.sciprj")),
             "226u: the saved project cannot be opened");
    check226(r->projectFolder()->windowCount(true) == windows, "226u: number of windows");
    int notes = 0;
    for (MyWidget *win : r->projectFolder()->windowsList()) {
        auto *note = qobject_cast<Note *>(win);
        notes += note && note->text().endsWith("\nend");
    }
    check226(notes == texts.size(), "226u: text of the notes");
    for (int i = 0; i < texts.size(); ++i) {
        const std::string what = "226u: text " + std::to_string(i);
        Table *t = r->table(QStringLiteral("T%1").arg(i));
        check226(t && t->cell(0, 0) == i + 0.5, (what + ": cell").c_str());
        if (t && i < controlsAt)
            check226(t->windowLabel() == texts[i], (what + ": label").c_str());
    }
}

//! The first line of a log without a header line is data when it begins with a time stamp.
void timeStampLog226()
{
    auto import = [](const QByteArray &text) {
        return std::unique_ptr<future::Table>(AsciiTableImportFilter::importDroppedTextData(
                text, QStringLiteral("L226"), QStringLiteral("log.csv")));
    };
    for (const QByteArray &text :
         { QByteArray("2024-01-01 00:00:00,1.5\n2024-01-01 00:00:01,1.6\n2024-01-01 00:00:02,1.7\n"),
           QByteArray("2024/1/5,1.5\n2024/1/6,1.6\n2024/1/7,1.7\n"),
           QByteArray("00:00:01,1.5\n00:00:02,1.6\n00:00:03,1.7\n") }) {
        const auto t = import(text);
        check226(t && t->rowCount() == 3 && t->columnCount() == 2
                         && t->column(1)->valueAt(0) == 1.5 && t->column(1)->valueAt(2) == 1.7,
                 "226v: the first record is missing");
    }
    const auto t = import("Time,300\n00:00:01,1.5\n00:00:02,1.6\n");
    check226(t && t->rowCount() == 2
                     && (t->column(0)->name() == "Time" || t->column(0)->longName() == "Time"),
             "226v: names");
}

//! Number of text items on the pages of a PDF, and of its pages.
int pdfTexts226(const QString &path, int *pages)
{
    const QByteArray pdf = readAll226(path);
    *pages = pdf.count("/Type /Page\n");
    int texts = 0;
    for (int pos = pdf.indexOf("stream\n"); pos >= 0; pos = pdf.indexOf("stream\n", pos + 1)) {
        const int end = pdf.indexOf("endstream", pos);
        if (end > pos)
            texts += qUncompress(QByteArray("\0\x10\0\0", 4) + pdf.mid(pos + 7, end - pos - 7))
                             .count("BT\n");
    }
    return texts;
}

//! PDF and print of a worksheet or matrix hold every column; long text is wrapped, not cut.
void sheetPdf226(ApplicationWindow *mw)
{
    QTemporaryDir dir;
    int pages = 0;
    Table *t = mw->newTable(QStringLiteral("T226w"), 60, 12);
    for (int r = 0; r < 60; ++r)
        for (int c = 0; c < 12; ++c)
            t->setCell(r, c, r + 100.0 * c);
    t->exportPDF(dir.filePath("t.pdf"));
    int texts = pdfTexts226(dir.filePath("t.pdf"), &pages);
    std::cerr << "226w: worksheet: " << texts << " texts on " << pages << " pages\n";
    check226(texts >= 60 * 12 + 12, "226w: columns missing in the PDF of a worksheet");
    check226(pages >= 4 && pages <= 12, "226w: pages of the worksheet");

    Matrix *m = mw->newMatrix(QStringLiteral("M226w"), 60, 20);
    for (int r = 0; r < 60; ++r)
        for (int c = 0; c < 20; ++c)
            m->setCell(r, c, r + c);
    m->exportPDF(dir.filePath("m.pdf"));
    texts = pdfTexts226(dir.filePath("m.pdf"), &pages);
    std::cerr << "226w: matrix: " << texts << " texts on " << pages << " pages\n";
    check226(texts >= 60 * 20 + 20, "226w: columns missing in the PDF of a matrix");

    Table *s = mw->newTable(QStringLiteral("T226x"), 1, 1);
    s->column(0)->setColumnMode(SciDAVis::ColumnMode::Text);
    s->setText(0, 0, QString(120, QLatin1Char('x')));
    s->exportPDF(dir.filePath("s.pdf"));
    texts = pdfTexts226(dir.filePath("s.pdf"), &pages);
    check226(pages == 1 && texts >= 5, "226w: long text is cut in the PDF");

    // no rows, or a column wider than the paper
    Table *e = mw->newTable(QStringLiteral("T226y"), 2, 2);
    e->setColWidths(QStringList() << QStringLiteral("5000") << QStringLiteral("5000"));
    e->exportPDF(dir.filePath("e.pdf"));
    pdfTexts226(dir.filePath("e.pdf"), &pages);
    check226(pages == 2, "226w: columns wider than the page");
    for (MyWidget *w : { static_cast<MyWidget *>(t), static_cast<MyWidget *>(m),
                         static_cast<MyWidget *>(s), static_cast<MyWidget *>(e) })
        close226(w);
}

//! Printing paints the page colour and turned text like the exports do.
void printPageColor226(ApplicationWindow *mw)
{
    Table *t = nullptr;
    Graph *g = twoCurves226(mw, QStringLiteral("T226z"), &t);
    MultiLayer *ml = g ? g->multiLayerParent() : nullptr;
    check226(ml != nullptr, "226x: no graph");
    if (!ml)
        return;
    // turned text on a device with its own resolution (metrics map of Qwt)
    Legend mark(g->plotWidget());
    mark.setText(QStringLiteral("annealed 400"));
    mark.setTextColor(Qt::red);
    mark.setAngle(90);
    mark.setOriginCoord(2.0, 500.0);
    g->insertTextMarker(&mark);
    g->replot();
    const QRect box = dynamic_cast<Legend *>(g->selectedMarkerPtr())
            ? static_cast<Legend *>(g->selectedMarkerPtr())->rect()
            : QRect();
    check226(box.isNull() || box.height() > 2 * box.width(), "226x: box of turned text");
    QImage sheet(2400, 1800, QImage::Format_RGB32);
    sheet.setDotsPerMeterX(11811);
    sheet.setDotsPerMeterY(11811);
    sheet.fill(Qt::white);
    {
        QPainter p(&sheet);
        ml->printAllLayers(&p);
    }
    QRect red;
    for (int y = 0; y < sheet.height(); ++y)
        for (int x = 0; x < sheet.width(); ++x) {
            const QColor c = sheet.pixelColor(x, y);
            if (c.red() > 200 && c.green() < 60 && c.blue() < 60)
                red |= QRect(x, y, 1, 1);
        }
    std::cerr << "226x: turned text in print " << red.x() << "," << red.y() << " " << red.width()
              << "x" << red.height() << "\n";
    check226(red.width() > 10 && red.height() > 4 * red.width(), "226x: turned text in print");

    const QColor dark(20, 30, 90);
    ml->setPageBackgroundColor(dark);
    QImage paper(1200, 900, QImage::Format_RGB32);
    paper.fill(Qt::white);
    {
        QPainter p(&paper);
        ml->printAllLayers(&p);
    }
    int found = 0;
    for (int y = 0; y < paper.height(); ++y)
        for (int x = 0; x < paper.width(); ++x)
            found += paper.pixelColor(x, y) == dark;
    check226(found > 1000, "226x: page colour missing in print");
    close226(ml);
    close226(t);
}

//! Maps from XYZ columns: points on a grid keep their values and are not smoothed.
void xyzGrid226(ApplicationWindow *mw)
{
    // plane HV = 120 + 8 X; the rows are not in order, the x values carry rounding errors
    auto fill = [mw](const QVector<double> &ys, int skip) {
        Table *t = mw->newTable(mw->generateUniqueName(QStringLiteral("T226grid")),
                                10 * ys.size() - (skip >= 0), 3);
        t->setColPlotDesignation(2, SciDAVis::Z);
        for (int i = 0, row = 0; i < 10 * ys.size(); ++i) {
            const int k = (i * 7) % (10 * ys.size());
            if (k == skip)
                continue;
            t->setCell(row, 0, (k % 10) * 0.1 * 10.0 + (i % 2) * 1e-14);
            t->setCell(row, 1, ys.at(k / 10));
            t->setCell(row, 2, 120.0 + 8.0 * (k % 10));
            ++row;
        }
        return t;
    };
    const double nan = std::numeric_limits<double>::quiet_NaN();
    //! The largest difference from the plane; a hole counts as one if it is not expected.
    auto worst = [nan](Matrix *m, int holeRow, int holeCol) {
        double d = 0.0;
        for (int r = 0; m && r < m->numRows(); ++r)
            for (int c = 0; c < m->numCols(); ++c) {
                const double x = m->xStart() + c * (m->xEnd() - m->xStart()) / (m->numCols() - 1);
                const double z = m->cell(r, c);
                if (r == holeRow && c == holeCol)
                    d = std::isnan(z) ? d : 1e9;
                else
                    d = std::isnan(z) ? 1e9 : qMax(d, std::fabs(z - (120.0 + 8.0 * x)));
            }
        return m ? d : nan;
    };
    auto grid = [mw](Table *t, bool keep) {
        return mw->gridXyzColumns(t, 0, 1, 2, 31, 3, QStringLiteral("M226grid"), keep);
    };
    auto say = [](const char *what, Matrix *m, double d) {
        std::cerr << "226y: " << what << ": " << (m ? m->numRows() : 0) << "x"
                  << (m ? m->numCols() : 0) << ", largest error " << d << "\n";
    };
    const QVector<double> even = { 0, 1, 2, 3, 4, 5, 6, 7 };
    QList<MyWidget *> made;

    Table *t = fill(even, -1);
    Matrix *m = grid(t, true);
    double d = worst(m, -1, -1);
    say("even grid", m, d);
    check226(m && m->numRows() == 8 && m->numCols() == 10 && d < 1e-9 && m->yEnd() == 7.0,
             "226y: values of an even grid");
    made << t << m;
    m = grid(t, false); // the size is asked for: interpolated between the points
    d = worst(m, -1, -1);
    say("31 x 31 asked for", m, d);
    check226(m && m->numRows() == 31 && m->numCols() == 31 && d < 1e-9, "226y: given size");
    made << m;

    t = fill(even, 34); // no point at x = 4, y = 3
    m = grid(t, true);
    d = worst(m, 3, 4);
    say("one point missing", m, d);
    check226(m && m->numRows() == 8 && d < 1e-9, "226y: grid with a missing point");
    made << t << m;

    t = fill({ 0, 1, 2, 5, 10 }, -1);
    m = grid(t, true);
    d = worst(m, -1, -1);
    say("uneven rows", m, d);
    check226(m && m->numRows() == 31 && m->numCols() == 10 && d < 1e-9, "226y: uneven grid");
    made << t << m;

    // points on no grid are averaged as before
    t = mw->newTable(QStringLiteral("T226scatter"), 40, 3);
    for (int i = 0; i < 40; ++i) {
        t->setCell(i, 0, std::fmod(i * 0.618, 1.0));
        t->setCell(i, 1, i / 39.0);
        t->setCell(i, 2, 5.0);
    }
    m = grid(t, true);
    check226(m && m->numRows() == 31 && m->numCols() == 31 && std::fabs(m->cell(11, 17) - 5) < 1e-9,
             "226y: scattered points");
    made << t << m;

    // the button of the ribbon: its dialog proposes the size of the data
    t = fill(even, -1);
    mw->activateSubWindow(t);
    auto *ribbon = mw->findChild<ModernRibbonBar *>();
    const QList<MyWidget *> before = mw->windowsList();
    QTimer answer;
    QObject::connect(&answer, &QTimer::timeout, [&answer]() {
        if (auto *dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
            answer.stop();
            dlg->accept();
        }
    });
    answer.start(20);
    if (ribbon)
        ribbon->triggerMatrixOrXyzPlot(0);
    answer.stop();
    m = nullptr;
    for (MyWidget *w : mw->windowsList()) {
        if (before.contains(w))
            continue;
        if (auto *mat = qobject_cast<Matrix *>(w))
            m = mat;
        else
            made << w;
    }
    d = worst(m, -1, -1);
    say("ribbon", m, d);
    check226(m && m->numRows() == 8 && d < 1e-9, "226y: heat map from the ribbon");
    made << m << t;
    for (MyWidget *w : made)
        close226(w);
}

//! "DSC/(mW/mg)": the slash in front of the bracket belongs to the unit, not to the name.
void slashUnits226()
{
    const struct
    {
        const char *header, *name, *longName, *unit;
    } cases[] = {
        { "DSC/(mW/mg)", "DSC", "DSC", "mW/mg" },
        { "Sensit./(uV/mW)", "Sensit.", "Sensit.", "uV/mW" }, // as "Sensit. (uV/mW)"
        { "K/(MPa·m^0.5)", "K", "K", "MPa·m^0.5" },
        { "Stress / (MPa)", "Stress", "Stress", "MPa" },
        { "応力／[MPa]", "応力", "応力", "MPa" },
        { "dM/dT (%/K)", "dM_dT", "dM/dT", "%/K" },
        { "Rate (1/s)", "Rate", "Rate", "1/s" },
        { "1/(K)", "1", "1/", "K" }, // no name without the slash
    };
    for (const auto &c : cases) {
        QString name, longName, unit;
        AsciiTableImportFilter::splitHeaderNameAndUnits(QString::fromUtf8(c.header), name, longName,
                                                        unit);
        if (name != QString::fromUtf8(c.name) || longName != QString::fromUtf8(c.longName)
            || unit != QString::fromUtf8(c.unit)) {
            std::cerr << "226z: " << c.header << " -> " << name.toStdString() << " | "
                      << longName.toStdString() << " | " << unit.toStdString() << "\n";
            check226(false, "226z: name and unit of a header");
        }
    }
}

//! A header row written as a comment line (";2θ") names the column without the sign.
void commentedHeader226()
{
    const QByteArray rows = "30.00\t100\n30.02\t101\n30.04\t102\n30.06\t103\n";
    const char *files[] = { ";2θ\t強度\n", ";試料 Al\n;2θ\t強度\n", "! 2θ\t強度\n" };
    for (const char *head : files) {
        std::unique_ptr<future::Table> t(AsciiTableImportFilter::importLabTextData(
                head + rows, QStringLiteral("T226head"), QStringLiteral("scan.txt"), QString(),
                QString(), -1, 0 /*header names, not A, B...*/));
        const Column *c = t && t->columnCount() == 2 ? t->column(0) : nullptr;
        if (!c || c->name() != QString::fromUtf8("2θ")
            || (!c->longName().isEmpty() && c->longName() != QString::fromUtf8("2θ"))) {
            std::cerr << "226za: " << head << " -> "
                      << (c ? c->name() + " | " + c->longName() : QString()).toStdString() << "\n";
            check226(false, "226za: comment sign in a column name");
        }
    }
}

#ifdef Q_OS_WIN
//! Until it is deleted, the disk of the files whose path contains \a marker has \a quota bytes
//! left: what Qt writes beyond that fails as on a full disk.
struct FullDisk226
{
    static QString s_marker;
    static qint64 s_left;
    static decltype(&WriteFile) s_real;
    QVector<ULONG_PTR *> patched;

    static BOOL WINAPI write(HANDLE h, LPCVOID data, DWORD n, LPDWORD written, LPOVERLAPPED o)
    {
        wchar_t path[1024];
        const DWORD len = GetFileType(h) == FILE_TYPE_DISK
                ? GetFinalPathNameByHandleW(h, path, 1024, 0)
                : 0;
        if (len > 0 && len < 1024 && QString::fromWCharArray(path, int(len)).contains(s_marker)) {
            if (n > s_left) {
                if (written)
                    *written = 0;
                SetLastError(ERROR_DISK_FULL);
                return FALSE;
            }
            s_left -= n;
        }
        return s_real(h, data, n, written, o);
    }
    void patch(ULONG_PTR *slot, ULONG_PTR value)
    {
        DWORD old = 0;
        if (VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &old)) {
            *slot = value;
            VirtualProtect(slot, sizeof(*slot), old, &old);
        }
    }
    FullDisk226(const QString &marker, qint64 quota)
    {
        s_marker = marker;
        s_left = quota;
        HMODULE qt = nullptr; // Qt5Core.dll or a variant of the name
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS
                                   | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&qVersion), &qt);
        auto *base = reinterpret_cast<char *>(qt);
        auto *nt = reinterpret_cast<IMAGE_NT_HEADERS *>(
                base + reinterpret_cast<IMAGE_DOS_HEADER *>(base)->e_lfanew);
        const auto dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        auto *lib = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR *>(base + dir.VirtualAddress);
        for (; dir.VirtualAddress && lib->Name; ++lib) {
            if (!lib->OriginalFirstThunk)
                continue;
            auto *name = reinterpret_cast<IMAGE_THUNK_DATA *>(base + lib->OriginalFirstThunk);
            auto *func = reinterpret_cast<IMAGE_THUNK_DATA *>(base + lib->FirstThunk);
            for (; name->u1.AddressOfData; ++name, ++func) {
                if (IMAGE_SNAP_BY_ORDINAL(name->u1.Ordinal)
                    || qstrcmp(reinterpret_cast<IMAGE_IMPORT_BY_NAME *>(
                                       base + name->u1.AddressOfData)
                                       ->Name,
                               "WriteFile")
                            != 0)
                    continue;
                auto *slot = reinterpret_cast<ULONG_PTR *>(&func->u1.Function);
                s_real = reinterpret_cast<decltype(&WriteFile)>(*slot);
                patch(slot, reinterpret_cast<ULONG_PTR>(&FullDisk226::write));
                patched << slot;
            }
        }
        check226(!patched.isEmpty(), "226zb: no full disk simulated");
    }
    ~FullDisk226()
    {
        for (ULONG_PTR *slot : patched)
            patch(slot, reinterpret_cast<ULONG_PTR>(s_real));
    }
};
QString FullDisk226::s_marker;
qint64 FullDisk226::s_left = 0;
decltype(&WriteFile) FullDisk226::s_real = &WriteFile;

//! An export that does not fit on the disk is an error and leaves the earlier file alone.
void fullDisk226(ApplicationWindow *mw)
{
    QTemporaryDir dir;
    QDir(dir.path()).mkdir("full226");
    const QString out = dir.filePath("full226") + QLatin1Char('/');
    Table *t = nullptr;
    MultiLayer *ml = page226(twoCurves226(mw, QStringLiteral("T226zb"), &t));
    Graph3D *g3 = mw->newPlot3D("sin(x)*cos(y)", -3.0, 3.0, -3.0, 3.0, -1.0, 1.0);
    check226(ml && g3, "226zb: no graphs");
    if (!ml || !g3)
        return;
    t->d_future_table->setRowCount(800);
    for (int r = 0; r < 800; ++r) {
        for (int c = 0; c < 3; ++c)
            t->setCell(r, c, r + std::sin(double(r * (c + 1))));
    }
    PythonAutomationServer srv(mw);
    const auto run = [&](const QString &method, const QString &path, const QString &window) {
        QJsonObject params{ { "path", path } };
        params[method.startsWith("graph") ? "graph" : "table"] = window;
        if (method.startsWith("graph"))
            params["dpi"] = 100;
        return srv.handleRpcRequest(QJsonObject{ { "jsonrpc", "2.0" },
                                                 { "id", 1 },
                                                 { "method", method },
                                                 { "params", params } })
                .contains("result");
    };
    struct Case
    {
        const char *file;
        const char *written;
        QString method, window;
    };
    QVector<Case> cases;
    for (const char *file : { "g.png", "g.pdf", "g.tif", "g.jpg", "g.bmp", "g.svg" })
        cases << Case{ file, file, "graph.export", ml->name() };
    cases << Case{ "g.eps", "g.eps.pdf", "graph.export", ml->name() };
    for (const char *file : { "h.png", "h.pdf", "h.tif" })
        cases << Case{ file, file, "graph.export", g3->name() };
    cases << Case{ "t.csv", "t.csv", "table.export_csv", t->name() };
    for (const Case &c : cases) {
        check226(run(c.method, out + c.file, c.window), "226zb: export with enough space");
        const QString written = out + c.written;
        const qint64 size = QFileInfo(written).size();
        check226(size > 1000, "226zb: size of the export");
        const QByteArray old = "the earlier file";
        const QStringList files = QDir(out).entryList(QDir::Files | QDir::Hidden);
        for (qint64 quota : { size / 2, size - 100 }) {
            check226(writeAll226(written, old), "226zb: write the earlier file");
            bool ok = false;
            {
                FullDisk226 full(QStringLiteral("full226"), quota);
                ok = run(c.method, out + c.file, c.window);
            }
            const bool kept = readAll226(written) == old;
            if (ok || !kept || QDir(out).entryList(QDir::Files | QDir::Hidden) != files) {
                std::cerr << "226zb: " << c.file << " with " << quota << " of " << size
                          << " bytes: ok " << ok << ", earlier file kept " << kept << std::endl;
                check226(false, "226zb: export on a full disk");
            }
        }
    }
    close226(ml);
    close226(g3);
    close226(t);
}

//! The same for what the menus write: the PDF of a sheet or note, a note as text.
void fullDiskMenus226()
{
    InteractiveHost226 host;
    if (ApplicationWindow::isNonInteractiveContext(host.w)) {
        std::cout << "[INFO] Suite 226zc: window is non-interactive, check skipped\n";
        return;
    }
    QDir(host.dir.path()).mkdir("full226");
    const QString out = host.dir.filePath("full226") + QLatin1Char('/');
    Table *t = nullptr;
    twoCurves226(host.w, QStringLiteral("T226zc"), &t);
    t->d_future_table->setRowCount(300);
    Note *n = host.w->newNote(QStringLiteral("N226zc"));
    n->setText(QString(20000, QLatin1Char('n')));
    const QByteArray old = "the earlier file";
    for (MyWidget *w : { static_cast<MyWidget *>(t), static_cast<MyWidget *>(n) }) {
        const QString pdf = out + w->name() + ".pdf";
        qint64 size = 0;
        for (int quota = 0; quota < 2; ++quota) {
            // Each time: without the focus of the desktop the file dialog takes the activation away.
            host.w->activateSubWindow(w);
            QScopedPointer<FullDisk226> full;
            if (quota) {
                writeAll226(pdf, old);
                full.reset(new FullDisk226(QStringLiteral("full226"), size / 2));
            }
            QStringList messages;
            drive226("226zc: export PDF", [&]() { host.w->exportPDF(); },
                     [&](QDialog *dlg) {
                         if (auto *fd = qobject_cast<QFileDialog *>(dlg))
                             fd->setOption(QFileDialog::DontConfirmOverwrite, true);
                         chooseFile226(dlg, pdf);
                     },
                     &messages);
            full.reset();
            if (!quota) {
                size = QFileInfo(pdf).size();
                check226(messages.isEmpty() && size > 1000, "226zc: PDF with enough space");
            } else {
                check226(messages.size() == 1, "226zc: no message about the PDF");
                check226(readAll226(pdf) == old, "226zc: the earlier PDF is gone");
            }
        }
    }

    const QString txt = out + "note.txt";
    check226(n->exportASCII(txt) == txt && readAll226(txt).size() == 20000, "226zc: note as text");
    writeAll226(txt, old);
    QStringList messages;
    {
        FullDisk226 full(QStringLiteral("full226"), 10000);
        drive226("226zc: note as text",
                 [&]() { check226(n->exportASCII(txt).isEmpty(), "226zc: note reported as saved"); },
                 [](QDialog *dlg) { dlg->reject(); }, &messages);
    }
    check226(messages.size() == 1 && readAll226(txt) == old, "226zc: note on a full disk");
}
#endif

//! Version 1.1.0 saved a formula column with the rows it had before rows were removed. Such a
//! project opens; the surplus rows go, unless something was typed there.
void surplusRows226(ApplicationWindow *mw)
{
    QTemporaryDir dir;
    const QString prj = dir.filePath("p.sciprj");
    Table *t = mw->newTable(QStringLiteral("T226zd"), 3, 3);
    for (int r = 0; r < 3; ++r) {
        t->setCell(r, 1, r + 1.0);
        t->setCell(r, 2, 2.0 * r + 2.0);
    }
    t->column(0)->setFormula(Interval<int>(0, 2), QStringLiteral("B/C"));
    check226(t->recalculate(0, false), "226zd: formula");
    check226(mw->writeProjectFile(mw->projectFolder(), prj), "226zd: save");
    close226(t);
    const QByteArray good = readAll226(prj);
    const auto open = [&](bool typed, bool huge) {
        QByteArray text = good;
        const int begin = text.indexOf("name=\"T226zd\"");
        const int xml = text.lastIndexOf("<table ", begin);
        const int sizeAt = text.lastIndexOf('\n', xml - 2) + 1;
        const int xmlSize = text.mid(sizeAt, xml - 1 - sizeAt).toInt();
        QByteArray body = text.mid(xml, xmlSize);
        body.replace("end_row=\"2\"", "end_row=\"4\"");
        int at = body.indexOf("</column>");
        if (typed)
            at = body.indexOf("</column>", at + 1);
        QByteArray extra;
        for (int r = 3; r < 5; ++r)
            extra += "<row type=\"TypeDouble\" index=\"" + QByteArray::number(r) + "\" invalid=\""
                    + (typed ? "no" : "yes") + "\">7.0</row>";
        if (huge)
            extra = "<row type=\"TypeDouble\" index=\"20000000\" invalid=\"no\">7.0</row>";
        body.insert(at, extra);
        text.replace(sizeAt, xml - sizeAt + xmlSize, QByteArray::number(body.size()) + "\n" + body);
        check226(xmlSize > 1000 && writeAll226(prj, text), "226zd: write");
        ApplicationWindow *opened = nullptr;
        QStringList messages; // the refusal, when the window is interactive
        drive226("226zd: open", [&]() { opened = mw->openProject(prj); },
                 [](QDialog *dlg) { dlg->reject(); }, &messages);
        return opened;
    };
    for (bool typed : { false, true }) {
        ApplicationWindow *r = open(typed, false);
        Table *n = r ? r->table(QStringLiteral("T226zd")) : nullptr;
        check226(n != nullptr, "226zd: a project of version 1.1.0 does not open");
        if (n) {
            check226(n->numRows() == (typed ? 5 : 3), "226zd: number of rows");
            for (int c = 0; c < 3; ++c)
                check226(n->column(c)->rowCount() <= n->numRows(), "226zd: a longer column");
            check226(n->cell(2, 0) == 0.5 && n->cell(2, 1) == 3.0, "226zd: values");
            check226(!typed || n->cell(4, 1) == 7.0, "226zd: typed value lost");
            check226(n->column(0)->formula(2) == "B/C", "226zd: formula");
        }
        if (r && r != mw) {
            r->savedProject();
            delete r;
        }
    }
    ApplicationWindow *r = open(true, true); // more cells than a project may have
    check226(!r || !r->table(QStringLiteral("T226zd"))
                     || r->table(QStringLiteral("T226zd"))->numRows() <= 3,
             "226zd: too many cells accepted");
    if (r && r != mw) {
        r->savedProject();
        delete r;
    }
}

//! A style preset saved without an id can be found again: its id is returned, and saving it once
//! more under the same name changes it.
void presetWithoutId226(ApplicationWindow *mw)
{
    const QString prevIni = QString::fromLocal8Bit(qgetenv("TORIGRAPH_SETTINGS_INI"));
    QTemporaryDir dir;
    qputenv("TORIGRAPH_SETTINGS_INI", dir.filePath("user.ini").toLocal8Bit());
    PythonAutomationServer srv(mw);
    const auto call = [&](const char *method, const QJsonObject &params) {
        return srv.handleRpcRequest(QJsonObject{ { "jsonrpc", "2.0" },
                                                 { "id", 1 },
                                                 { "method", method },
                                                 { "params", params } })
                .value("result")
                .toObject();
    };
    const auto named = [](const char *name) {
        QVector<MultiLayer::GraphStylePresetSpec> found;
        for (const auto &p : MultiLayer::listStylePresets()) {
            if (p.name == QLatin1String(name))
                found << p;
        }
        return found;
    };
    const QString id = call("app.save_style_preset",
                            { { "name", "PZ" }, { "legend_pt", 9 }, { "target_dpi", 450 } })["id"]
                               .toString();
    check226(!id.isEmpty() && named("PZ").size() == 1 && named("PZ").first().id == id,
             "226ze: id of the new preset");
    const QJsonObject again = call("app.save_style_preset", { { "name", "PZ" }, { "legend_pt", 20 } });
    check226(again["id"].toString() == id, "226ze: id of the changed preset");
    check226(named("PZ").size() == 1 && named("PZ").first().legendPt == 20.0
                     && named("PZ").first().targetDpi == 450,
             "226ze: the preset was not changed");
    check226(call("app.delete_style_preset", { { "id", id } })["ok"].toBool()
                     && named("PZ").isEmpty(),
             "226ze: delete with the returned id");
    // the name of a built-in preset: the built-in one stays as it is
    const QString builtIn = MultiLayer::defaultBuiltInStylePresets().first().name;
    const QJsonObject own = call("app.save_style_preset", { { "name", builtIn }, { "legend_pt", 20 } });
    check226(own["id"].toString().startsWith("custom_"), "226ze: own preset with a built-in name");
    MultiLayer::GraphStylePresetSpec spec;
    check226(MultiLayer::findStylePreset("isij_85mm", &spec) && spec.legendPt == 9.0,
             "226ze: the built-in preset was changed");
    // neither id nor name: the id is the name
    const QJsonObject bare = call("app.save_style_preset", { { "legend_pt", 12 } });
    check226(!bare["id"].toString().isEmpty() && bare["name"] == bare["id"], "226ze: bare preset");
#ifdef Q_OS_WIN
    { // the presets are kept when the disk is full
        const int count = MultiLayer::listStylePresets().size();
        FullDisk226 full(QFileInfo(dir.path()).fileName(), 0);
        check226(call("app.save_style_preset", { { "name", "PF" } }).isEmpty(),
                 "226ze: preset reported as saved on a full disk");
        check226(MultiLayer::listStylePresets().size() == count, "226ze: presets lost");
    }
#endif
    qputenv("TORIGRAPH_SETTINGS_INI", prevIni.toLocal8Bit());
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
    batchPlotTemplate226();
    matrixTemplate226();
    doubleYTemplate226();
    tableTemplate226();
    readOnlyProject226(mw);
    framePresetsTransfer226();
    labDefaultsAfterFirstRun226();
    uxdCounts226();
    damagedPresets226();
    exportedNames226();
    reimportAction226();
    saveQti226();
    oversizedSheet226(mw);
    textSweep226();
    timeStampLog226();
    sheetPdf226(mw);
    printPageColor226(mw);
    xyzGrid226(mw);
    slashUnits226();
    commentedHeader226();
#ifdef Q_OS_WIN
    fullDisk226(mw);
    fullDiskMenus226();
#endif
    surplusRows226(mw);
    presetWithoutId226(mw);
    if (g226Failures == 0)
        std::cout << "[PASS] Suite 226 passed.\n";
    return g226Failures == 0 ? 0 : 1;
}
