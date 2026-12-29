/***************************************************************************
    File                 : GuiEventRecorder.cpp
    Project              : ToriGraph (SciDAVis)
    --------------------------------------------------------------------
    Description          : Record / replay of real mouse and keyboard operations
 ***************************************************************************/
#include "GuiEventRecorder.h"

#include "ApplicationWindow.h"
#include "Graph.h"
#include "MultiLayer.h"
#include "MyWidget.h"
#include "Plot.h"
#include "SafeModalDialog.h"

#include <qwt_plot_canvas.h>

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDateTime>
#include <QDialog>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPixmap>
#include <QPointer>
#include <QScreen>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTimer>
#include <QWheelEvent>

#include <cmath>

// QEvent grants this class access to its "spontaneous" flag (QtTest uses the same class to
// make synthesized events look like events from the window system).
class QSpontaneKeyEvent
{
public:
    static inline void setSpontaneous(QEvent *ev) { ev->spont = 1; }
};

// Exported by QtGui (QtTest's key clicks use it): offers a key press to the shortcut map the
// way a real key press is, before the widget sees it. True if a shortcut took the key.
Q_GUI_EXPORT bool qt_sendShortcutOverrideEvent(QObject *o, ulong timestamp, int k,
                                               Qt::KeyboardModifiers mods,
                                               const QString &text, bool autorep,
                                               ushort count);

namespace {

int s_replay_depth = 0;

//! QGuiApplication::keyboardModifiers() follows real input only. Code that asks it during a
//! drag (Shift = keep aspect ratio, ...) must see the replayed modifiers: the shortcut-override
//! entry point records them, and a bare modifier key matches no shortcut.
void syncKeyboardModifierState(QObject *receiver, Qt::KeyboardModifiers mods)
{
    if (!receiver || QGuiApplication::keyboardModifiers() == mods)
        return;
    qt_sendShortcutOverrideEvent(receiver, 0, Qt::Key_Shift, mods, QString(), false, 1);
}
const char *const kFormatName = "torigraph-gui-recording";

// ---------------------------------------------------------------------------------------------
// Small JSON helpers
// ---------------------------------------------------------------------------------------------
QJsonArray pointJson(const QPointF &p)
{
    return QJsonArray { std::round(p.x() * 100.0) / 100.0, std::round(p.y() * 100.0) / 100.0 };
}

QJsonArray fracJson(double x, double y)
{
    return QJsonArray { std::round(x * 1e5) / 1e5, std::round(y * 1e5) / 1e5 };
}

bool jsonPoint(const QJsonValue &v, QPointF *out)
{
    const QJsonArray a = v.toArray();
    if (a.size() != 2 || !a.at(0).isDouble() || !a.at(1).isDouble())
        return false;
    *out = QPointF(a.at(0).toDouble(), a.at(1).toDouble());
    return true;
}

QJsonArray buttonsJson(Qt::MouseButtons b)
{
    QJsonArray a;
    if (b & Qt::LeftButton)
        a.append(QStringLiteral("left"));
    if (b & Qt::RightButton)
        a.append(QStringLiteral("right"));
    if (b & Qt::MiddleButton)
        a.append(QStringLiteral("middle"));
    if (b & Qt::BackButton)
        a.append(QStringLiteral("back"));
    if (b & Qt::ForwardButton)
        a.append(QStringLiteral("forward"));
    return a;
}

Qt::MouseButton buttonFromName(const QString &s)
{
    if (s == QLatin1String("left"))
        return Qt::LeftButton;
    if (s == QLatin1String("right"))
        return Qt::RightButton;
    if (s == QLatin1String("middle"))
        return Qt::MiddleButton;
    if (s == QLatin1String("back"))
        return Qt::BackButton;
    if (s == QLatin1String("forward"))
        return Qt::ForwardButton;
    return Qt::NoButton;
}

QString buttonName(Qt::MouseButton b)
{
    const QJsonArray a = buttonsJson(Qt::MouseButtons(b));
    return a.isEmpty() ? QString() : a.at(0).toString();
}

Qt::MouseButtons buttonsFromJson(const QJsonValue &v)
{
    Qt::MouseButtons out = Qt::NoButton;
    for (const QJsonValue &b : v.toArray())
        out |= buttonFromName(b.toString());
    return out;
}

QJsonArray modsJson(Qt::KeyboardModifiers m)
{
    QJsonArray a;
    if (m & Qt::ShiftModifier)
        a.append(QStringLiteral("shift"));
    if (m & Qt::ControlModifier)
        a.append(QStringLiteral("ctrl"));
    if (m & Qt::AltModifier)
        a.append(QStringLiteral("alt"));
    if (m & Qt::MetaModifier)
        a.append(QStringLiteral("meta"));
    if (m & Qt::KeypadModifier)
        a.append(QStringLiteral("keypad"));
    return a;
}

Qt::KeyboardModifiers modsFromJson(const QJsonValue &v)
{
    Qt::KeyboardModifiers out = Qt::NoModifier;
    for (const QJsonValue &x : v.toArray()) {
        const QString s = x.toString();
        if (s == QLatin1String("shift"))
            out |= Qt::ShiftModifier;
        else if (s == QLatin1String("ctrl"))
            out |= Qt::ControlModifier;
        else if (s == QLatin1String("alt"))
            out |= Qt::AltModifier;
        else if (s == QLatin1String("meta"))
            out |= Qt::MetaModifier;
        else if (s == QLatin1String("keypad"))
            out |= Qt::KeypadModifier;
    }
    return out;
}

QString typeName(QEvent::Type t)
{
    switch (t) {
    case QEvent::MouseButtonPress:
        return QStringLiteral("press");
    case QEvent::MouseButtonRelease:
        return QStringLiteral("release");
    case QEvent::MouseButtonDblClick:
        return QStringLiteral("dblclick");
    case QEvent::MouseMove:
        return QStringLiteral("move");
    case QEvent::Wheel:
        return QStringLiteral("wheel");
    case QEvent::KeyPress:
        return QStringLiteral("key_press");
    case QEvent::KeyRelease:
        return QStringLiteral("key_release");
    case QEvent::ContextMenu:
        return QStringLiteral("context_menu");
    default:
        return QString();
    }
}

QString className(const QObject *o)
{
    return QString::fromLatin1(o->metaObject()->className());
}

bool isPasswordWidget(const QWidget *w)
{
    if (const auto *le = qobject_cast<const QLineEdit *>(w))
        return le->echoMode() != QLineEdit::Normal;
    return w && (w->inputMethodHints() & Qt::ImhHiddenText);
}

//! Direct non-window widget children of \a parent with the given class and object name.
QList<QWidget *> matchingChildren(const QWidget *parent, const QString &cls, const QString &name)
{
    QList<QWidget *> out;
    for (QObject *o : parent->children()) {
        if (!o->isWidgetType())
            continue;
        auto *cw = static_cast<QWidget *>(o);
        if (cw->isWindow())
            continue;
        if (className(cw) == cls && cw->objectName() == name)
            out.append(cw);
    }
    return out;
}

MultiLayer *multiLayerAncestor(QWidget *w, Graph **graphOut = nullptr)
{
    Graph *g = nullptr;
    for (QWidget *p = w; p; p = p->parentWidget()) {
        if (!g)
            g = qobject_cast<Graph *>(p);
        if (auto *ml = qobject_cast<MultiLayer *>(p)) {
            if (graphOut)
                *graphOut = g;
            return ml;
        }
        if (p->isWindow())
            break;
    }
    return nullptr;
}

//! Layer index and position as a fraction of the layer's plot canvas (graph windows only).
QJsonObject graphFields(QWidget *w, const QPoint &global)
{
    Graph *g = nullptr;
    MultiLayer *ml = multiLayerAncestor(w, &g);
    if (!ml)
        return QJsonObject();
    const QList<Graph *> layers = ml->layersList();
    if (!g) {
        for (int i = layers.size() - 1; i >= 0; --i) {
            Graph *c = layers.at(i);
            if (c && c->isVisible() && c->rect().contains(c->mapFromGlobal(global))) {
                g = c;
                break;
            }
        }
    }
    if (!g)
        g = ml->activeGraph();
    if (!g || !g->plotWidget() || !g->plotWidget()->canvas())
        return QJsonObject();
    QWidget *canvas = g->plotWidget()->canvas();
    if (canvas->width() <= 0 || canvas->height() <= 0)
        return QJsonObject();
    const QPoint cp = canvas->mapFromGlobal(global);
    QJsonObject o;
    o[QStringLiteral("window")] = ml->name();
    o[QStringLiteral("layer")] = layers.indexOf(g);
    o[QStringLiteral("canvas_frac")] =
            fracJson(double(cp.x()) / canvas->width(), double(cp.y()) / canvas->height());
    o[QStringLiteral("canvas_size")] = QJsonArray { canvas->width(), canvas->height() };
    // Outside the plot area (axes, titles, the layer's margin, the frame handles) the
    // position is also kept relative to the layer widget.
    o[QStringLiteral("layer_pos")] = pointJson(QPointF(g->mapFromGlobal(global)));
    o[QStringLiteral("layer_size")] = QJsonArray { g->width(), g->height() };
    return o;
}

QString describeAnchor(const QJsonObject &t)
{
    const QString anchor = t.value(QStringLiteral("anchor")).toString();
    if (anchor == QLatin1String("window"))
        return QStringLiteral("window '%1'").arg(t.value(QStringLiteral("window")).toString());
    if (anchor == QLatin1String("top_level")) {
        const QString n = t.value(QStringLiteral("top_name")).toString();
        return QStringLiteral("top-level %1%2")
                .arg(t.value(QStringLiteral("top_class")).toString(),
                     n.isEmpty() ? QString() : QStringLiteral(" '%1'").arg(n));
    }
    return QStringLiteral("main window");
}

QString stepText(const QJsonObject &s)
{
    const QString name = s.value(QStringLiteral("name")).toString();
    return QStringLiteral("%1%2[%3]")
            .arg(s.value(QStringLiteral("class")).toString(),
                 name.isEmpty() ? QString() : QStringLiteral("#") + name)
            .arg(s.value(QStringLiteral("index")).toInt());
}

// Screenshot helper moved to GuiEventRecorder::grabScreenshot below.

// ---------------------------------------------------------------------------------------------
// Replay runner: one timer step per event. The next step is armed before an event is
// delivered, so an event that opens a menu or modal dialog (nested event loop) does not stop
// the replay: the following events reach the menu / dialog from inside its loop.
// ---------------------------------------------------------------------------------------------
class ReplayRunner
{
public:
    ReplayRunner(ApplicationWindow *app, const QJsonArray &events, const GuiReplayOptions &opt)
        : d_app(app), d_events(events), d_opt(opt)
    {
        d_res.total = events.size();
        d_step.setSingleShot(true);
        d_timeout.setSingleShot(true);
        QObject::connect(&d_step, &QTimer::timeout, [this]() { step(); });
        QObject::connect(&d_timeout, &QTimer::timeout, [this]() {
            finish(false,
                   QStringLiteral("Replay timed out after %1 ms (at event %2 of %3).")
                           .arg(d_opt.timeoutMs)
                           .arg(qMax(0, d_next - 1))
                           .arg(d_events.size()),
                   qMax(0, d_next - 1), QJsonObject());
        });
    }

