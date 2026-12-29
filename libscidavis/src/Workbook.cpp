/***************************************************************************
    File                 : Workbook.cpp
    Project              : ToriGraph
    Description          : Workbooks: several worksheets shown as sheet tabs of one
                           window. See Workbook.h for the design.
 ***************************************************************************/

#include "Workbook.h"

#include "core/Project.h"
#include "ApplicationWindow.h"
#include "Folder.h"
#include "GraphInspectorDock.h"
#include "I18nJapanese.h"
#include "IconLoader.h"
#include "MultiLayer.h"
#include "MyWidget.h"
#include "Table.h"
#include "table/future_Table.h"
#include "SafeModalDialog.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QLayout>
#include <QLineEdit>
#include <QMdiArea>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QShortcut>
#include <QSpinBox>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidgetItem>
#include <QUndoStack>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

namespace {

const char *const kManagerObjectName = "torigraph_workbook_manager";
const char *const kBarObjectName = "torigraph_workbook_sheet_bar";
const char *const kTabBarObjectName = "torigraph_workbook_tabs";
const char *const kPrevSheetShortcutName = "torigraph_wb_prev_sheet";
const char *const kNextSheetShortcutName = "torigraph_wb_next_sheet";

QString wbTr(const char *s)
{
    return QCoreApplication::translate("WorkbookManager", s);
}

void setErr(QString *err, const QString &msg)
{
    if (err)
        *err = msg;
}

// A workbook takes no name of another window (worksheet, matrix, graph, note): workbook and
// window would answer to the same name, which app.rename_window refuses as well. The name of one
// of its own sheets is allowed (a workbook made from worksheets is named after the first one).
bool nameTakenByOtherWindow(ApplicationWindow *app, const QString &name,
                            const QList<Table *> &ownSheets, QString *err)
{
    if (!app || name.isEmpty() || !app->alreadyUsedName(name))
        return false;
    for (Table *s : ownSheets)
        if (s && s->name() == name)
            return false;
    setErr(err, wbTr("The name %1 is already used by another window.").arg(name));
    return true;
}

bool nonInteractive(ApplicationWindow *app)
{
    return ApplicationWindow::isNonInteractiveContext(app);
}

} // namespace

// ---------------------------------------------------------------------------
// Construction / lookup
// ---------------------------------------------------------------------------
WorkbookManager::WorkbookManager(ApplicationWindow *app) : QObject(app), d_app(app)
{
    setObjectName(QString::fromLatin1(kManagerObjectName));
    registerTranslations();
    if (app)
        app->installEventFilter(this); // LanguageChange -> retranslate the action
}

WorkbookManager *WorkbookManager::existing(ApplicationWindow *app)
{
    if (!app)
        return nullptr;
    return app->findChild<WorkbookManager *>(QString::fromLatin1(kManagerObjectName),
                                             Qt::FindDirectChildrenOnly);
}

WorkbookManager *WorkbookManager::instance(ApplicationWindow *app)
{
    if (!app)
        return nullptr;
    if (WorkbookManager *m = existing(app))
        return m;
    return new WorkbookManager(app);
}

void WorkbookManager::shutdown()
{
    d_shutdown = true;
    for (Book &b : d_books)
        for (Table *t : b.sheets)
            if (t) {
                t->removeEventFilter(this);
                disconnect(t, nullptr, this, nullptr);
            }
    if (d_app)
        d_app->removeEventFilter(this);
    d_books.clear();
    d_pending_refresh_books.clear();
    d_batch_used_names_lower.clear();
    d_create_book_cache_active = false;
    d_refresh_timer_armed = false;
    d_archived_sheets.clear();
    d_user_hidden.clear();
    d_last_geometry.clear();
    d_last_maximized.clear();
}

QString WorkbookManager::sanitizeName(const QString &raw)
{
    QString out;
    out.reserve(raw.size());
    for (const QChar ch : raw.trimmed()) {
        if (ch.isLetterOrNumber() || ch == QLatin1Char('_') || ch == QLatin1Char('-'))
            out += ch;
        else
            out += QLatin1Char('_');
    }
    static const QRegularExpression kRuns(QStringLiteral("_+"));
    out.replace(kRuns, QStringLiteral("_"));
    while (out.startsWith(QLatin1Char('_')))
        out.remove(0, 1);
    while (out.endsWith(QLatin1Char('_')))
        out.chop(1);
    return out;
}

QString WorkbookManager::sheetLabel(const QString &book, const QString &tableName)
{
    if (!book.isEmpty() && tableName.size() > book.size() + 1 && tableName.startsWith(book)) {
        const QChar sep = tableName.at(book.size());
        if (sep == QLatin1Char('_') || sep == QLatin1Char('-'))
            return tableName.mid(book.size() + 1);
    }
    if (!book.isEmpty()) {
        // ApplicationWindow::renameWindow normalizes '_' to '-', turning "<a_b>_Raw" into "<a-b>-Raw".
        const QString hyBook = QString(book).replace(QLatin1Char('_'), QLatin1Char('-'));
        if (hyBook != book && tableName.size() > hyBook.size() + 1 && tableName.startsWith(hyBook)) {
            const QChar sep = tableName.at(hyBook.size());
            if (sep == QLatin1Char('_') || sep == QLatin1Char('-'))
                return tableName.mid(hyBook.size() + 1);
        }
    }
    return tableName;
}

// ---------------------------------------------------------------------------
// Queries
// ---------------------------------------------------------------------------
WorkbookManager::Book *WorkbookManager::find(const QString &name)
{
    for (Book &b : d_books)
        if (b.name == name)
            return &b;
    return nullptr;
}

const WorkbookManager::Book *WorkbookManager::find(const QString &name) const
{
    for (const Book &b : d_books)
        if (b.name == name)
            return &b;
    return nullptr;
}

WorkbookManager::Book *WorkbookManager::bookFor(const MyWidget *w)
{
    if (!w)
        return nullptr;
    for (Book &b : d_books)
        for (Table *t : b.sheets)
            if (t == w)
                return &b;
    return nullptr;
}

const WorkbookManager::Book *WorkbookManager::bookFor(const MyWidget *w) const
{
    if (!w)
        return nullptr;
    for (const Book &b : d_books)
        for (Table *t : b.sheets)
            if (t == w)
                return &b;
    return nullptr;
}

QStringList WorkbookManager::bookNames() const
{
    QStringList out;
    for (const Book &b : d_books)
        out << b.name;
    return out;
}

void WorkbookManager::eraseBook(const QString &name)
{
    for (int i = d_books.size() - 1; i >= 0; --i)
        if (d_books.at(i).name == name)
            d_books.removeAt(i);
}

bool WorkbookManager::hasBook(const QString &book) const
{
    return find(book) != nullptr;
}

QString WorkbookManager::bookOf(const MyWidget *w) const
{
    const Book *b = bookFor(w);
    return b ? b->name : QString();
}

QString WorkbookManager::sheetDisplayLabel(const Table *t) const
{
    const Book *b = bookFor(t);
    if (!b || !t)
        return QString();
    const QString custom = t->property("_tg_sheet_label").toString().trimmed();
    if (!custom.isEmpty())
        return custom;
    const QString tName = const_cast<Table *>(t)->name();
    QString lbl = sheetLabel(b->prefix, tName);
    if (lbl == b->name || lbl == b->prefix) {
        if (qApp && qApp->property("_tg_origin_pro_ui_style").toBool())
            return QStringLiteral("Sheet1");
    }
    return lbl;
}

QString WorkbookManager::effectiveSheetDisplayLabel(const ApplicationWindow *app, const Table *t)
{
    if (!t)
        return QStringLiteral("Sheet1");
    WorkbookManager *wm =
            app ? WorkbookManager::existing(const_cast<ApplicationWindow *>(app)) : nullptr;
    if (wm) {
        const QString wbLbl = wm->sheetDisplayLabel(t);
        if (!wbLbl.isEmpty())
            return wbLbl;
    }
    const QString custom = t->property("_tg_sheet_label").toString().trimmed();
    if (!custom.isEmpty())
        return custom;
    if (app && app->isOriginProUiStyle())
        return QStringLiteral("Sheet1");
    return const_cast<Table *>(t)->name();
}

QList<Table *> WorkbookManager::sheets(const QString &book) const
{
    const Book *b = find(book);
    return b ? b->sheets : QList<Table *>();
}

Table *WorkbookManager::currentSheet(const QString &book) const
{
    const Book *b = find(book);
    return b ? b->current : nullptr;
}

QString WorkbookManager::uniqueBookName(const QString &base) const
{
    QString b = sanitizeName(base);
    if (b.isEmpty())
        b = QStringLiteral("Book");
    auto nameOrPrefixUsed = [this](const QString &cand) {
        for (const Book &bk : d_books) {
            if (bk.name.compare(cand, Qt::CaseInsensitive) == 0
                || bk.prefix.compare(cand, Qt::CaseInsensitive) == 0)
                return true;
        }
        if (d_app && d_app->alreadyUsedName(cand))
            return true;
        return false;
    };
    if (!nameOrPrefixUsed(b))
        return b;
    for (int i = 2;; ++i) {
        const QString cand = b + QString::number(i);
        if (!nameOrPrefixUsed(cand))
            return cand;
    }
}

Folder *WorkbookManager::bookFolder(const Book &b) const
{
    if (b.current && b.current->folder())
        return b.current->folder();
    for (Table *t : b.sheets)
        if (t && t->folder())
            return t->folder();
    return nullptr;
}

bool WorkbookManager::isShown(Table *t) const
{
    return t && d_app && !t->isHidden() && !d_app->hidden(t);
}

QString WorkbookManager::nextSheetLabel(const Book &b) const
{
    const QString hyPrefix = QString(b.prefix).replace(QLatin1Char('_'), QLatin1Char('-'));
    const bool hasHyPrefix = (hyPrefix != b.prefix);
    if (d_create_book_cache_active) {
        while (true) {
            const QString lbl = QStringLiteral("Sheet%1").arg(d_batch_next_sheet_num++);
            const QString fullU = b.prefix + QLatin1Char('_') + lbl;
            const QString fullH = b.prefix + QLatin1Char('-') + lbl;
            const QString hyU = hasHyPrefix ? (hyPrefix + QLatin1Char('_') + lbl) : QString();
            const QString hyH = hasHyPrefix ? (hyPrefix + QLatin1Char('-') + lbl) : QString();
            if (!d_batch_used_names_lower.contains(fullU.toLower())
                && !d_batch_used_names_lower.contains(fullH.toLower())
                && (!hasHyPrefix
                    || (!d_batch_used_names_lower.contains(hyU.toLower())
                        && !d_batch_used_names_lower.contains(hyH.toLower())))
                && (!d_app
                    || (!d_app->alreadyUsedName(fullU) && !d_app->alreadyUsedName(fullH)
                        && (!hasHyPrefix
                            || (!d_app->alreadyUsedName(hyU)
                                && !d_app->alreadyUsedName(hyH)))))) {
                return lbl;
            }
        }
    }
    QSet<QString> used;
    for (Table *t : b.sheets)
        if (t) {
            used.insert(sheetLabel(b.prefix, t->name()).toLower());
            const QString disp = sheetDisplayLabel(t);
            if (!disp.isEmpty())
                used.insert(disp.toLower());
        }
    for (int n = 1;; ++n) {
        const QString lbl = QStringLiteral("Sheet%1").arg(n);
        if (!used.contains(lbl.toLower())
            && (!d_app
                || (!d_app->alreadyUsedName(b.prefix + QLatin1Char('_') + lbl)
                    && !d_app->alreadyUsedName(b.prefix + QLatin1Char('-') + lbl)
                    && (!hasHyPrefix
                        || (!d_app->alreadyUsedName(hyPrefix + QLatin1Char('_') + lbl)
                            && !d_app->alreadyUsedName(hyPrefix + QLatin1Char('-') + lbl))))))
            return lbl;
    }
}

