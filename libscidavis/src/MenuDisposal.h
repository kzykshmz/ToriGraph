/***************************************************************************
    File                 : MenuDisposal.h
    Description          : Rebuild menus without deleting widgets on the spot
 ***************************************************************************/
#ifndef TORIGRAPH_MENU_DISPOSAL_H
#define TORIGRAPH_MENU_DISPOSAL_H

#include <QAction>
#include <QList>
#include <QMenu>
#include <QString>

// Menus that are rebuilt when the active subwindow changes (ApplicationWindow::customMenu,
// OriginStyleUiManager::rebuildMenusForWindow, ...) can be rebuilt from inside a Qt loop that
// holds a snapshot of widgets, e.g. QStyleSheetStyle::repolish() while qApp->setStyleSheet()
// sends StyleChange to every widget. Deleting a child QMenu there leaves a dangling pointer in
// Qt's snapshot (access violation in QWidget::style()). These helpers detach the old submenus
// and owned actions from the menu at once -- so findChildren() and actions() change
// immediately -- and leave the actual deletion to the event loop (deleteLater).
namespace MenuDisposal {

// Detaches every direct child QMenu of `menu` and schedules it for deletion.
inline void discardSubmenus(QMenu *menu)
{
    if (!menu)
        return;
    const QList<QMenu *> subs = menu->findChildren<QMenu *>(QString(), Qt::FindDirectChildrenOnly);
    for (QMenu *sub : subs) {
        if (!sub)
            continue;
        menu->removeAction(sub->menuAction());
        sub->hide();
        // Keep the Qt::Popup window type: setParent(QWidget *) alone would strip it.
        sub->setParent(nullptr, sub->windowFlags());
        sub->deleteLater();
    }
}

// Same result as QMenu::clear(), but nothing is deleted synchronously: actions owned by
// `menu` (separators, actions created by QMenu::addAction(text, ...)) that no other widget
// shows are detached and deleted later. Child QMenus are left alone, as QMenu::clear() does.
inline void clearDeferred(QMenu *menu)
{
    if (!menu)
        return;
    const QList<QAction *> acts = menu->actions();
    for (QAction *act : acts) {
        if (!act)
            continue;
        menu->removeAction(act);
        if (act->parent() == menu && act->associatedWidgets().isEmpty()) {
            act->setParent(nullptr);
            act->deleteLater();
        }
    }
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

} // namespace MenuDisposal

#endif // TORIGRAPH_MENU_DISPOSAL_H