    GuiReplayResult run()
    {
        d_clock.start();
        d_step.start(0);
        if (d_opt.timeoutMs > 0)
            d_timeout.start(d_opt.timeoutMs);
        d_loop.exec(QEventLoop::AllEvents);
        d_res.elapsedMs = d_clock.elapsed();
        return d_res;
    }

private:
    int gapMs(int from, int to) const
    {
        if (d_opt.speed <= 0.0)
            return 0;
        const double t0 = d_events.at(from).toObject().value(QStringLiteral("t")).toDouble();
        const double t1 = d_events.at(to).toObject().value(QStringLiteral("t")).toDouble();
        const double gap = qMax(0.0, (t1 - t0) / d_opt.speed);
        return int(qMin(gap, double(qMax(0, d_opt.maxGapMs))));
    }

    QPointF replayPos(QWidget *t, const QJsonObject &ev) const
    {
        QPointF pos;
        jsonPoint(ev.value(QStringLiteral("pos")), &pos);
        QPointF recSize;
        const bool hasSize = jsonPoint(ev.value(QStringLiteral("size")), &recSize);
        const bool sameSize = hasSize && int(recSize.x()) == t->width()
                && int(recSize.y()) == t->height();
        const QString mode = d_opt.coords;
        if (mode != QLatin1String("pixel")) {
            // Graph windows: always relative to the layer (the same pixels when the layout is
            // unchanged, the same place on the figure when it is not).
            bool done = false;
            const QJsonObject gf = ev.value(QStringLiteral("graph")).toObject();
            QPointF frac;
            Graph *g = nullptr;
            if (!gf.isEmpty()) {
                if (MultiLayer *ml = multiLayerAncestor(t))
                    g = ml->layersList().value(gf.value(QStringLiteral("layer")).toInt(-1));
            }
            const bool inCanvas = jsonPoint(gf.value(QStringLiteral("canvas_frac")), &frac)
                    && frac.x() >= 0.0 && frac.x() <= 1.0 && frac.y() >= 0.0 && frac.y() <= 1.0;
            if (g && inCanvas && g->plotWidget() && g->plotWidget()->canvas()) {
                // Inside the plot area: the same place relative to the data frame.
                QWidget *canvas = g->plotWidget()->canvas();
                const QPoint cp(qRound(frac.x() * canvas->width()),
                                qRound(frac.y() * canvas->height()));
                pos = QPointF(t->mapFromGlobal(canvas->mapToGlobal(cp)));
                done = true;
            }
            QPointF lp, ls;
            if (!done && g && jsonPoint(gf.value(QStringLiteral("layer_pos")), &lp)
                && jsonPoint(gf.value(QStringLiteral("layer_size")), &ls)) {
                // Near or beyond an edge of the layer the distance to that edge is kept (frame
                // handles, the selection margin, axis titles); elsewhere the fraction.
                auto mapAxis = [](double p, double recLen, int curLen) {
                    const double edge = 12.0;
                    if (p < edge || recLen <= 2 * edge)
                        return p;
                    if (p > recLen - edge)
                        return curLen - (recLen - p);
                    return p * curLen / recLen;
                };
                const QPoint gp(qRound(mapAxis(lp.x(), ls.x(), g->width())),
                                qRound(mapAxis(lp.y(), ls.y(), g->height())));
                pos = QPointF(t->mapFromGlobal(g->mapToGlobal(gp)));
                done = true;
            }
            QPointF rel;
            if (!done && !(mode == QLatin1String("auto") && sameSize)
                && jsonPoint(ev.value(QStringLiteral("rel")), &rel))
                pos = QPointF(rel.x() * t->width(), rel.y() * t->height());
        }
        if (auto *menu = qobject_cast<QMenu *>(t)) {
            const QString actName = ev.value(QStringLiteral("menu_action_name")).toString();
            const QString actText = ev.value(QStringLiteral("menu_action")).toString();
            auto stripAmp = [](QString s) {
                s.replace(QLatin1String("&&"), QLatin1String("\x1f"));
                s.remove(QLatin1Char('&'));
                s.replace(QLatin1Char('\x1f'), QLatin1Char('&'));
                return s.trimmed();
            };
            if (!actName.isEmpty() || !actText.isEmpty()) {
                QAction *matched = nullptr;
                if (!actName.isEmpty()) {
                    for (QAction *a : menu->actions()) {
                        if (a && a->isVisible() && a->objectName() == actName) {
                            matched = a;
                            break;
                        }
                    }
                }
                if (!matched && !actText.isEmpty()) {
                    for (QAction *a : menu->actions()) {
                        if (a && a->isVisible() && a->text() == actText) {
                            matched = a;
                            break;
                        }
                    }
                }
                if (!matched && !actText.isEmpty()) {
                    const QString cleanTarget = stripAmp(actText);
                    for (QAction *a : menu->actions()) {
                        if (a && a->isVisible() && stripAmp(a->text()) == cleanTarget) {
                            matched = a;
                            break;
                        }
                    }
                }
                if (matched) {
                    const QRect r = menu->actionGeometry(matched);
                    if (r.isValid())
                        pos = QPointF(r.center());
                }
            }
        }
        return pos;
    }

