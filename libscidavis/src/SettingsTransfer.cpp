/***************************************************************************
    File                 : SettingsTransfer.cpp
    Project              : ToriGraph
    Description          : Export / import / reset of all user settings and lab defaults.
 ***************************************************************************/
#include "SettingsTransfer.h"

#include "ApplicationWindow.h"
#include "Graph.h"
#include "I18nJapanese.h"
#include "MultiLayer.h"
#include "SafeModalDialog.h"
#include "ShortcutManager.h"

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDate>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonDocument>
#include <QList>
#include <QLocale>
#include <QMessageBox>
#include <QPair>
#include <QPointer>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QStringList>
#include <QTemporaryFile>

#include <mutex>

namespace {

const char *const kLabGroup = "LabDefaults";
const char *const kLabAppliedPrefix = "LabDefaults/Applied/";
//! User presets kept in a JSON file of their own, and the key under which that file travels
//! inside an exported INI file.
struct PresetsFile
{
    const char *key;
    QString (*path)();
};
const PresetsFile kPresetsFiles[] = {
    { "GraphStylePresets/JsonBase64", &MultiLayer::userStylePresetsFilePath },
    { "AxisFramePresets/JsonBase64", &Graph::userFramePresetsFilePath },
};

bool s_saveSuppressed = false;

void registerSettingsTransferTranslations()
{
    static std::once_flag s_once;
    std::call_once(s_once, []() {
        auto reg = [](const char *en, const char *ja) {
            ToriGraphFullJapaneseTranslator::registerExtraTranslation(QString::fromUtf8(en),
                                                                      QString::fromUtf8(ja));
        };
        reg("E&xport Settings...", "設定を書き出す(&X)...");
        reg("&Import Settings...", "設定を読み込む(&I)...");
        reg("Reset Settin&gs...", "設定を初期化(&G)...");
        reg("Save all ToriGraph settings to an INI file (to back up or copy to another PC)",
            "ToriGraph のすべての設定を INI ファイルに書き出します(控えや別の PC への移行用)");
        reg("Read settings from an INI file written by Export Settings",
            "「設定を書き出す」で作った INI ファイルから設定を読み込みます");
        reg("Erase all ToriGraph settings and return to the defaults (takes effect after restart)",
            "ToriGraph の設定をすべて消して既定に戻します(再起動後に反映)");
        reg("Export Settings", "設定を書き出す");
        reg("Import Settings", "設定を読み込む");
        reg("Reset Settings", "設定を初期化");
        reg("Settings File", "設定ファイル");
        reg("Export, import or reset all settings", "設定の書き出し・読み込み・初期化");
        reg("INI files (*.ini);;All files (*)", "INI ファイル (*.ini);;すべてのファイル (*)");
        reg("%1 settings were written to\n%2", "%1 件の設定を書き出しました。\n%2");
        reg("The settings could not be written:\n%1", "設定を書き出せませんでした。\n%1");
        reg("The settings could not be read:\n%1", "設定を読み込めませんでした。\n%1");
        reg("Read the settings in\n%1\n\nSettings found in the file replace your current ones. "
            "Continue?",
            "次のファイルの設定を読み込みます。\n%1\n\nファイルにある設定は今の設定を上書きします。続けますか?");
        reg("Settings were recently reset or imported in this session and will finish "
            "taking effect after restarting ToriGraph.\n\n"
            "Export the currently stored settings on disk anyway?",
            "このセッションで設定が初期化または読み込まれたため、再起動後に反映が完了します。\n\n"
            "現在ディスクに保存されている設定をそのまま書き出しますか?");
        reg("%1 settings were read and applied live (language, theme colors, fonts, "
            "numeric format, and auto-save).\n\n"
            "Window dock positions and startup scripting engine settings take effect on "
            "the next launch.",
            "%1 件の設定を読み込み、即時反映しました(言語・テーマ色・フォント・数値書式・自動保存)。\n\n"
            "ドックウィンドウの配置と起動時スクリプトエンジンの設定は次回起動時に反映されます。");
        reg("Erase all ToriGraph settings (recent files, preferences, window layout, "
            "style presets chosen as default...) and return to the defaults?\n\n"
            "Projects and data files are not touched. This cannot be undone; use "
            "Export Settings first if you may want them back.",
            "ToriGraph の設定(最近使ったファイル、オプション、ウィンドウの配置、既定のスタイルプリセットなど)を"
            "すべて消して既定に戻しますか?\n\nプロジェクトやデータのファイルは消えません。元に戻せないので、"
            "必要なら先に「設定を書き出す」で控えを取ってください。");
        reg("The settings were erased. Restart ToriGraph to start with the defaults.",
            "設定を消去しました。ToriGraph を再起動すると既定の状態で始まります。");
        reg("The file contains no settings.", "ファイルに設定がありません。");
        reg("The file does not exist.", "ファイルがありません。");
        reg("The file is not a valid INI file.", "INI ファイルとして読めません。");
        reg("Could not save imported settings.", "読み込んだ設定を保存できませんでした。");
    });
}

QString trST(const char *s)
{
    registerSettingsTransferTranslations();
    return QObject::tr(s);
}

bool isBookkeepingKey(const QString &key)
{
    return key == QLatin1String(kLabGroup) || key.startsWith(QLatin1String(kLabGroup) + QLatin1Char('/'));
}

//! Compares a stored value with one read from an INI file (the INI side is usually a
//! string, the native side may be an int or bool written back by the application).
bool sameSettingValue(const QVariant &a, const QVariant &b)
{
    if (a.type() == QVariant::StringList || b.type() == QVariant::StringList)
        return a.toStringList() == b.toStringList();
    if (a.type() == QVariant::ByteArray || b.type() == QVariant::ByteArray)
        return a.toByteArray() == b.toByteArray();
    if (a.canConvert<QString>() && b.canConvert<QString>())
        return a.toString() == b.toString();
    return a == b;
}

const PresetsFile *presetsFileOfKey(const QString &key)
{
    for (const PresetsFile &pf : kPresetsFiles) {
        if (key == QLatin1String(pf.key))
            return &pf;
    }
    return nullptr;
}

//! The presets files belong to the application's own settings only. A QSettings object
//! created elsewhere (tests, tools converting an INI file) must neither read, overwrite nor delete
//! the real per-user presets files, so it gets an empty path here.
QString presetsPathFor(const QSettings &s, const PresetsFile &pf)
{
    if (&s != &ApplicationWindow::getSettings())
        return QString();
    return pf.path();
}

//! The JSON text stored under a presets key, empty if it is damaged.
QByteArray presetsJsonFrom(const QVariant &value)
{
    const QByteArray json = QByteArray::fromBase64(value.toString().toLatin1());
    return QJsonDocument::fromJson(json).isNull() ? QByteArray() : json;
}

//! The built-in defaults as ApplicationWindow::saveSettings() writes them at every exit (suite
//! 226m compares the two). A stored value equal to one of these was not changed by the user.
bool isBuiltInDefault(const QString &key, const QVariant &value)
{
    static const struct
    {
        const char *key;
        const char *value; //!< lists joined with '|'
    } kDefaults[] = {
        { "General/AutoSearchUpdates", "false" },
        { "General/ShowWindowsPolicy", "1" },
        { "General/TabbedWorkspaceView", "true" },
        { "General/WorkspaceLayoutMode", "tabbed" },
        { "General/SplitWorkspaceLeftRatio", "0.4" },
        { "General/UiStyle", "origin" },
        { "General/Style", "" },
        { "General/AutoSave", "true" },
        { "General/AutoSaveTime", "15" },
        { "General/UndoLimit", "50" },
        { "General/ScriptingLang", "muParser" },
        { "General/LocaleUseGroupSeparator", "false" },
        { "General/DecimalDigits", "6" },
        { "General/DefaultNumericFormat", "g" },
        { "General/Font", "Arial|12|50|0" },
        { "General/Dialogs/ExtendedOpenDialog", "true" },
        { "General/Dialogs/ExtendedExportDialog", "true" },
        { "General/Dialogs/ExtendedImportAsciiDialog", "false" },
        { "General/Dialogs/ExtendedPlotDialog", "true" },
        { "General/Dialogs/AddRemoveCurves/Width", "700" },
        { "General/Dialogs/AddRemoveCurves/Height", "400" },
        { "General/Dialogs/AddRemoveCurves/ShowCurrentFolder", "false" },
        { "General/Colors/Workspace", "#ffe8edf4" },
        { "General/Colors/Panels", "#ffffffff" },
        { "General/Colors/PanelsText", "#ff000000" },
        { "General/Paths/LockToolbars", "false" },
        { "UserFunctions/FitFunctions", "" },
        { "UserFunctions/SurfaceFunctions", "" },
        { "UserFunctions/xFunctions", "" },
        { "UserFunctions/yFunctions", "" },
        { "UserFunctions/rFunctions", "" },
        { "UserFunctions/thetaFunctions", "" },
        { "Confirmations/Folder", "true" },
        { "Confirmations/Table", "true" },
        { "Confirmations/Matrix", "true" },
        { "Confirmations/Plot2D", "true" },
        { "Confirmations/Plot3D", "true" },
        { "Confirmations/Note", "true" },
        { "Tables/DisplayComments", "true" },
        { "Tables/Fonts", "Arial|12|50|0|Arial|12|50|0" },
        { "Tables/Colors/Background", "#ffffffff" },
        { "Tables/Colors/Text", "#ff000000" },
        { "Tables/Colors/Header", "#ff000000" },
        { "2DPlots/General/Title", "false" },
        { "2DPlots/General/AllAxes", "true" },
        { "2DPlots/General/CanvasFrame", "false" },
        { "2DPlots/General/CanvasFrameWidth", "0" },
        { "2DPlots/General/Margin", "14" },
        { "2DPlots/General/AxesBackbones", "true" },
        { "2DPlots/General/AxesLineWidth", "1" },
        { "2DPlots/General/Autoscale", "true" },
        { "2DPlots/General/AutoScaleFonts", "false" },
        { "2DPlots/General/AutoResizeLayers", "true" },
        { "2DPlots/General/Antialiasing", "true" },
        { "2DPlots/General/DataInFront", "true" },
        { "2DPlots/General/ScaleLayersOnPrint", "false" },
        { "2DPlots/General/PrintCropmarks", "false" },
        { "2DPlots/General/Fonts",
          "Arial|22|50|0|Arial|20|50|0|Arial|18|50|0|Arial|22|50|0" },
        { "2DPlots/Curves/Style", "2" },
        { "2DPlots/Curves/LineWidth", "2" },
        { "2DPlots/Curves/SymbolSize", "9" },
        { "2DPlots/Ticks/MajTicksStyle", "3" },
        { "2DPlots/Ticks/MinTicksStyle", "3" },
        { "2DPlots/Ticks/MinTicksLength", "2" },
        { "2DPlots/Ticks/MajTicksLength", "4" },
        { "2DPlots/Ticks/LineWidth", "0" },
        { "2DPlots/Legend/FrameStyle", "0" },
        { "2DPlots/Legend/TextColor", "#ff000000" },
        { "2DPlots/Legend/BackgroundColor", "#00ffffff" },
        { "2DPlots/Legend/Transparency", "0" },
        { "2DPlots/Arrows/Width", "1" },
        { "2DPlots/Arrows/Color", "#ff000000" },
        { "2DPlots/Arrows/HeadLength", "4" },
        { "2DPlots/Arrows/HeadAngle", "45" },
        { "2DPlots/Arrows/HeadFill", "true" },
        { "2DPlots/Arrows/LineStyle", "SolidLine" },
        { "2DPlots/LastGraphSettings/HasSettings", "false" },
        { "3DPlots/Legend", "true" },
        { "3DPlots/Projection", "false" },
        { "3DPlots/Antialiasing", "true" },
        { "3DPlots/Resolution", "1" },
        { "3DPlots/Orthogonal", "false" },
        { "3DPlots/Autoscale", "true" },
        { "3DPlots/Fonts", "Arial|14|50|0|Arial|10|50|0|Arial|12|50|0" },
        { "3DPlots/Colors/MaxData", "blue" },
        { "3DPlots/Colors/Labels", "#000000" },
        { "3DPlots/Colors/Mesh", "#000000" },
        { "3DPlots/Colors/Grid", "#000000" },
        { "3DPlots/Colors/MinData", "red" },
        { "3DPlots/Colors/Numbers", "#000000" },
        { "3DPlots/Colors/Axes", "#000000" },
        { "3DPlots/Colors/Background", "#ffffff" },
        { "Fitting/OutputPrecision", "4" },
        { "Fitting/PasteResultsToPlot", "true" },
        { "Fitting/WriteResultsToLog", "true" },
        { "Fitting/GenerateFunction", "true" },
        { "Fitting/Points", "100" },
        { "Fitting/GeneratePeakCurves", "true" },
        { "Fitting/PeaksColor", "#ff00ff00" },
        { "Fitting/ScaleErrors", "false" },
        { "Fitting/TwoPointsLinearFit", "true" },
        { "ImportASCII/ColumnSeparator", "\\t" },
        { "ImportASCII/IgnoreLines", "0" },
        { "ImportASCII/RenameColumns", "true" },
        { "ImportASCII/StripSpaces", "false" },
        { "ImportASCII/SimplifySpaces", "false" },
        { "ImportASCII/AsciiFileTypeFilter", "*" },
        { "ImportASCII/AsciiImportLocale", "C" },
        { "ImportASCII/ConvertToNumeric", "true" },
        { "ExportImage/ImageFileTypeFilter", ".png" },
        { "ExportImage/ExportTransparency", "false" },
        { "ExportImage/ImageQuality", "100" },
        { "ExportImage/Resolution", "600" },
        { "ExportImage/ExportColor", "true" },
        { "ExportImage/ExportPageSize", "30" },
        { "ExportImage/KeepAspect", "true" },
        { "ExportImage/Orientation", "1" },
    };
    // value.toString() is empty for a list of several entries
    const QString text = (value.type() == QVariant::StringList || value.type() == QVariant::List)
            ? value.toStringList().join(QLatin1Char('|'))
            : value.toString();
    const QString systemLocale = QLocale::system().name();
    if (key == QLatin1String("General/Language"))
        return text == systemLocale.section(QLatin1Char('_'), 0, 0);
    if (key == QLatin1String("General/Locale"))
        return text == systemLocale;
    for (const auto &d : kDefaults) {
        if (key == QLatin1String(d.key))
            return text == QLatin1String(d.value);
    }
    return false;
}

class SettingsActionHub : public QObject
{
public:
    explicit SettingsActionHub(ApplicationWindow *app) : QObject(app), d_app(app)
    {
        setObjectName(QStringLiteral("SettingsTransferActionHub"));
        if (qApp)
            qApp->installEventFilter(this);
    }
    QAction *actions[SettingsTransfer::ActCount] = { nullptr, nullptr, nullptr };

