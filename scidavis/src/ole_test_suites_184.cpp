/***************************************************************************
    File                 : ole_test_suites_184.cpp
    Project              : ToriGraph
    --------------------------------------------------------------------
    Description          : Regression suite 184: API catalog & schema validation
                           registration and roundtrip for app.list_style_presets,
                           app.save_style_preset, and app.delete_style_preset.
 ***************************************************************************/

#include "ole_test_common.h"

#include "ApplicationWindow.h"
#include "MultiLayer.h"
#include "PythonAutomationServer.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>

#include <cmath>
#include <iostream>

namespace {

int g184Failures = 0;

#define CHECK184(cond, msg)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::cerr << "[FAIL] " << msg << " (line " << __LINE__ << ")" << std::endl;            \
            ++g184Failures;                                                                        \
        }                                                                                          \
    } while (0)

struct AppWinGuard184
{
    ApplicationWindow *win = nullptr;
    explicit AppWinGuard184(ApplicationWindow *w) : win(w)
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
    ~AppWinGuard184()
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
};

QJsonObject callRpc184(PythonAutomationServer &srv, const QString &method, const QJsonObject &params)
{
    QJsonObject req;
    req[QStringLiteral("jsonrpc")] = QStringLiteral("2.0");
    req[QStringLiteral("id")] = 1;
    req[QStringLiteral("method")] = method;
    req[QStringLiteral("params")] = params;
    return srv.handleRpcRequest(req);
}

bool findParamInDescribe184(const QJsonArray &params, const QString &name, QJsonObject *outObj = nullptr)
{
    for (const QJsonValue &v : params) {
        const QJsonObject o = v.toObject();
        if (o.value(QStringLiteral("name")).toString() == name) {
            if (outObj)
                *outObj = o;
            return true;
        }
    }
    return false;
}

} // namespace

