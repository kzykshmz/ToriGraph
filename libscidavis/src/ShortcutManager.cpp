/***************************************************************************
    File                 : ShortcutManager.cpp
    Description          : Keyboard shortcut list and assignment (GUI improvement item 10)
 ***************************************************************************/
#include "ShortcutManager.h"

#include "ApplicationWindow.h"
#include "SafeModalDialog.h"

#include <QAction>
#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFont>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeySequence>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPrintDialog>
#include <QPrinter>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QTextDocument>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace {

const char kDefaultProp[] = "_tg_sc_default";
const char kAppliedProp[] = "_tg_sc_applied";
// Set by UxNavigation while a legacy action is hidden; such actions are left alone.
const char kLegacyHiddenProp[] = "_tg_legacy_hidden_shortcut";
const char kSettingsGroup[] = "Shortcuts";

QString trS(const char *text)
{
    return QCoreApplication::translate("ShortcutDialog", text);
}

QString portableOf(const QList<QKeySequence> &list)
{
    return QKeySequence::listToString(list, QKeySequence::PortableText);
}

QList<QKeySequence> listOf(const QString &portable)
{
    if (portable.trimmed().isEmpty())
        return {};
    QList<QKeySequence> out;
    for (const QKeySequence &k : QKeySequence::listFromString(portable, QKeySequence::PortableText)) {
        if (!k.isEmpty())
            out << k;
    }
    return out;
}

bool isValidName(const QString &name)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]{0,79}$"));
    return re.match(name).hasMatch();
}

QString effectiveFor(QAction *a, const QMap<QString, QString> &pending)
{
    const QString name = a->objectName();
    if (pending.contains(name))
        return pending.value(name);
    return ToriShortcuts::defaultShortcutOf(a);
}

struct Gesture
{
    const char *keys;
    const char *description;
    const char *conflictKeys; // PortableText keys used on the canvas ("" = none)
};

// Graph canvas operations that are handled by event filters, not by QActions.
const Gesture kGestures[] = {
    { "Double-click", "Edit an axis title, graph title, legend or text in place", "" },
    { "F2", "Edit the selected text in place", "F2" },
    { "[ / ]", "Select the previous / next curve", "[; ]" },
    { "Drag", "Move the selected text, legend or plot frame", "" },
    { "Drag a frame handle", "Resize the plot frame", "" },
    { "Ctrl+Drag a handle", "Scale all text in proportion", "" },
    { "Ctrl+Wheel outside the frame", "Zoom the page in fixed steps (Ctrl+0: 100%)", "" },
    { "Ctrl+Wheel inside the frame",
      "Zoom the X and Y axes; Ctrl+R shows all data (ribbon interface: zoom the page)", "" },
    { "Alt+Wheel over an axis", "Zoom the axis range (Shift+Wheel also works)", "" },
    { "Arrow keys", "Move the selected element (Shift: 10 px, Ctrl: 1 px)", "" },
    { "Right-click a curve", "Change color, line width, line style and symbol", "" },
    { "Delete key", "Delete the selected element", "Del" },
    { "Esc", "Cancel the current tool or editing", "Esc" },
};

} // namespace

namespace ToriShortcuts {

QString cleanTitle(const QString &text)
{
    QString out;
    out.reserve(text.size());
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (c == QLatin1Char('&')) {
            if (i + 1 < text.size() && text.at(i + 1) == QLatin1Char('&')) {
                out += QLatin1Char('&');
                ++i;
            }
            continue;
        }
        out += c;
    }
    // Japanese mnemonics are written as "(&X)" -> "(X)" after the loop; drop them.
    static const QRegularExpression jaMnemonic(QStringLiteral("\\([A-Za-z0-9]\\)(?=(\\.\\.\\.)?$)"));
    if (out.contains(QRegularExpression(QStringLiteral("[^\\x00-\\x7F]"))))
        out.remove(jaMnemonic);
    return out.trimmed();
}