    void retranslate()
    {
        static const char *const kText[SettingsTransfer::ActCount] = {
            "E&xport Settings...", "&Import Settings...", "Reset Settin&gs..."
        };
        static const char *const kTip[SettingsTransfer::ActCount] = {
            "Save all ToriGraph settings to an INI file (to back up or copy to another PC)",
            "Read settings from an INI file written by Export Settings",
            "Erase all ToriGraph settings and return to the defaults (takes effect after restart)"
        };
        for (int i = 0; i < SettingsTransfer::ActCount; ++i) {
            if (!actions[i])
                continue;
            actions[i]->setText(trST(kText[i]));
            actions[i]->setToolTip(trST(kTip[i]));
            actions[i]->setStatusTip(trST(kTip[i]));
        }
    }

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override
    {
        if (ev && ev->type() == QEvent::LanguageChange && obj == qApp)
            retranslate();
        return QObject::eventFilter(obj, ev);
    }

private:
    QPointer<ApplicationWindow> d_app;
};

SettingsActionHub *actionHub(ApplicationWindow *app)
{
    if (!app)
        return nullptr;
    if (auto *hub = app->findChild<SettingsActionHub *>(
                QStringLiteral("SettingsTransferActionHub"), Qt::FindDirectChildrenOnly))
        return hub;
    return new SettingsActionHub(app);
}

} // namespace

