/***************************************************************************
    File                 : UserAssist.cpp
    Description          : Glue for GUI improvement items 10-12 (shortcuts, first-run guide,
                           local usage record)
 ***************************************************************************/
#include "UserAssist.h"

#include "ApplicationWindow.h"
#include "FirstRunGuide.h"
#include "MultiLayer.h"
#include "SafeModalDialog.h"
#include "ShortcutManager.h"
#include "UsageLog.h"

#include <QAction>
#include <QCheckBox>
#include <QCoreApplication>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMdiArea>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QVBoxLayout>

namespace {

const char kActShortcuts[] = "actionShowKeyboardShortcuts";
const char kActGuide[] = "actionShowGraphGuide";
const char kActUsage[] = "actionShowUsageRecords";

QString trA(const char *text)
{
    return QCoreApplication::translate("UserAssist", text);
}

} // namespace

namespace ToriUserAssist {

void install(ApplicationWindow *app)
{
    if (!app)
        return;
    ToriShortcuts::applySavedOverrides(app);
    UsageLog::instance()->attach(app);
    QObject::connect(&app->d_workspace, &QMdiArea::subWindowActivated, app,
                     [app](QMdiSubWindow *w) {
                         if (MultiLayer *ml = qobject_cast<MultiLayer *>(w))
                             ToriFirstRunGuide::graphActivated(app, ml);
                     });
}

void addHelpMenuActions(ApplicationWindow *app, QMenu *help)
{
    if (!app || !help)
        return;
    auto make = [app](const char *name, void (*handler)(ApplicationWindow *)) {
        QAction *a = app->findChild<QAction *>(QLatin1String(name), Qt::FindDirectChildrenOnly);
        if (!a) {
            a = new QAction(app);
            a->setObjectName(QLatin1String(name));
            QObject::connect(a, &QAction::triggered, app, [app, handler]() { handler(app); });
        }
        return a;
    };
    QAction *shortcuts = make(kActShortcuts, &showShortcutDialog);
    QAction *guide = make(kActGuide, &showFirstRunGuide);
    QAction *usage = make(kActUsage, &showUsageSummary);
    help->addSeparator();
    help->addAction(shortcuts);
    help->addAction(guide);
    help->addAction(usage);
    retranslate(app);
}

void retranslate(ApplicationWindow *app)
{
    if (!app)
        return;
    if (QAction *a = app->findChild<QAction *>(QLatin1String(kActShortcuts),
                                               Qt::FindDirectChildrenOnly)) {
        a->setText(trA("&Keyboard Shortcuts..."));
        a->setToolTip(trA("List all commands and their shortcuts, change them, and print the list"));
    }
    if (QAction *a = app->findChild<QAction *>(QLatin1String(kActGuide),
                                               Qt::FindDirectChildrenOnly)) {
        a->setText(trA("Graph &Quick Tips"));
        a->setToolTip(trA("Show the short guide to editing a graph with the mouse again"));
    }
    if (QAction *a = app->findChild<QAction *>(QLatin1String(kActUsage),
                                               Qt::FindDirectChildrenOnly)) {
        a->setText(trA("Usage &Records..."));
        a->setToolTip(trA("Summary of the usage record kept on this PC (off by default)"));
    }
    ToriShortcuts::applySavedOverrides(app);
}

void showShortcutDialog(ApplicationWindow *app)
{
    if (!app || ApplicationWindow::isNonInteractiveContext(app))
        return;
    ShortcutDialog dlg(app);
    dlg.exec();
}

void showUsageSummary(ApplicationWindow *app)
{
    if (!app || ApplicationWindow::isNonInteractiveContext(app))
        return;
    QPointer<ApplicationWindow> appGuard(app);
    SafeWidgetGuard<UsageSummaryDialog> dlgGuard{
        QPointer<UsageSummaryDialog>(new UsageSummaryDialog(appGuard.data()))
    };
    if (dlgGuard.ptr)
        dlgGuard.ptr->exec();
}

void showFirstRunGuide(ApplicationWindow *app)
{
    if (!app)
        return;
    MultiLayer *ml = qobject_cast<MultiLayer *>(app->d_workspace.activeSubWindow());
    if (!ml) {
        app->showUxHint(trA("Open or create a graph to see the tips."));
        return;
    }
    ToriFirstRunGuide::showOn(ml);
}

} // namespace ToriUserAssist

// ============================================================================

UserAssistConfigGroup::UserAssistConfigGroup(ApplicationWindow *app, QWidget *parent)
    : QGroupBox(parent), d_app(app)
{
    setObjectName(QStringLiteral("UserAssistConfigGroup"));
    auto *layout = new QVBoxLayout(this);
    auto *row = new QHBoxLayout();
    d_btn_shortcuts = new QPushButton(this);
    d_btn_shortcuts->setObjectName(QStringLiteral("btnConfigShortcuts"));
    row->addWidget(d_btn_shortcuts);
    row->addStretch(1);
    layout->addLayout(row);

    d_usage_box = new QCheckBox(this);
    d_usage_box->setObjectName(QStringLiteral("boxUsageLog"));
    d_usage_box->setChecked(UsageLog::instance()->isEnabled());
    layout->addWidget(d_usage_box);
    d_usage_note = new QLabel(this);
    d_usage_note->setWordWrap(true);
    d_usage_note->setStyleSheet(QStringLiteral("color:#555;"));
    layout->addWidget(d_usage_note);
    auto *row2 = new QHBoxLayout();
    d_btn_summary = new QPushButton(this);
    d_btn_summary->setObjectName(QStringLiteral("btnConfigUsageSummary"));
    row2->addWidget(d_btn_summary);
    row2->addStretch(1);
    layout->addLayout(row2);

    connect(d_btn_shortcuts, &QPushButton::clicked, this,
            [this]() { ToriUserAssist::showShortcutDialog(d_app); });
    connect(d_btn_summary, &QPushButton::clicked, this, [this]() {
        ToriUserAssist::showUsageSummary(d_app);
        d_usage_box->setChecked(UsageLog::instance()->isEnabled());
    });
    retranslateUi();
}

void UserAssistConfigGroup::retranslateUi()
{
    setTitle(tr("Shortcuts and Usage Records"));
    d_btn_shortcuts->setText(tr("&Keyboard Shortcuts..."));
    d_usage_box->setText(tr("Record usage (stored only on this PC)"));
    d_usage_note->setText(tr("Off by default. Records which commands and dialogs you use, with "
                             "the time, to show frequent and unused commands. Values, file "
                             "names and typed text are not recorded, and nothing is sent over "
                             "the network."));
    d_btn_summary->setText(tr("Usage &Records..."));
}

void UserAssistConfigGroup::changeEvent(QEvent *e)
{
    if (e && e->type() == QEvent::LanguageChange)
        retranslateUi();
    QGroupBox::changeEvent(e);
}

void UserAssistConfigGroup::apply()
{
    UsageLog *log = UsageLog::instance();
    if (d_usage_box && d_usage_box->isChecked() != log->isEnabled())
        log->setEnabled(d_usage_box->isChecked());
}
