/***************************************************************************
    File                 : UsageLog.cpp
    Description          : Optional usage record kept only on this PC (GUI improvement item 12)
 ***************************************************************************/
#include "UsageLog.h"

#include "ApplicationWindow.h"
#include "SafeModalDialog.h"
#include "ShortcutManager.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QDateTime>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHash>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace {

const char kEnabledKey[] = "/UX/UsageLog/Enabled";

QString &pathOverride()
{
    static QString s;
    return s;
}

bool isPlainName(const QString &name)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]{0,79}$"));
    return re.match(name).hasMatch();
}

bool isKnownKind(const QString &kind)
{
    return kind == QLatin1String("action") || kind == QLatin1String("undo")
            || kind == QLatin1String("redo") || kind == QLatin1String("dialog")
            || kind == QLatin1String("entry");
}

QList<QPair<QString, int>> sortedCounts(const QHash<QString, int> &counts, int topN)
{
    QList<QPair<QString, int>> out;
    for (auto it = counts.constBegin(); it != counts.constEnd(); ++it)
        out << qMakePair(it.key(), it.value());
    std::sort(out.begin(), out.end(), [](const auto &a, const auto &b) {
        return a.second != b.second ? a.second > b.second : a.first < b.first;
    });
    if (topN > 0 && out.size() > topN)
        out = out.mid(0, topN);
    return out;
}

QElapsedTimer &monotonic()
{
    static QElapsedTimer t;
    if (!t.isValid())
        t.start();
    return t;
}

} // namespace

UsageLog *UsageLog::instance()
{
    static QPointer<UsageLog> s;
    if (!s) {
        s = new UsageLog(QCoreApplication::instance());
        s->loadSetting();
    }
    return s;
}

UsageLog::UsageLog(QObject *parent) : QObject(parent)
{
    d_flush_timer = new QTimer(this);
    d_flush_timer->setSingleShot(true);
    d_flush_timer->setInterval(2000);
    connect(d_flush_timer, &QTimer::timeout, this, &UsageLog::flush);
    if (QCoreApplication *app = QCoreApplication::instance())
        connect(app, &QCoreApplication::aboutToQuit, this, &UsageLog::flush);
}

void UsageLog::loadSetting()
{
    d_enabled = ApplicationWindow::getSettings().value(QLatin1String(kEnabledKey), false).toBool();
    updateFilter();
}

void UsageLog::setEnabled(bool on, bool persist)
{
    if (!on)
        flush();
    d_enabled = on;
    if (persist) {
        QSettings &st = ApplicationWindow::getSettings();
        st.setValue(QLatin1String(kEnabledKey), on);
        st.sync();
    }
    updateFilter();
}

void UsageLog::updateFilter()
{
    QCoreApplication *app = QCoreApplication::instance();
    if (!app)
        return;
    // The application-wide filter (dialogs, entry points) exists only while recording, so a
    // switched-off log costs nothing per event.
    if (d_enabled && !d_filter_installed) {
        app->installEventFilter(this);
        d_filter_installed = true;
    } else if (!d_enabled && d_filter_installed) {
        app->removeEventFilter(this);
        d_filter_installed = false;
    }
}

QString UsageLog::filePath() const
{
    if (!pathOverride().isEmpty())
        return pathOverride();
    // A private settings file (tests, automation) keeps the log of the user out of it.
    const QString overrideIni = qEnvironmentVariable("TORIGRAPH_SETTINGS_INI");
    if (!overrideIni.isEmpty())
        return QFileInfo(overrideIni).absoluteFilePath() + QStringLiteral(".usage_log.jsonl");
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (dir.isEmpty())
        dir = QDir::homePath() + QStringLiteral("/.torigraph");
    return QDir(dir).filePath(QStringLiteral("usage_log.jsonl"));
}

void UsageLog::setFilePathOverride(const QString &path)
{
    if (UsageLog *log = instance())
        log->flush();
    pathOverride() = path;
}

void UsageLog::record(const QString &kind, const QString &name)
{
    if (!d_enabled)
        return;
    // Calls from the Python SDK / RPC are not the user's operations.
    if (qApp && qApp->property("torigraph_noninteractive").toBool())
        return;
    if (!isKnownKind(kind) || !isPlainName(name))
        return;
    QJsonObject o;
    o.insert(QStringLiteral("t"), QDateTime::currentDateTime().toString(Qt::ISODate));
    o.insert(QStringLiteral("k"), kind);
    o.insert(QStringLiteral("n"), name);
    d_buffer << QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
    if (d_buffer.size() >= 200)
        flush();
    else if (!d_flush_timer->isActive())
        d_flush_timer->start();
}