QString SettingsTransfer::labDefaultsFileName()
{
    return QStringLiteral("torigraph-lab-defaults.ini");
}

QString SettingsTransfer::labDefaultsPath()
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(labDefaultsFileName());
}

bool SettingsTransfer::isPersonalKey(const QString &key)
{
    QString k = key.trimmed();
    while (k.startsWith(QLatin1Char('/')))
        k.remove(0, 1);
    if (k.isEmpty())
        return false;

    static const char *const kExactKeys[] = {
        "General/RecentProjects",
        "General/Paths/WorkingDir",
        "General/Paths/ASCII",
        "General/Paths/Images",
        "General/Paths/TemplatesDir",
        "General/Paths/HelpFile",
        "General/Paths/FitPlugins",
        "PptxExport/LastPath",
        "PptxExport/LastProjectId",
        "General/DockWindows",
        "General/OriginStyleDockWindows",
        "General/ExplorerSplitter",
        "AutoUpdate/RequireCodeSignature",
        "AutoUpdate/AllowUnverifiedInstall",
        "AutoUpdate/FeedUrl",
        "AutoUpdate/ExpectedSignerSubject",
    };
    for (const char *exact : kExactKeys) {
        if (k.compare(QLatin1String(exact), Qt::CaseInsensitive) == 0)
            return true;
    }

    if (k.compare(QLatin1String("General/ProjectWindow"), Qt::CaseInsensitive) == 0
        || k.startsWith(QLatin1String("General/ProjectWindow/"), Qt::CaseInsensitive)) {
        return true;
    }
    if (k.compare(QLatin1String("Geometry"), Qt::CaseInsensitive) == 0
        || k.startsWith(QLatin1String("Geometry/"), Qt::CaseInsensitive)) {
        return true;
    }
    if (k.contains(QLatin1String("/LastTableWindow/"), Qt::CaseInsensitive)
        || k.endsWith(QLatin1String("/LastTableWindow"), Qt::CaseInsensitive)
        || k.startsWith(QLatin1String("LastTableWindow/"), Qt::CaseInsensitive)) {
        return true;
    }
    if (k.contains(QLatin1String("/LastGraphWindow/"), Qt::CaseInsensitive)
        || k.endsWith(QLatin1String("/LastGraphWindow"), Qt::CaseInsensitive)
        || k.startsWith(QLatin1String("LastGraphWindow/"), Qt::CaseInsensitive)) {
        return true;
    }
    if (k.startsWith(QLatin1String("PptxExport/ProjectPaths/"), Qt::CaseInsensitive))
        return true;
    if (k.startsWith(QLatin1String("AutoUpdate/LastCheck"), Qt::CaseInsensitive))
        return true;

    return false;
}