QList<QAction *> managedActions(ApplicationWindow *app)
{
    QList<QAction *> out;
    if (!app)
        return out;
    QSet<QString> seen;
    for (QAction *a : app->findChildren<QAction *>(QString(), Qt::FindDirectChildrenOnly)) {
        if (!a || a->isSeparator() || a->menu())
            continue;
        const QString name = a->objectName();
        if (!isValidName(name) || seen.contains(name))
            continue;
        if (cleanTitle(a->text()).isEmpty())
            continue;
        if (!a->property(kLegacyHiddenProp).toString().isEmpty())
            continue;
        seen.insert(name);
        out << a;
    }
    return out;
}

QString categoryOf(const QAction *action)
{
    if (!action)
        return trS("Other Commands");
    QMenu *fallback = nullptr;
    for (QWidget *w : action->associatedWidgets()) {
        QMenu *m = qobject_cast<QMenu *>(w);
        if (!m)
            continue;
        QMenu *top = m;
        bool inMenuBar = false;
        for (int guard = 0; guard < 8; ++guard) {
            QMenu *parentMenu = nullptr;
            const QList<QWidget *> holders = top->menuAction()->associatedWidgets();
            // A menu of the menu bar is the category, even when the ribbon's menus hold it too
            for (QWidget *pw : holders) {
                if (qobject_cast<QMenuBar *>(pw))
                    inMenuBar = true;
            }
            if (inMenuBar)
                break;
            for (QWidget *pw : holders) {
                if (QMenu *pm = qobject_cast<QMenu *>(pw)) {
                    parentMenu = pm;
                    break;
                }
            }
            if (!parentMenu)
                break;
            top = parentMenu;
        }
        if (inMenuBar && !cleanTitle(top->title()).isEmpty())
            return cleanTitle(top->title());
        if (!fallback && !cleanTitle(top->title()).isEmpty())
            fallback = top;
    }
    if (fallback)
        return cleanTitle(fallback->title());
    return trS("Other Commands");
}

QString defaultShortcutOf(QAction *action)
{
    if (!action)
        return QString();
    const QVariant v = action->property(kDefaultProp);
    if (v.isValid())
        return v.toString();
    return portableOf(action->shortcuts());
}

QString displayText(const QString &portable)
{
    QStringList parts;
    for (const QKeySequence &k : listOf(portable))
        parts << k.toString(QKeySequence::NativeText);
    return parts.join(QStringLiteral(", "));
}

QList<Entry> gestureEntries()
{
    QList<Entry> out;
    const QString cat = trS("Graph: Mouse and Keys");
    for (const Gesture &g : kGestures) {
        Entry e;
        e.category = cat;
        e.title = trS(g.description);
        e.shortcut = trS(g.keys);
        e.defaultShortcut = e.shortcut;
        e.editable = false;
        out << e;
    }
    return out;
}

QList<Entry> collectEntries(ApplicationWindow *app, const QMap<QString, QString> *pending)
{
    const QMap<QString, QString> saved = pending ? *pending : savedOverrides();
    QList<Entry> out = gestureEntries();
    for (QAction *a : managedActions(app)) {
        if (!a->isVisible())
            continue;
        Entry e;
        e.objectName = a->objectName();
        e.category = categoryOf(a);
        e.title = cleanTitle(a->text());
        e.defaultShortcut = defaultShortcutOf(a);
        e.shortcut = effectiveFor(a, saved);
        e.customized = saved.contains(e.objectName) && e.shortcut != e.defaultShortcut;
        e.editable = true;
        e.action = a;
        out << e;
    }
    return out;
}

QMap<QString, QString> savedOverrides()
{
    QMap<QString, QString> out;
    QSettings &st = ApplicationWindow::getSettings();
    st.beginGroup(QLatin1String(kSettingsGroup));
    for (const QString &key : st.childKeys()) {
        if (isValidName(key))
            out.insert(key, st.value(key).toString());
    }
    st.endGroup();
    return out;
}

void saveOverrides(const QMap<QString, QString> &overrides)
{
    QSettings &st = ApplicationWindow::getSettings();
    st.remove(QLatin1String(kSettingsGroup));
    if (!overrides.isEmpty()) {
        st.beginGroup(QLatin1String(kSettingsGroup));
        for (auto it = overrides.constBegin(); it != overrides.constEnd(); ++it) {
            if (isValidName(it.key()))
                st.setValue(it.key(), it.value());
        }
        st.endGroup();
    }
    st.sync();
}

