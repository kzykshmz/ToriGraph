#include "ole_test_common.h"
#include "CanvasInlineTextEditor.h"
#include "GuiEventRecorder.h"
#include "ScalePicker.h"

#include <QDialog>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QTemporaryDir>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <cmath>
#include <iostream>

// =============================================================================
// Suite 133: recording and replaying real mouse / keyboard operations (GuiEventRecorder)
//   133a layer selection frame drag: recorded, saved, loaded and replayed in a fresh
//        window, the plot frame gets the same new size; replay ends with a PNG
//   133b Alt + wheel on the x axis: the replay changes the axis range the same way
//   133c double-click on the axis title: the replay opens the in-place title editor
//   133d keys: typed text is replayed; keys typed into a password field are not recorded
//   133e a target widget that does not exist stops the replay with a readable error
//   133f the frame drag replayed on a larger plot frame: the layer is still selected, the
//        handle still hit, and the layer grows by the recorded number of pixels
// Every user action is delivered like a window-system event (GuiEventRecorder::
// deliverAsUser) to the widget the window system would pick (QWidget::childAt).
// =============================================================================

namespace {

int g133Failures = 0;

#define CHECK133(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] 133" << msg << " (line " << __LINE__ << ")" << std::endl;         \
            ++g133Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct NonInteractiveGuard133
{
    QVariant prevNonInteractive;
    bool prevQuitOnLast = true;
    NonInteractiveGuard133()
        : prevNonInteractive(qApp->property("torigraph_noninteractive")),
          prevQuitOnLast(QApplication::quitOnLastWindowClosed())
    {
        qApp->setProperty("torigraph_noninteractive", true);
        QApplication::setQuitOnLastWindowClosed(false);
    }
    ~NonInteractiveGuard133()
    {
        qApp->setProperty("torigraph_noninteractive", prevNonInteractive);
        QApplication::setQuitOnLastWindowClosed(prevQuitOnLast);
    }
};

struct AppWinGuard133
{
    ApplicationWindow *w = nullptr;
    explicit AppWinGuard133(ApplicationWindow *ptr) : w(ptr)
    {
        if (w) {
            w->applyUserSettings();
            w->confirmCloseTable = false;
            w->confirmCloseMatrix = false;
            w->confirmClosePlot2D = false;
            w->confirmClosePlot3D = false;
            w->confirmCloseFolder = false;
            w->confirmCloseNotes = false;
            MultiLayer::setNewGraphStylePresetId(QString());
            w->resize(1280, 860);
            w->show();
            QApplication::processEvents();
        }
    }
    ~AppWinGuard133()
    {
        if (GuiEventRecorder::instance()->isRecording())
            GuiEventRecorder::instance()->stop();
        if (w) {
            for (MyWidget *mw : w->windowsList())
                if (auto *ml = qobject_cast<MultiLayer *>(mw))
                    CanvasInlineTextEditor::cancelActiveForMultiLayer(ml);
            w->savedProject();
            w->setOleEmbeddedMode(true);
            delete w;
        }
        QApplication::processEvents();
    }
    ApplicationWindow *operator->() const { return w; }
    operator ApplicationWindow *() const { return w; }
};

MultiLayer *makeGraph133(ApplicationWindow *w, const QString &name)
{
    const QVector<double> xs { 1.0, 2.0, 3.0, 4.0, 5.0, 6.0 };
    const QVector<double> ys { 0.12, 0.98, 0.31, 0.72, 0.58, 0.41 };
    Table *t = w->newTable(name, xs.size(), 2);
    if (!t)
        return nullptr;
    for (int i = 0; i < xs.size(); ++i) {
        t->setCell(i, 0, xs[i]);
        t->setCell(i, 1, ys[i]);
    }
    MultiLayer *ml = w->multilayerPlot(t, QStringList() << t->colName(1), Graph::LineSymbols);
    if (!ml)
        return nullptr;
    w->activateSubWindow(ml);
    ml->resize(640, 520);
    ml->show();
    QApplication::processEvents();
    if (Graph *g = ml->activeGraph()) {
        g->setAxisTitle(QwtPlot::xBottom, QStringLiteral("Strain"));
        g->replot();
    }
    QApplication::processEvents();
    return ml;
}

//! The widget a real click at \a pos of \a top would reach, and the position inside it.
QWidget *hit133(QWidget *top, const QPoint &pos, QPoint *local)
{
    QWidget *w = top->childAt(pos);
    if (!w)
        w = top;
    *local = w->mapFrom(top, pos);
    return w;
}

void mouse133(QWidget *t, QEvent::Type type, const QPoint &pos, Qt::MouseButton b,
              Qt::MouseButtons bs, Qt::KeyboardModifiers mods = Qt::NoModifier)
{
    const QPoint global = t->mapToGlobal(pos);
    QMouseEvent ev(type, QPointF(pos), QPointF(t->window()->mapFromGlobal(global)),
                   QPointF(global), b, bs, mods);
    GuiEventRecorder::deliverAsUser(t, &ev);
}

void key133(QWidget *t, int key, const QString &text)
{
    QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier, text);
    GuiEventRecorder::deliverAsUser(t, &press);
    QKeyEvent release(QEvent::KeyRelease, key, Qt::NoModifier, text);
    GuiEventRecorder::deliverAsUser(t, &release);
}

