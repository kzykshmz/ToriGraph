/***************************************************************************
    File                 : UndoHistoryDock.cpp
    Project              : ToriGraph / SciDAVis
    Description          : Docked panel that always shows the Undo history of the active window
 ***************************************************************************/
#include "UndoHistoryDock.h"

#include "ApplicationWindow.h"
#include "Graph3D.h"
#include "IconLoader.h"
#include "MultiLayer.h"
#include "Note.h"
#include "future/core/Project.h"

#include <QEvent>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPalette>
#include <QTimer>
#include <QToolButton>
#include <QUndoStack>
#include <QVBoxLayout>

UndoHistoryDock::UndoHistoryDock(ApplicationWindow *app, QWidget *parent)
    : QDockWidget(parent), d_app(app)
{
    setObjectName(QStringLiteral("undoHistoryDock")); // needed for QMainWindow::restoreState()
    setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea
                    | Qt::BottomDockWidgetArea);
    toggleViewAction()->setObjectName(QStringLiteral("actionShowUndoHistoryPanel"));
    toggleViewAction()->setIcon(IconLoader::load(QStringLiteral("undo")));

    QWidget *body = new QWidget(this);
    auto *layout = new QVBoxLayout(body);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(6);

    d_header = new QLabel(body);
    d_header->setObjectName(QStringLiteral("undoHistoryHeader"));
    d_header->setWordWrap(true);
    layout->addWidget(d_header);

    d_notice = new QFrame(body);
    d_notice->setObjectName(QStringLiteral("undoHistoryDeletionNotice"));
    d_notice->setFrameShape(QFrame::StyledPanel);
    d_notice->setStyleSheet(QStringLiteral(
            "QFrame#undoHistoryDeletionNotice { background: #FFF4E0; border: 1px solid #E8A33C;"
            " border-radius: 4px; } QLabel { color: #6B3E00; }"));
    auto *noticeLayout = new QHBoxLayout(d_notice);
    noticeLayout->setContentsMargins(6, 4, 4, 4);
    d_notice_label = new QLabel(d_notice);
    d_notice_label->setObjectName(QStringLiteral("undoHistoryDeletionText"));
    d_notice_label->setWordWrap(true);
    noticeLayout->addWidget(d_notice_label, 1);
    d_notice_button = new QToolButton(d_notice);
    d_notice_button->setObjectName(QStringLiteral("undoHistoryDeletionButton"));
    noticeLayout->addWidget(d_notice_button);
    connect(d_notice_button, &QToolButton::clicked, this, [this]() {
        if (!d_app)
            return;
        if (d_app->windowDeletionUndoIsNext())
            d_app->undo();
        else if (d_app->windowDeletionRedoIsNext())
            d_app->redo();
        scheduleRefresh();
    });
    d_notice->hide();
    layout->addWidget(d_notice);

    d_list = new QListWidget(body);
    d_list->setObjectName(QStringLiteral("undoHistoryList"));
    d_list->setSelectionMode(QAbstractItemView::SingleSelection);
    d_list->setUniformItemSizes(true);
    connect(d_list, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        if (item && !d_rebuilding)
            activateRow(d_list->row(item));
    });
    connect(d_list, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
        if (item && !d_rebuilding)
            activateRow(d_list->row(item));
    });
    layout->addWidget(d_list, 1);

    setWidget(body);
    retranslateUi();
}

bool UndoHistoryDock::isDeletionNoticeShown() const
{
    return d_notice && !d_notice->isHidden();
}

void UndoHistoryDock::scheduleRefresh()
{
    if (d_refresh_pending)
        return;
    d_refresh_pending = true;
    QTimer::singleShot(0, this, [this]() {
        d_refresh_pending = false;
        refreshNow();
    });
}

void UndoHistoryDock::refreshNow()
{
    if (!d_app)
        return;
    // A closed panel follows again when it is opened (showEvent).
    if (isHidden())
        return;
    MyWidget *w = d_app->activeWindow();
    QUndoStack *stack = nullptr;
    if (auto *ml = qobject_cast<MultiLayer *>(w))
        stack = ml->undoStack();
    else if (!qobject_cast<Graph3D *>(w) && !qobject_cast<Note *>(w) && d_app->project())
        stack = d_app->project()->undoStack();
    d_window = w;
    setStack(stack);
    rebuildRows();
    updateNotice();
}