void applySavedOverrides(ApplicationWindow *app)
{
    if (!app)
        return;
    const QMap<QString, QString> saved = savedOverrides();
    for (QAction *a : managedActions(app)) {
        const QString cur = portableOf(a->shortcuts());
        const QVariant applied = a->property(kAppliedProp);
        // The current shortcut is the program's own unless it is the one we put there last
        // (translateActionsStrings() and friends set the defaults again on a language switch).
        if (!applied.isValid() || cur != applied.toString())
            a->setProperty(kDefaultProp, cur);
        const QString def = a->property(kDefaultProp).toString();
        const QString name = a->objectName();
        if (saved.contains(name)) {
            const QString want = saved.value(name);
            if (cur != want)
                a->setShortcuts(listOf(want));
            a->setProperty(kAppliedProp, want);
        } else {
            if (applied.isValid() && cur == applied.toString() && cur != def)
                a->setShortcuts(listOf(def));
            a->setProperty(kAppliedProp, QVariant());
        }
    }
}

QStringList conflictingActions(ApplicationWindow *app, const QKeySequence &seq,
                               const QString &excludeName, const QMap<QString, QString> &pending)
{
    QStringList out;
    if (seq.isEmpty())
        return out;
    for (QAction *a : managedActions(app)) {
        if (!a->isVisible() || a->objectName() == excludeName)
            continue;
        if (listOf(effectiveFor(a, pending)).contains(seq))
            out << a->objectName();
    }
    return out;
}

QStringList conflictingGestures(const QKeySequence &seq)
{
    QStringList out;
    if (seq.isEmpty())
        return out;
    for (const Gesture &g : kGestures) {
        if (listOf(QString::fromLatin1(g.conflictKeys)).contains(seq))
            out << trS(g.description);
    }
    return out;
}

QMap<QString, QStringList> duplicateShortcuts(ApplicationWindow *app,
                                              const QMap<QString, QString> &pending)
{
    QMap<QString, QStringList> bySeq;
    for (QAction *a : managedActions(app)) {
        if (!a->isVisible())
            continue;
        for (const QKeySequence &k : listOf(effectiveFor(a, pending)))
            bySeq[k.toString(QKeySequence::NativeText)] << cleanTitle(a->text());
    }
    QMap<QString, QStringList> out;
    for (auto it = bySeq.constBegin(); it != bySeq.constEnd(); ++it) {
        if (it.value().size() > 1)
            out.insert(it.key(), it.value());
    }
    return out;
}

QString toHtml(const QList<Entry> &entries)
{
    QStringList categories;
    for (const Entry &e : entries) {
        if (!categories.contains(e.category))
            categories << e.category;
    }
    QString html;
    html += QStringLiteral("<!DOCTYPE html>\n<html><head><meta charset=\"utf-8\">\n<title>")
            + trS("ToriGraph Keyboard Shortcuts").toHtmlEscaped()
            + QStringLiteral("</title>\n<style>\n"
                             "body{font-family:'Segoe UI','Yu Gothic UI',Meiryo,sans-serif;"
                             "font-size:10pt;margin:16px;}\n"
                             "h1{font-size:15pt;} h2{font-size:12pt;margin:14px 0 4px;"
                             "border-bottom:1px solid #999;}\n"
                             "table{border-collapse:collapse;width:100%;}\n"
                             "td{padding:2px 6px;border-bottom:1px solid #ddd;vertical-align:top;}\n"
                             "td.k{white-space:nowrap;width:30%;font-family:Consolas,monospace;}\n"
                             "tr.g td{color:#555;font-style:italic;}\n"
                             "@media print{h2{page-break-after:avoid;} tr{page-break-inside:avoid;}}\n"
                             "</style></head><body>\n<h1>")
            + trS("ToriGraph Keyboard Shortcuts").toHtmlEscaped() + QStringLiteral("</h1>\n");
    for (const QString &cat : categories) {
        html += QStringLiteral("<h2>") + cat.toHtmlEscaped()
                + QStringLiteral("</h2>\n<table>\n");
        for (const Entry &e : entries) {
            if (e.category != cat)
                continue;
            const QString keys = e.editable ? displayText(e.shortcut) : e.shortcut;
            html += QStringLiteral("<tr%1><td class=\"k\">%2</td><td>%3</td></tr>\n")
                            .arg(e.editable ? QString() : QStringLiteral(" class=\"g\""),
                                 keys.isEmpty() ? QStringLiteral("&nbsp;") : keys.toHtmlEscaped(),
                                 e.title.toHtmlEscaped());
        }
        html += QStringLiteral("</table>\n");
    }
    html += QStringLiteral("</body></html>\n");
    return html;
}

