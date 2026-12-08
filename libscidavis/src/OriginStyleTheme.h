/***************************************************************************
    File                 : OriginStyleTheme.h
    Project              : ToriGraph / SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2026 ToriGraph Project
    Description          : OriginPro 2021-compatible classic Qt chrome stylesheet
                           and theme switching helpers
 ***************************************************************************/

/***************************************************************************
 *                                                                         *
 *  This program is free software; you can redistribute it and/or modify   *
 *  it under the terms of the GNU General Public License as published by   *
 *  the Free Software Foundation; either version 2 of the License, or      *
 *  (at your option) any later version.                                    *
 *                                                                         *
 *  This program is distributed in the hope that it will be useful,        *
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of         *
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the          *
 *  GNU General Public License for more details.                           *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program; if not, write to the Free Software           *
 *   Foundation, Inc., 51 Franklin Street, Fifth Floor,                    *
 *   Boston, MA  02110-1301  USA                                           *
 *                                                                         *
 ***************************************************************************/

#ifndef ORIGINSTYLETHEME_H
#define ORIGINSTYLETHEME_H

#include <QString>

class QApplication;
class QMainWindow;

class OriginStyleTheme
{
public:
    static QString originStyleSheet();
    static void applyOriginTheme(QApplication *app, QMainWindow *mainWindow);
    static void restoreModernTheme(QApplication *app, QMainWindow *mainWindow);

private:
    OriginStyleTheme() = default;
};

#endif // ORIGINSTYLETHEME_H
