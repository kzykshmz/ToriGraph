/***************************************************************************
    File                 : ExpDecayDialog.h
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Fit exponential decay dialog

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
#ifndef EXPDECAYDIALOG_H
#define EXPDECAYDIALOG_H

#include <QDialog>
#include <QLineEdit>
#include <QMap>
#include <QPointer>

class QPushButton;
class QLineEdit;
class QComboBox;
class QLabel;
class Graph;
class Legend;
class ColorButton;
class Fit;

//! Fit exponential decay dialog
class ExpDecayDialog : public QDialog
{
    Q_OBJECT

public:
    ExpDecayDialog(int type, QWidget *parent = 0, Qt::WindowFlags fl = Qt::Widget);
    ~ExpDecayDialog() {};

public slots:
    void fit();
    void setGraph(Graph *g);

private slots:
    void activateCurve(const QString &curveName);
    void changeDataRange();

signals:
    void options(const QString &, double, double, double, double, int);
    void options(const QString &, double, double, double, int);
    void options3(const QString &, double, double, double, double, double, int);

private:
    void closeEvent(QCloseEvent *);
    //! Puts a start value taken from the data into a field; see edited().
    void fill(QLineEdit *box, const QString &text);
    //! The user (or an earlier fit) has put another start value into the field.
    bool edited(QLineEdit *box) const { return box->text() != d_filled.value(box); }

    Fit *fitter;
    QPointer<Graph> graph;
    QMap<QLineEdit *, QString> d_filled;
    int slopes;

    QPushButton *buttonFit;
    QPushButton *buttonCancel;
    QComboBox *boxName;
    QLineEdit *boxAmplitude;
    QLineEdit *boxFirst;
    QLineEdit *boxSecond;
    QLineEdit *boxThird;
    QLineEdit *boxStart;
    QLineEdit *boxYOffset;
    QLabel *thirdLabel, *dampingLabel;
    QPointer<Graph> d_result_box_graph;
    int d_result_box_key = -1;
    QPoint d_result_box_origin;
    bool d_has_result_box = false;
    ColorButton *btnColor;
};

#endif