    bool deliver(QWidget *t, const QJsonObject &ev, QString *error)
    {
        const QString type = ev.value(QStringLiteral("type")).toString();
        const Qt::KeyboardModifiers mods = modsFromJson(ev.value(QStringLiteral("mods")));
        if (type != QLatin1String("key_press") && type != QLatin1String("key_release"))
            syncKeyboardModifierState(t, mods);
        if (type == QLatin1String("key_press") || type == QLatin1String("key_release")) {
            const int key = ev.value(QStringLiteral("key")).toInt();
            const QString text = ev.value(QStringLiteral("text")).toString();
            const bool autorep = ev.value(QStringLiteral("autorepeat")).toBool(false);
            const ushort count = ushort(qMax(1, ev.value(QStringLiteral("count")).toInt(1)));
            const bool press = type == QLatin1String("key_press");
            if (press && d_opt.shortcuts
                && qt_sendShortcutOverrideEvent(t, 0, key, mods, text, autorep, count))
                return true;
            QKeyEvent ke(press ? QEvent::KeyPress : QEvent::KeyRelease, key, mods, text, autorep,
                         count);
            GuiEventRecorder::deliverAsUser(t, &ke);
            return true;
        }

        const QPointF local = replayPos(t, ev);
        const QPoint global = t->mapToGlobal(local.toPoint());
        const QPointF windowPos = t->window() ? QPointF(t->window()->mapFromGlobal(global)) : local;
        if (type == QLatin1String("wheel")) {
            QPointF angle, pixel;
            jsonPoint(ev.value(QStringLiteral("angle")), &angle);
            jsonPoint(ev.value(QStringLiteral("pixel")), &pixel);
            QWheelEvent we(local, QPointF(global), pixel.toPoint(), angle.toPoint(),
                           buttonsFromJson(ev.value(QStringLiteral("buttons"))), mods,
                           Qt::ScrollPhase(ev.value(QStringLiteral("phase")).toInt(
                                   int(Qt::NoScrollPhase))),
                           ev.value(QStringLiteral("inverted")).toBool(false));
            GuiEventRecorder::deliverAsUser(t, &we);
            return true;
        }
        if (type == QLatin1String("context_menu")) {
            const auto reason = ev.value(QStringLiteral("reason")).toString()
                            == QLatin1String("keyboard")
                    ? QContextMenuEvent::Keyboard
                    : QContextMenuEvent::Mouse;
            QContextMenuEvent ce(reason, local.toPoint(), global, mods);
            GuiEventRecorder::deliverAsUser(t, &ce);
            return true;
        }
        QEvent::Type qt = QEvent::None;
        if (type == QLatin1String("press"))
            qt = QEvent::MouseButtonPress;
        else if (type == QLatin1String("release"))
            qt = QEvent::MouseButtonRelease;
        else if (type == QLatin1String("dblclick"))
            qt = QEvent::MouseButtonDblClick;
        else if (type == QLatin1String("move"))
            qt = QEvent::MouseMove;
        if (qt == QEvent::None) {
            *error = QStringLiteral("unknown event type '%1'").arg(type);
            return false;
        }
        QMouseEvent me(qt, local, windowPos, QPointF(global),
                       buttonFromName(ev.value(QStringLiteral("button")).toString()),
                       buttonsFromJson(ev.value(QStringLiteral("buttons"))), mods);
        GuiEventRecorder::deliverAsUser(t, &me);
        return true;
    }

    void step()
    {
        if (d_finished)
            return;
        if (d_next >= d_events.size()) {
            finish(true, QString(), -1, QJsonObject());
            return;
        }
        const int i = d_next++;
        const QJsonObject ev = d_events.at(i).toObject();
        const QJsonObject target = ev.value(QStringLiteral("target")).toObject();
        if (!d_app) {
            if (ApplicationWindow *activeAw = qobject_cast<ApplicationWindow *>(
                        QApplication::activeWindow())) {
                d_app = activeAw;
            } else {
                for (QWidget *tlw : QApplication::topLevelWidgets()) {
                    if (ApplicationWindow *aw = qobject_cast<ApplicationWindow *>(tlw)) {
                        if (aw->isVisible()) {
                            d_app = aw;
                            break;
                        }
                    }
                }
            }
        }
        QString err;
        QPointer<QWidget> t = GuiEventRecorder::resolveWidget(d_app.data(), target, &err);
        if (!t) {
            finish(false,
                   QStringLiteral("Event %1 of %2 ('%3' at t=%4 ms): %5")
                           .arg(i)
                           .arg(d_events.size())
                           .arg(ev.value(QStringLiteral("type")).toString())
                           .arg(ev.value(QStringLiteral("t")).toDouble())
                           .arg(err),
                   i, target);
            return;
        }
        d_step.start(d_next < d_events.size() ? gapMs(i, d_next) : qMax(0, d_opt.settleMs));
        d_res.played = qMax(d_res.played, i + 1);
        ++d_depth;
        const bool ok = deliver(t, ev, &err);
        --d_depth;
        if (!ok)
            finish(false, QStringLiteral("Event %1 of %2: %3").arg(i).arg(d_events.size()).arg(err),
                   i, target);
    }