QJsonObject WorkbookManager::describe(const QString &book) const
{
    QJsonObject o;
    const Book *b = find(book);
    if (!b)
        return o;
    o[QStringLiteral("name")] = b->name;
    o[QStringLiteral("prefix")] = b->prefix;
    o[QStringLiteral("current")] = b->current ? b->current->name() : QString();
    QJsonArray arr;
    for (Table *t : b->sheets) {
        if (!t)
            continue;
        QJsonObject s;
        s[QStringLiteral("table")] = t->name();
        s[QStringLiteral("label")] = sheetLabel(b->prefix, t->name());
        arr.append(s);
    }
    o[QStringLiteral("sheets")] = arr;
    Folder *f = bookFolder(*b);
    o[QStringLiteral("folder")] = f ? f->path() : QString();
    return o;
}

// ---------------------------------------------------------------------------
// Book membership
// ---------------------------------------------------------------------------
void WorkbookManager::watch(Table *t)
{
    if (!t)
        return;
    t->installEventFilter(this);
    QPointer<Table> safe(t);
    if (!t->findChild<QShortcut *>(QString::fromLatin1(kPrevSheetShortcutName),
                                   Qt::FindDirectChildrenOnly)) {
        auto *scPrev = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_PageUp), t, nullptr, nullptr,
                                     Qt::WidgetWithChildrenShortcut);
        scPrev->setObjectName(QString::fromLatin1(kPrevSheetShortcutName));
        connect(scPrev, &QShortcut::activated, this, [this, safe]() {
            if (safe && !d_shutdown)
                switchAdjacentSheet(safe, -1);
        });
    }
    if (!t->findChild<QShortcut *>(QString::fromLatin1(kNextSheetShortcutName),
                                   Qt::FindDirectChildrenOnly)) {
        auto *scNext = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_PageDown), t, nullptr, nullptr,
                                     Qt::WidgetWithChildrenShortcut);
        scNext->setObjectName(QString::fromLatin1(kNextSheetShortcutName));
        connect(scNext, &QShortcut::activated, this, [this, safe]() {
            if (safe && !d_shutdown)
                switchAdjacentSheet(safe, 1);
        });
    }
    connect(t, &MyWidget::closedWindow, this, [this](MyWidget *w) {
        if (!d_shutdown)
            removeSheetInternal(w, false);
    });
    connect(t, &QObject::destroyed, this, [this](QObject *o) {
        if (!d_shutdown)
            removeSheetInternal(o, true);
    });
    connect(t, &QObject::objectNameChanged, this, [this, t]() {
        if (d_shutdown)
            return;
        if (const Book *b = bookFor(t))
            scheduleRefresh(b->name);
    });
    connect(t, &QWidget::windowTitleChanged, this, [this, t]() {
        if (d_shutdown || d_updating_titles)
            return;
        if (const Book *b = bookFor(t))
            syncBookWindowTitles(*b);
    });
    d_user_hidden[t] = d_app ? d_app->hidden(t) : false;
    d_last_geometry[t] = t->geometry();
    d_last_maximized[t] = t->isMaximized();
}

void WorkbookManager::unwatch(Table *t)
{
    if (!t)
        return;
    t->removeEventFilter(this);
    if (auto *scPrev = t->findChild<QShortcut *>(QString::fromLatin1(kPrevSheetShortcutName),
                                                 Qt::FindDirectChildrenOnly)) {
        delete scPrev;
    }
    if (auto *scNext = t->findChild<QShortcut *>(QString::fromLatin1(kNextSheetShortcutName),
                                                 Qt::FindDirectChildrenOnly)) {
        delete scNext;
    }
    disconnect(t, nullptr, this, nullptr);
    d_user_hidden.remove(t);
    d_last_geometry.remove(t);
    d_last_maximized.remove(t);
    removeBar(t);
    t->setCaptionPolicy(t->captionPolicy());
}

void WorkbookManager::switchAdjacentSheet(Table *t, int delta)
{
    Book *b = bookFor(t);
    if (!b || b->sheets.size() < 2)
        return;
    const int curIdx = b->sheets.indexOf(t);
    if (curIdx < 0)
        return;
    const int n = b->sheets.size();
    const int nextIdx = ((curIdx + delta) % n + n) % n;
    if (nextIdx != curIdx && b->sheets.at(nextIdx))
        setCurrentSheet(b->sheets.at(nextIdx), true);
}

void WorkbookManager::prune(Book &b)
{
    Folder *f = bookFolder(b);
    for (int i = b.sheets.size() - 1; i >= 0; --i) {
        Table *t = b.sheets.at(i);
        if (!t || !t->folder() || t->folder() != f) {
            b.sheets.removeAt(i);
            if (t)
                unwatch(t);
            if (b.current == t)
                b.current = nullptr;
        }
    }
    if (!b.current && !b.sheets.isEmpty())
        b.current = b.sheets.first();
}

void WorkbookManager::removeSheetInternal(QObject *sheet, bool destroyed)
{
    for (int bi = 0; bi < d_books.size(); ++bi) {
        Book &b = d_books[bi];
        int idx = -1;
        for (int i = 0; i < b.sheets.size(); ++i)
            if (static_cast<const void *>(b.sheets.at(i)) == static_cast<const void *>(sheet)) {
                idx = i;
                break;
            }
        if (idx < 0)
            continue;
        const bool wasCurrent =
                static_cast<const void *>(b.current) == static_cast<const void *>(sheet);
        const bool wasShown = !d_user_hidden.value(sheet, true);
        const QRect geom = d_last_geometry.value(sheet);
        const bool wasMax = d_last_maximized.value(sheet, false);
        b.sheets.removeAt(idx);
        if (!destroyed)
            unwatch(static_cast<Table *>(sheet));
        d_user_hidden.remove(sheet);
        d_last_geometry.remove(sheet);
        d_last_maximized.remove(sheet);
        const QString name = b.name;
        if (b.sheets.isEmpty()) {
            d_books.removeAt(bi);
        } else if (wasCurrent) {
            b.current = b.sheets.at(std::min(idx, int(b.sheets.size()) - 1));
            if (wasShown)
                scheduleShow(name, geom, wasMax);
        }
        scheduleRefresh(name);
        return;
    }
}

void WorkbookManager::scheduleShow(const QString &book, const QRect &geometry, bool maximized)
{
    QTimer::singleShot(0, this, [this, book, geometry, maximized]() {
        if (d_shutdown)
            return;
        Book *b = find(book);
        if (!b || !b->current)
            return;
        Table *t = b->current;
        if (t->folder() != d_app->current_folder || isShown(t))
            return;
        showInPlaceOf(t, geometry, maximized);
        refreshBars(book);
    });
}

void WorkbookManager::showInPlaceOf(Table *t, const QRect &geometry, bool maximized)
{
    if (!t || !d_app)
        return;
    const bool prev = d_switching;
    d_switching = true;
    // activate first (it restores a maximized window to normal), then move it into place;
    // both happen before the next repaint
    d_app->activateSubWindow(t);
    if (maximized && !d_app->isTabbedWorkspaceView())
        t->setMaximized();
    else if (geometry.isValid() && !d_app->isTabbedWorkspaceView())
        t->setGeometry(geometry);
    if (bookFor(t))
        d_user_hidden[t] = false;
    d_switching = prev;
}

QString WorkbookManager::createBook(const QString &name, int sheetCount, QString *err)
{
    const ScopedProjectUndoStep oneStep(d_app ? d_app->project() : nullptr);
    if (!d_app) {
        setErr(err, QStringLiteral("no application window"));
        return QString();
    }
    sheetCount = std::max(1, std::min(sheetCount, 255));
    QString bookName;
    if (name.isEmpty()) {
        const QString base =
                sanitizeName(d_app ? d_app->defaultTableBaseName() : QStringLiteral("Book"));
        const QString effBase = base.isEmpty() ? QStringLiteral("Book") : base;
        auto nameOrPrefixUsed = [this](const QString &cand) {
            for (const Book &bk : d_books) {
                if (bk.name.compare(cand, Qt::CaseInsensitive) == 0
                    || bk.prefix.compare(cand, Qt::CaseInsensitive) == 0)
                    return true;
            }
            return d_app && d_app->alreadyUsedName(cand);
        };
        for (int i = 1;; ++i) {
            const QString cand = effBase + QString::number(i);
            if (!nameOrPrefixUsed(cand)) {
                bookName = cand;
                break;
            }
        }
    } else {
        bookName = uniqueBookName(name);
    }
    Book nb;
    nb.name = bookName;
    nb.prefix = bookName;
    d_books.append(nb);

    bool failedMidway = false;
    {
        ApplicationWindow::BatchWindowUpdates appBatch(d_app);
        struct ScopedCreateBookCache
        {
            WorkbookManager *self;
            bool prevActive;
            QSet<QString> prevNames;
            int prevNextNum;
            explicit ScopedCreateBookCache(WorkbookManager *m)
                : self(m),
                  prevActive(m->d_create_book_cache_active),
                  prevNames(m->d_batch_used_names_lower),
                  prevNextNum(m->d_batch_next_sheet_num)
            {
                self->d_batch_used_names_lower.clear();
                for (MyWidget *w : self->d_app->windowsList()) {
                    if (w && !w->name().isEmpty())
                        self->d_batch_used_names_lower.insert(w->name().toLower());
                }
                for (MyWidget *hw : self->d_app->hiddenWindows) {
                    if (hw && !hw->name().isEmpty())
                        self->d_batch_used_names_lower.insert(hw->name().toLower());
                }
                self->d_batch_next_sheet_num = 1;
                self->d_create_book_cache_active = true;
            }
            ~ScopedCreateBookCache()
            {
                self->d_create_book_cache_active = prevActive;
                self->d_batch_used_names_lower = std::move(prevNames);
                self->d_batch_next_sheet_num = prevNextNum;
            }
        } cacheGuard(this);

        struct ScopedBatchFlag
        {
            WorkbookManager *self;
            bool prev;
            explicit ScopedBatchFlag(WorkbookManager *m) : self(m), prev(m->d_batch_updating)
            {
                self->d_batch_updating = true;
            }
            ~ScopedBatchFlag()
            {
                self->d_batch_updating = prev;
                if (!self->d_batch_updating && !self->d_pending_refresh_books.isEmpty())
                    self->armPendingRefreshTimer();
            }
        } batchGuard(this);

        for (int i = 0; i < sheetCount; ++i) {
            if (!addSheet(bookName, QString(), -1, i == 0, err)) {
                failedMidway = true;
                break;
            }
        }
    }

    if (failedMidway) {
        Book *b = find(bookName);
        if (!b || b->sheets.isEmpty()) {
            if (b)
                eraseBook(bookName);
            return QString();
        }
        if (!d_batch_updating) {
            d_pending_refresh_books.remove(bookName);
            refreshBars(bookName);
            refreshExplorer();
        } else {
            scheduleRefresh(bookName);
        }
        d_app->modifiedProject();
        return QString();
    }

    if (!d_batch_updating) {
        d_pending_refresh_books.remove(bookName);
        refreshBars(bookName);
        refreshExplorer();
        d_app->modifiedProject();
    } else {
        scheduleRefresh(bookName);
        d_app->modifiedProject();
    }
    return bookName;
}

