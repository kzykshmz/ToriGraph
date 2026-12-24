/***************************************************************************
    File                 : OriginStyleSideRail.cpp
    Project              : ToriGraph
    Description          : OriginPro 2021-style vertical left dock side rail
 ***************************************************************************/

#include "OriginStyleSideRail.h"
#include "ApplicationWindow.h"
#include "IconLoader.h"
#include "MyWidget.h"

#include <QAction>
#include <QApplication>
#include <QDockWidget>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QSignalBlocker>
#include <QStyle>
#include <QStyleOptionToolButton>
#include <QTimer>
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
        d_panels[PanelExplorer] = { &d_app->explorerWindow, d_btn_explorer,
                                    Qt::LeftDockWidgetArea, 280, false, false, nullptr, nullptr,
                                    nullptr, nullptr };
        d_panels[PanelLog] = { &d_app->logWindow, d_btn_log, Qt::BottomDockWidgetArea, 380,
                               false, false, nullptr, nullptr, nullptr, nullptr };
#ifdef SCRIPTING_CONSOLE
        d_panels[PanelConsole] = { &d_app->consoleWindow, d_btn_console, Qt::BottomDockWidgetArea,
                                   440, false, false, nullptr, nullptr, nullptr, nullptr };
#else
        d_panels[PanelConsole] = { nullptr, d_btn_console, Qt::BottomDockWidgetArea, 440, false,
                                   false, nullptr, nullptr, nullptr, nullptr };
#endif

        for (int i = 0; i < PanelCount; ++i) {
            PanelEntry &pe = d_panels[i];
            if (pe.railBtn) {
                connect(pe.railBtn.data(), &QToolButton::clicked, this, [this, i](bool checked) {
                    if (d_syncing || !d_app)
                        return;
                    if (!d_panels[i].dock) {
                        if (i == PanelConsole && d_app->actionOpenPythonConsole)
                            d_app->actionOpenPythonConsole->trigger();
                        syncDockStates();
                        return;
                    }
                    if (checked)
                        openPanel(static_cast<PanelIndex>(i));
                    else
                        hidePanel(static_cast<PanelIndex>(i));
                });
            }
            if (pe.dock) {
                connect(pe.dock.data(), &QDockWidget::visibilityChanged, this,
                        [this, i](bool visible) { onDockVisibilityChanged(i, visible); });
                connect(pe.dock.data(), &QDockWidget::windowTitleChanged, this,
                        [this, i](const QString &) { updateTitleBarTexts(i); });
            }
        }
    }

    retranslateUi();
    syncDockStates();
}

OriginStyleSideRail::~OriginStyleSideRail()
{
    d_active = false;
    if (QObject *p = parent())
        p->removeEventFilter(this);
    if (qApp) {
        qApp->removeEventFilter(this);
        disconnect(qApp, &QApplication::focusChanged, this,
                   &OriginStyleSideRail::onFocusChanged);
    }
    d_app_filter_installed = false;
}

void OriginStyleSideRail::retranslateUi()
{
    setWindowTitle(tr("Side Rail"));
    setAccessibleName(tr("Left Side Rail"));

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
        d_btn_console->setText(tr("Command Window"));
        d_btn_console->setAccessibleName(tr("Command Window"));
        d_btn_console->setToolTip(tr("Toggle Command Window (Alt+3)"));
        d_btn_console->updateGeometry();
    }
    for (int i = 0; i < PanelCount; ++i)
        updateTitleBarTexts(i);
}

void OriginStyleSideRail::syncDockStates()
{
    if (!d_app || d_syncing)
        return;
    d_syncing = true;
    for (int i = 0; i < PanelCount; ++i) {
        const PanelEntry &pe = d_panels[i];
        if (!pe.railBtn)
            continue;
        QSignalBlocker b(pe.railBtn.data());
        pe.railBtn->setChecked(pe.dock ? pe.dock->isVisible() : false);
    }
    d_syncing = false;
}

bool OriginStyleSideRail::isPanelPinned(PanelIndex idx) const
{
    if (idx < 0 || idx >= PanelCount)
        return false;
    return d_panels[idx].pinned;
}