int SettingsTransfer::exportToIni(QSettings &src, const QString &path, QString *error)
{
    if (path.trimmed().isEmpty()) {
        if (error)
            *error = QStringLiteral("empty path");
        return -1;
    }
    src.sync();
    const QFileInfo fi(path);
    if (!fi.dir().exists())
        QDir().mkpath(fi.dir().absolutePath());
    QString tmpPath;
    {
        // Only reserves a unique name. close() keeps the native handle, and while it is open
        // Windows refuses the rename with which QSettings::sync() replaces the file, so the
        // object must be gone before QSettings uses the path.
        QTemporaryFile tmpFile(
                QDir(fi.absolutePath()).filePath(QStringLiteral("torigraph-export-XXXXXX.ini")));
        tmpFile.setAutoRemove(false);
        if (!tmpFile.open()) {
            if (error)
                *error = QStringLiteral("cannot write '%1'").arg(path);
            return -1;
        }
        tmpPath = tmpFile.fileName();
    }
    struct TempFileGuard {
        QString path;
        ~TempFileGuard()
        {
            if (!path.isEmpty())
                QFile::remove(path);
        }
    } tmpGuard { tmpPath };
    int n = 0;
    {
        QSettings out(tmpPath, QSettings::IniFormat);
        out.clear();
        for (const QString &key : src.allKeys()) {
            if (isBookkeepingKey(key) || isPersonalKey(key))
                continue;
            out.setValue(key, src.value(key));
            ++n;
        }
        // the user's presets live in separate JSON files; carry them along (C5-5)
        for (const PresetsFile &presets : kPresetsFiles) {
            const QString presetsFile = presetsPathFor(src, presets);
            QFile pf(presetsFile);
            if (!presetsFile.isEmpty() && pf.exists() && pf.open(QIODevice::ReadOnly)) {
                const QByteArray json = pf.readAll();
                pf.close();
                if (!json.isEmpty()) {
                    out.setValue(QLatin1String(presets.key), QString::fromLatin1(json.toBase64()));
                    ++n;
                }
            }
        }
        out.sync();
        if (out.status() != QSettings::NoError) {
            if (error)
                *error = QStringLiteral("cannot write '%1'").arg(path);
            return -1;
        }
    }
    // Replace the target atomically so the original file survives any failure.
    QFile tf(tmpPath);
    if (!tf.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("cannot write '%1'").arg(path);
        return -1;
    }
    QSaveFile sf(fi.absoluteFilePath());
    if (!sf.open(QIODevice::WriteOnly)) {
        tf.close();
        if (error)
            *error = QStringLiteral("cannot write '%1'").arg(path);
        return -1;
    }
    bool copyOk = true;
    char buf[65536];
    for (;;) {
        const qint64 got = tf.read(buf, sizeof(buf));
        if (got < 0) {
            copyOk = false;
            break;
        }
        if (got == 0)
            break;
        if (sf.write(buf, got) != got) {
            copyOk = false;
            break;
        }
    }
    tf.close();
    if (!copyOk) {
        sf.cancelWriting();
        if (error)
            *error = QStringLiteral("cannot replace '%1'").arg(path);
        return -1;
    }
    if (!sf.flush() || !sf.commit()) {
        if (error)
            *error = QStringLiteral("cannot replace '%1'").arg(path);
        return -1;
    }
    return n;
}