QString WorkbookManager::createBookFromTables(const QString &name, const QList<Table *> &tables,
                                              Table *current, QString *err)
{
    if (tables.isEmpty()) {
        setErr(err, wbTr("No worksheet was given."));
        return QString();
    }
    Folder *f = tables.first() ? tables.first()->folder() : nullptr;
    for (Table *t : tables) {
        if (!t || !t->folder()) {
            setErr(err, wbTr("No worksheet was given."));
            return QString();
        }
        if (t->folder() != f) {
            setErr(err, wbTr("All sheets of a workbook must be in the same folder."));
            return QString();
        }
        if (bookFor(t)) {
            setErr(err, wbTr("The worksheet %1 already belongs to the workbook %2.")
                                .arg(t->name(), bookFor(t)->name));
            return QString();
        }
    }
    Book nb;
    {
        QString b = sanitizeName(name.isEmpty() ? tables.first()->name() : name);
        if (b.isEmpty())
            b = QStringLiteral("Book");
        auto taken = [this, &tables](const QString &cand) {
            for (const Book &bk : d_books) {
                if (bk.name.compare(cand, Qt::CaseInsensitive) == 0
                    || bk.prefix.compare(cand, Qt::CaseInsensitive) == 0)
                    return true;
            }
            return nameTakenByOtherWindow(d_app, cand, tables, nullptr);
        };
        if (!taken(b)) {
            nb.name = b;
        } else {
            for (int i = 2;; ++i) {
                const QString cand = b + QString::number(i);
                if (!taken(cand)) {
                    nb.name = cand;
                    break;
                }
            }
        }
    }
    nb.prefix = sanitizeName(name.isEmpty() ? tables.first()->name() : name);
    if (nb.prefix.isEmpty())
        nb.prefix = nb.name;
    for (Table *t : tables)
        if (!nb.sheets.contains(t))
            nb.sheets.append(t);
    nb.current = (current && nb.sheets.contains(current)) ? current : nb.sheets.first();
    // the current sheet takes the place of the first visible one
    Table *firstShown = nullptr;
    for (Table *t : nb.sheets)
        if (isShown(t)) {
            firstShown = t;
            break;
        }
    d_books.append(nb);
    for (Table *t : nb.sheets)
        watch(t);
    d_switching = true;
    if (firstShown && firstShown != nb.current && nb.current->folder() == d_app->current_folder) {
        const QRect g = firstShown->geometry();
        const bool max = firstShown->isMaximized();
        showInPlaceOf(nb.current, g, max);
    }
    // Hiding the active sheet would activate any other window of the folder.
    Table *active = qobject_cast<Table *>(d_app->activeWindow());
    if (active != nb.current && nb.sheets.contains(active) && isShown(nb.current))
        d_app->activateSubWindow(nb.current);
    for (Table *t : nb.sheets)
        if (t != nb.current && !d_app->hidden(t)) {
            d_app->hideWindow(t);
            d_user_hidden[t] = true;
        }
    d_switching = false;
    refreshBars(nb.name);
    refreshExplorer();
    d_app->modifiedProject();
    return nb.name;
}

Table *WorkbookManager::addSheet(const QString &book, const QString &label, int index,
                                 bool activate, QString *err)
{
    const ScopedProjectUndoStep oneStep(d_app ? d_app->project() : nullptr);
    Book *b = find(book);
    if (!b) {
        setErr(err, wbTr("There is no workbook named %1.").arg(book));
        return nullptr;
    }
    QString lbl = sanitizeName(label);
    if (lbl.isEmpty())
        lbl = nextSheetLabel(*b);
    const QString hyPrefix = QString(b->prefix).replace(QLatin1Char('_'), QLatin1Char('-'));
    const bool hasHyPrefix = (hyPrefix != b->prefix);
    auto sheetNameConflicts = [this, b, &hyPrefix, hasHyPrefix](const QString &candLbl) {
        const QString fullU = b->prefix + QLatin1Char('_') + candLbl;
        const QString fullH = b->prefix + QLatin1Char('-') + candLbl;
        const QString hyU = hasHyPrefix ? (hyPrefix + QLatin1Char('_') + candLbl) : QString();
        const QString hyH = hasHyPrefix ? (hyPrefix + QLatin1Char('-') + candLbl) : QString();
        const QString hyFull = QString(fullU).replace(QLatin1Char('_'), QLatin1Char('-'));
        if (d_create_book_cache_active) {
            if (d_batch_used_names_lower.contains(fullU.toLower())
                || d_batch_used_names_lower.contains(fullH.toLower())
                || (hyFull != fullH && d_batch_used_names_lower.contains(hyFull.toLower()))
                || (hasHyPrefix
                    && (d_batch_used_names_lower.contains(hyU.toLower())
                        || (hyH != hyFull && d_batch_used_names_lower.contains(hyH.toLower()))))) {
                return true;
            }
            return d_app
                    && (d_app->alreadyUsedName(fullU) || d_app->alreadyUsedName(fullH)
                        || (hyFull != fullH && d_app->alreadyUsedName(hyFull))
                        || (hasHyPrefix
                            && (d_app->alreadyUsedName(hyU)
                                || (hyH != hyFull && d_app->alreadyUsedName(hyH)))));
        }
        for (Table *s : b->sheets) {
            if (s && sheetLabel(b->prefix, s->name()).compare(candLbl, Qt::CaseInsensitive) == 0)
                return true;
        }
        return d_app
                && (d_app->alreadyUsedName(fullU) || d_app->alreadyUsedName(fullH)
                    || (hyFull != fullH && d_app->alreadyUsedName(hyFull))
                    || (hasHyPrefix
                        && (d_app->alreadyUsedName(hyU)
                            || (hyH != hyFull && d_app->alreadyUsedName(hyH)))));
    };
    QString actualLbl = lbl;
    for (int n = 2; sheetNameConflicts(actualLbl); ++n)
        actualLbl = lbl + QString::number(n);
    const QString tname = b->prefix + QLatin1Char('_') + actualLbl;

    Folder *target = bookFolder(*b);
    const bool createInitiallyHidden = (b->current != nullptr && !activate);
    Table *t = createInitiallyHidden ? d_app->newHiddenTable(30, 2, tname, QString())
                                     : d_app->newTable(30, 2, tname, QString());
    if (!t) {
        setErr(err, wbTr("The worksheet could not be created."));
        return nullptr;
    }
    if (d_create_book_cache_active) {
        d_batch_used_names_lower.insert(tname.toLower());
        d_batch_used_names_lower.insert(t->name().toLower());
    }
    // newTable() puts the window into the current folder; keep the book in one folder
    if (target && t->folder() && t->folder() != target) {
        Folder *src = t->folder();
        src->removeWindow(t);
        target->addWindow(t);
        const QList<QTreeWidgetItem *> items =
                d_app->lv.findItems(t->name(), Qt::MatchExactly | Qt::MatchCaseSensitive);
        for (QTreeWidgetItem *it : items)
            if (it->type() == WindowListItem::WindowType
                && static_cast<WindowListItem *>(it)->window() == t)
                delete it;
        if (target != d_app->current_folder)
            t->hide();
    }
    b = find(book); // newTable() may have run nested event handling
    if (!b)
        return t;
    if (index < 0 || index > b->sheets.size())
        index = b->sheets.size();
    b->sheets.insert(index, t);
    watch(t);
    if (!b->current) {
        b->current = t; // first sheet of a new book: shown where newTable() put it
        d_user_hidden[t] = d_app->hidden(t);
    } else if (activate) {
        setCurrentSheet(t, true);
    } else {
        const bool prev = d_switching;
        d_switching = true;
        if (!d_app->hidden(t))
            d_app->hideWindow(t);
        d_user_hidden[t] = true;
        d_switching = prev;
    }
    if (!d_batch_updating) {
        refreshBars(book);
        refreshExplorer();
        d_app->modifiedProject();
    }
    return t;
}

Table *WorkbookManager::duplicateSheet(Table *t, QString *err)
{
    const ScopedProjectUndoStep oneStep(d_app ? d_app->project() : nullptr);
    if (!t) {
        setErr(err, wbTr("No worksheet was given."));
        return nullptr;
    }
    Book *b = bookFor(t);
    if (!b) {
        setErr(err, wbTr("The worksheet is not in a workbook."));
        return nullptr;
    }
    const QString bookName = b->name;
    const int idx = b->sheets.indexOf(t);
    const QString srcLabel = sheetDisplayLabel(t);
    const QString baseLabel = srcLabel.isEmpty() ? QStringLiteral("Sheet_Copy")
                                                 : (srcLabel + QStringLiteral("_Copy"));
    QPointer<Table> srcPtr(t);
    Table *dst = addSheet(bookName, baseLabel, idx >= 0 ? idx + 1 : -1, false, err);
    if (!dst || !srcPtr)
        return dst;

    dst->copy(srcPtr);
    const int nCols = std::min(srcPtr->numCols(), dst->numCols());
    for (int c = 0; c < nCols; ++c)
        dst->setColumnWidth(c, srcPtr->columnWidth(c));
    dst->showComments(srcPtr->areCommentsShown());
    if (!srcPtr->windowLabel().isEmpty()) {
        dst->setWindowLabel(srcPtr->windowLabel());
        dst->setCaptionPolicy(srcPtr->captionPolicy());
    }
    setCurrentSheet(dst, true);
    refreshExplorer();
    if (d_app)
        d_app->modifiedProject();
    return dst;
}

bool WorkbookManager::attachTable(const QString &book, Table *t, int index, QString *err)
{
    Book *b = find(book);
    if (!b) {
        setErr(err, wbTr("There is no workbook named %1.").arg(book));
        return false;
    }
    if (!t || !t->folder()) {
        setErr(err, wbTr("No worksheet was given."));
        return false;
    }
    if (const Book *other = bookFor(t)) {
        setErr(err, wbTr("The worksheet %1 already belongs to the workbook %2.")
                            .arg(t->name(), other->name));
        return false;
    }
    if (bookFolder(*b) && t->folder() != bookFolder(*b)) {
        setErr(err, wbTr("All sheets of a workbook must be in the same folder."));
        return false;
    }
    const QString bookName = b->name;
    if (index < 0 || index > b->sheets.size())
        index = b->sheets.size();
    b->sheets.insert(index, t);
    const bool hadNoCurrent = (b->current == nullptr);
    const bool shouldActivate = !hadNoCurrent && (isShown(t) || isShown(b->current));
    if (hadNoCurrent)
        b->current = t;
    watch(t);
    if (!hadNoCurrent) {
        // the attached sheet becomes the visible one (it is what the user is looking at)
        setCurrentSheet(t, shouldActivate);
    }
    refreshBars(bookName);
    refreshExplorer();
    d_app->modifiedProject();
    return true;
}

bool WorkbookManager::detachSheet(Table *t, bool show, QString *err)
{
    Book *b = bookFor(t);
    if (!b) {
        setErr(err, wbTr("The worksheet is not in a workbook."));
        return false;
    }
    const QString name = b->name;
    const int idx = b->sheets.indexOf(t);
    const bool wasCurrent = b->current == t;
    const bool wasShown = isShown(t);
    const QRect g = t->geometry();
    const bool wasMax = t->isMaximized();
    b->sheets.removeAt(idx);
    unwatch(t);
    if (b->sheets.isEmpty()) {
        eraseBook(name);
        b = nullptr;
    } else if (wasCurrent) {
        b->current = b->sheets.at(std::min(idx, int(b->sheets.size()) - 1));
        if (wasShown && b->current->folder() == d_app->current_folder)
            showInPlaceOf(b->current, g, wasMax);
    }
    if (show && t->folder() == d_app->current_folder && !isShown(t)) {
        // the sheet comes out as its own window, slightly offset from the book
        QRect ng = g.isValid() ? g.translated(30, 30) : g;
        showInPlaceOf(t, ng, false);
    } else if (!show && !wasCurrent && d_app->hidden(t)) {
        // it was hidden only because another sheet was on top (e.g. dragged to another
        // folder in the explorer): as a stand-alone table it is a normal window again
        d_app->updateWindowLists(t);
        t->setStatus(MyWidget::Normal);
    }
    if (b)
        refreshBars(name);
    refreshExplorer();
    d_app->modifiedProject();
    return true;
}

bool WorkbookManager::dissolveBook(const QString &book, QString *err)
{
    Book *b = find(book);
    if (!b) {
        setErr(err, wbTr("There is no workbook named %1.").arg(book));
        return false;
    }
    const QList<Table *> list = b->sheets;
    Table *cur = b->current;
    const bool shown = isShown(cur);
    QRect g = cur ? cur->geometry() : QRect();
    for (Table *t : list)
        unwatch(t);
    eraseBook(book);
    if (shown) {
        int k = 1;
        for (Table *t : list) {
            if (t == cur || t->folder() != d_app->current_folder)
                continue;
            showInPlaceOf(t, g.isValid() ? g.translated(30 * k, 30 * k) : g, false);
            ++k;
        }
        if (cur)
            d_app->activateSubWindow(cur);
    }
    refreshExplorer();
    d_app->modifiedProject();
    return true;
}

