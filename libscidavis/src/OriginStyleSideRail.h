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
class QEvent;
class QToolButton;

class OriginStyleSideRail : public QToolBar
{
    Q_OBJECT

public:
    explicit OriginStyleSideRail(ApplicationWindow *app, QWidget *parent = nullptr);
    ~OriginStyleSideRail() override;

    void retranslateUi();
    void syncDockStates();
    void setRailActive(bool active);

protected:
    void changeEvent(QEvent *event) override;

private:
    QPointer<ApplicationWindow> d_app;
    QToolButton *d_btn_explorer = nullptr;
    QToolButton *d_btn_log = nullptr;
    QToolButton *d_btn_console = nullptr;
    bool d_syncing = false;
};

#endif // ORIGIN_STYLE_SIDE_RAIL_H