bool OriginStyleSideRail::isPanelOverlayOpen(PanelIndex idx) const
{
    if (idx < 0 || idx >= PanelCount)
        return false;
    const PanelEntry &pe = d_panels[idx];
    return pe.overlayOpen && !pe.pinned && pe.dock && pe.dock->isVisible();
}

void OriginStyleSideRail::ensureTitleBar(int idx)
{
    if (idx < 0 || idx >= PanelCount || !d_app)
        return;
    PanelEntry &pe = d_panels[idx];
    if (!pe.dock)
        return;
    if (pe.titleBar) {
        updateTitleBarTexts(idx);
        return;
    }

    QWidget *hdr = new QWidget(pe.dock.data());
    const QString hdrObjName = QStringLiteral("OriginPanelTitleBar_%1").arg(pe.dock->objectName());
    hdr->setObjectName(hdrObjName);
    hdr->setFixedHeight(30);
    hdr->setStyleSheet(
            QStringLiteral("QWidget#%1 { background: #E9EEF5; border-bottom: 1px solid #CBD5E1; }"
                           "QWidget#%1 QLabel { color: #0F172A; font-weight: 600; font-size: 11.5pt; }")
                    .arg(hdrObjName));

    auto *lay = new QHBoxLayout(hdr);
    lay->setContentsMargins(8, 2, 4, 2);
    lay->setSpacing(4);

    QLabel *lbl = new QLabel(pe.dock->windowTitle(), hdr);
    lbl->setObjectName(QStringLiteral("OriginPanelTitle_%1").arg(pe.dock->objectName()));
    lbl->setMinimumWidth(0);
    lay->addWidget(lbl, 1);

    QToolButton *pinBtn = new QToolButton(hdr);
    pinBtn->setObjectName(QStringLiteral("OriginPanelPin_%1").arg(pe.dock->objectName()));
    pinBtn->setCheckable(true);
    pinBtn->setChecked(pe.pinned);
    pinBtn->setAutoRaise(true);
    pinBtn->setFixedSize(24, 24);
    pinBtn->setFocusPolicy(Qt::NoFocus);
    pinBtn->setIcon(IconLoader::duotoneIcon(QStringLiteral("lock"), 18));
    pinBtn->setIconSize(QSize(18, 18));
    connect(pinBtn, &QToolButton::toggled, this, [this, idx](bool checked) {
        setPanelPinned(static_cast<PanelIndex>(idx), checked);
    });
    lay->addWidget(pinBtn);

    QToolButton *closeBtn = new QToolButton(hdr);
    closeBtn->setObjectName(QStringLiteral("OriginPanelClose_%1").arg(pe.dock->objectName()));
    closeBtn->setAutoRaise(true);
    closeBtn->setFixedSize(24, 24);
    closeBtn->setFocusPolicy(Qt::NoFocus);
    closeBtn->setIconSize(QSize(18, 18));
    if (style())
        closeBtn->setIcon(style()->standardIcon(QStyle::SP_TitleBarCloseButton));
    connect(closeBtn, &QToolButton::clicked, this,
            [this, idx]() { hidePanel(static_cast<PanelIndex>(idx)); });
    lay->addWidget(closeBtn);

    pe.titleBar = hdr;
    pe.titleLabel = lbl;
    pe.pinBtn = pinBtn;
    pe.closeBtn = closeBtn;
    pe.dock->setTitleBarWidget(hdr);
    updateTitleBarTexts(idx);
}

void OriginStyleSideRail::removeTitleBars()
{
    for (int i = 0; i < PanelCount; ++i) {
        PanelEntry &pe = d_panels[i];
        if (!pe.dock)
            continue;
        if (pe.titleBar) {
            QWidget *oldBar = pe.titleBar.data();
            pe.dock->setTitleBarWidget(nullptr);
            pe.titleBar.clear();
            pe.titleLabel.clear();
            pe.pinBtn.clear();
            pe.closeBtn.clear();
            oldBar->hide();
            oldBar->deleteLater();
        }
    }
}