int SettingsTransfer::importFromIni(QSettings &dst, const QString &path, QString *error)
{
    if (!QFileInfo(path).isFile()) {
        if (error)
            *error = trST("The file does not exist.");
        return -1;
    }
    QSettings in(path, QSettings::IniFormat);
    if (in.status() != QSettings::NoError) {
        if (error)
            *error = trST("The file is not a valid INI file.");
        return -1;
    }
    const QStringList keys = in.allKeys();
    int n = 0;
    struct PendingPresets {
        QString path;
        QByteArray json;
        bool existed = false;
        QByteArray prevBytes;
    };
    QList<PendingPresets> pendingPresets;
    QList<QPair<QString, QVariant>> pendingValues;
    for (const QString &key : keys) {
        if (isBookkeepingKey(key) || isPersonalKey(key))
            continue;
        if (const PresetsFile *presets = presetsFileOfKey(key)) {
            PendingPresets p;
            p.json = presetsJsonFrom(in.value(key));
            p.path = presetsPathFor(dst, *presets);
            if (!p.json.isEmpty() && !p.path.isEmpty())
                pendingPresets.append(p);
            continue;
        }
        pendingValues.append(qMakePair(key, in.value(key)));
    }
    if (pendingValues.isEmpty() && pendingPresets.isEmpty()) {
        if (error)
            *error = trST("The file contains no settings.");
        return -1;
    }
    for (PendingPresets &p : pendingPresets) {
        p.existed = QFileInfo(p.path).isFile();
        if (!p.existed)
            continue;
        QFile prevFile(p.path);
        if (prevFile.open(QIODevice::ReadOnly))
            p.prevBytes = prevFile.readAll();
        if (!prevFile.isOpen() || prevFile.error() != QFileDevice::NoError) {
            qWarning("SettingsTransfer::importFromIni: refusing to overwrite unreadable presets "
                     "file '%s'.",
                     qPrintable(p.path));
            if (error) {
                *error = trST("Could not save imported settings.")
                        + QStringLiteral(" (existing presets file could not be read)");
            }
            return -1;
        }
    }
    // Puts back the first \a count presets files; returns a note about what did not work.
    auto rollbackPresets = [&pendingPresets](int count) -> QString {
        QString note;
        for (int i = 0; i < count; ++i) {
            const PendingPresets &p = pendingPresets.at(i);
            if (p.existed) {
                QSaveFile restoreSf(p.path);
                if (!restoreSf.open(QIODevice::WriteOnly)
                    || restoreSf.write(p.prevBytes) != p.prevBytes.size()
                    || !restoreSf.flush() || !restoreSf.commit()) {
                    qWarning("SettingsTransfer::importFromIni: failed to restore '%s'.",
                             qPrintable(p.path));
                    note = QStringLiteral(" (failed to restore previous presets file)");
                }
            } else if (QFile::exists(p.path) && !QFile::remove(p.path)) {
                qWarning("SettingsTransfer::importFromIni: failed to remove '%s' during rollback.",
                         qPrintable(p.path));
                note = QStringLiteral(" (failed to remove imported presets file)");
            }
        }
        return note;
    };
    for (int i = 0; i < pendingPresets.size(); ++i) {
        const PendingPresets &p = pendingPresets.at(i);
        QDir().mkpath(QFileInfo(p.path).absolutePath());
        QSaveFile sf(p.path);
        if (!sf.open(QIODevice::WriteOnly) || sf.write(p.json) != p.json.size()
            || !sf.flush() || !sf.commit()) {
            const QString note = rollbackPresets(i);
            if (error)
                *error = trST("Could not save imported settings.") + note;
            return -1;
        }
        ++n;
    }
    struct PrevSettingEntry {
        QString key;
        bool existed = false;
        QVariant value;
    };
    QList<PrevSettingEntry> prevValues;
    prevValues.reserve(pendingValues.size());
    for (const auto &kv : pendingValues) {
        PrevSettingEntry entry;
        entry.key = kv.first;
        entry.existed = dst.contains(kv.first);
        if (entry.existed)
            entry.value = dst.value(kv.first);
        prevValues.append(entry);
    }
    for (const auto &kv : pendingValues) {
        dst.setValue(kv.first, kv.second);
        ++n;
    }
    dst.sync();
    if (dst.status() != QSettings::NoError) {
        for (int i = prevValues.size() - 1; i >= 0; --i) {
            const PrevSettingEntry &entry = prevValues.at(i);
            if (entry.existed)
                dst.setValue(entry.key, entry.value);
            else
                dst.remove(entry.key);
        }
        const QString rollbackNote = rollbackPresets(pendingPresets.size());
        if (error)
            *error = trST("Could not save imported settings.") + rollbackNote;
        return -1;
    }
    return n;
}