bool exportHtml(ApplicationWindow *app, const QString &path, QString *error)
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = f.errorString();
        return false;
    }
    f.write(toHtml(collectEntries(app)).toUtf8());
    if (!f.flush() || !f.commit()) {
        if (error)
            *error = f.errorString();
        return false;
    }
    return true;
}

} // namespace ToriShortcuts

// ============================================================================
// ShortcutDialog
// ============================================================================

ShortcutDialog::ShortcutDialog(ApplicationWindow *app, QWidget *parent)
    : QDialog(parent ? parent : app), d_app(app)
{
    setObjectName(QStringLiteral("ShortcutDialog"));
    setAttribute(Qt::WA_DeleteOnClose, false);
    d_pending = ToriShortcuts::savedOverrides();

    auto *layout = new QVBoxLayout(this);
    d_search = new QLineEdit(this);
    d_search->setObjectName(QStringLiteral("shortcutSearch"));
    d_search->setClearButtonEnabled(true);
    layout->addWidget(d_search);

    d_tree = new QTreeWidget(this);
    d_tree->setObjectName(QStringLiteral("shortcutTree"));
    d_tree->setColumnCount(3);
    d_tree->setAlternatingRowColors(true);
    d_tree->setUniformRowHeights(true);
    d_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    d_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    d_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    d_tree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    d_tree->header()->setStretchLastSection(false);
    layout->addWidget(d_tree, 1);

    d_selected_label = new QLabel(this);
    d_selected_label->setObjectName(QStringLiteral("shortcutSelected"));
    layout->addWidget(d_selected_label);

    auto *editRow = new QHBoxLayout();
    d_key_label = new QLabel(this);
    editRow->addWidget(d_key_label);
    d_key_edit = new QKeySequenceEdit(this);
    d_key_edit->setObjectName(QStringLiteral("shortcutKeyEdit"));
    editRow->addWidget(d_key_edit, 1);
    d_btn_assign = new QPushButton(this);
    d_btn_assign->setObjectName(QStringLiteral("shortcutAssign"));
    editRow->addWidget(d_btn_assign);
    d_btn_remove = new QPushButton(this);
    d_btn_remove->setObjectName(QStringLiteral("shortcutRemove"));
    editRow->addWidget(d_btn_remove);
    d_btn_reset = new QPushButton(this);
    d_btn_reset->setObjectName(QStringLiteral("shortcutReset"));
    editRow->addWidget(d_btn_reset);
    layout->addLayout(editRow);

    d_warning = new QLabel(this);
    d_warning->setObjectName(QStringLiteral("shortcutDuplicateWarning"));
    d_warning->setWordWrap(true);
    d_warning->setStyleSheet(QStringLiteral("color:#B91C1C;"));
    layout->addWidget(d_warning);

    d_hint = new QLabel(this);
    d_hint->setWordWrap(true);
    d_hint->setStyleSheet(QStringLiteral("color:#555;"));
    layout->addWidget(d_hint);

    auto *bottom = new QHBoxLayout();
    d_btn_reset_all = new QPushButton(this);
    d_btn_reset_all->setObjectName(QStringLiteral("shortcutResetAll"));
    bottom->addWidget(d_btn_reset_all);
    d_btn_export = new QPushButton(this);
    d_btn_export->setObjectName(QStringLiteral("shortcutExportHtml"));
    bottom->addWidget(d_btn_export);
    d_btn_print = new QPushButton(this);
    d_btn_print->setObjectName(QStringLiteral("shortcutPrint"));
    bottom->addWidget(d_btn_print);
    bottom->addStretch(1);
    d_btn_ok = new QPushButton(this);
    d_btn_ok->setDefault(true);
    bottom->addWidget(d_btn_ok);
    d_btn_cancel = new QPushButton(this);
    bottom->addWidget(d_btn_cancel);
    layout->addLayout(bottom);

    connect(d_search, &QLineEdit::textChanged, this, &ShortcutDialog::applyFilter);
    connect(d_tree, &QTreeWidget::currentItemChanged, this, &ShortcutDialog::onCurrentItemChanged);
    connect(d_btn_assign, &QPushButton::clicked, this, &ShortcutDialog::assignFromEditor);
    connect(d_btn_remove, &QPushButton::clicked, this, &ShortcutDialog::removeSelected);
    connect(d_btn_reset, &QPushButton::clicked, this, &ShortcutDialog::resetSelected);
    connect(d_btn_reset_all, &QPushButton::clicked, this, &ShortcutDialog::resetAllToDefaults);
    connect(d_btn_export, &QPushButton::clicked, this, &ShortcutDialog::exportHtmlInteractive);
    connect(d_btn_print, &QPushButton::clicked, this, &ShortcutDialog::printList);
    connect(d_btn_ok, &QPushButton::clicked, this, &ShortcutDialog::accept);
    connect(d_btn_cancel, &QPushButton::clicked, this, &ShortcutDialog::reject);

    retranslateUi();
    rebuild();
    onCurrentItemChanged();
    resize(780, 640);
}