    static ApplicationWindow *liveAppWindow(const QPointer<ApplicationWindow> &preferred)
    {
        if (preferred)
            return preferred.data();
        if (auto *activeAw = qobject_cast<ApplicationWindow *>(QApplication::activeWindow()))
            return activeAw;
        for (QWidget *tlw : QApplication::topLevelWidgets()) {
            if (auto *aw = qobject_cast<ApplicationWindow *>(tlw)) {
                if (aw->isVisible())
                    return aw;
            }
        }
        return nullptr;
    }

    void finish(bool ok, const QString &error, int index, const QJsonObject &target)
    {
        if (d_finished)
            return;
        d_finished = true;
        d_step.stop();
        d_timeout.stop();
        if (ApplicationWindow *modApp = liveAppWindow(d_app))
            syncKeyboardModifierState(modApp, Qt::NoModifier);
        d_res.ok = ok;
        d_res.error = error;
        if (!ok) {
            d_res.failedIndex = index;
            d_res.failedTarget = target;
            d_res.played = qMax(0, index);
        }
        QApplication::processEvents();
        if (!d_opt.screenshotPath.isEmpty()) {
            QString err;
            const QPixmap pix = GuiEventRecorder::grabScreenshot(
                    liveAppWindow(d_app), d_opt.screenshotTarget, &err);
            const QFileInfo fi(d_opt.screenshotPath);
            QDir().mkpath(fi.absolutePath());
            if (pix.isNull()) {
                if (d_res.ok) {
                    d_res.ok = false;
                    d_res.error = err.isEmpty() ? QStringLiteral("Screenshot failed.") : err;
                }
            } else if (!pix.save(fi.absoluteFilePath(), "PNG")) {
                if (d_res.ok) {
                    d_res.ok = false;
                    d_res.error = QStringLiteral("Could not write screenshot '%1'.")
                                          .arg(fi.absoluteFilePath());
                }
            } else {
                d_res.screenshotPath = fi.absoluteFilePath();
                d_res.screenshotSize = pix.size();
            }
        }
        // An event is still being delivered: it is blocked in a menu's / dialog's own event
        // loop. Close it so the replay can return.
        if (d_depth > 0) {
            for (int guard = 0; guard < 16; ++guard) {
                if (QWidget *popup = QApplication::activePopupWidget()) {
                    popup->close();
                    d_res.closedModal = true;
                    continue;
                }
                if (auto *mb = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                    QAbstractButton *closeBtn = mb->escapeButton();
                    if (!closeBtn)
                        closeBtn = mb->button(QMessageBox::Cancel);
                    if (!closeBtn)
                        closeBtn = mb->button(QMessageBox::No);
                    if (!closeBtn)
                        closeBtn = mb->button(QMessageBox::Close);
                    if (!closeBtn)
                        closeBtn = mb->button(QMessageBox::Abort);
                    if (!closeBtn) {
                        const QList<QAbstractButton *> btns = mb->buttons();
                        for (QAbstractButton *b : btns) {
                            const QMessageBox::ButtonRole role = mb->buttonRole(b);
                            if (role == QMessageBox::RejectRole || role == QMessageBox::NoRole) {
                                closeBtn = b;
                                break;
                            }
                        }
                        if (!closeBtn && btns.size() >= 2)
                            closeBtn = btns.last();
                    }
                    if (closeBtn) {
                        closeBtn->click();
                        d_res.closedModal = true;
                        continue;
                    }
                }
                if (auto *dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
                    dlg->reject();
                    d_res.closedModal = true;
                    continue;
                }
                break;
            }
        }
        d_loop.quit();
    }

    QPointer<ApplicationWindow> d_app;
    QJsonArray d_events;
    GuiReplayOptions d_opt;
    GuiReplayResult d_res;
    QTimer d_step;
    QTimer d_timeout;
    QEventLoop d_loop;
    QElapsedTimer d_clock;
    int d_next = 0;
    int d_depth = 0;
    bool d_finished = false;
};

struct ReplayDepthGuard
{
    ReplayDepthGuard() { ++s_replay_depth; }
    ~ReplayDepthGuard() { --s_replay_depth; }
};

} // namespace

// =============================================================================================
// GuiReplayResult
// =============================================================================================
QJsonObject GuiReplayResult::toJson() const
{
    QJsonObject o;
    o[QStringLiteral("ok")] = ok;
    o[QStringLiteral("played")] = played;
    o[QStringLiteral("total")] = total;
    o[QStringLiteral("elapsed_ms")] = double(elapsedMs);
    if (!ok) {
        o[QStringLiteral("error")] = error;
        o[QStringLiteral("failed_index")] = failedIndex;
        if (!failedTarget.isEmpty())
            o[QStringLiteral("failed_target")] = failedTarget;
    }
    if (!screenshotPath.isEmpty()) {
        o[QStringLiteral("screenshot")] = screenshotPath;
        o[QStringLiteral("screenshot_size")] =
                QJsonArray { screenshotSize.width(), screenshotSize.height() };
    }
    if (closedModal)
        o[QStringLiteral("closed_modal")] = true;
    return o;
}

// =============================================================================================
// GuiEventRecorder
// =============================================================================================
GuiEventRecorder::GuiEventRecorder(QObject *parent) : QObject(parent) { }

GuiEventRecorder *GuiEventRecorder::instance()
{
    static QPointer<GuiEventRecorder> s_instance;
    if (!s_instance)
        s_instance = new GuiEventRecorder(qApp);
    return s_instance;
}

bool GuiEventRecorder::start(ApplicationWindow *app, const Options &options, QString *error)
{
    if (d_recording) {
        if (error)
            *error = QStringLiteral("A recording is already running.");
        return false;
    }
    if (!qApp) {
        if (error)
            *error = QStringLiteral("No application object.");
        return false;
    }
    d_app = app;
    d_options = options;
    d_events = QJsonArray();
    d_skipped_password_keys = 0;
    d_last_receiver.clear();
    d_last_type = 0;
    d_last_sig.clear();
    d_last_move_ms = -1000000;
    d_has_pending_move = false;
    d_pending_move = QJsonObject();
    d_pending_move_receiver.clear();
    d_started_at = QDateTime::currentDateTime().toString(Qt::ISODate);
    d_clock.start();
    d_recording = true;
    qApp->installEventFilter(this);
    return true;
}