void UsageLog::flush()
{
    if (d_flush_timer)
        d_flush_timer->stop();
    if (d_buffer.isEmpty())
        return;
    const QString path = filePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Append)) {
        f.write((d_buffer.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8());
        f.close();
    }
    d_buffer.clear();
    trimIfNeeded();
}

void UsageLog::trimIfNeeded()
{
    const QString path = filePath();
    const QFileInfo fi(path);
    if (!fi.exists() || d_max_bytes <= 0 || fi.size() <= d_max_bytes)
        return;
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly))
        return;
    const QByteArray all = in.readAll();
    in.close();
    // Drop the oldest lines down to half the cap, so trimming happens rarely.
    const qint64 keep = d_max_bytes / 2;
    int start = qMax(0, int(all.size() - keep));
    if (start > 0) {
        const int nl = all.indexOf('\n', start - 1);
        start = nl < 0 ? all.size() : nl + 1;
    }
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    out.write(all.mid(start));
    if (out.flush())
        out.commit();
}

void UsageLog::clear()
{
    d_buffer.clear();
    if (d_flush_timer)
        d_flush_timer->stop();
    QFile::remove(filePath());
}

QList<UsageLog::Record> UsageLog::readAll()
{
    flush();
    QList<Record> out;
    QFile f(filePath());
    if (!f.open(QIODevice::ReadOnly))
        return out;
    while (!f.atEnd()) {
        const QByteArray line = f.readLine().trimmed();
        if (line.isEmpty())
            continue;
        const QJsonObject o = QJsonDocument::fromJson(line).object();
        Record r;
        r.time = o.value(QStringLiteral("t")).toString();
        r.kind = o.value(QStringLiteral("k")).toString();
        r.name = o.value(QStringLiteral("n")).toString();
        if (!r.kind.isEmpty())
            out << r;
    }
    return out;
}

void UsageLog::attach(ApplicationWindow *app)
{
    if (!app)
        return;
    for (QAction *a : ToriShortcuts::managedActions(app))
        connect(a, &QAction::triggered, this, &UsageLog::onActionTriggered, Qt::UniqueConnection);
}

void UsageLog::onActionTriggered()
{
    if (!d_enabled)
        return;
    const QAction *a = qobject_cast<const QAction *>(sender());
    if (!a)
        return;
    const QString name = a->objectName();
    if (name == QLatin1String("actionUndo"))
        record(QStringLiteral("undo"), name);
    else if (name == QLatin1String("actionRedo"))
        record(QStringLiteral("redo"), name);
    else
        record(QStringLiteral("action"), name);
}

QStringList UsageLog::entryIds()
{
    return { QStringLiteral("inspector"),     QStringLiteral("mini_toolbar"),
             QStringLiteral("ribbon"),        QStringLiteral("menu_bar"),
             QStringLiteral("command_palette"), QStringLiteral("context_menu"),
             QStringLiteral("project_explorer") };
}

void UsageLog::noteEntry(const QString &id)
{
    const qint64 now = monotonic().elapsed();
    if (id == d_last_entry && now - d_last_entry_ms < 1500)
        return;
    d_last_entry = id;
    d_last_entry_ms = now;
    record(QStringLiteral("entry"), id);
}

bool UsageLog::eventFilter(QObject *watched, QEvent *event)
{
    if (!d_enabled || !event || !watched || !watched->isWidgetType())
        return false;
    switch (event->type()) {
    case QEvent::Show: {
        QWidget *w = static_cast<QWidget *>(watched);
        if (!w->isWindow())
            break;
        if (w->inherits("CommandPalettePopup"))
            noteEntry(QStringLiteral("command_palette"));
        else if (qobject_cast<QDialog *>(w))
            record(QStringLiteral("dialog"), QString::fromLatin1(w->metaObject()->className()));
        break;
    }
    case QEvent::MouseButtonPress: {
        int guard = 0;
        for (QObject *o = watched; o && guard < 40; o = o->parent(), ++guard) {
            const char *id = nullptr;
            if (o->inherits("GraphInspectorDock"))
                id = "inspector";
            else if (o->inherits("GraphMiniToolbar"))
                id = "mini_toolbar";
            else if (o->inherits("ModernRibbonBar"))
                id = "ribbon";
            else if (o->inherits("QMenuBar"))
                id = "menu_bar";
            else if (o->inherits("FolderListView"))
                id = "project_explorer";
            if (id) {
                noteEntry(QString::fromLatin1(id));
                break;
            }
            if (!o->isWidgetType() || static_cast<QWidget *>(o)->isWindow())
                break;
        }
        break;
    }
    case QEvent::ContextMenu:
        noteEntry(QStringLiteral("context_menu"));
        break;
    default:
        break;
    }
    return false;
}