void ShortcutDialog::retranslateUi()
{
    setWindowTitle(tr("Keyboard Shortcuts"));
    d_search->setPlaceholderText(tr("Search commands or keys..."));
    d_tree->setHeaderLabels({ tr("Command"), tr("Shortcut"), tr("Default") });
    d_key_label->setText(tr("Shortcut:"));
    d_btn_assign->setText(tr("Assign"));
    d_btn_remove->setText(tr("Remove Shortcut"));
    d_btn_reset->setText(tr("Reset to Default"));
    d_btn_reset_all->setText(tr("Reset All"));
    d_btn_export->setText(tr("Export HTML..."));
    d_btn_print->setText(tr("Print..."));
    d_btn_ok->setText(tr("OK"));
    d_btn_cancel->setText(tr("Cancel"));
    d_hint->setText(tr("Gray rows describe mouse and key operations on the graph and cannot be "
                       "changed. Changes take effect when you press OK and are kept for the "
                       "next start."));
}

void ShortcutDialog::changeEvent(QEvent *e)
{
    if (e && e->type() == QEvent::LanguageChange) {
        retranslateUi();
        rebuild();
    }
    QDialog::changeEvent(e);
}

void ShortcutDialog::rebuild()
{
    if (!d_tree)
        return;
    const QString keepName = selectedObjectName();
    const QList<ToriShortcuts::Entry> entries = ToriShortcuts::collectEntries(d_app, &d_pending);
    const QMap<QString, QStringList> dups = ToriShortcuts::duplicateShortcuts(d_app, d_pending);

    // Categories in menu bar order; the canvas gestures first, unknown ones last.
    QStringList menuOrder;
    if (d_app && d_app->menuBar()) {
        for (QAction *ma : d_app->menuBar()->actions()) {
            if (ma->menu())
                menuOrder << ToriShortcuts::cleanTitle(ma->menu()->title());
        }
    }
    QStringList categories;
    for (const auto &e : entries) {
        if (!categories.contains(e.category))
            categories << e.category;
    }
    const QString gestureCat = ToriShortcuts::gestureEntries().value(0).category;
    std::stable_sort(categories.begin(), categories.end(),
                     [&](const QString &a, const QString &b) {
                         auto rank = [&](const QString &c) {
                             if (c == gestureCat)
                                 return -1;
                             const int i = menuOrder.indexOf(c);
                             return i >= 0 ? i : 1000;
                         };
                         return rank(a) < rank(b);
                     });

    const QSignalBlocker block(d_tree);
    d_tree->clear();
    QTreeWidgetItem *toSelect = nullptr;
    for (const QString &cat : categories) {
        auto *catItem = new QTreeWidgetItem(d_tree, { cat });
        QFont bold = catItem->font(0);
        bold.setBold(true);
        catItem->setFont(0, bold);
        catItem->setFlags(Qt::ItemIsEnabled);
        QList<ToriShortcuts::Entry> rows;
        for (const auto &e : entries) {
            if (e.category == cat)
                rows << e;
        }
        if (cat != gestureCat) {
            std::stable_sort(rows.begin(), rows.end(), [](const auto &a, const auto &b) {
                return QString::localeAwareCompare(a.title, b.title) < 0;
            });
        }
        for (const auto &e : rows) {
            const QString keys = e.editable ? ToriShortcuts::displayText(e.shortcut) : e.shortcut;
            const QString defKeys =
                    e.editable ? ToriShortcuts::displayText(e.defaultShortcut) : QString();
            auto *it = new QTreeWidgetItem(catItem, { e.title, keys, defKeys });
            it->setData(0, Qt::UserRole, e.objectName);
            it->setData(0, Qt::UserRole + 1, e.editable);
            it->setToolTip(0, e.editable ? e.objectName : tr("Mouse or key operation (fixed)"));
            if (!e.editable) {
                QFont f = it->font(0);
                f.setItalic(true);
                for (int c = 0; c < 3; ++c) {
                    it->setFont(c, f);
                    it->setForeground(c, QColor(0x6B, 0x72, 0x80));
                }
            } else {
                if (e.customized) {
                    QFont f = it->font(1);
                    f.setBold(true);
                    it->setFont(1, f);
                }
                bool dup = false;
                for (const QKeySequence &k :
                     QKeySequence::listFromString(e.shortcut, QKeySequence::PortableText)) {
                    if (dups.contains(k.toString(QKeySequence::NativeText)))
                        dup = true;
                }
                if (dup) {
                    it->setForeground(1, QColor(0xB9, 0x1C, 0x1C));
                    it->setToolTip(1, tr("This shortcut is used by more than one command"));
                }
            }
            if (!keepName.isEmpty() && e.objectName == keepName)
                toSelect = it;
        }
    }
    d_tree->expandAll();
    if (toSelect)
        d_tree->setCurrentItem(toSelect);
    applyFilter();
    updateDuplicateWarning();
    onCurrentItemChanged();
}