bool WorkbookManager::deleteSheet(Table *t, bool confirm, QString *err)
{
    if (!t) {
        setErr(err, wbTr("No worksheet was given."));
        return false;
    }
    QPointer<WorkbookManager> selfGuard(this);
    QPointer<ApplicationWindow> appGuard(d_app);
    QPointer<Table> safe(t);
    if (confirm && !nonInteractive(d_app)) {
        const auto ans = SafeModal::question(
                d_app, wbTr("Delete Sheet"),
                wbTr("Delete the sheet %1 and its data?\nYou can undo this with Ctrl+Z.").arg(t->name()),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (ans != QMessageBox::Yes || !selfGuard || !appGuard || !safe)
            return false;
    }
    safe->askOnCloseEvent(false);
    // Remove via the aspect tree so the shared project QUndoStack is not wiped (preserving other
    // sheets' Undo history and allowing Ctrl+Z to restore the deleted sheet).
    if (safe->d_future_table && safe->d_future_table->parentAspect() != nullptr)
        safe->d_future_table->remove();
    else
        safe->close();
    return true;
}

bool WorkbookManager::renameSheet(Table *t, const QString &label, QString *err)
{
    Book *b = bookFor(t);
    if (!b) {
        setErr(err, wbTr("The worksheet is not in a workbook."));
        return false;
    }
    const QString lbl = sanitizeName(label);
    if (lbl.isEmpty()) {
        setErr(err, wbTr("Please enter a sheet name (letters, digits, _ or -)."));
        return false;
    }
    const QString bookName = b->name;
    const QString prefix = b->prefix;
    const QString curName = t->name();
    const QString curLabel = sheetLabel(prefix, curName);
    if (lbl == curLabel)
        return true;
    const bool prefixed = curLabel != curName;
    const QString newName = prefixed ? prefix + QLatin1Char('_') + lbl : lbl;
    // ApplicationWindow::renameWindow normalizes '_' to '-', so effectiveNew is the actual
    // window name that renameWindow will assign.
    const QString effectiveNew = QString(newName).replace(QLatin1Char('_'), QLatin1Char('-'));
    const QString effectiveLbl = QString(lbl).replace(QLatin1Char('_'), QLatin1Char('-'));
    const QString effectiveResultLabel = sheetLabel(prefix, effectiveNew);
    for (Table *s : b->sheets) {
        if (!s || s == t)
            continue;
        const QString sName = s->name();
        const QString sLabel = sheetLabel(prefix, sName);
        if (sLabel.compare(lbl, Qt::CaseInsensitive) == 0
            || sLabel.compare(effectiveLbl, Qt::CaseInsensitive) == 0
            || sLabel.compare(effectiveResultLabel, Qt::CaseInsensitive) == 0
            || sName.compare(newName, Qt::CaseInsensitive) == 0
            || sName.compare(effectiveNew, Qt::CaseInsensitive) == 0) {
            setErr(err, wbTr("The sheet could not be renamed to %1 (the name is invalid or already used).")
                                .arg(lbl));
            return false;
        }
    }
    if (newName == curName || effectiveNew == curName)
        return true;
    if (!d_app) {
        setErr(err, wbTr("The sheet could not be renamed to %1 (the name is invalid or already used).")
                            .arg(effectiveNew));
        return false;
    }
    bool nameConflict = (newName != curName && d_app->alreadyUsedName(newName))
            || (effectiveNew != curName && d_app->alreadyUsedName(effectiveNew));
    if (!nameConflict && prefixed) {
        const QString altU = prefix + QLatin1Char('_') + lbl;
        const QString altH = prefix + QLatin1Char('-') + lbl;
        nameConflict = (altU != curName && d_app->alreadyUsedName(altU))
                || (altH != curName && d_app->alreadyUsedName(altH));
    }
    if (nameConflict) {
        setErr(err, wbTr("The sheet could not be renamed to %1 (the name is invalid or already used).")
                            .arg(effectiveNew));
        return false;
    }
    // renameWindow -> Table::handleAspectDescriptionChange also rewrites the formula references
    // of the other tables (one undo step with the rename).
    if (!d_app->renameWindow(t, newName)) {
        setErr(err, wbTr("The sheet could not be renamed to %1 (the name is invalid or already used).")
                            .arg(newName));
        return false;
    }
    t->setProperty("_tg_sheet_label", QVariant());
    refreshBars(bookName);
    return true;
}

bool WorkbookManager::renameBook(const QString &book, const QString &newName, QString *err)
{
    Book *b = find(book);
    if (!b) {
        setErr(err, wbTr("There is no workbook named %1.").arg(book));
        return false;
    }
    const QString nn = sanitizeName(newName);
    if (nn.isEmpty()) {
        setErr(err, wbTr("Please enter a workbook name (letters, digits, _ or -)."));
        return false;
    }
    if (nn == b->name)
        return true;
    if (find(nn)) {
        setErr(err, wbTr("A workbook named %1 already exists.").arg(nn));
        return false;
    }
    if (nameTakenByOtherWindow(d_app, nn, b->sheets, err)) // nor the name of another window
        return false;
    // The sheets keep their table names (and so every graph / formula reference); the old
    // name stays the prefix that is left out of the tab labels.
    const QString oldName = b->name;
    b->name = nn;
    for (auto it = d_archived_sheets.begin(); it != d_archived_sheets.end(); ++it) {
        if (it.value().bookName == oldName) {
            it.value().bookName = nn;
            if (QObject *obj = it.key())
                obj->setProperty("_tg_archived_book", nn);
        }
    }
    refreshBars(nn);
    refreshExplorer();
    d_app->modifiedProject();
    return true;
}

bool WorkbookManager::moveSheet(const QString &book, int from, int to, QString *err)
{
    Book *b = find(book);
    if (!b) {
        setErr(err, wbTr("There is no workbook named %1.").arg(book));
        return false;
    }
    if (from < 0 || from >= b->sheets.size()) {
        setErr(err, wbTr("Sheet index out of range."));
        return false;
    }
    to = std::max(0, std::min(to, int(b->sheets.size()) - 1));
    if (from != to) {
        b->sheets.move(from, to);
        refreshBars(book);
        d_app->modifiedProject();
    }
    return true;
}

bool WorkbookManager::setCurrentSheet(Table *t, bool activate, QString *err)
{
    Book *b = bookFor(t);
    if (!b) {
        setErr(err, wbTr("The worksheet is not in a workbook."));
        return false;
    }
    QPointer<Table> safeTarget(t);
    QPointer<Table> old(b->current);
    b->current = t;
    const QString name = b->name;
    if (activate && d_app) {
        const bool prev = d_switching;
        d_switching = true;
        if (safeTarget && safeTarget->folder() == d_app->current_folder) {
            QRect g;
            bool max = false;
            if (old && old != safeTarget && isShown(old)) {
                g = old->geometry();
                max = old->isMaximized();
            } else if (old && old != safeTarget) {
                g = d_last_geometry.value(old);
                max = d_last_maximized.value(old, false);
            }
            if (!isShown(safeTarget) || g.isValid() || max)
                showInPlaceOf(safeTarget, g, max);
            else
                d_app->activateSubWindow(safeTarget);
            if (Book *bkAfter = find(name)) {
                QList<QPointer<Table>> others;
                for (Table *s : bkAfter->sheets)
                    if (s && s != safeTarget)
                        others << QPointer<Table>(s);
                for (const QPointer<Table> &sp : others) {
                    if (sp && !d_app->hidden(sp)) {
                        d_app->hideWindow(sp);
                        d_user_hidden[sp] = true;
                    }
                }
            }
            if (safeTarget) {
                if (Folder *f = safeTarget->folder())
                    f->setActiveWindow(safeTarget);
                d_app->d_workspace.setActiveSubWindow(safeTarget);
            }
        } else if (safeTarget) {
            // book in another folder: swap the hidden flags, it shows when the folder opens
            if (Book *bkAfter = find(name)) {
                QList<QPointer<Table>> others;
                for (Table *s : bkAfter->sheets)
                    if (s && s != safeTarget)
                        others << QPointer<Table>(s);
                for (const QPointer<Table> &sp : others) {
                    if (sp && !d_app->hidden(sp)) {
                        d_app->hideWindow(sp);
                        d_user_hidden[sp] = true;
                    }
                }
            }
            if (safeTarget) {
                d_app->updateWindowLists(safeTarget);
                safeTarget->setStatus(MyWidget::Normal);
                d_user_hidden[safeTarget] = false;
                if (Folder *f = safeTarget->folder())
                    f->setActiveWindow(safeTarget);
            }
        }
        d_switching = prev;
    }
    refreshBars(name);
    if (old != safeTarget && d_app)
        d_app->modifiedProject();
    return true;
}

// ---------------------------------------------------------------------------
// Visibility tracking
// ---------------------------------------------------------------------------
bool WorkbookManager::eventFilter(QObject *watched, QEvent *event)
{
    if (d_shutdown)
        return QObject::eventFilter(watched, event);
    if (watched == d_app) {
        if (event->type() == QEvent::LanguageChange)
            retranslateUi();
        return QObject::eventFilter(watched, event);
    }
    Table *t = qobject_cast<Table *>(watched);
    if (!t)
        return QObject::eventFilter(watched, event);
    switch (event->type()) {
    case QEvent::ShowToParent:
        d_user_hidden[t] = false;
        if (!d_switching) {
            QPointer<Table> safe(t);
            QTimer::singleShot(0, this, [this, safe]() {
                if (safe && !d_shutdown)
                    checkShown(safe);
            });
        }
        break;
    case QEvent::HideToParent:
        if (d_app && d_app->hidden(t))
            d_user_hidden[t] = true;
        break;
    case QEvent::Move:
    case QEvent::Resize:
        if (!t->isHidden()) {
            d_last_maximized[t] = t->isMaximized();
            if (!t->isMaximized())
                d_last_geometry[t] = t->geometry();
        }
        break;
    case QEvent::Close: {
        // remember where the book was before the window goes away
        if (!t->isHidden()) {
            d_last_maximized[t] = t->isMaximized();
            if (!t->isMaximized())
                d_last_geometry[t] = t->geometry();
        }
        Book *b = bookFor(t);
        if (b && !b->sheets.isEmpty() && t->askOnCloseEvent() && d_app && !nonInteractive(d_app)) {
            QPointer<Table> safe(t);
            QPointer<ApplicationWindow> safeApp(d_app);
            QPointer<WorkbookManager> safeThis(this);
            const QString bookName = b->name;
            const bool multiSheet = (b->sheets.size() >= 2);
            SafeWidgetGuard<QMessageBox> boxGuard{ QPointer<QMessageBox>(new QMessageBox(d_app)) };
            if (!boxGuard.ptr)
                return false;
            QMessageBox *msgBox = boxGuard.ptr.data();
            msgBox->setIcon(QMessageBox::Question);
            msgBox->setWindowTitle(wbTr("Close Workbook"));
            if (multiSheet) {
                msgBox->setText(wbTr("Workbook \"%1\" has %2 sheets (active sheet: \"%3\").\n"
                                     "What would you like to do?")
                                        .arg(b->name)
                                        .arg(b->sheets.size())
                                        .arg(t->name()));
            } else {
                msgBox->setText(wbTr("Workbook \"%1\" has 1 sheet (\"%2\").\n"
                                     "What would you like to do?")
                                        .arg(b->name)
                                        .arg(t->name()));
            }
            QPushButton *btnHideBook =
                    msgBox->addButton(wbTr("Hide Workbook"), QMessageBox::AcceptRole);
            QPushButton *btnDeleteSheet = multiSheet
                    ? msgBox->addButton(wbTr("Delete This Sheet Only"), QMessageBox::DestructiveRole)
                    : nullptr;
            QPushButton *btnDeleteBook =
                    msgBox->addButton(wbTr("Delete Entire Workbook"), QMessageBox::DestructiveRole);
            QPushButton *btnCancel =
                    msgBox->addButton(wbTr("Cancel"), QMessageBox::RejectRole);
            msgBox->setDefaultButton(btnHideBook);
            msgBox->setEscapeButton(btnCancel);
            boxGuard.ptr->exec();

            event->ignore();
            if (!safeThis || !safeApp || !safe || !boxGuard.ptr || d_shutdown || !d_app)
                return true;

            QAbstractButton *clicked = boxGuard.ptr->clickedButton();

            if (clicked == btnHideBook) {
                if (Book *bk = find(bookName)) {
                    const bool prev = d_switching;
                    d_switching = true;
                    QList<QPointer<Table>> sheetsCopy;
                    for (Table *s : bk->sheets)
                        if (s)
                            sheetsCopy << QPointer<Table>(s);
                    for (const QPointer<Table> &sp : sheetsCopy) {
                        if (!safeThis || !safeApp || d_shutdown || !d_app)
                            break;
                        if (sp && !d_app->hidden(sp))
                            d_app->hideWindow(sp);
                        if (sp && safeThis)
                            d_user_hidden[sp] = true;
                    }
                    if (safeThis)
                        d_switching = prev;
                }
            } else if (btnDeleteSheet && clicked == btnDeleteSheet) {
                QTimer::singleShot(0, this, [safeThis, safeApp, safe]() {
                    if (safeThis && safeApp && safe && !safeThis->d_shutdown && safeThis->d_app)
                        safeThis->deleteSheet(safe, false);
                });
            } else if (clicked == btnDeleteBook) {
                QTimer::singleShot(0, this, [safeThis, safeApp, bookName]() {
                    if (!safeThis || !safeApp || safeThis->d_shutdown || !safeThis->d_app)
                        return;
                    Book *bk = safeThis->find(bookName);
                    if (!bk || bk->sheets.isEmpty())
                        return;
                    QPointer<Table> curSheet(bk->current);
                    QList<QPointer<Table>> ordered;
                    for (Table *s : bk->sheets) {
                        if (s && s != curSheet) {
                            safeThis->d_user_hidden[s] = true;
                            ordered << QPointer<Table>(s);
                        }
                    }
                    if (curSheet) {
                        safeThis->d_user_hidden[curSheet] = true;
                        ordered << curSheet;
                    }
                    QUndoStack *us = nullptr;
                    for (const QPointer<Table> &sp : ordered) {
                        if (sp && sp->d_future_table && sp->d_future_table->undoStack()) {
                            us = sp->d_future_table->undoStack();
                            break;
                        }
                    }
                    if (us)
                        us->beginMacro(wbTr("Delete Workbook %1").arg(bookName));
                    for (const QPointer<Table> &sp : ordered) {
                        if (!sp || !safeThis || !safeApp || safeThis->d_shutdown)
                            continue;
                        sp->askOnCloseEvent(false);
                        if (sp->d_future_table && sp->d_future_table->parentAspect() != nullptr)
                            sp->d_future_table->remove();
                        else
                            sp->close();
                    }
                    if (us)
                        us->endMacro();
                });
            }
            return true;
        }
        break;
    }
    default:
        break;
    }
    return QObject::eventFilter(watched, event);
}

void WorkbookManager::checkShown(Table *t)
{
    Book *b = bookFor(t);
    if (!b || !isShown(t))
        return;
    const QString name = b->name;
    if (b->current != t) {
        // shown from outside (project explorer, Window menu, Find ...): it takes the book's place
        setCurrentSheet(t, true);
        return;
    }
    bool hidOne = false;
    d_switching = true;
    QList<QPointer<Table>> others;
    for (Table *s : b->sheets)
        if (s && s != t)
            others << QPointer<Table>(s);
    for (const QPointer<Table> &sp : others) {
        if (sp && isShown(sp)) {
            d_app->hideWindow(sp);
            d_user_hidden[sp] = true;
            hidOne = true;
        }
    }
    d_switching = false;
    refreshBars(name);
}

void WorkbookManager::onTableClosed(Table *t, bool preserveForRedo)
{
    if (!t || d_shutdown)
        return;
    // A sheet taken out of its workbook may have the name of that workbook; Undo keeps it.
    t->setProperty("_tg_beside_book",
                   preserveForRedo && find(t->name()) ? QVariant(t->name()) : QVariant());
    Book *b = bookFor(t);
    if (!b) {
        if (!preserveForRedo)
            d_archived_sheets.remove(t);
        return;
    }
    if (preserveForRedo) {
        ArchivedSheet arch;
        arch.bookName = b->name;
        arch.bookPrefix = b->prefix;
        arch.index = b->sheets.indexOf(t);
        arch.wasCurrent = (b->current == t);
        d_archived_sheets.insert(t, arch);
        t->setProperty("_tg_archived_book", b->name);
        removeSheetInternal(t, false);
        connect(t, &QObject::destroyed, this, [this](QObject *o) {
            d_archived_sheets.remove(o);
        });
    } else {
        d_archived_sheets.remove(t);
        t->setProperty("_tg_archived_book", QVariant());
        removeSheetInternal(t, false);
    }
}

void WorkbookManager::onTableReadded(Table *t)
{
    if (!t || d_shutdown || !d_archived_sheets.contains(t)) {
        if (t)
            t->setProperty("_tg_archived_book", QVariant());
        return;
    }
    t->setProperty("_tg_archived_book", QVariant());
    const ArchivedSheet arch = d_archived_sheets.take(t);
    if (bookFor(t))
        return;
    Book *b = find(arch.bookName);
    if (b && (!bookFolder(*b) || bookFolder(*b) == t->folder())) {
        const QString bname = b->name;
        const int ins = std::max(0, std::min(arch.index, int(b->sheets.size())));
        b->sheets.insert(ins, t);
        const bool makeCurrent = (!b->current || arch.wasCurrent);
        if (!b->current)
            b->current = t;
        watch(t);
        if (makeCurrent) {
            setCurrentSheet(t, true);
        } else if (d_app) {
            const bool prev = d_switching;
            d_switching = true;
            if (!d_app->hidden(t))
                d_app->hideWindow(t);
            d_user_hidden[t] = true;
            d_switching = prev;
        }
        refreshBars(bname);
        refreshExplorer();
    } else {
        Book nb;
        const QList<Table *> ownSheets { t };
        QString base = sanitizeName(arch.bookName.isEmpty() ? QStringLiteral("Book") : arch.bookName);
        if (base.isEmpty())
            base = QStringLiteral("Book");
        auto taken = [this, &ownSheets](const QString &cand) {
            for (const Book &bk : d_books) {
                if (bk.name.compare(cand, Qt::CaseInsensitive) == 0
                    || bk.prefix.compare(cand, Qt::CaseInsensitive) == 0)
                    return true;
            }
            return nameTakenByOtherWindow(d_app, cand, ownSheets, nullptr);
        };
        if (!taken(base)) {
            nb.name = base;
        } else {
            for (int i = 2;; ++i) {
                const QString cand = base + QString::number(i);
                if (!taken(cand)) {
                    nb.name = cand;
                    break;
                }
            }
        }
        nb.prefix = arch.bookPrefix.isEmpty() ? nb.name : arch.bookPrefix;
        nb.sheets << t;
        nb.current = t;
        d_books.append(nb);
        watch(t);
        refreshBars(nb.name);
        refreshExplorer();
    }
}

// ---------------------------------------------------------------------------
// Sheet tab bar
// ---------------------------------------------------------------------------
void WorkbookManager::removeBar(Table *t)
{
    if (!t)
        return;
    if (QWidget *bar = t->findChild<QWidget *>(QString::fromLatin1(kBarObjectName))) {
        bar->hide();
        bar->setParent(nullptr);
        bar->deleteLater();
    }
    t->syncOriginWorksheetTabBar();
}

void WorkbookManager::scheduleRefresh(const QString &book)
{
    if (d_shutdown || book.isEmpty())
        return;
    d_pending_refresh_books.insert(book);
    if (!d_batch_updating)
        armPendingRefreshTimer();
}

void WorkbookManager::armPendingRefreshTimer()
{
    if (d_shutdown || d_refresh_timer_armed || d_pending_refresh_books.isEmpty())
        return;
    d_refresh_timer_armed = true;
    QTimer::singleShot(0, this, [this]() {
        d_refresh_timer_armed = false;
        if (d_shutdown || d_batch_updating || d_pending_refresh_books.isEmpty())
            return;
        const QSet<QString> pending = std::move(d_pending_refresh_books);
        d_pending_refresh_books.clear();
        for (const QString &b : pending)
            refreshBars(b);
        refreshExplorer();
    });
}

void WorkbookManager::syncBookWindowTitles(const Book &b)
{
    if (d_shutdown || d_updating_titles)
        return;
    d_updating_titles = true;
    for (Table *s : b.sheets) {
        if (!s)
            continue;
        QString targetTitle = b.name;
        if (s->captionPolicy() == MyWidget::Label && !s->windowLabel().isEmpty())
            targetTitle = s->windowLabel();
        else if (s->captionPolicy() == MyWidget::Both && !s->windowLabel().isEmpty())
            targetTitle = b.name + QStringLiteral(" - ") + s->windowLabel();
        if (s->windowTitle() != targetTitle)
            s->setWindowTitle(targetTitle);
    }
    d_updating_titles = false;
}

void WorkbookManager::syncActiveUiForBook(const Book *b) const
{
    if (!d_app || d_shutdown || d_batch_updating || !b)
        return;
    QMdiSubWindow *act = d_app->activeWindow();
    if (!act)
        return;
    for (Table *s : b->sheets) {
        if (s == act) {
            d_app->windowActivated(act);
            return;
        }
    }
}

void WorkbookManager::refreshBars(const QString &book)
{
    if (d_batch_updating || d_shutdown)
        return;
    Book *b = find(book);
    if (!b)
        return;
    prune(*b);
    if (b->sheets.isEmpty()) {
        eraseBook(book);
        return;
    }
    const Book copy = *b;
    syncBookWindowTitles(copy);
    for (Table *t : copy.sheets) {
        if (t && (isShown(t) || t == copy.current))
            refreshBar(t, copy);
    }
    syncActiveUiForBook(&copy);
}

void WorkbookManager::refreshBar(Table *t, const Book &b)
{
    if (!t || !t->widget())
        return;
    QWidget *bar = t->findChild<QWidget *>(QString::fromLatin1(kBarObjectName));
    QTabBar *tabs = nullptr;
    if (!bar) {
        auto *root = qobject_cast<QBoxLayout *>(t->widget()->layout());
        if (!root)
            return;
        bar = new QWidget(t->widget());
        bar->setObjectName(QString::fromLatin1(kBarObjectName));
        auto *h = new QHBoxLayout(bar);
        h->setContentsMargins(2, 0, 2, 2);
        h->setSpacing(2);
        tabs = new QTabBar(bar);
        tabs->setObjectName(QString::fromLatin1(kTabBarObjectName));
        tabs->setAccessibleName(wbTr("Workbook Sheet Tabs"));
        tabs->setShape(QTabBar::RoundedSouth);
        tabs->setMovable(true);
        tabs->setExpanding(false);
        tabs->setDocumentMode(true);
        tabs->setUsesScrollButtons(true);
        tabs->setElideMode(Qt::ElideRight);
        tabs->setContextMenuPolicy(Qt::CustomContextMenu);
        auto *plus = new QToolButton(bar);
        plus->setObjectName(QStringLiteral("torigraph_workbook_add_sheet"));
        plus->setText(QStringLiteral("+"));
        plus->setAutoRaise(true);
        plus->setToolTip(wbTr("Add a sheet to this workbook"));
        plus->setAccessibleName(wbTr("Add a sheet to this workbook"));
        h->addWidget(tabs, 0);
        h->addWidget(plus, 0);
        h->addStretch(1);
        root->addWidget(bar);

        QPointer<Table> self(t);
        auto sheetAt = [tabs](int i) -> QString { return tabs->tabData(i).toString(); };
        connect(tabs, &QTabBar::currentChanged, this, [this, self, sheetAt](int i) {
            if (!self || i < 0 || d_shutdown)
                return;
            const QString target = sheetAt(i);
            if (target == self->name())
                return;
            // switch after the click has been handled (the window holding this bar gets hidden)
            QTimer::singleShot(0, this, [this, self, target]() {
                if (!self || d_shutdown)
                    return;
                const Book *bk = bookFor(self);
                if (!bk)
                    return;
                for (Table *s : bk->sheets)
                    if (s && s->name() == target) {
                        setCurrentSheet(s, true);
                        return;
                    }
            });
        });
        connect(tabs, &QTabBar::tabMoved, this, [this, self, tabs](int, int) {
            if (!self || d_shutdown)
                return;
            Book *bk = bookFor(self);
            if (!bk)
                return;
            QList<Table *> order;
            for (int i = 0; i < tabs->count(); ++i)
                for (Table *s : bk->sheets)
                    if (s && s->name() == tabs->tabData(i).toString() && !order.contains(s))
                        order << s;
            for (Table *s : bk->sheets)
                if (!order.contains(s))
                    order << s;
            bk->sheets = order;
            d_app->modifiedProject();
            // visible/current bars follow; this one is still being dragged
            const Book copy = *bk;
            for (Table *s : copy.sheets)
                if (s && s != self && (isShown(s) || s == copy.current))
                    refreshBar(s, copy);
        });
        connect(tabs, &QTabBar::tabBarDoubleClicked, this, [this, self, sheetAt](int i) {
            if (!self || i < 0 || d_shutdown)
                return;
            const Book *bk = bookFor(self);
            if (!bk)
                return;
            for (Table *s : bk->sheets)
                if (s && s->name() == sheetAt(i)) {
                    showRenameSheetDialog(s);
                    return;
                }
        });
        connect(tabs, &QWidget::customContextMenuRequested, this,
                [this, self, tabs, sheetAt](const QPoint &pos) {
                    if (!self || d_shutdown || nonInteractive(d_app))
                        return;
                    const Book *bk = bookFor(self);
                    if (!bk)
                        return;
                    Table *target = self;
                    const int i = tabs->tabAt(pos);
                    if (i >= 0)
                        for (Table *s : bk->sheets)
                            if (s && s->name() == sheetAt(i))
                                target = s;
                    QPointer<QMenu> menu = new QMenu(tabs);
                    buildSheetMenu(menu, target, true);
                    menu->exec(tabs->mapToGlobal(pos));
                    if (menu)
                        delete menu.data();
                });
        connect(plus, &QToolButton::clicked, this, [this, self]() {
            if (!self || d_shutdown)
                return;
            const Book *bk = bookFor(self);
            if (!bk)
                return;
            const QString name = bk->name;
            QTimer::singleShot(0, this, [this, name]() {
                if (!d_shutdown && find(name))
                    addSheet(name, QString(), -1, true);
            });
        });
    } else {
        tabs = bar->findChild<QTabBar *>(QString::fromLatin1(kTabBarObjectName));
        if (!tabs)
            return;
    }

    const bool prevBarUpdates = bar->updatesEnabled();
    bar->setUpdatesEnabled(false);
    const QSignalBlocker blocker(tabs);
    while (tabs->count() > b.sheets.size())
        tabs->removeTab(tabs->count() - 1);
    int cur = 0;
    for (int i = 0; i < b.sheets.size(); ++i) {
        Table *s = b.sheets.at(i);
        const QString label = sheetDisplayLabel(s);
        if (i >= tabs->count())
            tabs->addTab(label);
        else if (tabs->tabText(i) != label)
            tabs->setTabText(i, label);
        tabs->setTabData(i, s->name());
        tabs->setTabToolTip(i,
                            wbTr("Workbook %1, worksheet %2 (graphs and formulas refer to "
                                 "this name)")
                                    .arg(b.name, s->name()));
        if (s == t)
            cur = i;
    }
    tabs->setCurrentIndex(cur);
    tabs->setAccessibleName(wbTr("Workbook Sheet Tabs"));
    bar->setToolTip(wbTr("Workbook %1").arg(b.name));
    if (QToolButton *plus = bar->findChild<QToolButton *>(
                QStringLiteral("torigraph_workbook_add_sheet"), Qt::FindDirectChildrenOnly)) {
        const QString addTip = wbTr("Add a sheet to this workbook");
        plus->setToolTip(addTip);
        plus->setAccessibleName(addTip);
    }
    bar->setUpdatesEnabled(prevBarUpdates);
    bar->show();
    if (QWidget *origBar = t->findChild<QWidget *>(QStringLiteral("OriginWorksheetTabBar")))
        origBar->setVisible(false);
    t->syncOriginWorksheetTabBar();
}

// ---------------------------------------------------------------------------
// Menus and dialogs
// ---------------------------------------------------------------------------
void WorkbookManager::showRenameSheetDialog(Table *t)
{
    if (!t || nonInteractive(d_app))
        return;
    QPointer<WorkbookManager> selfGuard(this);
    QPointer<ApplicationWindow> appGuard(d_app);
    QPointer<Table> safe(t);
    bool ok = false;
    const QString cur = effectiveSheetDisplayLabel(appGuard.data(), t);
    const QString text = SafeModal::getText(
            appGuard.data(), wbTr("Rename Sheet"),
            wbTr("Sheet name (letters, digits, _ or -).\nGraphs and column formulas that name "
                 "this sheet (%1) follow the new name.")
                    .arg(t->name()),
            QLineEdit::Normal, cur, &ok);
    if (!ok || !selfGuard || !appGuard || !safe || selfGuard->d_shutdown)
        return;
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty() || trimmed == cur)
        return;
    if (Book *b = selfGuard->bookFor(safe)) {
        Q_UNUSED(b);
        QString err;
        if (!selfGuard->renameSheet(safe, text, &err) && !err.isEmpty())
            SafeModal::warning(appGuard.data(), wbTr("Rename Sheet"), err);
    } else {
        const QString lbl = sanitizeName(trimmed);
        if (lbl.isEmpty()) {
            SafeModal::warning(appGuard.data(), wbTr("Rename Sheet"),
                               wbTr("Please enter a sheet name (letters, digits, _ or -)."));
            return;
        }
        safe->setProperty("_tg_sheet_label", lbl);
        safe->syncOriginWorksheetTabBar();
        if (appGuard) {
            appGuard->modifiedProject();
            if (GraphInspectorDock *insp = appGuard->graphInspectorDock())
                insp->refreshAll();
            if (appGuard->activeWindow() == safe)
                appGuard->windowActivated(safe);
        }
    }
}

