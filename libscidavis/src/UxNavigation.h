/***************************************************************************
    File                 : UxNavigation.h
    Description          : Beginner navigation helpers: bundled F1 guide, dialogs that fit
                           small screens (1366x768 at 150 %), shared translations
 ***************************************************************************/
#ifndef TORIGRAPH_UX_NAVIGATION_H
#define TORIGRAPH_UX_NAVIGATION_H

#include <QPoint>
#include <QRect>
#include <QSize>
#include <QString>

class QDialog;
class QMenu;
class QWidget;
class Graph;
class MultiLayer;
class Table;

namespace ToriUx {

enum class PopupAnchorSide {
    Nearest = 0,
    Above,
    Below,
    Left,
    Right
};

//! Register the Japanese strings used by the navigation / menu / status features (idempotent).
void registerUxTranslations();

//! Absolute path of the bundled quick guide (manual/index.en.html for EN with fallback to
//! manual/index.html), or empty when not installed.
QString quickGuideFilePath(const QString &language = QString());

//! Dismiss any floating "Plot this data" bar attached to \a table.
void dismissPlotThisDataBar(Table *table);

//! Keep a top-level window inside the available screen area.
/**
 * The window's minimum size and current size are capped to the available area (minus an
 * allowance for the title bar and frame). When the layout itself cannot shrink that far, the
 * content is moved into a QScrollArea, keeping a trailing OK/Cancel row outside so that the
 * buttons stay visible. Returns true when the content was wrapped.
 * \param available screen area to fit into; the window's screen when invalid (used by tests).
 */
bool fitWindowToAvailableScreen(QWidget *window, const QRect &available = QRect());

//! Install the application-wide filter that passes every dialog through
//! fitWindowToAvailableScreen() when it is polished and shown.
void installDialogScreenFit();

//! Available bounds for in-window popups (mini-toolbar), excluding docked side panels.
QRect workspacePopupBounds(QWidget *refWidget, const QPoint &anchorGlobal = QPoint(),
                           bool clampToAppWindow = true);

//! Global rect of \a g's plot canvas (invalid when unavailable/hidden).
QRect graphCanvasRectGlobal(Graph *g);

//! Global rect of \a g's full plot widget including axes and titles.
QRect graphPlotRectGlobal(Graph *g);

//! Compute a popup/menu/dialog top-left position inside \a boundsGlobal that minimizes overlap
//! with \a primaryAvoidGlobal (hard priority) and \a secondaryAvoidGlobal / \a extraAvoidGlobal.
QPoint placeRectOutsideAvoid(const QSize &popupSize, const QPoint &anchorGlobal,
                              const QRect &primaryAvoidGlobal,
                              const QRect &secondaryAvoidGlobal,
                              const QRect &boundsGlobal,
                              PopupAnchorSide preferredSide = PopupAnchorSide::Nearest,
                              const QRect &extraAvoidGlobal = QRect(), int gap = 8);

//! Compute a non-overlapping global menu position for graph context menus.
QPoint menuPosOutsideGraph(QMenu *menu, const QPoint &clickGlobal, Graph *g,
                           MultiLayer *ml = nullptr,
                           const QRect &anchorBtnRectGlobal = QRect());

//! Position a graph-editing dialog beside the active MultiLayer whenever screen space allows.
bool positionDialogBesideGraph(QDialog *dlg, MultiLayer *ml,
                               QWidget *fallbackOwner = nullptr);

} // namespace ToriUx

#endif
