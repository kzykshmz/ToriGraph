/***************************************************************************
    File                 : MenuDisposal.h
    Description          : Rebuild menus without deleting widgets on the spot
 ***************************************************************************/
#ifndef TORIGRAPH_MENU_DISPOSAL_H
#define TORIGRAPH_MENU_DISPOSAL_H

#include <QAction>
#include <QFont>
#include <QList>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QPointer>
#include <QSet>
#include <QSize>
#include <QString>
#include <QVector>

// Menus that are rebuilt when the active subwindow changes (ApplicationWindow::customMenu,
// OriginStyleUiManager::rebuildMenusForWindow, ...) can be rebuilt from inside a Qt loop that
// holds a snapshot of widgets, e.g. QStyleSheetStyle::repolish() while qApp->setStyleSheet()
// sends StyleChange to every widget. Deleting a child QMenu there leaves a dangling pointer in
// Qt's snapshot (access violation in QWidget::style()). These helpers detach the old submenus
// and owned actions from the menu at once -- so findChildren() and actions() change
// immediately -- and leave the actual deletion to the event loop.
namespace MenuDisposal {

// deleteLater() alone is too early for a menu whose command opened a dialog: the menu's own
// event handler is still on the stack below the dialog's event loop, and a second loop in the
// same command (a message box after the dialog) runs the deferred deletion. The objects are
// therefore deleted only when no dialog, open menu or nested event loop is left.
// Defined in OriginStyleMenus.cpp (<QThread> pulls in <future>, which clashes with our namespace).
void deleteWhenIdle(const QVector<QPointer<QObject>> &objects, int delayMs = 0);

// Detaches every direct child QMenu of `menu` and schedules it for deletion.
inline void discardSubmenus(QMenu *menu)
{
    if (!menu)
        return;
    QVector<QPointer<QObject>> detached;
    const QList<QMenu *> subs = menu->findChildren<QMenu *>(QString(), Qt::FindDirectChildrenOnly);
    for (QMenu *sub : subs) {
        if (!sub)
            continue;
        menu->removeAction(sub->menuAction());
        sub->hide();
        // Keep the Qt::Popup window type: setParent(QWidget *) alone would strip it.
        sub->setParent(nullptr, sub->windowFlags());
        detached << QPointer<QObject>(sub);
    }
    deleteWhenIdle(detached);
}

// Same result as QMenu::clear(), but nothing is deleted synchronously: actions owned by
// `menu` (separators, actions created by QMenu::addAction(text, ...)) that no other widget
// shows are detached and deleted later. Child QMenus are left alone, as QMenu::clear() does.
inline void clearDeferred(QMenu *menu)
{
    if (!menu)
        return;
    QVector<QPointer<QObject>> detached;
    const QList<QAction *> acts = menu->actions();
    for (QAction *act : acts) {
        if (!act)
            continue;
        menu->removeAction(act);
        if (act->parent() == menu && act->associatedWidgets().isEmpty()) {
            act->setParent(nullptr);
            detached << QPointer<QObject>(act);
        }
    }
    deleteWhenIdle(detached);
}

// Replacement for
//   qDeleteAll(menu->findChildren<QMenu *>(QString(), Qt::FindDirectChildrenOnly));
//   menu->clear();
// used by menus that are rebuilt from scratch: empties `menu`, then detaches its own
// submenus and schedules them (and the owned actions) for deletion.
inline void clearWithSubmenusDeferred(QMenu *menu)
{
    clearDeferred(menu);
    discardSubmenus(menu);
}

// Invalidates Qt's cached QMenu item geometry (itemsDirty / size) after live
// retranslation, action/shortcut updates, or UI font fallback changes so both
// popup() and offscreen grab() size to the new sizeHint() without clipping.
inline void refreshMenuGeometry(QMenu *menu, const QFont *syncFont = nullptr,
                                QSet<QMenu *> *visited = nullptr)
{
    if (!menu)
        return;
    QSet<QMenu *> localVisited;
    if (!visited)
        visited = &localVisited;
    if (visited->contains(menu))
        return;
    visited->insert(menu);

    for (QAction *act : menu->actions()) {
        if (act && act->menu())
            refreshMenuGeometry(act->menu(), syncFont, visited);
    }
    for (QMenu *sub : menu->findChildren<QMenu *>(QString(), Qt::FindDirectChildrenOnly)) {
        if (sub)
            refreshMenuGeometry(sub, syncFont, visited);
    }

    if (syncFont && menu->testAttribute(Qt::WA_SetFont) && menu->font() != *syncFont)
        menu->setFont(*syncFont);
    if (menu->minimumWidth() != 0)
        menu->setMinimumWidth(0);
    menu->ensurePolished();
    menu->updateGeometry();
    const QSize sh = menu->sizeHint();
    if (sh.isValid() && menu->size() != sh)
        menu->resize(sh);
}

inline void refreshAllMenusInTree(QWidget *root, const QFont *syncFont = nullptr)
{
    if (!root)
        return;
    QSet<QMenu *> visited;
    if (auto *mw = qobject_cast<QMainWindow *>(root)) {
        if (QMenuBar *mb = mw->menuBar()) {
            for (QAction *a : mb->actions()) {
                if (a && a->menu())
                    refreshMenuGeometry(a->menu(), syncFont, &visited);
            }
            for (QMenu *m : mb->findChildren<QMenu *>()) {
                if (m)
                    refreshMenuGeometry(m, syncFont, &visited);
            }
            mb->updateGeometry();
        }
    }
    for (QMenu *m : root->findChildren<QMenu *>()) {
        if (m)
            refreshMenuGeometry(m, syncFont, &visited);
    }
}

} // namespace MenuDisposal

#endif // TORIGRAPH_MENU_DISPOSAL_H