void WorkbookManager::showSheetPropertiesDialog(Table *t)
{
    if (!t || nonInteractive(d_app))
        return;
    QPointer<Table> safe(t);
    QPointer<WorkbookManager> safeThis(this);
    QPointer<ApplicationWindow> safeApp(d_app);
    SafeWidgetGuard<QDialog> dlgGuard{ QPointer<QDialog>(new QDialog(d_app)) };
    if (!dlgGuard.ptr)
        return;
    QDialog *dlg = dlgGuard.ptr.data();
    dlg->setObjectName(QStringLiteral("WorksheetPropertiesDialog"));
    dlg->setAccessibleName(wbTr("Worksheet Properties"));
    dlg->setWindowTitle(wbTr("Worksheet Properties"));

    auto *rootLay = new QVBoxLayout(dlg);
    auto *form = new QFormLayout();
    rootLay->addLayout(form);

    auto *nameEdit = new QLineEdit(effectiveSheetDisplayLabel(d_app, t), dlg);
    nameEdit->setObjectName(QStringLiteral("WsPropSheetNameEdit"));
    nameEdit->setAccessibleName(wbTr("Sheet Name"));
    form->addRow(wbTr("Sheet Name:"), nameEdit);

    auto *labelEdit = new QLineEdit(t->windowLabel(), dlg);
    labelEdit->setObjectName(QStringLiteral("WsPropLabelEdit"));
    labelEdit->setAccessibleName(wbTr("Window Label"));
    form->addRow(wbTr("Window Label:"), labelEdit);

    auto *rowsSpin = new QSpinBox(dlg);
    rowsSpin->setObjectName(QStringLiteral("WsPropRowsSpin"));
    rowsSpin->setAccessibleName(wbTr("Rows"));
    // never below the size of the table: the spin box would clamp it, and OK cut the table
    rowsSpin->setRange(1, qMax(1000000, t->numRows()));
    rowsSpin->setValue(qMax(1, t->numRows()));
    form->addRow(wbTr("Rows:"), rowsSpin);

    auto *colsSpin = new QSpinBox(dlg);
    colsSpin->setObjectName(QStringLiteral("WsPropColsSpin"));
    colsSpin->setAccessibleName(wbTr("Columns"));
    colsSpin->setRange(1, qMax(10000, t->numCols()));
    colsSpin->setValue(qMax(1, t->numCols()));
    form->addRow(wbTr("Columns:"), colsSpin);

    auto *hdrCheck = new QCheckBox(wbTr("Show Header Rows"), dlg);
    hdrCheck->setObjectName(QStringLiteral("WsPropShowHeadersCheck"));
    hdrCheck->setAccessibleName(wbTr("Show Header Rows"));
    hdrCheck->setChecked(t->areCommentsShown());
    form->addRow(QString(), hdrCheck);

    auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, dlg);
    btns->setObjectName(QStringLiteral("WsPropButtonBox"));
    connect(btns, &QDialogButtonBox::accepted, dlg, &QDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, dlg, &QDialog::reject);
    rootLay->addWidget(btns);

    if (dlgGuard.ptr->exec() != QDialog::Accepted || !safeThis || !safeApp || !safe
        || !dlgGuard.ptr || d_shutdown || !d_app) {
        return;
    }

    const QString oldSheet = effectiveSheetDisplayLabel(d_app, safe);
    const QString newSheet = sanitizeName(nameEdit->text().trimmed());
    if (!newSheet.isEmpty() && newSheet != oldSheet) {
        if (bookFor(safe)) {
            QString err;
            if (!renameSheet(safe, newSheet, &err) && !err.isEmpty()) {
                SafeModal::warning(d_app, wbTr("Rename Sheet"), err);
                if (!safeThis || !safeApp || !safe || !dlgGuard.ptr || d_shutdown || !d_app)
                    return;
            }
        } else {
            safe->setProperty("_tg_sheet_label", newSheet);
            safe->syncOriginWorksheetTabBar();
        }
    }
    const QString newLabel = labelEdit->text();
    if (safe->windowLabel() != newLabel)
        safe->setWindowLabel(newLabel);
    if (rowsSpin->value() != safe->numRows())
        safe->setNumRows(rowsSpin->value());
    if (colsSpin->value() != safe->numCols())
        safe->setNumCols(colsSpin->value());
    if (hdrCheck->isChecked() != safe->areCommentsShown())
        safe->showComments(hdrCheck->isChecked());
    if (d_app) {
        d_app->modifiedProject();
        if (GraphInspectorDock *insp = d_app->graphInspectorDock())
            insp->refreshAll();
        if (d_app->activeWindow() == safe)
            d_app->windowActivated(safe);
    }
}