UsageLog::Summary UsageLog::summarize(const QStringList &knownActions, int topN)
{
    Summary s;
    QHash<QString, int> actions, undoAfter, dialogs, entries;
    QString lastAction;
    const QList<Record> recs = readAll();
    s.records = recs.size();
    for (const Record &r : recs) {
        if (r.kind == QLatin1String("action")) {
            actions[r.name] += 1;
            lastAction = r.name;
        } else if (r.kind == QLatin1String("undo")) {
            ++s.undoCount;
            if (!lastAction.isEmpty())
                undoAfter[lastAction] += 1;
        } else if (r.kind == QLatin1String("redo")) {
            ++s.redoCount;
        } else if (r.kind == QLatin1String("dialog")) {
            dialogs[r.name] += 1;
        } else if (r.kind == QLatin1String("entry")) {
            entries[r.name] += 1;
        }
    }
    s.topActions = sortedCounts(actions, topN);
    s.undoAfter = sortedCounts(undoAfter, topN);
    s.dialogs = sortedCounts(dialogs, 0);
    s.entries = sortedCounts(entries, 0);
    for (const QString &name : knownActions) {
        if (!actions.contains(name) && name != QLatin1String("actionUndo")
            && name != QLatin1String("actionRedo")) {
            s.unusedActions << name;
        }
    }
    return s;
}

// ============================================================================
// UsageSummaryDialog
// ============================================================================

namespace {
QTreeWidget *makeTree(QWidget *parent, const char *objectName)
{
    auto *t = new QTreeWidget(parent);
    t->setObjectName(QLatin1String(objectName));
    t->setRootIsDecorated(false);
    t->setColumnCount(2);
    t->setAlternatingRowColors(true);
    t->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    t->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    t->header()->setStretchLastSection(false);
    return t;
}
} // namespace

UsageSummaryDialog::UsageSummaryDialog(ApplicationWindow *app, QWidget *parent)
    : QDialog(parent ? parent : app), d_app(app)
{
    setObjectName(QStringLiteral("UsageSummaryDialog"));
    auto *layout = new QVBoxLayout(this);
    d_enable = new QCheckBox(this);
    d_enable->setObjectName(QStringLiteral("usageLogEnable"));
    d_enable->setChecked(UsageLog::instance()->isEnabled());
    layout->addWidget(d_enable);
    d_status = new QLabel(this);
    d_status->setObjectName(QStringLiteral("usageLogStatus"));
    d_status->setWordWrap(true);
    d_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(d_status);
    d_tabs = new QTabWidget(this);
    d_top = makeTree(d_tabs, "usageTopTree");
    d_undo = makeTree(d_tabs, "usageUndoTree");
    d_unused = makeTree(d_tabs, "usageUnusedTree");
    d_other = makeTree(d_tabs, "usageOtherTree");
    d_tabs->addTab(d_top, QString());
    d_tabs->addTab(d_undo, QString());
    d_tabs->addTab(d_unused, QString());
    d_tabs->addTab(d_other, QString());
    // Without scroll buttons the tab bar keeps the dialog wide enough for all four labels.
    d_tabs->setUsesScrollButtons(false);
    layout->addWidget(d_tabs, 1);
    auto *row = new QHBoxLayout();
    d_btn_clear = new QPushButton(this);
    d_btn_clear->setObjectName(QStringLiteral("usageLogClear"));
    row->addWidget(d_btn_clear);
    row->addStretch(1);
    d_btn_close = new QPushButton(this);
    row->addWidget(d_btn_close);
    layout->addLayout(row);

    connect(d_enable, &QCheckBox::toggled, this, [this](bool on) {
        UsageLog::instance()->setEnabled(on);
        refresh();
    });
    connect(d_btn_clear, &QPushButton::clicked, this, [this]() { clearRecords(true); });
    connect(d_btn_close, &QPushButton::clicked, this, &QDialog::accept);

    retranslateUi();
    resize(640, 560);
}

