/***************************************************************************
    File                 : OriginStyleSideRail.h
    Project              : ToriGraph
    Description          : OriginPro 2021-style vertical left dock side rail
                           (Project Explorer, Results Log, Python Console)
 ***************************************************************************/
#ifndef ORIGIN_STYLE_SIDE_RAIL_H
#define ORIGIN_STYLE_SIDE_RAIL_H

#include <QPointer>
#include <QToolBar>

class ApplicationWindow;
class QDockWidget;
class QEvent;
class QLabel;
class QToolButton;
class QWidget;

class OriginStyleSideRail : public QToolBar
{
    Q_OBJECT

public:
    enum PanelIndex {
        PanelExplorer = 0,
        PanelLog = 1,
        PanelConsole = 2,
        PanelCount = 3
    };

    explicit OriginStyleSideRail(ApplicationWindow *app, QWidget *parent = nullptr);
    ~OriginStyleSideRail() override;

    void retranslateUi();
    void syncDockStates();
    void setRailActive(bool active);

    bool isPanelPinned(PanelIndex idx) const;
    void setPanelPinned(PanelIndex idx, bool pinned);
    bool isPanelOverlayOpen(PanelIndex idx) const;
    void openPanel(PanelIndex idx);
    void hidePanel(PanelIndex idx);
    void hideUnpinnedOverlays();

protected:
    void changeEvent(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct PanelEntry {
        QDockWidget *dock = nullptr;
        QToolButton *railBtn = nullptr;
        Qt::DockWidgetArea pinnedArea = Qt::LeftDockWidgetArea;
        int overlayWidth = 280;
        bool pinned = false;
        bool overlayOpen = false;
        QPointer<QWidget> titleBar;
        QPointer<QLabel> titleLabel;
        QPointer<QToolButton> pinBtn;
        QPointer<QToolButton> closeBtn;
    };

    void ensureTitleBar(int idx);
    void removeTitleBars();
    void updateTitleBarTexts(int idx);
    void positionOverlayDock(int idx);
    void focusPanelDefaultWidget(int idx);
    void onDockVisibilityChanged(int idx, bool visible);
    void onFocusChanged(QWidget *old, QWidget *now);
    bool isWidgetInsidePanelOrPopup(int idx, QWidget *w) const;

    QPointer<ApplicationWindow> d_app;
    QToolButton *d_btn_explorer = nullptr;
    QToolButton *d_btn_log = nullptr;
    QToolButton *d_btn_console = nullptr;
    PanelEntry d_panels[PanelCount];
    bool d_syncing = false;
    bool d_active = false;
    bool d_handling_panel_vis = false;
    bool d_app_filter_installed = false;
};

#endif // ORIGIN_STYLE_SIDE_RAIL_H