void UndoHistoryDock::setStack(QUndoStack *stack)
{
    if (d_stack.data() == stack)
        return;
    if (d_stack)
        disconnect(d_stack.data(), nullptr, this, nullptr);
    d_stack = stack;
    if (!stack)
        return;
    connect(stack, &QUndoStack::indexChanged, this, [this](int) { scheduleRefresh(); });
    connect(stack, &QUndoStack::cleanChanged, this, [this](bool) { scheduleRefresh(); });
    connect(stack, &QUndoStack::undoTextChanged, this,
            [this](const QString &) { scheduleRefresh(); });
    connect(stack, &QUndoStack::redoTextChanged, this,
            [this](const QString &) { scheduleRefresh(); });
    connect(stack, &QObject::destroyed, this, [this]() { scheduleRefresh(); });
}

void UndoHistoryDock::rebuildRows()
{
    d_rebuilding = true;
    d_list->clear();
    MyWidget *w = d_window.data();
    if (!d_stack) {
        if (w)
            d_header->setText(tr("%1 does not keep an Undo history.").arg(w->name()));
        else
            d_header->setText(tr("No window is active."));
        d_list->setEnabled(false);
        d_rebuilding = false;
        return;
    }
    if (qobject_cast<MultiLayer *>(w))
        d_header->setText(tr("History of %1 (this graph only)").arg(w->name()));
    else
        d_header->setText(tr("History of the worksheets and matrices (shared)"));
    d_list->setEnabled(true);

    const int current = d_stack->index();
    const QColor undone = palette().color(QPalette::Disabled, QPalette::Text);
    auto addRow = [&](const QString &text, int row) {
        auto *item = new QListWidgetItem(text, d_list);
        if (row > current) {
            // undone steps (Redo brings them back)
            item->setForeground(undone);
            QFont f = item->font();
            f.setItalic(true);
            item->setFont(f);
        } else if (row == current) {
            QFont f = item->font();
            f.setBold(true);
            item->setFont(f);
        }
    };
    addRow(tr("(Initial state)"), 0);
    for (int i = 0; i < d_stack->count(); ++i) {
        const QString text = d_stack->text(i).trimmed();
        addRow(text.isEmpty() ? tr("(Unnamed step)") : text, i + 1);
    }
    d_list->setCurrentRow(current);
    if (QListWidgetItem *item = d_list->item(current))
        d_list->scrollToItem(item);
    d_rebuilding = false;
}

void UndoHistoryDock::updateNotice()
{
    if (!d_app || !d_app->project() || !d_app->project()->undoStack()) {
        d_notice->hide();
        return;
    }
    QUndoStack *projectStack = d_app->project()->undoStack();
    if (d_app->windowDeletionUndoIsNext()) {
        d_notice_label->setText(tr("The next Undo restores a deleted window: %1")
                                        .arg(projectStack->undoText().trimmed()));
        d_notice_button->setText(tr("Undo"));
        d_notice_button->setToolTip(tr("Restore the deleted window (Ctrl+Z)"));
        d_notice->show();
    } else if (d_app->windowDeletionRedoIsNext()) {
        d_notice_label->setText(tr("The next Redo deletes the window again: %1")
                                        .arg(projectStack->redoText().trimmed()));
        d_notice_button->setText(tr("Redo"));
        d_notice_button->setToolTip(tr("Delete the window again (%1)")
                                            .arg(d_app->shortcutText("actionRedo")));
        d_notice->show();
    } else {
        d_notice->hide();
    }
}

void UndoHistoryDock::activateRow(int row)
{
    if (!d_app || !d_stack)
        return;
    d_app->jumpToUndoHistoryIndex(d_stack.data(), row);
    scheduleRefresh();
}

void UndoHistoryDock::retranslateUi()
{
    setWindowTitle(tr("Undo History"));
    toggleViewAction()->setText(tr("Undo History Pa&nel"));
    toggleViewAction()->setToolTip(
            tr("Show or hide the Undo history of the active window; click a step to go back to it"));
    if (!isHidden())
        scheduleRefresh();
}

void UndoHistoryDock::changeEvent(QEvent *event)
{
    if (event && event->type() == QEvent::LanguageChange)
        retranslateUi();
    QDockWidget::changeEvent(event);
}

void UndoHistoryDock::showEvent(QShowEvent *event)
{
    QDockWidget::showEvent(event);
    scheduleRefresh();
}