void WorkbookManager::showRenameBookDialog(const QString &book)
{
    if (!find(book) || nonInteractive(d_app))
        return;
    QPointer<WorkbookManager> selfGuard(this);
    QPointer<ApplicationWindow> appGuard(d_app);
    bool ok = false;
    const QString text = SafeModal::getText(
            appGuard.data(), wbTr("Rename Workbook"),
            wbTr("Workbook name (letters, digits, _ or -).\nThe sheets keep their names, so graphs "
                 "and formulas are not affected."),
            QLineEdit::Normal, book, &ok);
    if (!selfGuard || !appGuard || !ok || selfGuard->d_shutdown || !selfGuard->find(book))
        return;
    if (text.trimmed().isEmpty() || text.trimmed() == book)
        return;
    QString err;
    if (!selfGuard->renameBook(book, text, &err) && !err.isEmpty())
        SafeModal::warning(appGuard.data(), wbTr("Rename Workbook"), err);
}

void WorkbookManager::buildSheetMenu(QMenu *menu, Table *t, bool fromTab)
{
    if (!menu || !t)
        return;
    QPointer<Table> sp(t);
    Book *b = bookFor(t);
    auto later = [this](std::function<void()> fn) {
        QTimer::singleShot(0, this, [this, fn]() {
            if (!d_shutdown)
                fn();
        });
    };

    auto ensureBookForStandalone = [this](Table *tbl) -> QString {
        if (!tbl)
            return QString();
        if (Book *existing = bookFor(tbl))
            return existing->name;
        return createBookFromTables(tbl->name(), QList<Table *>() << tbl, tbl);
    };

    menu->addAction(wbTr("&Insert Sheet"), this, [this, sp, later, ensureBookForStandalone]() {
        later([this, sp, ensureBookForStandalone]() {
            if (!sp)
                return;
            const QString bkName = ensureBookForStandalone(sp);
            if (bkName.isEmpty())
                return;
            const Book *bk = find(bkName);
            const int idx = bk ? bk->sheets.indexOf(sp) : 0;
            addSheet(bkName, QString(), idx >= 0 ? idx : 0, true);
        });
    });
    menu->addAction(wbTr("&Add Sheet"), this, [this, sp, later, ensureBookForStandalone]() {
        later([this, sp, ensureBookForStandalone]() {
            if (!sp)
                return;
            const QString bkName = ensureBookForStandalone(sp);
            if (!bkName.isEmpty() && find(bkName))
                addSheet(bkName, QString(), -1, true);
        });
    });
    menu->addAction(wbTr("&Delete Sheet..."), this, [this, sp, later]() {
        later([this, sp]() {
            if (sp)
                deleteSheet(sp, true);
        });
    });
    menu->addAction(wbTr("&Rename Sheet..."), this, [this, sp]() {
        if (sp)
            showRenameSheetDialog(sp);
    });
    menu->addAction(wbTr("D&uplicate Sheet"), this, [this, sp, later, ensureBookForStandalone]() {
        later([this, sp, ensureBookForStandalone]() {
            if (!sp)
                return;
            if (!bookFor(sp))
                ensureBookForStandalone(sp);
            if (bookFor(sp))
                duplicateSheet(sp);
        });
    });
    menu->addAction(wbTr("&Properties..."), this, [this, sp]() {
        if (sp)
            showSheetPropertiesDialog(sp);
    });

    if (b) {
        const QString book = b->name;
        menu->addSeparator();
        const int idx = b->sheets.indexOf(t);
        QAction *left = menu->addAction(wbTr("Move Sheet &Left"), this, [this, sp, book]() {
            const Book *bk = find(book);
            if (sp && bk)
                moveSheet(book, bk->sheets.indexOf(sp), bk->sheets.indexOf(sp) - 1);
        });
        left->setEnabled(idx > 0);
        QAction *right = menu->addAction(wbTr("Move Sheet Ri&ght"), this, [this, sp, book]() {
            const Book *bk = find(book);
            if (sp && bk)
                moveSheet(book, bk->sheets.indexOf(sp), bk->sheets.indexOf(sp) + 1);
        });
        right->setEnabled(idx >= 0 && idx < b->sheets.size() - 1);
        menu->addSeparator();
        menu->addAction(wbTr("&Move Sheet Out of Workbook"), this, [this, sp, later]() {
            later([this, sp]() {
                if (sp)
                    detachSheet(sp, true);
            });
        });
        // stand-alone worksheets of the same folder can be pulled in
        QMenu *add = menu->addMenu(wbTr("Add &Existing Worksheet"));
        Folder *f = bookFolder(*b);
        int n = 0;
        if (f) {
            for (MyWidget *w : f->windowsList()) {
                Table *cand = qobject_cast<Table *>(w);
                if (!cand || bookFor(cand))
                    continue;
                QPointer<Table> cp(cand);
                add->addAction(cand->name(), this, [this, cp, book, later]() {
                    later([this, cp, book]() {
                        if (cp && find(book))
                            attachTable(book, cp);
                    });
                });
                ++n;
            }
        }
        add->setEnabled(n > 0);
        menu->addSeparator();
        menu->addAction(wbTr("Rename &Workbook..."), this,
                        [this, book]() { showRenameBookDialog(book); });
        menu->addAction(wbTr("U&ngroup Workbook (Separate Worksheets)"), this,
                        [this, book, later]() {
                            later([this, book]() {
                                if (find(book))
                                    dissolveBook(book);
                            });
                        });
    } else {
        menu->addSeparator();
        menu->addAction(wbTr("&Make Workbook from This Worksheet"), this, [this, sp, later]() {
            later([this, sp]() {
                if (sp && !bookFor(sp))
                    createBookFromTables(sp->name(), QList<Table *>() << sp, sp);
            });
        });
        QMenu *into = menu->addMenu(wbTr("Move int&o Workbook"));
        int n = 0;
        for (const Book &bk : d_books) {
            if (bookFolder(bk) != t->folder())
                continue;
            const QString book = bk.name;
            into->addAction(book, this, [this, sp, book, later]() {
                later([this, sp, book]() {
                    if (sp && find(book))
                        attachTable(book, sp);
                });
            });
            ++n;
        }
        into->setEnabled(n > 0);
    }
    Q_UNUSED(fromTab)
}