QJsonObject GuiEventRecorder::stop()
{
    if (!d_recording)
        return QJsonObject();
    if (qApp)
        qApp->removeEventFilter(this);
    flushPendingMove();
    d_recording = false;

    QJsonObject rec;
    rec[QStringLiteral("format")] = QString::fromLatin1(kFormatName);
    rec[QStringLiteral("version")] = 1;
    rec[QStringLiteral("app_version")] = QCoreApplication::applicationVersion();
    rec[QStringLiteral("started_at")] = d_started_at;
    rec[QStringLiteral("duration_ms")] = double(d_clock.elapsed());
    if (d_app)
        rec[QStringLiteral("main_window_size")] = QJsonArray { d_app->width(), d_app->height() };
    QJsonObject opts;
    opts[QStringLiteral("record_hover")] = d_options.recordHover;
    opts[QStringLiteral("move_interval_ms")] = d_options.moveIntervalMs;
    rec[QStringLiteral("options")] = opts;
    rec[QStringLiteral("skipped_password_keys")] = d_skipped_password_keys;
    rec[QStringLiteral("events")] = d_events;
    return rec;
}

bool GuiEventRecorder::isReplaying()
{
    return s_replay_depth > 0;
}

bool GuiEventRecorder::eventFilter(QObject *watched, QEvent *event)
{
    if (!d_recording || s_replay_depth > 0 || !event || !watched || !watched->isWidgetType())
        return false;
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    case QEvent::MouseButtonDblClick:
    case QEvent::MouseMove:
    case QEvent::Wheel:
    case QEvent::KeyPress:
    case QEvent::KeyRelease:
    case QEvent::ContextMenu:
        break;
    default:
        return false;
    }
    // Only what the window system delivered (or a test delivered the same way, see
    // deliverAsUser()); events the program forwards itself are replayed by the program.
    if (!event->spontaneous())
        return false;
    recordEvent(static_cast<QWidget *>(watched), event);
    return false;
}

void GuiEventRecorder::appendEvent(QWidget *w, const QJsonObject &ev, int type,
                                   const QString &sig)
{
    d_events.append(ev);
    d_last_receiver = w;
    d_last_type = type;
    d_last_sig = sig;
}

void GuiEventRecorder::flushPendingMove()
{
    if (!d_has_pending_move)
        return;
    d_has_pending_move = false;
    if (d_pending_move_receiver) {
        d_events.append(d_pending_move);
        d_last_move_ms = qint64(d_pending_move.value(QStringLiteral("t")).toDouble());
    }
    d_pending_move = QJsonObject();
    d_pending_move_receiver.clear();
}

QJsonObject GuiEventRecorder::commonFields(QWidget *w, const QPointF &localPos)
{
    QJsonObject ev;
    ev[QStringLiteral("t")] = double(d_clock.elapsed());
    ev[QStringLiteral("target")] = describeWidget(w, d_app);
    ev[QStringLiteral("pos")] = pointJson(localPos);
    ev[QStringLiteral("size")] = QJsonArray { w->width(), w->height() };
    if (w->width() > 0 && w->height() > 0)
        ev[QStringLiteral("rel")] = fracJson(localPos.x() / w->width(), localPos.y() / w->height());
    const QJsonObject gf = graphFields(w, w->mapToGlobal(localPos.toPoint()));
    if (!gf.isEmpty())
        ev[QStringLiteral("graph")] = gf;
    if (auto *menu = qobject_cast<QMenu *>(w)) {
        if (QAction *a = menu->actionAt(localPos.toPoint())) {
            ev[QStringLiteral("menu_action")] = a->text();
            if (!a->objectName().isEmpty())
                ev[QStringLiteral("menu_action_name")] = a->objectName();
        }
    }
    return ev;
}

