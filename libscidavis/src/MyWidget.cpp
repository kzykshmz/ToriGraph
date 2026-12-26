/***************************************************************************
    File                 : MyWidget.cpp
    Project              : SciDAVis
    Description          : MDI window widget
    --------------------------------------------------------------------
    Copyright            : (C) 2006-2009 Knut Franke (knut.franke*gmx.de)
    Copyright            : (C) 2006-2009 Tilman Benkert (thzs*gmx.net)
    Copyright            : (C) 2006-2007 by Ion Vasilief (ion_vasilief*yahoo.fr)
                           (replace * with @ in the email address)

 ***************************************************************************/

/***************************************************************************
 *                                                                         *
 *  This program is free software; you can redistribute it and/or modify   *
 *  it under the terms of the GNU General Public License as published by   *
 *  the Free Software Foundation; either version 2 of the License, or      *
 *  (at your option) any later version.                                    *
 *                                                                         *
 *  This program is distributed in the hope that it will be useful,        *
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of         *
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the          *
 *  GNU General Public License for more details.                           *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program; if not, write to the Free Software           *
 *   Foundation, Inc., 51 Franklin Street, Fifth Floor,                    *
 *   Boston, MA  02110-1301  USA                                           *
 *                                                                         *
 ***************************************************************************/
#include "MyWidget.h"
#include "ApplicationWindow.h"
#include "Folder.h"
#include "SafeModalDialog.h"

#include <QMessageBox>
#include <QPushButton>
#include <QEvent>
#include <QCloseEvent>
#include <QMdiArea>
#include <QMenu>
#include <QString>
#include <QLocale>
#include <QIcon>
#include <QtDebug>

namespace {

void neutralizeSystemCloseAction(MyWidget *w)
{
    if (!w)
        return;
    auto stripCloseShortcut = [w](QAction *act) {
        if (!act || act->isSeparator())
            return;
        const QList<QKeySequence> scs = act->shortcuts();
        bool hasCloseKey = scs.contains(QKeySequence(Qt::CTRL | Qt::Key_F4))
                || scs.contains(QKeySequence(Qt::CTRL | Qt::Key_W))
                || act->shortcut() == QKeySequence::Close;
        if (!hasCloseKey) {
            for (const QKeySequence &closeSeq : QKeySequence::keyBindings(QKeySequence::Close)) {
                if (scs.contains(closeSeq)) {
                    hasCloseKey = true;
                    break;
                }
            }
        }
        if (!hasCloseKey && !act->property("_tg_sys_close_patched").toBool())
            return;
        if (hasCloseKey && !scs.isEmpty())
            act->setShortcuts(QList<QKeySequence>());
        if (!act->property("_tg_sys_close_patched").toBool()) {
            act->setProperty("_tg_sys_close_patched", true);
            QObject::disconnect(act, &QAction::triggered, w, nullptr);
            QPointer<MyWidget> self(w);
            QObject::connect(act, &QAction::triggered, w, [self]() {
                if (!self)
                    return;
                self->setProperty(MyWidget::kUserCloseRequestProperty, true);
                self->close();
                if (self)
                    self->setProperty(MyWidget::kUserCloseRequestProperty, QVariant());
            });
        }
    };
    if (QMenu *sysMenu = w->systemMenu()) {
        for (QAction *act : sysMenu->actions())
            stripCloseShortcut(act);
    }
    for (QAction *act : w->actions())
        stripCloseShortcut(act);
}

} // namespace

MyWidget::MyWidget(const QString &label, QWidget *parent, const QString name, Qt::WindowFlags f)
    : QMdiSubWindow(parent, f), parentFolder(nullptr)
{
    w_label = label;
    caption_policy = Both;
    askOnClose = true;
    w_status = Normal;
    setObjectName(QString(name));
    neutralizeSystemCloseAction(this);
}

void MyWidget::updateCaption()
{
    switch (caption_policy) {
    case Name:
        setWindowTitle(name());
        break;

    case Label:
        if (!windowLabel().isEmpty())
            setWindowTitle(windowLabel());
        else
            setWindowTitle(name());
        break;

    case Both:
        if (!windowLabel().isEmpty())
            setWindowTitle(name() + " - " + windowLabel());
        else
            setWindowTitle(name());
        break;
    }
}