void ShortcutDialog::applyFilter()
{
    if (!d_tree)
        return;
    const QString needle = d_search ? d_search->text().trimmed().toLower() : QString();
    for (int i = 0; i < d_tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *cat = d_tree->topLevelItem(i);
        const bool catMatches = !needle.isEmpty() && cat->text(0).toLower().contains(needle);
        int visible = 0;
        for (int j = 0; j < cat->childCount(); ++j) {
            QTreeWidgetItem *it = cat->child(j);
            const QString hay = (it->text(0) + QLatin1Char(' ') + it->text(1) + QLatin1Char(' ')
                                 + it->data(0, Qt::UserRole).toString())
                                        .toLower();
            const bool show = needle.isEmpty() || catMatches || hay.contains(needle);
            it->setHidden(!show);
            if (show)
                ++visible;
        }
        cat->setHidden(visible == 0);
    }
}

int ShortcutDialog::visibleRowCount() const
{
    int n = 0;
    for (int i = 0; d_tree && i < d_tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem *cat = d_tree->topLevelItem(i);
        if (cat->isHidden())
            continue;
        for (int j = 0; j < cat->childCount(); ++j) {
            if (!cat->child(j)->isHidden())
                ++n;
        }
    }
    return n;
}

void ShortcutDialog::setFilterText(const QString &text)
{
    if (d_search)
        d_search->setText(text);
    applyFilter();
}

QString ShortcutDialog::selectedObjectName() const
{
    QTreeWidgetItem *it = d_tree ? d_tree->currentItem() : nullptr;
    if (!it || !it->data(0, Qt::UserRole + 1).toBool())
        return QString();
    return it->data(0, Qt::UserRole).toString();
}

void ShortcutDialog::onCurrentItemChanged()
{
    const QString name = selectedObjectName();
    const bool editable = !name.isEmpty();
    d_key_edit->setEnabled(editable);
    d_btn_assign->setEnabled(editable);
    d_btn_remove->setEnabled(editable);
    d_btn_reset->setEnabled(editable && d_pending.contains(name));
    QTreeWidgetItem *it = d_tree->currentItem();
    if (!editable) {
        d_key_edit->clear();
        d_selected_label->setText(it && it->parent() ? tr("This operation cannot be changed.")
                                                     : QString());
        return;
    }
    d_selected_label->setText(tr("Selected: %1").arg(it ? it->text(0) : name));
    const QList<QKeySequence> keys =
            QKeySequence::listFromString(effectiveShortcut(name), QKeySequence::PortableText);
    d_key_edit->setKeySequence(keys.isEmpty() ? QKeySequence() : keys.first());
}

