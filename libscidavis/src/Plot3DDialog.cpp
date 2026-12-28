/***************************************************************************
    File                 : Plot3DDialog.cpp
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
#ifdef _MSC_VER
#define NOMINMAX
#endif
#include "Plot3DDialog.h"
#include "MuParserScript.h"
#include "TextDialog.h"
#include "MyParser.h"
#include "SafeModalDialog.h"
#include "SymbolDialog.h"

#include <QListWidget>
#include <QLineEdit>
#include <QLayout>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QPushButton>
#include <QLabel>
#include <QStackedWidget>
#include <QWidget>
#include <QComboBox>
#include <QWidgetList>
#include <QGroupBox>
#include <QPointer>
#include <QSignalBlocker>

#include <cmath>
#include <limits>

#include <qwt3d_color.h>

Plot3DDialog::Plot3DDialog(QWidget *parent, Qt::WindowFlags fl) : QDialog(parent, fl)
{
    setWindowTitle(tr("Surface Plot Options"));

    bars = 0;
    points = 0;
    for (int i = 0; i < 3; ++i) {
        d_scaleSet[i] = std::numeric_limits<double>::quiet_NaN();
        d_scaleShown[i] = std::numeric_limits<double>::quiet_NaN();
    }

    QHBoxLayout *hbox = new QHBoxLayout();
    hbox->addStretch();
    btnTable = new QPushButton();
    btnTable->hide();
    hbox->addWidget(btnTable);
    buttonApply = new QPushButton(tr("&Apply"));
    hbox->addWidget(buttonApply);
    buttonOk = new QPushButton(tr("&OK"));
    buttonOk->setDefault(true);
    hbox->addWidget(buttonOk);
    buttonCancel = new QPushButton(tr("&Cancel"));
    hbox->addWidget(buttonCancel);

    generalDialog = new QTabWidget();

    initScalesPage();
    initAxesPage();
    initTitlePage();
    initColorsPage();
    initGeneralPage();

    QVBoxLayout *vl = new QVBoxLayout(this);
    vl->addWidget(generalDialog);
    vl->addLayout(hbox);

    connect(buttonOk, SIGNAL(clicked()), this, SLOT(accept()));
    connect(buttonCancel, SIGNAL(clicked()), this, SLOT(reject()));
    connect(buttonApply, SIGNAL(clicked()), this, SLOT(updatePlot()));
    connect(btnTable, SIGNAL(clicked()), this, SLOT(worksheet()));
    d_page = generalDialog->currentWidget();
    connect(generalDialog, &QTabWidget::currentChanged, this, &Plot3DDialog::pageLeft);
}

void Plot3DDialog::showEvent(QShowEvent *event)
{
    if (!event->spontaneous() && d_editedPages.isEmpty())
        d_pageBefore = pageEntries(d_page); // the values of the plot are loaded by now
    QDialog::showEvent(event);
}

QVariantList Plot3DDialog::pageEntries(const QWidget *page) const
{
    if (!page)
        return {};
    if (page == title)
        return { boxTitle->text(), titleColor, titleFont };
    if (page == colors)
        return { fromColor, toColor, meshColor, axesColor, numColor, labelColor, bgColor, gridColor };
    if (page == general) // everything else there is applied at once
        return { numbersFont };
    if (page == bars)
        return { boxBarsRad->text() };
    if (page == points)
        return { boxPointStyle->currentIndex(), boxSize->text(),           boxSmooth->isChecked(),
                 boxCrossRad->text(),           boxCrossLinewidth->text(), boxCrossSmooth->isChecked(),
                 boxBoxed->isChecked(),         boxConesRad->text(),       boxQuality->value() };
    return {};
}

void Plot3DDialog::pageLeft()
{
    if (d_page && pageEntries(d_page) != d_pageBefore && !d_editedPages.contains(d_page))
        d_editedPages.append(d_page);
    d_page = generalDialog->currentWidget();
    d_pageBefore = pageEntries(d_page);
}

void Plot3DDialog::initScalesPage()
{
    axesList = new QListWidget();
    axesList->addItem(tr("X"));
    axesList->addItem(tr("Y"));
    axesList->addItem(tr("Z"));
    axesList->setFixedWidth(50);
    axesList->setCurrentRow(0);

    QGridLayout *gl1 = new QGridLayout();
    gl1->addWidget(new QLabel(tr("From")), 0, 0);
    boxFrom = new QLineEdit();
    boxFrom->setMaximumWidth(150);
    gl1->addWidget(boxFrom, 0, 1);
    gl1->addWidget(new QLabel(tr("To")), 1, 0);
    boxTo = new QLineEdit();
    boxTo->setMaximumWidth(150);
    gl1->addWidget(boxTo, 1, 1);
    for (QLineEdit *box : { boxFrom, boxTo }) {
        box->setPlaceholderText(tr("Auto"));
        box->setToolTip(tr("Leave both limits empty: the range follows the data."));
    }
    gl1->addWidget(new QLabel(tr("Type")), 2, 0);
    boxType = new QComboBox();
    boxType->addItem(tr("linear"));
    boxType->addItem(tr("10^n (data are log10)"));
    boxType->setToolTip(tr("10^n: the data are logarithms (base 10) and are drawn as they are; the axis "
                           "is numbered with powers of ten."));
    gl1->addWidget(boxType, 2, 1);
    gl1->setRowStretch(3, 1);

    QGroupBox *gb1 = new QGroupBox();
    gb1->setLayout(gl1);

    QGridLayout *gl2 = new QGridLayout();
    gl2->addWidget(new QLabel(tr("Major Ticks")), 0, 0);
    boxMajors = new QSpinBox();
    gl2->addWidget(boxMajors, 0, 1);
    gl2->addWidget(new QLabel(tr("Minor Ticks")), 1, 0);
    boxMinors = new QSpinBox();
    gl2->addWidget(boxMinors, 1, 1);
    gl2->setRowStretch(2, 1);

    TicksGroupBox = new QGroupBox();
    TicksGroupBox->setLayout(gl2);

    QHBoxLayout *hb = new QHBoxLayout();
    hb->addWidget(axesList);
    hb->addWidget(gb1);
    hb->addWidget(TicksGroupBox);

    scale = new QWidget();
    scale->setLayout(hb);
    generalDialog->addTab(scale, tr("&Scale"));
}

void Plot3DDialog::initAxesPage()
{
    axesList2 = new QListWidget();
    axesList2->addItem(tr("X"));
    axesList2->addItem(tr("Y"));
    axesList2->addItem(tr("Z"));
    axesList2->setFixedWidth(50);
    axesList2->setCurrentRow(0);

    QGridLayout *gl1 = new QGridLayout();
    gl1->addWidget(new QLabel(tr("Title")), 0, 0);
    boxLabel = new QLineEdit();
    gl1->addWidget(boxLabel, 0, 1);
    gl1->addWidget(new QLabel(tr("Axis Font")), 1, 0);

    QHBoxLayout *hb1 = new QHBoxLayout();
    btnLabelFont = new QPushButton(tr("&Choose font"));
    hb1->addWidget(btnLabelFont);
    buttonAxisLowerGreek = new QPushButton(QChar(0x3B1));
    hb1->addWidget(buttonAxisLowerGreek);
    buttonAxisUpperGreek = new QPushButton(QChar(0x393));
    hb1->addWidget(buttonAxisUpperGreek);
    hb1->addStretch();
    gl1->addLayout(hb1, 1, 1);

    gl1->addWidget(new QLabel(tr("Major Ticks Length")), 2, 0);
    boxMajorLength = new QLineEdit();
    gl1->addWidget(boxMajorLength, 2, 1);
    gl1->addWidget(new QLabel(tr("Minor Ticks Length")), 3, 0);
    boxMinorLength = new QLineEdit();
    gl1->addWidget(boxMinorLength, 3, 1);
    gl1->setRowStretch(4, 1);

    QGroupBox *gb1 = new QGroupBox();
    gb1->setLayout(gl1);

    QHBoxLayout *hb2 = new QHBoxLayout();
    hb2->addWidget(axesList2);
    hb2->addWidget(gb1);

    axes = new QWidget();
    axes->setLayout(hb2);
    generalDialog->addTab(axes, tr("&Axis"));

    connect(buttonAxisLowerGreek, SIGNAL(clicked()), this, SLOT(showLowerGreek()));
    connect(buttonAxisUpperGreek, SIGNAL(clicked()), this, SLOT(showUpperGreek()));
    connect(axesList2, SIGNAL(currentRowChanged(int)), this, SLOT(viewAxisOptions(int)));
    connect(axesList, SIGNAL(currentRowChanged(int)), this, SLOT(viewScaleLimits(int)));
    connect(btnLabelFont, SIGNAL(clicked()), this, SLOT(pickAxisLabelFont()));
}

void Plot3DDialog::initTitlePage()
{
    QHBoxLayout *hb1 = new QHBoxLayout();
    hb1->addStretch();
    buttonLowerGreek = new QPushButton(QChar(0x3B1));
    hb1->addWidget(buttonLowerGreek);
    buttonUpperGreek = new QPushButton(QChar(0x393));
    hb1->addWidget(buttonUpperGreek);
    btnTitleColor = new QPushButton(tr("&Color"));
    hb1->addWidget(btnTitleColor);
    btnTitleFont = new QPushButton(tr("&Font"));
    hb1->addWidget(btnTitleFont);
    hb1->addStretch();

    QVBoxLayout *vl = new QVBoxLayout();
    boxTitle = new QLineEdit();
    vl->addWidget(boxTitle);
    vl->addLayout(hb1);
    vl->addStretch();

    title = new QWidget();
    title->setLayout(vl);
    generalDialog->addTab(title, tr("&Title"));

    connect(btnTitleColor, SIGNAL(clicked()), this, SLOT(pickTitleColor()));
    connect(btnTitleFont, SIGNAL(clicked()), this, SLOT(pickTitleFont()));
    connect(buttonLowerGreek, SIGNAL(clicked()), this, SLOT(showLowerGreek()));
    connect(buttonUpperGreek, SIGNAL(clicked()), this, SLOT(showUpperGreek()));
}

void Plot3DDialog::initColorsPage()
{
    QVBoxLayout *vl1 = new QVBoxLayout();
    btnFromColor = new QPushButton(tr("Ma&x"));
    vl1->addWidget(btnFromColor);
    btnToColor = new QPushButton(tr("&Min"));
    vl1->addWidget(btnToColor);
    btnColorMap = new QPushButton(tr("Color Ma&p"));
    vl1->addWidget(btnColorMap);
    vl1->addStretch();

    QGroupBox *gb1 = new QGroupBox(tr("Data"));
    gb1->setLayout(vl1);

    QVBoxLayout *vl2 = new QVBoxLayout();
    btnMesh = new QPushButton(tr("&Line"));
    vl2->addWidget(btnMesh);
    btnBackground = new QPushButton(tr("&Background"));
    vl2->addWidget(btnBackground);
    vl2->addStretch();

    QGroupBox *gb2 = new QGroupBox(tr("General"));
    gb2->setLayout(vl2);

    QGridLayout *gl1 = new QGridLayout();
    btnAxes = new QPushButton(tr("&Axes"));
    gl1->addWidget(btnAxes, 0, 0);
    btnLabels = new QPushButton(tr("Lab&els"));
    gl1->addWidget(btnLabels, 0, 1);
    btnNumbers = new QPushButton(tr("&Numbers"));
    gl1->addWidget(btnNumbers, 1, 0);
    btnGrid = new QPushButton(tr("&Grid"));
    gl1->addWidget(btnGrid, 1, 1);
    gl1->setRowStretch(2, 1);

    AxesColorGroupBox = new QGroupBox(tr("Coordinate System"));
    AxesColorGroupBox->setLayout(gl1);

    QHBoxLayout *hb1 = new QHBoxLayout();
    hb1->addWidget(gb1);
    hb1->addWidget(gb2);
    hb1->addWidget(AxesColorGroupBox);

    QHBoxLayout *hb2 = new QHBoxLayout();
    hb2->addStretch();
    hb2->addWidget(new QLabel(tr("Opacity")));
    boxTransparency = new QSpinBox();
    boxTransparency->setRange(0, 100);
    boxTransparency->setSingleStep(5);
    hb2->addWidget(boxTransparency);

    QVBoxLayout *vl = new QVBoxLayout();
    vl->addLayout(hb2);
    vl->addLayout(hb1);

    colors = new QWidget();
    colors->setLayout(vl);
    generalDialog->addTab(colors, tr("&Colors"));

    connect(btnAxes, SIGNAL(clicked()), this, SLOT(pickAxesColor()));
    connect(btnLabels, SIGNAL(clicked()), this, SLOT(pickLabelColor()));
    connect(btnNumbers, SIGNAL(clicked()), this, SLOT(pickNumberColor()));
    connect(btnBackground, SIGNAL(clicked()), this, SLOT(pickBgColor()));
    connect(btnFromColor, SIGNAL(clicked()), this, SLOT(pickFromColor()));
    connect(btnToColor, SIGNAL(clicked()), this, SLOT(pickToColor()));
    connect(btnColorMap, SIGNAL(clicked()), this, SLOT(pickDataColorMap()));
    connect(btnGrid, SIGNAL(clicked()), this, SLOT(pickGridColor()));
    connect(btnMesh, SIGNAL(clicked()), this, SLOT(pickMeshColor()));
    connect(boxTransparency, SIGNAL(valueChanged(int)), this, SLOT(changeTransparency(int)));
}

void Plot3DDialog::initGeneralPage()
{
    QGridLayout *gl1 = new QGridLayout();
    boxLegend = new QCheckBox(tr("Show Legend"));
    gl1->addWidget(boxLegend, 0, 0);
    boxOrthogonal = new QCheckBox(tr("Orthogonal"));
    gl1->addWidget(boxOrthogonal, 0, 1);

    gl1->addWidget(new QLabel(tr("Line Width")), 1, 0);
    boxMeshLineWidth = new QSpinBox();
    boxMeshLineWidth->setRange(1, 100);
    gl1->addWidget(boxMeshLineWidth, 1, 1);

    gl1->addWidget(new QLabel(tr("Resolution")), 2, 0);
    boxResolution = new QSpinBox();
    boxResolution->setRange(1, 100);
    boxResolution->setSpecialValueText("1 " + tr("(all data shown)"));
    gl1->addWidget(boxResolution, 2, 1);

    gl1->addWidget(new QLabel(tr("Numbers Font")), 3, 0);
    btnNumbersFont = new QPushButton(tr("&Choose Font"));
    gl1->addWidget(btnNumbersFont, 3, 1);

    gl1->addWidget(new QLabel(tr("Distance labels - axis")), 4, 0);
    boxDistance = new QSpinBox();
    boxDistance->setRange(0, 1000);
    boxDistance->setSingleStep(5);
    gl1->addWidget(boxDistance, 4, 1);
    gl1->setRowStretch(5, 1);

    QGroupBox *gb1 = new QGroupBox();
    gb1->setLayout(gl1);

    QGridLayout *gl2 = new QGridLayout();
    gl2->addWidget(new QLabel(tr("Zoom (%)")), 0, 0);
    boxZoom = new QDoubleSpinBox();
    boxZoom->setMinimum(0);
    boxZoom->setMaximum(1e15);
    boxZoom->setSingleStep(10);

    gl2->addWidget(boxZoom, 0, 1);
    gl2->addWidget(new QLabel(tr("X Zoom (%)")), 1, 0);
    boxXScale = new QDoubleSpinBox();
    boxXScale->setMinimum(0);
    boxXScale->setMaximum(1e15);
    boxXScale->setSingleStep(10);
    gl2->addWidget(boxXScale, 1, 1);

    gl2->addWidget(new QLabel(tr("Y Zoom (%)")), 2, 0);
    boxYScale = new QDoubleSpinBox();
    boxYScale->setMinimum(0);
    boxYScale->setMaximum(1e15);
    boxYScale->setSingleStep(10);
    gl2->addWidget(boxYScale, 2, 1);

    gl2->addWidget(new QLabel(tr("Z Zoom (%)")), 3, 0);
    boxZScale = new QDoubleSpinBox();
    boxZScale->setMinimum(0);
    boxZScale->setMaximum(1e15);
    boxZScale->setSingleStep(10);
    gl2->addWidget(boxZScale, 3, 1);
    gl2->setRowStretch(4, 1);

    QGroupBox *gb2 = new QGroupBox();
    gb2->setLayout(gl2);

    QHBoxLayout *hl = new QHBoxLayout();
    hl->addWidget(gb1);
    hl->addWidget(gb2);

    general = new QWidget();
    general->setLayout(hl);
    generalDialog->addTab(general, tr("&General"));

    connect(boxResolution, SIGNAL(valueChanged(int)), this, SIGNAL(updateResolution(int)));
    connect(boxDistance, SIGNAL(valueChanged(int)), this, SIGNAL(adjustLabels(int)));
    connect(boxMeshLineWidth, SIGNAL(valueChanged(int)), this, SIGNAL(updateMeshLineWidth(int)));
    connect(boxOrthogonal, SIGNAL(toggled(bool)), this, SIGNAL(setOrtho(bool)));
    connect(boxLegend, SIGNAL(toggled(bool)), this, SIGNAL(showColorLegend(bool)));
    connect(boxZoom, SIGNAL(valueChanged(double)), this, SLOT(changeZoom(double)));
    connect(boxXScale, SIGNAL(valueChanged(double)), this, SLOT(changeZoom(double)));
    connect(boxYScale, SIGNAL(valueChanged(double)), this, SLOT(changeZoom(double)));
    connect(boxZScale, SIGNAL(valueChanged(double)), this, SLOT(changeZoom(double)));
    connect(btnNumbersFont, SIGNAL(clicked()), this, SLOT(pickNumbersFont()));
}

void Plot3DDialog::initPointsOptionsStack()
{
    QHBoxLayout *hl1 = new QHBoxLayout();
    hl1->addStretch();
    hl1->addWidget(new QLabel(tr("Style")));
    boxPointStyle = new QComboBox();
    boxPointStyle->addItem(tr("Dot"));
    boxPointStyle->addItem(tr("Cross Hair"));
    boxPointStyle->addItem(tr("Cone"));
    hl1->addWidget(boxPointStyle);

    optionStack = new QStackedWidget();
    optionStack->setFrameShape(QFrame::StyledPanel);
    optionStack->setFrameShadow(QStackedWidget::Plain);

    QGridLayout *gl1 = new QGridLayout();
    gl1->addWidget(new QLabel(tr("Width")), 0, 0);
    boxSize = new QLineEdit("5");
    gl1->addWidget(boxSize, 0, 1);

    gl1->addWidget(new QLabel(tr("Smooth angles")), 1, 0);
    boxSmooth = new QCheckBox();
    boxSmooth->setChecked(false);
    gl1->addWidget(boxSmooth, 1, 1);

    dotsPage = new QWidget();
    dotsPage->setLayout(gl1);
    optionStack->addWidget(dotsPage);

    QGridLayout *gl2 = new QGridLayout();
    gl2->addWidget(new QLabel(tr("Radius")), 0, 0);
    boxCrossRad = new QLineEdit("0.01");
    gl2->addWidget(boxCrossRad, 0, 1);
    gl2->addWidget(new QLabel(tr("Line Width")), 1, 0);
    boxCrossLinewidth = new QLineEdit("1");
    gl2->addWidget(boxCrossLinewidth, 1, 1);
    gl2->addWidget(new QLabel(tr("Smooth line")), 2, 0);
    boxCrossSmooth = new QCheckBox();
    boxCrossSmooth->setChecked(true);
    gl2->addWidget(boxCrossSmooth, 2, 1);
    gl2->addWidget(new QLabel(tr("Boxed")), 3, 0);
    boxBoxed = new QCheckBox();
    boxBoxed->setChecked(false);
    gl2->addWidget(boxBoxed, 3, 1);

    crossPage = new QWidget();
    crossPage->setLayout(gl2);
    optionStack->addWidget(crossPage);

    QGridLayout *gl3 = new QGridLayout();
    gl3->addWidget(new QLabel(tr("Width")), 0, 0);
    boxConesRad = new QLineEdit("0.5");
    gl3->addWidget(boxConesRad, 0, 1);
    gl3->addWidget(new QLabel(tr("Quality")), 1, 0);
    boxQuality = new QSpinBox();
    boxQuality->setRange(0, 40);
    boxQuality->setValue(32);
    gl3->addWidget(boxQuality, 1, 1);

    conesPage = new QWidget();
    conesPage->setLayout(gl3);
    optionStack->addWidget(conesPage);

    QVBoxLayout *vl = new QVBoxLayout();
    vl->addLayout(hl1);
    vl->addWidget(optionStack);

    points = new QWidget();
    points->setLayout(vl);

    generalDialog->insertTab(4, points, tr("Points"));
    connect(boxPointStyle, SIGNAL(activated(int)), optionStack, SLOT(setCurrentIndex(int)));
}

void Plot3DDialog::showLowerGreek()
{
    SymbolDialog *greekLetters = new SymbolDialog(SymbolDialog::lowerGreek, this, Qt::Tool);
    greekLetters->setAttribute(Qt::WA_DeleteOnClose);
    connect(greekLetters, SIGNAL(addLetter(const QString &)), this,
            SLOT(addSymbol(const QString &)));
    greekLetters->show();
    greekLetters->activateWindow();
}

void Plot3DDialog::showUpperGreek()
{
    SymbolDialog *greekLetters = new SymbolDialog(SymbolDialog::upperGreek, this, Qt::Tool);
    greekLetters->setAttribute(Qt::WA_DeleteOnClose);
    connect(greekLetters, SIGNAL(addLetter(const QString &)), this,
            SLOT(addSymbol(const QString &)));
    greekLetters->show();
    greekLetters->activateWindow();
}

void Plot3DDialog::addSymbol(const QString &letter)
{
    if (generalDialog->currentWidget() == (QWidget *)title)
        boxTitle->insert(letter);
    else if (generalDialog->currentWidget() == (QWidget *)axes)
        boxLabel->insert(letter);
}

void Plot3DDialog::worksheet()
{
    rememberPlot(); // closing the dialog does not take the changes back here
    emit showWorksheet();
    close();
}

void Plot3DDialog::customWorksheetBtn(const QString &text)
{
    if (!text.isEmpty()) {
        btnTable->show();
        btnTable->setText(text);
    }
}

void Plot3DDialog::disableGridOptions()
{
    btnGrid->setDisabled(true);
}

void Plot3DDialog::disableAxesOptions()
{
    TicksGroupBox->setDisabled(true);
    generalDialog->setTabEnabled(generalDialog->indexOf(axes), false);
    AxesColorGroupBox->setDisabled(true);
    boxDistance->setDisabled(true);
    btnNumbersFont->setDisabled(true);
}

void Plot3DDialog::showBarsTab(double rad)
{
    bars = new QWidget(generalDialog);
    QHBoxLayout *bars_layout = new QHBoxLayout();
    bars->setLayout(bars_layout);

    bars_layout->addWidget(new QLabel(tr("Width")));
    boxBarsRad = new QLineEdit();
    boxBarsRad->setText(QString::number(rad));
    bars_layout->addWidget(boxBarsRad);

    generalDialog->insertTab(4, bars, tr("Bars"));
}

void Plot3DDialog::showPointsTab(double rad, bool smooth)
{
    boxPointStyle->setCurrentIndex(0);
    boxSize->setText(QString::number(rad));
    boxSmooth->setChecked(smooth);
    optionStack->setCurrentIndex(0);
}

void Plot3DDialog::showConesTab(double rad, int quality)
{
    boxPointStyle->setCurrentIndex(2);
    boxConesRad->setText(QString::number(rad));
    boxQuality->setValue(quality);
    optionStack->setCurrentIndex(2);
}

void Plot3DDialog::showCrossHairTab(double rad, double linewidth, bool smooth, bool boxed)
{
    boxPointStyle->setCurrentIndex(1);
    boxCrossRad->setText(QString::number(rad));
    boxCrossLinewidth->setText(QString::number(linewidth));
    boxCrossSmooth->setChecked(smooth);
    boxBoxed->setChecked(boxed);
    optionStack->setCurrentIndex(1);
}

void Plot3DDialog::disableMeshOptions()
{
    btnMesh->setDisabled(true);
    boxMeshLineWidth->setDisabled(true);
}

void Plot3DDialog::disableLegend()
{
    boxLegend->setDisabled(true);
}

void Plot3DDialog::setLabelsDistance(int dist)
{
    boxDistance->setValue(dist);
}

void Plot3DDialog::pickDataColorMap()
{
    if (!d_plot)
        return;
    QPointer<Plot3DDialog> self(this);
    QPointer<QWidget> msgParent(parentWidget());
    QString fn = SafeModal::getOpenFileName(msgParent.data(), QString(), d_plot->colorMap(),
                                            tr("Colormap files") + " (*.map *.MAP)");
    if (!self)
        return;
    if (!fn.isEmpty()) {
        d_dataColorsPicked = false; // the map takes the place of the two colors
        emit setDataColorMap(fn);
    }
}

QColor Plot3DDialog::pickFromColor()
{
    const QColor prev = fromColor;
    QPointer<Plot3DDialog> self(this);
    QPointer<QWidget> msgParent(parentWidget());
    QColor c = SafeModal::getColor(prev, msgParent.data());
    if (!self)
        return QColor();
    if (!c.isValid())
        return prev;

    fromColor = c;
    d_dataColorsPicked = true;
    return fromColor;
}

QColor Plot3DDialog::pickToColor()
{
    const QColor prev = toColor;
    QPointer<Plot3DDialog> self(this);
    QPointer<QWidget> msgParent(parentWidget());
    QColor c = SafeModal::getColor(prev, msgParent.data());
    if (!self)
        return QColor();
    if (!c.isValid())
        return prev;

    toColor = c;
    d_dataColorsPicked = true;
    return toColor;
}

QColor Plot3DDialog::pickGridColor()
{
    const QColor prev = gridColor;
    QPointer<Plot3DDialog> self(this);
    QPointer<QWidget> msgParent(parentWidget());
    QColor c = SafeModal::getColor(prev, msgParent.data());
    if (!self)
        return QColor();
    if (!c.isValid())
        return prev;

    gridColor = c;
    return gridColor;
}

QColor Plot3DDialog::pickAxesColor()
{
    const QColor prev = axesColor;
    QPointer<Plot3DDialog> self(this);
    QPointer<QWidget> msgParent(parentWidget());
    QColor c = SafeModal::getColor(prev, msgParent.data());
    if (!self)
        return QColor();
    if (!c.isValid())
        return prev;

    axesColor = c;
    return axesColor;
}

QColor Plot3DDialog::pickBgColor()
{
    const QColor prev = bgColor;
    QPointer<Plot3DDialog> self(this);
    QPointer<QWidget> msgParent(parentWidget());
    QColor c = SafeModal::getColor(prev, msgParent.data());
    if (!self)
        return QColor();
    if (!c.isValid())
        return prev;

    bgColor = c;
    return bgColor;
}

QColor Plot3DDialog::pickNumberColor()
{
    const QColor prev = numColor;
    QPointer<Plot3DDialog> self(this);
    QPointer<QWidget> msgParent(parentWidget());
    QColor c = SafeModal::getColor(prev, msgParent.data());
    if (!self)
        return QColor();
    if (!c.isValid())
        return prev;

    numColor = c;
    return numColor;
}

QColor Plot3DDialog::pickLabelColor()
{
    const QColor prev = labelColor;
    QPointer<Plot3DDialog> self(this);
    QPointer<QWidget> msgParent(parentWidget());
    QColor c = SafeModal::getColor(prev, msgParent.data());
    if (!self)
        return QColor();
    if (!c.isValid())
        return prev;

    labelColor = c;
    return labelColor;
}

QColor Plot3DDialog::pickTitleColor()
{
    const QColor prev = titleColor;
    QPointer<Plot3DDialog> self(this);
    QPointer<QWidget> msgParent(parentWidget());
    QColor c = SafeModal::getColor(prev, msgParent.data());
    if (!self)
        return QColor();
    if (!c.isValid())
        return prev;

    titleColor = c;
    return titleColor;
}

void Plot3DDialog::pickTitleFont()
{
    bool ok = false;
    QPointer<Plot3DDialog> self(this);
    QPointer<QWidget> msgParent(parentWidget());
    QFont font = SafeModal::getFont(&ok, titleFont, msgParent.data());
    if (!self)
        return;
    if (ok) {
        titleFont = font;
    } else {
        return;
    }
}

void Plot3DDialog::pickNumbersFont()
{
    bool ok = false;
    QPointer<Plot3DDialog> self(this);
    QPointer<QWidget> msgParent(parentWidget());
    QFont font = SafeModal::getFont(&ok, numbersFont, msgParent.data());
    if (!self)
        return;
    if (ok) {
        numbersFont = font;
    } else {
        return;
    }
}

QStringList Plot3DDialog::axisRowShown() const
{
    return { boxLabel->text(), boxMajorLength->text(), boxMinorLength->text() };
}

void Plot3DDialog::storeAxisRow()
{
    const QStringList now = axisRowShown();
    if (now == d_axisShownRow || labels.size() < 3 || tickLengths.size() < 6)
        return;
    labels[d_axisRow] = now[0];
    tickLengths[2 * d_axisRow + 0] = now[1];
    tickLengths[2 * d_axisRow + 1] = now[2];
    d_axisShownRow = now;
    d_axisEdited[d_axisRow] = true;
}

void Plot3DDialog::viewAxisOptions(int axis)
{
    if (axis < 0 || axis > 2)
        return;
    storeAxisRow();
    d_axisRow = axis;
    boxLabel->setText(labels.value(axis));

    boxMajorLength->setText(tickLengths.value(2 * axis + 0));
    boxMinorLength->setText(tickLengths.value(2 * axis + 1));
    d_axisShownRow = axisRowShown();
}

void Plot3DDialog::setAxesLabels(const QStringList &list)
{
    labels = list;
    boxLabel->setText(labels[0]);
    d_axisRow = 0;
    d_axisShownRow = axisRowShown();
}

void Plot3DDialog::setScales(const QStringList &list)
{
    scales = list;
    d_scaleRow = 0;
    d_scaleShownRow = scaleRowShown(); // nothing to keep of what the boxes showed before
    viewScaleLimits(0);
}

void Plot3DDialog::setAxesTickLengths(const QStringList &list)
{
    tickLengths = list;
    boxMajorLength->setText(list[0]);
    boxMinorLength->setText(list[1]);
    d_axisRow = 0;
    d_axisShownRow = axisRowShown();
}

QStringList Plot3DDialog::scaleRowShown() const
{
    return { boxFrom->text(), boxTo->text(), boxMajors->text(), boxMinors->text(),
             QString::number(boxType->currentIndex()) };
}

void Plot3DDialog::storeScaleRow()
{
    const QStringList now = scaleRowShown();
    if (now == d_scaleShownRow || scales.size() < 15)
        return;
    for (int i = 0; i < 5; i++)
        scales[5 * d_scaleRow + i] = now[i];
    d_scaleShownRow = now;
    d_scaleEdited[d_scaleRow] = true;
}

void Plot3DDialog::viewScaleLimits(int axis)
{
    if (axis < 0 || axis > 2)
        return;
    storeScaleRow();
    d_scaleRow = axis;
    boxFrom->setText(scales.value(5 * axis + 0));
    boxTo->setText(scales.value(5 * axis + 1));
    boxMajors->setValue(scales.value(5 * axis + 2).toInt());
    boxMinors->setValue(scales.value(5 * axis + 3).toInt());
    boxType->setCurrentIndex(scales.value(5 * axis + 4).toInt());
    d_scaleShownRow = scaleRowShown();
}

void Plot3DDialog::setTitle(const QString &title)
{
    boxTitle->setText(title);
}

void Plot3DDialog::setTitleFont(const QFont &font)
{
    titleFont = font;
}

QColor Plot3DDialog::pickMeshColor()
{
    const QColor prev = meshColor;
    QPointer<Plot3DDialog> self(this);
    QPointer<QWidget> msgParent(parentWidget());
    QColor c = SafeModal::getColor(prev, msgParent.data());
    if (!self)
        return QColor();
    if (!c.isValid())
        return prev;

    meshColor = c;
    return meshColor;
}

void Plot3DDialog::accept()
{
    QPointer<Plot3DDialog> self(this);
    if (updatePlot() && self)
        close();
}

void Plot3DDialog::reject()
{
    // The General page, the opacity and the color map change the plot at once.
    if (d_plot) {
        const PlotState was = d_plotState;
        if (d_plot->colorMap() != was.colorMap) {
            if (was.colorMap.isEmpty())
                emit updateDataColors(d_plot->minDataColor(), d_plot->maxDataColor());
            else
                emit setDataColorMap(was.colorMap);
        }
        if (d_plot->transparency() != was.transparency)
            emit updateTransparency(was.transparency);
        if (d_plot->isLegendOn() != was.legend)
            emit showColorLegend(was.legend);
        if (d_plot->isOrthogonal() != was.orthogonal)
            emit setOrtho(was.orthogonal);
        if (d_plot->meshLineWidth() != was.meshLineWidth)
            emit updateMeshLineWidth(int(was.meshLineWidth));
        if (d_plot->resolution() != was.resolution)
            emit updateResolution(was.resolution);
        if (d_plot->labelsDistance() != was.labelsDistance)
            emit adjustLabels(was.labelsDistance);
        if (d_plot->zoom() != was.zoom)
            emit updateZoom(was.zoom);
        if (d_plot->xScale() != was.scale[0] || d_plot->yScale() != was.scale[1]
            || d_plot->zScale() != was.scale[2])
            emit updateScaling(was.scale[0], was.scale[1], was.scale[2]);
    }
    QDialog::reject();
}

void Plot3DDialog::setPlot(Graph3D *plot)
{
    d_plot = plot;
    rememberPlot();
}

void Plot3DDialog::rememberPlot()
{
    if (!d_plot)
        return;
    d_plotState = { d_plot->colorMap(),      d_plot->transparency(), d_plot->isLegendOn(),
                    d_plot->isOrthogonal(),  d_plot->meshLineWidth(), d_plot->resolution(),
                    d_plot->labelsDistance(), d_plot->zoom(),
                    { d_plot->xScale(), d_plot->yScale(), d_plot->zScale() } };
}

void Plot3DDialog::setDataColors(const QColor &minColor, const QColor &maxColor)
{
    fromColor = minColor;
    toColor = maxColor;
}

void Plot3DDialog::setColors(const QColor &title, const QColor &mesh, const QColor &axes,
                             const QColor &num, const QColor &label, const QColor &bg,
                             const QColor &grid)
{
    titleColor = title;
    meshColor = mesh;
    axesColor = axes;
    numColor = num;
    labelColor = label;
    bgColor = bg;
    gridColor = grid;
}

void Plot3DDialog::showLegend(bool show)
{
    boxLegend->setChecked(show);
}

void Plot3DDialog::changeZoom(double)
{
    if (generalDialog->currentWidget() != (QWidget *)general)
        return;

    emit updateZoom(boxZoom->value() * 0.01);
    emit updateScaling(scaleFactor(0), scaleFactor(1), scaleFactor(2));
}

double Plot3DDialog::scaleFactor(int axis) const
{
    const QDoubleSpinBox *box = axis == 0 ? boxXScale : (axis == 1 ? boxYScale : boxZScale);
    // The boxes show percent with two decimals, so a small factor (findBestLayout() gives
    // 1e-5 for a 0..1e5 axis) reads as 0.00 %. Send the factor itself while the box still
    // shows what setScaling() put there.
    if (std::isfinite(d_scaleSet[axis]) && box->value() == d_scaleShown[axis])
        return d_scaleSet[axis];
    return box->value() * 0.01;
}

void Plot3DDialog::changeTransparency(int val)
{
    if (generalDialog->currentWidget() != (QWidget *)colors)
        return;

    emit updateTransparency(val * 0.01);
}

bool Plot3DDialog::updatePlot()
{
    // The page shown is applied as always, the others when they were changed.
    const QWidget *const current = generalDialog->currentWidget();
    auto wanted = [this, current](const QWidget *page) {
        return page && (page == current || d_editedPages.contains(const_cast<QWidget *>(page)));
    };
    double first = 0.0, second = 0.0;
    auto readNumber = [this](QWidget *page, QLineEdit *box, double *value) {
        QString errorText;
        if (evalAxisScalarExpr(box->text(), value, &errorText))
            return true;
        showEntryError(page, nullptr, 0, box, tr("Input error"), errorText);
        return false;
    };

    if (wanted(bars)) {
        if (!readNumber(bars, boxBarsRad, &first))
            return false;
        emit updateBars(first);
    }

    if (wanted(points)) {
        if (boxPointStyle->currentIndex() == 0) {
            if (!readNumber(points, boxSize, &first))
                return false;
            emit updatePoints(first, boxSmooth->isChecked());
        } else if (boxPointStyle->currentIndex() == 1) {
            if (!readNumber(points, boxCrossRad, &first) || !readNumber(points, boxCrossLinewidth, &second))
                return false;
            emit updateCross(first, second, boxCrossSmooth->isChecked(), boxBoxed->isChecked());
        } else if (boxPointStyle->currentIndex() == 2) {
            if (!readNumber(points, boxConesRad, &first))
                return false;
            emit updateCones(first, boxQuality->value());
        }
    }

    if (wanted(title)) {
        emit updateTitle(boxTitle->text(), titleColor, titleFont);
    }

    if (wanted(colors) || d_dataColorsPicked) {
        if (d_dataColorsPicked) // they replace a color map
            emit updateDataColors(fromColor, toColor);
        d_dataColorsPicked = false;
        emit updateColors(meshColor, axesColor, numColor, labelColor, bgColor, gridColor);
    }

    if (current != general && d_editedPages.contains(general))
        emit setNumbersFont(numbersFont);

    if (current == general) {
        emit showColorLegend(boxLegend->isChecked());
        emit updateMeshLineWidth(boxMeshLineWidth->value());
        emit adjustLabels(boxDistance->value());
        emit updateResolution(boxResolution->value());
        emit showColorLegend(boxLegend->isChecked());
        emit setNumbersFont(numbersFont);
        emit updateZoom(boxZoom->value() * 0.01);
        emit updateScaling(scaleFactor(0), scaleFactor(1), scaleFactor(2));
    }

    storeScaleRow();
    storeAxisRow();
    for (int axis = 0; axis < 3; ++axis) {
        if ((d_scaleEdited[axis] || (current == scale && axis == d_scaleRow)) && !applyScale(axis))
            return false;
        if ((d_axisEdited[axis] || (current == axes && axis == d_axisRow)) && !applyAxis(axis))
            return false;
    }

    d_editedPages.clear();
    d_pageBefore = pageEntries(d_page);
    rememberPlot();
    return true;
}

void Plot3DDialog::showEntryError(QWidget *page, QListWidget *list, int axis, QLineEdit *box,
                                  const QString &caption, const QString &text)
{
    QPointer<Plot3DDialog> self(this);
    generalDialog->setCurrentWidget(page);
    if (list)
        list->setCurrentRow(axis);
    SafeModal::critical(parentWidget(), caption, text);
    if (self)
        box->setFocus();
}

bool Plot3DDialog::applyScale(int axis)
{
    const QStringList row = axis == d_scaleRow ? d_scaleShownRow : scales.mid(5 * axis, 5);
    if (row.size() < 5)
        return true;
    double start = 0.0, end = 0.0;
    QString errorText;
    if (d_plot && !d_plot->userFunction() && row[0].trimmed().isEmpty()
        && row[1].trimmed().isEmpty()) { // back to the range of the data
        emit updateScale(axis, { QString(), QString(), row[2], row[3], row[4] });
        d_scaleEdited[axis] = false;
        return true;
    }
    if (!evalAxisScalarExpr(row[0].toLower(), &start, &errorText)) {
        showEntryError(scale, axesList, axis, boxFrom, tr("Start limit error"), errorText);
        return false;
    }
    if (!evalAxisScalarExpr(row[1].toLower(), &end, &errorText)) {
        showEntryError(scale, axesList, axis, boxTo, tr("End limit error"), errorText);
        return false;
    }
    if (start >= end) {
        showEntryError(scale, axesList, axis, boxTo, tr("Input error"),
                       tr("Please enter scale limits that satisfy: from < to!"));
        return false;
    }
    emit updateScale(axis, scaleOptions(axis, start, end, row[2], row[3], row[4]));
    d_scaleEdited[axis] = false;
    return true;
}

bool Plot3DDialog::applyAxis(int axis)
{
    const QStringList row = axis == d_axisRow
            ? d_axisShownRow
            : QStringList{ labels.value(axis), tickLengths.value(2 * axis),
                           tickLengths.value(2 * axis + 1) };
    double major = 0.0, minor = 0.0;
    QString errorText;
    const bool majorOk = evalAxisScalarExpr(row[1], &major, &errorText);
    if (!majorOk || !evalAxisScalarExpr(row[2], &minor, &errorText)) {
        showEntryError(axes, axesList2, axis, majorOk ? boxMinorLength : boxMajorLength,
                       tr("Input error"), errorText);
        return false;
    }
    emit updateLabel(axis, row[0], axisFont(axis));
    emit updateTickLength(axis, major, minor);
    d_axisEdited[axis] = false;
    return true;
}

QStringList Plot3DDialog::scaleOptions(int axis, double start, double end, const QString &majors,
                                       const QString &minors, const QString &type)
{
    Q_ASSERT(0 <= axis);
    Q_ASSERT(5 * axis + 4 < scales.size());
    QStringList l;
    // all digits, as in Graph3D::scaleLimits(): applying an unchanged range must not round it
    l << QString::number(start, 'g', QLocale::FloatingPointShortest);
    l << QString::number(end, 'g', QLocale::FloatingPointShortest);
    l << majors;
    l << minors;
    l << (type.isEmpty() ? QString::number(boxType->currentIndex()) : type);

    for (int i = 0; i < 5; i++)
        scales[5 * axis + i] = l[i];
    return l;
}

void Plot3DDialog::setMeshLineWidth(double lw)
{
    boxMeshLineWidth->setValue(int(lw));
}

void Plot3DDialog::setAxesFonts(const QFont &xf, const QFont &yf, const QFont &zf)
{
    xAxisFont = xf;
    yAxisFont = yf;
    zAxisFont = zf;
}

void Plot3DDialog::pickAxisLabelFont()
{
    bool ok = false;
    QFont font;
    QPointer<Plot3DDialog> self(this);
    QPointer<QWidget> msgParent(parentWidget());
    switch (axesList2->currentRow()) {
    case 0:
        font = SafeModal::getFont(&ok, xAxisFont, msgParent.data());
        if (!self)
            return;
        if (ok)
            xAxisFont = font;
        else
            return;
        break;

    case 1:
        font = SafeModal::getFont(&ok, yAxisFont, msgParent.data());
        if (!self)
            return;
        if (ok)
            yAxisFont = font;
        else
            return;
        break;

    case 2:
        font = SafeModal::getFont(&ok, zAxisFont, msgParent.data());
        if (!self)
            return;
        if (ok)
            zAxisFont = font;
        else
            return;
        break;
    }
    if (ok)
        d_axisEdited[axesList2->currentRow()] = true;
}

QFont Plot3DDialog::axisFont(int axis)
{
    QFont f;
    switch (axis) {
    case 0:
        f = xAxisFont;
        break;

    case 1:
        f = yAxisFont;
        break;

    case 2:
        f = zAxisFont;
        break;
    }
    return f;
}

void Plot3DDialog::setTransparency(double t)
{
    const QSignalBlocker blocker(boxTransparency); // shows the plot's value, does not change it
    boxTransparency->setValue(qRound(100 * t));
}

void Plot3DDialog::setResolution(int r)
{
    boxResolution->setValue(r);
}

void Plot3DDialog::setZoom(double zoom)
{
    boxZoom->setValue(zoom * 100);
}

void Plot3DDialog::setScaling(double xVal, double yVal, double zVal)
{
    // Loading the plot's values must not send half-updated scales back to the plot.
    const QSignalBlocker bx(boxXScale), by(boxYScale), bz(boxZScale);
    boxXScale->setValue(xVal * 100);
    boxYScale->setValue(yVal * 100);
    boxZScale->setValue(zVal * 100);
    d_scaleSet[0] = xVal;
    d_scaleSet[1] = yVal;
    d_scaleSet[2] = zVal;
    d_scaleShown[0] = boxXScale->value();
    d_scaleShown[1] = boxYScale->value();
    d_scaleShown[2] = boxZScale->value();
}

void Plot3DDialog::showGeneralTab()
{
    generalDialog->setCurrentIndex(generalDialog->indexOf(general));
}

void Plot3DDialog::showTitleTab()
{
    generalDialog->setCurrentIndex(2);
}

void Plot3DDialog::showAxisTab()
{
    generalDialog->setCurrentIndex(1);
}

Plot3DDialog::~Plot3DDialog() { }