void GuiEventRecorder::recordEvent(QWidget *w, QEvent *e)
{
    const QEvent::Type type = e->type();
    QString sig;
    if (type == QEvent::KeyPress || type == QEvent::KeyRelease) {
        const auto *ke = static_cast<QKeyEvent *>(e);
        sig = QStringLiteral("k%1|%2|%3").arg(ke->key()).arg(int(ke->modifiers())).arg(ke->text());
    } else if (type == QEvent::Wheel) {
        const auto *we = static_cast<QWheelEvent *>(e);
        sig = QStringLiteral("w%1,%2|%3,%4|%5")
                      .arg(we->globalPosition().x())
                      .arg(we->globalPosition().y())
                      .arg(we->angleDelta().x())
                      .arg(we->angleDelta().y())
                      .arg(int(we->modifiers()));
    } else if (type == QEvent::ContextMenu) {
        const auto *ce = static_cast<QContextMenuEvent *>(e);
        sig = QStringLiteral("c%1,%2").arg(ce->globalPos().x()).arg(ce->globalPos().y());
    } else {
        const auto *me = static_cast<QMouseEvent *>(e);
        sig = QStringLiteral("m%1,%2|%3|%4|%5")
                      .arg(me->screenPos().x())
                      .arg(me->screenPos().y())
                      .arg(int(me->button()))
                      .arg(int(me->buttons()))
                      .arg(int(me->modifiers()));
    }
    // The same event handed on to a parent widget (key events keep their "spontaneous" flag
    // while they propagate): the first receiver was recorded already.
    if (d_last_receiver && d_last_type == int(type) && d_last_sig == sig && w != d_last_receiver
        && w->isAncestorOf(d_last_receiver))
        return;

    if (type == QEvent::KeyPress || type == QEvent::KeyRelease) {
        const auto *ke = static_cast<QKeyEvent *>(e);
        if (isPasswordWidget(w)) {
            if (type == QEvent::KeyPress)
                ++d_skipped_password_keys;
            d_last_receiver = w;
            d_last_type = int(type);
            d_last_sig = sig;
            return;
        }
        // Bare modifier presses carry no action of their own; the modifier state is part of
        // every recorded event.
        switch (ke->key()) {
        case Qt::Key_Shift:
        case Qt::Key_Control:
        case Qt::Key_Alt:
        case Qt::Key_Meta:
        case Qt::Key_AltGr:
            return;
        default:
            break;
        }
        flushPendingMove();
        QJsonObject ev;
        ev[QStringLiteral("t")] = double(d_clock.elapsed());
        ev[QStringLiteral("type")] = typeName(type);
        ev[QStringLiteral("target")] = describeWidget(w, d_app);
        ev[QStringLiteral("key")] = ke->key();
        ev[QStringLiteral("key_name")] =
                QKeySequence(int(ke->key()) | int(ke->modifiers())).toString(QKeySequence::PortableText);
        if (!ke->text().isEmpty())
            ev[QStringLiteral("text")] = ke->text();
        ev[QStringLiteral("mods")] = modsJson(ke->modifiers());
        if (ke->isAutoRepeat())
            ev[QStringLiteral("autorepeat")] = true;
        if (ke->count() > 1)
            ev[QStringLiteral("count")] = ke->count();
        appendEvent(w, ev, int(type), sig);
        return;
    }

    if (type == QEvent::Wheel) {
        const auto *we = static_cast<QWheelEvent *>(e);
        flushPendingMove();
        QJsonObject ev = commonFields(w, we->position());
        ev[QStringLiteral("type")] = typeName(type);
        ev[QStringLiteral("angle")] = QJsonArray { we->angleDelta().x(), we->angleDelta().y() };
        if (!we->pixelDelta().isNull())
            ev[QStringLiteral("pixel")] = QJsonArray { we->pixelDelta().x(), we->pixelDelta().y() };
        ev[QStringLiteral("buttons")] = buttonsJson(we->buttons());
        ev[QStringLiteral("mods")] = modsJson(we->modifiers());
        if (we->phase() != Qt::NoScrollPhase)
            ev[QStringLiteral("phase")] = int(we->phase());
        if (we->inverted())
            ev[QStringLiteral("inverted")] = true;
        appendEvent(w, ev, int(type), sig);
        return;
    }

    if (type == QEvent::ContextMenu) {
        const auto *ce = static_cast<QContextMenuEvent *>(e);
        flushPendingMove();
        QJsonObject ev = commonFields(w, QPointF(ce->pos()));
        ev[QStringLiteral("type")] = typeName(type);
        ev[QStringLiteral("reason")] = ce->reason() == QContextMenuEvent::Keyboard
                ? QStringLiteral("keyboard")
                : QStringLiteral("mouse");
        ev[QStringLiteral("mods")] = modsJson(ce->modifiers());
        appendEvent(w, ev, int(type), sig);
        return;
    }

    const auto *me = static_cast<QMouseEvent *>(e);
    if (type == QEvent::MouseMove && me->buttons() == Qt::NoButton && !d_options.recordHover)
        return;
    QJsonObject ev = commonFields(w, me->localPos());
    ev[QStringLiteral("type")] = typeName(type);
    if (me->button() != Qt::NoButton)
        ev[QStringLiteral("button")] = buttonName(me->button());
    ev[QStringLiteral("buttons")] = buttonsJson(me->buttons());
    ev[QStringLiteral("mods")] = modsJson(me->modifiers());

    if (type == QEvent::MouseMove) {
        const qint64 now = qint64(ev.value(QStringLiteral("t")).toDouble());
        const int interval = me->buttons() == Qt::NoButton ? qMax(50, d_options.moveIntervalMs)
                                                           : d_options.moveIntervalMs;
        if (now - d_last_move_ms >= interval) {
            d_has_pending_move = false;
            d_pending_move = QJsonObject();
            d_pending_move_receiver.clear();
            d_last_move_ms = now;
            appendEvent(w, ev, int(type), sig);
        } else {
            // Thinned: kept only if it turns out to be the last move before the next event.
            d_has_pending_move = true;
            d_pending_move = ev;
            d_pending_move_receiver = w;
            d_last_receiver = w;
            d_last_type = int(type);
            d_last_sig = sig;
        }
        return;
    }
    flushPendingMove();
    appendEvent(w, ev, int(type), sig);
}

// ---------------------------------------------------------------------------------------------
// Widget description / resolution
// ---------------------------------------------------------------------------------------------
QJsonObject GuiEventRecorder::describeWidget(QWidget *w, ApplicationWindow *app)
{
    QJsonObject t;
    if (!w)
        return t;
    QWidget *anchor = nullptr;
    for (QWidget *p = w; p; p = p->parentWidget()) {
        if (auto *mw = qobject_cast<MyWidget *>(p)) {
            anchor = mw;
            t[QStringLiteral("anchor")] = QStringLiteral("window");
            t[QStringLiteral("window")] = mw->name();
            t[QStringLiteral("window_class")] = className(mw);
            break;
        }
        if (p->isWindow())
            break;
    }
    if (!anchor) {
        QWidget *top = w->window();
        if (top == app || qobject_cast<ApplicationWindow *>(top)) {
            anchor = top;
            t[QStringLiteral("anchor")] = QStringLiteral("main");
        } else {
            anchor = top;
            t[QStringLiteral("anchor")] = QStringLiteral("top_level");
            t[QStringLiteral("top_class")] = className(top);
            t[QStringLiteral("top_name")] = top->objectName();
            if (top == QApplication::activePopupWidget())
                t[QStringLiteral("top_active")] = QStringLiteral("popup");
            else if (top == QApplication::activeModalWidget())
                t[QStringLiteral("top_active")] = QStringLiteral("modal");
            else if (top == QApplication::activeWindow())
                t[QStringLiteral("top_active")] = QStringLiteral("window");
        }
    }

    QList<QWidget *> chain;
    for (QWidget *p = w; p && p != anchor; p = p->parentWidget())
        chain.prepend(p);
    QJsonArray path;
    QStringList text;
    for (QWidget *c : chain) {
        QWidget *parent = c->parentWidget();
        if (!parent)
            break;
        const QString cls = className(c);
        const QList<QWidget *> sibs = matchingChildren(parent, cls, c->objectName());
        int vindex = -1, visibleSeen = 0;
        for (QWidget *s : sibs) {
            if (s == c) {
                vindex = c->isHidden() ? -1 : visibleSeen;
                break;
            }
            if (!s->isHidden())
                ++visibleSeen;
        }
        QJsonObject step;
        step[QStringLiteral("class")] = cls;
        if (!c->objectName().isEmpty())
            step[QStringLiteral("name")] = c->objectName();
        step[QStringLiteral("index")] = sibs.indexOf(c);
        step[QStringLiteral("vindex")] = vindex;
        path.append(step);
        text << stepText(step);
    }
    t[QStringLiteral("path")] = path;
    t[QStringLiteral("path_text")] = text.join(QLatin1Char('/'));
    t[QStringLiteral("class")] = className(w);
    if (!w->objectName().isEmpty())
        t[QStringLiteral("name")] = w->objectName();
    return t;
}

