#include "ole_test_common.h"
#include "ConfigDialog.h"
#include "FirstRunGuide.h"
#include "I18nJapanese.h"
#include "ModernRibbonAndHud.h"
#include "ModernUiTheme.h"
#include "ShortcutManager.h"
#include "UsageLog.h"
#include "UserAssist.h"

#include <QCheckBox>
#include <QContextMenuEvent>
#include <QDialog>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTreeWidget>

#include <iostream>

// Suite 135: keyboard shortcut list and assignment (GUI improvement item 10), first-run graph
// guide (11) and the optional usage record kept on this PC (12).
namespace {
int failures135 = 0;
#define CHECK135(condition, message)                                                               \
    do {                                                                                          \
        if (!(condition)) {                                                                       \
            std::cerr << "[FAIL] 135: " << message << " (line " << __LINE__ << ")\n";             \
            ++failures135;                                                                         \
        }                                                                                         \
    } while (0)

// Shortcut assignments, the guide's "don't show again" and the usage switch live in the
// settings file; take a copy at the start and put it back at the end so nothing leaks into the
// suites that run after this one.
struct AcceptingWidget135 : QWidget
{
    using QWidget::QWidget;
    void contextMenuEvent(QContextMenuEvent *e) override { e->accept(); }
};

struct SettingsFileRestore135
{
    QList<QPair<QString, QVariant>> before;
    SettingsFileRestore135()
    {
        QSettings &st = ApplicationWindow::getSettings();
        st.sync();
        for (const QString &k : st.allKeys())
            before << qMakePair(k, st.value(k));
        st.remove(QStringLiteral("Shortcuts"));
        st.remove(QStringLiteral("UX/FirstRunGuide"));
        st.remove(QStringLiteral("UX/UsageLog"));
        st.sync();
    }
    ~SettingsFileRestore135()
    {
        QSettings &st = ApplicationWindow::getSettings();
        st.clear();
        for (const auto &kv : before)
            st.setValue(kv.first, kv.second);
        st.sync();
    }
    SettingsFileRestore135(const SettingsFileRestore135 &) = delete;
    SettingsFileRestore135 &operator=(const SettingsFileRestore135 &) = delete;
};

void pump135(int ms = 60)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms)
        QApplication::processEvents(QEventLoop::AllEvents, 20);
}

MultiLayer *graph135(ApplicationWindow *window, const QString &name)
{
    Table *table = window->newTable(name, 6, 2);
    if (!table)
        return nullptr;
    for (int row = 0; row < 6; ++row) {
        table->setCell(row, 0, row);
        table->setCell(row, 1, 98765.4321 + row);
    }
    return window->multilayerPlot(table, QStringList() << name + QStringLiteral("_2"),
                                  Graph::LineSymbols);
}

QAction *act135(ApplicationWindow *w, const char *name)
{
    return w->findChild<QAction *>(QLatin1String(name), Qt::FindDirectChildrenOnly);
}

void destroyWindow135(ApplicationWindow *window)
{
    qApp->setProperty("torigraph_noninteractive", true);
    window->savedProject();
    window->setOleEmbeddedMode(true);
    delete window;
    QApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}
} // namespace