double xLo133(Graph *g)
{
    const QwtScaleDiv *d = g->plotWidget()->axisScaleDiv(QwtPlot::xBottom);
    return d ? qMin(d->lowerBound(), d->upperBound()) : std::nan("");
}

double xHi133(Graph *g)
{
    const QwtScaleDiv *d = g->plotWidget()->axisScaleDiv(QwtPlot::xBottom);
    return d ? qMax(d->lowerBound(), d->upperBound()) : std::nan("");
}

bool near133(double a, double b)
{
    return std::fabs(a - b) <= 1e-9 * qMax(1.0, qMax(std::fabs(a), std::fabs(b)));
}

QJsonArray events133(const QJsonObject &rec)
{
    return rec.value(QStringLiteral("events")).toArray();
}

int countType133(const QJsonObject &rec, const QString &type)
{
    int n = 0;
    for (const QJsonValue &v : events133(rec))
        if (v.toObject().value(QStringLiteral("type")).toString() == type)
            ++n;
    return n;
}

//! TORIGRAPH_SUITE133_KEEP_DIR=<dir> keeps the recordings (for checking them by hand or
//! replaying them in the real application).
void keep133(const QJsonObject &rec, const QString &fileName)
{
    const QString dir = qEnvironmentVariable("TORIGRAPH_SUITE133_KEEP_DIR");
    if (!dir.isEmpty() && !rec.isEmpty())
        GuiEventRecorder::saveToFile(rec, QDir(dir).filePath(fileName));
}

GuiReplayOptions fast133()
{
    GuiReplayOptions o;
    o.speed = 0.0;
    o.settleMs = 30;
    o.timeoutMs = 30000;
    return o;
}

} // namespace