void WorkbookManager::populateWindowMenu(QMenu *menu, MyWidget *w)
{
    Table *t = qobject_cast<Table *>(w);
    if (!menu || !t)
        return;
    menu->addSeparator();
    QMenu *sub = menu->addMenu(wbTr("&Workbook"));
    sub->setObjectName(QStringLiteral("torigraph_workbook_window_menu"));
    buildSheetMenu(sub, t, false);
}

QAction *WorkbookManager::newWorkbookAction()
{
    if (!d_new_action) {
        d_new_action = new QAction(IconLoader::duotoneIcon(QStringLiteral("new-table"), 18),
                                   QString(), d_app);
        d_new_action->setObjectName(QStringLiteral("actionNewWorkbook"));
        connect(d_new_action, &QAction::triggered, this, [this]() {
            QString err;
            const QString name = createBook(QString(), 1, &err);
            if (name.isEmpty() && !err.isEmpty() && !nonInteractive(d_app))
                SafeModal::warning(d_app, wbTr("New Workbook"), err);
        });
        retranslateUi();
    }
    return d_new_action;
}

void WorkbookManager::retranslateUi()
{
    if (d_new_action) {
        d_new_action->setText(wbTr("New &Workbook"));
        d_new_action->setToolTip(
                wbTr("New workbook: several worksheets as sheet tabs of one window"));
        d_new_action->setStatusTip(d_new_action->toolTip());
    }
    const QList<Book> booksCopy = d_books;
    for (const Book &b : booksCopy)
        refreshBars(b.name);
    refreshExplorer();
}

void WorkbookManager::decorateListItem(QTreeWidgetItem *it, MyWidget *w) const
{
    if (!it || !qobject_cast<Table *>(w))
        return;
    const QString book = bookOf(w);
    if (book.isEmpty())
        it->setText(1, QCoreApplication::translate("ApplicationWindow", "Table"));
    else
        it->setText(1, wbTr("Sheet of %1").arg(book));
}

void WorkbookManager::refreshExplorer()
{
    if (!d_app || d_shutdown || d_batch_updating)
        return;
    QHash<const MyWidget *, QString> bookBySheet;
    for (const Book &b : d_books) {
        for (Table *t : b.sheets) {
            if (t)
                bookBySheet.insert(t, b.name);
        }
    }
    const QString plainTableType = QCoreApplication::translate("ApplicationWindow", "Table");
    for (int i = 0; i < d_app->lv.topLevelItemCount(); ++i) {
        QTreeWidgetItem *it = d_app->lv.topLevelItem(i);
        if (!it || it->type() != WindowListItem::WindowType)
            continue;
        MyWidget *w = static_cast<WindowListItem *>(it)->window();
        if (!qobject_cast<Table *>(w))
            continue;
        const QString book = bookBySheet.value(w);
        it->setText(1, book.isEmpty() ? plainTableType : wbTr("Sheet of %1").arg(book));
    }
}

// ---------------------------------------------------------------------------
// Project file
// ---------------------------------------------------------------------------
QString WorkbookManager::saveFolderBooks(Folder *folder)
{
    QString out;
    if (!folder)
        return out;
    for (int bi = d_books.size() - 1; bi >= 0; --bi) {
        prune(d_books[bi]);
        if (d_books[bi].sheets.isEmpty())
            d_books.removeAt(bi);
    }
    for (const Book &b : d_books) {
        if (bookFolder(b) != folder)
            continue;
        QString line = QStringLiteral("<workbook>\tname=") + b.name;
        line += QStringLiteral("\tprefix=") + b.prefix;
        line += QStringLiteral("\tcurrent=") + (b.current ? b.current->name() : QString());
        for (Table *t : b.sheets)
            line += QStringLiteral("\tsheet=") + t->name();
        out += line + QLatin1Char('\n');
    }
    return out;
}

QString WorkbookManager::saveBooksForWindows(const QList<MyWidget *> &windows)
{
    QString out;
    if (windows.isEmpty())
        return out;
    QSet<MyWidget *> winSet;
    for (MyWidget *w : windows)
        if (w)
            winSet.insert(w);
    for (const Book &b : d_books) {
        QList<Table *> included;
        for (Table *t : b.sheets) {
            if (t && winSet.contains(t))
                included << t;
        }
        if (included.size() < 2)
            continue;
        Table *cur = (b.current && included.contains(b.current)) ? b.current : included.first();
        QString line = QStringLiteral("<workbook>\tname=") + b.name;
        line += QStringLiteral("\tprefix=") + b.prefix;
        line += QStringLiteral("\tcurrent=") + cur->name();
        for (Table *t : included)
            line += QStringLiteral("\tsheet=") + t->name();
        out += line + QLatin1Char('\n');
    }
    return out;
}

bool WorkbookManager::restoreFromLine(const QString &line, Folder *folder,
                                      const QStringList &renamedTables)
{
    if (!d_app || !line.startsWith(QLatin1String("<workbook>")))
        return false;
    const QStringList fields = line.split(QLatin1Char('\t'));
    QString name, current, prefix;
    QStringList sheetNames;
    for (int i = 1; i < fields.size(); ++i) {
        const QString &f = fields.at(i);
        const int eq = f.indexOf(QLatin1Char('='));
        if (eq <= 0)
            continue;
        const QString key = f.left(eq);
        const QString val = f.mid(eq + 1).trimmed();
        if (key == QLatin1String("name"))
            name = val;
        else if (key == QLatin1String("current"))
            current = val;
        else if (key == QLatin1String("prefix"))
            prefix = val;
        else if (key == QLatin1String("sheet") && !val.isEmpty())
            sheetNames << val;
        // unknown keys are ignored (room for later additions)
    }
    QHash<QString, QString> renameMap;
    renameMap.reserve(renamedTables.size() / 2);
    for (int k = 0; k + 1 < renamedTables.size(); k += 2) {
        if (!renameMap.contains(renamedTables.at(k)))
            renameMap.insert(renamedTables.at(k), renamedTables.at(k + 1));
    }
    auto mapped = [&renameMap](const QString &n) { return renameMap.value(n, n); };

    QHash<QString, Table *> tablesInFolder;
    QSet<const MyWidget *> alreadyBooked;
    for (const Book &eb : d_books) {
        for (Table *et : eb.sheets)
            if (et)
                alreadyBooked.insert(et);
    }
    if (folder) {
        const QList<MyWidget *> folderWins = folder->windowsList();
        tablesInFolder.reserve(folderWins.size());
        for (MyWidget *w : folderWins) {
            if (Table *t = qobject_cast<Table *>(w)) {
                if (!tablesInFolder.contains(t->name()))
                    tablesInFolder.insert(t->name(), t);
            }
        }
    }
    auto findTable = [&tablesInFolder](const QString &n) -> Table * {
        return tablesInFolder.value(n, nullptr);
    };
    Book nb;
    QSet<Table *> seenInBook;
    seenInBook.reserve(sheetNames.size());
    for (const QString &sn : sheetNames) {
        Table *t = findTable(mapped(sn));
        if (t && !alreadyBooked.contains(t) && !seenInBook.contains(t)) {
            seenInBook.insert(t);
            nb.sheets << t;
        }
    }
    if (nb.sheets.isEmpty())
        return false;
    {
        QString b = sanitizeName(name.isEmpty() ? QStringLiteral("Book") : name);
        if (b.isEmpty())
            b = QStringLiteral("Book");
        auto taken = [this, &nb](const QString &cand) {
            for (const Book &bk : d_books) {
                if (bk.name.compare(cand, Qt::CaseInsensitive) == 0
                    || bk.prefix.compare(cand, Qt::CaseInsensitive) == 0)
                    return true;
            }
            return nameTakenByOtherWindow(d_app, cand, nb.sheets, nullptr);
        };
        if (!taken(b)) {
            nb.name = b;
        } else {
            for (int i = 2;; ++i) {
                const QString cand = b + QString::number(i);
                if (!taken(cand)) {
                    nb.name = cand;
                    break;
                }
            }
        }
    }
    nb.prefix = sanitizeName(prefix.isEmpty() ? name : prefix);
    if (nb.prefix.isEmpty())
        nb.prefix = nb.name;
    nb.current = findTable(mapped(current));
    if (!nb.current || !seenInBook.contains(nb.current))
        nb.current = nb.sheets.first();

    ApplicationWindow::BatchWindowUpdates appBatch(d_app);
    QSet<MyWidget *> hiddenSet(d_app->hiddenWindows.begin(), d_app->hiddenWindows.end());
    const QSet<MyWidget *> outSet(d_app->outWindows.begin(), d_app->outWindows.end());
    auto isSheetHiddenFast = [&](Table *t) -> bool {
        return hiddenSet.contains(t) || outSet.contains(t);
    };

    // only one sheet is visible: the current one, unless the whole book was hidden and
    // another sheet was saved visible
    if (isSheetHiddenFast(nb.current)) {
        for (Table *t : nb.sheets)
            if (!isSheetHiddenFast(t)) {
                nb.current = t;
                break;
            }
    }
    d_books.append(nb);
    const bool prevBatch = d_batch_updating;
    const bool prevSwitching = d_switching;
    d_batch_updating = true;
    d_switching = true;
    for (Table *t : nb.sheets) {
        watch(t);
        if (t != nb.current && !isSheetHiddenFast(t)) {
            d_app->hideWindow(t);
            hiddenSet.insert(t);
            d_user_hidden[t] = true;
        }
    }
    d_switching = prevSwitching;
    d_batch_updating = prevBatch;
    if (!d_batch_updating) {
        d_pending_refresh_books.remove(nb.name);
        refreshBars(nb.name);
        refreshExplorer();
        if (!d_pending_refresh_books.isEmpty())
            armPendingRefreshTimer();
    } else {
        scheduleRefresh(nb.name);
    }
    return true;
}

