/***************************************************************************
    File                 : SmoothCurveDialog.h
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Smoothing options dialog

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
#ifndef SMOOTHDIALOG_H
#define SMOOTHDIALOG_H

#include <QDialog>

class QPushButton;
class QComboBox;
class QSpinBox;
class QDoubleSpinBox;
class QLabel;
class Graph;
class Table;
class ColorButton;
class XFunctionDialogFrame;

//! Smoothing options dialog
class SmoothCurveDialog : public QDialog
{
    Q_OBJECT

public:
    SmoothCurveDialog(int method, QWidget *parent = 0, Qt::WindowFlags fl = Qt::Widget);
    ~SmoothCurveDialog() {};

    void applySettings(const QVariantMap &s);
    QVariantMap currentSettings() const;

    QPushButton *btnSmooth = nullptr;
    QPushButton *buttonCancel = nullptr;
    QComboBox *boxName = nullptr;
    QComboBox *boxMethod = nullptr;
    QSpinBox *boxPointsLeft = nullptr, *boxPointsRight = nullptr, *boxOrder = nullptr;
    QDoubleSpinBox *boxLowessSpan = nullptr, *boxWhittakerLambda = nullptr;
    ColorButton *btnColor = nullptr;

public slots:
    void setGraph(Graph *g);
    void setSourceTable(Table *t);
    void smooth();
    void accept() override;
    void activateCurve(const QString &curveName);
    void updateMethodControls(int methodIndex);

private:
    Graph *graph = nullptr;
    Table *d_src_table = nullptr;
    XFunctionDialogFrame *d_frame = nullptr;
    int smooth_method;
    QLabel *lblOrder = nullptr;
    QLabel *lblPointsLeft = nullptr;
    QLabel *lblPointsRight = nullptr;
    QLabel *lblLowessSpan = nullptr;
    QLabel *lblWhittakerLambda = nullptr;
};

#endif
