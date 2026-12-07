/***************************************************************************
    File                 : ColorHistory.h
    Project              : ToriGraph
    Description          : Recently used colours and the shared colour chooser
 ***************************************************************************/

/***************************************************************************
 *                                                                         *
 *  This program is free software; you can redistribute it and/or modify   *
 *  it under the terms of the GNU General Public License as published by   *
 *  the Free Software Foundation; either version 2 of the License, or      *
 *  (at your option) any later version.                                    *
 *                                                                         *
 ***************************************************************************/
#ifndef COLORHISTORY_H
#define COLORHISTORY_H

#include <QColor>
#include <QList>
#include <QObject>
#include <QString>

class QWidget;

//! Colours the user picked recently, kept across sessions (QSettings, newest first).
//! Every colour entry point (dialog colour buttons, mini toolbar, inspector) records the colour
//! it applies with add() and can offer recent() as a "Recent colors" row.
namespace ColorHistory {
//! Most colours kept.
constexpr int kMaxColors = 10;
//! Puts \a c first (an earlier entry of the same colour moves up) and saves the list.
void add(const QColor &c);
//! The recent colours, newest first (at most \a max).
QList<QColor> recent(int max = kMaxColors);
//! Forgets every recent colour.
void clear();
//! Origin's default colour list (Black, Red, Green, Blue, Cyan, Magenta, Yellow, Dark Yellow,
//! Navy, Purple, Wine, Olive, Dark Cyan, Royal, Orange, Violet, Pink, White, LT Gray, Gray,
//! LT Yellow, LT Cyan, LT Magenta, Dark Gray).
QList<QColor> originDefaultColors();
} // namespace ColorHistory

//! The colour chooser of ToriGraph: Origin's default colours, the recent colours and
//! "More Colors..." (QColorDialog), in a popup below \a anchor.
class ColorPickerPopup : public QObject
{
    Q_OBJECT
public:
    //! Shows the chooser and returns the colour picked (invalid if none). A colour picked is
    //! recorded in ColorHistory. Returns an invalid colour without showing anything in a
    //! non-interactive run.
    static QColor pick(QWidget *anchor, const QColor &initial, const QString &title = QString(),
                       bool allowAlpha = true);
};

#endif