// ---------------------------------------------------------------------------
// Python JSON-RPC
// ---------------------------------------------------------------------------
bool WorkbookManager::handleRpc(const QString &method, const QJsonObject &params, QJsonObject &out,
                                QString *err)
{
    auto str = [&params](const char *k) {
        return params.value(QString::fromLatin1(k)).toString().trimmed();
    };
    auto tableByName = [this](const QString &n) -> Table * {
        for (MyWidget *w : d_app->windowsList())
            if (Table *t = qobject_cast<Table *>(w))
                if (t->name() == n)
                    return t;
        return nullptr;
    };
    auto needTable = [&](const char *key, Table **out) -> bool {
        const QString n = str(key);
        *out = tableByName(n);
        if (!*out) {
            setErr(err, QStringLiteral("Worksheet '%1' not found.").arg(n));
            return false;
        }
        return true;
    };
    auto finish = [&](const QString &book) {
        out = describe(book);
        out[QStringLiteral("ok")] = true;
        return true;
    };

    if (method == QLatin1String("workbook.list")) {
        QJsonArray arr;
        for (const QString &n : bookNames())
            arr.append(describe(n));
        out[QStringLiteral("ok")] = true;
        out[QStringLiteral("workbooks")] = arr;
        return true;
    }
    if (method == QLatin1String("workbook.create")) {
        const QString name = str("name");
        QList<Table *> tables;
        for (const QJsonValue &v : params.value(QStringLiteral("tables")).toArray()) {
            Table *t = tableByName(v.toString());
            if (!t) {
                setErr(err, QStringLiteral("Worksheet '%1' not found.").arg(v.toString()));
                return false;
            }
            tables << t;
        }
        // A name given here follows the rule of workbook.rename: the name of another window is
        // an error (the default names of a new workbook are left as they are).
        if (nameTakenByOtherWindow(d_app, sanitizeName(name), tables, err))
            return false;
        QString book;
        if (!tables.isEmpty()) {
            book = createBookFromTables(name, tables, nullptr, err);
        } else {
            const int n = params.value(QStringLiteral("sheets")).toInt(1);
            book = createBook(name, n, err);
        }
        if (book.isEmpty())
            return false;
        return finish(book);
    }
    if (method == QLatin1String("workbook.add_sheet")) {
        const QString book = str("book");
        const int index = params.value(QStringLiteral("index")).toInt(-1);
        const bool activate = params.value(QStringLiteral("activate")).toBool(true);
        Table *t = addSheet(book, str("name"), index, activate, err);
        if (!t)
            return false;
        finish(book);
        out[QStringLiteral("table")] = t->name();
        return true;
    }
    if (method == QLatin1String("workbook.attach_sheet")) {
        Table *t = nullptr;
        if (!needTable("table", &t))
            return false;
        const QString book = str("book");
        if (!attachTable(book, t, params.value(QStringLiteral("index")).toInt(-1), err))
            return false;
        return finish(book);
    }
    if (method == QLatin1String("workbook.detach_sheet")) {
        Table *t = nullptr;
        if (!needTable("table", &t))
            return false;
        const QString book = bookOf(t);
        if (!detachSheet(t, true, err))
            return false;
        finish(book);
        out[QStringLiteral("table")] = t->name();
        return true;
    }
    if (method == QLatin1String("workbook.set_current")) {
        Table *t = nullptr;
        if (!needTable("table", &t))
            return false;
        if (!setCurrentSheet(t, true, err))
            return false;
        return finish(bookOf(t));
    }
    if (method == QLatin1String("workbook.move_sheet")) {
        Table *t = nullptr;
        if (!needTable("table", &t))
            return false;
        const QString book = bookOf(t);
        if (book.isEmpty()) {
            setErr(err, wbTr("The worksheet is not in a workbook."));
            return false;
        }
        if (!moveSheet(book, sheets(book).indexOf(t), params.value(QStringLiteral("index")).toInt(),
                       err))
            return false;
        return finish(book);
    }
    if (method == QLatin1String("workbook.rename_sheet")) {
        Table *t = nullptr;
        if (!needTable("table", &t))
            return false;
        if (!renameSheet(t, str("name"), err))
            return false;
        finish(bookOf(t));
        out[QStringLiteral("table")] = t->name();
        return true;
    }
    if (method == QLatin1String("workbook.rename")) {
        const QString newName = sanitizeName(str("new_name"));
        if (!renameBook(str("book"), newName, err))
            return false;
        return finish(newName);
    }
    if (method == QLatin1String("workbook.delete_sheet")) {
        Table *t = nullptr;
        if (!needTable("table", &t))
            return false;
        const QString book = bookOf(t);
        const QString deletedName = t->name();
        if (!deleteSheet(t, false, err))
            return false;
        if (!book.isEmpty() && hasBook(book))
            finish(book);
        else
            out[QStringLiteral("ok")] = true;
        out[QStringLiteral("deleted")] = deletedName;
        return true;
    }
    if (method == QLatin1String("workbook.ungroup")) {
        if (!dissolveBook(str("book"), err))
            return false;
        out[QStringLiteral("ok")] = true;
        return true;
    }
    setErr(err, QStringLiteral("Unknown workbook method '%1'.").arg(method));
    return false;
}

// ---------------------------------------------------------------------------
// Translations
// ---------------------------------------------------------------------------
void WorkbookManager::registerTranslations()
{
    static bool s_done = false;
    if (s_done)
        return;
    s_done = true;
    auto reg = [](const char *en, const char *ja) {
        ToriGraphFullJapaneseTranslator::registerExtraTranslation(QString::fromUtf8(en),
                                                                  QString::fromUtf8(ja));
    };
    reg("New &Workbook", "新しいブック(&W)");
    reg("New Workbook", "新しいブック");
    reg("New workbook: several worksheets as sheet tabs of one window",
        "新しいブック: 1 つのウィンドウに複数のワークシートをシートのタブとしてまとめます");
    reg("&Workbook", "ブック(&W)");
    reg("&Insert Sheet", "シートを挿入(&I)");
    reg("&Add Sheet", "シートを追加(&A)");
    reg("D&uplicate Sheet", "シートを複製(&U)");
    reg("&Rename Sheet...", "シート名の変更(&R)...");
    reg("&Delete Sheet...", "シートを削除(&D)...");
    reg("&Properties...", "プロパティ(&P)...");
    reg("Worksheet Properties", "ワークシートのプロパティ");
    reg("Sheet Name", "シート名");
    reg("Sheet Name:", "シート名:");
    reg("Window Label", "ラベル");
    reg("Window Label:", "ラベル:");
    reg("Rows", "行数");
    reg("Rows:", "行数:");
    reg("Columns", "列数");
    reg("Columns:", "列数:");
    reg("Show Header Rows", "ヘッダ行を表示");
    reg("Move Sheet &Left", "シートを左へ移動(&L)");
    reg("Move Sheet Ri&ght", "シートを右へ移動(&G)");
    reg("&Move Sheet Out of Workbook", "シートをブックから出す(&M)");
    reg("Add &Existing Worksheet", "既存のワークシートを加える(&E)");
    reg("Rename &Workbook...", "ブック名の変更(&W)...");
    reg("U&ngroup Workbook (Separate Worksheets)", "ブックを解く (別々のワークシートにする)(&N)");
    reg("&Make Workbook from This Worksheet", "このワークシートからブックを作る(&M)");
    reg("Move int&o Workbook", "ブックに入れる(&O)");
    reg("Add a sheet to this workbook", "このブックにシートを追加");
    reg("Workbook %1", "ブック %1");
    reg("Workbook %1, worksheet %2 (graphs and formulas refer to this name)",
        "ブック %1 のワークシート %2 (グラフと列の数式はこの名前で参照します)");
    reg("Sheet of %1", "%1 のシート");
    reg("Delete Sheet", "シートを削除");
    reg("Delete the sheet %1 and its data?\nYou can undo this with Ctrl+Z.",
        "シート %1 とそのデータを削除しますか?\n削除後も Ctrl+Z (元に戻す) で復元できます。");
    reg("Rename Sheet", "シート名の変更");
    reg("Sheet name (letters, digits, _ or -).\nGraphs and column formulas that name "
        "this sheet (%1) follow the new name.",
        "シート名 (文字・数字・_・-)。\nこのシート (%1) を使うグラフと列の数式は"
        "新しい名前に追従します。");
    reg("Update formula references to %1", "%1 への数式参照を更新");
    reg("Rename Workbook", "ブック名の変更");
    reg("Workbook name (letters, digits, _ or -).\nThe sheets keep their names, so graphs and "
        "formulas are not affected.",
        "ブック名 (文字・数字・_・-)。\nシートの名前は変わらないので、グラフと列の数式には"
        "影響しません。");
    reg("No worksheet was given.", "ワークシートが指定されていません。");
    reg("All sheets of a workbook must be in the same folder.",
        "ブックのシートはすべて同じフォルダーに置く必要があります。");
    reg("The worksheet %1 already belongs to the workbook %2.",
        "ワークシート %1 はすでにブック %2 に入っています。");
    reg("There is no workbook named %1.", "ブック %1 はありません。");
    reg("The worksheet could not be created.", "ワークシートを作成できませんでした。");
    reg("The worksheet is not in a workbook.", "このワークシートはブックに入っていません。");
    reg("Please enter a sheet name (letters, digits, _ or -).",
        "シート名を入力してください (文字・数字・_・-)。");
    reg("The sheet could not be renamed to %1 (the name is invalid or already used).",
        "シート名を %1 に変更できませんでした (使えない名前か、すでに使われています)。");
    reg("Please enter a workbook name (letters, digits, _ or -).",
        "ブック名を入力してください (文字・数字・_・-)。");
    reg("A workbook named %1 already exists.", "ブック %1 はすでにあります。");
    reg("Sheet index out of range.", "シートの番号が範囲外です。");
    reg("Close Workbook", "ブックを閉じる");
    reg("Workbook \"%1\" has %2 sheets (active sheet: \"%3\").\nWhat would you like to do?",
        "ブック \"%1\" には %2 枚のシートがあります (表示中のシート: \"%3\")。\nどの操作を行いますか?");
    reg("Workbook \"%1\" has 1 sheet (\"%2\").\nWhat would you like to do?",
        "ブック \"%1\" には 1 枚のシート (\"%2\") があります。\nどの操作を行いますか?");
    reg("Hide Workbook", "ブックを非表示にする");
    reg("Delete This Sheet Only", "このシートだけ削除");
    reg("Delete Entire Workbook", "ブック全体を削除");
    reg("Cancel", "キャンセル");
    reg("Delete Workbook %1", "ブック %1 を削除");
}