void UsageSummaryDialog::retranslateUi()
{
    setWindowTitle(tr("Usage Records"));
    d_enable->setText(tr("Record usage (stored only on this PC)"));
    d_enable->setToolTip(tr("Records which commands and dialogs you use, with the time. Values, "
                            "file names and typed text are not recorded, and nothing is sent "
                            "over the network."));
    d_tabs->setTabText(0, tr("Frequent Commands"));
    d_tabs->setTabText(1, tr("Followed by Undo"));
    d_tabs->setTabText(2, tr("Unused Commands"));
    d_tabs->setTabText(3, tr("Dialogs and Entry Points"));
    d_top->setHeaderLabels({ tr("Command"), tr("Count") });
    d_undo->setHeaderLabels({ tr("Command before Undo"), tr("Count") });
    d_unused->setHeaderLabels({ tr("Command"), tr("Menu") });
    d_other->setHeaderLabels({ tr("Dialog or entry point"), tr("Count") });
    d_btn_clear->setText(tr("Clear Records"));
    d_btn_close->setText(tr("Close"));
    refresh();
}

void UsageSummaryDialog::changeEvent(QEvent *e)
{
    if (e && e->type() == QEvent::LanguageChange)
        retranslateUi();
    QDialog::changeEvent(e);
}

QString UsageSummaryDialog::titleOf(const QString &objectName) const
{
    if (d_app) {
        if (QAction *a = d_app->findChild<QAction *>(objectName, Qt::FindDirectChildrenOnly)) {
            const QString t = ToriShortcuts::cleanTitle(a->text());
            if (!t.isEmpty())
                return t;
        }
    }
    return objectName;
}

void UsageSummaryDialog::refresh()
{
    UsageLog *log = UsageLog::instance();
    QStringList known;
    for (QAction *a : ToriShortcuts::managedActions(d_app)) {
        if (a->isVisible())
            known << a->objectName();
    }
    const UsageLog::Summary s = log->summarize(known, 30);

    const QFileInfo fi(log->filePath());
    QString status = tr("%1 records. Undo: %2, Redo: %3.").arg(s.records).arg(s.undoCount).arg(s.redoCount);
    status += QLatin1Char(' ')
            + tr("File: %1 (%2 KB). Nothing is sent over the network.")
                      .arg(QDir::toNativeSeparators(fi.absoluteFilePath()))
                      .arg(fi.exists() ? (fi.size() + 1023) / 1024 : 0);
    if (!log->isEnabled())
        status += QLatin1Char(' ') + tr("Recording is off.");
    d_status->setText(status);

    auto fill = [](QTreeWidget *t, const QList<QPair<QString, QString>> &rows) {
        t->clear();
        for (const auto &r : rows)
            new QTreeWidgetItem(t, { r.first, r.second });
    };
    QList<QPair<QString, QString>> rows;
    for (const auto &p : s.topActions)
        rows << qMakePair(titleOf(p.first), QString::number(p.second));
    fill(d_top, rows);
    rows.clear();
    for (const auto &p : s.undoAfter)
        rows << qMakePair(titleOf(p.first), QString::number(p.second));
    fill(d_undo, rows);
    rows.clear();
    for (const QString &name : s.unusedActions) {
        QAction *a = d_app ? d_app->findChild<QAction *>(name, Qt::FindDirectChildrenOnly) : nullptr;
        rows << qMakePair(titleOf(name), ToriShortcuts::categoryOf(a));
    }
    std::sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) {
        return a.second != b.second ? a.second < b.second
                                    : QString::localeAwareCompare(a.first, b.first) < 0;
    });
    fill(d_unused, rows);
    rows.clear();
    const QHash<QString, QString> entryNames = {
        { QStringLiteral("inspector"), tr("Graph Inspector") },
        { QStringLiteral("mini_toolbar"), tr("Mini Toolbar") },
        { QStringLiteral("ribbon"), tr("Ribbon") },
        { QStringLiteral("menu_bar"), tr("Menu Bar") },
        { QStringLiteral("command_palette"), tr("Command Palette") },
        { QStringLiteral("context_menu"), tr("Right-click Menu") },
        { QStringLiteral("project_explorer"), tr("Project Explorer") },
    };
    for (const auto &p : s.entries)
        rows << qMakePair(entryNames.value(p.first, p.first), QString::number(p.second));
    for (const auto &p : s.dialogs)
        rows << qMakePair(tr("Dialog: %1").arg(p.first), QString::number(p.second));
    fill(d_other, rows);
}

void UsageSummaryDialog::clearRecords(bool ask)
{
    QPointer<UsageSummaryDialog> selfGuard(this);
    if (ask && !ApplicationWindow::isNonInteractiveContext(this)) {
        if (SafeModal::question(this, tr("Clear Records"),
                                tr("Delete all usage records on this PC? This cannot be undone."),
                                QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
            != QMessageBox::Yes) {
            return;
        }
        if (!selfGuard)
            return;
    }
    UsageLog::instance()->clear();
    refresh();
}
