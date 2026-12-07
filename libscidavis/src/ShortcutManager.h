/***************************************************************************
    File                 : ShortcutManager.h
    Description          : Keyboard shortcut list and assignment (GUI improvement item 10).
                           Lists every application command with its shortcut, grouped by menu,
                           together with read-only rows for the mouse / wheel / modifier
                           gestures of the graph canvas. User assignments are stored in the
                           settings (group "Shortcuts", key = action objectName) and applied on
                           start-up and after every language switch.
 ***************************************************************************/
#ifndef TORIGRAPH_SHORTCUT_MANAGER_H
#define TORIGRAPH_SHORTCUT_MANAGER_H

#include <QDialog>
#include <QList>
#include <QMap>
#include <QPointer>
#include <QString>
#include <QStringList>

class ApplicationWindow;
class QAction;
class QKeySequence;
class QKeySequenceEdit;
class QLabel;
class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;

namespace ToriShortcuts {

//! One row of the list: a command (editable) or a gesture description (read-only)
struct Entry
{
    QString objectName; //!< action objectName; empty for description rows
    QString category;
    QString title;
    QString shortcut; //!< effective shortcut(s), PortableText, "; " separated
    QString defaultShortcut; //!< PortableText
    bool editable = false;
    bool customized = false;
    QPointer<QAction> action;
};

//! Commands that can be assigned: direct QAction children of the main window with an
//! objectName, a text and no submenu (one per objectName).
QList<QAction *> managedActions(ApplicationWindow *app);

//! Category (top-level menu title, without mnemonics) of an action; "Other Commands" otherwise
QString categoryOf(const QAction *action);

//! Text of an action without mnemonics
QString cleanTitle(const QString &text);

//! Shortcut that was set by the program (before any user assignment), PortableText
QString defaultShortcutOf(QAction *action);

//! Read-only rows: mouse, wheel and modifier gestures on the graph canvas
QList<Entry> gestureEntries();

//! All rows: commands (with the given pending overrides, or the saved ones) and gestures
QList<Entry> collectEntries(ApplicationWindow *app, const QMap<QString, QString> *pending = nullptr);

//! User assignments stored in the settings: objectName -> PortableText ("" = no shortcut)
QMap<QString, QString> savedOverrides();
//! Replace all stored assignments
void saveOverrides(const QMap<QString, QString> &overrides);

//! Apply the stored assignments to the actions; actions without an assignment get their
//! default back. Called after createActions()/translateActionsStrings().
void applySavedOverrides(ApplicationWindow *app);

//! Commands (objectNames) whose effective shortcut contains \a seq, except \a excludeName
QStringList conflictingActions(ApplicationWindow *app, const QKeySequence &seq,
                               const QString &excludeName,
                               const QMap<QString, QString> &pending);
//! Gesture descriptions that use the key \a seq on the graph canvas
QStringList conflictingGestures(const QKeySequence &seq);
//! Every key sequence used by more than one command: sequence (NativeText) -> titles
QMap<QString, QStringList> duplicateShortcuts(ApplicationWindow *app,
                                              const QMap<QString, QString> &pending);

//! Printable HTML list of the rows (grouped by category)
QString toHtml(const QList<Entry> &entries);
bool exportHtml(ApplicationWindow *app, const QString &path, QString *error = nullptr);

//! PortableText list -> display text (NativeText, ", " separated)
QString displayText(const QString &portable);

} // namespace ToriShortcuts

//! Dialog: searchable list, assignment, duplicate warning, reset, HTML export / print
class ShortcutDialog : public QDialog
{
    Q_OBJECT

public:
    enum ConflictPolicy { AskUser = 0, ReplaceOther = 1, CancelAssignment = 2 };

    explicit ShortcutDialog(ApplicationWindow *app, QWidget *parent = nullptr);

    //! Assign \a seq to the command \a objectName (pending until applyChanges()).
    //! An empty sequence removes the shortcut. Returns false when the assignment was
    //! cancelled because of a conflict (see lastWarning()).
    bool assignShortcut(const QString &objectName, const QKeySequence &seq);
    void resetToDefault(const QString &objectName);
    void resetAllToDefaults();
    //! Save the pending assignments and apply them to the actions
    void applyChanges();

    QString effectiveShortcut(const QString &objectName) const;
    QMap<QString, QString> pendingOverrides() const { return d_pending; }
    QString lastWarning() const { return d_last_warning; }
    QString duplicateWarningText() const;
    int visibleRowCount() const;
    void setFilterText(const QString &text);
    void setConflictPolicy(ConflictPolicy policy) { d_policy = policy; }

public slots:
    void accept() override;

protected:
    void changeEvent(QEvent *e) override;

private slots:
    void rebuild();
    void applyFilter();
    void onCurrentItemChanged();
    void assignFromEditor();
    void removeSelected();
    void resetSelected();
    void exportHtmlInteractive();
    void printList();

private:
    void retranslateUi();
    QString selectedObjectName() const;
    bool askReplace(const QString &message);
    void updateDuplicateWarning();

    QPointer<ApplicationWindow> d_app;
    QMap<QString, QString> d_pending;
    QString d_last_warning;
    ConflictPolicy d_policy = AskUser;

    QLineEdit *d_search = nullptr;
    QTreeWidget *d_tree = nullptr;
    QKeySequenceEdit *d_key_edit = nullptr;
    QLabel *d_selected_label = nullptr;
    QLabel *d_key_label = nullptr;
    QLabel *d_warning = nullptr;
    QLabel *d_hint = nullptr;
    class QPushButton *d_btn_assign = nullptr, *d_btn_remove = nullptr, *d_btn_reset = nullptr,
                      *d_btn_reset_all = nullptr, *d_btn_export = nullptr, *d_btn_print = nullptr,
                      *d_btn_ok = nullptr, *d_btn_cancel = nullptr;
};

#endif // TORIGRAPH_SHORTCUT_MANAGER_H