QWidget *GuiEventRecorder::resolveWidget(ApplicationWindow *app, const QJsonObject &target,
                                         QString *error)
{
    QString dummy;
    QString &err = error ? *error : dummy;
    const QString anchorKind = target.value(QStringLiteral("anchor")).toString();
    QWidget *cur = nullptr;
    if (anchorKind == QLatin1String("window")) {
        const QString name = target.value(QStringLiteral("window")).toString();
        cur = app ? app->window(name) : nullptr;
        if (!cur) {
            QStringList names;
            if (app) {
                for (MyWidget *mw : app->windowsList())
                    if (mw)
                        names << mw->name();
            }
            err = QStringLiteral("Widget not found: project window '%1' does not exist "
                                 "(open windows: %2).")
                          .arg(name, names.isEmpty() ? QStringLiteral("none")
                                                     : names.join(QStringLiteral(", ")));
            return nullptr;
        }
    } else if (anchorKind == QLatin1String("top_level")) {
        const QString cls = target.value(QStringLiteral("top_class")).toString();
        const QString name = target.value(QStringLiteral("top_name")).toString();
        auto matches = [&](QWidget *w) {
            return w && w->isVisible() && className(w) == cls && w->objectName() == name;
        };
        const QString active = target.value(QStringLiteral("top_active")).toString();
        if (active == QLatin1String("popup") && matches(QApplication::activePopupWidget()))
            cur = QApplication::activePopupWidget();
        else if (active == QLatin1String("modal") && matches(QApplication::activeModalWidget()))
            cur = QApplication::activeModalWidget();
        else if (matches(QApplication::activeWindow()))
            cur = QApplication::activeWindow();
        if (!cur) {
            for (QWidget *w : QApplication::topLevelWidgets()) {
                if (matches(w)) {
                    cur = w;
                    break;
                }
            }
        }
        if (!cur) {
            err = QStringLiteral("Widget not found: no visible top-level %1%2 is open.")
                          .arg(cls, name.isEmpty() ? QString() : QStringLiteral(" '%1'").arg(name));
            return nullptr;
        }
    } else if (anchorKind == QLatin1String("main") || anchorKind.isEmpty()) {
        cur = app;
        if (!cur) {
            err = QStringLiteral("Widget not found: no main window.");
            return nullptr;
        }
    } else {
        err = QStringLiteral("Unknown target anchor '%1'.").arg(anchorKind);
        return nullptr;
    }

    QStringList done;
    done << describeAnchor(target);
    for (const QJsonValue &sv : target.value(QStringLiteral("path")).toArray()) {
        const QJsonObject step = sv.toObject();
        const QString cls = step.value(QStringLiteral("class")).toString();
        const QString name = step.value(QStringLiteral("name")).toString();
        const int index = step.value(QStringLiteral("index")).toInt(0);
        const int vindex = step.value(QStringLiteral("vindex")).toInt(-1);
        const QList<QWidget *> all = matchingChildren(cur, cls, name);
        QWidget *next = nullptr;
        if (vindex >= 0) {
            QList<QWidget *> visible;
            for (QWidget *w : all)
                if (!w->isHidden())
                    visible << w;
            next = visible.value(vindex, nullptr);
        }
        if (!next)
            next = all.value(index, nullptr);
        if (!next) {
            QStringList kids;
            for (QObject *o : cur->children()) {
                if (o->isWidgetType() && !static_cast<QWidget *>(o)->isWindow()) {
                    const QString k = className(o)
                            + (o->objectName().isEmpty() ? QString()
                                                         : QStringLiteral("#") + o->objectName());
                    if (!kids.contains(k))
                        kids << k;
                }
            }
            if (kids.size() > 20)
                kids = kids.mid(0, 20) << QStringLiteral("...");
            err = QStringLiteral("Widget not found: %1 has no child %2 (children: %3).")
                          .arg(done.join(QLatin1Char('/')), stepText(step),
                               kids.isEmpty() ? QStringLiteral("none")
                                              : kids.join(QStringLiteral(", ")));
            return nullptr;
        }
        cur = next;
        done << stepText(step);
    }
    return cur;
}

bool GuiEventRecorder::deliverAsUser(QWidget *target, QEvent *ev)
{
    if (!target || !ev || !qApp)
        return false;
    QSpontaneKeyEvent::setSpontaneous(ev);
    return qApp->notify(target, ev);
}

// ---------------------------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------------------------
bool GuiEventRecorder::saveToFile(const QJsonObject &recording, const QString &path,
                                  QString *error)
{
    const QFileInfo fi(path);
    QDir().mkpath(fi.absolutePath());
    QSaveFile f(fi.absoluteFilePath());
    if (!f.open(QIODevice::WriteOnly)) {
        if (error)
            *error = QStringLiteral("Cannot write '%1': %2").arg(path, f.errorString());
        return false;
    }
    f.write(QJsonDocument(recording).toJson(QJsonDocument::Indented));
    if (!f.flush() || !f.commit()) {
        if (error)
            *error = QStringLiteral("Cannot write '%1': %2").arg(path, f.errorString());
        return false;
    }
    return true;
}

QJsonObject GuiEventRecorder::loadFromFile(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("Cannot read '%1': %2").arg(path, f.errorString());
        return QJsonObject();
    }
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = QStringLiteral("'%1' is not a JSON object: %2").arg(path, pe.errorString());
        return QJsonObject();
    }
    const QJsonObject rec = doc.object();
    if (!rec.value(QStringLiteral("events")).isArray()) {
        if (error)
            *error = QStringLiteral("'%1' is not an operation recording (no \"events\" list).")
                             .arg(path);
        return QJsonObject();
    }
    return rec;
}

QJsonObject GuiEventRecorder::trimTrailingMenuEvents(const QJsonObject &recording)
{
    QJsonObject out = recording;
    QJsonArray events = recording.value(QStringLiteral("events")).toArray();
    while (!events.isEmpty()) {
        const QJsonObject t = events.last().toObject().value(QStringLiteral("target")).toObject();
        const QString cls = t.value(QStringLiteral("class")).toString();
        const QString top = t.value(QStringLiteral("top_class")).toString();
        if (cls == QLatin1String("QMenu") || cls == QLatin1String("QMenuBar")
            || top == QLatin1String("QMenu"))
            events.removeLast();
        else
            break;
    }
    out[QStringLiteral("events")] = events;
    return out;
}

QPixmap GuiEventRecorder::grabScreenshot(ApplicationWindow *app, const QString &target,
                                         QString *error)
{
    QString dummy;
    QString &err = error ? *error : dummy;
    if (target == QLatin1String("screen")) {
        QScreen *screen = app ? app->screen() : QGuiApplication::primaryScreen();
        if (!screen)
            screen = QGuiApplication::primaryScreen();
        if (!screen) {
            err = QStringLiteral("No screen to capture.");
            return QPixmap();
        }
        return screen->grabWindow(0);
    }
    if (target.isEmpty() || target == QLatin1String("main")) {
        if (!app) {
            err = QStringLiteral("No main window to capture.");
            return QPixmap();
        }
        return app->grab();
    }
    if (target == QLatin1String("active")) {
        QWidget *w = QApplication::activeWindow();
        if (!w)
            w = app;
        if (!w) {
            err = QStringLiteral("No active window to capture.");
            return QPixmap();
        }
        return w->grab();
    }
    if (app) {
        if (MyWidget *mw = app->window(target))
            return mw->grab();
        if (QWidget *child = app->findChild<QWidget *>(target))
            return child->grab();
    }
    for (QWidget *top : QApplication::topLevelWidgets()) {
        if (!top || !top->isVisible())
            continue;
        if (top->objectName() == target)
            return top->grab();
        if (QWidget *child = top->findChild<QWidget *>(target))
            return child->grab();
    }
    err = QStringLiteral("Screenshot target '%1' not found.").arg(target);
    return QPixmap();
}