void SettingsTransfer::resetAll(QSettings &s)
{
    s.clear();
    s.sync();
    for (const PresetsFile &presets : kPresetsFiles) {
        const QString presetPath = presetsPathFor(s, presets);
        if (!presetPath.isEmpty() && QFile::exists(presetPath))
            QFile::remove(presetPath);
    }
}

int SettingsTransfer::applyLabDefaults(QSettings &user, const QString &labIniPath)
{
    if (labIniPath.isEmpty() || !QFileInfo(labIniPath).isFile())
        return 0;
    QSettings lab(labIniPath, QSettings::IniFormat);
    if (lab.status() != QSettings::NoError)
        return 0;
    int written = 0;
    for (const QString &key : lab.allKeys()) {
        if (isBookkeepingKey(key) || isPersonalKey(key))
            continue;
        if (const PresetsFile *presets = presetsFileOfKey(key)) {
            const QString presetPath = presetsPathFor(user, *presets);
            if (!presetPath.isEmpty() && !QFile::exists(presetPath)) {
                const QByteArray json = presetsJsonFrom(lab.value(key));
                if (!json.isEmpty()) {
                    QDir().mkpath(QFileInfo(presetPath).absolutePath());
                    QSaveFile sf(presetPath);
                    if (sf.open(QIODevice::WriteOnly) && sf.write(json) == json.size()
                        && sf.flush() && sf.commit())
                        ++written;
                }
            }
            continue;
        }
        const QVariant labValue = lab.value(key);
        const QString appliedKey = QLatin1String(kLabAppliedPrefix) + key;
        bool write = false;
        bool note = false;
        if (!user.contains(key)) {
            write = true;
        } else if (!sameSettingValue(user.value(key), labValue)) {
            // still the value seeded from an earlier lab file: follow the revised file; still the
            // built-in default, which every exit stores: the user has not set it
            const bool known = user.contains(appliedKey);
            write = known ? sameSettingValue(user.value(key), user.value(appliedKey))
                          : isBuiltInDefault(key, user.value(key));
            // The user's own value stays, also when it becomes the built-in one later.
            note = !known;
        }
        if (write) {
            user.setValue(key, labValue);
            ++written;
        }
        if (write || note)
            user.setValue(appliedKey, labValue);
    }
    if (written > 0)
        user.sync();
    return written;
}

