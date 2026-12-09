/***************************************************************************
    File                 : OriginStyleSideRail.cpp
    Project              : ToriGraph
    Description          : OriginPro 2021-style vertical left dock side rail
 ***************************************************************************/

#include "OriginStyleSideRail.h"
#include "ApplicationWindow.h"

#include <QAction>
#include <QDockWidget>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QKeySequence>
#include <QLayout>
#include <QPainter>
#include <QPaintEvent>
#include <QSignalBlocker>
#include <QStyleOptionToolButton>
#include <QToolButton>

namespace {

//! Vertical 90°-CCW rotated checkable tab button for the OriginPro left side rail.
class RotatedSideRailButton : public QToolButton
{
public:
    explicit RotatedSideRailButton(QWidget *parent = nullptr) : QToolButton(parent)
    {
        setCheckable(true);
        setAutoRaise(false);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::TabFocus);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    }

    QSize sizeHint() const override
    {
        QFont f = font();
        if (isChecked())
            f.setBold(true);
        const QFontMetrics fm(f);
        const int w = qMax(24, fm.height() + 8);
        const int h = qMax(88, fm.horizontalAdvance(text()) + 22);
        return QSize(w, h);
    }

    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        Q_UNUSED(event);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, false);
        p.setRenderHint(QPainter::TextAntialiasing, true);

        const QRect r = rect();
        const bool checked = isChecked();
        const bool hover = isEnabled() && underMouse();

        QColor bg(0xEE, 0xF1, 0xF5);
        QColor fg(0x33, 0x41, 0x55);
        QColor border(0xCB, 0xD5, 0xE1);
        if (checked) {
            bg = QColor(0xFF, 0xFF, 0xFF);
            fg = QColor(0x0F, 0x17, 0x2A);
        } else if (hover) {
            bg = QColor(0xE2, 0xE8, 0xF0);
            fg = QColor(0x1D, 0x4E, 0xD8);
        }

        p.fillRect(r, bg);
        p.setPen(border);
        p.drawRect(r.adjusted(0, 0, -1, -1));

        if (checked) {
            p.fillRect(QRect(0, 1, 3, qMax(1, r.height() - 2)), QColor(0x2B, 0x57, 0x9A));
        }

        QFont f = font();
        f.setBold(checked);
        p.setFont(f);
        p.setPen(fg);

        p.save();
        p.translate(0, r.height());
        p.rotate(-90.0);
        const QRect textRect(0, checked ? 2 : 0, r.height(), r.width() - (checked ? 2 : 0));
        p.drawText(textRect, Qt::AlignCenter | Qt::TextSingleLine, text());
        p.restore();
    }
};

} // namespace