void OriginStyleSideRail::updateTitleBarTexts(int idx)
{
    if (idx < 0 || idx >= PanelCount)
        return;
    const PanelEntry &pe = d_panels[idx];
    if (pe.titleLabel && pe.dock)
        pe.titleLabel->setText(pe.dock->windowTitle());
    if (pe.pinBtn) {
        const QString tip = pe.pinned ? tr("Unpin Panel (Auto-Hide)")
                                      : tr("Pin Panel as Dock");
        pe.pinBtn->setToolTip(tip);
        pe.pinBtn->setAccessibleName(tip);
        QSignalBlocker b(pe.pinBtn);
        pe.pinBtn->setChecked(pe.pinned);
    }
    if (pe.closeBtn) {
        pe.closeBtn->setToolTip(tr("Close Panel"));
        pe.closeBtn->setAccessibleName(tr("Close Panel"));
    }
}

void OriginStyleSideRail::positionOverlayDock(int idx)
{
    if (idx < 0 || idx >= PanelCount || !d_app)
        return;
    PanelEntry &pe = d_panels[idx];
    if (!pe.dock)
        return;

    QWidget *cw = d_app->centralWidget();
    const QRect centralRect = cw ? cw->geometry() : d_app->rect();
    const QRect railRect = geometry();
    const Qt::ToolBarArea tbArea = d_app->toolBarArea(this);

    const int availW = qMax(240, d_app->width() - railRect.width() - 48);
    const int w = qBound(240, pe.overlayWidth, availW);
    const int topY = centralRect.top();
    const int h = qMax(200, centralRect.height());

    int x = railRect.right() + 1;
    if (tbArea == Qt::RightToolBarArea)
        x = qMax(8, railRect.left() - w);
    else if (tbArea == Qt::TopToolBarArea || tbArea == Qt::BottomToolBarArea)
        x = centralRect.left();

    pe.dock->setGeometry(x, topY, w, h);
    pe.dock->raise();
}

void OriginStyleSideRail::focusPanelDefaultWidget(int idx)
{
    if (!d_app)
        return;
    if (idx == PanelExplorer) {
        if (d_app->d_explorer_search)
            d_app->d_explorer_search->setFocus(Qt::ShortcutFocusReason);
        else
            d_app->lv.setFocus(Qt::ShortcutFocusReason);
    } else if (idx == PanelLog) {
        if (d_app->results)
            d_app->results->setFocus(Qt::ShortcutFocusReason);
    } else if (idx == PanelConsole) {
        d_app->focusCommandWindowInput();
    }
}

void OriginStyleSideRail::openPanel(PanelIndex idx)
{
    if (idx < 0 || idx >= PanelCount || !d_app)
        return;
    PanelEntry &pe = d_panels[idx];
    if (!pe.dock)
        return;

    const bool prevHandling = d_handling_panel_vis;
    d_handling_panel_vis = true;

    if (d_active)
        ensureTitleBar(idx);

    if (d_active && !pe.pinned) {
        for (int j = 0; j < PanelCount; ++j) {
            if (j != idx && !d_panels[j].pinned && d_panels[j].dock && d_panels[j].dock->isVisible()) {
                d_panels[j].overlayOpen = false;
                d_panels[j].dock->hide();
            }
        }
        if (d_app->dockWidgetArea(pe.dock.data()) != Qt::NoDockWidgetArea)
            d_app->removeDockWidget(pe.dock.data());
        if (pe.dock->parentWidget() != d_app)
            pe.dock->setParent(d_app);
        pe.dock->setFloating(false);
        pe.dock->setAttribute(Qt::WA_StyledBackground, true);
        pe.dock->setAutoFillBackground(true);
        QPalette overlayPal = pe.dock->palette();
        overlayPal.setColor(QPalette::Window, QColor(0xF0, 0xF2, 0xF5));
        pe.dock->setPalette(overlayPal);
        if (QWidget *inner = pe.dock->widget()) {
            inner->setAutoFillBackground(true);
            QPalette innerPal = inner->palette();
            innerPal.setColor(QPalette::Window, QColor(0xF0, 0xF2, 0xF5));
            inner->setPalette(innerPal);
        }
        pe.overlayOpen = true;
        positionOverlayDock(idx);
        pe.dock->show();
        pe.dock->raise();
    } else {
        pe.overlayOpen = false;
        if (d_app->dockWidgetArea(pe.dock.data()) == Qt::NoDockWidgetArea)
            d_app->addDockWidget(pe.pinnedArea, pe.dock.data());
        pe.dock->setFloating(false);
        pe.dock->setVisible(true);
        pe.dock->raise();
        if (d_active) {
            QPointer<ApplicationWindow> appGuard(d_app);
            QTimer::singleShot(0, d_app, [appGuard]() {
                if (appGuard)
                    appGuard->clampMdiSubWindowsToViewport();
            });
        }
    }

    if (idx == PanelExplorer)
        d_app->updateExplorerAdaptiveLayout(false);

    focusPanelDefaultWidget(idx);
    d_handling_panel_vis = prevHandling;
    syncDockStates();
}