int runSuite133GuiRecordReplay(ApplicationWindow * /*mw*/)
{
    std::cout << "[INFO] Running Suite 133: GUI operation recording and replay...\n";
    g133Failures = 0;
    NonInteractiveGuard133 niGuard;
    QTemporaryDir tmp;
    CHECK133(tmp.isValid(), ": no temporary directory");
    GuiEventRecorder *recorder = GuiEventRecorder::instance();

    // -------------------------------------------------------------------------
    // 133a: layer selection frame drag
    // -------------------------------------------------------------------------
    QJsonObject recA;
    QRect frameBeforeA, frameAfterA;
    QSize layerAfterA, layerBeforeA;
    {
        AppWinGuard133 w(new ApplicationWindow());
        MultiLayer *ml = makeGraph133(w, QStringLiteral("GG133"));
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK133(g != nullptr, "a: graph not created");
        if (g) {
            QWidget *layerCanvas = g->parentWidget();
            frameBeforeA = MultiLayer::layerFrameRect(g);
            const QSize layerBefore = g->size();
            layerBeforeA = layerBefore;
            CHECK133(recorder->start(w), "a: recording did not start");
            CHECK133(recorder->isRecording(), "a: recorder not recording");

            // Click in the layer's 5 px margin: the layer gets a selection frame.
            const QRect geo = g->geometry();
            QPoint local;
            QWidget *t = hit133(ml, layerCanvas->mapTo(ml, QPoint(geo.right() + 3, geo.center().y())),
                                &local);
            mouse133(t, QEvent::MouseButtonPress, local, Qt::LeftButton, Qt::LeftButton);
            mouse133(t, QEvent::MouseButtonRelease, local, Qt::LeftButton, Qt::NoButton);
            QApplication::processEvents();
            SelectionMoveResizer *sel = nullptr;
            for (SelectionMoveResizer *s : layerCanvas->findChildren<SelectionMoveResizer *>(
                         QString(), Qt::FindDirectChildrenOnly))
                if (s && !s->isHidden() && s->contains(g))
                    sel = s;
            CHECK133(sel != nullptr, "a: clicking the layer margin did not select the layer");

            // Drag the bottom-right handle of the frame.
            const QRect fg = g->frameGeometry();
            const QPoint handle = layerCanvas->mapTo(ml, fg.bottomRight() - QPoint(3, 3));
            QPoint hl;
            QWidget *ht = hit133(ml, handle, &hl);
            CHECK133(qobject_cast<SelectionMoveResizer *>(ht) != nullptr,
                     "a: the handle is not on the selection frame (hit "
                             << ht->metaObject()->className() << ")");
            mouse133(ht, QEvent::MouseButtonPress, hl, Qt::LeftButton, Qt::LeftButton);
            for (int i = 1; i <= 4; ++i)
                mouse133(ht, QEvent::MouseMove, hl + QPoint(10 * i, 8 * i), Qt::NoButton,
                         Qt::LeftButton);
            mouse133(ht, QEvent::MouseButtonRelease, hl + QPoint(40, 32), Qt::LeftButton,
                     Qt::NoButton);
            QApplication::processEvents();
            recA = recorder->stop();
            CHECK133(!recorder->isRecording(), "a: recorder still running after stop()");
            frameAfterA = MultiLayer::layerFrameRect(g);
            layerAfterA = g->size();
            CHECK133(layerAfterA != layerBefore,
                     "a: dragging the frame handle did not resize the layer");
            CHECK133(frameAfterA.size() != frameBeforeA.size(),
                     "a: dragging the frame handle did not change the plot frame size");

            // Recording contents
            const QJsonArray ev = events133(recA);
            CHECK133(recA.value(QStringLiteral("format")).toString()
                             == QLatin1String("torigraph-gui-recording"),
                     "a: recording has no format tag");
            CHECK133(countType133(recA, QStringLiteral("press")) == 2
                             && countType133(recA, QStringLiteral("release")) == 2,
                     "a: expected 2 presses and 2 releases, got "
                             << countType133(recA, QStringLiteral("press")) << "/"
                             << countType133(recA, QStringLiteral("release")));
            const int moves = countType133(recA, QStringLiteral("move"));
            CHECK133(moves >= 1 && moves < 4,
                     "a: drag moves were not thinned (" << moves << " of 4 recorded)");
            bool lastMoveOk = false;
            for (int i = ev.size() - 1; i >= 0; --i) {
                const QJsonObject e = ev.at(i).toObject();
                if (e.value(QStringLiteral("type")).toString() == QLatin1String("move")) {
                    const QJsonArray p = e.value(QStringLiteral("pos")).toArray();
                    lastMoveOk = p.size() == 2 && int(p.at(0).toDouble()) == hl.x() + 40
                            && int(p.at(1).toDouble()) == hl.y() + 32;
                    break;
                }
            }
            CHECK133(lastMoveOk, "a: the last drag move before the release was not kept");
            bool selTarget = false, windowAnchor = true, graphInfo = false;
            for (const QJsonValue &v : ev) {
                const QJsonObject e = v.toObject();
                const QJsonObject tg = e.value(QStringLiteral("target")).toObject();
                if (tg.value(QStringLiteral("class")).toString()
                    == QLatin1String("SelectionMoveResizer"))
                    selTarget = true;
                if (tg.value(QStringLiteral("anchor")).toString() != QLatin1String("window")
                    || tg.value(QStringLiteral("window")).toString() != ml->name())
                    windowAnchor = false;
                const QJsonObject gf = e.value(QStringLiteral("graph")).toObject();
                if (gf.value(QStringLiteral("layer")).toInt(-1) == 0
                    && gf.value(QStringLiteral("canvas_frac")).toArray().size() == 2)
                    graphInfo = true;
            }
            CHECK133(selTarget, "a: no event aimed at the selection frame");
            CHECK133(windowAnchor, "a: events are not anchored to the graph window by name");
            CHECK133(graphInfo, "a: no layer / canvas fraction recorded for graph events");

            // Round trip through a file.
            const QString path = tmp.filePath(QStringLiteral("rec133a.json"));
            QString err;
            CHECK133(GuiEventRecorder::saveToFile(recA, path, &err), "a: save failed: "
                                                                             << err.toStdString());
            const QJsonObject loaded = GuiEventRecorder::loadFromFile(path, &err);
            CHECK133(loaded == recA, "a: the recording changed in the file round trip: "
                                             << err.toStdString());
            recA = loaded;
            keep133(recA, QStringLiteral("suite133_layer_frame_drag.json"));
        }
    }
    // Replay in a fresh main window with the same project.
    if (!recA.isEmpty()) {
        AppWinGuard133 w(new ApplicationWindow());
        MultiLayer *ml = makeGraph133(w, QStringLiteral("GG133"));
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK133(g != nullptr, "a: replay graph not created");
        if (g) {
            CHECK133(MultiLayer::layerFrameRect(g) == frameBeforeA,
                     "a: the replay window does not start from the same frame");
            GuiReplayOptions opt = fast133();
            opt.screenshotPath = tmp.filePath(QStringLiteral("shots/replay133a.png"));
            opt.screenshotTarget = ml->name();
            const GuiReplayResult res = GuiEventRecorder::replay(w, recA, opt);
            CHECK133(res.ok, "a: replay failed: " << res.error.toStdString());
            CHECK133(res.played == res.total && res.total == events133(recA).size(),
                     "a: replay delivered " << res.played << " of " << res.total << " events");
            QApplication::processEvents();
            CHECK133(g->size() == layerAfterA,
                     "a: replayed drag left the layer at " << g->width() << "x" << g->height()
                                                           << " (recorded " << layerAfterA.width()
                                                           << "x" << layerAfterA.height() << ")");
            CHECK133(MultiLayer::layerFrameRect(g).size() == frameAfterA.size(),
                     "a: replayed drag did not reproduce the plot frame size");
            // Final screenshot
            CHECK133(!res.screenshotPath.isEmpty() && QFileInfo::exists(res.screenshotPath),
                     "a: no screenshot written");
            const QImage shot(res.screenshotPath);
            CHECK133(!shot.isNull() && shot.size() == ml->size(),
                     "a: screenshot is not a PNG of the graph window ("
                             << shot.width() << "x" << shot.height() << ")");
            CHECK133(res.toJson().value(QStringLiteral("screenshot")).toString()
                             == res.screenshotPath,
                     "a: result JSON lacks the screenshot path");
        }
    }

    // -------------------------------------------------------------------------
    // 133f: the same drag on a larger plot frame (positions relative to the layer)
    // -------------------------------------------------------------------------
    if (!recA.isEmpty()) {
        AppWinGuard133 w(new ApplicationWindow());
        MultiLayer *ml = makeGraph133(w, QStringLiteral("GG133"));
        Graph *g = ml ? ml->activeGraph() : nullptr;
        if (g) {
            MultiLayer::setLayerFrameRect(g, MultiLayer::layerFrameRect(g).adjusted(0, 0, 60, 60));
            QApplication::processEvents();
            const QSize s0 = g->size();
            CHECK133(s0 != layerBeforeA, "f: enlarging the plot frame did not change the layer");
            const GuiReplayResult res = GuiEventRecorder::replay(w, recA, fast133());
            CHECK133(res.ok, "f: replay failed: " << res.error.toStdString());
            QApplication::processEvents();
            const QSize grow = g->size() - s0;
            const QSize want = layerAfterA - layerBeforeA;
            CHECK133(std::abs(grow.width() - want.width()) <= 1
                             && std::abs(grow.height() - want.height()) <= 1,
                     "f: on a larger frame the replayed drag grew the layer by "
                             << grow.width() << "x" << grow.height() << " px (recorded "
                             << want.width() << "x" << want.height() << ")");
        }
    }

    // -------------------------------------------------------------------------
    // 133b: Alt + wheel on the x axis changes the axis range
    // -------------------------------------------------------------------------
    QJsonObject recB;
    double loB = 0.0, hiB = 0.0, lo0B = 0.0, hi0B = 0.0;
    {
        AppWinGuard133 w(new ApplicationWindow());
        MultiLayer *ml = makeGraph133(w, QStringLiteral("GG133"));
        Graph *g = ml ? ml->activeGraph() : nullptr;
        CHECK133(g && g->scalePicker, "b: graph not created");
        if (g && g->scalePicker) {
            QwtScaleWidget *xw = g->plotWidget()->axisWidget(QwtPlot::xBottom);
            lo0B = xLo133(g);
            hi0B = xHi133(g);
            const QPoint at = xw->mapTo(ml, g->scalePicker->scaleRect(xw).center());
            QPoint local;
            QWidget *t = hit133(ml, at, &local);
            recorder->start(w);
            QWheelEvent we(QPointF(local), QPointF(t->mapToGlobal(local)), QPoint(),
                           QPoint(0, 120), Qt::NoButton, Qt::AltModifier, Qt::NoScrollPhase,
                           false);
            GuiEventRecorder::deliverAsUser(t, &we);
            QApplication::processEvents();
            recB = recorder->stop();
            loB = xLo133(g);
            hiB = xHi133(g);
            CHECK133(!near133(loB, lo0B) || !near133(hiB, hi0B),
                     "b: Alt + wheel on the x axis did not change the range");
            CHECK133(countType133(recB, QStringLiteral("wheel")) == 1,
                     "b: expected one wheel event, got " << countType133(recB, QStringLiteral("wheel")));
            const QJsonObject e = events133(recB).at(0).toObject();
            CHECK133(e.value(QStringLiteral("mods")).toArray().contains(QStringLiteral("alt")),
                     "b: the Alt modifier was not recorded");
            g->scalePicker->flushPendingWheelUndo();
            keep133(recB, QStringLiteral("suite133_alt_wheel_x_axis.json"));
        }
    }
    if (!recB.isEmpty()) {
        AppWinGuard133 w(new ApplicationWindow());
        MultiLayer *ml = makeGraph133(w, QStringLiteral("GG133"));
        Graph *g = ml ? ml->activeGraph() : nullptr;
        if (g) {
            CHECK133(near133(xLo133(g), lo0B) && near133(xHi133(g), hi0B),
                     "b: the replay window does not start from the same range");
            GuiReplayOptions opt = fast133();
            opt.screenshotPath = tmp.filePath(QStringLiteral("replay133b.png"));
            const GuiReplayResult res = GuiEventRecorder::replay(w, recB, opt);
            CHECK133(res.ok, "b: replay failed: " << res.error.toStdString());
            CHECK133(near133(xLo133(g), loB) && near133(xHi133(g), hiB),
                     "b: replayed Alt + wheel gave x = [" << xLo133(g) << ", " << xHi133(g)
                                                         << "], recorded [" << loB << ", "
                                                         << hiB << "]");
            const QImage shot(res.screenshotPath);
            CHECK133(!shot.isNull() && shot.size() == w->size(),
                     "b: main-window screenshot missing or wrong size");
            if (g->scalePicker)
                g->scalePicker->flushPendingWheelUndo();
        }
    }

    // -------------------------------------------------------------------------
    // 133c: double-click on the axis title opens the in-place editor
    // -------------------------------------------------------------------------
    QJsonObject recC;
    {
        AppWinGuard133 w(new ApplicationWindow());
        MultiLayer *ml = makeGraph133(w, QStringLiteral("GG133"));
        Graph *g = ml ? ml->activeGraph() : nullptr;
        if (g && g->scalePicker) {
            QwtScaleWidget *xw = g->plotWidget()->axisWidget(QwtPlot::xBottom);
            const QRect tr = g->scalePicker->titleRect(xw);
            CHECK133(tr.isValid() && !tr.isEmpty(), "c: the axis title has no area");
            QPoint local;
            QWidget *t = hit133(ml, xw->mapTo(ml, tr.center()), &local);
            recorder->start(w);
            mouse133(t, QEvent::MouseButtonPress, local, Qt::LeftButton, Qt::LeftButton);
            mouse133(t, QEvent::MouseButtonRelease, local, Qt::LeftButton, Qt::NoButton);
            mouse133(t, QEvent::MouseButtonDblClick, local, Qt::LeftButton, Qt::LeftButton);
            mouse133(t, QEvent::MouseButtonRelease, local, Qt::LeftButton, Qt::NoButton);
            QApplication::processEvents();
            recC = recorder->stop();
            CHECK133(CanvasInlineTextEditor::activeEditor() != nullptr,
                     "c: double-clicking the axis title did not open the editor");
            CHECK133(countType133(recC, QStringLiteral("dblclick")) == 1,
                     "c: the double-click was not recorded");
            keep133(recC, QStringLiteral("suite133_axis_title_dblclick.json"));
            CanvasInlineTextEditor::cancelActiveForMultiLayer(ml);
            QApplication::processEvents();
        }
    }
    if (!recC.isEmpty()) {
        AppWinGuard133 w(new ApplicationWindow());
        MultiLayer *ml = makeGraph133(w, QStringLiteral("GG133"));
        Graph *g = ml ? ml->activeGraph() : nullptr;
        if (g) {
            CHECK133(CanvasInlineTextEditor::activeEditor() == nullptr,
                     "c: an editor is already open before the replay");
            const GuiReplayResult res = GuiEventRecorder::replay(w, recC, fast133());
            CHECK133(res.ok, "c: replay failed: " << res.error.toStdString());
            CanvasInlineTextEditor *ed = CanvasInlineTextEditor::activeEditor();
            CHECK133(ed != nullptr && ed->isVisible(),
                     "c: replayed double-click did not open the in-place title editor");
            CanvasInlineTextEditor::cancelActiveForMultiLayer(ml);
            QApplication::processEvents();
        }
    }

    // -------------------------------------------------------------------------
    // 133d: key input, password fields, top-level dialog targets
    // -------------------------------------------------------------------------
    {
        AppWinGuard133 w(new ApplicationWindow());
        auto makeDialog = [&](QLineEdit **plain, QLineEdit **secret) {
            auto *dlg = new QDialog(w);
            dlg->setObjectName(QStringLiteral("Dlg133"));
            auto *lay = new QVBoxLayout(dlg);
            *plain = new QLineEdit(dlg);
            (*plain)->setObjectName(QStringLiteral("plain133"));
            *secret = new QLineEdit(dlg);
            (*secret)->setObjectName(QStringLiteral("secret133"));
            (*secret)->setEchoMode(QLineEdit::Password);
            lay->addWidget(*plain);
            lay->addWidget(*secret);
            dlg->resize(300, 120);
            dlg->show();
            QApplication::processEvents();
            return dlg;
        };
        QLineEdit *plain = nullptr, *secret = nullptr;
        QDialog *dlg = makeDialog(&plain, &secret);
        recorder->start(w);
        mouse133(plain, QEvent::MouseButtonPress, plain->rect().center(), Qt::LeftButton,
                 Qt::LeftButton);
        mouse133(plain, QEvent::MouseButtonRelease, plain->rect().center(), Qt::LeftButton,
                 Qt::NoButton);
        key133(plain, Qt::Key_A, QStringLiteral("a"));
        key133(plain, Qt::Key_B, QStringLiteral("b"));
        key133(secret, Qt::Key_X, QStringLiteral("x"));
        key133(secret, Qt::Key_Y, QStringLiteral("y"));
        const QJsonObject recD = recorder->stop();
        CHECK133(plain->text() == QLatin1String("ab") && secret->text() == QLatin1String("xy"),
                 "d: the simulated typing did not reach the fields");
        CHECK133(countType133(recD, QStringLiteral("key_press")) == 2
                         && countType133(recD, QStringLiteral("key_release")) == 2,
                 "d: expected 2 key presses / releases (plain field only), got "
                         << countType133(recD, QStringLiteral("key_press")) << "/"
                         << countType133(recD, QStringLiteral("key_release")));
        CHECK133(recD.value(QStringLiteral("skipped_password_keys")).toInt() == 2,
                 "d: password keys were not counted as skipped");
        bool leaked = false;
        for (const QJsonValue &v : events133(recD)) {
            const QJsonObject e = v.toObject();
            if (e.value(QStringLiteral("text")).toString() == QLatin1String("x")
                || e.value(QStringLiteral("text")).toString() == QLatin1String("y")
                || e.value(QStringLiteral("target")).toObject().value(QStringLiteral("name"))
                                .toString()
                        == QLatin1String("secret133"))
                leaked = true;
        }
        CHECK133(!leaked, "d: a key typed into the password field was recorded");
        const QJsonObject k0 = events133(recD).at(2).toObject();
        CHECK133(k0.value(QStringLiteral("target")).toObject().value(QStringLiteral("anchor"))
                                 .toString()
                         == QLatin1String("top_level")
                         && k0.value(QStringLiteral("target")).toObject()
                                         .value(QStringLiteral("top_name"))
                                         .toString()
                                 == QLatin1String("Dlg133"),
                 "d: the dialog field is not anchored to its top-level dialog");

        // Replay into a new dialog of the same kind.
        delete dlg;
        QApplication::processEvents();
        dlg = makeDialog(&plain, &secret);
        const GuiReplayResult res = GuiEventRecorder::replay(w, recD, fast133());
        CHECK133(res.ok, "d: replay failed: " << res.error.toStdString());
        CHECK133(plain->text() == QLatin1String("ab"),
                 "d: replayed typing gave '" << plain->text().toStdString() << "'");
        CHECK133(secret->text().isEmpty(), "d: the replay typed into the password field");
        delete dlg;
        QApplication::processEvents();
    }

    // -------------------------------------------------------------------------
    // 133e: unknown widgets stop the replay with a readable error
    // -------------------------------------------------------------------------
    if (!recA.isEmpty()) {
        AppWinGuard133 w(new ApplicationWindow());
        MultiLayer *ml = makeGraph133(w, QStringLiteral("GG133"));
        if (ml) {
            // (1) the project window does not exist
            QJsonObject bad = recA;
            QJsonArray ev = events133(bad);
            QJsonObject e0 = ev.at(0).toObject();
            QJsonObject t0 = e0.value(QStringLiteral("target")).toObject();
            t0[QStringLiteral("window")] = QStringLiteral("NoSuchGraph133");
            e0[QStringLiteral("target")] = t0;
            ev[0] = e0;
            bad[QStringLiteral("events")] = ev;
            GuiReplayResult res = GuiEventRecorder::replay(w, bad, fast133());
            CHECK133(!res.ok && res.failedIndex == 0 && res.played == 0,
                     "e: replay with a missing window did not stop at event 0 (ok=" << res.ok
                             << ", index " << res.failedIndex << ", played " << res.played << ")");
            CHECK133(res.error.contains(QStringLiteral("NoSuchGraph133"))
                             && res.error.contains(QStringLiteral("does not exist"))
                             && res.error.contains(ml->name()),
                     "e: unclear error for a missing window: " << res.error.toStdString());

            // (2) a widget step below the window does not exist (third event)
            bad = recA;
            ev = events133(bad);
            QJsonObject e2 = ev.at(2).toObject();
            QJsonObject t2 = e2.value(QStringLiteral("target")).toObject();
            QJsonArray path = t2.value(QStringLiteral("path")).toArray();
            CHECK133(!path.isEmpty(), "e: recorded target has no widget path");
            if (!path.isEmpty()) {
                QJsonObject last = path.last().toObject();
                last[QStringLiteral("class")] = QStringLiteral("NoSuchWidget133");
                path[path.size() - 1] = last;
                t2[QStringLiteral("path")] = path;
                e2[QStringLiteral("target")] = t2;
                ev[2] = e2;
                bad[QStringLiteral("events")] = ev;
                res = GuiEventRecorder::replay(w, bad, fast133());
                CHECK133(!res.ok && res.failedIndex == 2 && res.played == 2,
                         "e: replay did not stop at the broken event 2 (index "
                                 << res.failedIndex << ", played " << res.played << ")");
                CHECK133(res.error.contains(QStringLiteral("NoSuchWidget133"))
                                 && res.error.contains(QStringLiteral("Widget not found")),
                         "e: unclear error for a missing child widget: "
                                 << res.error.toStdString());
                const QJsonObject rj = res.toJson();
                CHECK133(rj.value(QStringLiteral("failed_index")).toInt() == 2
                                 && !rj.value(QStringLiteral("failed_target")).toObject().isEmpty(),
                         "e: result JSON lacks the failed event");
            }

            // (3) not a recording at all
            res = GuiEventRecorder::replay(w, QJsonObject(), fast133());
            CHECK133(!res.ok && !res.error.isEmpty(), "e: an empty object was accepted");
        }
    }

    CHECK133(!recorder->isRecording(), ": recorder left running");
    if (g133Failures == 0)
        std::cout << "[PASS] Suite 133: GUI operation recording and replay\n";
    else
        std::cerr << "[FAIL] Suite 133: " << g133Failures << " failure(s)\n";
    return g133Failures == 0 ? 0 : 1;
}
