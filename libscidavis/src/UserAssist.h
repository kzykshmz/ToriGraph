/***************************************************************************
    File                 : UserAssist.h
    Description          : Glue for the user-facing helpers of GUI improvement items 10-12:
                           keyboard shortcut list (ShortcutManager), first-run graph guide
                           (FirstRunGuide) and the optional local usage record (UsageLog).
                           Entry points: Help menu, command search (the actions are children of
                           the main window) and Preferences > General.
 ***************************************************************************/
#ifndef TORIGRAPH_USER_ASSIST_H
#define TORIGRAPH_USER_ASSIST_H

#include <QGroupBox>
#include <QPointer>

class ApplicationWindow;
class QCheckBox;
class QLabel;
class QMenu;
class QPushButton;

namespace ToriUserAssist {

//! End of the ApplicationWindow constructor: apply saved shortcuts, connect the usage
//! record, watch graph activation for the first-run guide
void install(ApplicationWindow *app);
//! initMainMenu(): create the Help menu entries (also listed in command search)
void addHelpMenuActions(ApplicationWindow *app, QMenu *help);
//! End of insertTranslatedStrings(): texts of the entries, saved shortcuts again (the
//! translation pass sets the program's defaults)
void retranslate(ApplicationWindow *app);

void showShortcutDialog(ApplicationWindow *app);
void showUsageSummary(ApplicationWindow *app);
void showFirstRunGuide(ApplicationWindow *app);

} // namespace ToriUserAssist

//! Preferences > General: shortcut list button, usage record switch and summary button
class UserAssistConfigGroup : public QGroupBox
{
    Q_OBJECT

public:
    UserAssistConfigGroup(ApplicationWindow *app, QWidget *parent = nullptr);
    //! Called by ConfigDialog::applySettings()
    void apply();
    QCheckBox *usageLogBox() const { return d_usage_box; }

protected:
    void changeEvent(QEvent *e) override;

private:
    void retranslateUi();

    QPointer<ApplicationWindow> d_app;
    QPushButton *d_btn_shortcuts = nullptr;
    QCheckBox *d_usage_box = nullptr;
    QLabel *d_usage_note = nullptr;
    QPushButton *d_btn_summary = nullptr;
};

#endif // TORIGRAPH_USER_ASSIST_H
