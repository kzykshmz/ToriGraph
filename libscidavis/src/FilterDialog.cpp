/***************************************************************************
    File                 : FilterDialog.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Filter options dialog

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
#include "FilterDialog.h"
#include "MuParserScript.h"
#include "Graph.h"
#include "MyParser.h"
#include "ColorButton.h"
#include "CurveMathTools.h"
#include "FFTFilter.h"
#include "SafeModalDialog.h"

#include <cmath>

#include <QGroupBox>
#include <QCheckBox>
#include <QMessageBox>
#include <QLayout>
#include <QPushButton>
#include <QLabel>
#include <QLineEdit>
#include <QComboBox>

FilterDialog::FilterDialog(int type, QWidget *parent, Qt::WindowFlags fl) : QDialog(parent, fl)
{
    setWindowTitle(tr("Filter options"));
    boxOffset = nullptr;
    boxEnd = nullptr;
    labelEnd = nullptr;
    filter_type = type;

    QGroupBox *gb1 = new QGroupBox();
    QGridLayout *gl1 = new QGridLayout(gb1);
    gl1->addWidget(new QLabel(tr("Filter curve: ")), 0, 0);

    boxName = new QComboBox();
    gl1->addWidget(boxName, 0, 1);

    labelStart = new QLabel();
    gl1->addWidget(labelStart, 1, 0);

    boxStart = new QLineEdit();
    boxStart->setText(tr("0"));
    gl1->addWidget(boxStart, 1, 1);

    btnColor = new ColorButton();
    btnColor->setColor(QColor(Qt::red));
    if (type >= FFTFilter::BandPass) {
        labelEnd = new QLabel();
        gl1->addWidget(labelEnd, 2, 0);

        boxEnd = new QLineEdit();
        boxEnd->setText(tr("0"));
        gl1->addWidget(boxEnd, 2, 1);

        if (type == FFTFilter::BandPass)
            gl1->addWidget(new QLabel(tr("Add DC Offset")), 3, 0);
        else
            gl1->addWidget(new QLabel(tr("Subtract DC Offset")), 3, 0);

        boxOffset = new QCheckBox();
        gl1->addWidget(boxOffset, 3, 1);

        gl1->addWidget(new QLabel(tr("Color")), 4, 0);
        gl1->addWidget(btnColor, 4, 1);
        gl1->setRowStretch(5, 1);
    } else {
        gl1->addWidget(new QLabel(tr("Color")), 2, 0);
        gl1->addWidget(btnColor, 2, 1);
        gl1->setRowStretch(3, 1);
    }

    buttonFilter = new QPushButton(tr("&Filter"));
    buttonFilter->setDefault(true);
    buttonCancel = new QPushButton(tr("&Close"));

    QVBoxLayout *vl = new QVBoxLayout();
    vl->addWidget(buttonFilter);
    vl->addWidget(buttonCancel);
    vl->addStretch();

    QHBoxLayout *hb = new QHBoxLayout(this);
    hb->addWidget(gb1);
    hb->addLayout(vl);

    showFrequencyUnit();
    connect(boxName, &QComboBox::currentTextChanged, this, &FilterDialog::showFrequencyUnit);
    connect(buttonFilter, SIGNAL(clicked()), this, SLOT(filter()));
    connect(buttonCancel, SIGNAL(clicked()), this, SLOT(reject()));
}

void FilterDialog::filter()
{
    QPointer<FilterDialog> self(this);
    double from = 0.0, to = 0.0;
    try {
        MyParser parser;
        parser.SetExpr(boxStart->text().replace(",", "."));
        from = parser.Eval();
    } catch (mu::ParserError &e) {
        SafeModal::critical(this, tr("Frequency input error"), formatMuParserError(e));
        if (!self)
            return;
        boxStart->setFocus();
        return;
    }

    if (!(from >= 0.0) || !std::isfinite(from)) {
        SafeModal::critical(this, tr("Frequency input error"),
                            tr("Please enter positive frequency values!"));
        if (!self)
            return;
        boxStart->setFocus();
        return;
    }

    if (filter_type >= FFTFilter::BandPass) {
        try {
            MyParser parser;
            parser.SetExpr(boxEnd->text().replace(",", "."));
            to = parser.Eval();
        } catch (mu::ParserError &e) {
            SafeModal::critical(this, tr("High Frequency input error"),
                                formatMuParserError(e));
            if (!self)
                return;
            boxEnd->setFocus();
            return;
        }

        if (!(to >= 0.0) || !std::isfinite(to)) {
            SafeModal::critical(this, tr("High Frequency input error"),
                                tr("Please enter positive frequency values!"));
            if (!self)
                return;
            boxEnd->setFocus();
            return;
        }

        if (!(from < to)) {
            SafeModal::critical(this, tr("Frequency input error"),
                                tr("Please enter frequency limits that satisfy: Low < High !"));
            if (!self)
                return;
            boxEnd->setFocus();
            return;
        }
    }

    QPointer<ApplicationWindow> appGuard(qobject_cast<ApplicationWindow *>(this->parent()));
    if (!appGuard || !graph)
        return;
    QPointer<QCheckBox> offsetGuard(boxOffset);
    QPointer<ColorButton> colorGuard(btnColor);
    struct FilterGuard
    {
        QPointer<FFTFilter> ptr;
        ~FilterGuard() { delete ptr.data(); }
    } fGuard;
    fGuard.ptr = new FFTFilter(appGuard.data(), graph, boxName->currentText(), filter_type);
    if (!self || !appGuard || !fGuard.ptr)
        return;
    if (filter_type == FFTFilter::BandPass) {
        fGuard.ptr->setBand(from, to);
        if (offsetGuard)
            fGuard.ptr->enableOffset(offsetGuard->isChecked());
    } else if (filter_type == FFTFilter::BandBlock) {
        fGuard.ptr->setBand(from, to);
        if (offsetGuard)
            fGuard.ptr->enableOffset(!offsetGuard->isChecked());
    } else
        fGuard.ptr->setCutoff(from);

    if (colorGuard)
        fGuard.ptr->setColor(colorGuard->color());
    if (!self || !appGuard || !fGuard.ptr)
        return;
    fGuard.ptr->run();
}

void FilterDialog::showFrequencyUnit()
{
    const QString unit = CurveMathTools::reciprocalUnit(
            CurveMathTools::xUnitOf(graph ? graph->curve(boxName->currentText()) : nullptr));
    const QString start = filter_type <= FFTFilter::HighPass ? tr("Frequency cutoff (Hz)")
                                                             : tr("Low Frequency (Hz)");
    labelStart->setText(QString(start).replace(QLatin1String("Hz"), unit));
    if (labelEnd)
        labelEnd->setText(tr("High Frequency (Hz)").replace(QLatin1String("Hz"), unit));
}

void FilterDialog::setGraph(Graph *g)
{
    graph = g;
    connect(g, &QObject::destroyed, this, &QWidget::close);
    boxName->addItems(g->analysableCurvesList());
}