void OriginStyleSideRail::hidePanel(PanelIndex idx)
{
    if (idx < 0 || idx >= PanelCount || !d_app)
        return;
    PanelEntry &pe = d_panels[idx];
    if (!pe.dock)
        return;

    const bool prevHandling = d_handling_panel_vis;
    d_handling_panel_vis = true;
    pe.overlayOpen = false;
    pe.dock->hide();
    d_handling_panel_vis = prevHandling;
    syncDockStates();
}

void OriginStyleSideRail::hideUnpinnedOverlays()
{
    if (!d_active)
        return;
    for (int i = 0; i < PanelCount; ++i) {
        if (!d_panels[i].pinned && d_panels[i].overlayOpen && d_panels[i].dock
            && d_panels[i].dock->isVisible()) {
            hidePanel(static_cast<PanelIndex>(i));
        }
    }
}

void OriginStyleSideRail::setPanelPinned(PanelIndex idx, bool pinned)
{
    if (idx < 0 || idx >= PanelCount || !d_app)
        return;
    PanelEntry &pe = d_panels[idx];
    if (!pe.dock || pe.pinned == pinned)
        return;

    const bool prevHandling = d_handling_panel_vis;
    d_handling_panel_vis = true;
    pe.pinned = pinned;
    updateTitleBarTexts(idx);

    if (!d_active) {
        d_handling_panel_vis = prevHandling;
        return;
    }

    if (pinned) {
        pe.overlayOpen = false;
        const bool wasVisible = pe.dock->isVisible();
        pe.dock->setFloating(false);
        pe.dock->setPalette(QPalette());
        if (QWidget *inner = pe.dock->widget())
            inner->setPalette(QPalette());
        d_app->addDockWidget(pe.pinnedArea, pe.dock.data());
        if (pe.pinnedArea == Qt::LeftDockWidgetArea || pe.pinnedArea == Qt::RightDockWidgetArea)
            d_app->resizeDocks({ pe.dock.data() }, { pe.overlayWidth }, Qt::Horizontal);
        else
            d_app->resizeDocks({ pe.dock.data() }, { 220 }, Qt::Vertical);
        pe.dock->setVisible(true);
        pe.dock->raise();
        if (idx == PanelExplorer)
            d_app->updateExplorerAdaptiveLayout(false);
        if (wasVisible || pe.dock->isVisible()) {
            QPointer<ApplicationWindow> appGuard(d_app);
            QTimer::singleShot(0, d_app, [appGuard]() {
                if (appGuard)
                    appGuard->clampMdiSubWindowsToViewport();
            });
        }
    } else {
        const bool wasVisible = pe.dock->isVisible();
        d_app->removeDockWidget(pe.dock.data());
        if (pe.dock->parentWidget() != d_app)
            pe.dock->setParent(d_app);
        pe.dock->setFloating(false);
        pe.dock->setAttribute(Qt::WA_StyledBackground, true);
        pe.dock->setAutoFillBackground(true);
        QPalette overlayPal = pe.dock->palette();
        overlayPal.setColor(QPalette::Window, QColor(0xF0, 0xF2, 0xF5));
        pe.dock->setPalette(overlayPal);
        if (QWidget *inner = pe.dock->widget()) {
            inner->setAutoFillBackground(true);
            QPalette innerPal = inner->palette();
            innerPal.setColor(QPalette::Window, QColor(0xF0, 0xF2, 0xF5));
            inner->setPalette(innerPal);
        }
        if (wasVisible) {
            pe.overlayOpen = true;
            positionOverlayDock(idx);
            pe.dock->show();
            pe.dock->raise();
            if (idx == PanelExplorer)
                d_app->updateExplorerAdaptiveLayout(false);
        } else {
            pe.overlayOpen = false;
            pe.dock->hide();
        }
    }

    d_handling_panel_vis = prevHandling;
    syncDockStates();
}