bool SettingsTransfer::saveSuppressed()
{
    return s_saveSuppressed;
}

void SettingsTransfer::setSaveSuppressed(bool on)
{
    s_saveSuppressed = on;
}

QAction *SettingsTransfer::action(ApplicationWindow *app, ActionId id)
{
    SettingsActionHub *hub = actionHub(app);
    if (!hub || id < 0 || id >= ActCount)
        return nullptr;
    if (!hub->actions[id]) {
        static const char *const kObj[ActCount] = { "actionSettingsExport", "actionSettingsImport",
                                                    "actionSettingsReset" };
        auto *a = new QAction(app);
        a->setObjectName(QString::fromLatin1(kObj[id]));
        QPointer<ApplicationWindow> appPtr(app);
        QObject::connect(a, &QAction::triggered, app, [appPtr, id]() {
            if (!appPtr)
                return;
            if (id == ActExport)
                SettingsTransfer::exportInteractive(appPtr);
            else if (id == ActImport)
                SettingsTransfer::importInteractive(appPtr);
            else
                SettingsTransfer::resetInteractive(appPtr);
        });
        hub->actions[id] = a;
        hub->retranslate();
    }
    return hub->actions[id];
}

void SettingsTransfer::exportInteractive(ApplicationWindow *app)
{
    QPointer<ApplicationWindow> callerGuard(app);
    if (!callerGuard)
        return;
    if (saveSuppressed()) {
        const auto ans = SafeModal::question(
                callerGuard.data(), trST("Export Settings"),
                trST("Settings were recently reset or imported in this session and will finish "
                     "taking effect after restarting ToriGraph.\n\n"
                     "Export the currently stored settings on disk anyway?"),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (!callerGuard || ans != QMessageBox::Yes)
            return;
    } else {
        callerGuard->saveSettings(); // write the current in-memory state first
    }
    QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (dir.isEmpty())
        dir = QDir::homePath();
    const QString suggested = QDir(dir).filePath(
            QStringLiteral("ToriGraph-settings-%1.ini")
                    .arg(QDate::currentDate().toString(QStringLiteral("yyyyMMdd"))));
    const QString path = SafeModal::getSaveFileName(
            callerGuard.data(), trST("Export Settings"), suggested,
            trST("INI files (*.ini);;All files (*)"));
    if (!callerGuard || path.isEmpty())
        return;
    QString err;
    const int n = exportToIni(ApplicationWindow::getSettings(), path, &err);
    if (n < 0) {
        SafeModal::warning(callerGuard.data(), trST("Export Settings"),
                           trST("The settings could not be written:\n%1").arg(err));
        return;
    }
    SafeModal::information(callerGuard.data(), trST("Export Settings"),
                           trST("%1 settings were written to\n%2")
                                   .arg(n)
                                   .arg(QDir::toNativeSeparators(path)));
}

void SettingsTransfer::importInteractive(ApplicationWindow *app)
{
    QPointer<ApplicationWindow> callerGuard(app);
    if (!callerGuard)
        return;
    QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (dir.isEmpty())
        dir = QDir::homePath();
    const QString path = SafeModal::getOpenFileName(
            callerGuard.data(), trST("Import Settings"), dir,
            trST("INI files (*.ini);;All files (*)"));
    if (!callerGuard || path.isEmpty())
        return;
    if (SafeModal::question(callerGuard.data(), trST("Import Settings"),
                            trST("Read the settings in\n%1\n\nSettings found in the file "
                                 "replace your current ones. Continue?")
                                    .arg(QDir::toNativeSeparators(path)),
                            QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
        != QMessageBox::Yes)
        return;
    if (!callerGuard)
        return;
    QString err;
    const int n = importFromIni(ApplicationWindow::getSettings(), path, &err);
    if (n < 0) {
        SafeModal::warning(callerGuard.data(), trST("Import Settings"),
                           trST("The settings could not be read:\n%1").arg(err));
        return;
    }
    setSaveSuppressed(true);
    bool graphDefaults = false;
    for (const QString &key : QSettings(path, QSettings::IniFormat).allKeys())
        graphDefaults |= key.startsWith(QLatin1String("2DPlots/")) && !isPersonalKey(key);
    bool appliedToCaller = false;
    auto applyLiveToWindow = [graphDefaults](ApplicationWindow *aw, bool isPrimary) {
        if (!aw)
            return;
        const QString prevLang = aw->appLanguage;
        const bool prevAutoSave = aw->autoSave;
        const int prevAutoSaveTime = aw->autoSaveTime;
        aw->readSettings(/*restoreWindowLayout=*/false);
        const bool newAutoSave = aw->autoSave;
        const int newAutoSaveTime = aw->autoSaveTime;
        aw->applyUserSettings(/*resetScriptingLang=*/isPrimary);
        if (!aw->appLanguage.isEmpty() && aw->appLanguage != prevLang)
            aw->switchToLanguage(aw->appLanguage);
        aw->autoSave = prevAutoSave;
        aw->autoSaveTime = prevAutoSaveTime;
        aw->setSaveSettings(newAutoSave, newAutoSaveTime);
        ToriShortcuts::applySavedOverrides(aw);
        // The look of a graph open now must not replace the imported one at exit.
        if (graphDefaults)
            aw->setProperty("_tg_imported_graph_defaults", true);
    };
    // Applying the settings deletes menus and other top-level widgets: find the windows first.
    QList<QPointer<ApplicationWindow>> windows;
    for (QWidget *tlw : QApplication::topLevelWidgets()) {
        if (auto *aw = qobject_cast<ApplicationWindow *>(tlw))
            windows << aw;
    }
    for (const QPointer<ApplicationWindow> &aw : windows) {
        const bool isCaller = aw && aw == callerGuard;
        applyLiveToWindow(aw.data(), isCaller);
        if (isCaller)
            appliedToCaller = true;
    }
    if (!appliedToCaller && callerGuard)
        applyLiveToWindow(callerGuard.data(), true);
    // The windows hold the imported settings now: later changes are stored as usual.
    setSaveSuppressed(false);
    ApplicationWindow::getSettings().sync();
    if (!callerGuard)
        return;
    SafeModal::information(
            callerGuard.data(), trST("Import Settings"),
            trST("%1 settings were read and applied live (language, theme colors, fonts, "
                 "numeric format, and auto-save).\n\n"
                 "Window dock positions and startup scripting engine settings take effect on "
                 "the next launch.")
                    .arg(n));
}

void SettingsTransfer::resetInteractive(ApplicationWindow *app)
{
    QPointer<ApplicationWindow> callerGuard(app);
    if (!callerGuard)
        return;
    if (SafeModal::warning(
                callerGuard.data(), trST("Reset Settings"),
                trST("Erase all ToriGraph settings (recent files, preferences, window layout, "
                     "style presets chosen as default...) and return to the defaults?\n\n"
                     "Projects and data files are not touched. This cannot be undone; use "
                     "Export Settings first if you may want them back."),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
        != QMessageBox::Yes)
        return;
    if (!callerGuard)
        return;
    resetAll(ApplicationWindow::getSettings());
    setSaveSuppressed(true);
    SafeModal::information(
            callerGuard.data(), trST("Reset Settings"),
            trST("The settings were erased. Restart ToriGraph to start with the defaults."));
}
