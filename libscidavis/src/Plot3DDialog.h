/***************************************************************************
    File                 : Plot3DDialog.h
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Surface plot options dialog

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
#ifndef PLOT3DDIALOG_H
#define PLOT3DDIALOG_H

#include "Graph3D.h"
#include <QCheckBox>
#include <QPointer>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QRadioButton;
class QSpinBox;
class QDoubleSpinBox;
class QTabWidget;
class QWidget;
class QStringList;
class QStackedWidget;
class QGroupBox;

using namespace Qwt3D;

//! Surface plot options dialog
class Plot3DDialog : public QDialog
{
    Q_OBJECT

public:
    Plot3DDialog(QWidget *parent = 0, Qt::WindowFlags fl = Qt::Widget);
    ~Plot3DDialog();

public slots:
    void accept();
    void reject() override; //!< Takes back what was changed at once since the last Apply
    bool updatePlot();

    QColor pickFromColor();
    QColor pickToColor();
    QColor pickMeshColor();
    QColor pickAxesColor();
    QColor pickTitleColor();
    QColor pickNumberColor();
    QColor pickBgColor();
    QColor pickLabelColor();
    QColor pickGridColor();

    void setColors(const QColor &title, const QColor &mesh, const QColor &axes, const QColor &num,
                   const QColor &label, const QColor &bg, const QColor &grid);
    void setDataColors(const QColor &minColor, const QColor &maxColor);
    void setTransparency(double t);
    void pickTitleFont();
    void setTitle(const QString &title);
    void setTitleFont(const QFont &font);

    void setResolution(int r);
    void showLegend(bool show);
    void setOrthogonal(bool on) { boxOrthogonal->setChecked(on); };

    void setAxesLabels(const QStringList &list);
    void viewAxisOptions(int axis);

    void setAxesFonts(const QFont &xf, const QFont &yf, const QFont &zf);
    QFont axisFont(int axis);
    void pickAxisLabelFont();

    void pickNumbersFont();
    void setNumbersFonts(const QFont &f) { numbersFont = f; };

    //! \a type: index of the scale type, or the one shown when it is empty.
    QStringList scaleOptions(int axis, double start, double end, const QString &majors,
                             const QString &minors, const QString &type = QString());
    void setScales(const QStringList &list);
    void viewScaleLimits(int axis);

    void setAxesTickLengths(const QStringList &list);
    void setMeshLineWidth(double lw);
    void setLabelsDistance(int dist);

    void disableAxesOptions();
    void disableMeshOptions();
    void disableLegend();
    void disableGridOptions();
    void showBarsTab(double rad);
    void showPointsTab(double rad, bool smooth);
    void showConesTab(double rad, int quality);
    void showCrossHairTab(double rad, double linewidth, bool smooth, bool boxed);

    void customWorksheetBtn(const QString &text);
    void worksheet();
    void setZoom(double zoom);
    void setScaling(double xVal, double yVal, double zVal);
    void showTitleTab();
    void showAxisTab();

    void initPointsOptionsStack();
    void changeZoom(double);
    void changeTransparency(int val);

    void showLowerGreek();
    void showUpperGreek();
    void addSymbol(const QString &letter);
    void showGeneralTab();

    void pickDataColorMap();
    void setPlot(Graph3D *plot);

signals:
    void showWorksheet();
    void updatePoints(double, bool);
    void updateBars(double);
    void updateTransparency(double);
    void updateDataColors(const QColor &, const QColor &);
    void updateColors(const QColor &, const QColor &, const QColor &, const QColor &,
                      const QColor &, const QColor &);
    void updateTitle(const QString &, const QColor &, const QFont &);
    void updateResolution(int);
    void showColorLegend(bool);
    void setOrtho(bool);
    void updateLabel(int, const QString &, const QFont &);
    void updateScale(int, const QStringList &);
    void updateTickLength(int, double, double);
    void adjustLabels(int);
    void setNumbersFont(const QFont &);
    void updateMeshLineWidth(int);
    void updateZoom(double);
    void updateScaling(double, double, double);
    void updateCones(double, int);
    void updateCross(double, double, bool, bool);
    void setDataColorMap(const QString &);

protected:
    void showEvent(QShowEvent *event) override;

private:
    void initScalesPage();
    void initAxesPage();
    void initTitlePage();
    void initColorsPage();
    void initGeneralPage();
    double scaleFactor(int axis) const;
    //! Contents of the pages whose entries are applied by OK / Apply only.
    QVariantList pageEntries(const QWidget *page) const;
    //! The user goes to another page: remember whether this one was changed.
    void pageLeft();
    //! Keep what the boxes of the axis shown say, before another axis is shown or for OK.
    void storeScaleRow();
    void storeAxisRow();
    QStringList scaleRowShown() const;
    QStringList axisRowShown() const;
    bool applyScale(int axis);
    bool applyAxis(int axis);
    void showEntryError(QWidget *page, QListWidget *list, int axis, QLineEdit *box,
                        const QString &caption, const QString &text);

    //! What this dialog changes in the plot at once
    struct PlotState
    {
        QString colorMap;
        double transparency = 1.0;
        bool legend = false, orthogonal = false;
        double meshLineWidth = 1.0;
        int resolution = 1, labelsDistance = 0;
        double zoom = 1.0;
        double scale[3] = { 1.0, 1.0, 1.0 };
    };
    PlotState d_plotState; //!< of the plot when the dialog was opened or after the last Apply
    void rememberPlot();

    QPointer<Graph3D> d_plot;
    QFont titleFont, xAxisFont, yAxisFont, zAxisFont, numbersFont;
    QStringList labels, scales, tickLengths;
    // Edits that wait for OK / Apply: the pages left with changes, and per axis on the Scale and
    // Axis pages the entries typed (kept in the lists above) with what the boxes showed.
    QWidget *d_page = nullptr;
    QVariantList d_pageBefore;
    QList<QWidget *> d_editedPages;
    int d_scaleRow = 0, d_axisRow = 0;
    QStringList d_scaleShownRow, d_axisShownRow;
    bool d_scaleEdited[3] = { false, false, false };
    bool d_axisEdited[3] = { false, false, false };
    QColor titleColor, meshColor, bgColor, axesColor, numColor, labelColor, gridColor;
    QColor fromColor, toColor; // custom data colors
    bool d_dataColorsPicked = false; // the user chose one of them after the last Apply

    QSpinBox *boxMeshLineWidth;
    QPushButton *buttonApply;
    QPushButton *buttonOk;
    QPushButton *buttonCancel, *buttonLowerGreek, *buttonUpperGreek;
    QPushButton *btnTitleColor, *btnTitleFont, *btnLabelFont, *btnGrid;
    QPushButton *btnBackground, *btnMesh, *btnAxes, *btnTitle, *btnLabels, *btnNumbers;
    QPushButton *btnNumbersFont, *btnFromColor, *btnToColor, *btnTable, *btnColorMap;
    QPushButton *buttonAxisLowerGreek, *buttonAxisUpperGreek;
    QTabWidget *generalDialog;
    QWidget *scale, *colors, *general, *axes, *title, *bars, *points;
    QLineEdit *boxTitle, *boxFrom, *boxTo, *boxLabel;
    QSpinBox *boxMajors, *boxMinors;
    QGroupBox *TicksGroupBox, *AxesColorGroupBox;
    QSpinBox *boxResolution, *boxDistance, *boxTransparency;
    QCheckBox *boxLegend, *boxSmooth, *boxBoxed, *boxCrossSmooth, *boxOrthogonal;
    QListWidget *axesList, *axesList2;
    QComboBox *boxType, *boxPointStyle;
    QLineEdit *boxMajorLength, *boxMinorLength, *boxConesRad;
    QDoubleSpinBox *boxZoom, *boxXScale, *boxYScale, *boxZScale;
    // Scale factors given to setScaling() and what the boxes showed for them (two decimals of
    // percent cannot show e.g. 1e-5); an untouched box sends its factor back unchanged.
    double d_scaleSet[3];
    double d_scaleShown[3];
    QSpinBox *boxQuality;
    QLineEdit *boxSize, *boxBarsRad, *boxCrossRad, *boxCrossLinewidth;
    QStackedWidget *optionStack;
    QWidget *dotsPage, *conesPage, *crossPage;
};

#endif