void OriginStyleSideRail::onDockVisibilityChanged(int idx, bool visible)
{
    if (idx < 0 || idx >= PanelCount || !d_app)
        return;
    PanelEntry &pe = d_panels[idx];
    if (d_handling_panel_vis) {
        syncDockStates();
        return;
    }
    if (d_active && !pe.pinned) {
        if (visible) {
            openPanel(static_cast<PanelIndex>(idx));
            return;
        }
        pe.overlayOpen = false;
    } else if (d_active && pe.pinned && visible) {
        QPointer<ApplicationWindow> appGuard(d_app);
        QTimer::singleShot(0, d_app, [appGuard]() {
            if (appGuard)
                appGuard->clampMdiSubWindowsToViewport();
        });
    }
    syncDockStates();
}

bool OriginStyleSideRail::isWidgetInsidePanelOrPopup(int idx, QWidget *w) const
{
    if (!w || idx < 0 || idx >= PanelCount)
        return false;
    const PanelEntry &pe = d_panels[idx];
    if (pe.dock && (w == pe.dock || pe.dock->isAncestorOf(w)))
        return true;
    if (w == this || this->isAncestorOf(w))
        return true;
    if (QWidget *pop = QApplication::activePopupWidget()) {
        if (w == pop || pop->isAncestorOf(w))
            return true;
    }
    if (QWidget *mod = QApplication::activeModalWidget()) {
        if (w == mod || mod->isAncestorOf(w))
            return true;
    }
    return false;
}

void OriginStyleSideRail::onFocusChanged(QWidget *old, QWidget *now)
{
    Q_UNUSED(old);
    if (!d_active || !d_app || !now || d_handling_panel_vis)
        return;
    if (QApplication::activePopupWidget() || QApplication::activeModalWidget())
        return;
    for (int i = 0; i < PanelCount; ++i) {
        const PanelEntry &pe = d_panels[i];
        if (!pe.pinned && pe.overlayOpen && pe.dock && pe.dock->isVisible()) {
            if (!isWidgetInsidePanelOrPopup(i, now))
                hidePanel(static_cast<PanelIndex>(i));
        }
    }
}

bool OriginStyleSideRail::eventFilter(QObject *watched, QEvent *event)
{
    if (!d_active || !d_app || !event)
        return QToolBar::eventFilter(watched, event);

    if (watched == d_app && event->type() == QEvent::Resize) {
        for (int i = 0; i < PanelCount; ++i) {
            if (isPanelOverlayOpen(static_cast<PanelIndex>(i)))
                positionOverlayDock(i);
        }
        return false;
    }

    if (event->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (ke->key() == Qt::Key_Escape && ke->modifiers() == Qt::NoModifier) {
            QWidget *w = qobject_cast<QWidget *>(watched);
            for (int i = 0; i < PanelCount; ++i) {
                const PanelEntry &pe = d_panels[i];
                if (!pe.pinned && pe.overlayOpen && pe.dock && pe.dock->isVisible() && w
                    && (w == pe.dock || pe.dock->isAncestorOf(w))) {
                    hidePanel(static_cast<PanelIndex>(i));
                    if (MyWidget *aw = d_app->activeWindow())
                        aw->setFocus();
                    return true;
                }
            }
        }
    }

    if (event->type() == QEvent::MouseButtonPress) {
        if (QApplication::activePopupWidget() || QApplication::activeModalWidget())
            return false;
        QWidget *w = qobject_cast<QWidget *>(watched);
        if (w && (w == d_app || d_app->isAncestorOf(w))) {
            for (int i = 0; i < PanelCount; ++i) {
                const PanelEntry &pe = d_panels[i];
                if (!pe.pinned && pe.overlayOpen && pe.dock && pe.dock->isVisible()
                    && !isWidgetInsidePanelOrPopup(i, w)) {
                    QPointer<OriginStyleSideRail> self(this);
                    QTimer::singleShot(0, this, [self, i]() {
                        if (self && self->d_active && !self->d_panels[i].pinned
                            && self->d_panels[i].overlayOpen) {
                            self->hidePanel(static_cast<PanelIndex>(i));
                        }
                    });
                }
            }
        }
    }

    return QToolBar::eventFilter(watched, event);
}

