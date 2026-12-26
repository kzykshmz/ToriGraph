/***************************************************************************
    File                 : PythonAutomationServer_GuiReplay.cpp
    Project              : ToriGraph (SciDAVis)
    --------------------------------------------------------------------
    Description          : JSON-RPC methods gui.record_start / gui.record_stop /
                           gui.record_status / gui.replay (GuiEventRecorder)
 ***************************************************************************/
#include "PythonAutomationServer_Internal.h"

#include "GuiEventRecorder.h"
#include "LayoutLint.h"

#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QFileInfo>
#include <QGroupBox>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPixmap>
#include <QPushButton>
#include <QRadioButton>
#include <QStyle>
#include <QStyleOptionButton>
#include <QStyleOptionComboBox>
#include <QTabBar>
#include <QTabWidget>
#include <QToolBar>
#include <QToolButton>
#include <QWidget>

#include <cmath>

namespace rpc_internal {

namespace {

//! Path given to gui.record_start; gui.record_stop saves there unless it names another.
QString &pendingRecordPath()
{
    static QString s;
    return s;
}

int optionalIntIn(const QJsonObject &params, const QString &key, int defaultVal, int lo, int hi)
{
    if (!params.contains(key) || params.value(key).isNull() || params.value(key).isUndefined())
        return defaultVal;
    const int v = parseStrictJsonInt(params.value(key), key);
    if (v < lo || v > hi)
        throwInvalidParams(QStringLiteral("Parameter '%1' must be in [%2, %3].").arg(key).arg(lo).arg(hi));
    return v;
}

QString absoluteLocalPath(const QString &p)
{
    return p.isEmpty() ? QString() : QDir::cleanPath(QFileInfo(p).absoluteFilePath());
}

QString widgetClassName(const QObject *o)
{
    return o ? QString::fromLatin1(o->metaObject()->className()) : QString();
}

QString stripMnemonic(const QString &s)
{
    QString out = s;
    out.replace(QStringLiteral("&&"), QStringLiteral("\x01"));
    out.remove(QLatin1Char('&'));
    out.replace(QStringLiteral("\x01"), QStringLiteral("&"));
    return out.trimmed();
}

QString widgetDisplayText(const QWidget *w)
{
    if (!w)
        return QString();
    if (const auto *btn = qobject_cast<const QAbstractButton *>(w))
        return btn->text();
    if (const auto *lbl = qobject_cast<const QLabel *>(w))
        return lbl->text();
    if (const auto *le = qobject_cast<const QLineEdit *>(w)) {
        if (le->echoMode() != QLineEdit::Normal)
            return QStringLiteral("<password>");
        return le->text();
    }
    if (const auto *gb = qobject_cast<const QGroupBox *>(w))
        return gb->title();
    if (const auto *cb = qobject_cast<const QComboBox *>(w))
        return cb->currentText();
    if (w->isWindow())
        return w->windowTitle();
    return QString();
}

QJsonArray rectToJson(const QRect &r)
{
    return QJsonArray { r.x(), r.y(), r.width(), r.height() };
}

QJsonArray modsToJsonArray(Qt::KeyboardModifiers m)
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

Qt::KeyboardModifiers parseModsParam(const QJsonObject &params)
{
    Qt::KeyboardModifiers out = Qt::NoModifier;
    const QJsonValue mv = params.value(QStringLiteral("mods"));
    if (mv.isUndefined() || mv.isNull())
        return out;
    if (!mv.isArray())
        throwInvalidParams(QStringLiteral("Parameter 'mods' must be a list of strings."));
    for (const QJsonValue &v : mv.toArray()) {
        if (!v.isString())
            throwInvalidParams(QStringLiteral("Parameter 'mods' entries must be strings."));
        const QString s = v.toString().trimmed().toLower();
        if (s == QLatin1String("ctrl") || s == QLatin1String("control"))
            out |= Qt::ControlModifier;
        else if (s == QLatin1String("shift"))
            out |= Qt::ShiftModifier;
        else if (s == QLatin1String("alt"))
            out |= Qt::AltModifier;
        else if (s == QLatin1String("meta") || s == QLatin1String("win"))
            out |= Qt::MetaModifier;
        else if (s == QLatin1String("keypad"))
            out |= Qt::KeypadModifier;
        else
            throwInvalidParams(QStringLiteral("Unknown modifier '%1'.").arg(s));
    }
    return out;
}

QList<QWidget *> resolveTreeRoots(ApplicationWindow *app, const QString &windowParam,
                                  const QJsonObject &targetObj, QString *error)
{
    QList<QWidget *> roots;
    if (!targetObj.isEmpty()) {
        QWidget *w = GuiEventRecorder::resolveWidget(app, targetObj, error);
        if (w)
            roots.append(w);
        return roots;
    }
    const QString win = windowParam.trimmed();
    if (win.isEmpty() || win == QLatin1String("main")) {
        if (app)
            roots.append(app);
        else if (error)
            *error = QStringLiteral("Main window is null.");
        return roots;
    }
    if (win == QLatin1String("active")) {
        QWidget *w = QApplication::activePopupWidget();
        if (!w)
            w = QApplication::activeModalWidget();
        if (!w)
            w = QApplication::activeWindow();
        if (!w)
            w = app;
        if (w)
            roots.append(w);
        else if (error)
            *error = QStringLiteral("No active window.");
        return roots;
    }
    if (win == QLatin1String("all")) {
        for (QWidget *top : QApplication::topLevelWidgets()) {
            if (top)
                roots.append(top);
        }
        return roots;
    }
    if (app) {
        if (MyWidget *mw = app->window(win)) {
            roots.append(mw);
            return roots;
        }
    }
    for (QWidget *top : QApplication::topLevelWidgets()) {
        if (top && (top->objectName() == win || top->windowTitle() == win)) {
            roots.append(top);
            return roots;
        }
    }
    if (app) {
        if (QWidget *child = app->findChild<QWidget *>(win)) {
            roots.append(child);
            return roots;
        }
    }
    if (error)
        *error = QStringLiteral("Window or widget '%1' not found.").arg(win);
    return roots;
}

QJsonObject buildWidgetSummary(QWidget *w, ApplicationWindow *app, int depth)
{
    QJsonObject node;
    node[QStringLiteral("class")] = widgetClassName(w);
    if (!w->objectName().isEmpty())
        node[QStringLiteral("name")] = w->objectName();
    if (!w->accessibleName().isEmpty())
        node[QStringLiteral("accessible_name")] = w->accessibleName();
    const QString text = widgetDisplayText(w);
    if (!text.isEmpty())
        node[QStringLiteral("text")] = text;
    if (!w->toolTip().isEmpty())
        node[QStringLiteral("tooltip")] = w->toolTip();
    node[QStringLiteral("visible")] = w->isVisible();
    node[QStringLiteral("enabled")] = w->isEnabled();
    if (const auto *btn = qobject_cast<const QAbstractButton *>(w)) {
        if (btn->isCheckable())
            node[QStringLiteral("checked")] = btn->isChecked();
    } else if (const auto *gb = qobject_cast<const QGroupBox *>(w)) {
        if (gb->isCheckable())
            node[QStringLiteral("checked")] = gb->isChecked();
    }
    node[QStringLiteral("depth")] = depth;
    node[QStringLiteral("local_rect")] = rectToJson(w->rect());
    const QPoint topLeftGlobal = w->mapToGlobal(QPoint(0, 0));
    node[QStringLiteral("global_rect")] =
            rectToJson(QRect(topLeftGlobal, w->size()));
    node[QStringLiteral("target")] = GuiEventRecorder::describeWidget(w, app);
    if (const auto *tb = qobject_cast<const QTabBar *>(w)) {
        QJsonArray tabs;
        for (int i = 0; i < tb->count(); ++i) {
            QJsonObject tj;
            tj[QStringLiteral("index")] = i;
            tj[QStringLiteral("text")] = tb->tabText(i);
            tj[QStringLiteral("rect")] = rectToJson(tb->tabRect(i));
            tj[QStringLiteral("active")] = (i == tb->currentIndex());
            tabs.append(tj);
        }
        node[QStringLiteral("tabs")] = tabs;
    }
    return node;
}

bool matchesTreeFilter(QWidget *w, const QString &textContains, const QString &nameContains,
                       const QString &classNameFilter)
{
    if (!classNameFilter.isEmpty()) {
        if (!widgetClassName(w).contains(classNameFilter, Qt::CaseInsensitive))
            return false;
    }
    if (!nameContains.isEmpty()) {
        if (!w->objectName().contains(nameContains, Qt::CaseInsensitive))
            return false;
    }
    if (!textContains.isEmpty()) {
        const QString disp = stripMnemonic(widgetDisplayText(w));
        const QString acc = w->accessibleName();
        const QString tip = w->toolTip();
        bool tabMatch = false;
        if (const auto *tb = qobject_cast<const QTabBar *>(w)) {
            for (int i = 0; i < tb->count(); ++i) {
                if (stripMnemonic(tb->tabText(i)).contains(textContains, Qt::CaseInsensitive)) {
                    tabMatch = true;
                    break;
                }
            }
        }
        if (!disp.contains(textContains, Qt::CaseInsensitive)
            && !acc.contains(textContains, Qt::CaseInsensitive)
            && !tip.contains(textContains, Qt::CaseInsensitive) && !tabMatch)
            return false;
    }
    return true;
}

QJsonObject buildTreeRecursive(QWidget *w, ApplicationWindow *app, int depth, int maxDepth,
                               bool visibleOnly, int &nodeCount, int maxNodes, bool &truncated)
{
    if (!w || nodeCount >= maxNodes) {
        if (w)
            truncated = true;
        return QJsonObject();
    }
    ++nodeCount;
    QJsonObject node = buildWidgetSummary(w, app, depth);
    if (depth < maxDepth) {
        QJsonArray children;
        for (QObject *o : w->children()) {
            if (!o || !o->isWidgetType())
                continue;
            auto *cw = static_cast<QWidget *>(o);
            if (cw->isWindow())
                continue;
            if (visibleOnly && !cw->isVisible())
                continue;
            if (nodeCount >= maxNodes) {
                truncated = true;
                break;
            }
            const QJsonObject childObj = buildTreeRecursive(
                    cw, app, depth + 1, maxDepth, visibleOnly, nodeCount, maxNodes, truncated);
            if (!childObj.isEmpty())
                children.append(childObj);
        }
        if (!children.isEmpty())
            node[QStringLiteral("children")] = children;
    }
    return node;
}

void collectFilteredNodes(QWidget *w, ApplicationWindow *app, int depth, int maxDepth,
                          bool visibleOnly, const QString &textContains,
                          const QString &nameContains, const QString &classNameFilter,
                          QJsonArray &out, int maxNodes, bool &truncated)
{
    if (!w || out.size() >= maxNodes) {
        if (w)
            truncated = true;
        return;
    }
    if (matchesTreeFilter(w, textContains, nameContains, classNameFilter)) {
        out.append(buildWidgetSummary(w, app, depth));
        if (out.size() >= maxNodes) {
            truncated = true;
            return;
        }
    }
    if (depth >= maxDepth)
        return;
    for (QObject *o : w->children()) {
        if (!o || !o->isWidgetType())
            continue;
        auto *cw = static_cast<QWidget *>(o);
        if (cw->isWindow())
            continue;
        if (visibleOnly && !cw->isVisible())
            continue;
        collectFilteredNodes(cw, app, depth + 1, maxDepth, visibleOnly, textContains, nameContains,
                             classNameFilter, out, maxNodes, truncated);
        if (truncated)
            return;
    }
}

QList<QWidget *> candidateRootsForClick(ApplicationWindow *app, const QString &windowParam)
{
    QList<QWidget *> roots;
    if (!windowParam.trimmed().isEmpty()) {
        QString err;
        roots = resolveTreeRoots(app, windowParam, QJsonObject(), &err);
        if (roots.isEmpty())
            throwInvalidParams(err);
        return roots;
    }
    auto addUnique = [&roots](QWidget *w) {
        if (w && !roots.contains(w))
            roots.append(w);
    };
    addUnique(QApplication::activePopupWidget());
    addUnique(QApplication::activeModalWidget());
    addUnique(QApplication::activeWindow());
    addUnique(app);
    for (QWidget *top : QApplication::topLevelWidgets()) {
        if (top && top->isVisible())
            addUnique(top);
    }
    return roots;
}

struct ClickWidgetMatch
{
    QWidget *widget = nullptr;
    bool hasCustomPoint = false;
    QPoint customPoint;
};

ClickWidgetMatch findClickWidget(ApplicationWindow *app, const QString &windowParam,
                                 const QString &objectName, const QString &text)
{
    const QList<QWidget *> roots = candidateRootsForClick(app, windowParam);
    const QString wantText = stripMnemonic(text);

    QList<QWidget *> exactMatches;
    QList<QWidget *> partialMatches;
    QStringList hints;

    auto visit = [&](auto &self, QWidget *w) -> void {
        if (!w)
            return;
        if (!w->objectName().isEmpty() || !widgetDisplayText(w).isEmpty()) {
            if (w->isVisible() && hints.size() < 20) {
                const QString t = stripMnemonic(widgetDisplayText(w));
                hints << QStringLiteral("%1%2%3")
                                 .arg(widgetClassName(w))
                                 .arg(w->objectName().isEmpty()
                                              ? QString()
                                              : QStringLiteral("#") + w->objectName())
                                 .arg(t.isEmpty() ? QString()
                                                  : QStringLiteral("(\"%1\")").arg(t.left(24)));
            }
        }
        bool nameOk = objectName.isEmpty() || w->objectName() == objectName;
        bool textExact = wantText.isEmpty();
        bool textPartial = wantText.isEmpty();
        if (!wantText.isEmpty()) {
            const QString disp = stripMnemonic(widgetDisplayText(w));
            const QString acc = w->accessibleName().trimmed();
            if (disp.compare(wantText, Qt::CaseInsensitive) == 0
                || acc.compare(wantText, Qt::CaseInsensitive) == 0) {
                textExact = true;
                textPartial = true;
            } else if (disp.contains(wantText, Qt::CaseInsensitive)
                       || acc.contains(wantText, Qt::CaseInsensitive)) {
                textPartial = true;
            }
        }
        if (nameOk && textExact)
            exactMatches.append(w);
        else if (nameOk && textPartial)
            partialMatches.append(w);

        for (QObject *o : w->children()) {
            if (o && o->isWidgetType()) {
                auto *cw = static_cast<QWidget *>(o);
                if (!cw->isWindow())
                    self(self, cw);
            }
        }
    };

    for (QWidget *r : roots)
        visit(visit, r);

    auto pickVisibleFirst = [](const QList<QWidget *> &list) -> QWidget * {
        for (QWidget *w : list) {
            if (w->isVisible() && w->isEnabled())
                return w;
        }
        for (QWidget *w : list) {
            if (w->isVisible())
                return w;
        }
        return list.isEmpty() ? nullptr : list.first();
    };

    if (QWidget *chosen = pickVisibleFirst(exactMatches))
        return { chosen, false, QPoint() };
    if (QWidget *chosen = pickVisibleFirst(partialMatches))
        return { chosen, false, QPoint() };

    // Fallback: match a QTabBar tab label when searching by text
    if (objectName.isEmpty() && !wantText.isEmpty()) {
        for (QWidget *r : roots) {
            for (QTabBar *tb : r->findChildren<QTabBar *>()) {
                if (!tb->isVisible())
                    continue;
                for (int i = 0; i < tb->count(); ++i) {
                    if (stripMnemonic(tb->tabText(i)).compare(wantText, Qt::CaseInsensitive) == 0)
                        return { tb, true, tb->tabRect(i).center() };
                }
            }
        }
    }

    QJsonObject errData;
    errData[QStringLiteral("available")] = toJsonArray(hints);
    throw RpcDispatchException(
            -32000,
            QStringLiteral("Target widget not found (object_name='%1', text='%2').")
                    .arg(objectName, text),
            errData);
}

bool parseSingleKeySpec(const QString &raw, int &outKey, Qt::KeyboardModifiers &outMods,
                        QString &outText)
{
    const QString k = raw.trimmed();
    if (k.isEmpty())
        return false;
    const QString low = k.toLower();
    outMods = Qt::NoModifier;
    outText.clear();
    if (low == QLatin1String("enter") || low == QLatin1String("return")) {
        outKey = Qt::Key_Return;
        outText = QStringLiteral("\r");
        return true;
    }
    if (low == QLatin1String("escape") || low == QLatin1String("esc")) {
        outKey = Qt::Key_Escape;
        return true;
    }
    if (low == QLatin1String("tab")) {
        outKey = Qt::Key_Tab;
        outText = QStringLiteral("\t");
        return true;
    }
    if (low == QLatin1String("backtab")) {
        outKey = Qt::Key_Backtab;
        return true;
    }
    if (low == QLatin1String("backspace")) {
        outKey = Qt::Key_Backspace;
        return true;
    }
    if (low == QLatin1String("delete") || low == QLatin1String("del")) {
        outKey = Qt::Key_Delete;
        return true;
    }
    if (low == QLatin1String("insert") || low == QLatin1String("ins")) {
        outKey = Qt::Key_Insert;
        return true;
    }
    if (low == QLatin1String("space")) {
        outKey = Qt::Key_Space;
        outText = QStringLiteral(" ");
        return true;
    }
    if (low == QLatin1String("up")) {
        outKey = Qt::Key_Up;
        return true;
    }
    if (low == QLatin1String("down")) {
        outKey = Qt::Key_Down;
        return true;
    }
    if (low == QLatin1String("left")) {
        outKey = Qt::Key_Left;
        return true;
    }
    if (low == QLatin1String("right")) {
        outKey = Qt::Key_Right;
        return true;
    }
    if (low == QLatin1String("home")) {
        outKey = Qt::Key_Home;
        return true;
    }
    if (low == QLatin1String("end")) {
        outKey = Qt::Key_End;
        return true;
    }
    if (low == QLatin1String("pageup") || low == QLatin1String("pgup")) {
        outKey = Qt::Key_PageUp;
        return true;
    }
    if (low == QLatin1String("pagedown") || low == QLatin1String("pgdown")) {
        outKey = Qt::Key_PageDown;
        return true;
    }
    if (k.size() == 1) {
        const QChar ch = k.at(0);
        if (ch.isUpper())
            outMods |= Qt::ShiftModifier;
        outKey = int(ch.toUpper().unicode());
        outText = k;
        return true;
    }
    const QKeySequence seq = QKeySequence::fromString(k, QKeySequence::PortableText);
    if (!seq.isEmpty()) {
        const int combined = seq[0];
        outKey = combined & ~Qt::KeyboardModifierMask;
        outMods = Qt::KeyboardModifiers(combined & Qt::KeyboardModifierMask);
        return outKey != 0;
    }
    return false;
}

} // namespace

bool dispatchGuiReplayMethod(ApplicationWindow *d_app, const QString &method,
                             const QJsonObject &params, QJsonObject &outResult)
{
    if (!method.startsWith(QLatin1String("gui.")))
        return false;
    GuiEventRecorder *recorder = GuiEventRecorder::instance();

    if (method == QLatin1String("gui.record_start")) {
        GuiEventRecorder::Options opt;
        opt.recordHover = optionalJsonBool(params, QStringLiteral("record_hover"), false);
        opt.moveIntervalMs =
                optionalIntIn(params, QStringLiteral("move_interval_ms"), opt.moveIntervalMs, 0, 1000);
        const QString path = absoluteLocalPath(optionalJsonString(params, QStringLiteral("path")));
        requireOutputFileName(path);
        QString err;
        if (!recorder->start(d_app, opt, &err))
            throwRpcRuntime(err);
        pendingRecordPath() = path;
        outResult[QStringLiteral("recording")] = true;
        if (!path.isEmpty())
            outResult[QStringLiteral("path")] = path;
        return true;
    }

    if (method == QLatin1String("gui.record_status")) {
        outResult[QStringLiteral("recording")] = recorder->isRecording();
        outResult[QStringLiteral("events")] = recorder->eventCount();
        outResult[QStringLiteral("replaying")] = GuiEventRecorder::isReplaying();
        return true;
    }

    if (method == QLatin1String("gui.record_stop")) {
        if (!recorder->isRecording())
            throwRpcRuntime(QStringLiteral("No operation recording is running "
                                           "(start one with gui.record_start)."));
        QString path = absoluteLocalPath(optionalJsonString(params, QStringLiteral("path")));
        requireOutputFileName(path);
        if (path.isEmpty())
            path = pendingRecordPath();
        pendingRecordPath().clear();
        const QJsonObject rec = recorder->stop();
        const QJsonArray events = rec.value(QStringLiteral("events")).toArray();
        if (!path.isEmpty()) {
            QString err;
            if (!GuiEventRecorder::saveToFile(rec, path, &err))
                throwRpcRuntime(err);
            outResult[QStringLiteral("path")] = path;
        }
        outResult[QStringLiteral("events")] = events.size();
        outResult[QStringLiteral("duration_ms")] = rec.value(QStringLiteral("duration_ms"));
        outResult[QStringLiteral("skipped_password_keys")] =
                rec.value(QStringLiteral("skipped_password_keys"));
        if (optionalJsonBool(params, QStringLiteral("include_recording"), true))
            outResult[QStringLiteral("recording")] = rec;
        return true;
    }

    if (method == QLatin1String("gui.replay")) {
        if (recorder->isRecording())
            throwRpcRuntime(QStringLiteral("Stop the running recording (gui.record_stop) before "
                                           "replaying."));
        QJsonObject rec;
        const QString path = absoluteLocalPath(optionalJsonString(params, QStringLiteral("path")));
        const QJsonValue inline_ = params.value(QStringLiteral("recording"));
        if (inline_.isObject()) {
            rec = inline_.toObject();
        } else if (!path.isEmpty()) {
            static constexpr qint64 kMaxReplayFileBytes = 32LL * 1024LL * 1024LL;
            const QFileInfo fi(path);
            if (!fi.exists() || !fi.isFile())
                throwInvalidParams(QStringLiteral("Recording file does not exist: %1").arg(path));
            if (fi.size() > kMaxReplayFileBytes) {
                throwInvalidParams(
                        QStringLiteral("Recording file '%1' (%2 bytes) exceeds the 32 MiB limit.")
                                .arg(path)
                                .arg(fi.size()));
            }
            QString err;
            rec = GuiEventRecorder::loadFromFile(path, &err);
            if (rec.isEmpty())
                throwInvalidParams(err);
        } else {
            throwInvalidParams(QStringLiteral("gui.replay needs 'path' (a recording file) or "
                                              "'recording' (the object gui.record_stop returned)."));
        }

        GuiReplayOptions opt;
        opt.speed = optionalJsonFiniteDouble(params, QStringLiteral("speed"), 1.0, 1e6);
        opt.maxGapMs = optionalIntIn(params, QStringLiteral("max_gap_ms"), opt.maxGapMs, 0, 600000);
        opt.settleMs = optionalIntIn(params, QStringLiteral("settle_ms"), opt.settleMs, 0, 60000);
        opt.timeoutMs =
                optionalIntIn(params, QStringLiteral("timeout_ms"), opt.timeoutMs, 0, 3600000);
        opt.coords = optionalJsonString(params, QStringLiteral("coords"), opt.coords);
        if (opt.coords != QLatin1String("auto") && opt.coords != QLatin1String("pixel")
            && opt.coords != QLatin1String("relative"))
            throwInvalidParams(QStringLiteral("Parameter 'coords' must be auto, pixel or relative."));
        opt.shortcuts = optionalJsonBool(params, QStringLiteral("shortcuts"), true);
        opt.screenshotPath = absoluteLocalPath(optionalJsonString(params, QStringLiteral("screenshot")));
        requireOutputFileName(opt.screenshotPath);
        opt.screenshotTarget =
                optionalJsonString(params, QStringLiteral("screenshot_target"), opt.screenshotTarget);
        const bool check = optionalJsonBool(params, QStringLiteral("check"), true);

        QPointer<ApplicationWindow> appGuard(d_app);
        GuiReplayResult res;
        {
            // The replayed operations are the user's: dialogs behave as for a person.
            RpcInteractiveWindow interactiveWindow;
            res = GuiEventRecorder::replay(appGuard.data(), rec, opt);
        }
        const QJsonObject resJson = res.toJson();
        if (!res.ok && check)
            throw RpcDispatchException(-32000, QStringLiteral("gui.replay: ") + res.error, resJson);
        for (auto it = resJson.constBegin(); it != resJson.constEnd(); ++it)
            outResult[it.key()] = it.value();
        return true;
    }

    if (method == QLatin1String("gui.tree")) {
        const QJsonValue targetVal = params.value(QStringLiteral("target"));
        QJsonObject targetObj;
        if (!targetVal.isUndefined() && !targetVal.isNull()) {
            if (!targetVal.isObject())
                throwInvalidParams(QStringLiteral("Parameter 'target' must be an object."));
            targetObj = targetVal.toObject();
        }
        const QString windowParam = optionalJsonString(params, QStringLiteral("window"));
        const bool visibleOnly = optionalJsonBool(params, QStringLiteral("visible_only"), true);
        const int maxDepth = optionalIntIn(params, QStringLiteral("max_depth"), 8, 0, 32);
        const int maxNodes = optionalIntIn(params, QStringLiteral("max_nodes"), 400, 1, 2000);
        const QString textContains =
                optionalJsonString(params, QStringLiteral("text_contains")).trimmed();
        const QString nameContains =
                optionalJsonString(params, QStringLiteral("name_contains")).trimmed();
        const QString classNameFilter =
                optionalJsonString(params, QStringLiteral("class_name")).trimmed();

        QString err;
        const QList<QWidget *> roots = resolveTreeRoots(d_app, windowParam, targetObj, &err);
        if (roots.isEmpty())
            throw RpcDispatchException(-32000, err.isEmpty() ? QStringLiteral("No root widget.") : err);

        QJsonArray windowsJson;
        QWidget *activeWin = QApplication::activeWindow();
        QWidget *activeModal = QApplication::activeModalWidget();
        QWidget *activePopup = QApplication::activePopupWidget();
        for (QWidget *top : QApplication::topLevelWidgets()) {
            if (!top)
                continue;
            if (visibleOnly && !top->isVisible())
                continue;
            QJsonObject wj;
            wj[QStringLiteral("class")] = widgetClassName(top);
            if (!top->objectName().isEmpty())
                wj[QStringLiteral("name")] = top->objectName();
            if (!top->windowTitle().isEmpty())
                wj[QStringLiteral("title")] = top->windowTitle();
            wj[QStringLiteral("visible")] = top->isVisible();
            wj[QStringLiteral("active")] = (top == activeWin);
            wj[QStringLiteral("modal")] = (top == activeModal) || top->isModal();
            wj[QStringLiteral("popup")] = (top == activePopup);
            wj[QStringLiteral("rect")] = rectToJson(top->frameGeometry());
            windowsJson.append(wj);
        }

        const bool hasFilter = !textContains.isEmpty() || !nameContains.isEmpty()
                || !classNameFilter.isEmpty();
        QJsonArray nodesJson;
        bool truncated = false;
        int nodeCount = 0;

        if (hasFilter) {
            for (QWidget *r : roots) {
                if (visibleOnly && !r->isVisible())
                    continue;
                collectFilteredNodes(r, d_app, 0, maxDepth, visibleOnly, textContains, nameContains,
                                     classNameFilter, nodesJson, maxNodes, truncated);
                if (truncated)
                    break;
            }
            nodeCount = nodesJson.size();
        } else {
            for (QWidget *r : roots) {
                if (visibleOnly && !r->isVisible())
                    continue;
                const QJsonObject tree = buildTreeRecursive(
                        r, d_app, 0, maxDepth, visibleOnly, nodeCount, maxNodes, truncated);
                if (!tree.isEmpty())
                    nodesJson.append(tree);
                if (truncated)
                    break;
            }
        }

        outResult[QStringLiteral("windows")] = windowsJson;
        outResult[QStringLiteral("nodes")] = nodesJson;
        outResult[QStringLiteral("filtered")] = hasFilter;
        outResult[QStringLiteral("count")] = nodeCount;
        outResult[QStringLiteral("truncated")] = truncated;
        return true;
    }

    if (method == QLatin1String("gui.click")) {
        const QJsonValue targetVal = params.value(QStringLiteral("target"));
        const QString objectName =
                optionalJsonString(params, QStringLiteral("object_name")).trimmed();
        const QString text = optionalJsonString(params, QStringLiteral("text")).trimmed();
        const QString windowParam = optionalJsonString(params, QStringLiteral("window"));
        const QString button =
                optionalJsonString(params, QStringLiteral("button"), QStringLiteral("left"))
                        .trimmed()
                        .toLower();
        if (button != QLatin1String("left") && button != QLatin1String("right")
            && button != QLatin1String("middle"))
            throwInvalidParams(QStringLiteral("Parameter 'button' must be left, right, or middle."));
        const bool dbl = optionalJsonBool(params, QStringLiteral("double_click"), false);
        const Qt::KeyboardModifiers mods = parseModsParam(params);
        const int settleMs = optionalIntIn(params, QStringLiteral("settle_ms"), 80, 0, 60000);
        const int timeoutMs = optionalIntIn(params, QStringLiteral("timeout_ms"), 10000, 0, 600000);

        ClickWidgetMatch match;
        if (!targetVal.isUndefined() && !targetVal.isNull()) {
            if (!targetVal.isObject())
                throwInvalidParams(QStringLiteral("Parameter 'target' must be an object."));
            QString err;
            match.widget = GuiEventRecorder::resolveWidget(d_app, targetVal.toObject(), &err);
            if (!match.widget)
                throw RpcDispatchException(-32000, err);
        } else {
            if (objectName.isEmpty() && text.isEmpty())
                throwInvalidParams(QStringLiteral(
                        "gui.click needs 'target', 'object_name', or 'text'."));
            match = findClickWidget(d_app, windowParam, objectName, text);
        }

        QWidget *w = match.widget;
        QPointF clickPt = match.hasCustomPoint ? QPointF(match.customPoint)
                                               : QPointF(w->rect().center());
        if (params.contains(QStringLiteral("x")) && !params.value(QStringLiteral("x")).isNull()
            && !params.value(QStringLiteral("x")).isUndefined()) {
            clickPt.setX(optionalJsonFiniteDouble(params, QStringLiteral("x"), clickPt.x(), 1e6));
        }
        if (params.contains(QStringLiteral("y")) && !params.value(QStringLiteral("y")).isNull()
            && !params.value(QStringLiteral("y")).isUndefined()) {
            clickPt.setY(optionalJsonFiniteDouble(params, QStringLiteral("y"), clickPt.y(), 1e6));
        }

        const QJsonObject targetDesc = GuiEventRecorder::describeWidget(w, d_app);
        const QJsonArray posArr { clickPt.x(), clickPt.y() };
        const QJsonArray sizeArr { w->width(), w->height() };
        const QJsonArray modsArr = modsToJsonArray(mods);
        const QJsonArray btnDown { button };
        const QJsonArray btnUp;

        auto makeMouseEv = [&](const QString &evType, double tMs, const QJsonArray &btns) {
            QJsonObject ev;
            ev[QStringLiteral("t")] = tMs;
            ev[QStringLiteral("type")] = evType;
            ev[QStringLiteral("target")] = targetDesc;
            ev[QStringLiteral("pos")] = posArr;
            ev[QStringLiteral("size")] = sizeArr;
            ev[QStringLiteral("button")] = button;
            ev[QStringLiteral("buttons")] = btns;
            ev[QStringLiteral("mods")] = modsArr;
            return ev;
        };

        QJsonArray events;
        if (dbl) {
            events.append(makeMouseEv(QStringLiteral("press"), 0.0, btnDown));
            events.append(makeMouseEv(QStringLiteral("release"), 5.0, btnUp));
            events.append(makeMouseEv(QStringLiteral("dblclick"), 10.0, btnDown));
            events.append(makeMouseEv(QStringLiteral("release"), 15.0, btnUp));
        } else {
            events.append(makeMouseEv(QStringLiteral("press"), 0.0, btnDown));
            events.append(makeMouseEv(QStringLiteral("release"), 5.0, btnUp));
        }
        QJsonObject rec;
        rec[QStringLiteral("format")] = QStringLiteral("torigraph-gui-recording");
        rec[QStringLiteral("version")] = 1;
        rec[QStringLiteral("events")] = events;

        GuiReplayOptions opt;
        opt.speed = 0.0;
        opt.settleMs = settleMs;
        opt.timeoutMs = timeoutMs;
        opt.coords = QStringLiteral("pixel");
        opt.shortcuts = true;

        GuiReplayResult res;
        {
            RpcInteractiveWindow interactiveWindow;
            QPointer<ApplicationWindow> appGuardClick(d_app);
            res = GuiEventRecorder::replay(appGuardClick.data(), rec, opt);
        }
        if (!res.ok)
            throw RpcDispatchException(-32000, QStringLiteral("gui.click: ") + res.error,
                                       res.toJson());

        outResult[QStringLiteral("target")] = targetDesc;
        outResult[QStringLiteral("pos")] = posArr;
        outResult[QStringLiteral("played")] = res.played;
        outResult[QStringLiteral("closed_modal")] = res.closedModal;
        return true;
    }

    if (method == QLatin1String("gui.key")) {
        const QString keyStr = optionalJsonString(params, QStringLiteral("key")).trimmed();
        const QString shortcutStr =
                optionalJsonString(params, QStringLiteral("shortcut")).trimmed();
        const QString textStr = optionalJsonString(params, QStringLiteral("text"));
        if (keyStr.isEmpty() && shortcutStr.isEmpty() && textStr.isEmpty())
            throwInvalidParams(
                    QStringLiteral("gui.key needs 'key', 'shortcut', or non-empty 'text'."));
        const Qt::KeyboardModifiers extraMods = parseModsParam(params);
        const int settleMs = optionalIntIn(params, QStringLiteral("settle_ms"), 50, 0, 60000);
        const int timeoutMs = optionalIntIn(params, QStringLiteral("timeout_ms"), 10000, 0, 600000);

        QPointer<ApplicationWindow> appGuard(d_app);
        QPointer<QWidget> w;
        const QJsonValue targetVal = params.value(QStringLiteral("target"));
        const QString objectName =
                optionalJsonString(params, QStringLiteral("object_name")).trimmed();
        const QString windowParam = optionalJsonString(params, QStringLiteral("window"));
        const bool hadExplicitTarget =
                (!targetVal.isUndefined() && !targetVal.isNull()) || !objectName.isEmpty();
        if (!targetVal.isUndefined() && !targetVal.isNull()) {
            if (!targetVal.isObject())
                throwInvalidParams(QStringLiteral("Parameter 'target' must be an object."));
            QString err;
            w = GuiEventRecorder::resolveWidget(appGuard, targetVal.toObject(), &err);
            if (!w)
                throw RpcDispatchException(-32000, err);
        } else if (!objectName.isEmpty()) {
            w = findClickWidget(appGuard, windowParam, objectName, QString()).widget;
        }
        if (w) {
            w->setFocus(Qt::OtherFocusReason);
            QApplication::processEvents();
            if (!appGuard)
                throwRpcRuntime(QStringLiteral("Application window closed during gui.key."));
            if (!w && hadExplicitTarget)
                throwRpcRuntime(QStringLiteral("Target widget destroyed while focusing for gui.key."));
        }
        if (!w) {
            w = QApplication::focusWidget();
            if (!w)
                w = QApplication::activePopupWidget();
            if (!w)
                w = QApplication::activeModalWidget();
            if (!w)
                w = QApplication::activeWindow();
            if (!w)
                w = appGuard;
        }
        if (!w || !appGuard)
            throwRpcRuntime(QStringLiteral("No target widget available for gui.key."));

        const QJsonObject targetDesc = GuiEventRecorder::describeWidget(w.data(), appGuard.data());
        QJsonArray events;
        double tCursor = 0.0;
        auto pushKeyPair = [&](int qtKey, Qt::KeyboardModifiers km, const QString &chText) {
            const QJsonArray ma = modsToJsonArray(km);
            for (const QString &tp : { QStringLiteral("key_press"), QStringLiteral("key_release") }) {
                QJsonObject ev;
                ev[QStringLiteral("t")] = tCursor;
                ev[QStringLiteral("type")] = tp;
                ev[QStringLiteral("target")] = targetDesc;
                ev[QStringLiteral("key")] = qtKey;
                ev[QStringLiteral("text")] = chText;
                ev[QStringLiteral("mods")] = ma;
                ev[QStringLiteral("autorepeat")] = false;
                ev[QStringLiteral("count")] = 1;
                events.append(ev);
                tCursor += 2.0;
            }
        };

        if (!shortcutStr.isEmpty()) {
            const QKeySequence seq =
                    QKeySequence::fromString(shortcutStr, QKeySequence::PortableText);
            if (seq.isEmpty())
                throwInvalidParams(
                        QStringLiteral("Invalid shortcut '%1'.").arg(shortcutStr));
            for (int i = 0; i < seq.count(); ++i) {
                const int combined = seq[i];
                const int qtKey = combined & ~Qt::KeyboardModifierMask;
                const Qt::KeyboardModifiers km =
                        Qt::KeyboardModifiers(combined & Qt::KeyboardModifierMask) | extraMods;
                pushKeyPair(qtKey, km, QString());
            }
        }
        if (!keyStr.isEmpty()) {
            int qtKey = 0;
            Qt::KeyboardModifiers km = Qt::NoModifier;
            QString chText;
            if (!parseSingleKeySpec(keyStr, qtKey, km, chText))
                throwInvalidParams(QStringLiteral("Unknown key '%1'.").arg(keyStr));
            pushKeyPair(qtKey, km | extraMods, chText);
        }
        if (!textStr.isEmpty()) {
            for (const QChar ch : textStr) {
                int qtKey = int(ch.toUpper().unicode());
                Qt::KeyboardModifiers km = extraMods;
                if (ch.isUpper())
                    km |= Qt::ShiftModifier;
                if (ch == QLatin1Char('\n') || ch == QLatin1Char('\r'))
                    qtKey = Qt::Key_Return;
                else if (ch == QLatin1Char('\t'))
                    qtKey = Qt::Key_Tab;
                pushKeyPair(qtKey, km, QString(ch));
            }
        }

        QJsonObject rec;
        rec[QStringLiteral("format")] = QStringLiteral("torigraph-gui-recording");
        rec[QStringLiteral("version")] = 1;
        rec[QStringLiteral("events")] = events;

        GuiReplayOptions opt;
        opt.speed = 0.0;
        opt.settleMs = settleMs;
        opt.timeoutMs = timeoutMs;
        opt.shortcuts = true;

        GuiReplayResult res;
        {
            RpcInteractiveWindow interactiveWindow;
            QPointer<ApplicationWindow> appGuardClick(d_app);
            res = GuiEventRecorder::replay(appGuardClick.data(), rec, opt);
        }
        if (!res.ok)
            throw RpcDispatchException(-32000, QStringLiteral("gui.key: ") + res.error,
                                       res.toJson());

        outResult[QStringLiteral("target")] = targetDesc;
        outResult[QStringLiteral("played")] = res.played;
        outResult[QStringLiteral("closed_modal")] = res.closedModal;
        return true;
    }

    if (method == QLatin1String("gui.screenshot")) {
        const QString rawPath = optionalJsonString(params, QStringLiteral("path")).trimmed();
        if (rawPath.isEmpty())
            throwInvalidParams(QStringLiteral("gui.screenshot requires a non-empty 'path'."));
        requireOutputFileName(rawPath);
        const QString absPath = absoluteLocalPath(rawPath);
        const QString target =
                optionalJsonString(params, QStringLiteral("target"), QStringLiteral("main"))
                        .trimmed();
        const QJsonValue widgetTargetVal = params.value(QStringLiteral("widget_target"));

        QPointer<ApplicationWindow> appGuard(d_app);
        QApplication::processEvents();
        if (!appGuard)
            throwRpcRuntime(QStringLiteral("Application window closed before gui.screenshot."));
        QPixmap pix;
        QString err;
        QString targetLabel = target;
        if (!widgetTargetVal.isUndefined() && !widgetTargetVal.isNull()) {
            if (!widgetTargetVal.isObject())
                throwInvalidParams(
                        QStringLiteral("Parameter 'widget_target' must be an object."));
            QPointer<QWidget> w =
                    GuiEventRecorder::resolveWidget(appGuard, widgetTargetVal.toObject(), &err);
            if (!w)
                throw RpcDispatchException(-32000, err);
            targetLabel = w->objectName().isEmpty() ? widgetClassName(w) : w->objectName();
            pix = w->grab();
        } else {
            pix = GuiEventRecorder::grabScreenshot(appGuard, target, &err);
        }
        if (pix.isNull())
            throw RpcDispatchException(-32000, err.isEmpty() ? QStringLiteral("Screenshot failed.") : err);

        const QFileInfo fi(absPath);
        QDir().mkpath(fi.absolutePath());
        if (!pix.save(fi.absoluteFilePath(), "PNG"))
            throwRpcRuntime(QStringLiteral("Could not save screenshot '%1'.").arg(fi.absoluteFilePath()));

        outResult[QStringLiteral("path")] = fi.absoluteFilePath();
        outResult[QStringLiteral("width")] = pix.width();
        outResult[QStringLiteral("height")] = pix.height();
        outResult[QStringLiteral("target")] = targetLabel;
        return true;
    }

    if (method == QLatin1String("gui.layout_lint")) {
        MultiLayer *ml = resolveMultiLayer(d_app, params, QStringLiteral("graph"), true);
        const bool autoAdjust = optionalJsonBool(params, QStringLiteral("auto_adjust"), false);
        bool adjusted = false;
        QString adjustMsg;
        if (autoAdjust)
            adjusted = LayoutLint::autoAdjustMargins(ml, &adjustMsg);

        const LayoutLint::Report rep = LayoutLint::check(ml);
        QJsonArray probs;
        for (const LayoutLint::Problem &p : rep.problems) {
            QJsonObject pj;
            pj[QStringLiteral("kind")] = LayoutLint::problemId(p.kind);
            pj[QStringLiteral("element_kind")] = LayoutLint::elementId(p.element.kind);
            pj[QStringLiteral("layer")] = p.element.layer;
            pj[QStringLiteral("text")] = p.element.text;
            pj[QStringLiteral("message")] = p.describe(true);
            pj[QStringLiteral("message_en")] = p.describeEnglish(true);
            pj[QStringLiteral("rect")] = rectToJson(p.element.rect);
            pj[QStringLiteral("area")] = rectToJson(p.area);
            probs.append(pj);
        }

        outResult[QStringLiteral("graph")] = ml->name();
        outResult[QStringLiteral("clean")] = rep.isClean();
        outResult[QStringLiteral("page")] = rectToJson(rep.page);
        outResult[QStringLiteral("px_per_mm")] = safeJsonDouble(rep.pxPerMm);
        outResult[QStringLiteral("element_count")] = rep.elements.size();
        outResult[QStringLiteral("problem_count")] = rep.problems.size();
        outResult[QStringLiteral("problems")] = probs;
        outResult[QStringLiteral("log_lines")] = toJsonArray(rep.logLines());
        outResult[QStringLiteral("adjusted")] = adjusted;
        outResult[QStringLiteral("adjust_message")] = adjustMsg;
        return true;
    }

    if (method == QLatin1String("gui.ui_lint")) {
        const QString winParam = optionalJsonString(params, QStringLiteral("window"));
        const bool checkMnemonics = optionalJsonBool(params, QStringLiteral("check_mnemonics"), true);
        const bool checkContextMenus =
                optionalJsonBool(params, QStringLiteral("check_context_menus"), true);
        QString err;
        const QList<QWidget *> roots = resolveTreeRoots(d_app, winParam, QJsonObject(), &err);
        if (roots.isEmpty())
            throwInvalidParams(err.isEmpty() ? QStringLiteral("Target window not found.") : err);

        QJsonArray problems;
        QSet<const QWidget *> seen;
        int scannedWidgets = 0;

        auto addProblem = [&](const QString &kind, const QWidget *w, const QString &text,
                              int textPx, int availPx, const QString &message) {
            QJsonObject pj;
            pj[QStringLiteral("kind")] = kind;
            pj[QStringLiteral("class")] = widgetClassName(w);
            pj[QStringLiteral("object_name")] = w ? w->objectName() : QString();
            pj[QStringLiteral("text")] = text;
            if (textPx >= 0)
                pj[QStringLiteral("text_px")] = textPx;
            if (availPx >= 0)
                pj[QStringLiteral("avail_px")] = availPx;
            if (w)
                pj[QStringLiteral("rect")] = rectToJson(w->rect());
            pj[QStringLiteral("message")] = message;
            problems.append(pj);
        };

        auto scanWidget = [&](const auto &self, QWidget *w) -> void {
            if (!w || seen.contains(w) || !w->isVisible())
                return;
            seen.insert(w);
            ++scannedWidgets;

            if (const auto *tb = qobject_cast<const QToolBar *>(w)) {
                if (QToolButton *extBtn =
                            tb->findChild<QToolButton *>(QStringLiteral("qt_toolbar_ext_button"))) {
                    if (extBtn->isVisible()) {
                        addProblem(QStringLiteral("toolbar_overflow"), tb,
                                   tb->windowTitle(), extBtn->width(), tb->width(),
                                   QStringLiteral("Toolbar '%1' has visible overflow chevron.")
                                           .arg(tb->objectName()));
                    }
                }
            }

            if (const auto *cb = qobject_cast<const QComboBox *>(w)) {
                const QString text = cb->currentText();
                if (!text.isEmpty() && cb->width() > 0) {
                    QStyleOptionComboBox opt;
                    opt.initFrom(cb);
                    const QRect editRect = cb->style()->subControlRect(
                            QStyle::CC_ComboBox, &opt, QStyle::SC_ComboBoxEditField, cb);
                    int availW = 0;
                    if (cb->isEditable() && cb->lineEdit()) {
                        availW = cb->lineEdit()->contentsRect().width() - 4;
                    } else {
                        availW = editRect.isValid() ? editRect.width() - 4 : cb->width() - 24;
                        if (cb->currentIndex() >= 0 && !cb->itemIcon(cb->currentIndex()).isNull())
                            availW -= cb->iconSize().width() + 4;
                    }
                    const QFontMetrics fm = (cb->isEditable() && cb->lineEdit())
                            ? cb->lineEdit()->fontMetrics()
                            : cb->fontMetrics();
                    const int textW = fm.horizontalAdvance(text);
                    if (availW > 0 && textW > availW + 3) {
                        addProblem(QStringLiteral("combobox_text_clipped"), cb, text, textW, availW,
                                   QStringLiteral("ComboBox '%1' text '%2' (%3px) exceeds available width (%4px).")
                                           .arg(cb->objectName(), text)
                                           .arg(textW)
                                           .arg(availW));
                    }
                }
            } else if (const auto *sb = qobject_cast<const QAbstractSpinBox *>(w)) {
                if (QLineEdit *le = sb->findChild<QLineEdit *>()) {
                    const QString text = le->text();
                    const int availW = le->contentsRect().width() - 4;
                    const int textW = le->fontMetrics().horizontalAdvance(text);
                    if (!text.isEmpty() && availW > 0 && textW > availW + 3) {
                        addProblem(QStringLiteral("spinbox_text_clipped"), sb, text, textW, availW,
                                   QStringLiteral("SpinBox '%1' text '%2' (%3px) exceeds available width (%4px).")
                                           .arg(sb->objectName(), text)
                                           .arg(textW)
                                           .arg(availW));
                    }
                }
            } else if (const auto *le = qobject_cast<const QLineEdit *>(w)) {
                const bool insideComboOrSpin =
                        le->parentWidget()
                        && (qobject_cast<QComboBox *>(le->parentWidget()) != nullptr
                            || qobject_cast<QAbstractSpinBox *>(le->parentWidget()) != nullptr);
                const bool inToolBar =
                        le->parentWidget()
                        && qobject_cast<QToolBar *>(le->parentWidget()) != nullptr;
                if (!insideComboOrSpin && (le->isReadOnly() || inToolBar)) {
                    const QString text = le->text();
                    const int availW = le->contentsRect().width() - 4;
                    const int textW = le->fontMetrics().horizontalAdvance(text);
                    if (!text.isEmpty() && availW > 0 && textW > availW + 3) {
                        addProblem(QStringLiteral("lineedit_text_clipped"), le, text, textW, availW,
                                   QStringLiteral("LineEdit '%1' text '%2' (%3px) exceeds available width (%4px).")
                                           .arg(le->objectName(), text)
                                           .arg(textW)
                                           .arg(availW));
                    }
                }
            } else if (const auto *btn = qobject_cast<const QAbstractButton *>(w)) {
                const auto *tbBtn = qobject_cast<const QToolButton *>(btn);
                const bool isExtBtn =
                        (btn->objectName() == QLatin1String("qt_toolbar_ext_button"));
                const bool iconOnlyTool =
                        (tbBtn && tbBtn->toolButtonStyle() == Qt::ToolButtonIconOnly);
                const bool inTabBar =
                        (btn->parentWidget() && qobject_cast<QTabBar *>(btn->parentWidget()) != nullptr);
                const QString cleanText = stripMnemonic(btn->text());
                if (!cleanText.isEmpty() && !isExtBtn && !iconOnlyTool && !inTabBar
                    && btn->width() > 0 && btn->height() > 0) {
                    const int textW = btn->fontMetrics().horizontalAdvance(cleanText);
                    const bool rotatedSideRail = (btn->parentWidget()
                                                  && btn->parentWidget()->objectName()
                                                             == QLatin1String("OriginLeftSideRail"));
                    int availW = 0;
                    if (rotatedSideRail) {
                        availW = btn->height() - 6;
                    } else {
                        availW = btn->contentsRect().width() - 4;
                        if (!btn->icon().isNull()
                            && !(tbBtn && tbBtn->toolButtonStyle() == Qt::ToolButtonTextUnderIcon)) {
                            availW -= btn->iconSize().width() + 4;
                        }
                        if (qobject_cast<const QCheckBox *>(btn)
                            || qobject_cast<const QRadioButton *>(btn)) {
                            availW -= 20;
                        } else if (tbBtn && tbBtn->popupMode() == QToolButton::MenuButtonPopup) {
                            availW -= 12;
                        }
                    }
                    if (availW > 0 && textW > availW + 4) {
                        addProblem(QStringLiteral("button_text_clipped"), btn, cleanText, textW,
                                   availW,
                                   QStringLiteral("Button '%1' text '%2' (%3px) exceeds available width (%4px).")
                                           .arg(btn->objectName(), cleanText)
                                           .arg(textW)
                                           .arg(availW));
                    }
                }
            }

            for (QObject *ch : w->children()) {
                if (QWidget *cw = qobject_cast<QWidget *>(ch)) {
                    if (!cw->isWindow())
                        self(self, cw);
                }
            }
        };

        auto extractMnemonic = [](const QString &raw) -> QChar {
            for (int i = 0; i + 1 < raw.size(); ++i) {
                if (raw.at(i) == QLatin1Char('&')) {
                    if (raw.at(i + 1) == QLatin1Char('&')) {
                        ++i;
                        continue;
                    }
                    const QChar ch = raw.at(i + 1);
                    if (ch.isLetterOrNumber())
                        return ch.toUpper();
                }
            }
            return QChar();
        };

        QSet<const QMenu *> visitedMenus;
        auto checkMenuMnemonics = [&](const auto &self, const QMenu *menu,
                                      const QString &menuPath) -> void {
            if (!menu || visitedMenus.contains(menu))
                return;
            visitedMenus.insert(menu);
            QHash<QChar, QString> seenMnemonics;
            for (QAction *act : menu->actions()) {
                if (!act || !act->isVisible() || act->isSeparator())
                    continue;
                const QChar key = extractMnemonic(act->text());
                if (!key.isNull()) {
                    if (seenMnemonics.contains(key)) {
                        addProblem(QStringLiteral("duplicate_menu_mnemonic"), menu, act->text(),
                                   -1, -1,
                                   QStringLiteral("Duplicate mnemonic Alt+%1 in menu '%2' on '%3' and '%4'.")
                                           .arg(key)
                                           .arg(menuPath, seenMnemonics.value(key), act->text()));
                    } else {
                        seenMnemonics.insert(key, act->text());
                    }
                }
                if (QMenu *sub = act->menu()) {
                    const QString subLabel = stripMnemonic(act->text());
                    const QString nextPath = menuPath.isEmpty()
                            ? subLabel
                            : (menuPath + QStringLiteral(" -> ") + subLabel);
                    self(self, sub, nextPath);
                }
            }
        };

        for (QWidget *root : roots) {
            scanWidget(scanWidget, root);
            if (checkMnemonics) {
                if (const auto *directMenu = qobject_cast<const QMenu *>(root)) {
                    const QString label = directMenu->objectName().isEmpty()
                            ? stripMnemonic(directMenu->title())
                            : directMenu->objectName();
                    checkMenuMnemonics(checkMenuMnemonics, directMenu, label);
                } else if (const auto *mw = qobject_cast<const QMainWindow *>(root)) {
                    if (QMenuBar *mb = mw->menuBar()) {
                        if (mb->isVisible()) {
                            QHash<QChar, QString> seenMnemonics;
                            for (QAction *act : mb->actions()) {
                                if (!act || !act->isVisible() || act->isSeparator())
                                    continue;
                                const QChar key = extractMnemonic(act->text());
                                if (!key.isNull()) {
                                    if (seenMnemonics.contains(key)) {
                                        addProblem(QStringLiteral("duplicate_menu_mnemonic"), mb,
                                                   act->text(), -1, -1,
                                                   QStringLiteral("Duplicate top-level menu mnemonic Alt+%1 on '%2' and '%3'.")
                                                           .arg(key)
                                                           .arg(seenMnemonics.value(key),
                                                                act->text()));
                                    } else {
                                        seenMnemonics.insert(key, act->text());
                                    }
                                }
                                if (QMenu *sub = act->menu()) {
                                    const QString subLabel = stripMnemonic(act->text());
                                    checkMenuMnemonics(checkMenuMnemonics, sub, subLabel);
                                }
                            }
                        }
                    }
                }
            }
        }

        if (checkMnemonics) {
            for (QWidget *tlw : QApplication::topLevelWidgets()) {
                if (QMenu *visMenu = qobject_cast<QMenu *>(tlw)) {
                    if (visMenu->isVisible()) {
                        const QString label = visMenu->objectName().isEmpty()
                                ? stripMnemonic(visMenu->title())
                                : visMenu->objectName();
                        checkMenuMnemonics(checkMenuMnemonics, visMenu, label);
                    }
                }
            }
            if (checkContextMenus && d_app) {
                if (MyWidget *aw = d_app->activeWindow()) {
                    if (QMenu *peWinMenu = d_app->showWindowMenuImpl(aw)) {
                        checkMenuMnemonics(checkMenuMnemonics, peWinMenu,
                                           QStringLiteral("ContextMenu_PE_Window"));
                        delete peWinMenu;
                    }
                    if (auto *ml = qobject_cast<MultiLayer *>(aw)) {
                        QMenu graphCtx(d_app);
                        d_app->buildGraphContextMenu(graphCtx, ml, false);
                        checkMenuMnemonics(checkMenuMnemonics, &graphCtx,
                                           QStringLiteral("ContextMenu_Graph"));
                        if (Graph *g = ml->activeGraph(); g && g->curves() > 0) {
                            if (QMenu *curveCtx = d_app->showCurveContextMenuImpl(0)) {
                                checkMenuMnemonics(checkMenuMnemonics, curveCtx,
                                                   QStringLiteral("ContextMenu_Curve"));
                                delete curveCtx;
                            }
                        }
                        if (QMenu *markerCtx = d_app->showMarkerPopupMenuImpl()) {
                            checkMenuMnemonics(checkMenuMnemonics, markerCtx,
                                               QStringLiteral("ContextMenu_Marker"));
                            delete markerCtx;
                        }
                    } else if (auto *tbl = qobject_cast<Table *>(aw); tbl && tbl->d_future_table) {
                        QMenu cellCtx(d_app);
                        TableView::populateAddToGraphMenu(&cellCtx, tbl, tbl, true);
                        cellCtx.addSeparator();
                        tbl->d_future_table->createSelectionMenu(&cellCtx);
                        cellCtx.addSeparator();
                        tbl->d_future_table->createTableMenu(&cellCtx);
                        checkMenuMnemonics(checkMenuMnemonics, &cellCtx,
                                           QStringLiteral("ContextMenu_Table_Cell"));
                        QMenu tblCtx(d_app);
                        tbl->d_future_table->createTableMenu(&tblCtx);
                        checkMenuMnemonics(checkMenuMnemonics, &tblCtx,
                                           QStringLiteral("ContextMenu_Table"));
                        QMenu colCtx(d_app);
                        tbl->d_future_table->createColumnMenu(&colCtx);
                        checkMenuMnemonics(checkMenuMnemonics, &colCtx,
                                           QStringLiteral("ContextMenu_Table_Column"));
                        QMenu rowCtx(d_app);
                        tbl->d_future_table->createRowMenu(&rowCtx);
                        checkMenuMnemonics(checkMenuMnemonics, &rowCtx,
                                           QStringLiteral("ContextMenu_Table_Row"));
                        QMenu selCtx(d_app);
                        tbl->d_future_table->createSelectionMenu(&selCtx);
                        checkMenuMnemonics(checkMenuMnemonics, &selCtx,
                                           QStringLiteral("ContextMenu_Table_Selection"));
                    } else if (auto *mat = qobject_cast<Matrix *>(aw);
                               mat && mat->d_future_matrix) {
                        QMenu matCtx(d_app);
                        mat->d_future_matrix->createMatrixMenu(&matCtx);
                        checkMenuMnemonics(checkMenuMnemonics, &matCtx,
                                           QStringLiteral("ContextMenu_Matrix"));
                        QMenu mSelCtx(d_app);
                        mat->d_future_matrix->createSelectionMenu(&mSelCtx);
                        checkMenuMnemonics(checkMenuMnemonics, &mSelCtx,
                                           QStringLiteral("ContextMenu_Matrix_Selection"));
                    }
                }
                if (QMenu *peListMenu = d_app->showListViewPopupMenuImpl()) {
                    checkMenuMnemonics(checkMenuMnemonics, peListMenu,
                                       QStringLiteral("ContextMenu_PE_List"));
                    delete peListMenu;
                }
            }
        }

        QWidget *primary = roots.first();
        outResult[QStringLiteral("ok")] = true;
        outResult[QStringLiteral("clean")] = problems.isEmpty();
        outResult[QStringLiteral("window")] =
                primary->objectName().isEmpty() ? primary->windowTitle() : primary->objectName();
        outResult[QStringLiteral("scanned_widgets")] = scannedWidgets;
        outResult[QStringLiteral("problem_count")] = problems.size();
        outResult[QStringLiteral("problems")] = problems;
        return true;
    }

    return false;
}

} // namespace rpc_internal
