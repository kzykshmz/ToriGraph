/***************************************************************************
    File                 : FirstRunGuide.h
    Description          : First-run guide for graphs (GUI improvement item 11). The first time
                           the user opens a graph, a small closable card near the canvas lists
                           the operations that work right there (double-click to edit, drag to
                           move / resize, Ctrl+Wheel to zoom, right-click for color and line
                           width). Not modal. "Don't show again" is stored in the settings.
                           Never shown in automated tests, OLE embedding, headless/batch runs or
                           while the Python SDK / RPC is driving the window. Help menu shows it
                           again on demand.
 ***************************************************************************/
#ifndef TORIGRAPH_FIRST_RUN_GUIDE_H
#define TORIGRAPH_FIRST_RUN_GUIDE_H

#include <QFrame>
#include <QPointer>
#include <QString>

class ApplicationWindow;
class MultiLayer;
class QCheckBox;
class QLabel;
class QPushButton;
class QScrollArea;

namespace ToriFirstRunGuide {

bool isDismissed();
void setDismissed(bool dismissed);

//! Why the guide would not appear automatically on \a ml now (empty = it would)
QString autoShowBlocker(ApplicationWindow *app, MultiLayer *ml);

//! A graph window became active: show the guide once (first time, after a short delay)
void graphActivated(ApplicationWindow *app, MultiLayer *ml);

//! Show the card on \a ml now (Help menu, also when dismissed); returns the card
QWidget *showOn(MultiLayer *ml);
//! The card currently shown on \a ml, or nullptr
QWidget *cardOn(MultiLayer *ml);

bool shownThisSession();
//! Tests: forget that the guide was shown in this process
void resetSessionState();

} // namespace ToriFirstRunGuide

class FirstRunGuideCard : public QFrame
{
    Q_OBJECT

public:
    explicit FirstRunGuideCard(MultiLayer *graph);

    //! Close the card; with "Don't show again" checked the choice is stored
    void closeCard();
    QCheckBox *dontShowAgainBox() const { return d_dont_show; }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void changeEvent(QEvent *e) override;

private:
    void retranslateUi();
    void reposition();

    QPointer<MultiLayer> d_graph;
    QLabel *d_title = nullptr;
    QLabel *d_body = nullptr;
    QScrollArea *d_body_area = nullptr;
    QCheckBox *d_dont_show = nullptr;
    QPushButton *d_btn_shortcuts = nullptr;
    QPushButton *d_btn_close = nullptr;
};

#endif // TORIGRAPH_FIRST_RUN_GUIDE_H