void OriginStyleSideRail::setRailActive(bool active)
{
    // Alt+1 and Alt+2 are owned by ApplicationWindow::actionShowExplorer / actionShowLog
    // when OriginPro mode is active, avoiding Qt ambiguous-shortcut overloads.
    if (d_btn_explorer)
        d_btn_explorer->setShortcut(QKeySequence());
    if (d_btn_log)
        d_btn_log->setShortcut(QKeySequence());
    if (d_btn_console)
        d_btn_console->setShortcut(QKeySequence());

    d_active = active;
    if (!d_app)
        return;

    const bool prevHandling = d_handling_panel_vis;
    d_handling_panel_vis = true;

    if (active) {
        if (!d_app_filter_installed && qApp) {
            qApp->installEventFilter(this);
            d_app->installEventFilter(this);
            connect(qApp, &QApplication::focusChanged, this,
                    &OriginStyleSideRail::onFocusChanged, Qt::UniqueConnection);
            d_app_filter_installed = true;
        }
        for (int i = 0; i < PanelCount; ++i) {
            PanelEntry &pe = d_panels[i];
            if (!pe.dock)
                continue;
            ensureTitleBar(i);
            const bool dockedAndShown = pe.dock->isVisible()
                    && (d_app->dockWidgetArea(pe.dock.data()) != Qt::NoDockWidgetArea);
            if (dockedAndShown) {
                pe.pinned = true;
                pe.overlayOpen = false;
            } else {
                pe.pinned = false;
                pe.overlayOpen = false;
                if (d_app->dockWidgetArea(pe.dock.data()) != Qt::NoDockWidgetArea)
                    d_app->removeDockWidget(pe.dock.data());
                if (pe.dock->parentWidget() != d_app)
                    pe.dock->setParent(d_app);
                pe.dock->setFloating(false);
                pe.dock->hide();
            }
            updateTitleBarTexts(i);
        }
    } else {
        if (d_app)
            d_app->removeEventFilter(this);
        if (qApp) {
            qApp->removeEventFilter(this);
            disconnect(qApp, &QApplication::focusChanged, this,
                       &OriginStyleSideRail::onFocusChanged);
        }
        d_app_filter_installed = false;
        removeTitleBars();
        for (int i = 0; i < PanelCount; ++i) {
            PanelEntry &pe = d_panels[i];
            if (!pe.dock)
                continue;
            const bool wasVisible = pe.dock->isVisible();
            pe.overlayOpen = false;
            pe.pinned = false;
            pe.dock->setPalette(QPalette());
            if (QWidget *inner = pe.dock->widget())
                inner->setPalette(QPalette());
            if (d_app->dockWidgetArea(pe.dock.data()) == Qt::NoDockWidgetArea)
                d_app->addDockWidget(pe.pinnedArea, pe.dock.data());
            pe.dock->setVisible(wasVisible);
        }
    }

    d_handling_panel_vis = prevHandling;
    syncDockStates();
}

void OriginStyleSideRail::changeEvent(QEvent *event)
{
    if (event && event->type() == QEvent::LanguageChange)
        retranslateUi();
    QToolBar::changeEvent(event);
}