void MyWidget::closeEvent(QCloseEvent *e)
{
    bool tabUserClose = false;
    if (QMdiArea *mdi = mdiArea()) {
        if (mdi->property("_tg_tab_user_close").toBool()) {
            tabUserClose = true;
            mdi->setProperty("_tg_tab_user_close", QVariant());
        }
    }
    if (askOnClose && !ApplicationWindow::isNonInteractiveContext(this)) {
        // say whether a deletion can be undone (A-1)
        QString undoNote;
        if (inherits("Graph3D"))
            undoNote = "<p>" + tr("A deleted 3D graph cannot be restored with Undo.");
        else if (inherits("MultiLayer") || inherits("Note"))
            undoNote = "<p>" + tr("A deleted window can be restored with Undo (Ctrl+Z).");
        QPointer<MyWidget> self(this);
        SafeWidgetGuard<QMessageBox> boxGuard{ QPointer<QMessageBox>(new QMessageBox(
                QMessageBox::Information, tr("ToriGraph"),
                tr("Do you want to hide or delete") + "<p><b>'" + objectName() + "'</b> ?"
                        + undoNote,
                QMessageBox::NoButton, this)) };
        if (!boxGuard.ptr) {
            e->ignore();
            return;
        }
        QPushButton *deleteBtn = boxGuard.ptr->addButton(tr("Delete"), QMessageBox::ActionRole);
        QPushButton *hideBtn = boxGuard.ptr->addButton(tr("Hide"), QMessageBox::ActionRole);
        QPushButton *cancelBtn = boxGuard.ptr->addButton(tr("Cancel"), QMessageBox::ActionRole);
        boxGuard.ptr->setDefaultButton(hideBtn);
        boxGuard.ptr->setEscapeButton(cancelBtn);
        boxGuard.ptr->exec();
        if (!self)
            return;
        if (!boxGuard.ptr) {
            e->ignore();
            return;
        }
        QAbstractButton *clicked = boxGuard.ptr->clickedButton();
        if (clicked == deleteBtn) {
            self->setProperty(kUserDeleteProperty, true);
            emit self->closedWindow(self.data());
            e->accept();
        } else if (clicked == hideBtn) {
            e->ignore();
            emit self->hiddenWindow(self.data());
        } else {
            e->ignore();
        }
    } else {
        // no question asked: still the user's deletion when they closed the window themselves
        // (title bar, tab close button, Ctrl+W/Ctrl+F4, the project explorer); not when the program closes it
        if (property(kUserCloseRequestProperty).toBool() || tabUserClose)
            setProperty(kUserDeleteProperty, true);
        emit closedWindow(this);
        e->accept();
    }
}

void MyWidget::mouseReleaseEvent(QMouseEvent *e)
{
    // QMdiSubWindow closes itself from here when the close button was clicked
    QPointer<MyWidget> self(this);
    setProperty(kUserCloseRequestProperty, true);
    QMdiSubWindow::mouseReleaseEvent(e);
    if (self)
        self->setProperty(kUserCloseRequestProperty, QVariant());
}

QString MyWidget::aspect()
{
    QString s = tr("Normal");
    switch (w_status) {
    case Hidden:
        return tr("Hidden");
        break;

    case Normal:
        break;

    case Minimized:
        return tr("Minimized");
        break;

    case Maximized:
        return tr("Maximized");
        break;
    }
    return s;
}

void MyWidget::changeEvent(QEvent *event)
{
    neutralizeSystemCloseAction(this);
    if (!isHidden() && event->type() == QEvent::WindowStateChange) {
        if (((QWindowStateChangeEvent *)event)->oldState() == windowState())
            return;
        if (windowState() & Qt::WindowMinimized)
            w_status = Minimized;
        else if (windowState() & Qt::WindowMaximized)
            w_status = Maximized;
        else
            w_status = Normal;
        emit statusChanged(this);
    }
    QMdiSubWindow::changeEvent(event);
}

void MyWidget::contextMenuEvent(QContextMenuEvent *e)
{
    if (!this->widget()->geometry().contains(e->pos())) {
        emit showTitleBarMenu();
        e->accept();
    }
}

void MyWidget::setStatus(Status s)
{
    if (w_status == s)
        return;

    w_status = s;
    emit statusChanged(this);
}

void MyWidget::setHidden()
{
    w_status = Hidden;
    emit statusChanged(this);
    hide();
}

void MyWidget::setNormal()
{
    showNormal();
    w_status = Normal;
    emit statusChanged(this);
}

void MyWidget::setMinimized()
{
    showMinimized();
    w_status = Minimized;
    emit statusChanged(this);
}

void MyWidget::setMaximized()
{
    showMaximized();
    w_status = Maximized;
    emit statusChanged(this);
}
