/***************************************************************************
    File                 : InterpolationDialog.h
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Interpolation options dialog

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
#ifndef INTERPOLATIONDIALOG_H
#define INTERPOLATIONDIALOG_H

#include <QDialog>

class QPushButton;
class QLineEdit;
class QComboBox;
class QSpinBox;
class Graph;
class Table;
class ColorButton;
class XFunctionDialogFrame;

//! Interpolation options dialog
class InterpolationDialog : public QDialog
{
    Q_OBJECT

public:
    InterpolationDialog(QWidget *parent = 0, Qt::WindowFlags fl = Qt::Widget);
    ~InterpolationDialog() {};

    void applySettings(const QVariantMap &s);
    QVariantMap currentSettings() const;

    QPushButton *buttonFit = nullptr;
    QPushButton *buttonCancel = nullptr;
    QComboBox *boxName = nullptr;
    QComboBox *boxMethod = nullptr;
    QSpinBox *boxPoints = nullptr;
    QLineEdit *boxStart = nullptr;
    QLineEdit *boxEnd = nullptr;
    ColorButton *btnColor = nullptr;

public slots:
    void activateCurve(const QString &curveName);
    void setGraph(Graph *g);
    void setSourceTable(Table *t);
    void interpolate();
    void accept() override;
    void changeDataRange();

private:
    Graph *graph = nullptr;
    Table *d_src_table = nullptr;
    XFunctionDialogFrame *d_frame = nullptr;
};

#endif