int runSuite135UserAssist(ApplicationWindow *)
{
    std::cout << "[INFO] Running Suite 135: shortcut list, first-run guide and usage record...\n";
    failures135 = 0;
    const SettingsFileRestore135 settingsRestore135;
    const QVariant previousInteractive = qApp->property("torigraph_noninteractive");
    const QVariant previousAutomated = qApp->property("torigraph_automated_test");
    const bool previousQuit = QApplication::quitOnLastWindowClosed();
    UsageLog *log = UsageLog::instance();
    const bool previousLogEnabled = log->isEnabled();
    const qint64 previousMaxBytes = log->maxBytes();
    QTemporaryDir tmp;
    UsageLog::setFilePathOverride(tmp.filePath(QStringLiteral("usage_log.jsonl")));
    log->setEnabled(false, false);
    log->clear();

    qApp->setProperty("torigraph_noninteractive", true);
    qApp->setProperty("torigraph_automated_test", true);
    QApplication::setQuitOnLastWindowClosed(false);

    auto *window = new ApplicationWindow();
    window->applyUserSettings();
    window->confirmCloseTable = false;
    window->confirmClosePlot2D = false;
    window->confirmCloseFolder = false;
    window->resize(1280, 850);
    window->show();
    pump135();

    QAction *newGraph = act135(window, "actionNewGraph");
    QAction *saveProject = act135(window, "actionSaveProject");
    CHECK135(newGraph && saveProject, "setup: core actions missing");
    const QString newGraphDefault = newGraph ? ToriShortcuts::defaultShortcutOf(newGraph) : QString();
    const QString saveDefault = saveProject ? ToriShortcuts::defaultShortcutOf(saveProject) : QString();
    CHECK135(newGraphDefault == QLatin1String("Ctrl+G"),
             "setup: default of New Graph is " << newGraphDefault.toStdString());
    CHECK135(saveDefault.contains(QLatin1String("Ctrl+S")), "setup: default of Save is not Ctrl+S");
    const QKeySequence freeKey(QStringLiteral("Ctrl+Alt+Shift+F12"));
    CHECK135(ToriShortcuts::conflictingActions(window, freeKey, QString(), {}).isEmpty(),
             "setup: Ctrl+Alt+Shift+F12 is not free");

    // ---- 135a: the list holds the commands, the gesture rows and an HTML export -------------
    {
        const QList<ToriShortcuts::Entry> entries = ToriShortcuts::collectEntries(window);
        QStringList names;
        int gestures = 0;
        bool f2Row = false;
        for (const auto &e : entries) {
            if (e.editable) {
                names << e.objectName;
            } else {
                ++gestures;
                if (e.shortcut == QLatin1String("F2") && e.objectName.isEmpty())
                    f2Row = true;
            }
        }
        for (const char *n : { "actionNewGraph", "actionSaveProject", "actionUndo", "actionRedo",
                               "actionPageZoom100", "actionShowKeyboardShortcuts",
                               "actionShowGraphGuide", "actionShowUsageRecords" }) {
            CHECK135(names.contains(QLatin1String(n)), "135a: list lacks " << n);
        }
        CHECK135(names.size() >= 80, "135a: only " << names.size() << " commands listed");
        CHECK135(gestures >= 10 && f2Row, "135a: gesture rows missing (" << gestures << ")");
        CHECK135(names.removeDuplicates() == 0, "135a: a command is listed twice");
        const QString cat = ToriShortcuts::categoryOf(newGraph);
        CHECK135(!cat.isEmpty() && cat != ToriShortcuts::categoryOf(nullptr),
                 "135a: New Graph has no menu category");

        ShortcutDialog dlg(window);
        const int all = dlg.visibleRowCount();
        CHECK135(all == entries.size(), "135a: dialog rows " << all << " vs " << entries.size());
        dlg.setFilterText(QStringLiteral("Ctrl+0"));
        const int zoomRows = dlg.visibleRowCount();
        CHECK135(zoomRows >= 1 && zoomRows < all, "135a: search for Ctrl+0 shows " << zoomRows);
        dlg.setFilterText(QStringLiteral("zzqqxx-no-such-command"));
        CHECK135(dlg.visibleRowCount() == 0, "135a: nonsense search still shows rows");
        dlg.setFilterText(QString());

        const QString html = ToriShortcuts::toHtml(entries);
        CHECK135(html.contains(QLatin1String("<table")) && html.contains(QLatin1String("@media print"))
                         && html.contains(ToriShortcuts::cleanTitle(newGraph->text()).toHtmlEscaped())
                         && html.contains(QLatin1String("F2")),
                 "135a: HTML export lacks rows");
        const QString htmlPath = tmp.filePath(QStringLiteral("shortcuts.html"));
        QString err;
        CHECK135(ToriShortcuts::exportHtml(window, htmlPath, &err)
                         && QFileInfo(htmlPath).size() > 2000,
                 "135a: exportHtml failed " << err.toStdString());

        // Entry points: Help menu and command search
        bool inMenu = false;
        for (QWidget *w : act135(window, "actionShowKeyboardShortcuts")->associatedWidgets())
            inMenu = inMenu || qobject_cast<QMenu *>(w);
        CHECK135(inMenu, "135a: Keyboard Shortcuts is not in a menu");
        if (ModernRibbonBar *ribbon = window->modernRibbonBar()) {
            if (CommandPalettePopup *cp = ribbon->commandPalette()) {
                cp->refreshCommands();
                cp->setFilterText(ToriShortcuts::cleanTitle(
                        act135(window, "actionShowKeyboardShortcuts")->text())
                                          .remove(QStringLiteral("...")));
                CHECK135(cp->visibleCommandCount() >= 1, "135a: command search misses the list");
                cp->setFilterText(ToriShortcuts::cleanTitle(
                        act135(window, "actionShowUsageRecords")->text())
                                          .remove(QStringLiteral("...")));
                CHECK135(cp->visibleCommandCount() >= 1, "135a: command search misses usage");
                cp->setFilterText(QString());
            }
        }
    }

    // ---- 135b: assignment, duplicate warning and the conflict question ---------------------
    {
        ShortcutDialog dlg(window);
        CHECK135(dlg.assignShortcut(QStringLiteral("actionNewGraph"), freeKey),
                 "135b: free key not assigned");
        CHECK135(dlg.effectiveShortcut(QStringLiteral("actionNewGraph")) == freeKey.toString(),
                 "135b: pending shortcut not set");
        CHECK135(newGraph->shortcut().toString() == QLatin1String("Ctrl+G"),
                 "135b: the action changed before OK");

        dlg.setConflictPolicy(ShortcutDialog::CancelAssignment);
        CHECK135(!dlg.assignShortcut(QStringLiteral("actionNewGraph"), QKeySequence(QStringLiteral("Ctrl+S"))),
                 "135b: conflicting key assigned although cancelled");
        CHECK135(dlg.lastWarning().contains(ToriShortcuts::cleanTitle(saveProject->text())),
                 "135b: warning does not name Save Project: " << dlg.lastWarning().toStdString());
        CHECK135(dlg.effectiveShortcut(QStringLiteral("actionNewGraph")) == freeKey.toString(),
                 "135b: cancelled assignment changed the shortcut");
        CHECK135(!dlg.assignShortcut(QStringLiteral("actionNewGraph"), QKeySequence(Qt::Key_F2))
                         && !dlg.lastWarning().isEmpty(),
                 "135b: F2 (in-place editing on the graph) gave no warning");

        dlg.setConflictPolicy(ShortcutDialog::ReplaceOther);
        CHECK135(dlg.assignShortcut(QStringLiteral("actionNewGraph"), QKeySequence(QStringLiteral("Ctrl+S"))),
                 "135b: replace policy did not assign");
        CHECK135(!QKeySequence::listFromString(dlg.effectiveShortcut(QStringLiteral("actionSaveProject")),
                                               QKeySequence::PortableText)
                          .contains(QKeySequence(QStringLiteral("Ctrl+S"))),
                 "135b: Save Project kept Ctrl+S");
        CHECK135(!ToriShortcuts::duplicateShortcuts(window, dlg.pendingOverrides())
                          .contains(QKeySequence(QStringLiteral("Ctrl+S")).toString(QKeySequence::NativeText)),
                 "135b: Ctrl+S is still duplicated");
        dlg.reject(); // Cancel: nothing saved
        CHECK135(ToriShortcuts::savedOverrides().isEmpty(), "135b: Cancel saved assignments");
        CHECK135(saveProject->shortcuts().contains(QKeySequence(QStringLiteral("Ctrl+S"))),
                 "135b: Cancel changed Save Project");

        // Duplicates already in the settings are reported when the list opens
        QMap<QString, QString> dup;
        dup.insert(QStringLiteral("actionNewGraph"), QStringLiteral("Ctrl+Alt+Shift+F11"));
        dup.insert(QStringLiteral("actionNewTable"), QStringLiteral("Ctrl+Alt+Shift+F11"));
        CHECK135(ToriShortcuts::duplicateShortcuts(window, dup).size() == 1,
                 "135b: duplicate not detected");
        ToriShortcuts::saveOverrides(dup);
        {
            ShortcutDialog dupDlg(window);
            CHECK135(!dupDlg.duplicateWarningText().isEmpty(),
                     "135b: no duplicate warning in the dialog");
        }
        ToriShortcuts::saveOverrides({});
    }

    // ---- 135c: saved assignments survive a language pass and a new start --------------------
    {
        ShortcutDialog dlg(window);
        CHECK135(dlg.assignShortcut(QStringLiteral("actionNewGraph"), freeKey), "135c: assign");
        dlg.applyChanges();
        CHECK135(newGraph->shortcut() == freeKey, "135c: shortcut not applied");
        CHECK135(ToriShortcuts::savedOverrides().value(QStringLiteral("actionNewGraph")) == freeKey.toString(),
                 "135c: assignment not saved");
        window->insertTranslatedStrings(); // translateActionsStrings() sets Ctrl+G again
        CHECK135(newGraph->shortcut() == freeKey, "135c: assignment lost after the language pass");
        CHECK135(ToriShortcuts::defaultShortcutOf(newGraph) == QLatin1String("Ctrl+G"),
                 "135c: default forgotten: " << ToriShortcuts::defaultShortcutOf(newGraph).toStdString());

        auto *second = new ApplicationWindow();
        second->applyUserSettings();
        QAction *ng2 = act135(second, "actionNewGraph");
        CHECK135(ng2 && ng2->shortcut() == freeKey, "135c: next start does not use the saved shortcut");
        CHECK135(ng2 && ToriShortcuts::defaultShortcutOf(ng2) == QLatin1String("Ctrl+G"),
                 "135c: next start lost the default");
        destroyWindow135(second);
    }

    // ---- 135d: back to the defaults ---------------------------------------------------------
    {
        ShortcutDialog dlg(window);
        dlg.setConflictPolicy(ShortcutDialog::ReplaceOther);
        CHECK135(dlg.assignShortcut(QStringLiteral("actionNewTable"), QKeySequence(QStringLiteral("Ctrl+Alt+Shift+F10"))),
                 "135d: second assignment");
        dlg.resetToDefault(QStringLiteral("actionNewGraph"));
        CHECK135(dlg.effectiveShortcut(QStringLiteral("actionNewGraph")) == QLatin1String("Ctrl+G"),
                 "135d: reset of one command failed");
        dlg.applyChanges();
        CHECK135(newGraph->shortcut().toString() == QLatin1String("Ctrl+G"),
                 "135d: New Graph did not get Ctrl+G back");
        CHECK135(act135(window, "actionNewTable")->shortcut().toString() == QLatin1String("Ctrl+Alt+Shift+F10"),
                 "135d: New Table assignment lost");
        dlg.resetAllToDefaults();
        dlg.applyChanges();
        CHECK135(ToriShortcuts::savedOverrides().isEmpty(), "135d: reset all left assignments");
        CHECK135(act135(window, "actionNewTable")->shortcut().toString() == QLatin1String("Ctrl+T"),
                 "135d: New Table did not get Ctrl+T back");
    }

    // ---- 135e: first-run guide: once, never in tests or automation -----------------------------
    {
        MultiLayer *ml1 = graph135(window, QStringLiteral("Guide135a"));
        MultiLayer *ml2 = graph135(window, QStringLiteral("Guide135b"));
        CHECK135(ml1 && ml2, "135e: graphs missing");
        ToriFirstRunGuide::resetSessionState();
        ToriFirstRunGuide::setDismissed(false);
        if (ml1 && ml2) {
            // Automated test / automation: nothing appears
            window->activateSubWindow(ml1);
            window->activateSubWindow(ml2);
            pump135(700);
            CHECK135(!ToriFirstRunGuide::cardOn(ml1) && !ToriFirstRunGuide::cardOn(ml2),
                     "135e: the guide appeared during an automated test");
            CHECK135(!ToriFirstRunGuide::autoShowBlocker(window, ml2).isEmpty(),
                     "135e: no reason to block the guide in a test");
            qApp->setProperty("torigraph_automated_test", false);
            CHECK135(!ToriFirstRunGuide::autoShowBlocker(window, ml2).isEmpty(),
                     "135e: the guide is allowed during an SDK call");

            // A person opens a graph for the first time
            qApp->setProperty("torigraph_noninteractive", false);
            CHECK135(ToriFirstRunGuide::autoShowBlocker(window, ml1).isEmpty(),
                     "135e: guide blocked: "
                             << ToriFirstRunGuide::autoShowBlocker(window, ml1).toStdString());
            window->activateSubWindow(ml1);
            pump135(800);
            QWidget *card = ToriFirstRunGuide::cardOn(ml1);
            CHECK135(card != nullptr, "135e: the guide did not appear the first time");
            CHECK135(!QApplication::activeModalWidget() && card && !card->isWindow(),
                     "135e: the guide is modal or a separate window");
            auto *frc = qobject_cast<FirstRunGuideCard *>(card);
            CHECK135(frc && frc->dontShowAgainBox() && !frc->dontShowAgainBox()->isChecked(),
                     "135e: 'don't show again' must default to unchecked");
            window->activateSubWindow(ml2);
            pump135(800);
            CHECK135(!ToriFirstRunGuide::cardOn(ml2), "135e: the guide appeared a second time");
            if (frc)
                frc->closeCard();
            pump135(100);
            CHECK135(!ToriFirstRunGuide::cardOn(ml1), "135e: the card did not close");
            CHECK135(!ToriFirstRunGuide::isDismissed(),
                     "135e: closing unchecked must keep guide enabled");

            // Now dismiss persistently by checking 'don't show again'
            window->activateSubWindow(ml1);
            pump135(50);
            act135(window, "actionShowGraphGuide")->trigger();
            pump135(100);
            auto *again = qobject_cast<FirstRunGuideCard *>(ToriFirstRunGuide::cardOn(ml1));
            CHECK135(again != nullptr, "135e: Help menu did not show the guide");
            if (again) {
                again->dontShowAgainBox()->setChecked(true);
                again->closeCard();
                pump135(100);
            }
            CHECK135(ToriFirstRunGuide::isDismissed(), "135e: 'don't show again' not stored");
            ToriFirstRunGuide::resetSessionState();
            CHECK135(ToriFirstRunGuide::autoShowBlocker(window, ml1) == QLatin1String("dismissed"),
                     "135e: dismissed guide would appear again");

            // Help menu shows it on demand and unchecked close preserves dismissed state
            window->activateSubWindow(ml1);
            pump135(500);
            CHECK135(!ToriFirstRunGuide::cardOn(ml1), "135e: dismissed guide appeared again");
            act135(window, "actionShowGraphGuide")->trigger();
            pump135(100);
            again = qobject_cast<FirstRunGuideCard *>(ToriFirstRunGuide::cardOn(ml1));
            CHECK135(again != nullptr, "135e: Help menu did not show the guide");
            if (again) {
                again->dontShowAgainBox()->setChecked(false);
                again->closeCard();
                pump135(100);
            }
            CHECK135(ToriFirstRunGuide::isDismissed(), "135e: closing changed the stored choice");
            qApp->setProperty("torigraph_noninteractive", true);
        }
        qApp->setProperty("torigraph_automated_test", true);
    }

    // ---- 135f: usage record: nothing when off, names only when on ---------------------------
    MultiLayer *usageGraph = graph135(window, QStringLiteral("UsageSecret135"));
    auto *dummy = new QAction(QStringLiteral("Test action 135"), window);
    dummy->setObjectName(QStringLiteral("actionTest135Dummy"));
    log->attach(window);
    QAction *zoom100 = act135(window, "actionPageZoom100");
    CHECK135(zoom100 != nullptr, "135f: actionPageZoom100 missing");
    {
        if (usageGraph)
            window->activateSubWindow(usageGraph);
        qApp->setProperty("torigraph_noninteractive", false);
        dummy->trigger();
        log->record(QStringLiteral("action"), QStringLiteral("actionNewGraph"));
        log->flush();
        CHECK135(log->readAll().isEmpty() && !QFileInfo::exists(log->filePath()),
                 "135f: something was recorded while the record is off");

        log->setEnabled(true, false);
        dummy->trigger();
        dummy->trigger();
        if (zoom100)
            zoom100->trigger();
        log->record(QStringLiteral("undo"), QStringLiteral("actionUndo"));
        dummy->trigger();
        dummy->trigger();
        log->record(QStringLiteral("undo"), QStringLiteral("actionUndo"));
        log->record(QStringLiteral("undo"), QStringLiteral("actionUndo"));
        log->record(QStringLiteral("redo"), QStringLiteral("actionRedo"));
        // Data and free text never enter the record
        log->record(QStringLiteral("action"), QStringLiteral("C:/Users/secret/UsageSecret135.sciprj"));
        log->record(QStringLiteral("dialog"), QStringLiteral("98765.4321"));
        log->record(QStringLiteral("keystroke"), QStringLiteral("actionNewGraph"));
        {
            QDialog probe(window);
            probe.setWindowTitle(QStringLiteral("UsageSecret135 title"));
            probe.show();
            pump135(50);
            probe.hide();
        }
        {
            AcceptingWidget135 plain(window);
            QContextMenuEvent ev(QContextMenuEvent::Mouse, QPoint(1, 1));
            QApplication::sendEvent(&plain, &ev);
        }
        // An SDK call is not the user's operation
        qApp->setProperty("torigraph_noninteractive", true);
        dummy->trigger();
        qApp->setProperty("torigraph_noninteractive", false);
        log->flush();

        QFile f(log->filePath());
        CHECK135(f.open(QIODevice::ReadOnly), "135f: record file missing");
        const QByteArray raw = f.readAll();
        f.close();
        CHECK135(!raw.contains("UsageSecret135") && !raw.contains("98765") && !raw.contains("secret")
                         && !raw.contains("Test action 135") && !raw.contains("keystroke"),
                 "135f: the record holds data or text: " << raw.toStdString());
        const QRegularExpression plainName(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
        int lines = 0;
        for (const QByteArray &line : raw.split('\n')) {
            if (line.trimmed().isEmpty())
                continue;
            ++lines;
            const QJsonObject o = QJsonDocument::fromJson(line).object();
            CHECK135(o.keys().size() == 3 && o.contains(QStringLiteral("t"))
                             && o.contains(QStringLiteral("k")) && o.contains(QStringLiteral("n")),
                     "135f: unexpected fields: " << line.toStdString());
            CHECK135(plainName.match(o.value(QStringLiteral("n")).toString()).hasMatch(),
                     "135f: name is not an identifier: " << line.toStdString());
        }
        const QList<UsageLog::Record> recs = log->readAll();
        int dummies = 0, dialogs = 0, contextMenus = 0;
        for (const auto &r : recs) {
            if (r.kind == QLatin1String("action") && r.name == QLatin1String("actionTest135Dummy"))
                ++dummies;
            if (r.kind == QLatin1String("dialog") && r.name == QLatin1String("QDialog"))
                ++dialogs;
            if (r.kind == QLatin1String("entry") && r.name == QLatin1String("context_menu"))
                ++contextMenus;
        }
        CHECK135(dummies == 4, "135f: " << dummies << " command records instead of 4");
        CHECK135(dialogs == 1, "135f: dialog not recorded (" << dialogs << ")");
        CHECK135(contextMenus == 1, "135f: right-click menu not recorded");
        CHECK135(lines == recs.size(), "135f: unreadable lines");
    }

    // ---- 135g: summary: frequent, followed by Undo, unused ---------------------------------
    {
        const UsageLog::Summary s = log->summarize(
                { QStringLiteral("actionTest135Dummy"), QStringLiteral("actionPageZoom100"),
                  QStringLiteral("actionNewGraph") });
        CHECK135(!s.topActions.isEmpty() && s.topActions.first().first == QLatin1String("actionTest135Dummy")
                         && s.topActions.first().second == 4,
                 "135g: most frequent command wrong");
        CHECK135(s.undoCount == 3 && s.redoCount == 1,
                 "135g: undo/redo counts " << s.undoCount << "/" << s.redoCount);
        int undoAfterZoom = 0, undoAfterDummy = 0;
        for (const auto &p : s.undoAfter) {
            if (p.first == QLatin1String("actionPageZoom100"))
                undoAfterZoom = p.second;
            if (p.first == QLatin1String("actionTest135Dummy"))
                undoAfterDummy = p.second;
        }
        CHECK135(zoom100 == nullptr || (undoAfterZoom == 1 && undoAfterDummy == 2),
                 "135g: undo pairs zoom=" << undoAfterZoom << " dummy=" << undoAfterDummy);
        CHECK135(s.unusedActions == QStringList { QStringLiteral("actionNewGraph") },
                 "135g: unused commands wrong");

        UsageSummaryDialog dlg(window);
        CHECK135(dlg.topTree()->topLevelItemCount() >= 2
                         && dlg.topTree()->topLevelItem(0)->text(0) == QLatin1String("Test action 135"),
                 "135g: summary screen does not list the frequent command");
        CHECK135(dlg.undoTree()->topLevelItemCount() >= 1, "135g: no 'followed by Undo' rows");
        CHECK135(dlg.unusedTree()->topLevelItemCount() > 50, "135g: unused list too short");
        CHECK135(dlg.otherTree()->topLevelItemCount() >= 2, "135g: dialogs / entry points missing");

        // ---- 135h: size cap drops the oldest lines ------------------------------------------
        log->setMaxBytes(2000);
        for (int i = 0; i < 120; ++i)
            dummy->trigger();
        log->record(QStringLiteral("action"), QStringLiteral("actionNewGraph"));
        log->flush();
        const QList<UsageLog::Record> capped = log->readAll();
        CHECK135(QFileInfo(log->filePath()).size() <= 2000 && !capped.isEmpty()
                         && capped.size() < 120
                         && capped.last().name == QLatin1String("actionNewGraph"),
                 "135h: cap not applied (" << QFileInfo(log->filePath()).size() << " bytes)");
        log->setMaxBytes(previousMaxBytes);

        // ---- 135i: clear ---------------------------------------------------------------------
        dlg.clearRecords(false);
        CHECK135(!QFileInfo::exists(log->filePath()) && log->readAll().isEmpty()
                         && dlg.topTree()->topLevelItemCount() == 0,
                 "135i: records not cleared");
    }

    // ---- 135j: Preferences switch (default off) --------------------------------------------
    {
        log->setEnabled(false, true);
        qApp->setProperty("torigraph_noninteractive", true);
        ConfigDialog *cd = new ConfigDialog(window);
        auto *group = cd->findChild<UserAssistConfigGroup *>();
        CHECK135(group && group->usageLogBox() && !group->usageLogBox()->isChecked(),
                 "135j: Preferences lack the usage switch or it is on by default");
        if (group && group->usageLogBox()) {
            group->usageLogBox()->setChecked(true);
            group->apply();
            CHECK135(log->isEnabled()
                             && ApplicationWindow::getSettings().value(QStringLiteral("/UX/UsageLog/Enabled")).toBool(),
                     "135j: switch did not turn the record on");
            group->usageLogBox()->setChecked(false);
            group->apply();
            CHECK135(!log->isEnabled(), "135j: switch did not turn the record off");
        }
        delete cd;
    }

    // ---- 135h: fixes from the hands-on check of 2026-12-07 ---------------------------------
    {
        // Help menu icons are chosen by name: the tooltip of the shortcut list mentions
        // printing and once gave it the printer icon.
        const struct
        {
            const char *name;
            const char *icon;
        } helpIcons[] = { { "actionShowKeyboardShortcuts", "search-command" },
                          { "actionShowGraphGuide", "help" },
                          { "actionShowUsageRecords", "col-stats" } };
        for (const auto &hi : helpIcons) {
            QAction *a = act135(window, hi.name);
            const QString id = a ? ModernUiTheme::semanticIconForAction(a) : QString();
            CHECK135(id == QLatin1String(hi.icon),
                     "135h: " << hi.name << " icon is '" << id.toStdString() << "'");
        }

        // The key field of the shortcut list: Qt resets its placeholder to "Press shortcut"
        // after every edit, so the Japanese comes from our dictionary (looked up for any context).
        CHECK135(ToriGraphFullJapaneseTranslator::lookupJapanese(QStringLiteral("Press shortcut"))
                         == QString::fromUtf8("\xE6\x96\xB0\xE3\x81\x97\xE3\x81\x84\xE3\x82\xAD"
                                              "\xE3\x83\xBC\xE3\x82\x92\xE6\x8A\xBC\xE3\x81\x97"
                                              "\xE3\x81\xA6\xE3\x81\x8F\xE3\x81\xA0\xE3\x81\x95"
                                              "\xE3\x81\x84"),
                 "135h: no Japanese for the key field placeholder");
        CHECK135(ToriGraphFullJapaneseTranslator::lookupJapanese(QStringLiteral("Usage &Records..."))
                         .contains(QStringLiteral("(&R)")),
                 "135h: Usage Records menu item lost its Alt+R in Japanese");

        // View menu: one Undo history entry (the docked panel), not the old dialog as well.
        auto inAMenu = [](QAction *a) {
            if (!a)
                return false;
            for (QWidget *w : a->associatedWidgets()) {
                if (qobject_cast<QMenu *>(w))
                    return true;
            }
            return false;
        };
        QAction *panel = act135(window, "actionShowUndoHistoryPanel");
        if (!panel)
            panel = window->findChild<QAction *>(QStringLiteral("actionShowUndoHistoryPanel"));
        CHECK135(inAMenu(panel), "135h: Undo history panel is not in the View menu");
        CHECK135(!inAMenu(act135(window, "actionShowHistory")),
                 "135h: the old Undo/Redo History dialog is still in a menu next to the panel");
    }

    log->setEnabled(previousLogEnabled, false);
    log->clear();
    UsageLog::setFilePathOverride(QString());
    ToriFirstRunGuide::resetSessionState();
    destroyWindow135(window);
    qApp->setProperty("torigraph_noninteractive", previousInteractive);
    qApp->setProperty("torigraph_automated_test", previousAutomated);
    QApplication::setQuitOnLastWindowClosed(previousQuit);
    if (failures135 == 0)
        std::cout << "[PASS] Suite 135 shortcut list, first-run guide and usage record passed\n";
    return failures135 == 0 ? 0 : 1;
}
