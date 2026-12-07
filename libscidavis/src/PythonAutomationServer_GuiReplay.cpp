/***************************************************************************
    File                 : PythonAutomationServer_GuiReplay.cpp
    Project              : ToriGraph (SciDAVis)
    --------------------------------------------------------------------
    Description          : JSON-RPC methods gui.record_start / gui.record_stop /
                           gui.record_status / gui.replay (GuiEventRecorder)
 ***************************************************************************/
#include "PythonAutomationServer_Internal.h"

#include "GuiEventRecorder.h"

#include <QDir>
#include <QFileInfo>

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
        opt.screenshotTarget =
                optionalJsonString(params, QStringLiteral("screenshot_target"), opt.screenshotTarget);
        const bool check = optionalJsonBool(params, QStringLiteral("check"), true);

        GuiReplayResult res;
        {
            // The replayed operations are the user's: dialogs behave as for a person.
            RpcInteractiveWindow interactiveWindow;
            res = GuiEventRecorder::replay(d_app, rec, opt);
        }
        const QJsonObject resJson = res.toJson();
        if (!res.ok && check)
            throw RpcDispatchException(-32000, QStringLiteral("gui.replay: ") + res.error, resJson);
        for (auto it = resJson.constBegin(); it != resJson.constEnd(); ++it)
            outResult[it.key()] = it.value();
        return true;
    }

    return false;
}

} // namespace rpc_internal