int runSuite184StylePresetCatalogAndSdkSync(ApplicationWindow *)
{
    std::cout << "Running Suite 184: style-preset RPC catalog registration, schema validation, "
                 "and roundtrip..."
              << std::endl;
    g184Failures = 0;

    const QString isolatedIni = QString::fromLocal8Bit(qgetenv("TORIGRAPH_SETTINGS_INI"));
    CHECK184(!isolatedIni.isEmpty()
                     && MultiLayer::userStylePresetsFilePath()
                             == QFileInfo(isolatedIni).absoluteFilePath()
                                     + QStringLiteral(".graph_style_presets.json"),
             "184: test settings must isolate presets from user GUI configuration");

    AppWinGuard184 w(new ApplicationWindow());
    PythonAutomationServer srv(w.win);

    // ---- 184a: supported_methods() & describe_api() parity for the 3 style-preset RPCs ----------
    const QStringList requiredMethods = {
        QStringLiteral("app.list_style_presets"),
        QStringLiteral("app.save_style_preset"),
        QStringLiteral("app.delete_style_preset"),
    };

    const QJsonObject supResp = callRpc184(srv, QStringLiteral("app.supported_methods"), QJsonObject());
    CHECK184(supResp.contains(QStringLiteral("result")), "184a: app.supported_methods failed");
    const QJsonArray supArr = supResp.value(QStringLiteral("result"))
                                      .toObject()
                                      .value(QStringLiteral("methods"))
                                      .toArray();
    QStringList supList;
    for (const QJsonValue &v : supArr)
        supList << v.toString();

    for (const QString &m : requiredMethods) {
        CHECK184(supList.contains(m),
                 ("184a: supported_methods missing " + m).toStdString());
        const QJsonObject dResp = callRpc184(
                srv, QStringLiteral("app.describe_api"),
                QJsonObject{ { QStringLiteral("method"), m } });
        CHECK184(dResp.contains(QStringLiteral("result")),
                 ("184a: describe_api failed for " + m).toStdString());
        const QJsonObject schema = dResp.value(QStringLiteral("result")).toObject();
        CHECK184(schema.value(QStringLiteral("method")).toString() == m,
                 ("184a: describe_api method mismatch for " + m).toStdString());
        CHECK184(schema.value(QStringLiteral("domain")).toString() == QStringLiteral("app"),
                 ("184a: describe_api domain mismatch for " + m).toStdString());
    }

    const QJsonObject allDesc = callRpc184(srv, QStringLiteral("app.describe_api"), QJsonObject());
    CHECK184(allDesc.value(QStringLiteral("result")).toObject().value(QStringLiteral("count")).toInt()
                     == supList.size(),
             "184a: describe_api total count must match supported_methods size");

    // Verify parameter schemas for save_style_preset and delete_style_preset
    {
        const QJsonObject saveSchema = callRpc184(
                srv, QStringLiteral("app.describe_api"),
                QJsonObject{ { QStringLiteral("method"), QStringLiteral("app.save_style_preset") } })
                                               .value(QStringLiteral("result"))
                                               .toObject();
        const QJsonArray saveParams = saveSchema.value(QStringLiteral("params")).toArray();
        QJsonObject pDpi, pWidth, pPaste;
        CHECK184(findParamInDescribe184(saveParams, QStringLiteral("id")),
                 "184a: save_style_preset schema missing id");
        CHECK184(findParamInDescribe184(saveParams, QStringLiteral("target_dpi"), &pDpi)
                         && pDpi.value(QStringLiteral("type")).toString() == QStringLiteral("int"),
                 "184a: save_style_preset target_dpi type must be int");
        CHECK184(findParamInDescribe184(saveParams, QStringLiteral("page_width_mm"), &pWidth)
                         && pWidth.value(QStringLiteral("type")).toString() == QStringLiteral("float"),
                 "184a: save_style_preset page_width_mm type must be float");
        CHECK184(findParamInDescribe184(saveParams, QStringLiteral("slide_paste_percent"), &pPaste)
                         && pPaste.value(QStringLiteral("default")).isNull(),
                 "184a: save_style_preset slide_paste_percent default must be null");

        const QJsonObject delSchema = callRpc184(
                srv, QStringLiteral("app.describe_api"),
                QJsonObject{ { QStringLiteral("method"), QStringLiteral("app.delete_style_preset") } })
                                              .value(QStringLiteral("result"))
                                              .toObject();
        const QJsonArray delParams = delSchema.value(QStringLiteral("params")).toArray();
        QJsonObject pId, pReset;
        CHECK184(findParamInDescribe184(delParams, QStringLiteral("id"), &pId)
                         && pId.value(QStringLiteral("required")).toBool(),
                 "184a: delete_style_preset id must be required");
        CHECK184(findParamInDescribe184(delParams, QStringLiteral("reset"), &pReset)
                         && pReset.value(QStringLiteral("type")).toString() == QStringLiteral("bool")
                         && !pReset.value(QStringLiteral("default")).toBool(true),
                 "184a: delete_style_preset reset must be bool=false");
    }

    // ---- 184b: validateParamsAgainstCatalogSchema() rejects bad parameter types (-32602) -------
    {
        const QJsonObject badDpi = callRpc184(
                srv, QStringLiteral("app.save_style_preset"),
                QJsonObject{ { QStringLiteral("id"), QStringLiteral("r2_bad_dpi") },
                             { QStringLiteral("target_dpi"), 600.5 } });
        CHECK184(badDpi.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toInt()
                         == -32602,
                 "184b: fractional target_dpi must fail schema validation with -32602");

        const QJsonObject badWidth = callRpc184(
                srv, QStringLiteral("app.save_style_preset"),
                QJsonObject{ { QStringLiteral("id"), QStringLiteral("r2_bad_width") },
                             { QStringLiteral("page_width_mm"), QStringLiteral("wide") } });
        CHECK184(badWidth.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toInt()
                         == -32602,
                 "184b: string page_width_mm must fail schema validation with -32602");

        const QJsonObject badBool = callRpc184(
                srv, QStringLiteral("app.save_style_preset"),
                QJsonObject{ { QStringLiteral("id"), QStringLiteral("r2_bad_bool") },
                             { QStringLiteral("bold_title"), QStringLiteral("maybe") } });
        CHECK184(badBool.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toInt()
                         == -32602,
                 "184b: non-bool bold_title must fail schema validation with -32602");

        const QJsonObject badDelId = callRpc184(
                srv, QStringLiteral("app.delete_style_preset"),
                QJsonObject{ { QStringLiteral("id"), 123 } });
        CHECK184(badDelId.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toInt()
                         == -32602,
                 "184b: numeric id in delete_style_preset must fail schema validation with -32602");

        const QJsonObject badReset = callRpc184(
                srv, QStringLiteral("app.delete_style_preset"),
                QJsonObject{ { QStringLiteral("id"), QStringLiteral("isij_85mm") },
                             { QStringLiteral("reset"), QStringLiteral("maybe") } });
        CHECK184(badReset.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toInt()
                         == -32602,
                 "184b: non-bool reset in delete_style_preset must fail schema validation with -32602");
    }

    // ---- 184c: save -> list -> update -> delete roundtrip -------------------------------------
    {
        const QString customId = QStringLiteral("r2_suite184_custom");
        const QJsonObject saveRes = callRpc184(
                srv, QStringLiteral("app.save_style_preset"),
                QJsonObject{ { QStringLiteral("id"), customId },
                             { QStringLiteral("name"), QStringLiteral("R2 Suite 184 Custom") },
                             { QStringLiteral("page_width_mm"), 95.0 },
                             { QStringLiteral("target_dpi"), 600 },
                             { QStringLiteral("curve_width"), 1.75 },
                             { QStringLiteral("symbol_size"), 9 },
                             { QStringLiteral("slide_paste_percent"), 125.0 } });
        CHECK184(saveRes.contains(QStringLiteral("result"))
                         && saveRes.value(QStringLiteral("result")).toObject().value(QStringLiteral("id")).toString()
                                 == customId,
                 "184c: app.save_style_preset failed");

        const QJsonObject listRes = callRpc184(srv, QStringLiteral("app.list_style_presets"), QJsonObject());
        CHECK184(listRes.contains(QStringLiteral("result")), "184c: app.list_style_presets failed");
        const QJsonArray presets = listRes.value(QStringLiteral("result"))
                                           .toObject()
                                           .value(QStringLiteral("presets"))
                                           .toArray();
        bool foundCustom = false;
        for (const QJsonValue &pv : presets) {
            const QJsonObject po = pv.toObject();
            if (po.value(QStringLiteral("id")).toString() == customId) {
                foundCustom = true;
                CHECK184(po.value(QStringLiteral("name")).toString() == QStringLiteral("R2 Suite 184 Custom"),
                         "184c: saved preset name mismatch");
                CHECK184(std::fabs(po.value(QStringLiteral("page_width_mm")).toDouble() - 95.0) < 1e-6,
                         "184c: saved page_width_mm mismatch");
                CHECK184(po.value(QStringLiteral("target_dpi")).toInt() == 600,
                         "184c: saved target_dpi mismatch");
                CHECK184(std::fabs(po.value(QStringLiteral("curve_width")).toDouble() - 1.75) < 1e-6,
                         "184c: saved curve_width mismatch");
                CHECK184(po.value(QStringLiteral("symbol_size")).toInt() == 9,
                         "184c: saved symbol_size mismatch");
                CHECK184(std::fabs(po.value(QStringLiteral("slide_paste_percent")).toDouble() - 125.0) < 1e-6,
                         "184c: saved slide_paste_percent mismatch");
                CHECK184(!po.value(QStringLiteral("built_in")).toBool(true),
                         "184c: custom preset must have built_in=false");
                break;
            }
        }
        CHECK184(foundCustom, "184c: saved custom preset not found in app.list_style_presets");

        const QJsonObject delRes = callRpc184(
                srv, QStringLiteral("app.delete_style_preset"),
                QJsonObject{ { QStringLiteral("id"), customId } });
        CHECK184(delRes.contains(QStringLiteral("result"))
                         && delRes.value(QStringLiteral("result")).toObject().value(QStringLiteral("ok")).toBool(),
                 "184c: app.delete_style_preset failed");

        const QJsonArray afterPresets = callRpc184(srv, QStringLiteral("app.list_style_presets"), QJsonObject())
                                                .value(QStringLiteral("result"))
                                                .toObject()
                                                .value(QStringLiteral("presets"))
                                                .toArray();
        bool stillExists = false;
        for (const QJsonValue &pv : afterPresets) {
            if (pv.toObject().value(QStringLiteral("id")).toString() == customId) {
                stillExists = true;
                break;
            }
        }
        CHECK184(!stillExists, "184c: deleted preset still present in app.list_style_presets");
    }

    if (g184Failures == 0)
        std::cout << "[PASS] Suite 184 passed." << std::endl;
    return g184Failures == 0 ? 0 : 1;
}