OriginStyleSideRail::OriginStyleSideRail(ApplicationWindow *app, QWidget *parent)
    : QToolBar(parent), d_app(app)
{
    setObjectName(QStringLiteral("OriginLeftSideRail"));
    setProperty("originStyleToolbar", true);
    setMovable(false);
    setFloatable(false);
    setAllowedAreas(Qt::LeftToolBarArea);
    setOrientation(Qt::Vertical);
    setContextMenuPolicy(Qt::PreventContextMenu);
    if (layout()) {
        layout()->setContentsMargins(0, 4, 0, 4);
        layout()->setSpacing(3);
    }
    if (QAction *tva = toggleViewAction())
        tva->setObjectName(QStringLiteral("actionToggleOriginLeftSideRail"));

    auto makeBtn = [this](const QString &objName) -> QToolButton * {
        auto *btn = new RotatedSideRailButton(this);
        btn->setObjectName(objName);
        addWidget(btn);
        return btn;
    };

    d_btn_explorer = makeBtn(QStringLiteral("OriginRailProjectExplorerBtn"));
    d_btn_log = makeBtn(QStringLiteral("OriginRailResultsLogBtn"));
    d_btn_console = makeBtn(QStringLiteral("OriginRailConsoleBtn"));

    if (d_app) {
        connect(d_btn_explorer, &QToolButton::clicked, this, [this](bool checked) {
            if (d_syncing || !d_app)
                return;
            d_app->explorerWindow.setVisible(checked);
            if (checked) {
                d_app->explorerWindow.raise();
                d_app->updateExplorerAdaptiveLayout(false);
            }
            syncDockStates();
        });
        connect(&d_app->explorerWindow, &QDockWidget::visibilityChanged, this,
                [this](bool) { syncDockStates(); });

        connect(d_btn_log, &QToolButton::clicked, this, [this](bool checked) {
            if (d_syncing || !d_app)
                return;
            d_app->logWindow.setVisible(checked);
            if (checked)
                d_app->logWindow.raise();
            syncDockStates();
        });
        connect(&d_app->logWindow, &QDockWidget::visibilityChanged, this,
                [this](bool) { syncDockStates(); });

        connect(d_btn_console, &QToolButton::clicked, this, [this](bool checked) {
            if (d_syncing || !d_app)
                return;
#ifdef SCRIPTING_CONSOLE
            d_app->consoleWindow.setVisible(checked);
            if (checked)
                d_app->consoleWindow.raise();
#else
            Q_UNUSED(checked);
            if (d_app->actionOpenPythonConsole)
                d_app->actionOpenPythonConsole->trigger();
#endif
            syncDockStates();
        });
#ifdef SCRIPTING_CONSOLE
        connect(&d_app->consoleWindow, &QDockWidget::visibilityChanged, this,
                [this](bool) { syncDockStates(); });
#endif
    }

    retranslateUi();
    syncDockStates();
}

OriginStyleSideRail::~OriginStyleSideRail() = default;

void OriginStyleSideRail::retranslateUi()
{
    setWindowTitle(tr("Side Rail"));
    setAccessibleName(tr("Origin Left Side Rail"));

    if (d_btn_explorer) {
        d_btn_explorer->setText(tr("Project Explorer"));
        d_btn_explorer->setAccessibleName(tr("Project Explorer"));
        d_btn_explorer->setToolTip(tr("Toggle Project Explorer (Alt+1)"));
        d_btn_explorer->updateGeometry();
    }
    if (d_btn_log) {
        d_btn_log->setText(tr("Results Log"));
        d_btn_log->setAccessibleName(tr("Results Log"));
        d_btn_log->setToolTip(tr("Toggle Results Log (Alt+2)"));
        d_btn_log->updateGeometry();
    }
    if (d_btn_console) {
        d_btn_console->setText(tr("Python Console"));
        d_btn_console->setAccessibleName(tr("Python Console"));
        d_btn_console->setToolTip(tr("Toggle Python Console (Alt+3)"));
        d_btn_console->updateGeometry();
    }
}

void OriginStyleSideRail::syncDockStates()
{
    if (!d_app || d_syncing)
        return;
    d_syncing = true;
    if (d_btn_explorer) {
        QSignalBlocker b(d_btn_explorer);
        d_btn_explorer->setChecked(d_app->explorerWindow.isVisible());
    }
    if (d_btn_log) {
        QSignalBlocker b(d_btn_log);
        d_btn_log->setChecked(d_app->logWindow.isVisible());
    }
    if (d_btn_console) {
        QSignalBlocker b(d_btn_console);
#ifdef SCRIPTING_CONSOLE
        d_btn_console->setChecked(d_app->consoleWindow.isVisible());
#else
        d_btn_console->setChecked(false);
#endif
    }
    d_syncing = false;
}

void OriginStyleSideRail::setRailActive(bool active)
{
    // Alt+1 and Alt+2 are owned by ApplicationWindow::actionShowExplorer / actionShowLog
    // when OriginPro mode is active, avoiding Qt ambiguous-shortcut overloads.
    Q_UNUSED(active);
    if (d_btn_explorer)
        d_btn_explorer->setShortcut(QKeySequence());
    if (d_btn_log)
        d_btn_log->setShortcut(QKeySequence());
}

void OriginStyleSideRail::changeEvent(QEvent *event)
{
    if (event && event->type() == QEvent::LanguageChange)
        retranslateUi();
    QToolBar::changeEvent(event);
}