// ---------------------------------------------------------------------------------------------
// Replay
// ---------------------------------------------------------------------------------------------
GuiReplayResult GuiEventRecorder::replay(ApplicationWindow *app, const QJsonObject &recording,
                                         const GuiReplayOptions &options)
{
    GuiReplayResult res;
    const QJsonValue ev = recording.value(QStringLiteral("events"));
    if (!ev.isArray()) {
        res.error = QStringLiteral("The recording has no \"events\" list.");
        return res;
    }
    const QString fmt = recording.value(QStringLiteral("format")).toString();
    if (!fmt.isEmpty() && fmt != QLatin1String(kFormatName)) {
        res.error = QStringLiteral("Unknown recording format '%1'.").arg(fmt);
        return res;
    }
    // Replayed events are not recorded (eventFilter checks s_replay_depth).
    ReplayDepthGuard depth;
    ReplayRunner runner(app, ev.toArray(), options);
    return runner.run();
}

// ---------------------------------------------------------------------------------------------
// Help > Developer menu
// ---------------------------------------------------------------------------------------------
void GuiEventRecorder::addDeveloperMenu(QMenu *help, ApplicationWindow *app)
{
    if (!help || !app)
        return;
    // One "Developer" submenu shared with the layout check (LayoutLint::addDeveloperMenuActions
    // creates it under the object name "DeveloperMenu" when it runs first).
    QMenu *dev = help->findChild<QMenu *>(QStringLiteral("DeveloperMenu"), Qt::FindDirectChildrenOnly);
    if (!dev) {
        dev = help->addMenu(tr("&Developer"));
        dev->setObjectName(QStringLiteral("DeveloperMenu"));
    } else {
        dev->addSeparator();
    }
    QAction *rec = dev->addAction(tr("Start/Stop &Recording Operations"));
    rec->setObjectName(QStringLiteral("actionGuiRecordToggle"));
    rec->setCheckable(true);
    QAction *play = dev->addAction(tr("Re&play Recording..."));
    play->setObjectName(QStringLiteral("actionGuiReplay"));
    QPointer<ApplicationWindow> appPtr(app);
    QObject::connect(help, &QMenu::aboutToShow, dev, [help, rec]() {
        retranslateDeveloperMenu(help);
        rec->setChecked(GuiEventRecorder::instance()->isRecording());
    });
    QObject::connect(rec, &QAction::triggered, app, [appPtr]() {
        if (appPtr)
            toggleRecordingFromMenu(appPtr);
    });
    QObject::connect(play, &QAction::triggered, app, [appPtr]() {
        if (appPtr)
            replayFromMenu(appPtr);
    });
}

void GuiEventRecorder::retranslateDeveloperMenu(QMenu *help)
{
    if (!help)
        return;
    QMenu *dev = help->findChild<QMenu *>(QStringLiteral("DeveloperMenu"), Qt::FindDirectChildrenOnly);
    if (!dev)
        return;
    dev->setTitle(tr("&Developer"));
    if (QAction *rec = dev->findChild<QAction *>(QStringLiteral("actionGuiRecordToggle"),
                                                 Qt::FindDirectChildrenOnly))
        rec->setText(tr("Start/Stop &Recording Operations"));
    if (QAction *play = dev->findChild<QAction *>(QStringLiteral("actionGuiReplay"),
                                                  Qt::FindDirectChildrenOnly))
        play->setText(tr("Re&play Recording..."));
}

void GuiEventRecorder::toggleRecordingFromMenu(ApplicationWindow *app)
{
    QPointer<ApplicationWindow> appGuard(app);
    if (!appGuard)
        return;
    GuiEventRecorder *r = instance();
    if (!r->isRecording()) {
        r->start(appGuard.data());
        if (appGuard->statusBar())
            appGuard->statusBar()->showMessage(
                    tr("Recording mouse and keyboard operations. Choose Help > Developer > "
                       "Start/Stop Recording Operations again to stop."),
                    8000);
        return;
    }
    const QJsonObject rec = trimTrailingMenuEvents(r->stop());
    const int n = rec.value(QStringLiteral("events")).toArray().size();
    const QString defaultPath =
            QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
                    .filePath(QStringLiteral("ToriGraph-operations-%1.json")
                                      .arg(QDateTime::currentDateTime().toString(
                                              QStringLiteral("yyyyMMdd-HHmmss"))));
    const QString path = SafeModal::getSaveFileName(
            appGuard.data(), tr("Save Recorded Operations"), defaultPath,
            tr("Operation recordings (*.json)"));
    if (!appGuard)
        return;
    if (path.isEmpty()) {
        if (appGuard->statusBar())
            appGuard->statusBar()->showMessage(tr("The recorded operations were discarded."), 5000);
        return;
    }
    QString err;
    if (!saveToFile(rec, path, &err)) {
        SafeModal::warning(appGuard.data(), tr("Save Recorded Operations"), err);
        return;
    }
    if (appGuard->statusBar())
        appGuard->statusBar()->showMessage(tr("Saved %1 recorded events to %2.").arg(n).arg(path),
                                           8000);
}

void GuiEventRecorder::replayFromMenu(ApplicationWindow *app)
{
    QPointer<ApplicationWindow> appGuard(app);
    auto liveApp = [&appGuard]() -> ApplicationWindow * {
        if (appGuard)
            return appGuard.data();
        if (ApplicationWindow *aw = qobject_cast<ApplicationWindow *>(QApplication::activeWindow()))
            return aw;
        for (QWidget *tlw : QApplication::topLevelWidgets()) {
            if (auto *aw = qobject_cast<ApplicationWindow *>(tlw))
                return aw;
        }
        return nullptr;
    };
    if (instance()->isRecording()) {
        SafeModal::information(appGuard.data(), tr("Replay Recording"),
                               tr("Stop the recording before replaying one."));
        return;
    }
    const QString path = SafeModal::getOpenFileName(
            appGuard.data(), tr("Replay Recording"),
            QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation),
            tr("Operation recordings (*.json)"));
    if (!appGuard || path.isEmpty())
        return;
    QString err;
    const QJsonObject rec = loadFromFile(path, &err);
    if (rec.isEmpty()) {
        SafeModal::warning(appGuard.data(), tr("Replay Recording"), err);
        return;
    }
    const GuiReplayResult res = replay(appGuard.data(), rec);
    ApplicationWindow *curApp = liveApp();
    if (!res.ok) {
        SafeModal::warning(curApp, tr("Replay Recording"),
                           tr("The replay stopped after %1 of %2 events.\n%3")
                                   .arg(res.played)
                                   .arg(res.total)
                                   .arg(res.error));
        return;
    }
    if (curApp && curApp->statusBar())
        curApp->statusBar()->showMessage(tr("Replayed %1 events.").arg(res.played), 6000);
}
