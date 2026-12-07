/***************************************************************************
    File                 : UndoHistoryDock.h
    Project              : ToriGraph / SciDAVis
    Description          : Docked panel that always shows the Undo history of the active window
 ***************************************************************************/
#ifndef UNDOHISTORYDOCK_H
#define UNDOHISTORYDOCK_H

#include <QDockWidget>
#include <QPointer>

class ApplicationWindow;
class MyWidget;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QToolButton;
class QUndoStack;
class QFrame;

//! The Undo history of the window being worked on, always on screen (closed by default).
//! Graphs keep their own history; worksheets and matrices share the project history; notes
//! and 3D graphs keep none. The first row is the state before any step; clicking a row goes
//! back (or forward) to the state after that step. When the next Undo restores a deleted
//! graph or note, a notice above the list says so.
class UndoHistoryDock : public QDockWidget
{
    Q_OBJECT

public:
    explicit UndoHistoryDock(ApplicationWindow *app, QWidget *parent = nullptr);

    //! The history on show (nullptr when the active window keeps none).
    QUndoStack *shownStack() const { return d_stack.data(); }
    //! The window whose history is on show.
    MyWidget *shownWindow() const { return d_window.data(); }
    QListWidget *historyList() const { return d_list; }
    //! The notice that the next Undo / Redo restores / deletes a window (hidden otherwise).
    QLabel *deletionNotice() const { return d_notice_label; }
    bool isDeletionNoticeShown() const;
    //! Re-reads the active window and its history soon (coalesced).
    void scheduleRefresh();
    //! Re-reads the active window and its history now.
    void refreshNow();
    //! Goes to the state after step \a row - 1 (row 0: before any step), as a click does.
    void activateRow(int row);
    void retranslateUi();

protected:
    void changeEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void setStack(QUndoStack *stack);
    void rebuildRows();
    void updateNotice();

    QPointer<ApplicationWindow> d_app;
    QPointer<QUndoStack> d_stack;
    QPointer<MyWidget> d_window;
    QLabel *d_header = nullptr;
    QFrame *d_notice = nullptr;
    QLabel *d_notice_label = nullptr;
    QToolButton *d_notice_button = nullptr;
    QListWidget *d_list = nullptr;
    bool d_refresh_pending = false;
    bool d_rebuilding = false;
};

#endif // UNDOHISTORYDOCK_H