QString ShortcutDialog::effectiveShortcut(const QString &objectName) const
{
    if (d_pending.contains(objectName))
        return d_pending.value(objectName);
    QAction *a = d_app ? d_app->findChild<QAction *>(objectName, Qt::FindDirectChildrenOnly)
                       : nullptr;
    return ToriShortcuts::defaultShortcutOf(a);
}

bool ShortcutDialog::askReplace(const QString &message)
{
    if (ApplicationWindow::isNonInteractiveContext(this)
        || (qApp && qApp->property("torigraph_automated_test").toBool())) {
        return false;
    }
    return SafeModal::question(this, tr("Shortcut Already Used"), message,
                               QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
            == QMessageBox::Yes;
}

bool ShortcutDialog::assignShortcut(const QString &objectName, const QKeySequence &seq)
{
    QPointer<ShortcutDialog> self(this);
    QPointer<ApplicationWindow> appGuard(d_app);
    d_last_warning.clear();
    QAction *a = appGuard ? appGuard->findChild<QAction *>(objectName, Qt::FindDirectChildrenOnly)
                          : nullptr;
    if (!a)
        return false;
    QPointer<QAction> aGuard(a);
    auto setPending = [this](QAction *act, const QString &value) {
        if (value == ToriShortcuts::defaultShortcutOf(act))
            d_pending.remove(act->objectName());
        else
            d_pending.insert(act->objectName(), value);
    };

    if (!seq.isEmpty()) {
        const QStringList others =
                ToriShortcuts::conflictingActions(appGuard.data(), seq, objectName, d_pending);
        const QStringList gestures = ToriShortcuts::conflictingGestures(seq);
        if (!others.isEmpty() || !gestures.isEmpty()) {
            const QString keyText = seq.toString(QKeySequence::NativeText);
            QStringList lines;
            if (!others.isEmpty()) {
                QStringList titles;
                for (const QString &o : others) {
                    if (QAction *oa =
                                appGuard->findChild<QAction *>(o, Qt::FindDirectChildrenOnly)) {
                        titles << ToriShortcuts::cleanTitle(oa->text());
                    }
                }
                lines << tr("%1 is already assigned to: %2.").arg(keyText, titles.join(tr(", ")));
            }
            if (!gestures.isEmpty())
                lines << tr("%1 is also used on the graph: %2.").arg(keyText, gestures.join(tr(", ")));
            lines << (others.isEmpty()
                              ? tr("Assign it to \"%1\" anyway?")
                              : tr("Assign it to \"%1\" and remove it from the other command?"))
                             .arg(ToriShortcuts::cleanTitle(aGuard->text()));
            d_last_warning = lines.join(QLatin1Char('\n'));
            bool go = false;
            if (d_policy == ReplaceOther)
                go = true;
            else if (d_policy == AskUser)
                go = askReplace(d_last_warning);
            if (!self || !appGuard || !aGuard || !go)
                return false;
            for (const QString &o : others) {
                QAction *oa = appGuard->findChild<QAction *>(o, Qt::FindDirectChildrenOnly);
                if (!oa)
                    continue;
                QList<QKeySequence> keep = QKeySequence::listFromString(
                        effectiveShortcut(o), QKeySequence::PortableText);
                keep.removeAll(seq);
                setPending(oa, QKeySequence::listToString(keep, QKeySequence::PortableText));
            }
        }
    }
    if (!self || !appGuard || !aGuard)
        return false;
    setPending(aGuard.data(), seq.toString(QKeySequence::PortableText));
    rebuild();
    return true;
}

void ShortcutDialog::resetToDefault(const QString &objectName)
{
    d_pending.remove(objectName);
    rebuild();
}

void ShortcutDialog::resetAllToDefaults()
{
    d_pending.clear();
    rebuild();
}

void ShortcutDialog::applyChanges()
{
    ToriShortcuts::saveOverrides(d_pending);
    ToriShortcuts::applySavedOverrides(d_app);
}

void ShortcutDialog::accept()
{
    applyChanges();
    QDialog::accept();
}

QString ShortcutDialog::duplicateWarningText() const
{
    return d_warning ? d_warning->text() : QString();
}

void ShortcutDialog::updateDuplicateWarning()
{
    const QMap<QString, QStringList> dups = ToriShortcuts::duplicateShortcuts(d_app, d_pending);
    if (dups.isEmpty()) {
        d_warning->clear();
        d_warning->hide();
        return;
    }
    QStringList parts;
    for (auto it = dups.constBegin(); it != dups.constEnd(); ++it)
        parts << QStringLiteral("%1 (%2)").arg(it.key(), it.value().join(tr(", ")));
    d_warning->setText(tr("The same shortcut is assigned to more than one command, so it may not "
                          "work: %1")
                               .arg(parts.join(QStringLiteral("; "))));
    d_warning->show();
}

void ShortcutDialog::assignFromEditor()
{
    const QString name = selectedObjectName();
    if (name.isEmpty())
        return;
    QKeySequence seq = d_key_edit->keySequence();
    // A recorded multi-chord sequence keeps only its first chord (as in the menus).
    if (seq.count() > 1)
        seq = QKeySequence(seq[0]);
    if (seq.isEmpty())
        return;
    if (!assignShortcut(name, seq) && !d_last_warning.isEmpty())
        d_selected_label->setText(tr("Not assigned: %1").arg(d_last_warning.section(QLatin1Char('\n'), 0, 0)));
}

void ShortcutDialog::removeSelected()
{
    const QString name = selectedObjectName();
    if (!name.isEmpty())
        assignShortcut(name, QKeySequence());
}

void ShortcutDialog::resetSelected()
{
    const QString name = selectedObjectName();
    if (!name.isEmpty())
        resetToDefault(name);
}

void ShortcutDialog::exportHtmlInteractive()
{
    const QString startDir =
            QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString defaultPath =
            QDir(startDir).filePath(QStringLiteral("ToriGraph_shortcuts.html"));
    QPointer<ShortcutDialog> self(this);
    QPointer<ApplicationWindow> appGuard(d_app);
    SafeWidgetGuard<QFileDialog> dlgGuard{ QPointer<QFileDialog>(new QFileDialog(
            this, tr("Export Shortcut List"), defaultPath,
            tr("HTML Files (*.html *.htm)"))) };
    if (!dlgGuard.ptr)
        return;
    dlgGuard.ptr->setAcceptMode(QFileDialog::AcceptSave);
    dlgGuard.ptr->setFileMode(QFileDialog::AnyFile);
    dlgGuard.ptr->selectFile(defaultPath);
    const int res = dlgGuard.ptr->exec();
    if (!self || !appGuard || !dlgGuard.ptr || res != QDialog::Accepted)
        return;
    const QStringList selected = dlgGuard.ptr->selectedFiles();
    const QString path = selected.isEmpty() ? QString() : selected.first();
    if (path.isEmpty())
        return;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        SafeModal::warning(self.data(), tr("Export Shortcut List"), f.errorString());
        return;
    }
    f.write(ToriShortcuts::toHtml(ToriShortcuts::collectEntries(appGuard.data(), &self->d_pending))
                    .toUtf8());
    if (!f.flush() || !f.commit())
        SafeModal::warning(self.data(), tr("Export Shortcut List"), f.errorString());
}

void ShortcutDialog::printList()
{
    QPrinter printer(QPrinter::HighResolution);
    QPointer<ShortcutDialog> safeThis(this);
    QPointer<ApplicationWindow> safeApp(d_app);
    SafeWidgetGuard<QPrintDialog> dlgGuard{ QPointer<QPrintDialog>(new QPrintDialog(&printer, this)) };
    if (!dlgGuard.ptr)
        return;
    if (dlgGuard.ptr->exec() != QDialog::Accepted || !safeThis || !safeApp || !dlgGuard.ptr)
        return;
    QTextDocument doc;
    doc.setHtml(ToriShortcuts::toHtml(ToriShortcuts::collectEntries(d_app, &d_pending)));
    doc.print(&printer);
}
